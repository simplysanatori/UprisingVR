// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include "common/logging/log.h"
#include "common/settings.h"
#include "uprising_vr/display/webcam.h"
#include "uprising_vr/one_screen/menus/layouts.h"
#include "uprising_vr/one_screen/menus/pages.h"

namespace UprisingVr::Menus {

namespace KM = VideoCore::KiuMenu;
using KM::Point;

namespace {

constexpr int kArCards = 54;

/// The app's Camera setting is Picture or Webcam (display/app.cpp).
bool HasCamera() {
    const std::string& name = Settings::values.camera_name[0];
    std::error_code error; // a picture that is gone gives nothing
    return name == UprisingVr::Display::kWebcam ||
           (name == "image" &&
            std::filesystem::is_regular_file(Settings::values.camera_config[0], error));
}

/// For making the layouts (notes/ONE-SCREEN.md): a file with them instead of the app's own, read
/// again when it changes. `survey` in it: a menu it doesn't have is written down to FILE.out.
constexpr const char* kSwitch = "AZAHARFRAME_TEST_MENU_LAYOUTS";
/// For pressing every button (notes/tools/round): what can be pressed on the page now and where, in
/// the picture's pixels, written to that file four times a second.
constexpr const char* kPlacesSwitch = "AZAHARFRAME_TEST_MENU_PLACES";

struct Book {
    std::mutex mutex;
    std::vector<PageLayout> pages = ReadLayouts(OwnLayouts());
    bool survey = false;
    std::vector<std::string> names; ///< of the survey's parts
    PageLayout laid;                ///< the last one, for kPlacesSwitch
};
Book& TheBook() {
    static Book book;
    return book;
}

/// Every mesh a part of its own where the game has it.
std::shared_ptr<const Table> Survey(Book& book, const FrameXr::Kiu::Scene::Models& models) {
    auto table = std::make_shared<Table>();
    table->battle = models.empty();
    book.names.clear();
    const auto add = [&](bool bottom, std::string name) {
        book.names.push_back((bottom ? "bottom " : "top ") + name);
        table->parts.push_back({{}, bottom, false});
        return static_cast<int>(table->parts.size()) - 1;
    };
    for (const auto& model : models) {
        for (const auto& mesh : model.meshes) {
            (model.top ? table->top : table->bottom)
                .meshes.push_back({mesh.vertices, add(!model.top, model.name + " " + mesh.node)});
        }
    }
    table->top.words.push_back({{-999, -999, 999, 999}, add(false, "words -")});
    table->bottom.words.push_back({{-999, -999, 999, 999}, add(true, "words -")});
    table->top.Sort();
    table->bottom.Sort();
    return table;
}

} // namespace

void WatchLayouts() {
    static const char* const path = std::getenv(kSwitch);
    static int ticks = 0;
    if (!path || ++ticks % 15 != 0) {
        return;
    }
    Book& book = TheBook();
    const std::scoped_lock lock{book.mutex};
    static std::filesystem::file_time_type read{};
    std::error_code error;
    if (const auto now = std::filesystem::last_write_time(path, error); !error && now != read) {
        read = now;
        std::ifstream in{path};
        std::string text{std::istreambuf_iterator<char>{in}, {}};
        const auto at = text.find("\nsurvey\n");
        book.survey = at != std::string::npos;
        if (book.survey) {
            text.erase(at, 7);
        }
        std::vector<std::string> wrong;
        book.pages = ReadLayouts(text, &wrong);
        LOG_INFO(Frontend, "menus: {} pages from {}", book.pages.size(), path);
        for (const std::string& line : wrong) {
            LOG_ERROR(Frontend, "menus: line {}", line);
        }
        FrameXr::Kiu::Scene::g_lay_again.fetch_add(1);
    }
    const auto shapes = KM::g_live.Shapes();
    if (book.survey && !book.names.empty() && shapes && ticks % 60 == 0) {
        std::ofstream out{std::string{path} + ".out"};
        for (const auto& s : *shapes) {
            if (s.part >= 0 && s.part < static_cast<int>(book.names.size())) {
                out << book.names[s.part];
                for (const Point& p : s.p) {
                    out << ' ' << p.x << ' ' << p.y;
                }
                out << '\n';
            }
        }
    }
}

namespace {
/// A page for Angel's Aim's view, where the game's own picture goes with the head: what a pause
/// leaves of the battle's display there is among the parts (page kFloating), so it stands still
/// too.
std::shared_ptr<const Table> Floating(const Table& page, int menu,
                                      const std::vector<PageLayout>& pages) {
    auto table = std::make_shared<Table>(page);
    table->panel = table->battle = true; // the world stays as it is
    if (menu == FrameXr::Kiu::Scene::kPracticeOut) {
        table->plays = true;
        return table;
    }
    const auto add = [&](int which) {
        const auto more = std::ranges::find(pages, which, &PageLayout::menu);
        if (more == pages.end()) {
            return;
        }
        const auto extra = more->For({}, page.wide);
        const int first = static_cast<int>(table->parts.size());
        table->parts.insert(table->parts.end(), extra->parts.begin(), extra->parts.end());
        for (KM::Words words : extra->top.words) {
            words.part += words.part >= 0 ? first : 0;
            table->top.words.push_back(words);
        }
    };
    if (menu >= Common::FrameWay::kPause) {
        add(kFloating);
    }
    if (menu == FrameXr::Kiu::Scene::kPracticePause) {
        add(kFloatingCounts);
    }
    return table;
}
} // namespace

std::shared_ptr<const Table> Lay(int menu, const FrameXr::Kiu::Scene::Models& models, float wide,
                                 bool floats, bool dialog, bool anything) {
    Book& book = TheBook();
    const std::scoped_lock lock{book.mutex};
    book.names.clear();
    bool known = false;
    std::string missing;
    static const bool making = std::getenv(kSwitch) != nullptr;
    static const bool telling = std::getenv(kPlacesSwitch) != nullptr;
    const auto questions = std::ranges::find(book.pages, kQuestions, &PageLayout::menu);
    const Asking asking{questions != book.pages.end() ? &*questions : nullptr, dialog, anything};
    if (menu == kArCards && HasCamera()) {
        return nullptr; // its picture is the top screen: both screens
    }
    for (const PageLayout& each : book.pages) {
        if (each.menu == menu) {
            known = true;
            const PageLayout& page = floats && each.floats ? *each.floats : each;
            if (auto table = page.For(models, wide, making ? &missing : nullptr, asking)) {
                if (telling) {
                    book.laid = page;
                    if (asking.page) {
                        const auto& more = asking.page->parts;
                        book.laid.parts.insert(book.laid.parts.end(), more.begin(), more.end());
                    }
                }
                return floats ? Floating(*table, menu, book.pages) : table;
            }
        }
    }
    if (!missing.empty() && !anything) {
        LOG_INFO(Frontend, "menus: page {} has no place for {}", menu, missing);
    }
    return book.survey && !known && (!models.empty() || menu >= Common::FrameWay::kPause)
               ? Survey(book, models)
               : nullptr;
}

namespace {
/// A button is touched in its middle: on the game's own screen another may lie over its edge. Of
/// what the game has on its screen; `at` when there's something else in the middle.
Point Middle(const Table& table, const std::vector<KM::Shape>& shapes, int part, Point at,
             Point& shift) {
    const KM::Place& place = table.parts[part].place;
    if (const Point press = table.parts[part].press; press.x >= 0.0f) {
        shift = {};
        return place.To(press);
    }
    const KM::Box screen{0, 0, KM::kBottomWide, KM::kHigh};
    KM::Box box{1e9f, 1e9f, -1e9f, -1e9f};
    for (const KM::Shape& s : shapes) {
        if (s.part != part) {
            continue;
        }
        Point game[3], middle;
        for (int i = 0; i < 3; ++i) {
            game[i] = place.From({s.p[i].x - s.shift.x, s.p[i].y - s.shift.y});
            middle = {middle.x + game[i].x / 3.0f, middle.y + game[i].y / 3.0f};
        }
        if (!screen.Has(middle)) {
            continue;
        }
        for (const Point& p : game) {
            box = {std::min(box.x0, std::max(p.x, screen.x0)),
                   std::min(box.y0, std::max(p.y, screen.y0)),
                   std::max(box.x1, std::min(p.x, screen.x1)),
                   std::max(box.y1, std::min(p.y, screen.y1))};
        }
    }
    if (box.x0 > box.x1) {
        return at;
    }
    const Point to = place.To({0.5f * (box.x0 + box.x1), 0.5f * (box.y0 + box.y1)});
    Point probe = to, other;
    if (KM::PartAt(table, shapes, probe, &other) != part || other.x != 0 || other.y != 0) {
        return at;
    }
    shift = {};
    return to;
}

/// `part` by number and name; the point of it that is pressed, where the game is touched then; its
/// box; how many of the game's pixels one of the picture's is.
void WritePlaces(Book& book, const std::string& path) {
    const std::scoped_lock lock{book.mutex};
    const auto table = KM::g_live.Get();
    const auto shapes = KM::g_live.Shapes();
    std::ofstream out{path + ".new"};
    const auto& names = book.laid.parts;
    bool same = table && shapes && table->parts.size() >= names.size(); // not the next page's yet
    for (std::size_t i = 0; same && i < names.size(); ++i) {
        same = table->parts[i].id == names[i].id && table->parts[i].fine == names[i].fine;
    }
    if (same) {
        out << "page " << book.laid.menu << ' ' << book.laid.title << ' '
            << KM::g_live.outlined.load() << ' ' << table->wide << '\n';
    }
    for (int part = 0; same && part < static_cast<int>(names.size()); ++part) {
        const KM::Part& at = table->parts[part];
        if (!at.touch) {
            continue;
        }
        KM::Box box{1e9f, 1e9f, -1e9f, -1e9f};
        std::vector<Point> tries;
        for (const KM::Shape& s : *shapes) {
            if (s.part != part) {
                continue;
            }
            const Point middle{(s.p[0].x + s.p[1].x + s.p[2].x) / 3.0f,
                               (s.p[0].y + s.p[1].y + s.p[2].y) / 3.0f};
            if (!KM::Shows(at, middle, s.shift)) {
                continue;
            }
            tries.push_back(middle);
            for (const Point& p : s.p) {
                box = {std::min(box.x0, p.x), std::min(box.y0, p.y), std::max(box.x1, p.x),
                       std::max(box.y1, p.y)};
            }
        }
        if (tries.empty()) {
            continue;
        }
        tries.insert(tries.begin(), {0.5f * (box.x0 + box.x1), 0.5f * (box.y0 + box.y1)});
        for (Point p : tries) {
            const Point from = p;
            Point shift;
            if (p.x < 0 || p.x >= KM::kTopWide * table->wide || p.y < 0 || p.y >= KM::kHigh ||
                KM::PartAt(*table, *shapes, p, &shift) != part) {
                continue;
            }
            const Point to = at.id ? Middle(*table, *shapes, part, p, shift) : p;
            const Point game = at.place.From({to.x - shift.x, to.y - shift.y});
            const Point next = at.place.From({to.x - shift.x + 1.0f, to.y - shift.y + 1.0f});
            const Point place{next.x - game.x, next.y - game.y}; // the game's pixels in one of ours
            out << "part " << names[part].name << ' ' << at.id << ' ' << from.x << ' ' << from.y
                << ' ' << game.x << ' ' << game.y << ' ' << box.x0 << ' ' << box.y0 << ' ' << box.x1
                << ' ' << box.y1 << ' ' << place.x << ' ' << place.y << '\n';
            break;
        }
    }
    out.close();
    std::error_code error;
    std::filesystem::rename(path + ".new", path, error); // whole, whenever it's read
}
} // namespace

void TellPlaces() {
    static const char* const places = std::getenv(kPlacesSwitch);
    static int due = 0;
    if (places && ++due % 15 == 0) {
        WritePlaces(TheBook(), places);
    }
}

std::optional<std::pair<float, float>> TouchAt(float x, float y, bool held, uint32_t* id,
                                               float rests) {
    static std::mutex mutex;
    static int part = KM::kLeave; // a menu's parts keep their numbers
    const std::scoped_lock lock{mutex};
    const auto table = KM::g_live.Get();
    const auto shapes = KM::g_live.Shapes();
    if (!table || (!shapes && !held)) {
        part = KM::kLeave;
        return std::nullopt;
    }
    static Point moved; ///< to a triangle and where the game has it, as the press began
    static Point first; ///< where that was
    static bool resting = false;
    Point to{x, y};
    if (!held) {
        Point shift;
        part = KM::PartAt(*table, *shapes, to, &shift);
        if (part >= 0 && table->parts[part].id != 0) {
            to = Middle(*table, *shapes, part, to, shift);
        }
        moved = {to.x - x - shift.x, to.y - y - shift.y};
        first = {x, y};
        resting = part >= 0 && !table->parts[part].fine;
    } else if (resting && std::hypot(x - first.x, y - first.y) <= rests) {
        x = first.x;
        y = first.y;
    } else {
        resting = false;
    }
    if (part < 0 || part >= static_cast<int>(table->parts.size())) {
        return std::nullopt;
    }
    if (id) {
        *id = table->parts[part].id;
    }
    const KM::Part& on = table->parts[part];
    Point at = on.place.From({x + moved.x, y + moved.y});
    if (held && on.apart > 0.0f) { // the row goes with the pointer, not as far as a piece is small
        at.x = on.place.From({first.x + moved.x, 0}).x + (x - first.x) / on.apart;
    }
    return std::pair{std::clamp(at.x, 0.0f, KM::kBottomWide - 1.0f) / KM::kBottomWide,
                     std::clamp(at.y, 0.0f, KM::kHigh - 1.0f) / KM::kHigh};
}

bool Keeper::Update(const Picture& picture, bool one_screen, bool vblank) {
    if (!one_screen) {
        both_ = false;
        held_ = kHoldVBlanks;
    } else if (picture.parts || picture.page != Common::FrameWay::kNoPage || picture.below) {
        both_ = !picture.parts;
        held_ = 0;
    } else {
        held_ = std::min(held_ + (vblank ? 1 : 0), kHoldVBlanks);
        both_ |= held_ == kHoldVBlanks;
    }
    return both_;
}

Layout::FramebufferLayout BothScreens(u32 width, u32 height) {
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    const float beside = std::min(w / (KM::kTopWide + KM::kBottomWide), h / KM::kHigh);
    const float above = std::min(w / KM::kTopWide, h / (2.0f * KM::kHigh));
    const bool side = beside >= above;
    float scale = std::max(beside, above);
    if (Settings::values.use_integer_scaling.GetValue() && scale >= 1.0f) {
        scale = std::floor(scale);
    }
    const auto box = [&](float x, float y, float wide) {
        const auto at = [](float v, u32 most) {
            return std::min(static_cast<u32>(std::max(std::lround(v), 0L)), most);
        };
        Common::Rectangle<u32> r{at(0.5f * w + x * scale, width - 1),
                                 at(0.5f * h + y * scale, height - 1), 0, 0};
        r.right = std::max(at(0.5f * w + (x + wide) * scale, width), r.left + 1);
        r.bottom = std::max(at(0.5f * h + (y + KM::kHigh) * scale, height), r.top + 1);
        return r;
    };
    Layout::FramebufferLayout l{width, height, true, true, {}, {}};
    l.top_screen = side ? box(-360.0f, -120.0f, KM::kTopWide) : box(-200.0f, -240.0f, KM::kTopWide);
    l.bottom_screen =
        side ? box(40.0f, -120.0f, KM::kBottomWide) : box(-160.0f, 0.0f, KM::kBottomWide);
    return l;
}

} // namespace UprisingVr::Menus

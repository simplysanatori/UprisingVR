// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <QKeyEvent>
#include <catch2/catch_test_macros.hpp>
#include "common/frame_flat.h"
#include "common/frame_way.h"
#include "common/settings.h"
#include "core/autosave.h"
#include "core/core.h"
#include "core/frontend/emu_window.h"
#include "core/frontend/input.h"
#include "frame_xr/input/pad_forward.h"
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/bands.h"
#include "frame_xr/menu/core_rows.h"
#include "frame_xr/menu/focus.h"
#include "frame_xr/swkbd.h"
#include "frame_xr/window_menu.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/about.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/window/let_go.h"
#include "uprising_vr/window/message.h"
#include "uprising_vr/window/pad_gate.h"
#include "uprising_vr/window/place.h"
#include "uprising_vr/window/room_words.h"
#include "uprising_vr/window/state_mods.h"
#include "uprising_vr/window/stats_card.h"
#include "uprising_vr/window/typing.h"

using namespace FrameXr::Menu;
using Focus::Dir;
using Focus::PageFocus;
namespace Window = UprisingVr::Window;
namespace Hud = UprisingVr::Hud;

namespace {

struct Registered {
    Registered() {
        UprisingVr::Look::Register();
        UprisingVr::Menu::Register();
    }
    ~Registered() {
        SetLook({});
        SetAppMenu({});
        SetGraphicsRowsBehindPages(true);
    }
};

MenuModel WindowModel() {
    MenuModel m;
    m.game_title = "Kid Icarus: Uprising";
    m.core.way = Common::FrameWay::Way::Window;
    m.scope = 1;
    m.immersive_mode = 0;
    m.quick_load_available = true;
    m.gyro_aim = 2;
    m.mods.angels_aim.shown = true;
    m.mods.angels_aim.mapped = true;
    return m;
}

struct Drawn {
    Kit kit{1.0f};
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    MenuModel model = WindowModel();
    Drawn() {
        canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    }
    const MenuLayout& operator()(const MenuView& view) {
        kit.Begin(canvas);
        menu.Draw(kit, model, view);
        return menu.Layout();
    }
};

using Key = std::pair<int, int>;
Key KeyOf(Target t) {
    return {static_cast<int>(t.id), t.index};
}

/// Keys get everywhere on it.
void ReachesAll(const MenuLayout& layout) {
    const auto stops = Focus::StopsOf(layout);
    REQUIRE(stops.size() > 3);
    std::set<Key> seen;
    std::vector<Target> todo;
    PageFocus first;
    first.Show(layout, {}, std::nullopt);
    todo.push_back(first.On());
    seen.insert(KeyOf(first.On()));
    while (!todo.empty()) {
        const Target from = todo.back();
        todo.pop_back();
        for (const Dir dir : {Dir::Up, Dir::Down, Dir::Left, Dir::Right}) {
            PageFocus f;
            f.Show(layout, from, std::nullopt);
            // At the list's end, so no scrolling comes between
            const float scroll = dir == Dir::Up ? 0.0f : layout.max_scroll;
            f.Move(dir, layout, scroll);
            if (seen.insert(KeyOf(f.On())).second) {
                todo.push_back(f.On());
            }
        }
    }
    for (const auto& s : stops) {
        INFO("id " << static_cast<int>(s.t.id) << " index " << s.t.index << " at " << s.r.x0
                   << "," << s.r.y0);
        CHECK(seen.contains(KeyOf(s.t)));
    }
}

} // namespace

TEST_CASE("Window: the menu's place", "[window]") {
    struct Size {
        int w, h;
    };
    for (const Size s : {Size{960, 720},
                         {1280, 720},
                         {1200, 720},
                         {1920, 1080},
                         {2560, 1080},
                         {3840, 1080},
                         {3840, 2160},
                         {960, 1200}}) {
        INFO(s.w << "x" << s.h);
        const Window::Place p = Window::PlaceFor(s.w, s.h, 58.0f);
        CHECK(p.page.x0 >= 0);
        CHECK(p.page.x1 <= s.w);
        CHECK(p.page.y0 >= 0);
        CHECK(p.page.y1 == s.h);
        CHECK(std::abs(p.page.x0 - (s.w - p.page.x1)) <= 1);                   // in the middle
        CHECK((p.page.x1 - p.page.x0 == s.w || p.page.y1 - p.page.y0 == s.h)); // as large as fits
        CHECK(p.strip.x0 == 0);
        CHECK(p.strip.x1 == s.w);
        CHECK(p.veil.y1 == p.strip.y0);
        CHECK(p.strip.y0 > p.page.y0);
    }
}

TEST_CASE("Window: the messages' picture", "[window]") {
    const Registered registered;
    Kit kit(2.0f);
    CHECK(Window::DrawMessages(kit, 2.0f, {}, {}) == nullptr);
    const auto one = Window::DrawMessages(kit, 2.0f, {}, {.text = "Quick Saved"});
    const Window::Message wait = Window::BadgeOf("Preparing Shaders 3 / 9", 1.0f / 3.0f);
    CHECK(wait.text == "Shaders 33%");
    CHECK(Window::BadgeOf("", 0.0f).text.empty());
    const auto badge = Window::DrawMessages(kit, 2.0f, {}, wait);
    const auto two = Window::DrawMessages(kit, 2.0f, {.text = "Quick Saved"}, wait);
    const auto strip = Window::DrawInStrip(kit, 2.0f, 900, 120, "Quick Saved");
    REQUIRE(strip);
    CHECK(strip->width == 900);
    CHECK(strip->height == 120);
    CHECK(std::all_of(strip->pixels.begin(), strip->pixels.end(),
                      [](u32 p) { return p >> 24 == 0xFF; })); // nothing of the help shows through
    CHECK(Window::DrawInStrip(kit, 2.0f, 900, 120, "") == nullptr);
    REQUIRE(one);
    REQUIRE(badge);
    REQUIRE(two);
    CHECK(one->pixels.size() == static_cast<std::size_t>(one->width) * one->height);
    CHECK(badge->height < one->height);
    CHECK(two->height == one->height);
    CHECK(two->width > one->width + badge->width);
    CHECK((one->pixels[one->width / 2 + 4 * one->width] >> 24) > 200); // its ground
    CHECK((one->pixels[0] >> 24) == 0);                                // round corners
}

TEST_CASE("Window: the shaders' badge is where the battle has nothing", "[window]") {
    const Registered registered;
    using Hud::Part;
    using Box = VideoCore::KiuOneScreen::Box;
    struct Case {
        int w, h;
    };
    for (const Case s : {Case{1280, 768}, {1280, 720}, {1720, 720}, {2560, 720}, {3840, 2160}}) {
        const float px = static_cast<float>(s.h) / 240.0f, wide = static_cast<float>(s.w) / px;
        const float dp = Window::PlaceFor(s.w, s.h, 58.0f).px_per_dp;
        Kit kit(dp);
        const auto picture = Window::DrawMessages(kit, dp, {}, Window::BadgeOf("Shaders", 1.0f));
        REQUIRE(picture);
        const auto at =
            Window::CornerFor(s.w, s.h, {0, 0, s.w, s.h}, {}, static_cast<int>(picture->width),
                              static_cast<int>(picture->height));
        const Box b{static_cast<float>(at.x0) / px, static_cast<float>(at.y0) / px,
                    static_cast<float>(at.x1) / px, static_cast<float>(at.y1) / px};
        INFO(s.w << " x " << s.h << ": " << b.x0 << ".." << b.x1 << ", " << b.y0 << ".." << b.y1);
        CHECK(b.x0 > Hud::kBarWide);
        CHECK(b.x1 < wide - Hud::kScoreWide);
        CHECK(b.y0 >= 0.0f);
        CHECK(b.y1 <= Hud::kRowFoot + 0.5f);
        for (const float size : {0.4f, 1.0f, 2.0f}) {
            for (const auto boss : {VideoCore::KiuHud2::Boss::None, VideoCore::KiuHud2::Boss::Shown,
                                    VideoCore::KiuHud2::Boss::Fight}) {
                Hud::In in;
                in.wide = wide / 400.0f;
                in.boss = boss;
                const auto put = [&in](Part p, const Box& from) {
                    in.at[static_cast<std::size_t>(p)] = from;
                };
                put(Part::Hearts, {215, 0, 320, 50});
                put(Part::Powers, {0, 160, 136, 240});
                put(Part::Held, {286, 206, 320, 240});
                put(Part::Popup, {23, 118, 301, 191});
                put(Part::PortraitLeft, {-5, -16, 251, 240});
                put(Part::PortraitRight, {69, -16, 325, 240});
                if (boss != VideoCore::KiuHud2::Boss::None) {
                    put(Part::Boss,
                        VideoCore::KiuHud2::BossCut(boss == VideoCore::KiuHud2::Boss::Fight));
                }
                for (const auto& part : Hud::PlanFor(in, {.size = size})) {
                    if (part.opacity > 0.0f && !part.to.Empty()) {
                        INFO("part " << part.to.x0 << ".." << part.to.x1 << ", " << part.to.y0
                                     << ".." << part.to.y1 << ", HUD Size " << size);
                        CHECK((part.to.x1 <= b.x0 || part.to.x0 >= b.x1 || part.to.y1 <= b.y0 ||
                               part.to.y0 >= b.y1));
                    }
                }
            }
        }
    }
}

TEST_CASE("Window: a message is beside the picture where there's room", "[window]") {
    // A 4:3 window: a black strip over the picture.
    const auto over = Window::CornerFor(960, 720, {0, 72, 960, 648}, {}, 160, 30);
    CHECK(over.y1 <= 72);
    CHECK(over.x1 < 960);
    // Two screens over each other: beside them.
    const VideoCore::OverlayBox top{340, 0, 940, 360}, bottom{400, 360, 880, 720};
    const auto beside = Window::CornerFor(1280, 720, top, bottom, 160, 30);
    CHECK(beside.x0 > top.x1);
    // The bottom one is there: not on it.
    const auto kept = Window::CornerFor(1280, 720, {0, 0, 800, 480}, {800, 0, 1280, 360}, 160, 30);
    CHECK(kept.x1 < 800);
}

TEST_CASE("Window: the stats' card", "[window]") {
    const Registered registered;
    Kit kit(2.0f);
    CHECK(Window::DrawStatsCard(kit, 2.0f, {}) == nullptr);
    CHECK(Window::DrawStatsCard(kit, 2.0f, {{{"GPU", "-"}}}) == nullptr);
    const auto groups = Window::ForWindow({{{"App FPS", "60"}, {"Speed", "100%"}},
                                           {{"Display", "90 Hz"}, {"Late Frames", "0"}},
                                           {{"Resolution", "4x"}, {"Upscaling", "Off"}},
                                           {{"Frame Gen", "Off"}},
                                           {{"GPU", "-"}}});
    REQUIRE(groups.size() == 3); // nothing of the headset's
    CHECK(groups[1] == Window::StatGroups::value_type{{"Resolution", "4x"}});
    std::vector<DrawnText> texts;
    kit.RecordText(&texts);
    const auto card = Window::DrawStatsCard(kit, 2.0f, groups);
    kit.RecordText(nullptr);
    REQUIRE(card);
    CHECK(texts.size() == 6); // three rows: the GPU's has no value
    CHECK(card->pixels.size() == static_cast<std::size_t>(card->width) * card->height);
    texts.clear();
    kit.RecordText(&texts);
    Window::DrawStatsCard(kit, 2.0f, {{{"Peak Frame Time", "133.53 ms"}}});
    kit.RecordText(nullptr);
    REQUIRE(texts.size() == 2);
    CHECK(texts[0].box.x1 + 6.0f < texts[1].box.x0);
    for (const auto& t : texts) {
        CHECK(t.box.x0 >= 8.0f);
        CHECK(t.box.x1 <= static_cast<float>(card->width) / 2.0f - 8.0f);
    }
}

TEST_CASE("Window: the stats' place", "[window]") {
    // 16:9, the picture is all of it: at the right edge, under the score and the hearts.
    const auto over = Window::StatsFor(1280, 720, {0, 0, 1280, 720}, {}, 220, 260);
    CHECK(over.x1 == 1280 - 12);
    CHECK(over.y0 > 720 * 60 / 240);
    CHECK(over.y1 < 720 * 190 / 240);
    // Black beside it: there.
    const auto right = Window::StatsFor(1280, 720, {0, 100, 1000, 700}, {}, 220, 260);
    CHECK(right.x0 == 1012);
    const auto left = Window::StatsFor(1280, 720, {260, 100, 1280, 700}, {}, 220, 260);
    CHECK(left.x1 == 248);
    // The bottom screen is there: over the top one after all.
    const auto kept =
        Window::StatsFor(1280, 720, {0, 0, 900, 540}, {900, 180, 1280, 465}, 220, 260);
    CHECK(kept.x1 == 888);
    // It is on the top one's right edge: the left one. Swapped it's the same.
    const VideoCore::OverlayBox large{0, 0, 1280, 720}, small_one{980, 360, 1268, 572};
    CHECK(Window::StatsFor(1280, 720, large, small_one, 220, 260).x0 == 12);
    CHECK(Window::StatsFor(1280, 720, small_one, large, 220, 260).x0 == 12);
    const auto small = Window::StatsFor(320, 200, {0, 0, 320, 200}, {}, 220, 260);
    CHECK(small.y0 == 0);
    CHECK(small.x0 >= 0);
}

TEST_CASE("Window: About is a page that scrolls with keys too", "[window]") {
    const Registered registered;
    using UprisingVr::Menu::BlocksOf;
    using Kind = UprisingVr::Menu::TextBlock::Kind;
    const auto blocks =
        BlocksOf("# One\n\nTwo **three**\nfour [five](http://x) `six`\n\n- seven\n"
                 "- eight\n\n---\n\n| A | B | C |\n|---|---|---|\n| [n](u) | b | c |\n");
    REQUIRE(blocks.size() == 6);
    CHECK(blocks[0].kind == Kind::Title);
    REQUIRE(blocks[1].runs.size() == 3);
    CHECK(blocks[1].runs[1].text == "three");
    CHECK(blocks[1].runs[1].strong);
    CHECK(blocks[1].runs[2].text == " four five six");
    CHECK(blocks[3].tight);
    CHECK(blocks[4].kind == Kind::Rule);
    REQUIRE(blocks[5].runs.size() == 2);
    CHECK(blocks[5].runs[1].text == ": b");

    UprisingVr::Menu::SetAboutText([] {
        std::string s;
        for (int i = 0; i < 40; i++) {
            s += "A paragraph with a few words, so that it is longer than a line of the page is, "
                 "and an/address/that/no/line/has/the/room/for/whole/and/so/it/has/to/be/broken/up"
                 "\n\n";
        }
        return s;
    });
    Drawn draw;
    MenuView v;
    v.tab = Tab::Settings;
    v.page = Page::About;
    const auto layout = draw(v);
    UprisingVr::Menu::SetAboutText(nullptr);
    CHECK(layout.max_scroll > 500.0f);
    PageFocus focus;
    focus.Show(layout, {Id::Continue}, std::nullopt);
    REQUIRE(focus.shown());
    CHECK(focus.On().id == Id::SlotsBack);
    const float down = focus.Move(Dir::Down, layout, 0.0f).scroll;
    CHECK(down > 0.0f);
    CHECK(focus.On().id == Id::SlotsBack);
    CHECK(focus.Move(Dir::Up, layout, down).scroll == -down);
}

TEST_CASE("Window: a question starts at its Cancel", "[window]") {
    const Registered registered;
    Drawn draw;
    MenuView v;
    const auto page = draw(v);
    PageFocus focus;
    focus.Show(page, {Id::Continue}, std::nullopt);
    draw.model.notice = {.kind = ModsDialogKind::Notice,
                         .mod = "The Game Has an Error",
                         .other = "You can try to go on.",
                         .confirm = "Close Game",
                         .cancel = "Continue"};
    const auto asked = draw(v);
    focus.Follow(asked, 0.0f); // over the open menu
    CHECK(focus.On().id == Id::DialogCancel);
    PageFocus fresh; // the menu opened for it
    fresh.Show(asked, {Id::Continue}, std::nullopt);
    CHECK(fresh.On().id == Id::DialogCancel);
    fresh.Move(Dir::Right, asked, 0.0f);
    CHECK(fresh.On().id == Id::DialogConfirm);
}

TEST_CASE("Window: keys reach everything on every page", "[window]") {
    const Registered registered;
    Drawn draw;
    std::vector<std::pair<std::string, MenuView>> pages;
    for (int t = 0; t < static_cast<int>(Tab::Count); t++) {
        if (TabShown(static_cast<Tab>(t), draw.model)) {
            pages.emplace_back("tab " + std::to_string(t), MenuView{}).second.tab =
                static_cast<Tab>(t);
        }
    }
    for (int i = 0; i < static_cast<int>(SettingsSection::Count); i++) {
        if (SectionShown(static_cast<SettingsSection>(i), draw.model)) {
            auto& v = pages.emplace_back("settings " + std::to_string(i), MenuView{}).second;
            v.tab = Tab::Settings;
            v.section = static_cast<SettingsSection>(i);
        }
    }
    AimPageOpen(pages.emplace_back("aim", MenuView{}).second, -1);
    for (const AimGroup g : AimFrontGroups(draw.model)) {
        if (!AimGroupAlone(draw.model, g)) {
            AimPageOpen(
                pages.emplace_back("aim " + std::to_string(static_cast<int>(g)), MenuView{}).second,
                static_cast<int>(g));
        }
    }
    for (const auto& [name, view] : pages) {
        INFO(name);
        const MenuLayout layout = draw(view);
        ReachesAll(layout);
    }
}

TEST_CASE("Window: keys reach every part of Multiplayer's page in the headset", "[window]") {
    using Seen = UprisingVr::Menu::RoomsSeen;
    const Registered registered;
    Drawn draw;
    MenuView view;
    view.tab = Tab::Settings;
    view.page = Page::App;
    for (const auto way : {Common::FrameWay::Way::BigScreen, Common::FrameWay::Way::AngelsAim}) {
        draw.model.core.way = way;
        for (const auto& [parts, seen] : {std::pair<std::size_t, Seen>{4, {.name = "Pit1"}},
                                          {1, {.at = Seen::At::In}},
                                          {2, {.at = Seen::At::In, .asks = true}}}) {
            draw.model.app_page = std::make_shared<const Seen>(seen);
            const MenuLayout layout = draw(view);
            const auto row = CurrentAppMenu().row_page.row;
            const auto& hits = layout.hits;
            CHECK(static_cast<std::size_t>(std::count_if(hits.begin(), hits.end(), [row](auto& h) {
                      return h.t.id == row && h.t.index != kLabelIndex;
                  })) == parts);
            ReachesAll(layout);
        }
    }
}

TEST_CASE("Window: down goes through a long list to its end, up comes back", "[window]") {
    const Registered registered;
    Drawn draw;
    MenuView view;
    view.tab = Tab::Settings;
    float& scroll = view.scroll[static_cast<std::size_t>(Tab::Settings)];
    MenuLayout layout = draw(view);
    REQUIRE(layout.max_scroll > 100.0f);
    PageFocus f;
    f.Show(layout, {}, std::nullopt);
    std::set<Key> seen;
    const auto press = [&](Dir dir) {
        auto moved = f.Move(dir, layout, scroll);
        for (int i = 0; i < 12; i++) { // the drawings that follow
            scroll = std::clamp(scroll + moved.scroll, 0.0f, layout.max_scroll);
            layout = draw(view);
            moved = f.Follow(layout, scroll);
            if (moved.scroll == 0.0f) {
                break;
            }
        }
        seen.insert(KeyOf(f.On()));
    };
    for (int i = 0; i < 60; i++) {
        press(Dir::Down);
        const auto at = f.At();
        REQUIRE(at);
        CHECK(layout.HitTest(at->x, at->y) == f.On());
    }
    CHECK(scroll == layout.max_scroll);
    CHECK(seen.contains(KeyOf({Id::AboutApp})));
    for (int i = 0; i < 60; i++) {
        press(Dir::Up);
    }
    CHECK(scroll == 0.0f);
}

TEST_CASE("Window: the focus on made-up pages", "[window]") {
    MenuLayout l;
    const Target slider{Id::AutosaveEvery}, left{Id::QuickSave}, right{Id::QuickLoad},
        under{Id::Screenshot};
    l.hits = {{{200, 100, 500, 150}, left},
              {{520, 100, 800, 150}, right},
              {{200, 170, 800, 220}, slider},
              {{200, 240, 800, 290}, under}};
    l.sliders.push_back({slider.id, 400, 700, 2.0f, 0.5f});
    PageFocus f;
    CHECK_FALSE(f.At());
    f.Show(l, right, std::nullopt);
    CHECK(f.On() == right);
    CHECK(f.Move(Dir::Left, l, 0.0f).step == 0);
    CHECK(f.On() == left);
    f.Move(Dir::Left, l, 0.0f); // nothing there: it stays
    CHECK(f.On() == left);
    f.Move(Dir::Down, l, 0.0f);
    CHECK(f.On() == slider);
    CHECK(f.OnSlider(l));
    CHECK(f.Move(Dir::Right, l, 0.0f).step == 1);
    CHECK(f.Move(Dir::Left, l, 0.0f).step == -1);
    CHECK(f.On() == slider);

    f.Show(l, {}, Focus::Point{790, 250}); // where the mouse was
    CHECK(f.On() == under);

    // A drop-down over it: only its items, and what opened it after
    const MenuLayout before = l;
    l.hits.push_back({{300, 150, 600, 250}, {Id::None, kMenuAreaIndex}});
    l.hits.push_back({{300, 150, 600, 200}, {Id::Shader, 0}});
    l.hits.push_back({{300, 200, 600, 250}, {Id::Shader, 1}});
    f.Follow(l, 0.0f);
    CHECK(f.On().id == Id::Shader);
    f.Move(Dir::Up, l, 0.0f);
    f.Move(Dir::Up, l, 0.0f);
    CHECK(f.On() == Target{Id::Shader, 0});
    f.Follow(before, 0.0f);
    CHECK(f.On() == under);

    f.Hide();
    CHECK_FALSE(f.At());
    CHECK(f.On() == Target{});
}

TEST_CASE("Window: the focus in a page of a page, and back", "[window]") {
    const Target rail{Id::TabButton, 7}, row{Id::Shader}, last{Id::ScreenShape},
        back{Id::SlotsBack}, first{Id::QuickSave}, second{Id::QuickLoad};
    MenuLayout page;
    page.hits = {
        {{20, 400, 170, 450}, rail}, {{200, 100, 800, 150}, row}, {{200, 400, 800, 450}, last}};
    MenuLayout inner;
    inner.hits = {{{20, 400, 170, 450}, rail},
                  {{200, 20, 240, 60}, back},
                  {{200, 100, 800, 150}, first},
                  {{200, 300, 800, 350}, second}};
    PageFocus f;
    f.Show(page, last, std::nullopt);
    f.Follow(inner, 0.0f);
    CHECK(f.On() == first);
    f.Move(Dir::Down, inner, 0.0f);
    f.Follow(inner, 0.0f);
    CHECK(f.On() == second);
    f.Follow(page, 0.0f);
    CHECK(f.On() == last);

    // One with nothing in it but the way back
    MenuLayout empty;
    empty.hits = {inner.hits[0], inner.hits[1]};
    f.Follow(empty, 0.0f);
    CHECK(f.On() == back);
    f.Follow(page, 0.0f);
    f.Follow(page, 0.0f); // and stays there with the next drawing
    CHECK(f.On() == last);
    f.Follow(empty, 0.0f); // what is in it comes later
    f.Follow(inner, 0.0f);
    CHECK(f.On() == first);
    f.Follow(page, 0.0f);
    CHECK(f.On() == last);

    // Only the one it was on is gone: the nearest of the page, not the rail
    MenuLayout less = page;
    less.hits.pop_back();
    f.Follow(less, 0.0f);
    CHECK(f.On() == row);
}

TEST_CASE("Window: a drop-down over a list doesn't scroll it", "[window]") {
    MenuLayout l;
    l.bar.list = {200, 100, 800, 450};
    l.max_scroll = 500.0f;
    l.scroll_step = 80.0f;
    const Target opener{Id::Shader};
    l.hits = {{{200, 380, 800, 450}, opener}};
    PageFocus f;
    f.Show(l, opener, std::nullopt);
    MenuLayout open = l;
    open.hits.push_back({{400, 250, 800, 452}, {Id::None, FrameXr::Menu::kMenuAreaIndex}});
    for (int i = 0; i < 5; i++) {
        open.hits.push_back({{400, 250 + 40.0f * i, 800, 290 + 40.0f * i}, {Id::Shader, i}});
    }
    open.chosen = {Id::Shader, 1};
    CHECK(f.Follow(open, 100.0f).scroll == 0.0f);
    CHECK(f.On() == open.chosen);
    for (int i = 0; i < 6; i++) {
        CHECK(f.Move(Dir::Down, open, 100.0f).scroll == 0.0f);
    }
    CHECK(f.On() == Target{Id::Shader, 4});
    f.Follow(l, 100.0f);
    CHECK(f.On() == opener);
}

TEST_CASE("Window: Settings has what Azahar's window had", "[window]") {
    const Registered registered;
    Drawn draw;
    MenuView view;
    view.tab = Tab::Settings;
    view.section = SettingsSection::General;
    const auto labels = [&] {
        std::set<std::string> out;
        float& scroll = view.scroll[static_cast<std::size_t>(Tab::Settings)];
        const float end = draw(view).max_scroll;
        for (float at = 0.0f; at <= end; at += 100.0f) {
            scroll = at;
            const MenuLayout layout = draw(view);
            for (const auto& hit : layout.hits) {
                if (const AppRow* row = AppRowOf(hit.t.id)) {
                    out.insert(row->label);
                }
            }
        }
        scroll = 0.0f;
        return out;
    };
    CHECK(labels() == std::set<std::string>{"Fullscreen", "Volume", "Game Language", "Multiplayer",
                                            "Button Pictures", "App Folder", "Camera"});
    draw.model.core.way = Common::FrameWay::Way::BigScreen;
    CHECK(labels() == std::set<std::string>{"Volume", "Game Language", "Multiplayer",
                                            "Button Pictures", "Camera"});

    using UprisingVr::Menu::Languages;
    using UprisingVr::Menu::LanguagesOf;
    CHECK(LanguagesOf(Languages::Europe).size() == 5);
    CHECK(LanguagesOf(Languages::America).size() == 3);
    CHECK(LanguagesOf(Languages::None).empty());
    std::set<Id> ids;
    for (const AppRow& row : CurrentAppMenu().rows) {
        CHECK(ids.insert(row.id).second);
        CHECK(row.id <= Id::AppRowLast);
    }
}

TEST_CASE("Window: a page drawn by several threads is the same page", "[window]") {
    const Registered registered;
    constexpr float kScale = 1.3f;
    constexpr int kW = static_cast<int>(kPanelW * kScale), kH = static_cast<int>(kPanelH * kScale);
    const MenuModel model = WindowModel();
    Kit kit{kScale};
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    BandPainter bands(kScale, kW, kH, 5, {});
    for (const Tab tab : {Tab::Main, Tab::Controls, Tab::Mods, Tab::Stats, Tab::Settings}) {
        INFO("tab " << static_cast<int>(tab));
        MenuView view;
        view.tab = tab;
        view.scroll[static_cast<std::size_t>(tab)] = 30.0f;
        canvas.Init(kW, kH);
        kit.Begin(canvas);
        menu.Draw(kit, model, view);
        bands.Draw(model, view);
        CHECK(bands.Pixels() == canvas.px);
        CHECK(bands.Layout().hits.size() == menu.Layout().hits.size());
    }
    CHECK(BandsFor(1.75f) == 1); // the headset's
    CHECK(BandsFor(3.86f) >= BandsFor(2.57f));
}

TEST_CASE("Window: Edit Controls starts on what is played with", "[window]") {
    static bool keys;
    static std::string pad;
    UprisingVr::Menu::SetControlsCalls(
        {.pad_id = [] { return pad; }, .keys_first = [] { return keys; }});
    const auto edit = UprisingVr::Menu::ControlsPages().edit;
    REQUIRE(edit);
    MenuModel m;
    m.core.way = Common::FrameWay::Way::Window;
    keys = true;
    pad = "a pad";
    CHECK(edit(m) == "keyboard");
    keys = false;
    CHECK(edit(m) == "a pad");
    pad.clear();
    CHECK(edit(m) == "keyboard"); // the gamepad was pulled out
    m.core.way = Common::FrameWay::Way::AngelsAim;
    CHECK(edit(m).empty()); // the headset's controllers
    static bool headset;
    const auto listed = UprisingVr::Menu::ControlsPages().headset;
    CHECK(listed()); // nobody says otherwise
    UprisingVr::Menu::SetControlsCalls({.headset = [] { return headset; }});
    headset = true;
    CHECK(listed());
    headset = false;
    CHECK_FALSE(listed());
    UprisingVr::Menu::SetControlsCalls({});
}

TEST_CASE("Window: typing", "[window]") {
    const Registered registered;
    FrameXr::SetWindowMenu({.set_open = [](bool) {}, .keyboard = [] {}});
    REQUIRE(FrameXr::GameKeyboardShows());
    std::optional<FrameXr::SwkbdOutcome> answer;
    const auto ask = [&answer] {
        answer.reset();
        FrameXr::Swkbd::Spec spec;
        spec.hint = "Name";
        spec.max_length = 8;
        spec.buttons = {{"Cancel", 0, false}, {"OK", 1, true}};
        REQUIRE(FrameXr::OpenGameKeyboard(spec, [&answer](const auto& o) { answer = o; }));
    };
    const auto key = [](Window::Typing& typing, int code, const char* text = "") {
        const QKeyEvent event(QEvent::KeyPress, code, Qt::NoModifier, QString::fromUtf8(text));
        typing.Key(&event);
    };

    ask();
    Window::Typing typing;
    typing.Open(false);
    REQUIRE(typing.Shows());
    CHECK_FALSE(typing.FocusShows());
    key(typing, Qt::Key_P, "P");
    key(typing, Qt::Key_X, "x");
    key(typing, Qt::Key_Backspace);
    FrameXr::GameKeyboardText("it"); // the applet's own filter
    CHECK(typing.Step(1, {}));
    key(typing, Qt::Key_Return);
    REQUIRE(answer);
    CHECK(answer->text == "Pit");
    CHECK(answer->button == 1);
    CHECK_FALSE(typing.Shows());

    // A gamepad: Down to the last line, which has the game's buttons
    ask();
    typing.Open(true);
    CHECK(typing.FocusShows());
    CHECK(typing.Step(1, {})); // A is let go first
    CHECK(typing.Step(2, {.held = true}));
    for (int i = 0; i < 6; i++) {
        CHECK(typing.Step(3 + i, {.move = Dir::Down}));
    }
    CHECK(typing.Step(20, {.held = true}));
    CHECK_FALSE(typing.Step(21, {}));
    REQUIRE(answer);
    CHECK((answer->button == 0 || answer->text.size() == 1));

    ask(); // the game stops
    typing.Open(false);
    FrameXr::CancelGameKeyboard();
    CHECK_FALSE(typing.Step(1, {}));
    CHECK_FALSE(typing.Shows());
    FrameXr::SetWindowMenu({});
}

TEST_CASE("Window: what the game has of a gamepad", "[window]") {
    constexpr int64_t kMs = 1'000'000;
    constexpr std::size_t kA = 0, kStart = 1;
    Window::PadGate<2> gate;
    int64_t now = 5'000 * kMs;
    const auto go = [&](bool a, bool menu, int ms, bool ours = false) { // how long it has A, Start
        std::pair<int, int> on;
        for (int i = 0; i < ms; i += 4, now += 4 * kMs) {
            std::array<bool, 2> buttons{a, menu};
            gate.Update(buttons, kStart, ours, now);
            on.first += buttons[kA] ? 4 : 0;
            on.second += buttons[kStart] ? 4 : 0;
        }
        return on;
    };
    using On = std::pair<int, int>;
    REQUIRE(go(true, false, 100) == On{100, 0});
    REQUIRE(go(false, true, 120) == On{0, 0}); // Menu tapped is Start, after it
    REQUIRE(go(false, false, 400) == On{0, 100});
    REQUIRE(go(false, true, 600) == On{0, 0}); // let go before our menu opens: nothing
    REQUIRE(go(false, false, 400) == On{0, 0});
    REQUIRE(go(false, true, 1000) == On{0, 0}); // it opens, the game stops and asks no more
    now += 6'000 * kMs;
    REQUIRE(go(true, false, 8, true) == On{0, 0}); // the button that closes it
    REQUIRE(go(true, false, 200) == On{0, 0});
    REQUIRE(go(false, false, 400) == On{0, 0});
    REQUIRE(go(true, false, 100) == On{100, 0});
    REQUIRE(go(false, true, 8, true) == On{0, 0}); // closed with Menu
    REQUIRE(go(false, true, 100) == On{0, 0});
    REQUIRE(go(false, false, 400) == On{0, 0});
}

TEST_CASE("Gamepad: View, then the Right Trigger is Fast Forward", "[uprising_vr][window]") {
    constexpr int64_t kMs = 1'000'000;
    FrameXr::Input::PadForward forward;
    int64_t now = 5'000 * kMs;
    struct Had {
        int view = 0, trigger = 0, asked = 0; // ms the game has each, times it was asked for
        bool operator==(const Had&) const = default;
    };
    bool taps = true;
    const auto go = [&](bool view, bool trigger, int ms) {
        Had had;
        for (int i = 0; i < ms; i += 5, now += 5 * kMs) {
            bool v = view, t = trigger;
            had.asked += forward.Update(v, t, taps, now);
            had.view += v ? 5 : 0;
            had.trigger += t ? 5 : 0;
        }
        return had;
    };
    // View let go is Pause, however long it was held; the trigger alone is a shot.
    CHECK(go(true, false, 600) == Had{});
    CHECK(go(false, false, 400) == Had{.view = 100});
    CHECK(go(false, true, 200) == Had{.trigger = 200});
    // The trigger first is a shot too, and View goes through.
    CHECK(go(true, true, 100) == Had{.view = 100, .trigger = 100});
    CHECK(go(false, false, 200) == Had{});
    // The two together: as the trigger is let go, and the game has neither.
    CHECK(go(true, false, 400) == Had{});
    CHECK(go(true, true, 200) == Had{});
    CHECK(go(true, false, 200) == Had{.asked = 1});
    CHECK(go(false, false, 1200) == Had{});
    // View let go before the trigger: nothing, and the pull isn't a shot after it.
    CHECK(go(true, false, 100) == Had{});
    CHECK(go(true, true, 100) == Had{});
    CHECK(go(false, true, 200) == Had{});
    CHECK(go(false, false, 200) == Had{});
    // Both let go in one moment count; not twice in a second.
    CHECK(go(true, false, 100) == Had{});
    CHECK(go(true, true, 100) == Had{});
    CHECK(go(false, false, 100) == Had{.asked = 1});
    CHECK(go(true, false, 100) == Had{});
    CHECK(go(true, true, 100) == Had{});
    CHECK(go(false, false, 1200) == Had{});
    // View on a button that is held in the game: held back for a moment alone.
    taps = false;
    CHECK(go(true, false, 600) == Had{.view = 450});
    CHECK(go(false, false, 200) == Had{});
}

TEST_CASE("Mods: a state without them says so once, after its own message",
          "[uprising_vr][window]") {
    Window::LeftOutNote note;
    REQUIRE_FALSE(note.Tick(0, false));
    REQUIRE_FALSE(note.Tick(1, true)); // the load, just now
    REQUIRE(note.Tick(1, true));
    REQUIRE_FALSE(note.Tick(1, true));
    REQUIRE_FALSE(note.Tick(2, true)); // the same state again: said already
    REQUIRE_FALSE(note.Tick(2, true));
    REQUIRE_FALSE(note.Tick(3, false)); // one with the mods
    REQUIRE_FALSE(note.Tick(3, false));
    REQUIRE_FALSE(note.Tick(4, true));
    REQUIRE(note.Tick(4, true));
}

TEST_CASE("Multiplayer: the menu leaves the game running while the app says so",
          "[uprising_vr][window]") {
    auto& setting = Settings::values.vr_menu_pauses_game;
    const bool before = setting.GetValue();
    static bool others;
    others = false;
    setting.SetValue(true);
    REQUIRE(FrameXr::MenuPauses()); // Azahar VR: the setting alone
    FrameXr::SetMenuMayPause([] { return !others; });
    REQUIRE(FrameXr::MenuPauses());
    others = true;
    REQUIRE_FALSE(FrameXr::MenuPauses());
    others = false;
    REQUIRE(FrameXr::MenuPauses());
    setting.SetValue(false);
    REQUIRE_FALSE(FrameXr::MenuPauses());
    FrameXr::SetMenuMayPause(nullptr);
    setting.SetValue(before);
}

TEST_CASE("Multiplayer: the app can refuse a save state", "[uprising_vr][window]") {
    static int asked;
    asked = 0;
    CHECK_FALSE(FrameXr::StatesRefused()); // Azahar VR: never
    FrameXr::SetStatesRefused([] { return ++asked == 1; });
    CHECK(FrameXr::StatesRefused());
    CHECK_FALSE(FrameXr::StatesRefused());
    FrameXr::SetStatesRefused(nullptr);
    CHECK_FALSE(FrameXr::StatesRefused());
    CHECK(asked == 2);
}

TEST_CASE("Multiplayer: the app can let autosaves rest", "[uprising_vr][window]") {
    static bool rests;
    CHECK_FALSE(FrameXr::AutosaveRests()); // Azahar VR: never
    FrameXr::SetAutosaveRests([] { return rests; });
    for (const bool now : {true, false}) {
        rests = now;
        CHECK(FrameXr::AutosaveRests() == now);
    }
    rests = true;
    FrameXr::SetAutosaveRests(nullptr);
    CHECK_FALSE(FrameXr::AutosaveRests());
}

TEST_CASE("Multiplayer: among others the speed is 100% and nothing is saved or loaded",
          "[uprising_vr][window]") {
    using Signal = Core::System::Signal;
    auto& together = Common::FrameWay::g_hooks.together;
    const bool was_temporary = Settings::is_temporary_frame_limit;
    const double temporary = Settings::temporary_frame_limit;
    static bool in;
    in = true;
    CHECK_FALSE(Common::FrameWay::Together()); // Azahar VR: nobody says so
    together = [] { return in; };
    const auto frame_limit = Settings::values.frame_limit.GetValue();
    for (const double turbo : {0.0, 200.0, 1000.0}) { // Turbo Mode, held or toggled; 0: no limit
        Settings::is_temporary_frame_limit = true;
        Settings::temporary_frame_limit = turbo;
        in = true;
        CHECK(Settings::GetFrameLimit() == 100.0);
        in = false;
        CHECK(Settings::GetFrameLimit() == turbo);
    }
    Settings::is_temporary_frame_limit = false;
    Settings::values.frame_limit.SetValue(70); // a slower one
    CHECK(Settings::GetFrameLimit() == 70.0);
    in = true;
    CHECK(Settings::GetFrameLimit() == 100.0);
    Settings::values.frame_limit.SetValue(frame_limit);
    Settings::is_temporary_frame_limit = was_temporary;
    Settings::temporary_frame_limit = temporary;

    // Every way to a state ends in one of these two: Quick Save and Load, the slots, Load Anyway,
    // Undo Load, the autosaves and their list, scripts.
    static Core::System system; // zeroed: the pending signal has no initial value of its own
    for (const auto signal : {Signal::Save, Signal::Load, Signal::LoadAnyway, Signal::Autosave}) {
        CHECK_FALSE(system.SendSignal(signal, 1));
    }
    CHECK_FALSE(system.RequestAutosave(Core::Autosave::Reason::Timer));
    CHECK_FALSE(system.RequestLoadAutosave("none", false));
    in = false;
    CHECK(system.SendSignal(Signal::Save, 1)); // nothing was left pending above
    together = nullptr;
}

TEST_CASE("Multiplayer: a name in a room, and our words for Azahar's", "[uprising_vr][window]") {
    namespace RW = Window::RoomWords;
    REQUIRE(RW::NameFits("Pit1"));
    REQUIRE(RW::NameFits("dark_pit-2"));
    REQUIRE_FALSE(RW::NameFits("Pit"));         // a room takes 4 and more
    REQUIRE_FALSE(RW::NameFits("palutena-01")); // the console holds 10
    REQUIRE_FALSE(RW::NameFits("Pit\xC3\xA9s"));
    REQUIRE(RW::For("Host Room") == std::string("Create"));
    REQUIRE(RW::For("Port") == nullptr);
    // Long ones have to be theirs to the letter.
    REQUIRE(RW::For("Unable to connect to the host. Verify that the connection settings are "
                    "correct. If you still cannot connect, contact the room host and verify that "
                    "the host is properly configured with the external port forwarded.") !=
            nullptr);
    REQUIRE(RW::InRooms("HostRoom"));
    REQUIRE_FALSE(RW::InRooms("ConfigureDialog"));
    REQUIRE(RW::Line("Test Room", 2, 8) == "Test Room, 2 of 8 Players");
    REQUIRE(RW::Names({"Pit1", "Viridi"}) == "Pit1, Viridi");
}

TEST_CASE("Multiplayer: what friends need to join", "[uprising_vr][window]") {
    namespace RW = Window::RoomWords;
    namespace Rooms = UprisingVr::Rooms;
    using Rooms::PortState;
    const Rooms::Endpoint room{0xCB007107, 5000};
    Rooms::PortAnswer answer{PortState::Open, room, 0xC0A80114, 5000};
    CHECK(RW::Reach(answer).starts_with("Room Code: " + Rooms::MakeCode(room) + "\n"));
    CHECK(RW::Code(answer) == Rooms::MakeCode(room));
    CHECK(RW::UnderCode(answer).find("trust") != std::string::npos); // the address is in the code
    answer.state = PortState::Refused;
    CHECK(RW::Code(answer).empty());
    CHECK(RW::Reach(answer).find("UDP port 5000 to 192.168.1.20 ") != std::string::npos);
    answer.state = PortState::Off; // the router wasn't asked: only at home
    CHECK(RW::Reach(answer) == "In your own network friends join at 192.168.1.20, port 5000.");
    CHECK(RW::Reach({}).empty());
    answer.state = PortState::Untouched;
    CHECK(RW::Reach(answer).empty());
    CHECK(RW::Why(Rooms::Fault::None).empty());
    for (int i = 1; i <= static_cast<int>(Rooms::Fault::Lost); i++) {
        CHECK_FALSE(RW::Why(static_cast<Rooms::Fault>(i)).empty());
    }

    const auto is = [](const char* text, const char* address, unsigned port) {
        const auto way = RW::ReadWay(text);
        return way && way->address == address && way->port == port;
    };
    CHECK(is((" " + Rooms::MakeCode(room) + "\n").c_str(), "203.0.113.7", 5000));
    CHECK(is(" 192.168.1.20 ", "192.168.1.20", 0));
    CHECK(is(RW::AddressLine(room).c_str(), "203.0.113.7", 5000));
    CHECK(is("fe80::1", "fe80::1", 0));
    CHECK(is("room.example.org", "room.example.org", 0));
    for (const char* no :
         {"", "  ", "K7MX", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:70000", "1.2.3.4:5x"}) {
        INFO(no);
        CHECK_FALSE(RW::ReadWay(no));
    }
}

TEST_CASE("A click held as our menu opens isn't held after it", "[window]") {
    class Shown final : public Frontend::EmuWindow {
    public:
        Shown() {
            UpdateCurrentFramebufferLayout(1200, 480);
        }
        void PollEvents() override {}
    } window;
    const auto touch = Input::CreateDevice<Input::TouchDevice>("engine:emu_window");
    const auto held = [&] { return std::get<2>(touch->GetStatus()); };
    const auto& bottom = window.GetFramebufferLayout().bottom_screen;
    const auto x = bottom.left + 20, y = bottom.top + 20;
    REQUIRE(window.TouchPressed(x, y));
    REQUIRE(held());
    Window::Cover cover;
    REQUIRE_FALSE(cover.Came(false));
    REQUIRE(cover.Came(true));
    Window::LetGoOfGame(window);
    CHECK_FALSE(held());
    CHECK_FALSE(cover.Came(true)); // once
    CHECK_FALSE(cover.Came(false));
    CHECK(cover.Came(true));
    window.TouchMoved(x + 40, y); // the mouse goes on, the button is still down or its end was lost
    CHECK_FALSE(held());
    REQUIRE(window.TouchPressed(x, y)); // the next click
    CHECK(held());
    window.TouchReleased();
}

TEST_CASE("Window: Swap Screens is Flat's own without OpenXR too", "[window]") {
    using Common::FrameWay::Way;
    auto& now = Common::FrameWay::g_now.way;
    auto& flat = Settings::frame_flat_layout;
    const Way before = now.load();
    const bool setting = Settings::values.swap_screen.GetValue();
    REQUIRE_FALSE(flat.active);
    for (const bool swapped : {false, true}) {
        flat.swap = swapped;
        Settings::values.swap_screen = !swapped;
        now = Way::Window;
        CHECK(Settings::WindowSwapScreen() == swapped);
        now = Way::None; // Azahar VR
        CHECK(Settings::WindowSwapScreen() == !swapped);
    }
    flat.swap = false;
    Settings::values.swap_screen = setting;
    now = before;
}

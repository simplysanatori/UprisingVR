// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_first_person.h"
#include "uprising_vr/one_screen/menus/layouts.h"
#include "uprising_vr/one_screen/menus/pages.h"
#include "uprising_vr/one_screen/menus/pointer.h"
#include "video_core/kiu_question.h"

using Catch::Approx;
using namespace UprisingVr::Menus;
namespace FrameWay = Common::FrameWay;
namespace KM = VideoCore::KiuMenu;
using FrameXr::Kiu::Scene::Models;
using KM::Box;

namespace {

constexpr float kShapes[] = {1.0f, 16.0f / 15.0f, 1.4f, 32.0f / 15.0f}; // 5:3, 16:9, 21:9, 32:9

/// The hub's models, and what of them there is to see, in the pixels of its screen. Move Out!'s
/// tip is above the game's screen.
struct Art {
    const char* name;
    uint32_t vertices;
    Box box;
};
constexpr Art kHubArt[] = {
    {"MenSgHomeBt0002", 0x20, {16, -40, 246, 153}},  {"MenSgHomeBt0001", 0x21, {0, 98, 78, 200}},
    {"MenSgHomeBt0003", 0x22, {196, 73, 320, 183}},  {"MenSgHomeBt0004", 0x23, {234, 0, 317, 64}},
    {"MenSgHomeBt0005", 0x24, {220, 175, 320, 240}}, {"MenSgHomeBt9999", 0x25, {8, 202, 37, 232}},
    {"MenSgHomeBt0006", 0x26, {95, 182, 166, 228}},
};
constexpr Box kBag{300, 138, 382, 214}, kHint{120, 211, 280, 236};

Models Hub() {
    Models m{{true, "MenSgHomeUp0001", {{0x10, "floor"}}},
             {true, "MenCmnUpHeart0000", {{0x11, "NN_U0000"}, {0x12, "capbase"}}},
             {false, "MenSgHomeBt0000", {{0x1F, "NN_B0000"}}}};
    for (const Art& a : kHubArt) {
        m.push_back({false, a.name, {{a.vertices, "BL_B0000"}}});
    }
    return m;
}
Box Placed(const KM::Place& p, const Box& b) {
    const auto a = p.To({b.x0, b.y0}), c = p.To({b.x1, b.y1});
    return {a.x, a.y, c.x, c.y};
}
bool Overlap(const Box& a, const Box& b) {
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

} // namespace

TEST_CASE("menus: the hub's parts are whole and apart in every shape", "[uprising][menus]") {
    for (const float wide : kShapes) {
        CAPTURE(wide);
        const auto table = Lay(kHub, Hub(), wide);
        REQUIRE(table);
        CHECK(table->wide == wide);
        std::map<std::string, Box> at;
        for (const Art& a : kHubArt) {
            const int part = table->bottom.PartOf(a.vertices);
            REQUIRE(part >= 0);
            CHECK(table->parts[part].touch);
            CHECK((table->parts[part].id != 0) == (std::string{a.name} != "MenSgHomeBt9999"));
            at[a.name] = Placed(table->parts[part].place, a.box);
        }
        const int bag = table->top.PartOf(0x11);
        REQUIRE(bag >= 0);
        CHECK(table->top.words[0].part == bag); // its number
        at["bag"] = Placed(table->parts[bag].place, kBag);
        at["hint"] = Placed(table->parts[table->top.words[1].part].place, kHint);
        for (const auto& [name, box] : at) {
            CAPTURE(name, box.x0, box.y0, box.x1, box.y1);
            CHECK(box.x0 >= -0.5f);
            CHECK(box.y0 >= -0.5f);
            CHECK(box.x1 <= 400.0f * wide + 0.5f);
            CHECK(box.y1 <= 240.5f);
            for (const auto& [other, b] : at) {
                CAPTURE(other);
                CHECK((name == other || !Overlap(box, b)));
            }
        }
        Models sorted = Hub(); // as the game does when another is outlined
        std::ranges::reverse(sorted);
        CHECK(Lay(kHub, sorted, wide)->bottom.PartOf(0x22) == table->bottom.PartOf(0x22));
        CHECK(table->top.Knows(0x10));
        CHECK(table->top.PartOf(0x10) == KM::kLeave);   // the hall is the game's
        CHECK(table->top.PartOf(0x12) == KM::kDrop);    // the hint's bar
        CHECK(table->bottom.PartOf(0x1F) == KM::kDrop); // the ground
    }
}

TEST_CASE("menus: in Angel's Aim's view a page floats, with what a pause leaves of the display",
          "[uprising][menus]") {
    const auto hub = Lay(kHub, Hub(), 1.0f), floats = Lay(kHub, Hub(), 1.0f, true);
    REQUIRE((hub && floats));
    CHECK_FALSE(hub->panel);
    CHECK((floats->panel && floats->battle)); // nothing is done to the world's picture
    CHECK(floats->parts.size() == hub->parts.size());
    const auto pause = Lay(Common::FrameWay::kPause, {}, 1.0f),
               fixed = Lay(Common::FrameWay::kPause, {}, 1.0f, true);
    REQUIRE((pause && fixed));
    REQUIRE(fixed->parts.size() == pause->parts.size() + 4);
    const Box score{312, 0, 400, 48}; // its frame
    const auto has = [&](const Table& t) {
        const auto it =
            std::ranges::find_if(t.top.words, [&](const auto& w) { return w.Has(score); });
        return it == t.top.words.end() ? KM::kLeave : it->part;
    };
    CHECK(has(*pause) == KM::kLeave); // the game's own picture has it
    CHECK(has(*fixed) == static_cast<int>(fixed->parts.size()) - 1);
    const auto range = Lay(FrameXr::Kiu::Scene::kPracticePause, {}, 1.0f, true);
    REQUIRE(range);
    const Box counts{4, 188, 62, 214};
    CHECK(std::ranges::any_of(range->top.words, [&](const auto& w) { return w.Has(counts); }));
    CHECK(std::ranges::none_of(fixed->top.words, [&](const auto& w) { return w.Has(counts); }));
    CHECK_FALSE((fixed->plays || range->plays));
    // While he plays there: the arrow alone, and nothing of the display is taken.
    const auto out = Lay(FrameXr::Kiu::Scene::kPracticeOut, {}, 1.0f, true);
    REQUIRE(out);
    CHECK((out->panel && out->plays && out->top.words.empty()));
    CHECK(std::ranges::count_if(out->parts, [](const KM::Part& p) { return !p.asks; }) == 1);
}

TEST_CASE("menus: what isn't known has both screens", "[uprising][menus]") {
    CHECK_FALSE(Lay(11, Hub(), 1.0f));
    CHECK_FALSE(Lay(4, Hub(), 1.0f)); // another menu's models
    CHECK_FALSE(Lay(kHub, {}, 1.0f)); // not loaded yet
    Models more = Hub();
    more.push_back({false, "MenDialog", {}});
    CHECK(Lay(kHub, more, 1.0f)); // nothing of it is drawn
    more.back().meshes = {{0x99, "box"}};
    CHECK_FALSE(Lay(kHub, more, 1.0f)); // a question over it
}

namespace {

/// What of a part there is to see, on the game's screen.
struct Seen {
    const char* page;
    const char* part;
    Box box;
};
constexpr Seen kSeen[] = {
    {"questions", "dialog", {19, 21, 301, 219}},
    {"questions", "window", {-2, 8, 322, 232}},
    {"questions", "fuse", {166, 78, 300, 142}},
    {"questions", "cancel", {109, 158, 233, 212}},
    {"questions", "try", {156, 12, 306, 79}},
    {"questions", "equip", {124, 79, 290, 161}},
    {"questions", "back", {113, 166, 254, 234}},
    {"questions", "note", {12, 20, 309, 219}},
    {"questions", "pick", {29, 38, 289, 187}},
    {"questions", "buy", {11, 24, 311, 207}},
    {"questions", "sell", {10, 24, 312, 224}},
    {"title", "title", {33, 4, 301, 208}},
    {"title", "legal", {4, 210, 107, 235}},
    {"files", "board", {4, 11, 382, 187}},
    {"files", "one", {-10, 29, 116, 160}},
    {"files", "two", {118, 54, 197, 141}},
    {"files", "three", {215, 46, 313, 144}},
    {"files", "how", {186, 192, 330, 240}},
    {"files", "back", {8, 202, 37, 232}},
    {"finished", "title", {23, 8, 376, 44}},
    {"finished", "card", {85, 50, 314, 234}},
    {"finished", "pot", {0, 1, 314, 130}},
    {"finished", "again", {13, 137, 288, 161}},
    {"finished", "equip", {13, 209, 288, 231}},
    {"chapters", "back", {8, 202, 37, 232}},
    {"chapters", "gear", {218, 195, 287, 213}},
    {"chapters", "slider", {80, 213, 256, 237}},
    {"chapters", "picture", {57, 70, 357, 164}},
    {"pause", "resume", {0, 55, 148, 111}},
    {"pause", "retreat", {172, 55, 320, 111}},
    {"pause", "loot", {3, 157, 74, 193}},
    {"pause", "away", {193, 204, 320, 240}},
    {"ask", "window", {14, 16, 306, 224}},
    {"box", "window", {14, 13.5f, 306, 226.5f}},
    {"away", "away", {193, 204, 320, 240}},
    {"pause", "row4", {26, 128, 294, 158}},
    {"main", "solo", {1, 0, 212, 106}},
    {"main", "together", {125, 73, 320, 187}},
    {"main", "vault", {0, 95, 138, 188}},
    {"main", "options", {43, 176, 234, 240}},
    {"main", "street", {200, 0, 320, 81}},
    {"main", "book", {258, 181, 320, 240}},
    {"main", "ar", {213, 181, 272, 240}},
    {"main", "back", {3, 198, 51, 240}},
    {"cauldron", "bag", {147, 16, 247, 99}},
    {"cauldron", "plate", {117, 172, 255, 240}},
    {"cauldron", "pot", {70, 10, 320, 215}},
    {"cauldron", "bar", {12, 0, 306, 82}},
    {"cauldron", "go", {50, 185, 278, 240}},
    {"cauldron", "hint", {19, 8, 382, 26}},
    {"cauldron", "back", {0, 207, 34, 236}},
    {"altar", "redeem", {0, 0, 200, 106}},
    {"altar", "fuse", {148, 27, 320, 167}},
    {"altar", "convert", {0, 79, 212, 226}},
    {"altar", "gear", {112, 144, 320, 240}},
    {"altar", "back", {3, 198, 51, 240}},
    {"weapons", "list", {-20, 26, 298, 193}},
    {"weapons", "stats", {0, 22, 167, 96}},
    {"weapons", "back", {3, 198, 51, 240}},
    {"buying", "list", {8, 26, 310, 58}},
    {"buying", "stats", {265, 26, 397, 92}}, // its words: the card is a part of its own
    {"buying", "back", {3, 198, 51, 240}},
    {"fuse", "cards", {3, 3, 252, 212}},
    {"fuse", "board", {0, 0, 320, 216}},
    {"fuse", "help", {56, 216, 383, 238}},
    {"fuse", "order", {139, 218, 307, 238}},
    {"fuse", "back", {20, 218, 46, 240}},
    {"converting", "list", {2, 25, 320, 196}},
    {"converting", "stats", {0, 23, 167, 95}},
    {"converting", "back", {3, 198, 51, 240}},
    {"gear", "weapons", {0, 0, 320, 146}},
    {"gear", "powers", {98, 124, 320, 240}},
    {"gear", "back", {3, 198, 51, 240}},
    {"categories", "all", {54, 2, 190, 52}},
    {"categories", "blade", {177, 2, 313, 52}},
    {"categories", "staff", {54, 35, 190, 85}},
    {"categories", "claws", {177, 35, 313, 85}},
    {"categories", "bow", {54, 68, 190, 118}},
    {"categories", "palm", {177, 68, 313, 118}},
    {"categories", "club", {54, 101, 190, 151}},
    {"categories", "cannon", {177, 101, 313, 151}},
    {"categories", "orbitars", {54, 134, 190, 184}},
    {"categories", "arm", {177, 134, 313, 184}},
    {"categories", "back", {3, 198, 51, 240}},
    {"practice", "air", {0, 0, 277, 105}},
    {"practice", "land", {60, 104, 320, 211}},
    {"practice", "gear", {34, 179, 296, 240}},
    {"practice", "back", {3, 198, 51, 240}},
    {"powers", "board", {0, 0, 320, 240}},
    {"powers", "list", {147, 26, 307, 177}},
    {"powers", "back", {6, 205, 38, 238}},
    {"powerset", "board", {0, 0, 320, 240}},
    {"powerset", "list", {147, 26, 307, 177}},
    {"powerset", "back", {6, 205, 38, 238}},
    {"options", "controls", {68, 0, 320, 102}},
    {"options", "volume", {12, 84, 257, 186}},
    {"options", "other", {107, 155, 320, 240}},
    {"options", "back", {3, 198, 51, 240}},
    {"controls", "config", {1, 12, 319, 78}},
    {"controls", "reticle", {1, 72, 319, 138}},
    {"controls", "more", {1, 132, 319, 198}},
    {"controls", "back", {3, 198, 51, 240}},
    {"volume", "sliders", {0, 0, 320, 193}},
    {"volume", "gallery", {106, 192, 320, 240}},
    {"volume", "back", {3, 198, 51, 240}},
    {"other", "profile", {1, 0, 319, 62}},
    {"other", "subtitles", {1, 57, 319, 123}},
    {"other", "spotpass", {1, 118, 319, 184}},
    {"other", "back", {3, 198, 51, 240}},
    {"reticle", "air", {8, 25, 168, 179}},
    {"reticle", "land", {156, 25, 316, 179}},
    {"reticle", "back", {3, 198, 51, 240}},
    {"config", "steps", {2, 1, 306, 213}},
    {"config", "back", {0, 216, 28, 240}},
    {"buttons", "map", {-2, 1, 326, 211}},
    {"buttons", "panel", {3, 45, 397, 180}},
    {"buttons", "keys", {27, 219, 217, 240}},
    {"buttons", "ok", {218, 205, 320, 240}},
    {"buttons", "back", {0, 216, 28, 240}},
    {"subtitles", "upper", {1, 68, 179, 134}},
    {"subtitles", "lower", {1, 139, 179, 205}},
    {"subtitles", "off", {181, 104, 319, 170}},
    {"vault", "idols", {19, 0, 157, 107}},
    {"vault", "music", {165, 0, 305, 107}},
    {"vault", "portrait", {0, 104, 111, 191}},
    {"vault", "offering", {105, 106, 216, 191}},
    {"vault", "toss", {210, 104, 320, 191}},
    {"vault", "records", {105, 188, 258, 240}},
    {"vault", "ar", {264, 201, 309, 239}},
    {"vault", "back", {3, 198, 51, 240}},
    {"records", "rows", {5, 6, 291, 207}},
    {"records", "back", {11, 212, 42, 240}},
    {"music", "rows", {47, 4, 294, 233}},
    {"music", "back", {4, 206, 42, 239}},
    {"portrait", "board", {24, 5, 378, 240}},
    {"portrait", "done", {18, 75, 281, 194}},
    {"portrait", "back", {3, 198, 51, 240}},
    {"idols", "panel", {0, 2, 316, 230}},
    {"idols", "ar", {268, 205, 314, 240}},
    {"idols", "back", {4, 206, 42, 240}},
    {"offering", "board", {30, 84, 290, 176}},
    {"offering", "total", {8, 184, 392, 240}},
    {"toss", "count", {0, 6, 145, 66}},
    {"toss", "bowl", {50, 71, 250, 152}},
    {"won", "bowl", {50, 71, 250, 152}},
    {"won", "back", {3, 198, 51, 240}},
    {"toss", "back", {3, 198, 51, 240}},
    {"hunt", "text", {142, 45, 391, 182}},
    {"hunt", "board", {9, 0, 306, 216}},
    {"hunt", "count", {255, 212, 318, 235}},
    {"hunt", "back", {0, 210, 32, 240}},
    {"together", "far", {3, 18, 280, 114}},
    {"together", "near", {29, 104, 306, 190}},
    {"together", "gear", {165, 182, 317, 239}},
    {"together", "show", {146, 0, 320, 30}},
    {"together", "stats", {5, 20, 397, 202}},
    {"together", "back", {3, 198, 51, 240}},
    {"profile", "card", {5, 17, 309, 179}},
    {"profile", "back", {3, 198, 51, 240}},
    {"practicepause", "out", {1, 0, 48, 41}},
    {"practicepause", "resume", {75, 55, 243, 111}},
    {"practicepause", "options", {26, 119, 294, 149}},
    {"practicepause", "away", {193, 204, 320, 240}},
    {"adjust", "sliders", {2, -3, 318, 69}},
    {"adjust", "field", {42, 70, 278, 188}},
    {"adjust", "invert", {1, 171, 223, 239}},
    {"adjust", "ok", {218, 185, 320, 240}},
    {"adjust", "note", {292, 163, 318, 183}},
    {"pausemore", "rows", {26, 34, 294, 172}},
    {"pausemore", "back", {2, 197, 49, 238}},
    {"pausevolume", "rows", {21, 27, 301, 180}},
    {"pausevolume", "back", {16, 177, 63, 218}},
    {"pauseconfig", "title", {4, 3, 321, 42}},
    {"pauseconfig", "cards", {0, 39, 319, 216}},
    {"pauseconfig", "back", {0, 216, 27, 240}},
    {"pausebuttons", "map", {23, 2, 315, 210}},
    {"pausebuttons", "ok", {217, 209, 320, 240}},
    {"pausebuttons", "reset", {28, 219, 126, 241}},
    {"pausebuttons", "back", {0, 216, 27, 240}},
#include "uprising_vr/tests/seen_lists.inc"
#include "uprising_vr/tests/seen_match.inc"
#include "uprising_vr/tests/seen_results.inc"
#include "uprising_vr/tests/seen_rooms.inc"
#include "uprising_vr/tests/seen_street.inc"
};
/// How much of the smaller of two boxes the other has.
float Shared(const Box& a, const Box& b) {
    const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
    const float h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    const auto area = [](const Box& c) { return (c.x1 - c.x0) * (c.y1 - c.y0); };
    return w <= 0.0f || h <= 0.0f ? 0.0f : w * h / std::min(area(a), area(b));
}
/// These lie on another.
constexpr std::pair<const char*, const char*> kTogether[] = {
    {"pot", "count"}, {"board", "list"}};

} // namespace

TEST_CASE("menus: every page's parts are in the picture, none over another", "[uprising][menus]") {
    std::vector<std::string> wrong;
    const auto pages = ReadLayouts(OwnLayouts(), &wrong);
    CHECK(wrong == std::vector<std::string>{});
    for (const float wide : kShapes) {
        for (const PageLayout& page : pages) {
            CAPTURE(wide, page.title);
            std::vector<std::pair<std::string, Box>> at;
            for (const Seen& s : kSeen) {
                if (page.title != s.page) {
                    continue;
                }
                const auto part = std::ranges::find(page.parts, s.part, &PageLayout::Part::name);
                CAPTURE(s.part);
                REQUIRE(part != page.parts.end());
                const Box b = Placed(part->In(wide), s.box);
                CHECK(b.x0 >= -2.5f);
                CHECK(b.y0 >= -2.5f);
                CHECK(b.x1 <= 400.0f * wide + 2.5f);
                CHECK(b.y1 <= 242.5f);
                if (page.menu == kQuestions) { // one at a time, in the middle
                    CHECK(0.5f * (b.x0 + b.x1) == Approx(200.0f * wide).margin(1));
                    // Answers one under the other are parts of their own.
                    static constexpr std::string_view kAnswers[] = {"fuse", "cancel", "try", "equip",
                                                                    "back"};
                    if (std::ranges::find(kAnswers, s.part) == std::end(kAnswers)) {
                        CHECK(0.5f * (b.y0 + b.y1) == Approx(120.0f).margin(1));
                    }
                    CHECK(part->asks);
                    continue;
                }
                for (const auto& [other, box] : at) {
                    CAPTURE(other);
                    const bool together = std::ranges::any_of(kTogether, [&](const auto& t) {
                        return t.first == other && t.second == std::string_view{s.part};
                    });
                    CHECK((together || Shared(b, box) < 0.34f));
                }
                at.emplace_back(s.part, b);
            }
            CHECK((page.title == "hub" || page.title == "continue" || page.menu == kFloating ||
                   page.menu == kFloatingCounts || page.menu == FrameXr::Kiu::Scene::kPracticeOut ||
                   page.menu == kQuestions || !at.empty()));
        }
    }
}

// Pointing at a part with an id is a touch on its middle, so nothing of a second button may be in
// it: neither its model nor its words.
TEST_CASE("menus: a part with an id holds one button", "[uprising][menus]") {
    std::vector<std::string> wrong;
    const auto pages = ReadLayouts(OwnLayouts(), &wrong);
    CHECK(wrong == std::vector<std::string>{});
    for (const PageLayout& page : pages) {
        CAPTURE(page.menu, page.title);
        for (std::size_t i = 0; i < page.parts.size(); ++i) {
            const auto& part = page.parts[i];
            if (!part.id) {
                continue;
            }
            CAPTURE(part.name);
            std::vector<std::string> models;
            for (const auto& mesh : page.meshes) {
                if (mesh.part == static_cast<int>(i) &&
                    std::ranges::find(models, mesh.model) == models.end()) {
                    models.push_back(mesh.model);
                }
            }
            CHECK(models.size() <= 1);
            for (const auto& words : page.words) {
                if (words.at.part != static_cast<int>(i)) {
                    continue;
                }
                for (const auto& other : page.parts) {
                    if (other.id && other.id != part.id) {
                        CAPTURE(other.name);
                        CHECK_FALSE(words.at.from.Has(other.from));
                    }
                }
            }
        }
    }
}

TEST_CASE("menus: a line for the top screen's models leaves the bottom's alone",
          "[uprising][menus]") {
    const auto pages = ReadLayouts("page 7\npart it 0 0 0 0 1 c\ntop * * it\n");
    REQUIRE(pages.size() == 1);
    std::string missing;
    CHECK(pages[0].For({{true, "Figure", {{0x10, "body"}}}}, 1.0f, &missing));
    CHECK(missing.empty());
    CHECK_FALSE(pages[0].For({{false, "Box", {{0x11, "lid"}}}}, 1.0f, &missing));
    CHECK(missing == "Box lid");
}

TEST_CASE("menus: a page is only the one its models say", "[uprising][menus]") {
    const auto pages = ReadLayouts("page 7 ask\npart it 0 0 0 0 1 c\nneed Window\nwithout Bo*\n"
                                   "mesh * * it\n");
    REQUIRE(pages.size() == 1);
    const FrameXr::Kiu::Scene::Model window{false, "Window", {{0x10, "body"}}};
    CHECK(pages[0].For({window}, 1.0f));
    CHECK(pages[0].For({window, {false, "Book", {}}}, 1.0f));
    CHECK_FALSE(pages[0].For({window, {false, "Book", {{0x11, "lid"}}}}, 1.0f));
    CHECK_FALSE(pages[0].For({{false, "Lamp", {{0x12, "lid"}}}}, 1.0f));
}

TEST_CASE("menus: a part that is there only with another, or without it", "[uprising][menus]") {
    std::vector<std::string> wrong;
    const auto pages = ReadLayouts("page 7\npart set 0 0 4 0 0.5 c\npart rows 0 0 4 0 0.5 c\n"
                                   "part about 0 0 0 0 1 c\nwith set rows\nunless set about\n"
                                   "mesh * * set\nwith set lid\n",
                                   &wrong);
    CHECK(wrong.size() == 1); // no such part
    REQUIRE(pages.size() == 1);
    const auto table = pages[0].For({{false, "Box", {{0x10, "lid"}}}}, 1.0f);
    REQUIRE(table);
    const auto there = [&](const std::vector<KM::Shape>* last) {
        std::string s;
        for (const KM::Part& p : table->parts) {
            s += KM::There(p, last, 1.0f) ? '1' : '0';
        }
        return s;
    };
    CHECK(there(nullptr) == "101");
    const std::vector<KM::Shape> in{{0, {{10, 10}, {40, 10}, {10, 40}}}};
    CHECK(there(&in) == "110");
    const std::vector<KM::Shape> beside{{0, {{-90, 10}, {-60, 10}, {-90, 40}}},
                                        {0, {{900, 10}, {960, 10}, {900, 40}}}};
    CHECK(there(&beside) == "101");
    CHECK(KM::InPicture(beside, 0, 2.4f)); // a wide one has it
}

TEST_CASE("menus: a row's pieces have their own distance, and one line", "[uprising][menus]") {
    KM::Part part;
    part.place = {0.5f, {10, 20}};
    part.apart = 1.0f;
    part.lines_from = 13;
    part.lines = 92;
    const auto put = [&](KM::Point middle) {
        KM::Place p = part.place;
        const KM::Point shift = part.Shift(middle);
        p.at = {p.at.x + shift.x, p.at.y + shift.y};
        return p.To(middle);
    };
    const auto one = put({75, 59}), two = put({155, 151}), far = put({155, 1000});
    CHECK(two.x - one.x == Approx(80));
    CHECK(two.y == Approx(one.y));
    CHECK(far.y == Approx(520)); // put away by the game, it stays away
}

TEST_CASE("menus: a press on nothing", "[uprising][menus]") {
    KM::Table table;
    table.parts.push_back({.place = {1.0f, {5, 0}}, .bottom = true, .touch = true, .rest = true});
    const std::vector<KM::Shape> shapes{{0, {{0, 0}, {30, 0}, {0, 30}}, {3, 0}}};
    KM::Point p{300, 200}, shift;
    CHECK(KM::PartAt(table, shapes, p, &shift) == 0);
    CHECK(shift == KM::Point{3, 0});
    CHECK(p.x == Approx(10));
    table.parts[0].rest = false;
    p = {300, 200};
    CHECK(KM::PartAt(table, shapes, p, &shift) == KM::kLeave);
}

// The game parks a window left of its screen: its part's clip hides it, and in the picture it lies
// over the arrow back (Convert to Hearts).
TEST_CASE("menus: what a part clips away takes no press", "[uprising][menus]") {
    KM::Table table;
    table.parts.push_back({.place = {1.0f, {0, 0}}, .bottom = true, .touch = true}); // the arrow
    table.parts.push_back({.place = {1.0f, {500, 0}}, // the window, parked at -500
                           .bottom = true,
                           .touch = true,
                           .clip = {0, 0, 320, 240}});
    const std::vector<KM::Shape> shapes{{0, {{0, 150}, {50, 150}, {0, 200}}},
                                        {1, {{0, 100}, {300, 100}, {0, 230}}}}; // drawn later
    KM::Point p{10, 160}, shift;
    CHECK(KM::PartAt(table, shapes, p, &shift) == 0);
    table.parts[1].clip = {}; // shown, it would be uppermost
    p = {10, 160};
    CHECK(KM::PartAt(table, shapes, p, &shift) == 1);
}

TEST_CASE("menus: a part's own point of touch is read", "[uprising][menus]") {
    const auto pages =
        ReadLayouts("page 3\npart gear 0 0 0 0 1 c id=1 press=290,222\npart it 0 0 0 0 1 c\n");
    REQUIRE(pages.size() == 1);
    CHECK(pages[0].parts[0].press == KM::Point{290, 222});
    CHECK(pages[0].parts[1].press.x < 0.0f);
}

TEST_CASE("menus: quads without a model go by their box", "[uprising][menus]") {
    KM::Words words{{0, 100, 320, 150}, 0};
    CHECK(words.Has({10, 110, 30, 140}));
    CHECK_FALSE(words.Has({10, 90, 30, 140}));
    CHECK_FALSE(words.Has({-1, 100, 320, 150}));
    words.whole = true;
    CHECK_FALSE(words.Has({10, 110, 30, 140}));
    CHECK(words.Has({0, 102, 320, 150}));
}

TEST_CASE("menus: words seen go to their part", "[uprising][menus]") {
    struct Word {
        const char* page;
        bool top;
        Box quad;
        const char* part; ///< null: not drawn
    };
    constexpr Word kWords[] = {
        // a list scrolled: the head's own, and the row's behind it
        {"nearby", false, {172, 5.1f, 179, 20.1f}, "head"},
        {"nearby", false, {171, -2.9f, 180, 15.1f}, nullptr},
        {"nearby", false, {29, -6.9f, 34, 5.1f}, nullptr},
        {"nearby", false, {29, 7.1f, 36, 22.1f}, nullptr},
        {"nearby", false, {29, 49.1f, 36, 64.1f}, "list"},
        {"friends", false, {29, 7.1f, 36, 22.1f}, nullptr},
        // the set's name, before a room and in it, and the rules' second line
        {"room", true, {124, 31.1f, 137, 52.1f}, "card"},
        {"room", true, {124, 55, 137, 76}, "card"},
        {"room", true, {60, 22, 70, 40}, "info"},
        // the sort's name, French
        {"weapons", false, {171, 1.1f, 180, 19.1f}, "row"},
        {"weapons", false, {282, 1.1f, 288, 19.1f}, "row"},
        // the match's pause: the band behind Options' rows
        {"roompause", false, {0, 61, 320, 145}, "listband"},
    };
    const auto pages = ReadLayouts(OwnLayouts());
    for (const Word& w : kWords) {
        CAPTURE(w.page, w.quad.x0, w.quad.y0);
        const auto page = std::ranges::find(pages, w.page, &PageLayout::title);
        REQUIRE(page != pages.end());
        const auto it = std::ranges::find_if(page->words, [&](const PageLayout::Words& line) {
            return line.top == w.top && line.at.Has(w.quad);
        });
        REQUIRE(it != page->words.end());
        if (!w.part) {
            CHECK(it->at.part == KM::kDrop);
        } else {
            REQUIRE(it->at.part >= 0);
            CHECK(page->parts[it->at.part].name == w.part);
        }
    }
}

TEST_CASE("menus: a press on a file's name is on its book", "[uprising][menus]") {
    const auto pages = ReadLayouts(OwnLayouts());
    const auto page = std::ranges::find(pages, "files", &PageLayout::title);
    REQUIRE(page != pages.end());
    const auto part = [&](std::string_view name) {
        const auto it = std::ranges::find(page->parts, name, &PageLayout::Part::name);
        REQUIRE(it != page->parts.end());
        return static_cast<int>(it - page->parts.begin());
    };
    const Box name{40, 120, 60, 135}; // on book I
    const auto words = std::ranges::find_if(
        page->words, [&](const PageLayout::Words& line) { return !line.top && line.at.Has(name); });
    REQUIRE(words != page->words.end());
    const int names = part("names"), one = part("one");
    CHECK(words->at.part == names);
    CHECK(page->parts[names].still);
    KM::Table table;
    table.parts.resize(page->parts.size());
    table.parts[one] = {.bottom = true, .touch = true};
    table.parts[names] = {.bottom = true, .touch = !page->parts[names].still};
    const std::vector<KM::Shape> shapes{{one, {{0, 0}, {300, 0}, {0, 300}}},
                                        {names, {{40, 60}, {80, 60}, {40, 90}}}};
    KM::Point p{45, 65};
    CHECK(KM::PartAt(table, shapes, p) == one);
}

TEST_CASE("menus: a question is alone in the middle, whatever the page", "[uprising][menus]") {
    const auto asks = [](const Table& t, int part) { return part >= 0 && t.parts[part].asks; };
    Models with = Hub();
    with.push_back({false, "MenCmnWindowBt0000", {{0x90, "BG_1"}, {0x91, "BG"}}});
    const auto window = Lay(kHub, with, 1.0f);
    REQUIRE(window);
    CHECK(asks(*window, window->bottom.PartOf(0x91)));
    CHECK(window->parts[window->bottom.PartOf(0x91)].touch);
    CHECK_FALSE(asks(*window, window->bottom.PartOf(0x20)));
    CHECK(window->unknown == KM::kLeave);
    // The game's 2D box, on a page that has no line for it.
    const Box dim{0, 0, 320, 240};
    const auto told = [&](const Table& t) {
        const auto it =
            std::ranges::find_if(t.bottom.words, [&](const auto& w) { return w.Has(dim); });
        return it == t.bottom.words.end() ? KM::kLeave : it->asks;
    };
    CHECK(told(*Lay(kHub, Hub(), 1.0f)) == KM::kLeave);
    const auto dialog = Lay(kHub, Hub(), 1.0f, false, true);
    CHECK(asks(*dialog, told(*dialog)));
    // And on one that has: its own part isn't used.
    const auto pause = Lay(FrameXr::Kiu::Scene::kPauseAsk, {}, 1.0f, false, true);
    CHECK(asks(*pause, told(*pause)));
    // A model nobody knows, once asked for.
    Models more = Hub();
    more.push_back({false, "MenDialog", {{0x99, "box"}}});
    const auto any = Lay(kHub, more, 1.0f, false, false, true);
    REQUIRE(any);
    CHECK(any->unknown != KM::kLeave);
    CHECK(any->bottom.PartOf(0x99) == any->unknown);
    CHECK(asks(*any, any->unknown));
    CHECK_FALSE(Lay(99, more, 1.0f, false, false, true)); // nor a page nobody has
}

TEST_CASE("menus: under a question nothing is touched", "[uprising][menus]") {
    KM::Table table;
    table.parts.push_back({.bottom = true, .touch = true, .rest = true});
    table.parts.push_back({.bottom = true, .touch = true, .asks = true});
    std::vector<KM::Shape> shapes{{0, {{0, 0}, {300, 0}, {0, 300}}}};
    KM::Point p{10, 10};
    CHECK(KM::Asks(table, shapes) == KM::kLeave);
    CHECK(KM::PartAt(table, shapes, p) == 0);
    shapes.push_back({1, {{200, 100}, {240, 100}, {200, 140}}});
    CHECK(KM::Asks(table, shapes) == 1);
    CHECK(KM::PartAt(table, shapes, p) == KM::kLeave);
    p = {350, 230};
    CHECK(KM::PartAt(table, shapes, p) == KM::kLeave); // nor the part for a press on nothing
    p = {205, 105};
    CHECK(KM::PartAt(table, shapes, p) == 1);
    CHECK(KM::Beside({320, 10, 400, 90}, 320));
    CHECK_FALSE(KM::Beside({319, 10, 400, 90}, 320));
    CHECK(KM::IsPaper({29, 31, 291, 209}));
    CHECK(KM::IsPaper({19, 31, 29, 209}));         // its side
    CHECK_FALSE(KM::IsPaper({45, 150, 145, 184})); // an answer
    CHECK_FALSE(KM::IsPaper({60, 80, 70, 95}));    // a letter
    CHECK(KM::AskLeaves(0) == 1.0f);
    CHECK(KM::AskLeaves(1) > KM::AskLeaves(2));
    CHECK(KM::AskLeaves(KM::kAskComes) == Approx(KM::kAskLeaves));
    CHECK(KM::AskLeaves(1000) == Approx(KM::kAskLeaves));
    CHECK(KM::AskLeaves(KM::kAskComes, 0.1f) == Approx(0.1f));
}

TEST_CASE("menus: a question's own words, paper and lines", "[uprising][menus]") {
    KM::Table table;
    table.parts.resize(4);
    table.parts[0].family = table.parts[1].family = 0; // two answers of one, and another's
    table.parts[2].family = 2;
    table.asked = {{{-1, -1, 321, 148}, 0}, {{-1, 148, 321, 241}, 1}, {{-1, -1, 321, 79}, 2}};
    CHECK(table.AskedPart(1, {200, 100, 210, 115}) == 0);
    CHECK(table.AskedPart(0, {200, 180, 210, 195}) == 1);
    CHECK(table.AskedPart(2, {200, 20, 210, 35}) == 2);
    CHECK(table.AskedPart(3, {200, 20, 210, 35}) == 3); // it has no lines

    CHECK(KM::OfPaper({13, 15, 31, 33}));
    CHECK(KM::OfPaper({289, 207, 307, 225}));
    CHECK(KM::OfPaper({29, 31, 291, 209}));
    CHECK_FALSE(KM::OfPaper({25, 70, 33, 85}));   // a line's first letter
    CHECK_FALSE(KM::OfPaper({45, 150, 53, 158})); // an answer's corner
    CHECK(KM::Wider(19, 14) == 5);
    CHECK(KM::Wider(301, 14) == 315);
    CHECK(KM::IsLine({83, 180, 273, 184}));
    CHECK_FALSE(KM::IsLine({29, 174, 91, 224}));

    KM::TextLines lines;
    const auto text = [&](float x, float y, int letters) {
        for (int i = 0; i < letters; ++i) {
            lines.Add({x + 10 * static_cast<float>(i), y, x + 10 * static_cast<float>(i) + 9, y + 15});
        }
    };
    text(25, 70, 20); // to 224
    text(25, 90, 5);
    text(80, 160, 3), text(220, 160, 3); // No, Yes
    lines.Add({250, 190, 262, 200});     // an arrow
    CHECK(lines.Off({25, 70, 34, 85}) == 0);
    lines.Done();
    CHECK(lines.Off({25, 70, 34, 85}) == Approx(35.5f));
    CHECK(lines.Off({100, 68, 109, 83}) == Approx(35.5f)); // of another sheet
    CHECK(lines.Off({45, 90, 54, 105}) == Approx(110.5f));
    CHECK(lines.Off({80, 160, 89, 175}) == 0);
    CHECK(lines.Off({250, 190, 262, 200}) == 0);
    lines.Done();
    CHECK(lines.Off({25, 70, 34, 85}) == 0);

    struct Vertex {
        KM::Point at, uv;
    };
    const auto mix = [](const Vertex& a, const Vertex& b, float t) {
        const auto of = [t](KM::Point p, KM::Point q) {
            return KM::Point{p.x + t * (q.x - p.x), p.y + t * (q.y - p.y)};
        };
        return Vertex{of(a.at, b.at), of(a.uv, b.uv)};
    };
    const Vertex a{{0, 0}, {0, 0}}, b{{100, 0}, {1, 0}}, c{{100, 100}, {1, 1}}, d{{0, 100}, {0, 1}};
    const Vertex paper[] = {a, b, c, a, c, d};
    const auto out = KM::EvenOut(
        paper, 6, {20, 30, 80, 70}, [](const Vertex& v) { return v.at; }, mix,
        [](const Vertex& v) { return v.uv; }, [](Vertex& v, KM::Point uv) { v.uv = uv; });
    float area = 0;
    for (std::size_t i = 0; i + 3 <= out.size(); i += 3) {
        const KM::Point p = out[i].at, q = out[i + 1].at, r = out[i + 2].at;
        const KM::Point middle{(p.x + q.x + r.x) / 3, (p.y + q.y + r.y) / 3};
        area += 0.5f * std::abs((q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y));
        for (std::size_t k = i; k < i + 3; ++k) {
            const bool in = KM::Box{20, 30, 80, 70}.Has(middle);
            CHECK(out[k].uv.x == Approx(in ? 0.2f : out[k].at.x / 100).margin(1e-4));
            CHECK(out[k].uv.y == Approx(in ? 0.3f : out[k].at.y / 100).margin(1e-4));
        }
    }
    CHECK(area == Approx(10000.0f));

    CHECK(KM::AtEdge({312, 0, 400, 48}, 400));
    CHECK_FALSE(KM::AtEdge({382, 14, 395, 30}, 400));
    struct Faded {
        KM::Point at;
        float there = 1;
    };
    const Faded corner[] = {{{312, 0}}, {{400, 0}}, {{400, 48}}, {{312, 0}}, {{400, 48}}, {{312, 48}}};
    for (const Faded& v : KM::SoftEdge(
             corner, 6, {312, 0, 400, 48}, 400, [](const Faded& f) { return f.at; },
             [](const Faded& p, const Faded& q, float t) {
                 return Faded{{p.at.x + t * (q.at.x - p.at.x), p.at.y + t * (q.at.y - p.at.y)}};
             },
             [](Faded& f, float there) { f.there = there; })) {
        const float up = std::min(1.0f, v.at.y / KM::kSoftEdge);
        const float right = std::min(1.0f, (400 - v.at.x) / KM::kSoftEdge);
        CHECK(v.there == Approx(up * right).margin(1e-3));
    }
}

TEST_CASE("menus: a question's words go to its part", "[uprising][menus]") {
    std::vector<std::string> wrong;
    const auto pages = ReadLayouts("page 7\npart veil 0 0 0 0 1 w\npart ask 0 0 0 0 1 c\n"
                                   "words bottom -1 -1 321 241 veil asks ask\n"
                                   "words bottom 0 0 9 9 ask\n",
                                   &wrong);
    CHECK(wrong.empty());
    REQUIRE(pages.size() == 1);
    const auto table = pages[0].For({}, 1.0f);
    REQUIRE(table);
    REQUIRE(table->bottom.words.size() == 2);
    CHECK(table->bottom.words[0].whole);
    CHECK(table->bottom.words[0].part == 0);
    CHECK(table->bottom.words[0].asks == 1);
    CHECK(table->bottom.words[1].asks == KM::kLeave);
    ReadLayouts("page 7\npart veil 0 0 0 0 1 w\nwords bottom 0 0 9 9 veil asks none\n", &wrong);
    CHECK(wrong.size() == 1);
}

TEST_CASE("menus: a tile stays half a texel inside its picture", "[uprising][menus]") {
    KM::Point uv[3]{{0.0f, 0.5f}, {0.25f, 0.5f}, {0.25f, 0.505f}}; // 64 texels across, one down
    KM::InTile(uv, 256, 256);
    CHECK(uv[0].x * 256 == Approx(0.5f));
    CHECK(uv[1].x * 256 == Approx(63.5f));
    CHECK(uv[2].x == uv[1].x);
    CHECK(uv[1].y == 0.5f); // one colour's or a border's texel is left
    CHECK(uv[2].y == 0.505f);
}

TEST_CASE("menus: a part's tiles and its row are read", "[uprising][menus]") {
    const auto pages =
        ReadLayouts("page 4 x\npart a 0 0 0 0 1 w tiles row=0.5 fine\npart b 0 0 0 0 1 w\n");
    REQUIRE(pages.size() == 1);
    const auto table = pages[0].For({}, 1.0f, nullptr);
    REQUIRE(table->parts.size() == 2);
    CHECK(table->parts[0].tiles);
    CHECK(table->parts[0].fine);
    CHECK_FALSE(table->parts[1].fine);
    CHECK(table->parts[0].row == 0.5f);
    CHECK_FALSE(table->parts[1].tiles);
    CHECK(table->parts[1].row < 0.0f);
}

TEST_CASE("menus: a press stays on its part", "[uprising][menus]") {
    KM::g_live.Set(Lay(kHub, Hub(), 1.0f));
    const auto table = KM::g_live.Get();
    const int range = table->bottom.PartOf(0x21);
    KM::g_live.SetShapes(std::make_shared<const std::vector<KM::Shape>>(
        std::vector<KM::Shape>{{range, {{90, 170}, {120, 170}, {90, 220}}},
                               {range, {{90, 400}, {120, 400}, {90, 420}}}})); // off its screen
    uint32_t id = 0;
    const auto on = TouchAt(95, 180, false, &id);
    REQUIRE(on);
    CHECK(id == 0x94CE5E14);
    const auto back = table->parts[range].place.To({on->first * 320, on->second * 240});
    CHECK(back.x == Approx(105)); // a button: its middle, not its edge
    CHECK(back.y == Approx(195));
    CHECK(TouchAt(110, 180, true)->first > on->first); // dragged, off its triangle
    CHECK(TouchAt(-500, 900, true));                   // as far as the game's screen goes
    CHECK_FALSE(TouchAt(300, 100, false));
    const auto first = *TouchAt(95, 180, false);
    for (const float x : {97.0f, 91.0f, 101.0f}) { // a hand that shakes is no drag
        CHECK(*TouchAt(x, 183, true, nullptr, 8) == first);
    }
    const auto far = *TouchAt(108, 180, true, nullptr, 8);
    CHECK(far.first == Approx(TouchAt(108, 180, true)->first));
    CHECK(TouchAt(96, 180, true, nullptr, 8)->first > first.first); // and from there on it follows
    KM::g_live.Set(Lay(kHub, Hub(), 1.0f));                         // its models in another order
    CHECK(TouchAt(95, 180, false));
    KM::g_live.Set(Lay(kHub, Hub(), 1.5f));
    CHECK_FALSE(TouchAt(95, 180, false));
    KM::g_live.Set(nullptr);
    CHECK_FALSE(TouchAt(95, 180, false));
}

TEST_CASE("menus: the window stays as it is through the dark after a menu", "[uprising][menus]") {
    Keeper keeper;
    const Picture hub{.wide = 1.4f, .parts = true, .page = kHub}, other{.page = 11}, dark{};
    CHECK_FALSE(keeper.Update(hub, true, true));
    CHECK_FALSE(keeper.Update(dark, true, true));
    CHECK(keeper.Update(other, true, true));
    CHECK(keeper.Update(dark, true, true));
    CHECK_FALSE(keeper.Update(hub, true, false));
    for (int i = 1; i < Keeper::kHoldVBlanks; ++i) {
        CHECK_FALSE(keeper.Update(dark, true, true));
    }
    CHECK(keeper.Update(dark, true, true)); // not for good: something may be on the bottom screen
    CHECK_FALSE(keeper.Update(other, false, true)); // Both Screens: the player's own layout
    // A battle whose bottom screen nobody knows: at once, not after a while.
    CHECK_FALSE(keeper.Update({.battle = true, .parts = true}, true, true));
    CHECK(keeper.Update({.battle = true, .below = true}, true, false));
    CHECK_FALSE(keeper.Update({.battle = true, .parts = true}, true, true));
}

TEST_CASE("menus: a page over what the game has there", "[uprising][menus]") {
    // Retreat's question over the pause: the backdrop, the pause's dim, its Options, the question's
    // dim, its words (0), one of them where Options was.
    KM::Table t;
    t.last = true;
    const KM::Box all{0, 0, 320, 240}, options{26, 119, 294, 149}, word{57, 124, 66, 143};
    KM::Under under;
    const auto picture = [&](bool known) {
        CHECK(under.Of(t, KM::kDrop, all) == KM::kLeave);
        CHECK(under.Of(t, KM::kDrop, all) == KM::kLeave);
        CHECK(under.Of(t, 0, options) == KM::kLeave);
        CHECK_FALSE(under.Ready(t));
        CHECK(under.Of(t, KM::kDrop, all) == (known ? KM::kDrop : KM::kLeave));
        CHECK(under.Ready(t) == known);
        CHECK(under.Of(t, 0, word) == (known ? 0 : KM::kLeave));
        under.Done();
    };
    picture(false);
    picture(true);
    picture(true);
    t.last = false; // any other page
    CHECK(under.Of(t, 0, options) == 0);
    CHECK(under.Ready(t));
}

TEST_CASE("menus: a part's words in several clips", "[uprising][menus]") {
    std::vector<std::string> wrong;
    const auto pages = ReadLayouts("page 7\n"
                                   "part band 0 0 0 0 1 c clip=1,2,3,4 clip=5,2,6,4 again=10,3\n"
                                   "last\n",
                                   &wrong);
    CHECK(wrong.empty());
    REQUIRE(pages.size() == 1);
    CHECK(pages[0].last);
    const auto& p = pages[0].parts[0];
    CHECK(p.clip.y0 == 2.0f);
    REQUIRE(p.more.size() == 5);
    CHECK(p.more[0].x0 == 5.0f);
    CHECK(p.more[1].y0 == 12.0f);
    CHECK(p.more[4].x0 == 5.0f);
    CHECK(p.more[4].y1 == 24.0f);
}

TEST_CASE("menus: both screens are whole and as large as each other", "[uprising][menus]") {
    for (const auto& [w, h] :
         {std::pair{1280u, 720u}, {2560u, 1080u}, {800u, 480u}, {600u, 900u}}) {
        CAPTURE(w, h);
        const auto l = BothScreens(w, h);
        const auto &t = l.top_screen, &b = l.bottom_screen;
        CHECK(l.bottom_screen_enabled);
        CHECK(std::abs(static_cast<int>(t.GetHeight()) - static_cast<int>(b.GetHeight())) <= 1);
        CHECK(static_cast<float>(t.GetWidth()) / t.GetHeight() ==
              Approx(400.0f / 240).epsilon(.01));
        CHECK(static_cast<float>(b.GetWidth()) / b.GetHeight() ==
              Approx(320.0f / 240).epsilon(.01));
        CHECK((t.right <= b.left || t.bottom <= b.top));
        CHECK(std::max(t.right, b.right) <= w);
        CHECK(std::max(t.bottom, b.bottom) <= h);
        CHECK((t.left <= 1 || t.top <= 1)); // as large as fits
    }
}

namespace {
/// The game: a press outlines, on what is outlined its end picks. It looks once a picture.
struct Game {
    static constexpr int kPicture = 234 / 30 + 1;
    Pointer pointer;
    Pointer::In in{.outlined = 1};
    uint32_t began = 0, picked = 0;
    int taps = 0, picks = 0, reading = 0;
    int next = 0; ///< the page a pick opens; there's a part at the same place there too
    void Run(int readings) {
        for (int i = 0; i < readings; ++i) {
            const Touch t = pointer.Update(in);
            if (++reading % kPicture != 0) {
                continue;
            }
            if (t.pressed && !was) {
                ++taps;
                began = in.outlined == in.under ? in.under : 0;
                in.outlined = in.under;
            } else if (!t.pressed && was) {
                picked = began;
                picks += began != 0 ? 1 : 0;
                if (began != 0 && next != 0) {
                    in.page = std::exchange(next, 0);
                    in.outlined = 1;
                }
            }
            was = t.pressed;
        }
    }
    void Click(int readings) {
        in.touch = {in.x, in.y, true};
        Run(readings);
        in.touch = {};
        Run(kPicture);
    }
    bool was = false;
};
} // namespace

TEST_CASE("menus: pointing outlines, a click picks", "[uprising][menus]") {
    Game g;
    g.in.x = g.in.y = 0.5f;
    g.Run(100);
    CHECK(g.taps == 0);
    g.in.under = 2;
    g.Run(200);
    CHECK(g.taps == 1); // once
    CHECK(g.in.outlined == 2);
    CHECK(g.picked == 0);
    g.in.outlined = 3; // the pad went on
    g.Run(200);
    CHECK(g.taps == 1);
    g.in.outlined = 2;
    g.Click(30);
    CHECK(g.picked == 2);
    g.Run(300);
    CHECK(g.taps == 2);
}

TEST_CASE("menus: a click before the outline came is followed by the pick", "[uprising][menus]") {
    Game g;
    g.in.under = 2;
    g.in.x = g.in.y = 0.5f;
    g.Click(30);
    CHECK(g.picked == 0);
    g.Run(300);
    CHECK(g.picked == 2);
    CHECK(g.taps == 2);

    for (const int before :
         {1, 5, 19, 20, 21, 23, 30}) { // in the middle of the tap, or right after it
        for (const int click : {5, 25, 60}) {
            Game quick;
            quick.in.under = 2;
            quick.in.x = quick.in.y = 0.5f;
            quick.Run(before);
            quick.Click(click);
            quick.Run(300);
            INFO(before << " readings after it was pointed at, held for " << click);
            CHECK(quick.picked == 2);
            CHECK(quick.taps == 2); // not a third one, on what comes next
        }
    }

    Game back; // on a part without a name, right after a tap
    back.in.under = 2;
    back.in.x = back.in.y = 0.5f;
    back.Run(22);
    back.in.under = 0;
    back.Click(5);
    back.Run(200);
    CHECK(back.taps == 2);

    Game next; // on another part while the tap is on the first
    next.in.under = 2;
    next.in.x = next.in.y = 0.5f;
    next.Run(Game::kPicture + 1);
    next.in.under = 3;
    next.Click(5);
    next.Run(400);
    CHECK(next.picked == 3);
    CHECK(next.taps == 3);

    Game drag;
    drag.in.under = 2;
    drag.in.touch = {0.2f, 0.5f, true};
    drag.Run(10);
    drag.in.touch.x = 0.6f;
    drag.Run(10);
    drag.in.touch = {};
    drag.Run(300);
    CHECK(drag.picked == 0);

    Game blind; // what is outlined isn't known: only the player's own touches
    blind.in.outlined = 0;
    blind.pointer.Update({.under = 2});
    for (int i = 0; i < 300; ++i) {
        CHECK_FALSE(blind.pointer.Update({.under = 2}).pressed);
    }
}

TEST_CASE("menus: a page that takes no pick until its part has moved", "[uprising][menus]") {
    for (const bool hovered : {false, true}) { // clicked at once, or a moment after pointing at it
        for (const int click : {5, 25, 60}) {
            Game g;
            g.in.settles = 110;
            g.in.under = 2;
            g.in.x = g.in.y = 0.5f;
            int outlined = 0, down = 0; // readings since, as each press began
            const auto run = [&](int readings) {
                for (int i = 0; i < readings; ++i) {
                    const bool was = g.was;
                    ++outlined;
                    g.Run(1);
                    if (g.was && !was) {
                        down = std::exchange(outlined, 0);
                    }
                }
            };
            run(hovered ? 45 : 0);
            g.in.touch = {0.5f, 0.5f, true};
            run(click);
            g.in.touch = {};
            run(400);
            INFO("pointed at before: " << hovered << ", held for " << click);
            CHECK(g.taps == 2);
            CHECK(g.picked == 2);
            CHECK(down >= 110);
        }
    }
}

TEST_CASE("menus: a dragged row goes as far as the pointer", "[uprising][menus]") {
    auto table = std::make_shared<KM::Table>();
    table->parts.push_back({.place = {0.5f, {100, 100}}, .bottom = true, .touch = true});
    const auto drag = [&](float apart) {
        table->parts[0].apart = apart;
        KM::g_live.Set(table);
        KM::g_live.SetShapes(std::make_shared<const std::vector<KM::Shape>>(
            std::vector<KM::Shape>{{0, {{150, 100}, {250, 100}, {150, 200}}}}));
        const auto from = TouchAt(160, 110, false);
        REQUIRE(from);
        return (TouchAt(190, 110, true)->first - from->first) * 320;
    };
    CHECK(drag(0) == Approx(60));    // 30 at half the size
    CHECK(drag(1.0f) == Approx(30)); // its pieces are as far from each other as the game's
    KM::g_live.Set(nullptr);
}

TEST_CASE("menus: a press held on as the menu goes touches nothing after it", "[uprising][menus]") {
    HeldOver held;
    CHECK_FALSE(held.Update(false, true)); // one of the battle's own
    CHECK_FALSE(held.Update(false, false));
    CHECK_FALSE(held.Update(true, true));
    CHECK_FALSE(held.Update(true, true));
    CHECK(held.Update(false, true)); // Resume
    CHECK(held.Update(false, true));
    CHECK_FALSE(held.Update(true, true)); // the next menu, still held: Pointer's to tell
    CHECK(held.Update(false, true));
    CHECK_FALSE(held.Update(false, false));
    CHECK_FALSE(held.Update(false, true));
}

TEST_CASE("menus: nothing of one page is tapped on the next", "[uprising][menus]") {
    const auto at = [](int page) {
        Game g;
        g.in.page = g.in.of = page;
        g.in.under = 2;
        g.in.x = g.in.y = 0.5f;
        return g;
    };
    SECTION("pointed at before the page had an outline") {
        Game g = at(3);
        g.in.outlined = 0;
        g.Run(100);
        g.in.page = 11; // the mouse hasn't moved
        g.in.outlined = 1;
        g.Run(600);
        CHECK(g.taps == 0);
        g.in.of = 11; // now it has
        g.Run(200);
        CHECK(g.taps == 1);
        CHECK(g.in.outlined == 2);
    }
    SECTION("a click that still waits for the outline") {
        Game g = at(3);
        g.Click(30);
        CHECK(g.taps == 1);
        g.in.page = 11;
        g.in.outlined = 2; // the same part, by its number
        g.Run(600);
        CHECK(g.taps == 1);
        CHECK(g.picks == 0);
    }
    SECTION("a click that opens the page counts once") {
        for (const int before : {1, 19, 23, 200}) { // after it was pointed at
            for (const int click : {5, 25, 60}) {
                INFO(before << " readings before, held for " << click);
                Game g = at(3);
                g.next = 11;
                g.Run(before);
                g.Click(click);
                g.Run(600);
                CHECK(g.in.page == 11);
                CHECK(g.picks == 1);
            }
        }
    }
    SECTION("a press that is held as the page changes ends there") {
        Game g = at(3);
        g.in.outlined = 2;
        g.in.touch = {0.5f, 0.5f, true};
        g.Run(60);
        CHECK(g.was);
        g.in.page = g.in.of = 11;
        g.in.outlined = 1;
        g.in.under = 7;
        g.Run(60);
        CHECK_FALSE(g.was);
        g.in.touch = {};
        g.in.under = 0;
        g.Run(400);
        CHECK(g.taps == 1);
        g.in.under = 7;
        g.Click(30); // the next one is as ever
        g.Run(400);
        CHECK(g.picked == 7);
    }
}

// The hall's hint is left of the middle in the game, and ours were beside it for Back's sake.
TEST_CASE("menus: a hint is in the middle of the picture, in any language", "[uprising][menus]") {
    int hints = 0;
    for (const PageLayout& page : ReadLayouts(OwnLayouts())) {
        for (const auto& part : page.parts) {
            if (part.name != "hint" || page.menu == 44) { // Idol Toss: above, beside its bowl
                continue;
            }
            CAPTURE(page.title);
            ++hints;
            CHECK(part.middle);
            for (const float wide : kShapes) {
                const auto place = part.In(wide);
                const float middle = place.To(part.from).x;
                CHECK(middle == Approx(200.0f * wide));
                for (const Box words : {Box{99.8f, 210.6f, 257.3f, 231.7f}, // the hall's
                                        Box{149.2f, 218.9f, 248.8f, 239.9f}, // the Arms Altar's
                                        Box{2.6f, 214, 396.2f, 235}}) {      // German, as wide as any
                    const Box b = Placed(
                        KM::Middled(place, words, middle, 400.0f * wide, part.room), words);
                    CHECK(0.5f * (b.x0 + b.x1) == Approx(middle));
                    CHECK(b.x0 >= part.room - 0.01f);
                    CHECK(b.y1 <= 242.0f);
                    // As large as the page has it, if there's room.
                    const float across = (words.x1 - words.x0) * part.scale;
                    CHECK(b.x1 - b.x0 ==
                          Approx(std::min(across, 400.0f * wide - 2.0f * part.room)));
                }
            }
        }
    }
    CHECK(hints > 30);

    KM::Blocks blocks;
    blocks.Add(3, 8, {100, 210, 109, 231});
    blocks.Add(3, 8, {240, 210, 249, 231});
    blocks.Add(3, 8, {300, 210, 300, 231}); // a space
    CHECK_FALSE(blocks.Of(3, 8));
    blocks.Done();
    REQUIRE(blocks.Of(3, 8));
    CHECK(*blocks.Of(3, 8) == Box{100, 210, 249, 231});
    CHECK_FALSE(blocks.Of(11, 8)); // another page's
    blocks.Done();
    CHECK_FALSE(blocks.Of(3, 8));
}

// The pause's plates run off the game's screen; their sheet has the end that is not on it.
TEST_CASE("menus: in Angel's Aim the pause's plates are whole", "[uprising][menus]") {
    struct Vertex {
        KM::Point at, uv;
    };
    const auto get = [](const Vertex& v) { return std::pair{v.at, v.uv}; };
    const auto set = [](Vertex& v, KM::Point at, KM::Point uv) { v = {at, uv}; };
    // Retreat's upper half: 148 of the sheet's 168 texels.
    const Vertex a{{172, 55}, {168, 28}}, b{{320, 55}, {20, 28}}, c{{320, 83}, {20, 0}},
        d{{172, 83}, {168, 0}};
    std::vector<Vertex> plate{a, b, c, a, c, d};
    KM::Beyond(std::span{plate}, {172, 55, 320, 83}, 20, 320, get, set);
    CHECK(plate[0].at == a.at);
    CHECK(plate[0].uv == a.uv);
    CHECK(plate[1].at == KM::Point{340, 55});
    CHECK(plate[1].uv.x == Approx(0.0f).margin(1e-3));
    CHECK(plate[1].uv.y == Approx(28.0f));
    CHECK(plate[2].at == KM::Point{340, 83});
    CHECK(plate[2].uv.y == Approx(0.0f).margin(1e-3));
    std::vector<Vertex> icon{{{275, 65}, {0, 0}}, {{310, 65}, {1, 0}}, {{310, 98}, {1, 1}}};
    KM::Beyond(std::span{icon}, {275, 65, 310, 98}, 20, 320, get, set);
    CHECK(icon[1].at == KM::Point{310, 65}); // not at the edge

    const auto pages = ReadLayouts(OwnLayouts());
    const auto page = std::ranges::find(pages, "pause", &PageLayout::title);
    REQUIRE(page != pages.end());
    REQUIRE(page->floats);
    const float wide = FrameXr::Kiu::FirstPerson::kFloatWide;
    const auto at = [&](const PageLayout& in, std::string_view name, const Box& box) {
        const auto part = std::ranges::find(in.parts, name, &PageLayout::Part::name);
        REQUIRE(part != in.parts.end());
        return Placed(part->In(wide), box);
    };
    CHECK(at(*page->floats, "resume", {-20, 55, 148, 111}).x0 == Approx(2.0f));
    CHECK(at(*page->floats, "retreat", {172, 55, 340, 111}).x1 == Approx(400 * wide - 2));
    // Remove Display: its left end again at the right, the upper edge again below.
    const Box sign = at(*page->floats, "away", {193, 204, 320, 240}),
              end = at(*page->floats, "awayend", {193, 204, 224, 240}),
              foot = at(*page->floats, "foot", {224, 204, 320, 205.8f});
    CHECK(end.x1 == Approx(sign.x1)); // mirrored: its right side is there
    CHECK(end.x0 == Approx(400 * wide - 2).margin(0.1));
    CHECK(foot.y1 == Approx(sign.y1));
    CHECK(foot.y0 > sign.y1);
    // On the other pictures they still end at the side.
    CHECK(at(*page, "retreat", {172, 55, 320, 111}).x1 == Approx(400 * wide));
    CHECK(at(*page, "away", {193, 204, 320, 240}).x1 == Approx(400 * wide));
    CHECK(std::ranges::find(page->parts, "awayend", &PageLayout::Part::name) == page->parts.end());
}

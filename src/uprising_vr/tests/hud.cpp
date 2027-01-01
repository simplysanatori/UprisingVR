// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_hud2.h"
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/one_screen/hud/dim.h"
#include "uprising_vr/one_screen/hud/make_room.h"
#include "uprising_vr/one_screen/hud/pointer_moved.h"
#include "uprising_vr/one_screen/hud/power_tap.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "video_core/kiu_effects.h"
#include "video_core/kiu_hud.h"

using Catch::Approx;
using namespace UprisingVr::Hud;

namespace {

constexpr float kShapes[] = {0.8f,    0.9f, 0.96f,  1.0f,
                             1.0667f, 1.4f, 2.1333f}; // 5:3, 16:9, 21:9, 32:9

std::size_t At(Part p) {
    return static_cast<std::size_t>(p);
}
/// Where the game has each part (KIU_HOOKS.md "Bottom-screen HUD", "Powers", "Talk").
Box BottomOf(Part p, Boss boss) {
    switch (p) {
    case Part::Hearts:
        return {215, 0, 320, 50};
    case Part::Powers:
        return {0, 160, 136, 240};
    case Part::Power:
        return {5, 192, 93, 240};
    case Part::Held:
        return {286, 206, 320, 240};
    case Part::Popup:
        return {23, 118, 301, 191};
    case Part::Boss:
        return VideoCore::KiuHud2::BossCut(boss == Boss::Fight);
    case Part::PortraitLeft:
        return {-5, -16, 251, 240};
    case Part::PortraitRight:
        return {69, -16, 325, 240};
    case Part::Illustration:
        return {0, 50, 320, 190};
    case Part::Effects: // as many as there can be
        return {0, 0, VideoCore::KiuEffects::Wide(VideoCore::KiuEffects::kMost),
                VideoCore::KiuEffects::kHigh};
    case Part::Clock:
        return {85, 5, 234, 41};
    case Part::Team:
        return {-1, 31, 122, 162};
    case Part::Others:
        return {198, 31, 321, 162};
    case Part::Tabs:
        return {33, 0, 222, 29};
    case Part::Back:
        return VideoCore::KiuHud2::kBack;
    default:
        break;
    }
    return {};
}
In Battle(float wide, std::initializer_list<Part> parts, Boss boss = Boss::None) {
    In in;
    in.wide = wide;
    in.boss = boss;
    for (const Part p : parts) {
        in.at[At(p)] = BottomOf(p, boss);
    }
    return in;
}
/// What the game has on the picture itself. Less wide than its own it is as wide, and higher.
Box Words(float wide) {
    const float n = std::min(wide, 1.0f), middle = 200.0f * wide;
    return {middle - kWordsAside * n, 240 - kWordsHigh * n, middle + kWordsAside * n, 240};
}
/// In the picture's lower corners the words are in front of the portraits. Nowhere else, and not
/// over the training's counters.
bool InCorner(Part p, bool foot, const Box& at, float wide) {
    return !foot && at.y1 > 239.9f &&
           ((p == Part::PortraitLeft && at.x0 < 0.1f) ||
            (p == Part::PortraitRight && at.x1 > 400.0f * wide - 0.1f));
}
Box Bar(float wide) {
    const float n = std::min(wide, 1.0f);
    return {0, 0, kBarWide * n, kRowFoot * n};
}
Box Score(float wide) {
    const float n = std::min(wide, 1.0f);
    return {400 * wide - kScoreWide * n, 0, 400 * wide, kRowFoot * n};
}

const std::vector<std::vector<Part>> kBattles{
    {Part::Hearts, Part::Powers},
    {Part::Hearts, Part::Powers, Part::Held, Part::Popup},
    {Part::Hearts, Part::Power, Part::Popup},
    {Part::Hearts, Part::Powers, Part::Held, Part::PortraitLeft, Part::PortraitRight},
    {Part::Hearts, Part::Power, Part::PortraitLeft, Part::PortraitRight, Part::Popup},
    {Part::Powers, Part::Held, Part::Illustration},
    {Part::Power, Part::Boss, Part::Popup, Part::PortraitLeft, Part::PortraitRight},
    {Part::Powers, Part::Boss, Part::Held, Part::Popup},
    {Part::Hearts, Part::Powers, Part::Effects, Part::Held, Part::Popup, Part::PortraitLeft,
     Part::PortraitRight},
    {Part::Hearts, Part::Power, Part::Effects, Part::Popup, Part::PortraitLeft},
    {Part::Effects, Part::Boss, Part::Popup},
    {Part::Effects, Part::Hearts, Part::Illustration},
    {Part::Hearts, Part::Powers, Part::Popup, Part::Illustration},
    {Part::Powers, Part::Clock, Part::Team, Part::Others}, // Together
    {Part::Powers, Part::Effects, Part::Clock, Part::Team, Part::Others},
};

} // namespace

TEST_CASE("One screen: nothing over the game's own", "[hud]") {
    for (const float wide : kShapes) {
        const float w = 400.0f * wide;
        for (const auto& parts : kBattles) {
            for (const Boss boss : {Boss::Shown, Boss::Fight}) {
                In in = Battle(wide, {}, boss);
                for (const Part p : parts) {
                    in.at[At(p)] = BottomOf(p, boss);
                }
                for (const bool foot : {false, true}) {
                    for (const auto& [size, talk] :
                         {std::pair{0.4f, 1.0f}, std::pair{1.0f, 1.0f}, std::pair{2.0f, 1.0f},
                          std::pair{1.0f, 0.5f}}) {
                        const Plan plan =
                            PlanFor(in, {.size = size, .portrait_size = talk, .foot = foot});
                        std::vector<Box> keep{Words(wide)};
                        const bool bar = boss == Boss::Fight || in.at[At(Part::Boss)].Empty();
                        if (bar) {
                            keep.push_back(Bar(wide));
                            keep.push_back(Score(wide));
                        }
                        if (foot) {
                            keep.push_back({0, 240 - kFootHigh * std::min(wide, 1.0f), w, 240});
                        }
                        for (const Part p : parts) {
                            const auto& place = plan[At(p)];
                            if (!bar &&
                                (p == Part::Powers || p == Part::Power || p == Part::Effects)) {
                                CHECK(place.opacity == 0.0f); // a boss's film
                                continue;
                            }
                            INFO("part " << At(p) << " wide " << wide << " size " << size
                                         << " foot " << foot << " at " << place.to.x0 << ","
                                         << place.to.y0 << ".." << place.to.x1 << ","
                                         << place.to.y1);
                            REQUIRE_FALSE(place.to.Empty());
                            CHECK(place.to.x0 >= -0.01f);
                            CHECK(place.to.y0 >= -0.01f);
                            CHECK(place.to.x1 <= w + 0.01f);
                            CHECK(place.to.y1 <= 240.01f);
                            // As the game made it: not stretched.
                            CHECK(place.to.Width() / place.from.Width() ==
                                  Approx(place.to.Height() / place.from.Height()).epsilon(0.001));
                            for (const Box& b : keep) {
                                CHECK_FALSE(
                                    (Meet(place.to, b) &&
                                     !(InCorner(p, foot, place.to, wide) && b == Words(wide))));
                            }
                            for (const Part other : parts) {
                                // The pop-up may be over a portrait's empty corner for its moment.
                                const auto portrait = [](Part one) {
                                    return one == Part::PortraitLeft || one == Part::PortraitRight;
                                };
                                const bool popup = (p == Part::Popup && portrait(other)) ||
                                                   (other == Part::Popup && portrait(p));
                                if (other != p && !popup) {
                                    CHECK_FALSE(Meet(place.to, plan[At(other)].to));
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("One screen: the pop-up gives way to an illustration", "[hud]") {
    // With and without each other part, over all shapes and sizes.
    constexpr Part kOthers[] = {Part::Hearts, Part::Powers,  Part::Power,
                                Part::Held,   Part::Effects, Part::Boss};
    float least = 1.0f;
    for (int shape = -4; shape <= 24; ++shape) {
        const float wide = 1.0f + (shape < 0 ? 0.05f : 1.1333f / 24.0f) * static_cast<float>(shape);
        const float w = 400.0f * wide;
        for (int size = 40; size <= 200; size += 10) {
            for (int with = 0; with < 64; ++with) {
                In in = Battle(wide, {Part::Popup}, Boss::Fight);
                for (int i = 0; i < 6; ++i) {
                    if (with >> i & 1) {
                        in.at[At(kOthers[i])] = BottomOf(kOthers[i], Boss::Fight);
                    }
                }
                const Look look{.size = static_cast<float>(size) / 100.0f};
                const Plan alone = PlanFor(in, look);
                in.at[At(Part::Illustration)] = BottomOf(Part::Illustration, Boss::Fight);
                const Plan plan = PlanFor(in, look);
                const Box popup = plan[At(Part::Popup)].to;
                INFO("wide " << wide << " size " << size << " with " << with << " at " << popup.x0
                             << "," << popup.y0 << ".." << popup.x1 << "," << popup.y1);
                REQUIRE_FALSE(popup.Empty());
                REQUIRE(plan[At(Part::Popup)].opacity > 0.0f);
                bool clear = popup.x0 >= -0.01f && popup.x1 <= w + 0.01f && popup.y0 >= -0.01f &&
                             popup.y1 <= Words(wide).y0 && !Meet(popup, Bar(wide)) &&
                             !Meet(popup, Score(wide));
                bool same = true; // the others stay where they are
                for (std::size_t i = 0; i < plan.size(); ++i) {
                    if (i == At(Part::Popup)) {
                        continue;
                    }
                    clear = clear && !Meet(popup, plan[i].to);
                    same = same && (i == At(Part::Illustration) || plan[i].to == alone[i].to);
                }
                CHECK(clear);
                CHECK(same);
                CHECK(plan[At(Part::Popup)].heading > 0.0f);
                least = std::min(least, popup.Width() / plan[At(Part::Popup)].from.Width() /
                                            std::min(1.0f, look.size) / std::min(1.0f, wide));
            }
        }
    }
    CHECK(least > 0.3f); // still to be read
}

TEST_CASE("One screen: a match in Together", "[hud]") {
    using VideoCore::KiuHud2::Together;
    In match = Battle(1.0f, {Part::Powers, Part::Clock, Part::Team, Part::Others});
    match.room = Together::Match;
    const Plan plan = PlanFor(match, {});
    // The powers are where a chapter has them.
    CHECK(plan[At(Part::Powers)] == PlanFor(Battle(1.0f, {Part::Powers}), {})[At(Part::Powers)]);
    // A name's letters are 6.7 pixels high there, a subtitle's 8.
    const auto times = [&plan](Part p) {
        return plan[At(p)].to.Height() / plan[At(p)].from.Height();
    };
    CHECK(times(Part::Team) * 6.7f > 4.0f);
    CHECK(times(Part::Others) == Approx(times(Part::Team)));
    CHECK(times(Part::Clock) > 0.55f);
    // The two columns at the two sides, the clock in the middle.
    CHECK(plan[At(Part::Team)].to.x0 == 0.0f);
    CHECK(plan[At(Part::Others)].to.x1 == Approx(400.0f));
    CHECK(plan[At(Part::Clock)].to.x0 + plan[At(Part::Clock)].to.x1 == Approx(400.0f));
    // Nothing moves when one of them uses a power.
    In bubble = match;
    bubble.at[At(Part::Team)].y0 = 60.0f;
    CHECK(PlanFor(bubble, {}) == plan);
    // Off, the powers stay.
    const Plan off = PlanFor(match, {.match = false});
    for (const Part p : {Part::Clock, Part::Team, Part::Others}) {
        CHECK(off[At(p)].opacity == 0.0f);
    }
    CHECK(off[At(Part::Powers)] == plan[At(Part::Powers)]);
}

TEST_CASE("One screen: the way out of a practice", "[hud]") {
    for (const float wide : kShapes) {
        INFO(wide);
        const float n = std::min(wide, 1.0f);
        for (const float size : {0.4f, 1.0f, 2.0f}) {
            for (const Part power : {Part::Powers, Part::Power}) {
                const Plan plan = PlanFor(Battle(wide, {power, Part::Hearts, Part::Back}),
                                          {.size = size, .opacity = 0.2f, .foot = true});
                const auto& back = plan[At(Part::Back)];
                CHECK(back.opacity == 1.0f);
                CHECK(back.to.x0 >= 0.0f);
                CHECK(back.to.x1 < 0.2f * 400.0f * wide); // off the reticle
                CHECK(back.to.y1 <= 240.0f - kFootHigh * n);
                CHECK_FALSE(Meet(back.to, plan[At(power)].to));
                CHECK_FALSE(Meet(back.to, plan[At(Part::Hearts)].to));
                Part on{};
                const auto at = TouchAt(plan, 0.5f * (back.to.x0 + back.to.x1),
                                        0.5f * (back.to.y0 + back.to.y1), &on);
                REQUIRE(at);
                CHECK(on == Part::Back);
                CHECK(at->first == Approx(24.5f).margin(0.1));
                CHECK(at->second == Approx(20.5f).margin(0.1));
                CHECK_FALSE(TouchAt(plan, back.to.x1 + 4.0f, back.to.y0));
            }
        }
    }
}

TEST_CASE("One screen: the practice arena before a match", "[hud]") {
    using VideoCore::KiuHud2::Together;
    for (const float wide : kShapes) {
        INFO(wide);
        In arena = Battle(wide, {Part::Powers, Part::Tabs});
        arena.room = Together::Arena;
        const float n = std::min(wide, 1.0f);
        for (const float size : {0.4f, 1.0f, 2.0f}) {
            const Plan plan = PlanFor(arena, {.size = size, .foot = true});
            const Box &tabs = plan[At(Part::Tabs)].to, &powers = plan[At(Part::Powers)].to;
            CHECK(tabs.y0 >= kRulesFoot * n);
            CHECK(powers.y0 >= kRulesFoot * n);
            CHECK(tabs.x1 <= 400.0f * wide);
            CHECK_FALSE(Meet(tabs, powers));
            // Each of the two takes a press, back where the game has it.
            const auto press = [&](float x, float y) {
                const Box& from = plan[At(Part::Tabs)].from;
                const float k = tabs.Width() / from.Width();
                return TouchAt(plan, tabs.x0 + (x - from.x0) * k, tabs.y0 + (y - from.y0) * k);
            };
            for (const auto& [x, y] : {std::pair{82.0f, 13.0f}, std::pair{176.0f, 13.0f}}) {
                const auto at = press(x, y);
                REQUIRE(at);
                CHECK(at->first == Approx(x).margin(0.1));
                CHECK(at->second == Approx(y).margin(0.1));
            }
        }
    }
    // Select taps Players once, after a moment without a touch, and isn't the game's meanwhile.
    TabButton button;
    int taps = 0, lifts = 0;
    for (int i = 0; i < 300; ++i) {
        button.Update(true, true);
        CHECK(button.Holds());
        taps += button.Taps() ? 1 : 0;
        lifts += button.Busy() && !button.Taps() ? 1 : 0;
    }
    CHECK(taps == TabButton::kTap);
    CHECK(lifts == 2 * TabButton::kLift); // before and after, or it is a drag
    button.Update(false, true);
    CHECK_FALSE(button.Holds());
    // Anywhere else it is the game's, also held into the arena.
    button.Update(true, false);
    button.Update(true, true);
    CHECK_FALSE(button.Busy());
    CHECK_FALSE(button.Holds());
}

TEST_CASE("One screen: only what is there", "[hud]") {
    const Plan none = PlanFor(Battle(1.0f, {}), {});
    for (const auto& place : none) {
        CHECK(place.opacity == 0.0f);
    }
    const Plan plan = PlanFor(Battle(1.0f, {Part::Hearts, Part::PortraitLeft, Part::Illustration}),
                              {.opacity = 0.5f, .portraits = 0.0f});
    CHECK(plan[At(Part::Hearts)].opacity == 0.5f);
    CHECK(plan[At(Part::Powers)].opacity == 0.0f);
    CHECK(plan[At(Part::PortraitLeft)].opacity == 0.0f); // Character Portraits off
    CHECK(plan[At(Part::Illustration)].opacity == 0.0f);
}

TEST_CASE("One screen: a pointer that moved", "[hud]") {
    PointerMoved moved;
    CHECK(moved.Update(100, 100)); // both hands' beams
    CHECK(moved.Update(300, 50));
    for (int i = 0; i < 100; ++i) { // at rest, one after the other
        CHECK_FALSE(moved.Update(100.0f + 0.05f * static_cast<float>(i), 100));
        CHECK_FALSE(moved.Update(300, 50));
    }
    int woke = 0;
    for (int i = 0; i < 100; ++i) { // one goes across, the other rests
        woke += moved.Update(110.0f + static_cast<float>(i), 100) ? 1 : 0;
        moved.Update(300, 50);
    }
    CHECK(woke >= 5);
    CHECK_FALSE(moved.Update(209, 100));
    CHECK_FALSE(moved.Update(300, 50));
}

TEST_CASE("One screen: the How to Play film's drawing of the controls is free", "[hud]") {
    namespace KH = VideoCore::KiuHud;
    // Where the films have it, at its largest. A film's picture is 5:3 or, in a narrow window,
    // less.
    const auto free = [](const Box& b, float scale) {
        return b.Empty() || b.x1 <= 256.0f * scale || b.y1 <= 118.0f * scale;
    };
    for (const float wide : {0.8f, 1.0f}) {
        In in = Battle(wide, {Part::PortraitLeft, Part::PortraitRight});
        in.film = true;
        in.at[At(Part::Quit)] = VideoCore::KiuHud2::kQuit;
        for (const Look& look : {Look{}, Look{.size = 2.0f}, Look{.foot = true}}) {
            const Plan plan = PlanFor(in, look);
            for (const auto& place : plan) {
                CHECK(free(place.to, wide));
            }
            const Box& left = plan[At(Part::PortraitLeft)].to;
            const Box& right = plan[At(Part::PortraitRight)].to;
            CHECK(left.x0 < right.x0); // as in the game
            CHECK(right.Height() == Approx(left.Height()));
        }
    }
    // The words: from 50 to 350 across and down to 231 in the game.
    CHECK(50.0f * KH::kFilmWordsSize + KH::kFilmWordsLeft >= 4.0f);
    CHECK(350.0f * KH::kFilmWordsSize + KH::kFilmWordsLeft <= 256.0f);
    CHECK(231.0f * KH::kFilmWordsSize + KH::kFilmWordsTop <= 224.0f);
}

TEST_CASE("One screen: the How to Play film's Quit", "[hud]") {
    In in = Battle(1.0f, {Part::PortraitLeft, Part::PortraitRight});
    in.film = true;
    const Plan away = PlanFor(in, {}); // Quit's five seconds are over
    CHECK(away[At(Part::Quit)].to.Empty());
    CHECK_FALSE(TouchAt(away, 40.0f, 10.0f));
    in.at[At(Part::Quit)] = VideoCore::KiuHud2::kQuit;
    const Plan plan = PlanFor(in, {.opacity = 0.0f});
    const Box quit = plan[At(Part::Quit)].to;
    CHECK(plan[At(Part::Quit)].opacity == 1.0f); // whatever the HUD's is
    CHECK(quit.x0 >= 0.0f);
    CHECK(quit.y1 < plan[At(Part::PortraitLeft)].to.y0);
    CHECK(plan[At(Part::PortraitLeft)].to.Height() <= 0.42f * 240.0f + 0.1f);
    Part on{};
    const auto at = TouchAt(plan, 0.5f * (quit.x0 + quit.x1), 0.5f * (quit.y0 + quit.y1), &on);
    REQUIRE(at);
    CHECK(on == Part::Quit);
    CHECK(at->first == Approx(160.0f)); // Quit's own middle
    CHECK((at->second > 201.0f && at->second < 240.0f));
    CHECK(quit.x1 < 200.0f);
    CHECK(away[At(Part::PortraitLeft)].to == plan[At(Part::PortraitLeft)].to); // no jump
    CHECK_FALSE(TouchAt(plan, 300.0f, 120.0f));
    CHECK_FALSE(TouchAt(PlanFor(Battle(1.0f, {}), {}), 10.0f, 10.0f)); // no film

    in.wide = 0.8f; // a window less wide than the game: smaller, the same touch
    const Plan narrow = PlanFor(in, {.opacity = 0.0f});
    const Box less = narrow[At(Part::Quit)].to;
    CHECK(less.Width() < quit.Width());
    const auto same = TouchAt(narrow, 0.5f * (less.x0 + less.x1), 0.5f * (less.y0 + less.y1));
    REQUIRE(same);
    CHECK(same->first == Approx(at->first));
    CHECK(same->second == Approx(at->second));

    using VideoCore::KiuHud2::Region;
    using VideoCore::KiuHud2::RegionInFilm;
    CHECK(RegionInFilm(96, 201, 313, 240) == Region::Quit);
    CHECK(RegionInFilm(110, 210, 130, 232) == Region::Quit); // where a battle has its powers
    CHECK(RegionInFilm(0, 0, 320, 240) == Region::None);
    CHECK(RegionInFilm(0, 184, 256, 240) == Region::None);
}

TEST_CASE("One screen: the match's clock is cut to its digits", "[hud]") { // of 256, from a match
    using VideoCore::KiuHud2::IsClockDigit;
    CHECK(IsClockDigit(23, 143 / 256.0f, 126 / 256.0f));
    CHECK_FALSE(IsClockDigit(24, 143.5f / 256, 143.5f / 256)); // the band
    CHECK_FALSE(IsClockDigit(41, 55 / 256.0f, 39 / 256.0f));   // the count's plate
    CHECK_FALSE(IsClockDigit(38, 158 / 256.0f, 146 / 256.0f)); // its digit
}

TEST_CASE("A film's picture is known by its draw", "[hud]") {
    VideoCore::KiuHud::Draw d{.top_viewport = true,
                              .blended = true,
                              .textured = true,
                              .texture = 0x200C4C00,
                              .vertices = 6,
                              .width = 512,
                              .height = 256,
                              .format = 1};
    CHECK(VideoCore::KiuHud::IsFilmPicture(d));
    d.texture = VideoCore::KiuHud::kVramStart; // drawn, not a film's
    CHECK_FALSE(VideoCore::KiuHud::IsFilmPicture(d));
    d.texture = 0x21B8F180, d.width = 256, d.format = 9; // the battery's
    CHECK_FALSE(VideoCore::KiuHud::IsFilmPicture(d));
}

TEST_CASE("One screen: the characters as large as asked for", "[hud]") {
    const auto high = [](float wide, float size) {
        return PlanFor(Battle(wide, {Part::Hearts, Part::Powers, Part::PortraitRight}),
                       {.portrait_size = size})[At(Part::PortraitRight)]
            .to.Height();
    };
    for (const float wide : kShapes) {
        INFO(wide);
        CHECK(high(wide, 0.5f) == Approx(0.5f * high(wide, 1.0f)));
    }
}

TEST_CASE("One screen: the powers and the special attack each by itself", "[hud]") {
    const In land = Battle(1.4f, {Part::Hearts, Part::Powers, Part::Held, Part::Effects});
    const Plan no_powers = PlanFor(land, {.powers = PowerMenu::Off});
    CHECK(no_powers[At(Part::Powers)].opacity == 0.0f);
    CHECK_FALSE(TouchAt(no_powers, 40.0f, 60.0f)); // nothing to press there
    CHECK(no_powers[At(Part::Held)].opacity == 1.0f);
    CHECK(no_powers[At(Part::Effects)].to.y0 < PlanFor(land, {})[At(Part::Effects)].to.y0);
    CHECK(PlanFor(land, {.special = false}) == PlanFor(land, {}));
    const In air = Battle(1.4f, {Part::Hearts, Part::Power});
    CHECK(PlanFor(air, {.special = false})[At(Part::Power)].opacity == 0.0f);
    CHECK(PlanFor(air, {.powers = PowerMenu::Off})[At(Part::Power)].opacity == 1.0f);
}

TEST_CASE("One screen: the powers where Power Menu has them", "[hud]") {
    using VideoCore::KiuHud2::Together;
    auto battles = kBattles;
    battles.push_back({Part::Powers, Part::Hearts, Part::Back});
    battles.push_back({Part::Power, Part::Hearts, Part::Back});
    battles.push_back({Part::Powers, Part::Tabs}); // the arena
    float least = 1.0f, least_far = 1.0f, least_portrait = 1.0f;
    std::string worst, worst_far, worst_portrait;
    int bad = 0;
    for (const float wide : kShapes) {
        const float n = std::min(wide, 1.0f), w = 400.0f * wide;
        for (const auto& parts : battles) {
            In in = Battle(wide, {}, Boss::Fight);
            for (const Part p : parts) {
                in.at[At(p)] = BottomOf(p, Boss::Fight);
            }
            const bool arena = !in.at[At(Part::Tabs)].Empty();
            in.room = arena ? Together::Arena : Together::None;
            const Part own = in.at[At(Part::Powers)].Empty() ? Part::Power : Part::Powers;
            if (in.at[At(own)].Empty()) {
                continue;
            }
            for (const PowerMenu menu :
                 {PowerMenu::HealthBar, PowerMenu::Middle, PowerMenu::Score}) {
                for (const float size : {0.4f, 1.0f, 2.0f}) {
                    for (const bool foot : {false, true}) {
                        for (int move = 0; move < 121; ++move) {
                            const Look look{.size = size,
                                            .powers = menu,
                                            .across = 0.2f * static_cast<float>(move % 11 - 5),
                                            .height = 0.2f * static_cast<float>(move / 11 - 5),
                                            .foot = foot};
                            const Plan plan = PlanFor(in, look);
                            std::vector<Box> keep{Words(wide)};
                            if (arena) {
                                keep.push_back({0, 0, w, kRulesFoot * n});
                            } else {
                                keep.push_back(Bar(wide));
                                keep.push_back(Score(wide));
                            }
                            if (foot) {
                                keep.push_back({0, 240 - kFootHigh * n, w, 240});
                            }
                            const bool there = look.across == 0.0f && look.height == 0.0f;
                            for (const Part p : parts) {
                                const auto& place = plan[At(p)];
                                bool good = !place.to.Empty() && place.to.x0 >= -0.02f &&
                                            place.to.y0 >= -0.02f && place.to.x1 <= w + 0.02f &&
                                            place.to.y1 <= 240.02f;
                                const float k = place.to.Width() / place.from.Width();
                                good = good && std::abs(place.to.Height() / place.from.Height() -
                                                        k) < 0.001f;
                                for (const Box& b : keep) {
                                    good =
                                        good &&
                                        (!Meet(place.to, b, -0.02f) ||
                                         (InCorner(p, foot, place.to, wide) && b == Words(wide)));
                                }
                                const auto portrait = [](Part one) {
                                    return one == Part::PortraitLeft || one == Part::PortraitRight;
                                };
                                for (const Part other : parts) {
                                    if (other != p && !(p == Part::Popup && portrait(other)) &&
                                        !(other == Part::Popup && portrait(p))) {
                                        good = good && !Meet(place.to, plan[At(other)].to, -0.02f);
                                    }
                                }
                                const float was = [&] {
                                    const auto& usual = PlanFor(in, {.size = size, .foot = foot});
                                    return usual[At(p)].to.Width() / usual[At(p)].from.Width();
                                }();
                                const std::string text =
                                    "part " + std::to_string(At(p)) + " wide " +
                                    std::to_string(wide) + " size " + std::to_string(size) +
                                    " foot " + std::to_string(foot) + " menu " +
                                    std::to_string(static_cast<int>(menu)) + " move " +
                                    std::to_string(look.across) + "," +
                                    std::to_string(look.height) + " of " +
                                    std::to_string(parts.size());
                                if (!good) {
                                    bad += 1;
                                    if (bad < 20) {
                                        UNSCOPED_INFO(text);
                                    }
                                }
                                if (portrait(p) && !foot) { // of the game's size
                                    const float of = k / std::min(size, 1.0f) / n;
                                    if (of < least_portrait) {
                                        least_portrait = of;
                                        worst_portrait = text;
                                    }
                                    continue;
                                }
                                float& less = there ? least : least_far;
                                if (k / was < less) {
                                    less = k / was;
                                    (there ? worst : worst_far) = text;
                                }
                            }
                            // Each of the three takes a press where it is drawn.
                            const auto& at = plan[At(own)];
                            const float k = at.to.Width() / at.from.Width();
                            for (const float x : {27.0f, 66.0f, 106.0f}) {
                                if (own != Part::Powers) {
                                    break;
                                }
                                Part on{};
                                const auto touch =
                                    TouchAt(plan, at.to.x0 + x * k, at.to.y0 + 20.0f * k, &on);
                                bad += touch && on == own && std::abs(touch->first - x) < 0.1f &&
                                               std::abs(touch->second - 218.0f) < 0.1f
                                           ? 0
                                           : 1;
                            }
                            // And what is beside them its own.
                            for (const Part p : {Part::Tabs, Part::Back}) {
                                const Box& b = plan[At(p)].to;
                                for (const float x : {b.x0 + 0.5f, b.x1 - 0.5f}) {
                                    Part on{};
                                    if (!b.Empty() &&
                                        !(TouchAt(plan, x, b.y0 + 0.5f, &on) &&
                                          TouchAt(plan, x, b.y1 - 0.5f, &on) && on == p)) {
                                        ++bad;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    INFO("least at a place: " << least << " " << worst);
    INFO("least portrait: " << least_portrait << " " << worst_portrait);
    INFO("least moved: " << least_far << " " << worst_far);
    CHECK(bad == 0);
    CHECK(least > 0.49f);
    CHECK(least_far > 0.39f);
    CHECK(least_portrait > 0.15f);
}

TEST_CASE("One screen: Power Menu's places", "[hud]") {
    const In land = Battle(1.0f, {Part::Hearts, Part::Powers, Part::Held, Part::Effects});
    const In air = Battle(1.4f, {Part::Hearts, Part::Power});
    const auto at = [](const In& in, Look look) {
        const Plan plan = PlanFor(in, look);
        const auto& list = plan[At(Part::Powers)];
        return list.to.Empty() ? plan[At(Part::Power)].to : list.to;
    };
    for (const In* in : {&land, &air}) {
        const float w = 400.0f * in->wide;
        const Box bar = at(*in, {});
        const Box middle = at(*in, {.powers = PowerMenu::Middle});
        const Box score = at(*in, {.powers = PowerMenu::Score});
        CHECK(bar.x0 == Approx(2.0f));
        CHECK(bar.y0 == Approx(36.0f));
        // Between the two, in their row.
        CHECK(middle.x0 - kBarWide == Approx(w - kScoreWide - middle.x1));
        CHECK(middle.y0 < kRowFoot);
        // Under the score, at the edge.
        CHECK(score.x1 == Approx(w - 2.0f));
        CHECK(score.y0 == Approx(36.0f));
        CHECK(middle.Width() == Approx(bar.Width()));
        CHECK(score.Width() == Approx(bar.Width()));
        // To the right and up, as far as there is picture.
        const Box moved = at(*in, {.powers = PowerMenu::Score, .across = -0.1f, .height = -0.2f});
        CHECK(moved.x0 == Approx(score.x0 - 0.1f * w));
        CHECK(moved.y0 == Approx(score.y0 + 48.0f));
        CHECK(at(*in, {.across = 1.0f}).x1 == Approx(w - 2.0f));
        // Never over the health bar.
        CHECK(at(*in, {.height = 1.0f}) == bar);
    }
    // Its opacity is of the HUD's, and only its own.
    const Look look{.opacity = 0.5f, .powers = PowerMenu::Middle, .powers_opacity = 0.4f};
    CHECK(PlanFor(land, look)[At(Part::Powers)].opacity == Approx(0.2f));
    CHECK(PlanFor(land, look)[At(Part::Hearts)].opacity == Approx(0.5f));
    CHECK(PlanFor(land, {.powers_opacity = 0.4f})[At(Part::Powers)].opacity == Approx(0.4f));
    // Off there is only the special attack, under the health bar and whole.
    const Look off{
        .powers = PowerMenu::Off, .across = 0.5f, .height = 0.5f, .powers_opacity = 0.4f};
    CHECK(PlanFor(land, off)[At(Part::Powers)].opacity == 0.0f);
    CHECK(PlanFor(air, off) == PlanFor(air, {}));
    // The others stay where they are without them, until they are in the way.
    const Plan none = PlanFor(land, {.powers = PowerMenu::Off});
    const Plan middle = PlanFor(land, {.powers = PowerMenu::Middle});
    for (const Part p : {Part::Hearts, Part::Held, Part::Effects}) {
        CHECK(middle[At(p)] == none[At(p)]);
    }
    const Plan score = PlanFor(land, {.powers = PowerMenu::Score});
    CHECK(score[At(Part::Effects)] == none[At(Part::Effects)]);
    CHECK(score[At(Part::Hearts)].to.y0 > score[At(Part::Powers)].to.y1); // under them, as large
    CHECK(score[At(Part::Hearts)].to.Width() == Approx(none[At(Part::Hearts)].to.Width()));
}

TEST_CASE("One screen: the game's own parts left out", "[hud]") {
    using namespace UprisingVr::GamePatch;
    struct Memory final : Words {
        std::map<uint32_t, uint32_t> words;
        uint32_t Read(uint32_t at) const override {
            const auto it = words.find(at);
            return it != words.end() ? it->second : 0;
        }
        void Write(uint32_t at, uint32_t value, bool code) override {
            CHECK(code);
            words[at] = value;
        }
    };
    for (const bool usa : {false, true}) {
        Memory memory;
        std::set<uint32_t> sites;
        for (std::size_t i = 0; i < kGameOwn; ++i) {
            const auto code = WithoutCode(static_cast<Own>(i), usa);
            REQUIRE(code.branches.size() == 1);
            CHECK(code.stubs.empty());
            sites.insert(code.branches[0].address);
            memory.words[code.branches[0].address] = code.branches[0].game;
        }
        CHECK(sites.size() == kGameOwn);
        const auto before = memory.words;
        Switch score{[](bool us) { return WithoutCode(Own::Score, us); }};
        Run run{.process = 1, .start = 1, .usa = usa};
        CHECK(score.Set(memory, run, true));
        CHECK(memory.words != before);
        score.TakeOut(memory); // a save state
        CHECK(memory.words == before);
        CHECK(score.Set(memory, run, true));
        run.loads = 1; // a state that has our word all the same
        CHECK_FALSE(score.Set(memory, run, false));
        CHECK(memory.words == before);
    }
    CHECK(WithoutCode(Own::SpecialAttack, false).branches.empty());
}

TEST_CASE("One screen: a part fades while a fighter is behind it", "[hud]") {
    const In in = Battle(1.0f, {Part::Hearts, Part::Powers, Part::PortraitLeft});
    const Plan whole = PlanFor(in, {.portraits = 0.5f});
    Dim dim;
    const auto now = [&](Part p) {
        Plan plan = whole;
        dim.Apply(plan);
        return plan[At(p)].opacity;
    };
    CHECK(now(Part::PortraitLeft) == 0.5f);
    const Box at = whole[At(Part::PortraitLeft)].to;
    const float x = at.x0 + 0.5f * at.Width();
    const Fighters face{{x - 10, at.y1 - 30, x + 10, at.y1 - 10}};
    for (int i = 0; i < 9; ++i) {
        dim.Step(face, 1.0f, 1.0f / 60.0f);
    }
    CHECK(now(Part::PortraitLeft) == Approx(0.5f * 0.6f));
    CHECK(now(Part::Powers) == 1.0f); // each by itself
    for (int i = 0; i < 30; ++i) {
        dim.Step(face, 1.0f, 1.0f / 60.0f);
    }
    CHECK(now(Part::PortraitLeft) == Approx(0.5f * 0.2f));
    for (int i = 0; i < 30; ++i) {
        dim.Step({}, 1.0f, 1.0f / 60.0f);
    }
    CHECK(now(Part::PortraitLeft) == Approx(0.5f));
    // Over the head its picture is empty.
    dim.Step({{x - 10, at.y0, x + 10, at.y0 + 0.2f * at.Height()}}, 1.0f, 0.05f);
    CHECK(now(Part::PortraitLeft) == Approx(0.5f));
    // One that wasn't drawn for a moment starts whole.
    dim.Step(face, 1.0f, 0.1f);
    Plan none = PlanFor(Battle(1.0f, {}), {});
    dim.Apply(none);
    CHECK(now(Part::PortraitLeft) == 0.5f);
}

TEST_CASE("One screen: the fighters in a wide picture", "[hud]") {
    // The game's box is in the squeezed picture and as wide as if it weren't.
    const Plan whole = PlanFor(Battle(1.4f, {Part::Powers}), {});
    const Box at = whole[At(Part::Powers)].to;
    for (const auto& [beside, fades] : {std::pair{-1.0f, true}, std::pair{1.0f, false}}) {
        Dim dim;
        Plan plan = whole;
        dim.Apply(plan);
        const float middle = (at.x1 + 20.0f + beside) / 1.4f;
        dim.Step({{middle - 20, at.y0, middle + 20, at.y1}}, 1.4f, 0.1f);
        plan = whole;
        dim.Apply(plan);
        CHECK((plan[At(Part::Powers)].opacity < 1.0f) == fades);
    }
}

TEST_CASE("One screen: the game's boxes come out once", "[hud]") {
    using namespace UprisingVr::GamePatch;
    struct Memory final : Words {
        std::map<uint32_t, uint32_t> words;
        uint32_t Read(uint32_t at) const override {
            const auto it = words.find(at);
            return it != words.end() ? it->second : 0;
        }
        void Write(uint32_t at, uint32_t value, bool) override {
            words[at] = value;
        }
    } memory;
    for (const bool usa : {false, true}) {
        const Code code = BoxesCode(usa);
        uint32_t end = kDimWords;
        for (const auto& w : code.stubs) {
            CHECK(w.address == end);
            end += 4;
        }
        // As the stub leaves it: the first behind it, the second and the count in the gap.
        for (uint32_t i = 0; i < 4; ++i) {
            memory.words[end + 4 * i] = std::bit_cast<uint32_t>(static_cast<float>(i));
            memory.words[kDimMore + 4 * i] = std::bit_cast<uint32_t>(static_cast<float>(10 + i));
        }
        CHECK(end + 16 == kWordsEnd);
        CHECK(kDimMore + 20 == kPitWords);
        for (const auto& w : UprisingVr::Refresh::MakeCode(usa).stubs) {
            CHECK(w.address < kDimMore);
        }
        memory.words[kDimMore + 16] = 2;
        const auto two = TakeFighters(memory);
        REQUIRE(two);
        CHECK(*two == Fighters{{0, 1, 2, 3}, {10, 11, 12, 13}});
        CHECK_FALSE(TakeFighters(memory)); // it hasn't looked again
        memory.words[kDimMore + 16] = 0;
        CHECK(TakeFighters(memory)->empty());
    }
}

TEST_CASE("One screen: no cut edge, no line on a card's rim", "[hud]") {
    const Plan plan = PlanFor(Battle(1.0f, {Part::Hearts, Part::Power, Part::Popup}), {});
    CHECK(plan[At(Part::Hearts)].rise > 0.0f);
    CHECK(plan[At(Part::Popup)].heading > 0.0f);
    CHECK(plan[At(Part::Power)].rise == 0.0f);
    CHECK(plan[At(Part::Power)].heading == 0.0f);
}

TEST_CASE("One screen: the portraits in the picture's lower corners", "[hud]") {
    const auto both = [](float wide, const Look& look) {
        const Plan plan = PlanFor(
            Battle(wide, {Part::Hearts, Part::Power, Part::PortraitLeft, Part::PortraitRight}),
            look);
        return std::pair{plan[At(Part::PortraitLeft)], plan[At(Part::PortraitRight)]};
    };
    for (const float wide : {1.0f, 1.0667f, 1.4f, 2.1333f}) {
        for (const float size : {0.4f, 1.0f, 2.0f}) {
            const auto [left, right] = both(wide, {.size = size});
            CHECK(left.to.x0 == 0.0f);
            CHECK(right.to.x1 == Approx(400.0f * wide));
            CHECK(left.to.y1 == Approx(240.0f));
            CHECK(right.to.y1 == Approx(240.0f));
            CHECK(left.fade == 0.0f); // the picture's edge cuts it
            CHECK(right.fade == 0.0f);
            CHECK(left.to.Height() == Approx(right.to.Height()));
            CHECK(left.to.Height() >= 0.5f * 240.0f * std::min(size, 1.0f) - 0.1f);
        }
        // With the special attack over the right one it only gets smaller, still in its corner.
        const auto over = both(wide, {.size = 2.0f, .powers = PowerMenu::Score}).second.to;
        CHECK(over.x1 == Approx(400.0f * wide));
        CHECK(over.y1 == Approx(240.0f));
        CHECK(over.Height() > 0.15f * 240.0f);
        const auto [left, right] = both(wide, {.foot = true}); // the training's counters are there
        CHECK(left.to.y1 < 240 - kFootHigh);
        CHECK(left.fade > 0.0f);
        CHECK(right.to.y1 == left.to.y1);
    }
    CHECK(both(1.4f, {}).first.to.Height() == Approx(120.0f));
    CHECK(both(2.1333f, {}).first.to.Height() > 150.0f); // there is room for more
}

TEST_CASE("One screen: a click on the powers", "[hud]") {
    const Plan land = PlanFor(Battle(1.4f, {Part::Hearts, Part::Powers}), {});
    const Box to = land[At(Part::Powers)].to;
    const float k = to.Width() / 136.0f;
    // The middle one of the three: 47 to 85 across, 202 to 240 down on the bottom screen.
    Part on{};
    const auto middle = TouchAt(land, to.x0 + 66.0f * k, to.y0 + 20.0f * k, &on);
    REQUIRE(middle);
    CHECK(on == Part::Powers);
    CHECK(middle->first == Approx(66.0f));
    CHECK(middle->second == Approx(218.0f));
    CHECK_FALSE(TouchAt(land, to.x0 + 66.0f * k, to.y0 + 52.0f * k)); // its name
    // Just beside the list is the nearest power, and nothing the game does nothing with.
    const auto left = TouchAt(land, to.x0 - 5.0f, to.y0 - 5.0f);
    REQUIRE(left);
    CHECK((left->first >= 8.0f && left->first < 46.0f && left->second >= 199.0f));
    const auto right = TouchAt(land, to.x1 + 5.0f, to.y0 + 43.0f * k);
    REQUIRE(right);
    CHECK((right->first > 87.0f && right->first <= 125.0f && right->second <= 237.0f));
    CHECK_FALSE(TouchAt(land, to.x1 + 7.0f, to.y0 + 20.0f * k));
    CHECK_FALSE(TouchAt(land, 280.0f, 120.0f));
    const auto hearts = land[At(Part::Hearts)].to;
    CHECK_FALSE(TouchAt(land, hearts.x0 + 5.0f, hearts.y0 + 5.0f));

    const Plan air = PlanFor(Battle(1.0f, {Part::Power}), {});
    const Box dot = air[At(Part::Power)].to;
    const auto at = TouchAt(air, dot.x0 + 0.25f * dot.Width(), dot.y0 + 0.5f * dot.Height(), &on);
    REQUIRE(at);
    CHECK(on == Part::Power); // no tap follows there
    CHECK(at->first == Approx(27.0f));
    CHECK(at->second == Approx(216.0f).margin(0.6f));
}

namespace {
/// The game's own way with a finger on a power, in its readings: down names it, up uses it, but not
/// after 0.3 s or more than 12 pixels, and not again for about 0.25 s.
struct GamePower {
    int used = 0, down = 0, since = 1000;
    float from = 0, way = 0;
    bool was = false;
    void Read(const Touch& t) {
        ++since;
        const float x = t.x * 320.0f;
        if (t.pressed) {
            from = was ? from : x;
            down = was ? down + 1 : 0;
            way = was ? std::max(way, std::abs(x - from)) : 0.0f;
        } else if (was && down <= 70 && way <= 12.0f && since > 58) {
            ++used;
            since = 0;
        }
        was = t.pressed;
    }
};
/// Pulls for so many readings, moved evenly to `to` (pixels) on the way.
int Uses(int held, float to = 65.0f, bool on_power = true) {
    PowerTap tap;
    GamePower game;
    for (int i = 0; i < held + 200; ++i) {
        const float x =
            65.0f + (to - 65.0f) * static_cast<float>(std::min(i, held)) / static_cast<float>(held);
        game.Read(tap.Update({x / 320.0f, 0.9f, i < held}, on_power));
    }
    CHECK_FALSE(tap.Busy());
    return game.used;
}
} // namespace

TEST_CASE("One screen: a pull on a power uses it once, however long", "[hud]") {
    for (int held = 1; held < 700; ++held) {
        CAPTURE(held);
        REQUIRE(Uses(held) == 1);
    }
    CHECK(Uses(30, 80.0f) == 1); // a beam isn't still
    CHECK(Uses(300, 80.0f) == 1);
    CHECK(Uses(30, 105.0f) == 0); // the list was dragged
    CHECK(Uses(300, 105.0f) == 0);
    CHECK(Uses(300, 65.0f, false) == 0); // not one of ours: the game's own way
}

TEST_CASE("One screen: one pull after another on the powers", "[hud]") {
    PowerTap tap;
    // A press that began beside them never becomes one on them.
    CHECK(tap.Update({0.2f, 0.9f, true}, false).pressed);
    CHECK(tap.Update({0.2f, 0.9f, true}, true).pressed);
    CHECK_FALSE(tap.Busy());
    CHECK_FALSE(tap.Update({0.2f, 0.9f, false}, true).pressed);
    // A very short one stays down long enough to be seen.
    CHECK(tap.Update({0.2f, 0.9f, true}, true).pressed);
    for (int i = 1; i < PowerTap::kTap; ++i) {
        REQUIRE(tap.Update({0.0f, 0.0f, false}, false) == Touch{0.2f, 0.9f, true});
    }
    CHECK_FALSE(tap.Update({0.0f, 0.0f, false}, false).pressed);
    CHECK(tap.Busy());
}

TEST_CASE("hud: with both screens the game's own parts are all there", "[hud]") {
    Hide(Own::Score, true);
    CHECK(LeftOut(Own::Score, false));
    CHECK_FALSE(LeftOut(Own::Score, true)); // its row is gone then
    CHECK_FALSE(LeftOut(Own::HealthBar, false));
    CHECK(Hidden(Own::Score)); // kept for one screen
    Hide(Own::Score, false);
}

TEST_CASE("hud: the bar is asked for again after a battle and after a save state", "[hud]") {
    BarAsked asks;
    CHECK(asks.Update(true, 0));
    CHECK_FALSE(asks.Update(false, 0));
    CHECK(asks.Update(false, 1)); // from battle to battle
    CHECK_FALSE(asks.Update(false, 1));
    CHECK(asks.Update(true, 1));
}

TEST_CASE("hud: Power Menu at Off has no item box in Angel's Aim either", "[hud]") {
    namespace Hud2 = FrameXr::Kiu::Hud2;
    CHECK(Hud2::NoItemBox(false, true));
    CHECK(Hud2::NoItemBox(true, true));
    CHECK(Hud2::NoItemBox(true, false));
    CHECK_FALSE(Hud2::NoItemBox(false, false)); // without ways: the game's box in its place
}

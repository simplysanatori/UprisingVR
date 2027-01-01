// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/one_screen/hud/dim.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/shape/hud_place.h"
#include "video_core/kiu_effects.h"

using Catch::Approx;
using namespace UprisingVr;
using namespace UprisingVr::Hud;
using VideoCore::KiuHud::As;
using VideoCore::KiuHud::Vertex;

namespace {

constexpr float kShapes[] = {0.8f, 1.0f, 1.0667f, 1.4f, 2.1333f}; // 4:3 to 32:9
constexpr Placed kAll[] = {Placed::HealthBar, Placed::Score, Placed::Portraits, Placed::Subtitles,
                           Placed::Hearts,    Placed::Held,  Placed::Effects};

std::size_t At(Part p) {
    return static_cast<std::size_t>(p);
}
In Land(float wide) {
    In in;
    in.wide = wide;
    in.at[At(Part::Hearts)] = {215, 0, 320, 50};
    in.at[At(Part::Powers)] = {0, 160, 136, 240};
    in.at[At(Part::Held)] = {286, 206, 320, 240};
    in.at[At(Part::Effects)] = {0, 0, VideoCore::KiuEffects::Wide(3), VideoCore::KiuEffects::kHigh};
    return in;
}
In Talk(In in) {
    in.at[At(Part::PortraitLeft)] = {-5, -16, 251, 240};
    in.at[At(Part::PortraitRight)] = {69, -16, 325, 240};
    return in;
}
In Air(float wide) {
    In in = Land(wide);
    in.at[At(Part::Powers)] = in.at[At(Part::Held)] = {};
    in.at[At(Part::Power)] = {5, 192, 93, 240};
    return in;
}
Places With(Placed part, float across, float up) {
    Places out;
    out[part] = {across, up};
    return out;
}
/// Its pixels in a picture as wide as the plan's.
Box Scaled(const Box& b, float wide) {
    const float n = std::min(wide, 1.0f);
    return {b.x0 * n, b.y0 * n, b.x1 * n, b.y1 * n};
}
GameParts Game(const Places& places, float wide) {
    return GamePartsFor(places, 400.0f * std::max(wide, 1.0f), 240.0f / std::min(wide, 1.0f));
}
bool Near(const Box& a, const Box& b, float by = 0.05f) {
    return std::abs(a.x0 - b.x0) < by && std::abs(a.y0 - b.y0) < by && std::abs(a.x1 - b.x1) < by &&
           std::abs(a.y1 - b.y1) < by;
}
bool Inside(const Box& b, float wide) {
    return b.x0 >= -0.05f && b.y0 >= -0.05f && b.x1 <= 400.0f * wide + 0.05f && b.y1 <= 240.05f;
}

/// Quads by the game's pixels, of its 400 x 240.
std::vector<Vertex> Quads(std::initializer_list<Box> boxes) {
    std::vector<Vertex> out;
    for (const Box& b : boxes) {
        const auto at = [](float x, float y) {
            return Vertex{1.0f - y / 120.0f, 1.0f - x / 200.0f, 0.0f, 1.0f};
        };
        for (const Vertex& v : {at(b.x0, b.y0), at(b.x1, b.y0), at(b.x0, b.y1), at(b.x1, b.y0),
                                at(b.x1, b.y1), at(b.x0, b.y1)}) {
            out.push_back(v);
        }
    }
    return out;
}
/// Where they come out in the picture.
Box Drawn(const std::vector<Vertex>& v, float wide, std::size_t from = 0, std::size_t n = 0) {
    Box b{1e9f, 1e9f, -1e9f, -1e9f};
    for (std::size_t i = from; i < (n ? from + n : v.size()); ++i) {
        const float x = (1.0f - v[i].y) * 200.0f * wide, y = (1.0f - v[i].x) * 120.0f;
        b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x), std::max(b.y1, y)};
    }
    return b;
}
struct MovedFor {
    MovedFor(const Places& places, float wide) {
        const GameParts parts = Game(places, wide);
        Shape::g_moved = {parts.bar_moved, parts.score_moved, parts.words_moved};
    }
    ~MovedFor() {
        Shape::g_moved = {};
    }
};

} // namespace

TEST_CASE("HUD places: nothing moved is as it was", "[places]") {
    for (const float wide : kShapes) {
        const GameParts parts = Game({}, wide);
        const float w = 400.0f * std::max(wide, 1.0f), h = 240.0f / std::min(wide, 1.0f);
        CHECK(parts.bar == Box{0, 0, kBarWide, kRowFoot});
        CHECK(parts.score == Box{w - kScoreWide, 0, w, kRowFoot});
        CHECK(parts.words ==
              Box{0.5f * w - kWordsAside, h - kWordsHigh, 0.5f * w + kWordsAside, h});
        CHECK_FALSE((parts.bar_moved.Any() || parts.score_moved.Any() || parts.words_moved.Any()));
        CHECK(PlanFor(Land(wide), {}) == PlanFor(Land(wide), {.places = Places{}}));
    }
    CHECK_FALSE(PlacesNow().Any());
    // At the game's own shape no vertex is touched.
    const auto was = Quads({{10, 4, 140, 30}});
    auto v = was;
    CHECK_FALSE(Shape::PlaceWide(v.data(), v.size(), As::Piece, 1.0f));
    CHECK(std::memcmp(v.data(), was.data(), v.size() * sizeof(Vertex)) == 0);
}

TEST_CASE("HUD places: the game's own three", "[places]") {
    for (const float wide : kShapes) {
        INFO("wide " << wide);
        const float w = 400.0f * std::max(wide, 1.0f), h = 240.0f / std::min(wide, 1.0f);
        // As asked for, one alone.
        GameParts parts = Game(With(Placed::HealthBar, 0.1f, -0.5f), wide);
        CHECK(parts.bar.x0 == Approx(0.1f * w));
        CHECK(parts.bar.y0 == Approx(0.5f * h));
        CHECK_FALSE((parts.score_moved.Any() || parts.words_moved.Any()));
        parts = Game(With(Placed::Subtitles, 0.0f, 0.3f), wide);
        CHECK(parts.words.y1 == Approx(0.7f * h));
        // As far as there is picture.
        parts = Game(With(Placed::Score, 1.0f, -0.4f), wide);
        CHECK(parts.score.x1 == Approx(w));
        parts = Game(With(Placed::HealthBar, -1.0f, 1.0f), wide);
        CHECK(parts.bar == Box{0, 0, kBarWide, kRowFoot});
        // The score where the bar is: the bar gives way.
        parts = Game(With(Placed::Score, -1.0f, 0.0f), wide);
        CHECK(parts.score.x0 == Approx(0.0f));
        CHECK_FALSE(Meet(parts.score, parts.bar));
        CHECK(parts.bar_moved.Any());
    }
    int bad = 0;
    for (const float wide : kShapes) {
        const float w = 400.0f * std::max(wide, 1.0f), h = 240.0f / std::min(wide, 1.0f);
        for (int i = 0; i < 4096; ++i) {
            const auto at = [i](int digit) {
                return 0.5f * static_cast<float>((i >> (2 * digit) & 3) - 1);
            };
            Places places;
            places[Placed::HealthBar] = {at(0), at(1)};
            places[Placed::Score] = {at(2), at(3)};
            places[Placed::Subtitles] = {at(4), at(5)};
            const GameParts parts = Game(places, wide);
            const Box line{parts.words.x0 + 30, parts.words.y0, parts.words.x1 - 30,
                           parts.words.y1};
            const Box all[] = {parts.bar, parts.score, line};
            for (int k = 0; k < 3; ++k) {
                bad += all[k].x0 < -0.05f || all[k].y0 < -0.05f || all[k].x1 > w + 0.05f ||
                       all[k].y1 > h + 0.05f || Meet(all[k], all[(k + 1) % 3], -0.05f);
            }
        }
    }
    CHECK(bad == 0);
}

TEST_CASE("HUD places: drawn where the plan has them", "[places]") {
    Places places;
    places[Placed::HealthBar] = {0.3f, -0.6f};
    places[Placed::Score] = {-0.2f, -0.3f};
    places[Placed::Subtitles] = {0.05f, 0.2f};
    for (const float wide : kShapes) {
        INFO("wide " << wide);
        const GameParts parts = Game(places, wide);
        const MovedFor moved{places, wide};
        // The bar in two draws, the wing and what reaches in to the middle: still one.
        auto wing = Quads({{0, 0, 40, 34}}), fill = Quads({{36, 6, 146, 30}});
        CHECK(Shape::PlaceWide(wing.data(), wing.size(), As::Piece, wide));
        CHECK(Shape::PlaceWide(fill.data(), fill.size(), As::Piece, wide));
        Box at = Drawn(wing, wide);
        at.x1 = Drawn(fill, wide).x1;
        CHECK(Near(at, Scaled(parts.bar, wide)));
        auto score = Quads({{318, 0, 360, 34}, {360, 0, 400, 34}});
        CHECK(Shape::PlaceWide(score.data(), score.size(), As::Piece, wide));
        CHECK(Near(Drawn(score, wide), Scaled(parts.score, wide)));
        auto battery = Quads({{380, 0, 400, 12}});
        Shape::PlaceWide(battery.data(), battery.size(), As::WithScore, wide);
        CHECK(Drawn(battery, wide).x1 == Approx(Scaled(parts.score, wide).x1));
        CHECK(Drawn(battery, wide).y0 == Approx(Scaled(parts.score, wide).y0));
        auto words = Quads({{20, 190, 380, 240}});
        CHECK(Shape::PlaceWide(words.data(), words.size(), As::Subtitle, wide));
        CHECK(Near(Drawn(words, wide), Scaled(parts.words, wide)));
        // In one draw with the other: each quad by itself.
        auto both = Quads({{0, 0, 146, 34}, {318, 0, 400, 34}});
        CHECK(Shape::PlaceWide(both.data(), both.size(), As::Piece, wide));
        CHECK(Near(Drawn(both, wide, 0, 6), Scaled(parts.bar, wide)));
        CHECK(Near(Drawn(both, wide, 6, 6), Scaled(parts.score, wide)));
        // Nothing else: a mark in the corner, the counters, the reticle, a fade, the world's.
        const auto same = [&](std::initializer_list<Box> boxes, As as) {
            auto now = Quads(boxes), before = now;
            Shape::PlaceWide(now.data(), now.size(), as, wide);
            const Shape::Moved kept = std::exchange(Shape::g_moved, {});
            Shape::PlaceWide(before.data(), before.size(), as == As::Marks ? As::Piece : as, wide);
            Shape::g_moved = kept;
            return std::memcmp(now.data(), before.data(), now.size() * sizeof(Vertex)) == 0;
        };
        CHECK(same({{0, 0, 20, 20}}, As::Marks));
        CHECK(same({{0, 0, 20, 20}, {380, 110, 400, 130}}, As::Marks));
        CHECK(same({{10, 200, 150, 236}}, As::Piece));
        CHECK(same({{190, 110, 210, 130}}, As::Reticle));
        CHECK(same({{0, 0, 400, 240}}, As::Piece));
        CHECK(same({{0, 0, 400, 30}}, As::Piece));
        CHECK(same({{0, 0, 40, 20}}, As::Not));
    }
}

TEST_CASE("HUD places: the parts of the bottom screen", "[places]") {
    for (const float wide : kShapes) {
        INFO("wide " << wide);
        const float w = 400.0f * wide;
        const Plan usual = PlanFor(Land(wide), {});
        // Each alone, as far as asked for and as large.
        for (const auto& [part, placed] :
             {std::pair{Part::Hearts, Placed::Hearts}, std::pair{Part::Held, Placed::Held},
              std::pair{Part::Effects, Placed::Effects}}) {
            const float across = part == Part::Effects ? 0.05f : -0.05f;
            const Plan plan = PlanFor(Land(wide), {.places = With(placed, across, -0.15f)});
            Box to = usual[At(part)].to;
            to = {to.x0 + across * w, to.y0 + 36, to.x1 + across * w, to.y1 + 36};
            INFO("part " << At(part));
            CHECK(Near(plan[At(part)].to, to, 0.1f));
        }
        // They go with the health bar and the score.
        const Plan down = PlanFor(Land(wide), {.places = With(Placed::HealthBar, 0.0f, -0.3f)});
        for (const Part part : {Part::Powers, Part::Effects}) {
            CHECK(down[At(part)].to.y0 > usual[At(part)].to.y0 + 20.0f);
            CHECK(down[At(part)].to.y0 >= 0.3f * 240.0f + kRowFoot * std::min(wide, 1.0f) - 0.1f);
        }
        CHECK(down[At(Part::Hearts)] == usual[At(Part::Hearts)]);
        const Plan in = PlanFor(Land(wide), {.places = With(Placed::Score, -0.1f, -0.1f)});
        CHECK(Near(in[At(Part::Hearts)].to,
                   {usual[At(Part::Hearts)].to.x0 - 0.1f * w, usual[At(Part::Hearts)].to.y0 + 24,
                    usual[At(Part::Hearts)].to.x1 - 0.1f * w, usual[At(Part::Hearts)].to.y1 + 24},
                   0.1f));
        CHECK(in[At(Part::Powers)] == usual[At(Part::Powers)]);
        // What is under one that has gone closes up.
        CHECK(PlanFor(Land(wide), {.places = With(Placed::Hearts, 0.0f, -0.6f)})[At(Part::Held)]
                  .to.y0 < usual[At(Part::Held)].to.y0);
    }
}

TEST_CASE("HUD places: the characters", "[places]") {
    for (const float wide : kShapes) {
        INFO("wide " << wide);
        const float w = 400.0f * wide;
        const In in = Talk(Air(wide));
        const Plan usual = PlanFor(in, {});
        const Plan up = PlanFor(in, {.places = With(Placed::Portraits, 0.0f, 0.1f)});
        for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
            CHECK(up[At(p)].to.y1 == Approx(216.0f));
            CHECK(up[At(p)].fade > 0.0f); // the figure's cut edge
            CHECK(usual[At(p)].fade == 0.0f);
        }
        // Both to the same side, never past each other.
        const Plan right = PlanFor(in, {.places = With(Placed::Portraits, 1.0f, 0.0f)});
        CHECK(right[At(Part::PortraitRight)].to.x1 == Approx(w));
        CHECK(right[At(Part::PortraitLeft)].to.x0 > usual[At(Part::PortraitLeft)].to.x0);
        CHECK_FALSE(
            Meet(right[At(Part::PortraitLeft)].to, right[At(Part::PortraitRight)].to, -0.05f));
        // Subtitles moved up aren't over them.
        const Places words = With(Placed::Subtitles, 0.0f, 0.3f);
        const Plan under = PlanFor(in, {.places = words});
        const Box said = Scaled(Game(words, wide).words, wide);
        for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
            CHECK_FALSE(Meet(under[At(p)].to, said, -0.05f));
            CHECK(under[At(p)].to.Width() > 0.25f * usual[At(p)].to.Width());
        }
    }
}

TEST_CASE("HUD places: a mark along the foot moves nothing of the player's", "[places]") {
    for (const float wide : kShapes) {
        INFO("wide " << wide);
        // All of them in the lower half, as in a run where they jumped.
        Places all;
        all[Placed::HealthBar] = {0.17f, -0.16f};
        all[Placed::Score] = {-0.22f, -0.22f};
        all[Placed::Portraits] = {0.11f, 0.11f};
        all[Placed::Subtitles] = {0.15f, 0.21f};
        all[Placed::Hearts] = {-0.16f, -0.34f};
        all[Placed::Held] = {-0.45f, -0.37f};
        all[Placed::Effects] = {-0.1f, -0.21f};
        for (const In& in : {Land(wide), Talk(Land(wide)), Talk(Air(wide))}) {
            const Plan plan = PlanFor(in, {.places = all});
            const Plan marked = PlanFor(in, {.foot = true, .places = all});
            for (std::size_t p = 0; p < plan.size(); ++p) {
                INFO("part " << p);
                CHECK(marked[p] == plan[p]);
            }
        }
        // Each alone, and what goes with it.
        for (const auto& [part, placed, across, up] :
             {std::tuple{Part::Hearts, Placed::Hearts, 0.0f, -0.6f},
              std::tuple{Part::Held, Placed::Held, -0.1f, -0.5f},
              std::tuple{Part::Effects, Placed::Effects, 0.0f, -0.6f},
              std::tuple{Part::Hearts, Placed::Score, 0.0f, -0.7f},
              std::tuple{Part::Held, Placed::Score, 0.0f, -0.5f},
              std::tuple{Part::Powers, Placed::HealthBar, 0.0f, -0.6f}}) {
            INFO("part " << At(part) << " by " << static_cast<int>(placed));
            const Places places = With(placed, across, up);
            CHECK(PlanFor(Land(wide), {.foot = true, .places = places})[At(part)].to ==
                  PlanFor(Land(wide), {.places = places})[At(part)].to);
        }
        const Places up = With(Placed::Portraits, 0.0f, 0.1f);
        const In in = Talk(Air(wide));
        const Plan marked = PlanFor(in, {.foot = true, .places = up});
        for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
            CHECK(marked[At(p)] == PlanFor(in, {.places = up})[At(p)]);
        }
    }
}

TEST_CASE("HUD places: in the picture, over nothing, and a click where they are", "[places]") {
    int bad = 0, crowded = 0;
    std::string first;
    const auto fault = [&](bool is, const std::string& what) {
        if (is && bad++ < 12) {
            first += what + "\n";
        }
    };
    uint32_t seed = 1;
    const auto any = [&seed] { // -1 to 1, now and then nothing
        seed = seed * 1664525u + 1013904223u;
        const int v = static_cast<int>(seed >> 16) % 26 - 13;
        return std::abs(v) > 10 ? 0.0f : 0.1f * static_cast<float>(v);
    };
    for (const float wide : kShapes) {
        for (const float size : {0.4f, 1.0f, 2.0f}) {
            for (int i = 0; i < 1500; ++i) {
                In in = i % 2 ? Land(wide) : Air(wide);
                if (i % 3 == 0) {
                    in = Talk(in);
                }
                if (i % 5 == 0) {
                    in.at[At(Part::Popup)] = {23, 118, 301, 191};
                }
                Look look{.size = size, .foot = i % 7 == 0};
                if (i % 4 == 0) {
                    look.powers = static_cast<PowerMenu>(1 + i / 4 % 3);
                    look.across = any();
                    look.height = any();
                }
                for (const Placed part : kAll) {
                    if ((seed >> 20) % 3 != 0) {
                        look.places[part] = {any(), any()};
                    } else {
                        any();
                    }
                }
                const Plan plan = PlanFor(in, look);
                const GameParts game = Game(look.places, wide);
                const std::string text = "wide " + std::to_string(wide) + " size " +
                                         std::to_string(size) + " case " + std::to_string(i) + " ";
                const auto talks = [](std::size_t p) {
                    return p == At(Part::PortraitLeft) || p == At(Part::PortraitRight);
                };
                for (std::size_t p = 0; p < plan.size(); ++p) {
                    const Box& to = plan[p].to;
                    if (in.at[p].Empty() || !(plan[p].opacity > 0.0f)) {
                        fault(!in.at[p].Empty(), text + "gone " + std::to_string(p));
                        continue;
                    }
                    fault(!Inside(to, wide), text + "outside " + std::to_string(p));
                    const float k = to.Width() / plan[p].from.Width();
                    fault(std::abs(to.Height() / plan[p].from.Height() - k) > 0.001f,
                          text + "stretched " + std::to_string(p));
                    fault(Meet(to, Scaled(game.bar, wide), -0.05f) ||
                              Meet(to, Scaled(game.score, wide), -0.05f) ||
                              (!talks(p) && Meet(to, Scaled(game.words, wide), -0.05f)),
                          text + "over the game's own " + std::to_string(p));
                    for (std::size_t other = 0; other < p; ++other) {
                        const bool popup = (other == At(Part::Popup) || p == At(Part::Popup)) &&
                                           (talks(other) || talks(p));
                        const bool over = !popup && plan[other].opacity > 0.0f &&
                                          Meet(to, plan[other].to, -0.05f);
                        // Everything about at 200 %: no room is left for the second one.
                        const bool full = size == 2.0f && talks(other) && talks(p);
                        crowded += over && full;
                        fault(over && !full,
                              text + std::to_string(p) + " over " + std::to_string(other));
                    }
                }
                if (i % 2) {
                    const auto& at = plan[At(Part::Powers)];
                    const float k = at.to.Width() / at.from.Width();
                    for (const float x : {27.0f, 66.0f, 106.0f}) {
                        Part on{};
                        const auto touch =
                            TouchAt(plan, at.to.x0 + x * k, at.to.y0 + 20.0f * k, &on);
                        fault(!touch || on != Part::Powers || std::abs(touch->first - x) > 0.1f,
                              text + "click");
                    }
                }
            }
        }
    }
    INFO(first);
    CHECK(bad == 0);
    CHECK(crowded < 10); // of 22500
}

TEST_CASE("HUD places: only the game's fade goes with the bar and the score", "[places]") {
    struct Memory final : GamePatch::Words {
        std::map<uint32_t, uint32_t> words;
        uint32_t Read(uint32_t at) const override {
            const auto it = words.find(at);
            return it != words.end() ? it->second : 0;
        }
        void Write(uint32_t at, uint32_t value, bool) override {
            words[at] = value;
        }
    } memory;
    const auto to = [](uint32_t at, uint32_t word) {
        const auto by = static_cast<int32_t>(word << 8) >> 6;
        return at + 8 + static_cast<uint32_t>(by);
    };
    for (const bool usa : {false, true}) {
        const GamePatch::Code code = FadePlacesCode(usa);
        REQUIRE(code.branches.size() == 2);
        CHECK(code.stubs.front().address == GamePatch::kFadeWords + 16);
        CHECK(code.stubs.back().address < GamePatch::kViewWords);
        CHECK(to(code.branches[0].address, code.branches[0].ours) == code.stubs[0].address);
        CHECK(to(code.branches[1].address, code.branches[1].ours) == code.stubs[7].address);
        for (const int end : {6, 13}) { // back behind where it came from
            CHECK(to(code.stubs[end].address, code.stubs[end].value) ==
                  code.branches[end / 7].address + 4);
        }
        // Each of the four numbers by the word that loads it.
        for (const auto& [stub, number] :
             {std::pair{2, 0u}, std::pair{3, 1u}, std::pair{9, 2u}, std::pair{10, 3u}}) {
            const auto& w = code.stubs[static_cast<std::size_t>(stub)];
            CHECK(w.address + 8 - 4 * (w.value & 0xFF) == GamePatch::kFadeWords + 4 * number);
        }
        CHECK(code.branches[1].address - code.branches[0].address == 0x1C);
    }
    WriteFadePlaces(memory, {0.25f, -0.5f}, {-0.1f, 0.1f});
    const auto number = [&](uint32_t i) {
        return std::bit_cast<float>(memory.words[GamePatch::kFadeWords + 4 * i]);
    };
    CHECK(number(0) == Approx(100.0f));
    CHECK(number(1) == Approx(-40.0f));
    CHECK(number(2) == Approx(120.0f)); // down
    CHECK(number(3) == Approx(-24.0f));
}

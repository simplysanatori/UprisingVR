// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "video_core/kiu_hud_apart.h"

namespace A = VideoCore::KiuHudApart;
namespace H = VideoCore::KiuHud;
using Catch::Approx;

namespace {
/// First person's screen as on the Frame, the settings as they come.
H::Place Battle() {
    return H::PlaceFor({}, 1.43f, 1.2f, 0.0f);
}
/// Where the viewport puts a point of the screen: a row and a column of the picture.
float Row(const A::Viewport& v, float up) {
    return static_cast<float>(v.x) + 0.5f * (up + 1.0f) * static_cast<float>(v.width);
}
float Column(const A::Viewport& v, float across) {
    return static_cast<float>(v.y) + 0.5f * (1.0f - across) * static_cast<float>(v.height);
}
} // namespace

TEST_CASE("KiuHudApart: the picture is of all the places the 2D goes to", "[frame_xr]") {
    const H::Place p = Battle();
    const VideoCore::KiuHud2::ScreenRect also{-0.9f, 0.1f, -0.2f, 0.3f};
    const A::Rect r = A::RectFor(p, also);
    REQUIRE_FALSE(r.Empty());
    CHECK(r.left <= -0.9f);
    CHECK(r.right >= p.score_across + p.half_across * H::kScoreRight);
    CHECK(r.up >= p.bar_up + p.half_up * H::kGroupUp);
    CHECK(r.up >= p.edge_up + p.edge_half_up);
    CHECK(r.down <= p.middle_up - p.half_up);
    CHECK(r.down <= p.subtitle_up);
    CHECK(r.left >= -1.0f);
    CHECK(r.right <= 1.0f);
    // It holds still for a small change of what is in it, and there is none without a place.
    CHECK(A::RectFor(p, {-0.899f, 0.1f, -0.2f, 0.3f}) == r);
    CHECK(A::RectFor({}, also).Empty());
}

TEST_CASE("KiuHudApart: the game's whole screen goes so that the part fills the picture",
          "[frame_xr]") {
    const A::Rect r{-0.5f, 0.75f, -0.25f, 0.5f};
    const A::Viewport v = A::ViewportFor(r);
    CHECK(Row(v, r.down) == Approx(0.0f).margin(1.0f));
    CHECK(Row(v, r.up) == Approx(A::kHigh).margin(1.0f));
    CHECK(Column(v, r.right) == Approx(0.0f).margin(1.0f));
    CHECK(Column(v, r.left) == Approx(A::kWide).margin(1.0f));
}

TEST_CASE("KiuHudApart: the layer shows what is drawn alone", "[frame_xr]") {
    const A::Rect in{-0.5f, 0.5f, -0.4f, 0.6f};
    const A::Pixels p = A::PixelsOf({-0.25f, 0.0f, 0.35f, 0.5f}, in, 1000, 500);
    CHECK(p.x == Approx(249).margin(1));
    CHECK(p.width == Approx(252).margin(2));
    CHECK(p.y == Approx(49).margin(1));
    CHECK(p.height == Approx(77).margin(2));
    // They are where they were: the place is the pixels', not the box's.
    const A::Rect r = A::RectOf(p, in, 1000, 500);
    CHECK(r.left == Approx(-0.5f + 0.001f * static_cast<float>(p.x)));
    CHECK(r.up == Approx(0.6f - 0.002f * static_cast<float>(p.y)));
    CHECK(r.left <= -0.25f);
    CHECK(r.right >= 0.0f);
    CHECK(r.down <= 0.35f);
    CHECK(r.up >= 0.5f);
    CHECK(A::PixelsOf({}, in, 1000, 500).width == 0);
    CHECK(A::PixelsOf({0.7f, 0.9f, 0.0f, 0.1f}, in, 1000, 500).width == 0); // beside it
    // A draw's box: the game's x is up, its y to the left.
    A::Bounds b;
    b.Add(0.1f, -0.3f);
    b.Add(0.2f, 0.4f);
    CHECK(b.OnScreen() == A::Rect{-0.4f, 0.3f, 0.1f, 0.2f});
    CHECK(A::Bounds{}.OnScreen().Empty());

    // Words as MoveSubtitle leaves them: where they show, not times first person's factors.
    namespace H = VideoCore::KiuHud;
    H::Wanted wanted;
    const H::Place place = H::PlaceFor(wanted, 1.96f, 1.48f, 0.0f);
    std::array<H::Vertex, 6> words{{{-0.5f, 0.8f, -0.9f, 1.0f},
                                    {-0.5f, -0.8f, -0.9f, 1.0f},
                                    {-0.9f, 0.8f, -0.9f, 1.0f},
                                    {-0.5f, -0.8f, -0.9f, 1.0f},
                                    {-0.9f, -0.8f, -0.9f, 1.0f},
                                    {-0.9f, 0.8f, -0.9f, 1.0f}}};
    REQUIRE(H::MoveSubtitle(words.data(), words.size(), place, 3.0f, 3.1f));
    A::Bounds at;
    for (const H::Vertex& v : words) {
        at.AddDrawn(v, 3.0f, 3.1f);
    }
    const A::Rect all = A::RectFor(place, {});
    const A::Rect shown = at.OnScreen();
    CHECK_FALSE(shown.Empty());
    CHECK(shown.left >= all.left);
    CHECK(shown.right <= all.right);
    CHECK(shown.down >= all.down);
    CHECK(shown.up <= all.up);
}

TEST_CASE("KiuHudApart: HUD Opacity is the bar's and the score's alone", "[frame_xr]") {
    const H::Place p = Battle();
    const A::Rect r = A::RectFor(p, {});
    REQUIRE(A::CellsFor(p, r, 1.0f).size() == 1);
    const auto cells = A::CellsFor(p, r, 0.4f);
    const auto at = [&](float across, float up) {
        const float x = (across - r.left) / (r.right - r.left);
        const float y = (r.up - up) / (r.up - r.down);
        float opacity = -1.0f;
        for (const A::Cell& c : cells) {
            if (x >= c.x0 && x < c.x1 && y >= c.y0 && y < c.y1) {
                CHECK(opacity == -1.0f); // no two over each other: it would be drawn twice
                opacity = c.opacity;
            }
        }
        return opacity;
    };
    CHECK(at(p.bar_across - 0.6f * p.half_across, p.bar_up + H::kGroupUp * p.half_up) == 0.4f);
    CHECK(at(p.score_across + 0.8f * p.half_across, p.score_up + H::kGroupUp * p.half_up) == 0.4f);
    CHECK(at(p.subtitle_across, p.subtitle_up) == 1.0f);
    CHECK(at(0.0f, p.middle_up) == 1.0f);
    float area = 0.0f;
    for (const A::Cell& c : cells) {
        area += (c.x1 - c.x0) * (c.y1 - c.y0);
    }
    CHECK(area == Approx(1.0f));
}

TEST_CASE("KiuHudApart: one eye's draws are taken, the other's left out", "[frame_xr]") {
    using Take = A::Taker::Take;
    A::Taker t;
    // As the game does: left, right, left's tip, right's tip, then both copied out.
    CHECK(t.Ask(true, 0x18080000) == Take::Yes);
    CHECK(t.Ask(true, 0x18000000) == Take::Drop);
    CHECK(t.Ask(true, 0x18080000) == Take::Yes);
    CHECK(t.Ask(true, 0x18000000) == Take::Drop);
    CHECK_FALSE(t.Sent(0x18300000));
    CHECK_FALSE(t.Sent(0x1801C000)); // the picture is a part of its target
    CHECK(t.Sent(0x1809C000));
    CHECK_FALSE(t.Sent(0x1809C000));
    // What it began with holds for the picture.
    CHECK(t.Ask(false, 0x18080000) == Take::No);
    CHECK(t.Ask(true, 0x18000000) == Take::No);
    CHECK(t.Ask(true, 0x18080000) == Take::No);
    CHECK(t.Sent(0x18080000));
    CHECK(t.Ask(true, 0x18080000) == Take::Yes);
    CHECK(t.Ask(false, 0x18000000) == Take::Drop);
}

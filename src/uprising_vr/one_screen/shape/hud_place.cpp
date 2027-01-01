// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include "uprising_vr/one_screen/shape/hud_place.h"

namespace UprisingVr::Shape {

namespace {

using VideoCore::KiuHud::As;
using VideoCore::KiuHud::Vertex;

struct Bounds {
    float left = 1e9f, right = -1e9f, low = 1e9f, high = -1e9f;

    float Wide() const {
        return right - left;
    }
    float High() const {
        return high - low;
    }
};

/// Clip y is across to the left, x up.
Bounds BoundsOf(const Vertex* v, std::size_t n) {
    Bounds b;
    for (std::size_t i = 0; i < n; ++i) {
        b.left = std::min(b.left, -v[i].y);
        b.right = std::max(b.right, -v[i].y);
        b.low = std::min(b.low, v[i].x);
        b.high = std::max(b.high, v[i].x);
    }
    return b;
}

constexpr float Px(float px) { // of the 400 across, or the 240 up at the same scale of 2
    return px / 200.0f;
}
constexpr float kEdge = 1.0f - 2.0f * 0.12f; ///< past this a piece belongs to the edge
constexpr float kSpread = Px(300.0f), kSpreadHigh = 2.0f * 200.0f / 240.0f;
constexpr float kAcross = Px(390.0f); ///< from here a quad covers the picture's width
constexpr float kCounters = -0.6f;    ///< all of a draw below this, up and down
constexpr float kApart = Px(40.0f);   ///< a gap this wide: not one piece
constexpr float kAllUp = 1.9f;        ///< from here a quad covers the picture's height

void Squeeze(Vertex* v, std::size_t n, float factor, float about) {
    for (std::size_t i = 0; i < n; ++i) {
        const float across = -v[i].y;
        v[i].y = -(about + (across - about) / factor);
    }
}

/// The practice arena before a match: the rules lie across the picture's top, in boxes of several
/// quads, and the time left at its left edge, over the counters. Each stays one: where its quads go
/// about, if it is one of theirs.
bool Arena() {
    return VideoCore::KiuHud::g_wide.rules.load(std::memory_order_relaxed);
}
constexpr float Down(float px) { // from the top, of the 240
    return 1.0f - px / 120.0f;
}
bool ArenaClock(const Bounds& b) {
    return b.high < Down(186.0f) && b.low > Down(212.0f) && b.right < -1.0f + Px(90.0f);
}
std::optional<float> ArenaAbout(const Bounds& b) {
    constexpr float kCorner = 1.0f - Px(30.0f); // the console's marks
    if (b.low > Down(46.0f)) {
        return b.right < -kCorner ? -1.0f : b.left > kCorner ? 1.0f : 0.0f;
    }
    return ArenaClock(b) ? std::optional{-1.0f} : std::nullopt;
}

/// In a picture less wide than the game's own its width is the game's: up and down instead, by the
/// edge a piece keeps to.
void SqueezeUp(Vertex* v, std::size_t n, float factor, float about) {
    for (std::size_t i = 0; i < n; ++i) {
        v[i].x = about + (v[i].x - about) * factor;
    }
}
void PlaceUp(Vertex* v, std::size_t n, float factor, const Bounds& b) {
    constexpr float kNear = 1.0f - 2.0f * 0.12f;
    const bool top = b.high > kNear || 0.5f * (b.low + b.high) > VideoCore::KiuHud::kTopUp;
    const bool foot = b.low < -kNear || (Arena() && ArenaClock(b));
    SqueezeUp(v, n, factor, top == foot ? 0.5f * (b.low + b.high) : top ? 1.0f : -1.0f);
}

bool PlaceTall(Vertex* v, std::size_t n, As as, float factor, const Bounds& b) {
    switch (as) {
    case As::Reticle:
        SqueezeUp(v, n, factor, 0.5f * (b.low + b.high));
        return true;
    case As::Subtitle:
        SqueezeUp(v, n, factor, -1.0f);
        return true;
    case As::WithScore:
        if (Arena()) { // one draw with the clock's sign
            break;
        }
        SqueezeUp(v, n, factor, 1.0f);
        return true;
    case As::Not:
        return false;
    default:
        break;
    }
    if (b.Wide() <= kSpread && b.High() <= kSpreadHigh) {
        PlaceUp(v, n, factor, b);
        return true;
    }
    if (n % 6 != 0) {
        return false;
    }
    bool moved = false;
    for (std::size_t i = 0; i < n; i += 6) { // but one over all of the picture
        const Bounds quad = BoundsOf(v + i, 6);
        if (quad.High() < kAllUp) {
            PlaceUp(v + i, 6, factor, quad);
            moved = true;
        }
    }
    return moved;
}

void PlacePiece(Vertex* v, std::size_t n, float factor, const Bounds& b) {
    switch (SideOf(b.left, b.right, b.low, b.high)) {
    case Side::Left:
        return Squeeze(v, n, factor, -1.0f);
    case Side::Right:
        return Squeeze(v, n, factor, 1.0f);
    case Side::Middle:
        return Squeeze(v, n, factor, 0.5f * (b.left + b.right));
    }
}

/// Whether the draw's quads leave a gap of kApart across between them.
bool Apart(const Vertex* v, std::size_t n) {
    constexpr std::size_t kMax = 64;
    if (n % 6 != 0 || n / 6 > kMax) {
        return false;
    }
    std::array<std::pair<float, float>, kMax> spans;
    const std::size_t quads = n / 6;
    for (std::size_t q = 0; q < quads; ++q) {
        const Bounds b = BoundsOf(v + 6 * q, 6);
        spans[q] = {b.left, b.right};
    }
    std::sort(spans.begin(), spans.begin() + quads);
    float right = spans[0].second;
    for (std::size_t q = 1; q < quads; ++q) {
        if (spans[q].first > right + kApart) {
            return true;
        }
        right = std::max(right, spans[q].second);
    }
    return false;
}

/// The reticle in the world, as round as in the middle: less along the line out from there, about
/// its own middle, which is where the shot goes.
bool Round(Vertex* v, std::size_t n) {
    const float up = g_camera.up.load(std::memory_order_relaxed);
    const float across = g_camera.across.load(std::memory_order_relaxed);
    if (!(up > 0.0f) || !(across > 0.0f)) {
        return false;
    }
    float left = 1e9f, right = -1e9f, low = 1e9f, high = -1e9f;
    for (std::size_t i = 0; i < n; ++i) {
        if (!(v[i].w > 1e-3f) || !std::isfinite(v[i].x) || !std::isfinite(v[i].y)) {
            return false;
        }
        const float a = v[i].y / v[i].w * across, u = v[i].x / v[i].w * up;
        left = std::min(left, a);
        right = std::max(right, a);
        low = std::min(low, u);
        high = std::max(high, u);
    }
    const float ca = 0.5f * (left + right), cu = 0.5f * (low + high);
    const float out = std::hypot(ca, cu);
    if (!(out > 1e-3f)) {
        return false;
    }
    const float less = 1.0f - 1.0f / std::hypot(1.0f, out); // 1 - cos of the angle off the middle
    for (std::size_t i = 0; i < n; ++i) {
        float a = v[i].y / v[i].w * across, u = v[i].x / v[i].w * up;
        const float along = ((a - ca) * ca + (u - cu) * cu) / (out * out) * less;
        a -= along * ca;
        u -= along * cu;
        v[i].y = a / across * v[i].w;
        v[i].x = u / up * v[i].w;
    }
    return true;
}

} // namespace

Side SideOf(float left, float right, float low, float high) {
    const float across = 0.5f * (left + right), up = 0.5f * (low + high);
    // The health bar's and the score's parts, which reach in to the middle: with their group.
    if (up > VideoCore::KiuHud::kTopUp) {
        if (across < VideoCore::KiuHud::kBarAside) {
            return Side::Left;
        }
        if (across > VideoCore::KiuHud::kScoreAside) {
            return Side::Right;
        }
    }
    const bool at_left = left<-kEdge, at_right = right> kEdge;
    return at_left == at_right ? Side::Middle : at_left ? Side::Left : Side::Right;
}

namespace {
bool Squeezed(Vertex* v, std::size_t n, As as, float factor) {
    if (n < 3 || !(factor > 0.1f) || !std::isfinite(factor)) {
        return false;
    }
    const auto flat = [](const Vertex& p) { return std::abs(p.w - 1.0f) < 1e-4f; };
    if (as == As::Reticle && !std::all_of(v, v + n, flat)) {
        return Round(v, n);
    }
    if (factor == 1.0f) {
        return false; // only the reticle is different
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (!flat(v[i]) || !std::isfinite(v[i].x) || !std::isfinite(v[i].y)) {
            return false; // in the world
        }
    }
    const Bounds b = BoundsOf(v, n);
    if (as == As::Piece && b.high < kCounters) {
        g_foot.store(true, std::memory_order_relaxed);
    }
    if (factor < 1.0f) {
        return PlaceTall(v, n, as, factor, b);
    }
    if (as == As::Reticle) {
        Squeeze(v, n, factor, 0.5f * (b.left + b.right));
        return true;
    }
    if (as == As::Subtitle || as == As::Tip) {
        Squeeze(v, n, factor, 0.0f);
        return true;
    }
    const bool rules = Arena();
    if (as == As::WithScore && !rules) { // the battery; in the arena one draw with the clock's sign
        Squeeze(v, n, factor, 1.0f);
        return true;
    }
    if (as == As::Not) {
        return false;
    }
    if (b.Wide() <= kSpread && b.High() <= kSpreadHigh && !Apart(v, n)) {
        if (const auto about = rules ? ArenaAbout(b) : std::nullopt) {
            Squeeze(v, n, factor, *about);
        } else {
            PlacePiece(v, n, factor, b);
        }
        return true;
    }
    // Spread over the picture: each quad by itself, one across all of it (a fade, a band) not.
    if (n % 6 != 0) {
        return false; // no quads: not taken apart
    }
    // The training's two counters lie along the bottom in one draw: each half to its own side, or
    // the parts of a counter come apart.
    const bool counters = b.high < kCounters;
    bool moved = false;
    for (std::size_t i = 0; i < n; i += 6) {
        const Bounds quad = BoundsOf(v + i, 6);
        if (quad.Wide() < kAcross) {
            if (counters) {
                Squeeze(v + i, 6, factor, quad.left + quad.right < 0.0f ? -1.0f : 1.0f);
            } else if (const auto about = rules ? ArenaAbout(quad) : std::nullopt) {
                Squeeze(v + i, 6, factor, *about);
            } else {
                PlacePiece(v + i, 6, factor, quad);
            }
            moved = true;
        }
    }
    return moved;
}

/// Which of the two a piece is a part of, by its bounds as the game draws it; else nothing.
Hud::Move MoveOf(const Bounds& b) {
    using VideoCore::KiuHud::Group;
    switch (VideoCore::KiuHud::GroupAt(0.5f * (b.low + b.high), 0.5f * (b.left + b.right))) {
    case Group::Bar:
        return g_moved.bar;
    case Group::Score:
        return g_moved.score;
    default:
        return {};
    }
}
void Shift(Vertex* v, std::size_t n, const Hud::Move& move) {
    for (std::size_t i = 0; i < n; ++i) {
        v[i].x += 2.0f * move.up;
        v[i].y -= 2.0f * move.across;
    }
}
} // namespace

bool PlaceWide(Vertex* v, std::size_t n, As as, float factor) {
    const bool marks = as == As::Marks; // at the picture's edges, whatever else is there
    as = marks ? As::Piece : as;
    const auto flat = [](const Vertex& p) {
        return std::abs(p.w - 1.0f) < 1e-4f && std::isfinite(p.x) && std::isfinite(p.y);
    };
    if (!g_moved.Any() || marks || as == As::Reticle || as == As::Tip || as == As::Not || n < 3 ||
        !(factor > 0.1f) || !std::isfinite(factor) || !std::all_of(v, v + n, flat)) {
        return Squeezed(v, n, as, factor);
    }
    if (as == As::Subtitle || as == As::WithScore) {
        const Hud::Move& move = as == As::Subtitle ? g_moved.words : g_moved.score;
        const bool squeezed = Squeezed(v, n, as, factor);
        Shift(v, n, move);
        return squeezed || move.Any();
    }
    // Told as the game draws it, moved once it is as wide as it is to be: a draw that is one piece
    // as one, else each quad.
    constexpr std::size_t kMost = VideoCore::KiuHud::kMaxVertices / 6;
    static std::array<Hud::Move, kMost> moves;
    const Bounds b = BoundsOf(v, n);
    const bool one = b.Wide() <= kSpread && b.High() <= kSpreadHigh && !Apart(v, n);
    const std::size_t step = one ? n : 6, parts = one ? 1 : n / 6;
    if (n % step != 0 || parts > kMost) {
        return Squeezed(v, n, as, factor);
    }
    bool moved = false;
    for (std::size_t i = 0; i < parts; ++i) {
        const Bounds quad = one ? b : BoundsOf(v + i * step, step);
        moves[i] = quad.Wide() < kAcross ? MoveOf(quad) : Hud::Move{};
        moved |= moves[i].Any();
    }
    const bool squeezed = Squeezed(v, n, as, factor);
    for (std::size_t i = 0; moved && i < parts; ++i) {
        Shift(v + i * step, step, moves[i]);
    }
    return squeezed || moved;
}

} // namespace UprisingVr::Shape

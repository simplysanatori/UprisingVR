// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame kiuhud2: Kid Icarus: Uprising's bottom-screen battle HUD in Angel's Aim's view, with
// its Bottom Screen Off (frame_xr/kiu_hud2.h OnFor, which reads what the game draws).
// The pieces are cut out of the bottom screen's picture, which is drawn whatever is shown of it,
// and drawn together into one transparent part of the bottom screen's XR image, under everything
// else in it (the powers' strip, the talk's). That part is one layer (an eye's, in the words'
// plane), placed in the plane of first person's screen with the HUD: the heart count under the
// score, the item box or the power icon under the health bar and the item held under those, the
// pop-up under the HUD's row in the middle (below the powers when they are there).
//
// Pure but for the live state (unit tested: src/tests/frame_xr/kiu_hud2.cpp).

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>

#include "video_core/kiu_effects.h"
#include "video_core/kiu_hud.h"

namespace VideoCore::KiuHud2 {

enum class Piece : uint8_t { Hearts, Item, Power, Held, Popup, Boss };
inline constexpr std::size_t kPieces = 6;
inline constexpr std::array<const char*, kPieces> kNames{"hearts", "item", "power", "held",
                                                          "popup", "boss"};

inline constexpr uint32_t kScreenWide = 320, kScreenHigh = 240;
/// The part in the XR image: as wide as the image, this high a step, under a gap.
inline constexpr uint32_t kHigh = 160, kGapPx = 8;
/// No part in an image that would be higher (stays under SteamVR on the Frame's 3458 px layer
/// downsample limit so 5x bottom swapchains do not hit 3624 px and crash vrcompositor).
inline constexpr uint32_t kMostHigh = 3456;
constexpr uint32_t ExtraHeight(uint32_t scale) {
    return kGapPx + kHigh * scale;
}
constexpr uint32_t ImageHeight(uint32_t without, uint32_t scale, bool on) {
    const uint32_t high = without + ExtraHeight(scale);
    return on && high <= kMostHigh ? high : without;
}
struct PixelRect {
    uint32_t x = 0, y = 0, width = 0, height = 0;
    bool operator==(const PixelRect&) const = default;
};
/// The heights the image has without the part: the picture (240 a step), with the powers' strip
/// (80 a step and a gap of 8), the talk's (240 and 8), or both.
constexpr bool KnownWithout(uint32_t scale, uint32_t height) {
    const uint32_t p = kScreenHigh * scale;
    return height == p || height == p + 8 + 80 * scale || height == p + 8 + 240 * scale ||
           height == p + 16 + 320 * scale;
}
/// The part is the image's lowest. Zero size: the image has none.
constexpr PixelRect PartIn(uint32_t width, uint32_t height) {
    const uint32_t scale = width / kScreenWide;
    if (scale == 0 || width % kScreenWide != 0 || height <= ExtraHeight(scale) ||
        !KnownWithout(scale, height - ExtraHeight(scale))) {
        return {};
    }
    return {0, height - kHigh * scale, width, kHigh * scale};
}
/// The image's height without the part.
constexpr uint32_t Without(uint32_t width, uint32_t height) {
    const PixelRect part = PartIn(width, height);
    return part.width != 0 ? part.y - kGapPx : height;
}

/// In the bottom screen's pixels, from the top left; or in the part, 0 to 1 from its top left.
struct Box {
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    constexpr bool Empty() const {
        return !(x1 > x0) || !(y1 > y0);
    }
    constexpr float Width() const {
        return x1 - x0;
    }
    constexpr float Height() const {
        return y1 - y0;
    }
    constexpr bool operator==(const Box&) const = default;
};

/// AzaharFrame kiubosscard: a boss: none, being shown (no HUD on view), fought.
enum class Boss : uint8_t { None, Shown, Fight };

/// What the game draws, from the emulation thread: each piece's place on the bottom screen and how
/// much of it shows (0: not drawn).
struct Pieces {
    std::array<Box, kPieces> at{};
    std::array<float, kPieces> alpha{};
    Boss boss = Boss::None; ///< AzaharFrame kiubosscard: which room a boss's card has
    bool operator==(const Pieces&) const = default;
};

/// A rectangle on first person's screen, in its own coordinates (-1 to 1, up positive), as
/// Vis::Powers::Rect.
struct ScreenRect {
    float left = 0.0f, right = 0.0f, down = 0.0f, up = 0.0f;
    constexpr bool Empty() const {
        return !(right > left) || !(up > down);
    }
    constexpr bool operator==(const ScreenRect&) const = default;
};

/// Where each piece goes in the part: its room (0 to 1 of the part, from the top left), which side
/// of it it keeps to, and how much of the part a pixel of the bottom screen is.
enum class Align : uint8_t { Left, Right, Middle };
struct Room {
    Box box;
    Align align = Align::Left;
    bool operator==(const Room&) const = default;
};
struct Layout {
    bool on = false;
    ScreenRect part; ///< the part's place on the screen
    std::array<Room, kPieces> room{};
    float per_px_x = 0.0f, per_px_y = 0.0f; ///< a bottom screen pixel at a size of 1, in the part
    std::array<float, kPieces> size{};      ///< each piece's size
    Box effects;                            ///< AzaharVR: the room for what is at work
    std::size_t effects_count = 0;          ///< made for so many
    std::size_t effects_columns = 0;        ///< in rows of so many
    float opacity = 1.0f;                   ///< HUD Opacity
    bool operator==(const Layout&) const = default;
};

/// How large a pixel of the bottom screen is in the HUD's (as the powers', Vis::Powers::kHudScale),
/// and the item held larger.
inline constexpr float kScale = 0.7f, kHeldScale = 1.0f;
/// The most each piece covers on the bottom screen (its room in the part).
inline constexpr std::array<Box, kPieces> kMost{{
    {0.0f, 0.0f, 120.0f, 56.0f},  // hearts: the strip (215..320 x 0..50 in census c1)
    {0.0f, 0.0f, 140.0f, 82.0f},  // item box: on land the powers' panel (0..136 x 176..240)
    {0.0f, 0.0f, 100.0f, 52.0f},  // power icon: in the air the special attack (5..93 x 192..240)
    {0.0f, 0.0f, 40.0f, 40.0f},   // item held
    {0.0f, 0.0f, 290.0f, 80.0f},  // pop-up
    {0.0f, 0.0f, 320.0f, 240.0f}, // a boss's card (kBossCardScale)
}};
/// AzaharFrame kiubosscard: a boss's card: the art with their name over it, the whole bottom screen
/// in two tiles. Whole, under where the HUD's row is, as they are shown (before the battle's health bar
/// is there); in the fight its top, the name, above the row: away from where one aims. How large a
/// pixel of it is in the HUD's.
inline constexpr float kBossTitleHigh = 64.0f;
inline constexpr float kBossCardScale = 0.4f, kBossTitleScale = 0.5f;
constexpr Box BossCut(bool fight) {
    return {0.0f, 0.0f, 320.0f, fight ? kBossTitleHigh : 240.0f};
}
constexpr float BossScale(const Box& at) {
    return at.Height() > kBossTitleHigh + 0.5f ? kBossCardScale : kBossTitleScale;
}
/// Between the HUD and a piece and between pieces, in the HUD's pixels (of its 400 x 240).
inline constexpr float kGap = 4.0f;
/// AzaharFrame kiubosscard: between the row and a boss's name: the top direction mark goes there.
inline constexpr float kBossGap = 12.0f;
/// The HUD's groups' bottom edges in their frame (desktop pictures: as Vis::Powers).
inline constexpr float kGroupBottom = 0.72f;

/// AzaharVR: what is at work (kiu_effects.h): how many, and which pieces it goes beside.
struct EffectsAsk {
    std::size_t count = 0;
    bool item = false; ///< the item box or the power icon is drawn
    bool held = false; ///< the item held is
    bool popup = false; ///< the pop-up is
};
/// The smallest its icons get before they go in two rows, and in those before they go lower.
inline constexpr float kEffectsLeast = 0.8f;

/// AzaharVR: how far from its place each of these is, degrees to the right and up: a program's
/// rows (g_live.moves). All 0: as without.
struct Moves {
    struct By {
        float across = 0.0f, up = 0.0f;
        bool Any() const {
            return across != 0.0f || up != 0.0f;
        }
        bool operator==(const By&) const = default;
    };
    By hearts, held, effects;
    float tan_x = 0.0f, tan_y = 0.0f; ///< the screen's half angles'
    bool Any() const {
        return tan_x > 0.05f && tan_y > 0.05f && (hearts.Any() || held.Any() || effects.Any());
    }
};
inline constexpr float kReticleTan = 0.105f; ///< 6 degrees around the middle: the reticle's
/// Moved that far as the head sees it, whole on the screen.
inline ScreenRect MovedBy(const ScreenRect& r, const Moves::By& by, float tan_x, float tan_y) {
    const auto shift = [](float low, float high, float t, float deg) {
        if (deg == 0.0f) {
            return 0.0f;
        }
        const float at = 0.5f * (low + high), half = 0.5f * (high - low);
        const float a = std::clamp(std::atan(at * t) + deg * 3.14159265f / 180.0f, -1.2f, 1.2f);
        const float most = std::max(1.0f - half, 0.0f);
        return std::clamp(std::tan(a) / t, -most, most) - at;
    };
    const float x = shift(r.left, r.right, tan_x, by.across), y = shift(r.down, r.up, tan_y, by.up);
    return {r.left + x, r.right + x, r.down + y, r.up + y};
}

/// The part's layout for the HUD where it is. `powers`: where the powers' strip is (empty: none),
/// which the pieces keep below. `boss`: a room for a boss's card in the middle, under the row or
/// (the name) above it (without one the layout is as it was).
inline Layout LayoutFor(const KiuHud::Place& hud, const ScreenRect& powers, float opacity,
                        Boss boss = Boss::None, const EffectsAsk& effects = {},
                        const Moves& moves = {}) {
    const bool any_moved = moves.Any(); // AzaharVR
    const bool hearts_moved = any_moved && moves.hearts.Any();
    const bool held_moved = any_moved && moves.held.Any();
    const bool effects_moved = any_moved && moves.effects.Any();
    Layout l;
    if (!(hud.half_across > 0.0f) || !(hud.half_up > 0.0f)) {
        return l;
    }
    const float px_x = hud.half_across / 200.0f, px_y = hud.half_up / 120.0f; // a HUD pixel
    const float gap_y = kGap * px_y;
    const float bar_left = hud.bar_across + hud.half_across * KiuHud::kBarLeft;
    const float bar_foot = hud.bar_up + hud.half_up * kGroupBottom;
    const float score_right = hud.score_across + hud.half_across * KiuHud::kScoreRight;
    const float score_foot = hud.score_up + hud.half_up * kGroupBottom;
    const float bar_right = hud.bar_across + hud.half_across * KiuHud::kBarRight;
    const float score_left = hud.score_across + hud.half_across * KiuHud::kScoreLeft;
    const auto wide = [&](Piece p, float k) {
        return kMost[static_cast<std::size_t>(p)].Width() * k * px_x;
    };
    const auto high = [&](Piece p, float k) {
        return kMost[static_cast<std::size_t>(p)].Height() * k * px_y;
    };
    // Below the powers where a piece would cover them.
    const auto clear_of_powers = [&](ScreenRect r) {
        if (!powers.Empty() && r.left < powers.right && powers.left < r.right &&
            r.down < powers.up && powers.down < r.up) {
            const float h = r.up - r.down;
            r.up = powers.down - gap_y;
            r.down = r.up - h;
        }
        return r;
    };
    std::array<ScreenRect, kPieces> at{};
    const auto put = [&](Piece p, ScreenRect r) { at[static_cast<std::size_t>(p)] = r; };
    {
        const float w = wide(Piece::Hearts, kScale), h = high(Piece::Hearts, kScale);
        const float top = score_foot - gap_y;
        put(Piece::Hearts, clear_of_powers({score_right - w, score_right, top - h, top}));
    }
    float column = bar_foot - gap_y; // the bar's column, top down
    {
        // The item box and the power icon are never both drawn (the game's own choice).
        const ScreenRect item = clear_of_powers(
            {bar_left, bar_left + wide(Piece::Item, kScale), column - high(Piece::Item, kScale),
             column});
        const ScreenRect power = clear_of_powers(
            {bar_left, bar_left + wide(Piece::Power, kScale), column - high(Piece::Power, kScale),
             column});
        put(Piece::Item, item);
        put(Piece::Power, power);
        column = std::min(item.down, power.down) - gap_y;
    }
    put(Piece::Held,
        clear_of_powers({bar_left, bar_left + wide(Piece::Held, kHeldScale),
                         column - high(Piece::Held, kHeldScale), column}));
    {
        // In the middle of the two, under the row's lower foot.
        const float middle = 0.5f * (std::min(bar_left, score_left) + std::max(bar_right, score_right));
        const float w = wide(Piece::Popup, kScale), h = high(Piece::Popup, kScale);
        const float top = std::min(bar_foot, score_foot) - gap_y;
        if (boss == Boss::Shown) { // AzaharFrame kiubosscard: the powers are not on view
            const float half = 0.5f * 320.0f * kBossCardScale * px_x;
            put(Piece::Boss,
                {middle - half, middle + half, top - 240.0f * kBossCardScale * px_y, top});
        } else if (boss == Boss::Fight) {
            const float half = 0.5f * 320.0f * kBossTitleScale * px_x;
            const float foot =
                std::max(hud.bar_up, hud.score_up) + hud.half_up + kBossGap * px_y;
            put(Piece::Boss,
                {middle - half, middle + half, foot, foot + kBossTitleHigh * kBossTitleScale * px_y});
        }
        put(Piece::Popup, clear_of_powers({middle - 0.5f * w, middle + 0.5f * w, top - h, top}));
    }
    ScreenRect work;
    std::size_t columns = 0;
    if (effects.count != 0) {
        // Under the bar and what is drawn there, beside the item held; up to the hearts, or to the
        // pop-up while that is drawn.
        const auto of = [&](Piece p) { return at[static_cast<std::size_t>(p)]; };
        const float gap_x = kGap * px_x;
        const bool held = effects.held && !held_moved;
        const float left = held ? of(Piece::Held).right + gap_x : bar_left;
        float up = held || effects.item ? of(Piece::Held).up : bar_foot - gap_y;
        const auto size_in = [&](float room, std::size_t columns) {
            return std::min(1.0f, room / (KiuEffects::Wide(columns) * kScale * px_x));
        };
        const auto fit = [&](float room) { // how large in one row, or in two
            columns = effects.count;
            float k = size_in(room, columns);
            if (k < kEffectsLeast && effects.count > 1) {
                columns = (effects.count + 1) / 2;
                k = size_in(room, columns);
            }
            return k;
        };
        const float to_hearts = (hearts_moved ? score_right : of(Piece::Hearts).left - gap_x) - left;
        float k = fit(effects.popup ? std::min(of(Piece::Popup).left - gap_x - left, to_hearts)
                                    : to_hearts);
        if (k < kEffectsLeast) { // under them
            up = hearts_moved ? up : std::min(up, of(Piece::Hearts).down - gap_y);
            if (effects.popup) {
                up = std::min(up, of(Piece::Popup).down - gap_y);
            }
            k = fit(score_right - left);
        }
        k = std::max(k, 0.0f);
        const float w = KiuEffects::Wide(columns) * kScale * px_x * k;
        const float h =
            KiuEffects::High(KiuEffects::RowsOf(effects.count, columns)) * kScale * px_y * k;
        work = clear_of_powers({left, left + w, up - h, up});
    }
    if (any_moved) { // where the player has it; what he left at its place gives way
        enum : std::size_t { kWork = kPieces, kPowers, kReticle, kAll };
        std::array<ScreenRect, kAll> all{}; // what is drawn there now
        std::array<bool, kAll> away{};      // not at its place any more
        const auto drawn = [&](std::size_t i) {
            switch (i) {
            case static_cast<std::size_t>(Piece::Item):
            case static_cast<std::size_t>(Piece::Power):
                return effects.item;
            case static_cast<std::size_t>(Piece::Held):
                return effects.held;
            case static_cast<std::size_t>(Piece::Popup):
                return effects.popup;
            default:
                return true;
            }
        };
        const auto over = [](const ScreenRect& a, const ScreenRect& b) {
            return !a.Empty() && !b.Empty() && a.left < b.right && b.left < a.right &&
                   a.down < b.up && b.down < a.up;
        };
        const auto rect = [&](std::size_t i) -> ScreenRect& { return i == kWork ? work : at[i]; };
        const auto move = [&](bool is, std::size_t i, const Moves::By& by) {
            if (is && !rect(i).Empty()) {
                rect(i) = MovedBy(rect(i), by, moves.tan_x, moves.tan_y);
                away[i] = true;
            }
        };
        move(hearts_moved, static_cast<std::size_t>(Piece::Hearts), moves.hearts);
        move(held_moved, static_cast<std::size_t>(Piece::Held), moves.held);
        move(effects_moved, kWork, moves.effects);
        for (std::size_t i = 0; i <= kWork; ++i) {
            all[i] = drawn(i) ? rect(i) : ScreenRect{};
        }
        const float ring_x = kReticleTan / moves.tan_x, ring_y = kReticleTan / moves.tan_y;
        all[kPowers] = powers;
        all[kReticle] = {-ring_x, ring_x, -ring_y, ring_y};
        const float gap_x = kGap * px_x;
        // Beside, under or over what it would cover, the nearest that is free, clear of the powers
        // and the reticle. The rooms at their places may be over each other, the pictures aren't.
        for (std::size_t i = 0; i <= kWork; ++i) {
            ScreenRect& r = rect(i);
            const bool covers = !away[i] && i != static_cast<std::size_t>(Piece::Boss) && [&] {
                for (std::size_t j = 0; j <= kWork; ++j) {
                    if (away[j] && over(r, all[j])) {
                        return true;
                    }
                }
                return false;
            }();
            if (!covers) {
                continue;
            }
            const float w = r.right - r.left, h = r.up - r.down;
            ScreenRect best;
            float least = 1e9f;
            const auto look = [&](float left, float down) {
                const ScreenRect to{left, left + w, down, down + h};
                const float far = std::abs(left - r.left) * moves.tan_x +
                                  std::abs(down - r.down) * moves.tan_y;
                if (far >= least || to.left < -1.0f || to.right > 1.0f || to.down < -1.0f ||
                    to.up > 1.0f) {
                    return;
                }
                for (std::size_t j = 0; j < kAll; ++j) {
                    if (j != i && over(to, all[j])) {
                        return;
                    }
                }
                least = far;
                best = to;
            };
            for (const ScreenRect& o : all) {
                if (o.Empty()) {
                    continue;
                }
                for (const float down : {o.down - gap_y - h, o.up + gap_y}) {
                    look(r.left, down);
                    for (const ScreenRect& side : all) { // past two of them
                        if (!side.Empty()) {
                            look(side.left - gap_x - w, down);
                            look(side.right + gap_x, down);
                        }
                    }
                }
                look(o.left - gap_x - w, r.down);
                look(o.right + gap_x, r.down);
            }
            if (!best.Empty()) {
                r = best;
                all[i] = drawn(i) ? r : ScreenRect{};
                away[i] = true;
            }
        }
    }
    ScreenRect part = at[0];
    for (const ScreenRect& r : at) {
        if (r.Empty()) {
            continue;
        }
        part = {std::min(part.left, r.left), std::max(part.right, r.right),
                std::min(part.down, r.down), std::max(part.up, r.up)};
    }
    if (!work.Empty()) {
        part = {std::min(part.left, work.left), std::max(part.right, work.right),
                std::min(part.down, work.down), std::max(part.up, work.up)};
    }
    if (part.Empty()) {
        return l;
    }
    l.on = true;
    l.part = part;
    l.opacity = std::clamp(opacity, 0.0f, 1.0f);
    const float pw = part.right - part.left, ph = part.up - part.down;
    for (std::size_t i = 0; i < kPieces; ++i) {
        const ScreenRect& r = at[i];
        if (r.Empty()) {
            continue;
        }
        l.room[i].box = {(r.left - part.left) / pw, (part.up - r.up) / ph,
                         (r.right - part.left) / pw, (part.up - r.down) / ph};
    }
    if (!work.Empty()) {
        l.effects_count = effects.count;
        l.effects_columns = columns;
        l.effects = {(work.left - part.left) / pw, (part.up - work.up) / ph,
                     (work.right - part.left) / pw, (part.up - work.down) / ph};
    }
    l.room[static_cast<std::size_t>(Piece::Hearts)].align = Align::Right;
    l.room[static_cast<std::size_t>(Piece::Popup)].align = Align::Middle;
    l.room[static_cast<std::size_t>(Piece::Boss)].align = Align::Middle;
    l.per_px_x = px_x / pw;
    l.per_px_y = px_y / ph;
    l.size = {kScale, kScale, kScale, kHeldScale, kScale, kBossCardScale};
    return l;
}

/// Where a piece's cut goes in the part (0 to 1), from its place on the bottom screen: its size,
/// at its room's top, on its side; what is beyond the room is left out (`src` cut the same).
struct Cut {
    Box src, dst;
};
inline Cut CutFor(const Layout& l, Piece p, const Box& at) {
    const std::size_t i = static_cast<std::size_t>(p);
    const Room& room = l.room[i];
    Cut c;
    if (!l.on || at.Empty() || room.box.Empty()) {
        return c;
    }
    const float size = p == Piece::Boss ? BossScale(at) : l.size[i];
    const float kx = l.per_px_x * size, ky = l.per_px_y * size;
    const float w = at.Width() * kx, h = at.Height() * ky;
    const float x0 = room.align == Align::Left    ? room.box.x0
                     : room.align == Align::Right ? room.box.x1 - w
                                                  : 0.5f * (room.box.x0 + room.box.x1 - w);
    Box d{x0, room.box.y0, x0 + w, room.box.y0 + h};
    Box s = at;
    // Held to the room, the source cut by as much.
    if (d.x0 < room.box.x0) {
        s.x0 += (room.box.x0 - d.x0) / kx;
        d.x0 = room.box.x0;
    }
    if (d.x1 > room.box.x1) {
        s.x1 -= (d.x1 - room.box.x1) / kx;
        d.x1 = room.box.x1;
    }
    if (d.y1 > room.box.y1) {
        s.y1 -= (d.y1 - room.box.y1) / ky;
        d.y1 = room.box.y1;
    }
    if (d.Empty() || s.Empty()) {
        return {};
    }
    c.src = s;
    c.dst = d;
    return c;
}

/// The live state: the emulation thread's pieces, the XR thread's layout; the renderer reads both.
/// Where a draw of the bottom pass is (its quads' bounds in the bottom screen's pixels), to keep
/// the pieces' own sprites with the game's alpha and leave the backdrop out (census c1 and the
/// owner's states): the hearts' strip, the bottom left corner (item box or special attack), the
/// item held, the pop-up's card. The backdrop, pictures, portraits and bands are larger.
enum class Region : uint8_t {
    Hearts,
    Corner,
    Held,
    Popup,
    Boss,
    None,
    Quit,
    Clock, ///< AzaharVR: a room's, these four
    Team,
    Others,
    Tabs,
    Back ///< AzaharVR: the practice's arrow out of it (IsBack)
};
/// AzaharVR: the arrow at the left top that ends the Practice Range and Try It!, one quad. The
/// weapon's card there has quads near it, but none of its size.
inline constexpr Box kBack{1.0f, 0.0f, 48.0f, 41.0f};
constexpr bool IsBack(float x0, float y0, float x1, float y1) {
    const auto near = [](float a, float b) { return a - b < 1.5f && b - a < 1.5f; };
    return near(x0, kBack.x0) && near(y0, kBack.y0) && near(x1, kBack.x1) && near(y1, kBack.y1);
}
/// AzaharFrame kiubosscard: one of the two tiles of a boss's card (nothing else in the bottom pass has
/// their bounds: runs of the Chapter 1 and 2 bosses).
constexpr bool IsBossTile(float x0, float y0, float x1, float y1) {
    const auto near = [](float a, float b) { return a - b < 1.0f && b - a < 1.0f; };
    return near(y0, 0.0f) && near(y1, 240.0f) &&
           ((near(x0, 0.0f) && near(x1, 256.0f)) || (near(x0, 256.0f) && near(x1, 320.0f)));
}
constexpr Region RegionOf(float x0, float y0, float x1, float y1) {
    if (IsBossTile(x0, y0, x1, y1)) {
        return Region::Boss;
    }
    if (!(x1 > x0 && y1 > y0) || x1 - x0 > 300.0f || y1 - y0 > 120.0f || x1 > 330.0f ||
        y1 > 250.0f || y0 < -8.0f) {
        return Region::None;
    }
    if (x0 >= 276.0f && y0 >= 196.0f) {
        return Region::Held;
    }
    if (x0 >= 200.0f && y1 <= 56.0f) {
        return Region::Hearts;
    }
    if (x1 <= 140.0f && y0 >= 170.0f) {
        return Region::Corner;
    }
    if (x0 < 260.0f && y0 >= 100.0f && y1 <= 202.0f) { // it slides in from the left
        return Region::Popup;
    }
    return Region::None;
}
/// AzaharVR: the item held is two draws, its tab and then its icon. The tab is there alone for the
/// first pictures.
constexpr bool IsHeldIcon(uint32_t draw, uint32_t draws) {
    return draw != 0 && draw + 1 == draws;
}
/// AzaharVR: the How to Play film has none of those there, but along the foot Quit (96..224 x
/// 201..240) between the arrows to the lesson before and after, all in one draw.
inline constexpr Box kQuit{4.0f, 201.0f, 316.0f, 240.0f};
constexpr Region RegionInFilm(float x0, float y0, float x1, float y1) {
    return x1 > x0 && y1 > y0 && x0 >= kQuit.x0 - 8.0f && x1 <= kQuit.x1 + 4.0f &&
                   y0 >= kQuit.y0 - 8.0f && y1 <= kQuit.y1 + 8.0f
               ? Region::Quit
               : Region::None;
}
/// AzaharVR: a room's bottom screen (Together): its practice arena, the match, the page at its end.
enum class Together : uint8_t { None, Arena, Match, Over };
/// In the arena Players and Options along the top; in the match the clock with how many fell, and
/// the players in two columns (a team or the free-for-all's) with what each has just used in a
/// bubble over them and what he has beside them.
inline constexpr Box kTabs{32.0f, 0.0f, 223.0f, 29.0f}, kClock{84.0f, 4.0f, 236.0f, 42.0f},
    kTeam{0.0f, 30.0f, 124.0f, 168.0f}, kOthers{196.0f, 30.0f, 320.0f, 168.0f};
/// Of a quad, not of a draw: one draw has both columns.
constexpr Region RegionInRoom(Together room, float x0, float y0, float x1, float y1) {
    const auto in = [&](const Box& b) {
        return x1 > x0 && y1 > y0 && x0 >= b.x0 - 2.0f && x1 <= b.x1 + 2.0f && y0 >= b.y0 - 2.0f &&
               y1 <= b.y1 + 2.0f;
    };
    constexpr float kRowMost = 48.0f; ///< the frame round the screen is in longer pieces
    return room == Together::Arena   ? (in(kTabs) ? Region::Tabs : Region::None)
           : room != Together::Match ? Region::None
           : in(kClock)              ? Region::Clock
           : y1 - y0 > kRowMost      ? Region::None
           : in(kTeam)               ? Region::Team
           : in(kOthers)             ? Region::Others
                                     : Region::None;
}
/// Of a quad in the match's clock, by its foot and the rows of its sheet: a digit, the colon or the
/// point, as large as its texels. Not the band behind them (one row all over) nor the count below.
/// Its outermost texels have the glyphs beside it in them, dark lines once enlarged: a pixel less on
/// each side.
constexpr bool IsClockDigit(float foot, float v0, float v1) {
    return foot <= 25.0f && (v0 - v1 > 0.01f || v1 - v0 > 0.01f);
}
/// The hearts' card's colour as the game draws it (ABGR: white at 0.8); drawn opaque (owner).
inline constexpr uint32_t kHeartsCard = 0xCCFFFFFFu;
/// The region a piece's sprites are in.
constexpr Region RegionFor(Piece p) {
    switch (p) {
    case Piece::Hearts:
        return Region::Hearts;
    case Piece::Item:
    case Piece::Power:
        return Region::Corner;
    case Piece::Held:
        return Region::Held;
    case Piece::Popup:
        return Region::Popup;
    case Piece::Boss:
        return Region::Boss;
    }
    return Region::None;
}

struct Live {
    std::atomic<bool> part{false}; ///< the image has the part: the switch on and the game running
    std::atomic<bool> shown{false}; ///< the XR thread: its layer is on view
    std::atomic<bool> trace{false}; ///< log the draws kept
    std::atomic<bool> film{false};  ///< AzaharVR: the How to Play film is on, on one screen
    std::atomic<float> quit{0.0f};  ///< AzaharVR: how much of its Quit is there; touched at 1
    std::atomic<bool> quit_wake{false}; ///< AzaharVR: the player looks for it (the program sets it)
    std::atomic<Together> room{Together::None}; ///< AzaharVR: with one screen
    std::atomic<bool> back{false}; ///< AzaharVR: with one screen, and the arrow (IsBack) is drawn
    /// AzaharVR: Moves' three, across and up each: a program's rows set them.
    std::array<std::atomic<float>, 6> moves{};
    Moves GetMoves(float tan_x, float tan_y) const {
        const auto by = [this](std::size_t i) {
            return Moves::By{moves[i].load(std::memory_order_relaxed),
                             moves[i + 1].load(std::memory_order_relaxed)};
        };
        return {by(0), by(2), by(4), tan_x, tan_y};
    }
    /// The battle UI's quads (kiu_hud.h Batch), for the rasterizer to know its draws.
    std::atomic<uint32_t> vertex_base{0}, index_offset{0}, quads{0};
    void SetBatch(const KiuHud::Batch& b) {
        vertex_base.store(b.vertex_base, std::memory_order_relaxed);
        index_offset.store(b.index_offset, std::memory_order_relaxed);
        quads.store(b.quads, std::memory_order_relaxed);
    }
    KiuHud::Batch GetBatch() const {
        return {vertex_base.load(std::memory_order_relaxed),
                index_offset.load(std::memory_order_relaxed), quads.load(std::memory_order_relaxed)};
    }
    void SetPieces(const Pieces& p) {
        std::scoped_lock lock{mutex};
        pieces = p;
    }
    Pieces GetPieces() const {
        std::scoped_lock lock{mutex};
        return pieces;
    }
    void SetLayout(const Layout& l) {
        std::scoped_lock lock{mutex};
        layout = l;
    }
    Layout GetLayout() const {
        std::scoped_lock lock{mutex};
        return layout;
    }

private:
    mutable std::mutex mutex;
    Pieces pieces;
    Layout layout;
};
inline Live g_live;

} // namespace VideoCore::KiuHud2

/// AzaharVR: one screen in a battle: the bottom screen's parts drawn in the top screen's picture
/// where it is shown (the window, or both eyes of the floating screen), from the sprites kept of
/// the game's own draws (this file's, kiu_powers.h, kiu_talk.h) with nothing behind them. Where
/// each goes is the program's (Uprising VR: src/uprising_vr/one_screen/hud); the drawing is
/// renderer_vulkan/renderer_vulkan_kiu_one_screen.cpp. Asked for by Common::FrameWay::OneScreen.
namespace VideoCore::KiuOneScreen {

using KiuHud2::Boss;
using KiuHud2::Box;

/// Powers: the list, on land (kiu_powers.h, its name under the row: BelowRow). Power: the special
/// attack's icon, in the air.
enum class Part : uint8_t {
    Hearts,
    Powers,
    Power,
    Held,
    Popup,
    Boss,
    PortraitLeft,
    PortraitRight,
    Illustration,
    Effects, ///< what is at work (kiu_effects.h), `from` in its own pixels
    Quit,    ///< the How to Play film's, with its arrows
    Clock,   ///< a match's (Together), with how many fell
    Team,    ///< its players in the left column
    Others,  ///< and in the right one
    Tabs,    ///< the practice arena's Players and Options
    Back     ///< the arrow out of the Practice Range and Try It!
};
inline constexpr std::size_t kParts = 16;
inline constexpr float kHigh = 240.0f; ///< the picture's height, in the game's pixels
inline constexpr float kWide = 400.0f; ///< its width where it is the game's own

struct In {
    float wide = 1.0f;            ///< the picture is this many times as wide as the game's own
    std::array<Box, kParts> at{}; ///< what is there, on the bottom screen; empty: not drawn
    KiuHud2::Boss boss = KiuHud2::Boss::None;
    KiuHud2::Together room = KiuHud2::Together::None;
    bool film = false; ///< the How to Play film's: it shows things all over its picture
    bool operator==(const In&) const = default;
};
struct Place {
    Box from;             ///< this much of the bottom screen, nothing beyond it
    Box to;               ///< there in the picture: 0 to kWide * wide across, 0 to kHigh down
    float opacity = 0.0f; ///< 0: not drawn
    float fade = 0.0f;    ///< the lowest share of it that fades out (a portrait ends in the air)
    /// The uppermost share of the hearts' card that fades in: the game draws it cut, for its
    /// screen's edge.
    float rise = 0.0f;
    float heading = 0.0f; ///< the pop-up's first line goes this many of its pixels down
    bool operator==(const Place&) const = default;
};
using Plan = std::array<Place, kParts>;
/// A quad of the pop-up is of its first line ("You got treasure!"), not of its card, its picture
/// or the thing's name.
constexpr bool IsHeading(float y0, float y1) {
    return y1 - y0 < 30.0f && 0.5f * (y0 + y1) < 136.0f;
}
using PlanFor = Plan (*)(const In&); ///< the emulation thread, at each picture shown

inline std::atomic<PlanFor> g_plan{nullptr};
/// The emulation thread's, both: a battle with one screen (the draws are kept), and the portraits
/// or the illustration drawn are not those the game says (KiuTalk::Choice).
inline std::atomic<bool> g_on{false}, g_talk_differs{false};

} // namespace VideoCore::KiuOneScreen

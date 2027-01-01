// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus: Uprising, first person: a battle's 2D (the health bar, the score, the words, the
// direction marks) in a picture of its own, not in the eyes'. The app shows an eye's picture where
// the head was as it was drawn, so the world stays where it is while the head goes on; what was
// drawn into it for the head went back by the head's turn since (30 to 50 ms of it) and forward
// again with the next picture. This one is a layer in the head's own space, for both eyes (the 2D
// is the same in both), and the bottom screen's pieces (kiu_hud2.h) go into it too, so it takes
// their layers' place.
//
// The game's draws are made twice, over black and over white: what is over black is their colour,
// the difference how much of the world shows through, whatever the blend. The renderer's part is
// vk_kiu_hud_layer.h and renderer_vulkan_kiu_hud_layer.cpp, the app's PowerLayers::HudQuads.
//
// Pure, unit tested.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "video_core/kiu_hud.h"
#include "video_core/kiu_hud2.h"
#include "video_core/kiu_hud_fade.h"

namespace VideoCore::KiuHudApart {

/// The picture: of some 75 by 75 degrees, 15 to 18 pixels a degree (an eye's picture has 8 at 6x),
/// whatever Dynamic Resolution does.
inline constexpr uint32_t kWide = 1536, kHigh = 1280;

/// On first person's screen (-1 to 1, up positive).
using Rect = KiuHud2::ScreenRect;

inline Rect Union(const Rect& a, const Rect& b) {
    if (a.Empty() || b.Empty()) {
        return a.Empty() ? b : a;
    }
    return {std::min(a.left, b.left), std::max(a.right, b.right), std::min(a.down, b.down),
            std::max(a.up, b.up)};
}

/// The part of the screen the picture is of: all the places the 2D may be moved to
/// (KiuHud::MoveAs, MoveSubtitle, MoveMarks) and `also`, the bottom screen's pieces. In steps, so
/// it holds still while a piece comes and goes.
inline Rect RectFor(const KiuHud::Place& p, const Rect& also) {
    if (!p.on) {
        return {};
    }
    const auto around = [](float across, float up, float half_across, float half_up) {
        return Rect{across - half_across, across + half_across, up - half_up, up + half_up};
    };
    Rect r = around(0.0f, p.middle_up, p.half_across, p.half_up);
    r.down = std::min(r.down, p.middle_up - p.half_up * (1.0f + KiuHud::kLowDown));
    for (const auto group : {KiuHud::Group::Bar, KiuHud::Group::Score}) {
        const KiuHudFade::Box b = KiuHudFade::GroupBox(p, group); // x up, y to the left
        r = Union(r, {-b.y1, -b.y0, b.x0, b.x1});
    }
    r = Union(r, around(p.subtitle_across, p.subtitle_up, p.subtitle_half_across,
                        p.subtitle_half_up * 0.5f)); // two lines of a picture half as high
    r = Union(r, around(0.0f, p.edge_up, p.edge_half_across, p.edge_half_up));
    r = Union(r, also);
    constexpr float kStep = 32.0f;
    return {std::max(std::floor(r.left * kStep) / kStep, -1.0f),
            std::min(std::ceil(r.right * kStep) / kStep, 1.0f),
            std::max(std::floor(r.down * kStep) / kStep, -1.0f),
            std::min(std::ceil(r.up * kStep) / kStep, 1.0f)};
}

/// The box of a draw as the game's vertices have it: x up, y to the left.
struct Bounds {
    float x0 = 2.0f, x1 = -2.0f, y0 = 2.0f, y1 = -2.0f;
    void Add(float x, float y) {
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y);
    }
    /// A vertex as the game's draw has it. One placed by kiu_hud.h (w not 1) carries first person's
    /// factors, which its projection takes off again.
    void AddDrawn(const KiuHud::Vertex& v, float factor_across, float factor_up) {
        if (!(v.w > 1e-4f)) {
            return;
        }
        const bool placed = std::abs(v.w - 1.0f) >= 1e-4f;
        Add(v.x / v.w / (placed ? factor_up : 1.0f), v.y / v.w / (placed ? factor_across : 1.0f));
    }
    Rect OnScreen() const {
        return x1 > x0 && y1 > y0 ? Rect{-y1, -y0, x0, x1} : Rect{};
    }
};

/// The viewport the game's draws of the whole screen go through, so that `r` fills the picture as
/// it is kept: on its side as the game's own (its rows go up the screen, its columns to the left).
struct Viewport {
    int32_t x = 0, y = 0, width = 0, height = 0;
};
inline Viewport ViewportFor(const Rect& r) {
    const float w = 2.0f * static_cast<float>(kHigh) / std::max(r.up - r.down, 0.01f);
    const float h = 2.0f * static_cast<float>(kWide) / std::max(r.right - r.left, 0.01f);
    const auto whole = [](float v) { return static_cast<int32_t>(std::lround(v)); };
    return {whole(-0.5f * (r.down + 1.0f) * w), whole(-0.5f * (1.0f - r.right) * h), whole(w),
            whole(h)};
}

/// The shader's way to put the two halves together (vk_kiu_talk.cpp).
inline constexpr int kTev = 11;

/// A part of the picture as it is shown, 0 to 1 from its top left.
struct Cell {
    float x0 = 0.0f, y0 = 0.0f, x1 = 1.0f, y1 = 1.0f;
    float opacity = 1.0f;
};
/// `r` where `in` is the whole picture; `within`: what of it is on the picture.
inline Cell CellOf(const Rect& r, const Rect& in, bool within = true) {
    const float w = std::max(in.right - in.left, 0.01f), h = std::max(in.up - in.down, 0.01f);
    const auto one = [&](float v) { return within ? std::clamp(v, 0.0f, 1.0f) : v; };
    return {one((r.left - in.left) / w), one((in.up - r.up) / h), one((r.right - in.left) / w),
            one((in.up - r.down) / h)};
}
/// The pixels of a picture `w` by `h` of `in` that `r` is in, and one more around it. The layer
/// shows these alone: what the compositor blends is as large as it is, empty or not.
struct Pixels {
    int32_t x = 0, y = 0, width = 0, height = 0;
};
inline Pixels PixelsOf(const Rect& r, const Rect& in, uint32_t w, uint32_t h) {
    if (r.Empty() || in.Empty()) {
        return {};
    }
    const Cell c = CellOf(r, in);
    const auto low = [](float v, uint32_t size) {
        return std::max(static_cast<int32_t>(std::floor(v * static_cast<float>(size))) - 1, 0);
    };
    const auto high = [](float v, uint32_t size) {
        return std::min(static_cast<int32_t>(std::ceil(v * static_cast<float>(size))) + 1,
                        static_cast<int32_t>(size));
    };
    Pixels p{low(c.x0, w), low(c.y0, h), 0, 0};
    p.width = high(c.x1, w) - p.x;
    p.height = high(c.y1, h) - p.y;
    return c.x1 > c.x0 && c.y1 > c.y0 ? p : Pixels{};
}
/// And where on the screen they are.
inline Rect RectOf(const Pixels& p, const Rect& in, uint32_t w, uint32_t h) {
    const float px = (in.right - in.left) / static_cast<float>(w);
    const float py = (in.up - in.down) / static_cast<float>(h);
    return {in.left + px * static_cast<float>(p.x),
            in.left + px * static_cast<float>(p.x + p.width),
            in.up - py * static_cast<float>(p.y + p.height), in.up - py * static_cast<float>(p.y)};
}

/// HUD Opacity: the bar's part and the score's have it, the rest is as the game draws it.
inline std::vector<Cell> CellsFor(const KiuHud::Place& p, const Rect& in, float opacity) {
    if (!(opacity < 1.0f)) {
        return {Cell{}};
    }
    std::array<Cell, 2> see{};
    std::vector<float> xs{0.0f, 1.0f}, ys{0.0f, 1.0f};
    for (std::size_t i = 0; i < see.size(); ++i) {
        const KiuHudFade::Box b =
            KiuHudFade::GroupBox(p, i == 0 ? KiuHud::Group::Bar : KiuHud::Group::Score);
        see[i] = CellOf({-b.y1, -b.y0, b.x0, b.x1}, in);
        xs.insert(xs.end(), {see[i].x0, see[i].x1});
        ys.insert(ys.end(), {see[i].y0, see[i].y1});
    }
    std::sort(xs.begin(), xs.end());
    std::sort(ys.begin(), ys.end());
    std::vector<Cell> out;
    for (std::size_t y = 0; y + 1 < ys.size(); ++y) {
        for (std::size_t x = 0; x + 1 < xs.size(); ++x) {
            Cell c{xs[x], ys[y], xs[x + 1], ys[y + 1]};
            if (!(c.x1 > c.x0) || !(c.y1 > c.y0)) {
                continue;
            }
            const float mx = 0.5f * (c.x0 + c.x1), my = 0.5f * (c.y0 + c.y1);
            for (const Cell& s : see) {
                if (mx > s.x0 && mx < s.x1 && my > s.y0 && my < s.y1) {
                    c.opacity = std::clamp(opacity, 0.0f, 1.0f);
                }
            }
            out.push_back(c);
        }
    }
    return out;
}

/// The veil a question of the game has under it, over all that is on the screen (a desktop draw
/// log): a plane of the vertices' colour, by its alpha. The blend register, and the combiner stage
/// that takes that colour among those that pass on what they get. (The fade to black:
/// KiuMenu::MayBeFade.)
inline constexpr uint32_t kVeilBlend = 0x01760000;
inline constexpr uint32_t kVeilSources = 0x0FE00FE0, kStagePasses = 0x0FFF0FFF;

/// Which draws go into the picture (the emulation thread). The game draws both eyes' 2D, one eye's
/// like the other's, before it copies either picture out: the ones for the eye that comes first are
/// taken, the other's left out.
class Taker {
public:
    enum class Take { No, Yes, Drop };
    /// A piece about to be drawn at `target`; `use`: as KiuHudApart::Live says now, which holds for
    /// all of the game's picture.
    Take Ask(bool use, uint32_t target) {
        if (!asked) {
            asked = true;
            taking = use;
            first = target;
        }
        return !taking ? Take::No : target == first ? Take::Yes : Take::Drop;
    }
    bool Is(uint32_t target) const {
        return asked && target == first;
    }
    /// The game's target for an eye is 256 by 512 pixels, the picture a part of it: what is copied
    /// out begins somewhere in it.
    static constexpr uint32_t kTargetBytes = 256 * 512 * 4;
    /// A picture was copied out from there: true if it is of the target the taken ones are for:
    /// they are complete, and what comes now is the next picture's.
    bool Sent(uint32_t from) {
        if (!asked || from < first || from - first >= kTargetBytes) {
            return false;
        }
        *this = {};
        return true;
    }

private:
    bool asked = false, taking = false;
    uint32_t first = 0;
};

struct Live {
    /// The XR hooks: first person is on in a program that asks for this. By the settings alone
    /// while the game runs, so the images aren't made again as battles come and go.
    std::atomic<bool> wanted{false};
    /// The XR thread: the top screen is with the head now: the game's 2D may go into the picture.
    /// Else (the menu is open, the screens are swapped) it stays on the screen.
    std::atomic<bool> with_head{false};
    /// The XR thread: how much darker the top screen is shown than its picture (0 to 1).
    std::atomic<float> darker{0.0f};
    /// The renderer: the XR image is there.
    std::atomic<bool> ready{false};
    /// The renderer: a screenshot is waited for, so the next picture is to have all its 2D.
    std::atomic<bool> whole{false};
    /// The image has the bottom screen's pieces, that screen's own image hasn't.
    bool InUse() const {
        return wanted.load(std::memory_order_relaxed) && ready.load(std::memory_order_relaxed);
    }
    bool Takes() const {
        return InUse() && with_head.load(std::memory_order_relaxed) &&
               !whole.load(std::memory_order_relaxed);
    }
};
inline Live g_live;

} // namespace VideoCore::KiuHudApart

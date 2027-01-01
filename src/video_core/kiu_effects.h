// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: Kid Icarus: Uprising's powers and items at work, with how long each still runs
// (frame_xr/kiu_effects.h reads them). The game shows one icon at a time, on the bottom screen, and
// no time. Here: the icons of all, from the sheet the game has just for that (vk_kiu_hud2.h keeps
// it from the game's own draw), a bar that runs out under each, and the last seconds in the game's
// digits. What an enemy did to him (poison, the eggplant) goes with them: the game shows one of
// those, as the health bar's own picture, and that sheet has them all. Only for a program that asks
// (Live::wanted), never in Azahar VR.
//
// Pure but for the live state (unit tested: src/tests/frame_xr/kiu_effects.cpp). The drawing is
// renderer_vulkan's: renderer_vulkan_kiu_one_screen.cpp and renderer_vulkan_kiu_hud2.cpp.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

namespace VideoCore::KiuEffects {

inline constexpr std::size_t kMost = 6;
struct Effect {
    uint8_t icon = 0;   ///< the sheet's field: 8 a row
    float left = 0.0f;  ///< the game's seconds
    float whole = 0.0f; ///< of these; 0: it has no end of its own (no bar, no number)
    bool ailment = false; ///< `icon` is of the health bar's sheet, else of the powers'
    bool operator==(const Effect&) const = default;
};
struct List {
    std::array<Effect, kMost> at{};
    std::size_t count = 0;
    bool operator==(const List&) const = default;
    template <class Keeps>
    void Keep(const Keeps& keeps) {
        const auto end = at.begin() + static_cast<std::ptrdiff_t>(count);
        count = static_cast<std::size_t>(std::remove_if(at.begin(), end, [&](const Effect& e) {
                                             return !keeps(e);
                                         }) -
                                         at.begin());
        std::fill(at.begin() + static_cast<std::ptrdiff_t>(count), at.end(), Effect{});
    }
};

// In pixels as large as the bottom screen's: the icons in a row, under each its bar.
inline constexpr float kIcon = 32.0f, kBetween = 4.0f, kHigh = 46.0f;
constexpr float Wide(std::size_t count) {
    return count == 0 ? 0.0f : static_cast<float>(count) * (kIcon + kBetween) - kBetween;
}
constexpr float High(std::size_t rows) {
    return rows == 0 ? 0.0f : static_cast<float>(rows) * (kHigh + kBetween) - kBetween;
}
constexpr std::size_t RowsOf(std::size_t count, std::size_t columns) {
    return columns == 0 ? 0 : (count + columns - 1) / columns;
}
/// The number is there from here on; the bar is red and the icon blinks from here on.
inline constexpr float kCount = 10.0f, kEnding = 3.0f;

struct Quad {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0; ///< as the game's: v from the texture's foot
    std::array<float, 4> color{1.0f, 1.0f, 1.0f, 1.0f}; ///< times the texture
};
/// The icons' quads are of the icons' sheet, the ailments' of the health bar's, the others' of the
/// digits', which has a white spot for the bars.
struct Quads {
    std::vector<Quad> icons, ailments, rest;
};

/// Dark for a part of each half second, by its own time: so it stands still when that does.
inline bool Dimmed(float left) {
    const float t = left * 2.0f;
    return left < kEnding && t - std::floor(t) < 0.4f;
}

/// `columns` a row, from the top left.
inline Quads Draw(const List& list, std::size_t columns = kMost) {
    constexpr float kSheet = 256.0f;
    const auto quad = [](float x0, float y0, float x1, float y1, float u0, float v0, float u1,
                         float v1, const std::array<float, 4>& color) {
        return Quad{
            x0,   y0, x1, y1, u0 / kSheet, 1.0f - v0 / kSheet, u1 / kSheet, 1.0f - v1 / kSheet,
            color};
    };
    constexpr float kSpotX = 135.0f, kSpotY = 148.0f; // in the white card of the digits' sheet
    const auto plain = [&](float x0, float y0, float x1, float y1,
                           const std::array<float, 4>& color) {
        return quad(x0, y0, x1, y1, kSpotX, kSpotY, kSpotX, kSpotY, color);
    };
    Quads out;
    for (std::size_t i = 0; i < std::min(list.count, kMost); ++i) {
        const Effect& e = list.at[i];
        const std::size_t row = i / std::max<std::size_t>(columns, 1);
        const float x =
            static_cast<float>(i % std::max<std::size_t>(columns, 1)) * (kIcon + kBetween);
        const float y = static_cast<float>(row) * (kHigh + kBetween);
        // The health bar's pictures are 31 wide and high, from 1 in, 0 down in their fields.
        const float in = e.ailment ? 1.0f : 0.0f;
        const float u = static_cast<float>(e.icon % 8) * kIcon + in;
        const float v = static_cast<float>(e.icon / 8) * kIcon;
        const bool ends = e.whole > 0.0f;
        (e.ailment ? out.ailments : out.icons)
            .push_back(quad(x, y, x + kIcon, y + kIcon, u, v, u + kIcon - in, v + kIcon - in,
                            {1.0f, 1.0f, 1.0f, ends && Dimmed(e.left) ? 0.35f : 1.0f}));
        if (!ends) {
            continue;
        }
        const float share = std::clamp(e.left / e.whole, 0.0f, 1.0f);
        out.rest.push_back(plain(x, y + 33.0f, x + kIcon, y + kHigh, {0.0f, 0.0f, 0.0f, 0.8f}));
        out.rest.push_back(plain(x + 2.0f, y + 35.0f, x + 2.0f + 28.0f * share, y + kHigh - 2.0f,
                                 e.left < kEnding ? std::array{0.95f, 0.15f, 0.1f, 1.0f}
                                                  : std::array{1.0f, 0.82f, 0.0f, 1.0f}));
        if (e.left > kCount) {
            continue;
        }
        // The digits 0 to 9 are 13 wide each, at 97 to 111 down; drawn larger.
        constexpr float kDigit = 13.0f, kDigitTop = 97.0f, kDigitHigh = 14.0f, kLarger = 1.4f,
                        kStep = 10.0f * kLarger, kFoot = 34.0f;
        const int n = std::clamp(static_cast<int>(std::ceil(e.left)), 1, 10);
        float right = x + kIcon + 1.0f;
        for (int d = n; d > 0; d /= 10) {
            const float at = static_cast<float>(d % 10) * kDigit;
            out.rest.push_back(quad(right - kDigit * kLarger, y + kFoot - kDigitHigh * kLarger,
                                    right, y + kFoot, at, kDigitTop, at + kDigit,
                                    kDigitTop + kDigitHigh, {1.0f, 1.0f, 1.0f, 1.0f}));
            right -= kStep;
        }
    }
    return out;
}

/// The game's own icon and its shadow on the bottom screen, by the bounds of their draw (EUR
/// 0xA142E8: at 284..316 x 54..95, from up to 36 further right as it comes; the shadow bobs). Of
/// the 256 x 256 icons' sheet, which the caller looks at.
constexpr bool IsGamesIcon(uint32_t quads, float x0, float y0, float x1, float y1) {
    return quads == 2 && x0 > 276.0f && x0 < 324.0f && x1 - x0 < 40.0f && y0 > 44.0f &&
           y0 < 66.0f && y1 > 80.0f && y1 < 120.0f;
}

/// The health bar's picture on the top screen, by its one quad (EUR 0x9F54AC): a field of its 256 x
/// 256 sheet, as large as there. Pit's wing, or what an enemy did to him.
constexpr bool IsBarsPicture(float x0, float y0, float x1, float y1, float u0, float v0, float u1,
                             float v1) {
    const auto near = [](float a, float b) { return a - b < 0.1f && b - a < 0.1f; };
    const auto field = [&near](float at) {
        const float n = at / kIcon;
        return n > -0.01f && n < 8.0f &&
               near(at, static_cast<float>(static_cast<int>(n + 0.01f)) * kIcon);
    };
    const float left = u0 * 256.0f - 1.0f, top = (1.0f - v0) * 256.0f;
    return near(x1 - x0, 31.0f) && near(y1 - y0, 31.0f) && near((u1 - u0) * 256.0f, 31.0f) &&
           near((v0 - v1) * 256.0f, 31.0f) && field(left) && field(top);
}

struct Live {
    std::atomic<bool> wanted{false}; ///< the program's switch; false: nothing is read or drawn
    void Set(const List& l) {
        const bool none = l.count == 0;
        if (none && !any.load(std::memory_order_relaxed)) {
            return;
        }
        std::scoped_lock lock{mutex};
        list = l;
        any.store(!none, std::memory_order_relaxed);
    }
    /// What an enemy did to Pit has its icons in the health bar's sheet, which is known by the
    /// bar's own draw. A program that leaves the bar out waits for `bar_seen` in each battle, and
    /// says so in `bar_kept`: the sheet from then on is the one seen last.
    std::atomic<bool> bar_seen{false}, bar_kept{false};
    /// Not while switched off: the hooks may stand still then (the game paused).
    bool Any() const {
        return any.load(std::memory_order_relaxed) && wanted.load(std::memory_order_relaxed);
    }
    List Get() const {
        if (!Any()) {
            return {};
        }
        std::scoped_lock lock{mutex};
        return list;
    }

private:
    std::atomic<bool> any{false};
    mutable std::mutex mutex;
    List list;
};
inline Live g_live;

} // namespace VideoCore::KiuEffects

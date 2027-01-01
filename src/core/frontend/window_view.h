// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: how a program's window shows the finished picture (Uprising VR: src/uprising_vr/
// display): turned, one of it for each eye (a 3D TV, 3D glasses), its pixels sharp. The screens'
// layout, the program's menu over them and the mouse all count in the picture as the player sees
// it; only here it becomes the window. Nothing asked for, as always in Azahar VR: picture and
// window are the same.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <utility>
#include "common/common_types.h"

namespace Layout {

/// The numbers are kept in a program's settings.
enum class EyesShown : u8 {
    One = 0,
    Beside = 1,     ///< side by side, each eye its picture in full
    BesideHalf = 2, ///< squeezed to half as wide
    Above = 3,      ///< the left eye over the right
    AboveHalf = 4,
    RedCyan = 5, ///< for glasses with coloured lenses
    Rows = 6,    ///< every other row
    Count
};

struct WindowView {
    EyesShown eyes = EyesShown::One;
    u8 turns = 0; ///< quarters, clockwise
    bool swap_eyes = false;
    bool sharp = false; ///< a pixel of the game's is blended only where it meets the next
    bool operator==(const WindowView&) const = default;

    constexpr bool Plain() const {
        return eyes == EyesShown::One && turns == 0 && !sharp;
    }
    constexpr bool Beside() const {
        return eyes == EyesShown::Beside || eyes == EyesShown::BesideHalf;
    }
    constexpr bool Above() const {
        return eyes == EyesShown::Above || eyes == EyesShown::AboveHalf;
    }
    /// How many pictures lie in the window; the last two kinds have both eyes' in one place.
    constexpr int Places() const {
        return Beside() || Above() ? 2 : 1;
    }
    constexpr int Eyes() const {
        return eyes == EyesShown::One ? 1 : 2;
    }
};

/// The main window's. Its layout takes it at the next change (EmuWindow).
inline std::atomic<WindowView> g_window_view{};

/// V-Sync's Off counts in the window too while an XR runtime is there, which it doesn't in Azahar
/// VR: a program that has its players play in the window sets it. On is as it always is then, the
/// newest picture without tearing, never waiting for the display.
inline std::atomic<bool> g_vsync_off_with_xr{false};

/// The picture in a window of this size, in pixels as the player sees it.
constexpr std::pair<u32, u32> PictureSize(const WindowView& view, u32 width, u32 height) {
    if (view.Plain()) {
        return {width, height};
    }
    if (view.eyes == EyesShown::Beside) {
        width /= 2;
    } else if (view.eyes == EyesShown::Above) {
        height /= 2;
    }
    width = width == 0 ? 1 : width;
    height = height == 0 ? 1 : height;
    return view.turns % 2 != 0 ? std::pair{height, width} : std::pair{width, height};
}

/// Where a picture lies: x' = x[0] * u + x[1] * v + x[2], y' the same; u, v and x', y' are shares
/// (0 to 1) of the picture and of the window, from the top left.
struct Place {
    std::array<float, 3> x{1.0f, 0.0f, 0.0f}, y{0.0f, 1.0f, 0.0f};

    constexpr std::pair<float, float> At(float u, float v) const {
        return {x[0] * u + x[1] * v + x[2], y[0] * u + y[1] * v + y[2]};
    }
};

/// `index`: under Places().
constexpr Place PlaceOf(const WindowView& view, int index) {
    Place p;
    switch (view.turns % 4) {
    case 1:
        p.x = {0.0f, -1.0f, 1.0f};
        p.y = {1.0f, 0.0f, 0.0f};
        break;
    case 2:
        p.x = {-1.0f, 0.0f, 1.0f};
        p.y = {0.0f, -1.0f, 1.0f};
        break;
    case 3:
        p.x = {0.0f, 1.0f, 0.0f};
        p.y = {-1.0f, 0.0f, 1.0f};
        break;
    default:
        break;
    }
    const auto half = [index](std::array<float, 3>& a) {
        a = {a[0] / 2.0f, a[1] / 2.0f, (a[2] + static_cast<float>(index)) / 2.0f};
    };
    if (view.Beside()) {
        half(p.x);
    } else if (view.Above()) {
        half(p.y);
    }
    return p;
}

/// Which of the game's eyes the `index`th of Eyes() is: 0 the left.
constexpr int EyeOf(const WindowView& view, int index) {
    return view.swap_eyes && view.eyes != EyesShown::One ? 1 - index : index;
}

/// The point of the picture at this one of the window, in pixels; with two places, of either.
inline std::pair<float, float> InPicture(const WindowView& view, float x, float y, u32 width,
                                         u32 height) {
    if (view.Plain() || width == 0 || height == 0) {
        return {x, y};
    }
    float sx = x / static_cast<float>(width), sy = y / static_cast<float>(height);
    const bool second = (view.Beside() && sx >= 0.5f) || (view.Above() && sy >= 0.5f);
    const Place p = PlaceOf(view, second ? 1 : 0);
    sx -= p.x[2];
    sy -= p.y[2];
    // A turn leaves one of the two in each line.
    const float u = p.x[0] != 0.0f ? sx / p.x[0] : sy / p.y[0];
    const float v = p.x[1] != 0.0f ? sx / p.x[1] : sy / p.y[1];
    const auto [w, h] = PictureSize(view, width, height);
    return {u * static_cast<float>(w), v * static_cast<float>(h)};
}

/// The size a new player's window opens at on a screen with this much room: 16:9, two thirds of
/// the room high, or the least height it has. Narrower than 16:9 only where the room is.
constexpr std::pair<int, int> FirstWindow(int room_w, int room_h, int least_w, int least_h) {
    int h = std::max(room_h * 2 / 3, least_h), w = h * 16 / 9;
    if (h > room_h) {
        h = room_h;
        w = h * 16 / 9;
    }
    if (w > room_w) {
        w = room_w;
        h = w * 9 / 16;
    }
    return {std::min(std::max(w, least_w), room_w), std::min(std::max(h, least_h), room_h)};
}

} // namespace Layout

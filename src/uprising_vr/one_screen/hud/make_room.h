// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where a part of the battle's picture goes when something else is in its place: the nearest free
// one, smaller where that keeps it nearer. Pure (tests/hud.cpp).

#pragma once

#include <optional>
#include <span>
#include "video_core/kiu_hud2.h"

namespace UprisingVr::Hud {

using VideoCore::KiuOneScreen::Box;

struct Taken {
    Box box;
    float gap = 0.0f;    ///< a part that moves stays this far from it
    bool pushes = false; ///< a part nearer than that moves, not only one that is over it
};

inline bool Meet(const Box& a, const Box& b, float gap = 0.0f) {
    return !a.Empty() && !b.Empty() && a.x0 < b.x1 + gap && b.x0 < a.x1 + gap &&
           a.y0 < b.y1 + gap && b.y0 < a.y1 + gap;
}

/// Whether it can stay where it is.
bool Free(const Box& box, std::span<const Taken> taken);

/// In `room`, in the box's own shape. `side`: what stays where it is when it is only made smaller,
/// 0 its left edge to 1 its right one. `foot`: its lower edge stays. None: there is no room for
/// `least` of it.
inline constexpr float kLeastOf = 0.3f;
std::optional<Box> Nearest(const Box& wish, const Box& room, std::span<const Taken> taken,
                           float side, bool foot, float least = kLeastOf);

/// The same with its lower edge and its `side` where they are: only smaller, down to `least` of it.
std::optional<Box> InPlace(const Box& wish, std::span<const Taken> taken, float side, float least);

} // namespace UprisingVr::Hud

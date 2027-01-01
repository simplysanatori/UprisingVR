// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace UprisingVr::Hud {

/// Whether a pointer has moved, where all of them say where they are in turn: the mouse only when it
/// does, both hands' beams at each picture. Places it was at a moment ago count as resting.
class PointerMoved {
public:
    bool Update(float x, float y) {
        constexpr float kMoved = 12.0f; // in the game's pixels, more than a resting hand's
        if (std::ranges::any_of(at_, [&](const At& a) {
                return std::hypot(x - a.x, y - a.y) <= kMoved;
            })) {
            return false;
        }
        at_[next_] = {x, y};
        next_ = (next_ + 1) % at_.size();
        return true;
    }

private:
    struct At {
        float x = -1e6f, y = -1e6f;
    };
    std::array<At, 4> at_{};
    std::size_t next_ = 0;
};

} // namespace UprisingVr::Hud

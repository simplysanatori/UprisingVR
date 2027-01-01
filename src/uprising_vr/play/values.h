// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What the player can change about Pit and his camera on Big Screen and in the window, each way
// with a value of its own (one_screen/ways/way_values.cpp keeps them). The start values are the
// game's. Any thread.

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace UprisingVr::Play {

struct Range {
    uint32_t least, most, step, game;
    constexpr uint32_t Fit(uint32_t v) const {
        return std::clamp(v, least, most);
    }
};
// The distance's and the walk's: UprisingHack's (MIT; fearkov, Patrick Mill).
inline constexpr Range kCameraDistance{100, 160, 5, 100}; ///< percent
inline constexpr Range kLookFurther{0, 30, 5, 0};         ///< degrees, up and down each
inline constexpr Range kWalkSpeed{30, 80, 5, 50}; ///< percent of the Circle Pad's way: Pit starts
                                                  ///< at about 30, and dashes from 88

inline std::atomic<uint32_t> g_camera_distance{kCameraDistance.game};
inline std::atomic<uint32_t> g_look_further{kLookFurther.game};
inline std::atomic<uint32_t> g_walk_speed{kWalkSpeed.game};
inline std::atomic<bool> g_walk_by_default{false};
inline std::atomic<bool> g_flick_to_dash{true};

} // namespace UprisingVr::Play

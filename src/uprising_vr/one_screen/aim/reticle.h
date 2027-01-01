// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game hides its reticle 2.7 s after the last touch or shot, over 1.2 s. The mouse in the
// window holds a finger down, a beam doesn't. This starts the game's own countdown anew, the way
// the game does it for a finger (0x7C4700 in the European game, 0x7C4844 for the start itself).
//
// Pure, unit tested (src/uprising_vr/tests/aim.cpp).

#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include "frame_xr/input/kiu_turn.h"

namespace UprisingVr::Aim {

/// Where in the game's memory, as offsets from the aim (kiu_turn.h).
inline constexpr uint32_t kAimRing = 0xF8;   ///< what draws the reticle; its first word: the aim
inline constexpr uint32_t kAimTimes = 0xFC;  ///< floats: seconds it stays, seconds it fades
inline constexpr uint32_t kAimHidden = 0x10; ///< kAimFlags: the game wants none (a film)
inline constexpr uint32_t kRingFlags = 0x14; ///< bit 0: shown, bit 1: fading
inline constexpr uint32_t kRingStays = 0x18, kRingFades = 0x1C; ///< floats: what is left

struct ReticleShown {
    uint32_t ring = 0;
    uint32_t flags = 0, stays = 0, fades = 0; ///< to write, the last two as a float's bits
};

/// Nothing if the game hides it or this isn't what it should be.
inline std::optional<ReticleShown> KeepReticle(const FrameXr::Input::KiuTurn::Reader& reader,
                                               uint32_t aim) {
    namespace KT = FrameXr::Input::KiuTurn;
    uint32_t hidden = 0, times = 0, back = 0;
    ReticleShown out;
    if (aim == 0 || !reader.Read32(aim + KT::kAimFlags, hidden) || (hidden & kAimHidden) != 0 ||
        !reader.Read32(aim + kAimRing, out.ring) || !reader.Read32(aim + kAimTimes, times) ||
        out.ring == 0 || times == 0 || !reader.Read32(out.ring, back) || back != aim ||
        !reader.Read32(times, out.stays) || !reader.Read32(times + 4, out.fades) ||
        !reader.Read32(out.ring + kRingFlags, out.flags)) {
        return std::nullopt;
    }
    for (const uint32_t bits : {out.stays, out.fades}) {
        const float seconds = std::bit_cast<float>(bits);
        if (!(seconds > 0.0f && seconds < 60.0f)) {
            return std::nullopt;
        }
    }
    out.flags = (out.flags | 1u) & ~2u;
    return out;
}

} // namespace UprisingVr::Aim

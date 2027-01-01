// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How long the emulated screen's refresh lasts, for a program whose game can follow a faster
// display (Uprising VR: src/uprising_vr/refresh). Only the time from one VBlank to the next
// changes: the processor's clock, the sound and every timer go by the same ticks as before.
// Never said, as in Azahar VR: the console's 59.83 a second, exactly as without this file.
//
// What counts VBlanks to know how long something is keeps to 60ths of a second: Sixtieth().

#pragma once

#include <atomic>
#include <cstdint>

namespace Common::GuestRefresh {

/// ARM11 ticks from one VBlank to the next, read as each is planned; 0: the console's.
inline std::atomic<uint32_t> g_ticks{0};

inline uint64_t TicksOr(uint64_t console) {
    const uint32_t ticks = g_ticks.load(std::memory_order_relaxed);
    return ticks != 0 ? ticks : console;
}

/// Which VBlanks end a 60th of a second (one of the console's VBlanks), each counted by how much of
/// it has passed since the one before.
class Sixtieths {
public:
    /// The next VBlank comes `ticks` after this one.
    void Plan(uint64_t ticks) {
        planned = ticks;
    }
    /// It is here.
    bool Arrive(uint64_t console) {
        so_far += planned == 0 ? console : planned;
        if (so_far + kHair < console) {
            return false;
        }
        so_far -= so_far < console ? so_far : console;
        return true;
    }

private:
    static constexpr uint64_t kHair = 2; ///< ticks: two halves of an odd number
    uint64_t planned = 0, so_far = 0;
};

inline std::atomic<bool> g_sixtieth{true};

/// Whether the VBlank that is now ends a 60th of a second. Always, at the console's rate.
inline bool Sixtieth() {
    return g_sixtieth.load(std::memory_order_relaxed);
}

} // namespace Common::GuestRefresh

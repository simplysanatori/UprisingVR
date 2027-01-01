// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: View, then the Right Trigger let go, on a gamepad in a window: Fast Forward, as the
// mapper has it for the VR controllers (mapper.cpp). Only for a program that asks for it
// (g_pad_forward); a gamepad's own mapping knows no such pair.

#pragma once

#include <atomic>
#include <cstdint>
#include "frame_xr/input/mapper.h"

namespace FrameXr::Input {

/// Whether the pair is on now, told `asked` when it was just pressed. Called with the hub locked,
/// any thread. Unset (Azahar VR): never on.
using PadForwardFn = bool (*)(bool asked);
inline std::atomic<PadForwardFn> g_pad_forward{nullptr};

class PadForward {
public:
    /// The two buttons as they are, taken away what is the pair's. True: Fast Forward on or off.
    /// `taps`: View is a button to tap (Pause), so the game has it as it is let go, however long
    /// that takes. Else it's held back as long as the mapper does it.
    bool Update(bool& view, bool& trigger, bool taps, std::int64_t now_ns) {
        const bool v = view, t = trigger;
        if (v && !view_) {
            armed_ = !t; // the trigger first is a shot
            waits_ = armed_;
            since_ns_ = now_ns;
        }
        if (t && !trigger_ && v && armed_) {
            pulls_ = takes_view_ = takes_trigger_ = true;
            waits_ = false;
        }
        if (waits_ && !v) { // a tap: the game has it late
            waits_ = false;
            until_ns_ = now_ns + times_.start_pulse_ns;
        } else if (waits_ && !taps && now_ns - since_ns_ >= times_.chord_grace_ns) {
            waits_ = false;
        }
        bool asked = false;
        if (pulls_ && !t) {
            asked = (v || view_) && now_ns >= next_ns_;
            pulls_ = false;
        } else if (pulls_ && !v) { // View let go first: nothing
            pulls_ = false;
        }
        if (asked) {
            next_ns_ = now_ns + times_.quick_cooldown_ns;
        }
        armed_ = armed_ && v;
        takes_view_ = takes_view_ && v; // until each is let go
        takes_trigger_ = takes_trigger_ && t;
        view = (v && !waits_ && !takes_view_) || now_ns < until_ns_;
        trigger = t && !takes_trigger_;
        view_ = v;
        trigger_ = t;
        return asked;
    }

private:
    MapperConfig times_{};
    bool view_ = false, trigger_ = false;
    bool armed_ = false, waits_ = false, pulls_ = false;
    bool takes_view_ = false, takes_trigger_ = false;
    std::int64_t since_ns_ = 0, until_ns_ = 0, next_ns_ = 0;
};

} // namespace FrameXr::Input

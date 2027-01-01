// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What the game has of a gamepad without OpenXR (with it, frame_xr/input/mapper.cpp and the hub do
// the same):
// - Menu is Start when it's tapped, sent as it is let go. Held it opens our menu (host.cpp), and
// the
//   game mustn't see that: on the hub Start is Move Out!.
// - A button that is down as our menu closes stays ours until it's let go. The B that closes it is
//   the game's A.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include "frame_xr/input/mapper.h"

namespace UprisingVr::Window {

template <std::size_t N>
class PadGate {
public:
    /// `buttons` as they are now, taken away what isn't for the game. `ours`: our menu or a
    /// keyboard has them, or had since the last time.
    void Update(std::array<bool, N>& buttons, std::size_t start, bool ours, std::int64_t now_ns) {
        for (std::size_t i = 0; i < N; ++i) {
            kept_[i] = buttons[i] && (ours || kept_[i]);
            buttons[i] = buttons[i] && !kept_[i];
        }
        if (kept_[start]) {
            down_ = false;
        }
        buttons[start] = Tapped(buttons[start], now_ns);
    }

private:
    bool Tapped(bool held, std::int64_t now_ns) {
        if (held) {
            if (!down_) {
                since_ns_ = now_ns;
                until_ns_ = now_ns; // a new press ends the last tap
            }
        } else if (down_ && now_ns - since_ns_ < times_.menu_tap_max_ns) {
            until_ns_ = now_ns + times_.start_pulse_ns;
        }
        down_ = held;
        return now_ns < until_ns_;
    }

    const FrameXr::Input::MapperConfig times_{};
    std::array<bool, N> kept_{};
    bool down_ = false;
    std::int64_t since_ns_ = 0, until_ns_ = 0;
};

} // namespace UprisingVr::Window

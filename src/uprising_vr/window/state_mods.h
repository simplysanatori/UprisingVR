// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A state that was made without the player's mods leaves them out till a restart
// (core/state_mods.h). Says so once the load is over, in any way to play.

#pragma once

#include <cstdint>
#include <utility>

namespace UprisingVr::Window {

/// When to say it: a second or two after the load, and again only after a state with the mods, or a
/// restart, brought them back.
class LeftOutNote {
public:
    /// Once a second. `loads`: the states loaded so far (Common::FrameWay::LoadsSeen).
    bool Tick(uint32_t loads, bool left_out) {
        if (!left_out) {
            said_ = false;
        }
        if (std::exchange(loads_, loads) != loads) {
            return false; // just now: "Quick Loaded" has its moment first
        }
        return left_out && !std::exchange(said_, true);
    }

private:
    uint32_t loads_ = 0;
    bool said_ = false;
};

/// Before a game starts.
void InstallStateMods();
/// GUI thread, once a second.
void StateModsTick();

} // namespace UprisingVr::Window

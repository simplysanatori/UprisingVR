// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What app.cpp (emulation thread) and window.cpp (Qt's) tell each other.

#pragma once

#include <mutex>
#include <optional>
#include "uprising_vr/one_screen/aim/aimer.h"

namespace UprisingVr::Aim {

/// The game as the last VBlank saw it.
struct Seen {
    int64_t at_ns = 0;   ///< steady clock; 0: never
    bool window = false; ///< the window is how the game is played
    bool aims = false;   ///< and this part writes the reticle there
    bool battle = false;
    bool paused = false; ///< the game's own pause
    Where where = Where::Nowhere;
};

struct Shared {
    std::mutex mutex;
    Seen seen;                   ///< app.cpp writes it
    std::optional<Vec2> pointer; ///< window.cpp: the mouse moved there; app.cpp takes it
    Vec2 look;                   ///< the captured mouse's movement; app.cpp takes it
    bool captured = false;       ///< window.cpp: the mouse aims
};
Shared& TheShared();
int64_t NowNs();
/// The saved values, a test switch's over them.
Values ValuesNow();

/// Qt's thread.
void StartWindow();

} // namespace UprisingVr::Aim

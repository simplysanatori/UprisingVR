// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus at the display's rate in the app's window: its updates and pictures come as often as
// the display has room for one, up to 144 a second. In the headset, at 60 (the start value) and
// with Fast Forward it is the console's rate and the game's own code.

#pragma once

#include <string>

namespace UprisingVr::Refresh {

void Install(); ///< after everything else that has the game's VBlank
void Uninstall();

// The menu's row, any thread.
bool Wanted(); ///< at the display's rate, not 60; kept in frame_rate.ini
void Want(bool display);
/// Why the display's rate can't be had here; empty: it can.
std::string WhyNot();

} // namespace UprisingVr::Refresh

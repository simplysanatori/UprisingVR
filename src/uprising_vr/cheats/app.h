// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The app's own cheats (own_cheats.h) in the running app: at the game's VBlanks, in the menu's
// Cheats list before the downloaded ones, kept in cheats.ini for each game.

#pragma once

namespace UprisingVr::Cheats {

void Install();   ///< before the frontend starts, after Aim::Install
void Uninstall(); ///< after it ended, before Aim::Uninstall

} // namespace UprisingVr::Cheats

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The in-game menu and the messages in the app's window: the same MenuPanel as the headset's,
// drawn over the game's picture (video_core/window_overlay.h). The mouse is its pointer, keys and
// a gamepad move a focus (frame_xr/menu/focus.h), and what was used last counts. Closed, nothing
// of it runs but, without OpenXR, a look at the gamepad for Menu held.

#pragma once

namespace UprisingVr::Window {

void Install();   ///< before the frontend starts, after Aim::Install: its keys come first
void Uninstall(); ///< after it ended
void AddFonts();  ///< style.qss's, to Qt's. GUI thread, with the event loop

/// The game is played with the keyboard and the mouse, not with a gamepad: by the last press before
/// the menu opened, without one by whether a gamepad is there. Any thread.
bool KeysFirst();
/// The same by the last press until now.
bool PlaysWithKeys();

} // namespace UprisingVr::Window

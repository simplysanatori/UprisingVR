// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The bottom screen in a window of its own (Screen Layout's Separate Windows, values.h). It's
// Azahar's second window, shown and hidden here (common/frame_flat.h SecondWindow): the menu stays
// in the first one, the keys work in both, and closing it ends the layout, not the game.

#pragma once

class QWidget;

namespace UprisingVr::Display {

void InstallSecondWindow(); ///< before the frontend starts

/// Any thread; the window follows.
void WantSecondWindow(bool wanted);

/// GUI thread.
bool InSecondWindow(const QWidget* widget);

} // namespace UprisingVr::Display

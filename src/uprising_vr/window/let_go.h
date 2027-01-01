// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Our menu, the keyboard's page or a dialog comes over the game while something is held in the
// window. The end of that goes to what is on top, so the game would have it held for good: a finger
// that follows the mouse until the next click. It's let go as the other comes up instead.

#pragma once

namespace Frontend {
class EmuWindow;
}

namespace UprisingVr::Window {

/// The window's touch (the left button), its tilt and look (right and middle) and the keys of the
/// controls. GUI thread.
void LetGoOfGame(Frontend::EmuWindow& window);

/// Whether something has just come over the game: once each time.
class Cover {
public:
    bool Came(bool covered) {
        const bool came = covered && !covered_;
        covered_ = covered;
        return came;
    }

private:
    bool covered_ = false;
};

} // namespace UprisingVr::Window

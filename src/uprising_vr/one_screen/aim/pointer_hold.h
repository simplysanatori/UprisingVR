// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The pointer held in the window on Wayland, where a program can't move it: locked in its place
// while the mouse looks around (the movement comes on its own then), or kept inside the window
// while it is the reticle. The compositor lets it go by itself when the window loses the focus or
// the program ends, in whatever way. On X11 there's none: window.cpp moves the pointer back.
//
// Qt's thread only.

#pragma once

#include <functional>
#include <memory>
#include "uprising_vr/one_screen/aim/aimer.h"

class QWindow;

namespace UprisingVr::Aim {

class PointerHold {
public:
    enum class Kind { None, Lock, Keep };

    /// Null where there's none: not Wayland, or a compositor without the two protocols. `moved`:
    /// the mouse's movement while it's locked, in the window's units, right and down.
    static std::unique_ptr<PointerHold> Create(std::function<void(Vec2)> moved);
    ~PointerHold();

    /// Holds it over `window`, the one the pointer is on; nothing new where it already does.
    void Hold(Kind kind, QWindow* window);
    void LetGo();

private:
    struct Parts;
    explicit PointerHold(std::unique_ptr<Parts> parts);
    std::unique_ptr<Parts> parts_;
};

} // namespace UprisingVr::Aim

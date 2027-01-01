// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The menu's rows for Flat's window (values.h), and for what the console's cameras get. Only in
// Flat.

#pragma once

#include <string>
#include <vector>
#include "frame_xr/menu/app_menu.h"

namespace UprisingVr::Display {

/// What the game's cameras see.
enum class Camera : int { None, Picture, Webcam };

/// None set: the values stay in memory (the tests, the page dump).
struct Calls {
    void (*changed)() = nullptr; ///< after any change of the window's
    Camera (*camera)() = nullptr;
    void (*set_camera)(Camera camera) = nullptr;
    void (*choose_picture)() = nullptr;
    /// The webcams' names; a list stays as it is and is never freed (AppRow::options_now).
    const std::vector<std::string>& (*webcams)() = nullptr;
    void (*webcam_changed)() = nullptr;
};
void SetCalls(const Calls& calls); ///< before the menu's thread

/// Graphics opens with the 3D's, with the heading of the picture's after them.
std::vector<FrameXr::Menu::AppRow> Rows3d();
std::vector<FrameXr::Menu::AppRow> Rows();
/// Why the big screen's other 3D rows are greyed (menu/rows.cpp); empty: they aren't.
std::string Needs3dOn();

} // namespace UprisingVr::Display

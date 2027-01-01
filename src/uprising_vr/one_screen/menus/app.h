// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include "common/frame_way.h"

namespace UprisingVr::Menus {

/// The game's menus on one screen, and pointing at them.
void Install();
void Uninstall();

/// common/frame_way.h Hooks::point, while a menu's parts are up. Any thread.
bool Point(float& u, float& v, bool held);

} // namespace UprisingVr::Menus

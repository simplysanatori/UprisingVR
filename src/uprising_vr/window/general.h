// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

namespace UprisingVr::Window {

/// The menu's own rows in Settings, General (menu/general_rows.cpp) get and set the real thing.
/// `settings_window`: a link to Azahar's settings window there too. Before Menu::Register.
void ServeRows(bool settings_window);

} // namespace UprisingVr::Window

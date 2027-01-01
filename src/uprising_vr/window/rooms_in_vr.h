// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Settings, General, Multiplayer, in the headset: what the menu's own page (menu/rooms_page.cpp)
// shows and does. Same rooms, name, code and router as in the window's page (rooms.h).

#pragma once

#include <memory>
#include "uprising_vr/menu/menu.h"

namespace UprisingVr::Window {

/// AppCalls::rooms and rooms_press. The menu's thread.
std::shared_ptr<const Menu::RoomsSeen> RoomsNow();
void PressInRooms(Menu::RoomsPart part);

} // namespace UprisingVr::Window

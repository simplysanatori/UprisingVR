// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Settings, General, Multiplayer, in the window: a page with the player's name in rooms, the ways
// into one, and who is in it. The rooms and their windows are Azahar's (citra_qt/multiplayer), in
// our look; they get what they need without its frame, its list of games and its settings: a
// heading, Close, and Kid Icarus: Uprising as the game. Nothing of it exists before the page is
// opened, and nothing connects before one of its buttons is pressed. GUI thread.

#pragma once

#include <string>

namespace UprisingVr::Window {

void OpenRooms();
/// My name in rooms, the console's user name; empty: none yet, or the console is busy. It waits two
/// seconds for it at most.
std::string Name();
/// Only one that fits (room_words.h).
void SetName(const std::string& name);
/// VR has the game: the page and the rooms' windows close, they'd be open unseen and take every
/// key. The room stays. Costs nothing without one.
void CloseRoomsInVr();

/// I'm in a room, or on the way into one: the match rules (Common::FrameWay::Together). Any thread.
bool InRoom();
/// Once, with the event loop up. `changed`: InRoom may be, any thread.
void WatchRoom(void (*changed)());

} // namespace UprisingVr::Window

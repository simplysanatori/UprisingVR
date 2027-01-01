// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Multiplayer's words (rooms.h): what a name in a room may be, and what Azahar's room windows say
// here where they name Azahar, its list of games or a settings page this app doesn't have.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/rooms/session.h"

namespace UprisingVr::Window::RoomWords {

/// What a room takes (4 to 20 of these letters) and the console's own user name holds (10).
bool NameFits(std::string_view name);

/// Our words for a text of theirs, null: as it is.
const char* For(std::string_view theirs);

/// Whether a text with this context (a class, as Qt has it) is from those windows.
bool InRooms(std::string_view context);

/// "Test Room, 2 of 8 Players".
std::string Line(std::string_view room, std::size_t players, std::size_t places);
/// The players, a comma between them.
std::string Names(const std::vector<std::string>& players);

/// For the one who created the room: its code, or what's left to do so that friends reach it.
/// Empty when no router was asked.
std::string Reach(const Rooms::PortAnswer& answer);
/// The code alone, empty without one, and what stands under it, or in its place.
std::string Code(const Rooms::PortAnswer& answer);
std::string UnderCode(const Rooms::PortAnswer& answer);
/// Why I'm not in a room, or not any more; empty: no reason.
std::string Why(Rooms::Fault fault);
/// What a friend with Azahar types: "203.0.113.7:24872".
std::string AddressLine(const Rooms::Endpoint& room);

/// What stands in Join Room's address field: a code, an address, or one with its port behind
/// it. `port` stays 0 if the text has none.
struct Way {
    std::string address;
    unsigned port = 0;
};
/// Nothing for what can't be one of them. An address as such isn't looked at any closer.
std::optional<Way> ReadWay(std::string_view text);

} // namespace UprisingVr::Window::RoomWords

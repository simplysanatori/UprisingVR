// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Creating a room, joining one and leaving it without any window, for the headset's menu. The rooms
// are Azahar's (network/room.h, room_member.h), and so is what its windows see of them: whichever
// way I came in, this says where I am. Joining can take five seconds, so all three run on a thread
// of their own.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace UprisingVr::Rooms {

enum class Stage : uint8_t { Out, Creating, Joining, In, Leaving };

/// Why I'm not in a room, or not any more.
enum class Fault : uint8_t {
    None,
    NotCreated,
    NoAnswer,
    Full,
    Name, ///< somebody there has mine
    Copy, ///< somebody there has my console's number
    Version,
    Password,
    Banned,
    Kicked,
    Lost,
};

struct Session {
    Stage stage = Stage::Out;
    bool mine = false; ///< I created the room
    std::string room;
    std::vector<std::string> players;
    std::size_t places = 0;
    Fault fault = Fault::None; ///< the last try's or the last room's; gone with the next try
    bool operator==(const Session&) const = default;
};

/// Who I am in a room.
struct Me {
    std::string name, console;
    std::array<uint8_t, 6> mac{};
};

struct NewRoom {
    std::string name;
    uint16_t port = 0;
    uint32_t places = 0;
    std::string game;
    uint64_t game_id = 0;
};

/// The router may be asked for the next room I create, by the window or the headset's menu. On again
/// at each start.
inline std::atomic<bool> g_internet{true};

/// Once, with the network up. `changed`: Now() is another one, or a job is done; any thread.
/// `lost`: a room I was in is gone, or I'm out of it, and I didn't leave; any thread.
void Follow(void (*changed)(), void (*lost)(Fault why));
/// Any thread, never waits for the network.
Session Now();

/// Each false while another one runs. A room I'm in is left first.
bool Create(const Me& me, const NewRoom& room);
bool Join(const Me& me, const std::string& address, uint16_t port);
/// Closes the room if it's mine.
bool Leave();
/// Waits for what runs, five seconds at most. Before the network goes; nothing starts after it.
void End();

} // namespace UprisingVr::Rooms

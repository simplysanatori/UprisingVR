// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <iterator>
#include <utility>
#include "uprising_vr/standalone.h"
#include "uprising_vr/window/room_words.h"

namespace UprisingVr::Window::RoomWords {

namespace {

constexpr std::pair<std::string_view, const char*> kWords[]{
    // multiplayer/*.ui
    {"Public Room Browser", "Public Rooms"},
    {"Applications I Own", "Only Kid Icarus: Uprising"},
    {"Preferred Application", "Game"},
    {"Hide Empty Rooms", "Hide Empty"},
    {"Hide Full Rooms", "Hide Full"},
    {"Refresh Lobby", "Refresh"},
    {"Refresh List", "Refresh"},
    {"Server Address", "Address or Code"},
    {"Host Room", "Create"},
    {"Direct Connect", "Join Room"},
    {"Connect", "Join"},
    {"Connecting", "Joining"},
    {"Moderation...", "Moderation"},
    {"(Leave blank for open room)", "Optional"},
    {"Room Description", "Description"},
    // client_room.cpp, chat_room.cpp
    {"%1 (%2/%3 members) - connected", "%1 (%2 of %3 Players)"},
    {"Members", "Players"},
    {"Send Message", "Send"},
    {"Send Chat Message", "Message"},
    {"Not running an application", "Not in a game"},
    // message.cpp
    {"You are about to close the room. Any network connections will be closed.",
     "Leave this room? If you created it, it closes for everyone."},
    {"Username is not valid. Must be 4 to 20 alphanumeric characters.",
     "Your name needs 4 to 10 letters or numbers."},
    {"Room name is not valid. Must be 4 to 20 alphanumeric characters.",
     "The room's name needs 4 to 20 letters or numbers."},
    {"Username is already in use or not valid. Please choose another.",
     "Someone in the room already has your name. Choose another one."},
    {"IP is not a valid IPv4 address.",
     "That's neither an address nor a room's code. Check every letter."},
    {"Unable to connect to the host. Verify that the connection settings are correct. If you still "
     "cannot connect, contact the room host and verify that the host is properly configured with "
     "the external port forwarded.",
     "No room answers there. Check the code or the address, and ask whether the room is still "
     "open."},
    {"Port must be a number between 0 to 65535.", "The port is a number from 0 to 65535."},
    {"Creating a room failed. Please retry. Restarting Azahar might be necessary.",
     "The room couldn't be created. Another program may use its port, try a different one."},
    {"Version mismatch! Please update to the latest version of Azahar. If the problem persists, "
     "contact the room host and ask them to update the server.",
     "The room is from another version. You and its host both need the newest one."},
    {"MAC address is already in use. Please choose another.",
     "Someone in the room has a copy of your Uprising VR folder. Each device needs its own."},
    {"Your Console ID conflicted with someone else's in the room.\n\nPlease go to Emulation > "
     "Configure > System to regenerate your Console ID.",
     "Someone in the room has a copy of your Uprising VR folder. Each device needs its own."},
};

} // namespace

bool NameFits(std::string_view name) {
    return name.size() >= 4 && name.size() <= 10 && std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '.' || c == '_' || c == '-' || c == ' ';
           });
}

const char* For(std::string_view theirs) {
    const auto it =
        std::ranges::find(kWords, theirs, &std::pair<std::string_view, const char*>::first);
    return it == std::end(kWords) ? nullptr : it->second;
}

bool InRooms(std::string_view context) {
    constexpr std::string_view kThere[]{
        "ChatRoom",      "ChatRoomWindow",      "ClientRoom",       "ClientRoomWindow",
        "DirectConnect", "DirectConnectWindow", "HostRoom",         "HostRoomWindow",
        "Lobby",         "ModerationDialog",    "MultiplayerState", "NetworkMessage::ErrorManager",
    };
    return std::ranges::find(kThere, context) != std::end(kThere);
}

std::string Line(std::string_view room, std::size_t players, std::size_t places) {
    return std::string(room) + ", " + std::to_string(players) + " of " + std::to_string(places) +
           " Players";
}

std::string Names(const std::vector<std::string>& players) {
    std::string out;
    for (const std::string& name : players) {
        out += (out.empty() ? "" : ", ") + name;
    }
    return out;
}

std::string AddressLine(const Rooms::Endpoint& room) {
    return Rooms::AddressText(room.address) + ":" + std::to_string(room.port);
}

std::string Code(const Rooms::PortAnswer& answer) {
    return answer.state == Rooms::PortState::Open ? Rooms::MakeCode(answer.room) : std::string{};
}

std::string Reach(const Rooms::PortAnswer& answer) {
    const std::string code = Code(answer);
    return code.empty() ? UnderCode(answer) : "Room Code: " + code + "\n" + UnderCode(answer);
}

std::string Why(Rooms::Fault fault) { // drafts, but for those that kWords has
    using enum Rooms::Fault;
    switch (fault) {
    case None:
        break;
    case NotCreated:
        return "The room couldn't be created. Another program may use its port.";
    case NoAnswer:
        return "No room answers there. Check the code or the address, and ask whether the room is "
               "still open.";
    case Full:
        return "The room is full.";
    case Name:
        return "Someone in the room already has your name. Choose another one.";
    case Copy:
        return "Someone in the room has a copy of your Uprising VR folder. Each device needs its "
               "own.";
    case Version:
        return "The room is from another version. You and its host both need the newest one.";
    case Password:
        return Standalone::g_on
                   ? "The room has a password. Ask its host for a room without one."
                   : "The room has a password. Join it in Flat, where you can type one.";
    case Banned:
        return "The room's host has banned you.";
    case Kicked:
        return "The room's host has removed you.";
    case Lost:
        return "The connection to the room is lost, or its host closed it.";
    }
    return {};
}

std::string UnderCode(const Rooms::PortAnswer& answer) { // drafts
    using enum Rooms::PortState;
    const std::string port = std::to_string(answer.port);
    const std::string own = answer.own ? Rooms::AddressText(answer.own) : std::string{};
    const std::string home =
        own.empty() ? "" : "\nIn your own network friends join at " + own + ", port " + port + ".";
    const std::string by_hand = "Open UDP port " + port + " to " +
                                (own.empty() ? "this device" : own) +
                                " in the router's settings, then friends join with your internet "
                                "address. Or let a friend create the room.";
    switch (answer.state) {
    case Asking:
        return "Asking your router to let friends in...";
    case Open:
        return std::string{"Friends enter it in Join Room. Only give it to people you trust."} +
               (answer.for_good ? "\nYour router keeps the port open until the room closes. If the "
                                  "app crashes, close it in the router's settings."
                                : "") +
               home; // many routers don't let the outside address in from inside
    case Refused:
        return "Your router said no to opening a port. " + by_hand + home;
    case NoRouter:
        return "Your router doesn't open ports by itself. " + by_hand + home;
    case Shared:
        return "Friends outside your home can't reach this room. One of them can create it "
               "instead." +
               home;
    case Off:
        return home.empty() ? "" : home.substr(1);
    case Untouched:
        break;
    }
    return {};
}

std::optional<Way> ReadWay(std::string_view text) {
    while (!text.empty() && static_cast<unsigned char>(text.front()) <= ' ') {
        text.remove_prefix(1);
    }
    while (!text.empty() && static_cast<unsigned char>(text.back()) <= ' ') {
        text.remove_suffix(1);
    }
    if (text.empty()) {
        return std::nullopt;
    }
    if (Rooms::LooksLikeCode(text)) {
        const auto room = Rooms::ReadCode(text);
        return room ? std::optional{Way{Rooms::AddressText(room->address), room->port}}
                    : std::nullopt;
    }
    if (const auto colon = text.find(':');
        colon != std::string_view::npos && Rooms::ReadAddress(text.substr(0, colon))) {
        unsigned port = 0;
        for (const char c : text.substr(colon + 1)) {
            if (c < '0' || c > '9' || (port = port * 10 + static_cast<unsigned>(c - '0')) > 65535) {
                return std::nullopt;
            }
        }
        return port ? std::optional{Way{std::string{text.substr(0, colon)}, port}} : std::nullopt;
    }
    return Way{std::string{text}};
}

} // namespace UprisingVr::Window::RoomWords

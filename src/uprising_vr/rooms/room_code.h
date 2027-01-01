// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A room's code: its address and port in a few letters, to tell a friend. K7MX-4Q2P where the room
// has Azahar's own port, 4 letters more where it has another. Everybody who has it can read the
// address in it, it's short, not secret.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace UprisingVr::Rooms {

inline constexpr uint16_t kRoomPort = 24872; ///< Network::DefaultRoomPort

struct Endpoint {
    uint32_t address = 0; ///< IPv4, 1.2.3.4 is 0x01020304
    uint16_t port = 0;
    bool operator==(const Endpoint&) const = default;
};

std::string MakeCode(const Endpoint& room);

/// What a code says. Small letters, spaces, a missing dash and O for 0 or I and L for 1 are fine.
/// One wrong letter or two swapped ones aren't: nothing then.
std::optional<Endpoint> ReadCode(std::string_view text);

/// Whether it's meant as a code and not as an address: letters and numbers, no dot or colon.
bool LooksLikeCode(std::string_view text);

std::string AddressText(uint32_t address);
std::optional<uint32_t> ReadAddress(std::string_view text); ///< 1.2.3.4 and nothing else

/// An address nobody outside can reach: a home network's, or one a provider shares among customers.
bool IsShared(uint32_t address);

} // namespace UprisingVr::Rooms

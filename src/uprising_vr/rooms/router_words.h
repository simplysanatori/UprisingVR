// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What is said to a router to have it open a port, and how its answers are read: PCP (RFC 6887),
// NAT-PMP (RFC 6886) and UPnP IGD. No sockets here. An answer can be anything, so every reader
// checks all it uses and gives nothing for one that breaks off.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "uprising_vr/rooms/room_code.h"

namespace UprisingVr::Rooms::Words {

using Bytes = std::vector<uint8_t>;
using Nonce = std::array<uint8_t, 12>;

/// A router's yes: the port outside, for how long, and with PCP the address too.
struct Opened {
    uint32_t address = 0;
    uint16_t port = 0;
    uint32_t seconds = 0;
};
struct Reply {
    int code = -1;           ///< 0 yes, more: its reason for a no, -1 not an answer to this
    bool only_older = false; ///< it knows NAT-PMP, not PCP
    std::optional<Opened> opened;
};

// seconds 0 gives the port back
Bytes PcpMap(const Nonce& nonce, uint32_t own, uint16_t inside, uint16_t outside, uint32_t seconds);
Reply ReadPcpMap(std::span<const uint8_t> answer, const Nonce& nonce, uint16_t inside);

Bytes PmpAddress();
Reply ReadPmpAddress(std::span<const uint8_t> answer); ///< opened.address
Bytes PmpMap(uint16_t inside, uint16_t outside, uint32_t seconds);
Reply ReadPmpMap(std::span<const uint8_t> answer, uint16_t inside);

struct Url {
    Endpoint host;
    std::string path;
};
/// http with a numeric address only: a router names itself like that, and nothing else is asked.
std::optional<Url> ReadUrl(std::string_view text);

std::string Search(std::string_view target); ///< what is called out into the home network
std::optional<Url> ReadFound(std::string_view answer);

/// The part of an HTTP answer after its head, nothing unless it's whole. `code` is its number.
std::optional<std::string> ReadHttp(std::string_view answer, int& code);

struct Service {
    std::string type;
    Url control;
};
/// The service that opens ports in a router's own description. Only on the router itself.
std::optional<Service> FindService(std::string_view xml, const Url& from);

std::string SoapPost(const Service& service, std::string_view action, std::string_view arguments);
std::string AddArguments(uint32_t own, uint16_t inside, uint16_t outside, uint32_t seconds);
std::string DeleteArguments(uint16_t outside);
/// What stands between <tag> and </tag>, whatever comes before the name's colon.
std::optional<std::string> Tag(std::string_view xml, std::string_view tag);

} // namespace UprisingVr::Rooms::Words

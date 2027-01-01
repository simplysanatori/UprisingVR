// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <charconv>
#include <vector>
#include "uprising_vr/rooms/room_code.h"

namespace UprisingVr::Rooms {

namespace {

// No I, L, O and U: they look like 1 and 0, or make words.
constexpr std::string_view kLetters = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

int Value(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c;
    const auto at = kLetters.find(c);
    return at == std::string_view::npos ? -1 : static_cast<int>(at);
}

/// Times x in the field of 32 elements (x^5 + x^2 + 1), where each letter is one of them.
int TimesX(int a) {
    a <<= 1;
    return a & 32 ? a ^ 37 : a;
}

/// The check letter: the sum of a_i x^(i * step). One changed letter always changes it, and two
/// swapped neighbours do too.
int Check(const std::vector<int>& values, int step) {
    int sum = 0;
    for (const int v : values) { // Horner, the first letter has the highest power
        for (int i = 0; i < step; ++i) {
            sum = TimesX(sum);
        }
        sum ^= v;
    }
    for (int i = 0; i < step; ++i) { // so that a swap with the check letter shows as well
        sum = TimesX(sum);
    }
    return sum;
}

} // namespace

std::string MakeCode(const Endpoint& room) {
    const bool usual = room.port == kRoomPort;
    uint64_t bits = usual ? room.address : (uint64_t{room.address} << 16) | room.port;
    std::vector<int> values(usual ? 7 : 10);
    for (auto v = values.rbegin(); v != values.rend(); ++v, bits >>= 5) {
        *v = static_cast<int>(bits & 31);
    }
    const std::array checks{Check(values, 1), Check(values, 2)};
    values.push_back(checks[0]);
    if (!usual) {
        values.push_back(checks[1]);
    }
    std::string text;
    for (std::size_t i = 0; i < values.size(); ++i) {
        text += (i && i % 4 == 0 ? "-" : "") + std::string{kLetters[values[i]]};
    }
    return text;
}

std::optional<Endpoint> ReadCode(std::string_view text) {
    std::vector<int> values;
    for (const char c : text) {
        if (c == '-' || c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            continue;
        }
        const int v = Value(c);
        if (v < 0 || values.size() == 12) {
            return std::nullopt;
        }
        values.push_back(v);
    }
    const bool usual = values.size() == 8;
    if (!usual && values.size() != 12) {
        return std::nullopt;
    }
    const std::vector<int> data(values.begin(), values.begin() + (usual ? 7 : 10));
    if (Check(data, 1) != values[data.size()] || (!usual && Check(data, 2) != values.back())) {
        return std::nullopt;
    }
    uint64_t bits = 0;
    for (const int v : data) {
        bits = (bits << 5) | static_cast<uint64_t>(v);
    }
    if (bits >> (usual ? 32 : 48)) {
        return std::nullopt;
    }
    const Endpoint room =
        usual ? Endpoint{static_cast<uint32_t>(bits), kRoomPort}
              : Endpoint{static_cast<uint32_t>(bits >> 16), static_cast<uint16_t>(bits & 0xFFFF)};
    // An address nobody could be at, or the long form of a short code.
    if (room.address == 0 || room.address >> 28 >= 14 || room.port == 0 ||
        (!usual && room.port == kRoomPort)) {
        return std::nullopt;
    }
    return room;
}

bool LooksLikeCode(std::string_view text) {
    return !text.empty() && std::ranges::none_of(text, [](char c) { return c == '.' || c == ':'; });
}

std::string AddressText(uint32_t address) {
    std::string text;
    for (int shift = 24; shift >= 0; shift -= 8) {
        text += std::to_string((address >> shift) & 255) + (shift ? "." : "");
    }
    return text;
}

std::optional<uint32_t> ReadAddress(std::string_view text) {
    uint32_t address = 0;
    for (int part = 0; part < 4; ++part) {
        uint32_t v = 0;
        const char* const end = text.data() + text.size();
        const auto [next, error] = std::from_chars(text.data(), end, v);
        if (error != std::errc{} || v > 255 || next - text.data() > 3) {
            return std::nullopt;
        }
        address = (address << 8) | v;
        text.remove_prefix(static_cast<std::size_t>(next - text.data()));
        if (part < 3) {
            if (text.empty() || text.front() != '.') {
                return std::nullopt;
            }
            text.remove_prefix(1);
        }
    }
    return text.empty() ? std::optional{address} : std::nullopt;
}

bool IsShared(uint32_t address) {
    const auto in = [address](uint32_t net, int bits) {
        return (address ^ net) >> (32 - bits) == 0;
    };
    return in(0x00000000, 8) || in(0x0A000000, 8) || in(0x64400000, 10) || in(0x7F000000, 8) ||
           in(0xA9FE0000, 16) || in(0xAC100000, 12) || in(0xC0000000, 24) || in(0xC0A80000, 16) ||
           address >> 28 >= 14;
}

} // namespace UprisingVr::Rooms

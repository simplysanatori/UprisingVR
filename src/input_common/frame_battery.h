// Copyright 2026 AzaharVR
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

// AzaharVR: the headset's battery as the game's sign shows it.
namespace InputCommon::Battery {

struct State {
    int percent = 100;
    bool plugged = false; ///< power comes in: also when full, or when the game takes more than that
};

/// The kernel's own files, /sys/class/power_supply. No battery there (a PC): nothing.
inline std::optional<State> Read(const std::filesystem::path& dir = "/sys/class/power_supply") {
    const auto word = [](const std::filesystem::path& file) {
        std::string line;
        std::ifstream in(file);
        std::getline(in, line);
        return line;
    };
    std::error_code ec;
    std::optional<State> state;
    bool plugged = false;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& supply = it->path();
        if (word(supply / "scope") == "Device") {
            continue; // a controller's or a mouse's
        }
        if (word(supply / "type") != "Battery") {
            const std::string online = word(supply / "online");
            plugged |= !online.empty() && online != "0";
            continue;
        }
        const std::string capacity = word(supply / "capacity");
        if (state || capacity.empty() || word(supply / "present") == "0" ||
            !std::all_of(capacity.begin(), capacity.end(),
                         [](char c) { return c >= '0' && c <= '9'; }) ||
            capacity.size() > 3) {
            continue;
        }
        const std::string status = word(supply / "status");
        state = State{std::min(std::stoi(capacity), 100), false};
        plugged |= status == "Charging" || status == "Full" || status == "Not charging";
    }
    if (state) {
        state->plugged = plugged;
    }
    return state;
}

/// PTM::ChargeLevels as the 3DS has them: 1 up to 5 %, 2 to 10, 3 to 30, 4 to 60, 5 above. The even
/// steps of UpdateSharedPage are red in Kid Icarus from half empty on.
constexpr int Level(int percent) {
    return percent > 60 ? 5 : percent > 30 ? 4 : percent > 10 ? 3 : percent > 5 ? 2 : 1;
}

} // namespace InputCommon::Battery

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The settings that have a value for each way to play. Settings::values holds those of the way in
// force, so everything that reads or changes a setting goes on as it did; the others' are kept
// here and in a file of their own. A row in the table below is all a setting needs for that.

#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "common/frame_way.h"

namespace UprisingVr::Ways {

using Common::FrameWay::Way;

inline constexpr std::array<Way, 3> kWays{Way::AngelsAim, Way::BigScreen, Way::Window};
std::string_view Name(Way way);      ///< in the file and the log
Way FromName(std::string_view name); ///< None: not one

/// One way's: the setting's key, its value as text.
using Values = std::map<std::string, std::string, std::less<>>;

/// The values Settings::values has now, of the settings in the table.
Values Current();
/// Into Settings::values; a key not in the table, or a value it can't take, is left out. Returns
/// how many changed.
int Apply(const Values& values);
/// What a way starts with, before the player changed anything in it (Angel's Aim's: the presets').
Values Defaults(Way way);

struct Store {
    Way last = Way::None; ///< whose values Settings::values had when this was written
    std::map<Way, Values> ways;

    bool operator==(const Store&) const = default;
};
std::string Write(const Store& store);
/// Lines it doesn't know are left out. Nothing for a file with no way in it.
std::optional<Store> Read(std::string_view text);

} // namespace UprisingVr::Ways

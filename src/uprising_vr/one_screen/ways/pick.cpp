// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <fmt/format.h>
#include "citra_qt/configuration/config.h"
#include "common/settings.h"
#include "uprising_vr/one_screen/ways/pick.h"

namespace UprisingVr::Ways {

bool SetPick(Way way) {
    if (way != Way::AngelsAim && way != Way::BigScreen) {
        return false;
    }
    auto& mode = Settings::values.vr_immersive_mode;
    const uint32_t value = way == Way::AngelsAim ? 4 : 0;
    if (!mode.UsingGlobal() && mode.GetValue() == value) {
        return false;
    }
    // The game's own, Off too: a start gives Angel's Aim to a game without one.
    mode.SetGlobal(false);
    mode.SetValue(value);
    return true;
}

void SavePick(uint64_t title) {
    // As a row of the menu is saved. The rest of the file is read first, what the menu sets stays.
    QtConfig(fmt::format("{:016X}", title), QtConfig::ConfigType::PerGameConfig,
             QtConfig::Reads::WhileRunning)
        .Save();
}

} // namespace UprisingVr::Ways

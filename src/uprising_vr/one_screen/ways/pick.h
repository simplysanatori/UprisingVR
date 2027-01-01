// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The way VR has, kept for the next time it shows. It is Immersive Mode in the game's own file and
// nowhere else: a start reads it there, before it decides which mods to load.

#pragma once

#include <cstdint>
#include "uprising_vr/one_screen/ways/ways.h"

namespace UprisingVr::Ways {

/// Angel's Aim or the big screen from now on. False: it was already, as read or picked before.
bool SetPick(Way way);
/// Saved at once, however the game ends. While the game `title` runs, GUI thread.
void SavePick(uint64_t title);

} // namespace UprisingVr::Ways

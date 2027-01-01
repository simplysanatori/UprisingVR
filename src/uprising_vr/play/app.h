// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// play/values.h in the running app: at the game's VBlanks, in a battle on Big Screen or in the
// window. Away from there the game's own code and values are back.

#pragma once

namespace UprisingVr::Play {

void Install();   ///< before the frontend starts, after Aim::Install
void Uninstall(); ///< after it ended, before Aim::Uninstall

} // namespace UprisingVr::Play

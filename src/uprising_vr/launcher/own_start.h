// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What steam-frame/uprising/uprising-vr.sh does before the program on a PC, for the Windows
// program, which is started directly.

#pragma once

#include <string>

namespace UprisingVr {

/// The settings of a first start: Custom Textures on, so a texture pack shows without a visit to
/// the settings, and loaded while the game runs. A file that's there is never touched.
void WriteFirstSettings(const std::string& user);

/// "vr" or "flat", the way the app was used last: the file `mode` in `data`, which the app writes
/// (citra_qt/frame_mode.h). VR the first time, and once after a start in a window that didn't quit
/// cleanly (the file `flat-running`, which goes).
std::string LastMode(const std::string& data);

} // namespace UprisingVr

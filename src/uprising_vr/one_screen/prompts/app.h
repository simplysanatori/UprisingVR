// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Button Pictures in the running program (prompts.h).

#pragma once

#include <atomic>

namespace UprisingVr::Prompts {

inline std::atomic<bool> g_wanted{false}; ///< the row's, of the way that is now

/// Emulation thread, at each VBlank while a game runs.
void AtVBlank();
void Uninstall();

} // namespace UprisingVr::Prompts

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game's own reticle for the menu's Reticle Size, read from the player's running game and kept
// in memory only: a sheet of quarters, 64x64 IA4, which the game has loaded from a few seconds
// after its start on, in its menus too (looked at in the European game and USA Rev 1).

#pragma once

#include <memory>
#include <span>
#include "frame_xr/menu/tab_menu.h"

namespace UprisingVr::Menu {

using Reticle = std::shared_ptr<const FrameXr::Menu::AutosavePicture>;

inline constexpr std::size_t kSheetBytes = 64 * 64;
/// The reticle in its battle red out of the sheet's bytes; null when they aren't it.
Reticle ReticleFrom(std::span<const uint8_t> sheet);

/// The last good one, any thread; null until there was one.
Reticle GameReticle();
/// Emulation thread, at each VBlank: looks for it now and then until it's there.
void LookForReticle();

} // namespace UprisingVr::Menu

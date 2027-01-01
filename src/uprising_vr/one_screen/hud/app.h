// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// One screen in a battle, wired into the shared code: battle_plan.h's places to the renderer, a
// click on the powers back to the bottom screen.

#pragma once

#include <cstdint>
#include <vector>
#include "common/frame_way.h"
#include "video_core/kiu_hud2.h"

namespace UprisingVr::Hud {

/// Whether this way draws the bottom screen's parts in the picture now: not in Angel's Aim, not
/// with Both Screens, and not where they can't be drawn (OpenGL, the window's 3D outputs, its
/// screens swapped).
bool OneScreenNow(Common::FrameWay::Way way);

/// Emulation thread: whom the game looked for behind its HUD (dim.h), `seconds` after the last.
void FadeFor(const std::vector<VideoCore::KiuHud2::Box>& fighters, float seconds);

/// Emulation thread, each time the game reads its touch screen in a battle (power_tap.h).
void OnTouch(float& x, float& y, bool& pressed);
/// Emulation thread, right before that, in and out of a battle: Select opens Players in the
/// practice arena before a match and leaves the Practice Range and Try It!, which have no button
/// for it in the game.
void OnButtons(uint32_t& buttons);
/// Its tap, while one is on: the touch is that then, also on a page.
bool SelectTaps(float& x, float& y, bool& pressed);
/// Any thread: a click on a power isn't over for the game yet.
bool Tapping();

void Install();
void Uninstall();

} // namespace UprisingVr::Hud

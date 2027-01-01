// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The ways to play in the running app: ways.h and shape/ put into the places the shared code asks
// (common/frame_way.h, video_core/kiu_hud.h, core/frontend/framebuffer_layout.h).

#pragma once

namespace UprisingVr::Ways {

void Install();   ///< before the frontend starts
void Uninstall(); ///< after it ended
/// GUI thread: a setting of the picture's changed. The game may be paused with the menu open.
void Changed();
/// Any thread, for a slider: the same a moment after its last change, for as many pictures as it
/// takes to show.
void ShowChange();

} // namespace UprisingVr::Ways

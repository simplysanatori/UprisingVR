// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Show Stats in the window: the numbers of the menu's Stats page on a small card over the game. The
// headset has its own (frame_xr/vis).

#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "frame_xr/menu/md3.h"
#include "video_core/window_overlay.h"

namespace UprisingVr::Window {

using StatGroups = std::vector<std::vector<std::pair<std::string, std::string>>>;

/// What the window can say: without the headset's own rows.
StatGroups ForWindow(StatGroups groups);

/// Null with nothing to say. A row without a value ("-") is left out.
std::shared_ptr<const VideoCore::OverlayPicture> DrawStatsCard(FrameXr::Menu::Kit& kit,
                                                               float px_per_dp,
                                                               const StatGroups& groups);

} // namespace UprisingVr::Window

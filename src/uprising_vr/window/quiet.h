// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What the window on the desktop shows while the headset has the game: our paper, the name and one
// line. It is one picture: the renderer presents the window about once a second in VR, and lays it
// over that. One eye's picture would cost a copy and a present for every frame.

#pragma once

#include <memory>
#include "video_core/window_overlay.h"

namespace UprisingVr::Window {

/// As large as the window, `px_per_dp` a dp. Any thread.
std::shared_ptr<const VideoCore::OverlayPicture> DrawQuiet(int width, int height, float px_per_dp);

} // namespace UprisingVr::Window

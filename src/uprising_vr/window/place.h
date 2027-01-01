// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where the menu is in the window: as high as the window or as wide, whichever is smaller, in the
// middle at the bottom. The black strip goes on to both of the window's edges.

#pragma once

#include "video_core/window_overlay.h"

namespace UprisingVr::Window {

struct Place {
    float px_per_dp = 1.0f;
    VideoCore::OverlayBox page;  ///< its picture's pixels, one to one
    VideoCore::OverlayBox veil;  ///< over the game, all but the strip
    VideoCore::OverlayBox strip; ///< the page's black strip, as wide as the window
};

/// In a window that many pixels large. `strip_dp`: Menu::Look's strip_h.
Place PlaceFor(int width, int height, float strip_dp);

/// A message's box for a picture that large: beside the game's screens at the top right where the
/// window has room there, else over the top one between the health bar and the score, where the game
/// and the battle's plan (one_screen/hud) have nothing. `bottom`: empty while it isn't shown.
VideoCore::OverlayBox CornerFor(int width, int height, const VideoCore::OverlayBox& top,
                                const VideoCore::OverlayBox& bottom, int picture_w,
                                int picture_h);

/// The stats' box: beside the large screen, in its middle's height, where the window has room there,
/// else over its right edge, under the score and the hearts, or over its left one. Not on the
/// small screen.
VideoCore::OverlayBox StatsFor(int width, int height, const VideoCore::OverlayBox& top,
                               const VideoCore::OverlayBox& bottom, int picture_w, int picture_h);

} // namespace UprisingVr::Window

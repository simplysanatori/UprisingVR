// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The short messages over the game in the window: a black pill in the look's font. What there is to
// wait for is a smaller one, with a ring that fills. The headset has its own (frame_xr/hud.h).

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "frame_xr/menu/md3.h"
#include "video_core/window_overlay.h"

namespace UprisingVr::Window {

struct Message {
    std::string text;       ///< empty: none
    float progress = -1.0f; ///< 0 to 1, the ring; under 0: no ring
    bool operator==(const Message&) const = default;
};

/// What shows, `right` last, beside each other: they are in the battle's top row (place.h). Null with
/// neither.
std::shared_ptr<const VideoCore::OverlayPicture> DrawMessages(FrameXr::Menu::Kit& kit,
                                                              float px_per_dp, const Message& left,
                                                              const Message& right);

/// A message over the menu: all of its black strip, that many pixels, so it takes the place of the
/// row's help and doesn't lie on it.
std::shared_ptr<const VideoCore::OverlayPicture> DrawInStrip(FrameXr::Menu::Kit& kit,
                                                             float px_per_dp, int width, int height,
                                                             const std::string& text);

/// The shaders' badge: "Preparing Shaders 12 / 40" is "Shaders 30%" here.
Message BadgeOf(const std::string& text, float progress);

} // namespace UprisingVr::Window

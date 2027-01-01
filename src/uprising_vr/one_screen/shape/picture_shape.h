// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The shape of the picture in the window and on the big screen: a battle has the window's or the
// Aspect Ratio row's, 4:3 to 32:9; a menu or a film has the game's own. Pure (tests/shape.cpp).

#pragma once

#include <cstdint>
#include "common/frame_way.h"
#include "core/frontend/framebuffer_layout.h"

namespace UprisingVr::Shape {

inline constexpr float kGame = 5.0f / 3.0f;
inline constexpr float kWidest = 32.0f / 9.0f;
inline constexpr float kTallest = 4.0f / 3.0f; ///< as wide as the game's, more above and below

/// A battle's shape in a window of this size. Past the two it is the last one, with bars. As good
/// as the game's (a pixel or two off): the game's own.
float ForWindow(uint32_t width, uint32_t height);

/// For the Aspect Ratio row (Settings vr_top_aspect) on the big screen. Automatic is 16:9.
inline constexpr uint32_t kRowAutomatic = 6, kRowUltrawide32x9 = 7;
float ForRow(uint32_t row);

/// How far apart the game puts the far end's two pictures with the 3D slider at its full, of the
/// picture's height: the most of what I measured of the kind (notes/ONE-SCREEN.md, 3D). The same
/// in every shape and Field of View. A film has it in its file, at any slider.
inline constexpr float kFarBattle = 0.153f, kFarHub = 0.097f, kFarMenu = 0.063f;
float FarApart(const Common::FrameWay::Picture& on_view);

/// The bottom screen in a battle: in the corner, this much of the window's height.
inline constexpr float kCornerHeight = 0.3f, kCornerGap = 0.015f;
/// The game's subtitles, of its own picture: how far from the middle they reach, and their top.
/// The bottom screen goes above them where it would cover their end.
inline constexpr float kWordsAside = 0.45f, kWordsTop = 0.8f;

/// A battle's layout: the picture as large as fits, the bottom screen small in the right bottom
/// corner, above the subtitles in a narrow window (`swap`: the two change places). Until the one
/// screen has the bottom screen's parts.
Layout::FramebufferLayout Battle(uint32_t width, uint32_t height, float shape, bool swap);

} // namespace UprisingVr::Shape

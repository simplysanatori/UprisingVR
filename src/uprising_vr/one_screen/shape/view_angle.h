// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How much of the world the battle's camera shows up and down: the Field of View row, and a
// picture less wide than the game's own, which shows as much across and more above and below. The
// game sets its camera's angle each frame, zooms with it, so what it asks for is made wider where
// it sets it: in the camera's angle setter, for the scene's camera alone. Its cull planes are built
// from the same angle. (4:3 with more above and below, and the row's range: UprisingHack, MIT;
// fearkov, Patrick Mill.) Pure (tests/shape.cpp); the memory is ways/app.cpp's.

#pragma once

#include <atomic>
#include "uprising_vr/game_patch.h"

namespace UprisingVr::Shape {

/// The Field of View row, percent: of the picture's height at the game's own.
inline constexpr uint32_t kViewLeast = 80, kViewMost = 150, kViewGame = 100;
inline std::atomic<uint32_t> g_view{kViewGame}; ///< the way's that is now (ways/way_values.cpp)

/// What the game's angle is times for a view `field` (1: the game's) times as high, in a picture
/// `wide` times as wide as the game's own. Exact at the game's usual angle, 45 degrees, and within
/// 2 % of the picture in its zooms.
float AngleTimes(float field, float wide);

/// The words, and the one with the number: AngleTimes, as a float.
GamePatch::Code AngleCode(bool usa);
inline constexpr uint32_t kAngleNumber = GamePatch::kViewWords;

} // namespace UprisingVr::Shape

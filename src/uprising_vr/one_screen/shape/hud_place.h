// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where the battle's 2D goes in a picture wider than the game's own. The game draws it for 400 x
// 240, and that is stretched where it is shown: each draw is squeezed by as much, so it comes out
// as the game made it, towards the edge it sits at or its own middle. The edge rule (12 % of the
// width, 300 and 390 px for what is spread over the picture or covers it) is UprisingHack's (MIT).
// Pure (tests/shape.cpp); called by the renderer for each 2D draw (video_core/kiu_hud.h g_wide).

#pragma once

#include <atomic>
#include <cstddef>
#include "uprising_vr/one_screen/hud/places.h"
#include "video_core/kiu_hud.h"

namespace UprisingVr::Shape {

enum class Side : uint8_t { Left, Middle, Right };

/// A piece's, by its bounds: across to the right and up, -1 to 1 over the picture.
Side SideOf(float left, float right, float low, float high);

/// A piece of the game's lay along the picture's foot (the training's counters): set at each draw,
/// the reader clears it. What else goes there keeps clear of them (hud/battle_plan.h).
inline std::atomic<bool> g_foot{false};

/// The battle's camera now: half its picture up and across, one away from it. 0: the reticle stays
/// as the game draws it. The ring faces the camera, and a flat picture draws it out by what it is
/// off the middle, more the more of the world is in it.
struct Camera {
    std::atomic<float> up{0.0f}, across{0.0f};
};
inline Camera g_camera;

/// The health bar, the score and the subtitles where the player has them (hud/places.h), of the
/// whole picture; each with all of its draws. The emulation thread's, as the draws are.
struct Moved {
    Hud::Move bar{}, score{}, words{};
    bool Any() const {
        return bar.Any() || score.Any() || words.Any();
    }
};
inline Moved g_moved;

/// VideoCore::KiuHud::WidePlace.
bool PlaceWide(VideoCore::KiuHud::Vertex* v, std::size_t n, VideoCore::KiuHud::As as, float factor);

} // namespace UprisingVr::Shape

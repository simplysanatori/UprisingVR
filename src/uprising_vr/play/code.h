// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The changes to the game's code behind play/values.h. Each place is one instruction that both
// games have, found in the game itself. Pure (tests/play.cpp); app.cpp has the game's memory.

#pragma once

#include <cstdint>
#include "uprising_vr/game_patch.h"

namespace UprisingVr::Play {

/// The numbers the words read, floats, written before the words are put in.
inline constexpr uint32_t kNumbers = GamePatch::kPitWords;
inline constexpr uint32_t kDistanceTimes = kNumbers; ///< 1: the game's
inline constexpr uint32_t kMorePitch = kNumbers + 4; ///< radians, 0: the game's

/// The land camera's distance from Pit. The game works out the one it wants (34, further in a dash
/// or where a place asks for it), eases into it and draws the camera in by a share of it where a
/// wall is behind: what it wants is made more before all that, so the rest stays as it is.
GamePatch::Code DistanceCode(bool usa);
/// How far the land camera looks up and down: the game takes 12 and 15 degrees and what the ground
/// slopes, and never more than 80. Ours is on top of that, before the 80.
GamePatch::Code PitchCode(bool usa);

/// No dash by a flick of the Circle Pad: the game finds one on every pad but the player's own. A
/// dash that is asked for otherwise (kiu_dodge.h) comes in after it.
GamePatch::Code NoFlickCode(bool usa);
/// No dodge in the air by turning the stick round quickly.
GamePatch::Code NoReversalCode(bool usa);
/// The dodge button in all of the flight, not in its usual state only: the hook (kiu_hooks.h,
/// Group::Dodge) asks where that one state reads what the stick's reversal left it. After a hit Pit
/// flies in another state, which the reversal dodges from as well. This asks where the game itself
/// does, with its own conditions before it.
GamePatch::Code AnyDodgeCode(bool usa);

} // namespace UprisingVr::Play

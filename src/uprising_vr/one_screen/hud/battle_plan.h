// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// One screen in a battle: where the bottom screen's parts go in the top screen's picture. Sizes
// and places start from UprisingHack's (MIT): the powers and the special attack under the health
// bar at 0.75, the hearts under the score, the pop-up and a boss's card in the top middle, the
// illustration at the right, the portraits in the lower corners. What is this app's own: nothing
// is ever over the health bar, the score, the words or the training's counters, in any shape.
// Power Menu can have the powers elsewhere; the other parts are where they are without them then,
// and what is in their way gives way (make_room.h).
//
// Pure (tests/hud.cpp). The drawing is video_core's (kiu_hud2.h KiuOneScreen).

#pragma once

#include <optional>
#include <utility>
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "video_core/kiu_hud2.h"

namespace UprisingVr::Hud {

using VideoCore::KiuHud2::Boss;
using VideoCore::KiuOneScreen::Box;
using VideoCore::KiuOneScreen::In;
using VideoCore::KiuOneScreen::Part;
using VideoCore::KiuOneScreen::Plan;

/// What the player set, and what else of the game's is on the picture.
struct Look {
    float size = 1.0f;          ///< HUD Size; a part grows only as far as there is room
    float opacity = 1.0f;       ///< HUD Opacity
    float portraits = 1.0f;     ///< the portraits' and the illustration's opacity; 0: none
    float portrait_size = 1.0f; ///< 1: as large as there is room for
    PowerMenu powers = PowerMenu::HealthBar;
    float across = 0.0f, height = 0.0f; ///< of the picture's width and height, right and up
    float powers_opacity = 1.0f;        ///< of `opacity`: the list and the special attack
    bool special = true;                ///< the special attack shown at all
    bool match = true;                  ///< a match's clock and players
    bool foot = false; ///< something of the game's along the foot (the training's counters)
    Places places{};   ///< where the player has the parts
};

inline constexpr float kRulesFoot = 44.0f; ///< of the practice arena's band along the top
inline constexpr float kFootHigh = 50.0f;  ///< the training's counters

Plan PlanFor(const In& in, const Look& look);

/// A press at x, y of the picture (0 to 400 * wide, 0 to 240): the bottom screen's pixel it is
/// on, where a part there takes one: a power of the list, the special attack, the film's Quit, the
/// practice arena's Players and Options, the arrow out of a practice (`on`: which part).
std::optional<std::pair<float, float>> TouchAt(const Plan& plan, float x, float y,
                                               Part* on = nullptr);

} // namespace UprisingVr::Hud

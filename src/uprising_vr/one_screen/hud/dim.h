// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The bottom screen's parts in the top screen's picture fade while Pit or the reticle is behind
// them, as the game fades its own health bar and score: with the boxes it looks for the two in
// (USA 0xA321A0; the second is where the reticle is, seen), by the same speed. Where the boxes are
// and the numbers are UprisingHack's (MIT, am/top_dim.rs; fearkov, Patrick Mill).
//
// Pure (tests/hud.cpp); the memory is ways/app.cpp's, the plan's opacity app.cpp's.

#pragma once

#include <array>
#include <optional>
#include <vector>
#include "uprising_vr/game_patch.h"
#include "uprising_vr/one_screen/hud/battle_plan.h"

namespace UprisingVr::Hud {

/// Copies the boxes out as the game goes through its own HUD with them. The words between
/// refresh/'s and the cheats' have the second one and how many there are.
GamePatch::Code BoxesCode(bool usa);

/// What the game looked for, in the picture it squeezes into 400 x 240: none to two.
using Fighters = std::vector<Box>;
/// Those of the game's last look, once; nothing: it hasn't looked since.
std::optional<Fighters> TakeFighters(GamePatch::Words& words);

/// The game fades its health bar and its score by two boxes of their own (332, 0, 68 x 40 and 10,
/// 6, 123 x 24 of its 400 x 240, seen in EUR in the air, on land and with a boss): where the player
/// has the two moved, the boxes are looked at that much further.
GamePatch::Code FadePlacesCode(bool usa);
void WriteFadePlaces(GamePatch::Words& words, const Move& bar, const Move& score);

class Dim {
public:
    /// The game looked, `seconds` after the time before. The picture is `wide` times as wide as
    /// the game's own.
    void Step(const Fighters& fighters, float wide, float seconds);
    /// Where the parts are now; each that is there fades by its own level.
    void Apply(Plan& plan);

private:
    struct Part {
        Box at{}; ///< empty: not drawn, the next one starts whole
        float level = 1.0f;
    };
    std::array<Part, VideoCore::KiuOneScreen::kParts> parts_{};
};

} // namespace UprisingVr::Hud

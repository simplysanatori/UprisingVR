// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where the player has each part of the battle's HUD: so far from its usual place. In a picture
// (Big Screen, the window) in percent of it, in Angel's Aim in degrees. Power Menu's two are in
// shown_parts.h.
//
// The game's own three (the health bar, the score, the subtitles) go by the settings alone, never
// by what else is there at the moment: nothing of the game's jumps when an item is picked up.
//
// Pure (tests/places.cpp).

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include "uprising_vr/one_screen/hud/make_room.h"

namespace UprisingVr::Hud {

enum class Placed : uint8_t {
    HealthBar,
    Score,
    Portraits,
    Subtitles,
    Hearts, ///< from here on in Angel's Aim too, and the subtitles' Left/Right
    Held,
    Effects ///< Active Powers
};
inline constexpr std::size_t kPlaced = 7;
inline constexpr int32_t kPlaceMost = 100, kPlaceMostDeg = 40;

struct PlaceSet {
    std::atomic<int32_t> across{0}, height{0}; ///< to the right, up
};
inline std::array<PlaceSet, kPlaced> g_places{}; ///< the way's that is now
inline PlaceSet& PlaceOf(Placed part) {
    return g_places[static_cast<std::size_t>(part)];
}

/// Shares of the picture: to the right, up.
struct Move {
    float across = 0.0f, up = 0.0f;
    bool Any() const {
        return across != 0.0f || up != 0.0f;
    }
};
struct Places {
    std::array<Move, kPlaced> of{};
    const Move& operator[](Placed part) const {
        return of[static_cast<std::size_t>(part)];
    }
    Move& operator[](Placed part) {
        return of[static_cast<std::size_t>(part)];
    }
    bool Any() const;
};
Places PlacesNow();

// The game's own on the top screen, in its pixels, from the edge each keeps to (measured on
// pictures of both builds).
inline constexpr float kBarWide = 146.0f, kScoreWide = 82.0f;    ///< health bar, score
inline constexpr float kRowFoot = 34.0f;                         ///< of both
inline constexpr float kWordsHigh = 50.0f, kWordsAside = 180.0f; ///< two lines, about the middle

/// The game's three where they are, in a picture `wide` x `high` pixels, both at least the game's.
/// One that is moved stays in the picture. Another in its place gives way, the unmoved one first.
/// Moves only, all as large as they are.
struct GameParts {
    Box bar, score, words;
    Move bar_moved, score_moved, words_moved; ///< in all; not moved: 0
};
GameParts GamePartsFor(const Places& places, float wide, float high);

/// The spot in the picture's middle that a part which gives way keeps clear of.
Taken Reticle(float wide, float high);

} // namespace UprisingVr::Hud

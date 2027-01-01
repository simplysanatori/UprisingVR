// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where the reticle goes and how far the land camera turns, from what the mouse, the stick and the
// gyro did since the last step. Pure (tests/aim.cpp); app.cpp runs it at the game's VBlanks.
//
// A pointer is a place in the picture and needs no correction for the picture's shape. The stick
// and the gyro are speeds, degrees a second: in the air the reticle's own pixels are 400 over a
// view that is wider in a wide picture, so sideways they move it less of them. The land camera
// takes angles, which are the same in any shape.
//
// The stick's speeds and curve, the slower up and down on land, the pixels a degree and the gyro's
// rest are UprisingHack's numbers and method (MIT; fearkov, Patrick Mill).

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include "uprising_vr/one_screen/aim/values.h"

namespace UprisingVr::Aim {

struct Vec2 {
    float x = 0.0f, y = 0.0f;
    bool operator==(const Vec2&) const = default;
};

enum class Where : uint8_t { Nowhere, Air, Land };

inline constexpr float kStickAir = 120.0f, kStickLand = 225.0f; ///< degrees a second, full lean
inline constexpr float kLandPitch = 2.0f / 3.0f;
/// The hub's dead zone, already taken out of a stick it hands on (frame_xr/input/gamepads.h).
inline constexpr float kHubDeadZone = 0.15f;
/// The middle on land, where the game itself has the reticle at rest: just above Pit.
inline constexpr float kLandMiddleY = 104.0f / 240.0f;
/// Degrees the land camera turns for one pixel of the mouse at speed 1.
inline constexpr float kDegreesPerCount = 0.1f;
/// At the picture's very edge at Turn Speed 1.0x, degrees a second (kiu_turn.h's smooth rate).
inline constexpr float kEdgeTurn = 90.0f;

/// A stick as the hub gives it (its dead zone out, y up) with ours: its lean squared, right and
/// down positive.
Vec2 StickCurve(Vec2 hub, float dead_zone);

/// The gyro's reading with its rest taken out: a controller that reads the same for a while rests.
class GyroRest {
public:
    using Reading = std::array<float, 3>; ///< degrees a second
    Reading Update(const Reading& reading, float dt);
    void Calibrate(); ///< the next second's middle is the rest
    void Reset() {
        *this = {};
    }
    const Reading& rest() const {
        return rest_;
    }
    bool calibrating() const {
        return calibrating_;
    }

private:
    Reading rest_{}, first_{}, sum_{};
    float seconds_ = 0.0f;
    int count_ = 0;
    bool calibrating_ = false;
};

struct Step {
    float dt = 0.0f; ///< seconds of the game's time
    Where where = Where::Nowhere;
    float half_width = 0.69f;    ///< the tangent of half the game's own view, across
    float wide = 1.0f;           ///< the picture's shape over the game's own
    Vec2 reticle{0.5f, 0.5f};    ///< where the game has it, shares of the picture
    std::optional<Vec2> pointer; ///< the mouse, when it moved: shares of the picture
    bool free_reticle = true;    ///< Values::land_mouse counts: the mouse aims (the window)
    Vec2 look;                   ///< the captured mouse's pixels, right and down
    Vec2 stick;                  ///< as the hub gives it
    Vec2 gyro;                   ///< degrees a second, right and down, the rest out
    bool gyro_held = false;      ///< its button (Values::gyro_button) is down
    /// Degrees up or down the camera was asked for and didn't turn: it is at the game's own limit.
    float refused = 0.0f;
    /// On land the reticle goes to the middle even when nothing turns (the window; on the big
    /// screen it stays where a beam left it until the stick or the gyro is used).
    bool to_middle = true;
    /// The free reticle's turn: the edge's width (a share of the picture) and the turn speeds.
    float edge = 0.1f, edge_speed = 1.0f, edge_speed_up = 0.4f;
};
struct Out {
    bool aims = false;
    Vec2 at{0.5f, 0.5f}; ///< the reticle, shares of the picture
    Vec2 turn;           ///< the land camera, degrees, right and down
};

class Aimer {
public:
    Out Update(const Step& step, const Values& values);
    void Reset() {
        where_ = Where::Nowhere;
    }

private:
    Where where_ = Where::Nowhere;
    Vec2 at_{0.5f, 0.5f};
    float past_ = 0.0f; ///< the reticle's way from the middle at the camera's limit, degrees
};

/// Whether this part may write to the game at all.
struct Gate {
    bool known_build = false;   ///< the game's code is one that is mapped
    bool mod_in_memory = false; ///< a C-Stick mod aims and turns itself
    bool way_aims = false;      ///< the way to play says so (ways/)
    bool direct_aim = false;    ///< Gyro Aim is Direct Aim
};
constexpr bool MayAim(const Gate& gate) {
    return gate.known_build && !gate.mod_in_memory && gate.way_aims && gate.direct_aim;
}

} // namespace UprisingVr::Aim

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The window's keyboard and mouse as the 3DS's buttons, and when the mouse is the game's. Pure
// (tests/aim.cpp); window.cpp feeds it Qt's events.
//
// The keys and the mouse's buttons go through Edit Controls' mappings ("keyboard" and "mouse",
// frame_xr/input/devices.h). One nobody changed has this app's own defaults instead of Azahar's.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include "frame_xr/input/gamepads.h"
#include "uprising_vr/one_screen/aim/aimer.h"

namespace UprisingVr::Aim {

using FrameXr::Input::GamepadMapping;
using KeysHeld = std::array<bool, FrameXr::Input::kNumKeys>;
using MouseHeld = std::array<bool, FrameXr::Input::kNumMouseInputs>;

GamepadMapping DefaultKeys();
GamepadMapping DefaultMouse();
/// Ours for one that is still Azahar's default.
GamepadMapping KeysFrom(const GamepadMapping& saved);
GamepadMapping MouseFrom(const GamepadMapping& saved);

/// What the held keys and mouse buttons press.
struct Pressed {
    uint32_t buttons = 0; ///< the 3DS pad's bits (hid.h PadState)
    Vec2 circle;          ///< the Circle Pad, right and up positive
    /// The stylus held still in the middle of the bottom screen while the mouse is the game's: the
    /// game draws its reticle then and leaves the land camera's pitch where it was turned to
    /// (UprisingHack's way, MIT; fearkov, Patrick Mill). A real touch goes before it.
    bool stylus = false;
    bool operator==(const Pressed&) const = default;
};
/// What the wheel is for: in a menu it goes through the list, whatever it is in a battle.
enum class List { None, Down, Across };
/// `battle`: Esc is Start there (the pause) and B in a menu, unless the player gave it something.
Pressed Press(const KeysHeld& keys, const GamepadMapping& key_map, const MouseHeld& mouse,
              const GamepadMapping& mouse_map, bool battle, List list = List::None);
/// What the game was last told.
class Told {
public:
    /// It has to be told this. `game`: what is told; another one than before (a state was loaded,
    /// the game started again) has heard nothing yet.
    bool Due(const Pressed& pressed, const std::shared_ptr<const void>& game) {
        if (game_.lock() != game) {
            game_ = game;
            pressed_ = {};
        }
        if (pressed == pressed_) {
            return false;
        }
        pressed_ = pressed;
        return true;
    }

private:
    std::weak_ptr<const void> game_;
    Pressed pressed_;
};
/// Left Ctrl dodges in a battle, unless the player gave it something else; 0: no key does.
int DodgeKey(const GamepadMapping& key_map);
/// The key does something in the game.
bool Uses(const GamepadMapping& key_map, int key);

/// Whether the mouse aims (hidden and kept in the picture) or is the desktop's.
class Capture {
public:
    struct Now {
        bool window = false; ///< the window is how the game is played, it aims, no menu is over it
        bool focus = false;
        bool battle = false;
        bool paused = false;  ///< the game's own pause
        bool running = false; ///< the game's VBlanks come
    };
    bool Update(const Now& now);
    /// Esc: the mouse is free until a pause was there and is over, or a click in the picture.
    void LetGo();
    void Click() {
        free_ = false;
    }
    bool on() const {
        return on_;
    }

private:
    bool on_ = false, free_ = false, paused_ = false;
};

/// The captured mouse as movement: the pointer goes back to the middle whenever it is far from it.
/// Where the desktop won't move the pointer, it is its plain movement up to the window's edge.
class LookMouse {
public:
    void Start(Vec2 at) {
        last_ = at;
        warped_ = false;
    }
    struct Moved {
        Vec2 by;
        bool warp = false; ///< put the pointer in the middle now
    };
    Moved Move(Vec2 at, Vec2 middle, Vec2 size);

private:
    Vec2 last_;
    bool warped_ = false; ///< on its way to the middle
};

} // namespace UprisingVr::Aim

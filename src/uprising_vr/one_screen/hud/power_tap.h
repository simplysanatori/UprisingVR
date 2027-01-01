// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A click or a trigger pull on a power in the picture always uses it. The game has a finger in
// mind: down names the power, up uses it, but only within 0.3 s and 12 pixels (its touch handler,
// 0xA13140 in the European game). A trigger is often held longer, and a beam isn't still. So the
// touch stays where it began, and one that was held too long for the game is followed by a tap as
// it is let go. Clearly moved it is a drag, the game's own: the list goes along, nothing is used.
//
// Pure, unit tested (src/uprising_vr/tests/hud.cpp).

#pragma once

#include "uprising_vr/one_screen/menus/pointer.h"

namespace UprisingVr::Hud {

using Menus::Touch;

class PowerTap {
public:
    /// In the game's readings of the screen, 234 a second of its time. A tap and a rest are over
    /// before the game takes another power (about 0.25 s), so a hold of nearly 0.3 s, which it may
    /// have taken, isn't taken twice.
    static constexpr int kTap = 20, kRest = 20, kLong = 58;
    /// Pixels of the bottom screen: more is a drag. A power is 38 across.
    static constexpr float kDrag = 24.0f;

    /// `on_power`: a press that begins now is one on the powers in the picture.
    Touch Update(const Touch& touch, bool on_power);

    /// The game doesn't have all of it yet: nothing else may touch the screen.
    bool Busy() const {
        return now_ != Do::Nothing;
    }

private:
    enum class Do { Nothing, Down, Drag, Rest, Tap, Over };
    Do now_ = Do::Nothing;
    int held_ = 0; ///< of what it does now
    bool up_ = false;
    bool taken_ = false; ///< this press has been looked at
    Touch at_;
};

/// A button that is a tap on something of the bottom screen, once a press, however long. The game
/// doesn't get the button itself until it was let go. Nothing touches it for a moment before and
/// after: a stylus that rests there (aim/app.h HoldStylus) would only have moved, a drag.
class TabButton {
public:
    static constexpr int kTap = PowerTap::kTap, kLift = 30;
    /// Once a reading of the pad; `there`: it is one where the game is now.
    void Update(bool pressed, bool there) {
        if (pressed && !was_ && there) {
            held_ = true;
            left_ = kLift + kTap + kLift;
        } else if (left_ > 0) {
            --left_;
        }
        held_ = held_ && pressed;
        was_ = pressed;
    }
    bool Busy() const {
        return left_ > 0;
    }
    bool Taps() const {
        return left_ > kLift && left_ <= kLift + kTap;
    }
    bool Holds() const {
        return held_;
    }

private:
    bool was_ = false, held_ = false;
    int left_ = 0;
};

} // namespace UprisingVr::Hud

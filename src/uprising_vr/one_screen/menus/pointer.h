// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Pointing at a menu's parts with the mouse or a beam. The game has a stylus only: a tap on a part
// outlines it, a tap on the outlined one is A. So a part that is pointed at gets a short tap, once,
// if it isn't outlined yet, and a click on one the outline hasn't reached is followed by the tap
// that is A. The pad's keys move the same outline. What was still to come on one page doesn't on
// the next.
//
// Pure, unit tested (src/uprising_vr/tests/menus.cpp).

#pragma once

#include <cstdint>

namespace UprisingVr::Menus {

struct Touch {
    float x = 0, y = 0; ///< 0 to 1
    bool pressed = false;
    bool operator==(const Touch&) const = default;
};

class Pointer {
public:
    /// In the game's readings of the screen, 234 a second: a tap is held for some pictures at 30 a
    /// second, and what the game does with it may take a while.
    static constexpr int kTap = 20, kRest = 20, kWait = 120;

    struct In {
        Touch touch;           ///< the player's
        uint32_t under = 0;    ///< the part pointed at (its id in the game); 0: none
        float x = 0, y = 0;    ///< there, on the bottom screen
        uint32_t outlined = 0; ///< 0: not known, or the game isn't ready for another
        int page = 0;          ///< the game's number of the menu
        int of = 0;            ///< the page `under` was found on, the mouse may rest since
        int settles = 0;       ///< how long after a tap the page takes no other, in readings
    };
    /// What the game gets.
    Touch Update(const In& in);

private:
    enum class Do { Nothing, Tap, Rest };
    Do now_ = Do::Nothing;
    int left_ = 0;         ///< of the tap or the rest after it
    int wait_ = 0;         ///< for the outline to come to `pick_`
    uint32_t under_ = 0;   ///< pointed at last
    uint32_t wants_ = 0;   ///< to be outlined
    uint32_t pressed_ = 0; ///< what a press began on, unless it was outlined
    uint32_t pick_ = 0;    ///< to be picked when it is outlined
    uint32_t tapped_ = 0;  ///< what the last tap, or a press, was to outline
    int passed_ = 0;       ///< how long the game has had the press
    bool kept_ = false;    ///< a press kept back until the tap under it is over
    bool plain_ = false;   ///< one that was over by then, on what has no name: a tap there
    bool was_pressed_ = false;
    int page_ = 0;
    bool over_ = false; ///< a press from the page before: nothing till it ends
    Touch tap_, at_;
};

/// A press that began on a menu and is held on as it goes: in the battle after it the game would
/// aim there as with the stylus.
class HeldOver {
public:
    /// Each reading: whether the press is one. `menu`: a menu is up.
    bool Update(bool menu, bool pressed) {
        held_ = pressed && (menu || held_);
        return held_ && !menu;
    }

private:
    bool held_ = false;
};

} // namespace UprisingVr::Menus

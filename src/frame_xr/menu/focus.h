// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A focus that keys or a gamepad move over any page of the in-game menu, for a menu with no beam
// (a window's). It knows no page: the next one is the nearest thing in that direction among what
// the last drawing can be clicked on (MenuLayout), so a page needs nothing for it. The focus is a
// pointer that rests on what it is on, so what a pointer lights up, presses and explains is the
// focus's too. No drawing.

#pragma once

#include <optional>
#include <vector>
#include "frame_xr/menu/grid_focus.h"
#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Menu::Focus {

struct Point {
    float x = 0.0f, y = 0.0f;
};

/// Something the focus can be on.
struct Stop {
    Target t;
    Rect r;
    Point at; ///< where a pointer is on it and on nothing over it
};

/// What can have the focus on a drawing: everything that shows and does something, once.
std::vector<Stop> StopsOf(const MenuLayout& layout);

class PageFocus {
public:
    /// What the host does after a move: the list scrolls by `scroll` dp, or the slider the focus is
    /// on goes one step (`step` -1 or 1).
    struct Moved {
        float scroll = 0.0f;
        int step = 0;
    };

    /// Keys or the gamepad were used: the focus shows, on `prefer` when it's there, else on what
    /// is nearest to `near` (the mouse), else on the first of the page.
    void Show(const MenuLayout& layout, Target prefer, std::optional<Point> near);
    /// The mouse was used.
    void Hide() {
        shown_ = false;
        chase_ = Dir::None;
    }
    bool shown() const {
        return shown_;
    }

    /// A direction pressed, while it shows. `scroll`: how far the page's list is scrolled now.
    Moved Move(Dir dir, const MenuLayout& layout, float scroll);
    /// Once after each new drawing: a move that waited for the list goes on, and what the focus was
    /// on may have moved or gone: then the nearest has it, on another page the first of it, and
    /// back there what it was on.
    Moved Follow(const MenuLayout& layout, float scroll);

    /// Where its pointer is, dp; nothing while it doesn't show.
    std::optional<Point> At() const;
    Target On() const {
        return shown_ ? on_.t : Target{};
    }

    /// A press there would set it to where the pointer is: left and right change it.
    bool OnSlider(const MenuLayout& layout) const;

private:
    Moved Step(Dir dir, const std::vector<Stop>& stops, const MenuLayout& layout, float scroll,
               bool may_scroll);
    void Saw(const std::vector<Stop>& stops, const MenuLayout& layout);
    float IntoView(const MenuLayout& layout, float scroll) const;

    bool shown_ = false;
    Stop on_;
    std::vector<Target> page_; ///< what the last drawing's page had, to know another one
    std::vector<Target> from_; ///< what opened the pages, drop-downs and dialogs it's in
    bool waits_ = false; ///< another page has only its way back so far
    Dir chase_ = Dir::None; ///< the list scrolls, the next stop that way comes with its drawing
};

} // namespace FrameXr::Menu::Focus

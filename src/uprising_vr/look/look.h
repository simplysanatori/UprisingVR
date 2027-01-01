// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How Uprising VR's menu looks: the game's main menu (pearl paper, coloured plates, the black band
// with one white sentence) with the bars of its Pause > Options as rows. Azahar VR's menu draws and
// clicks through it (frame_xr/menu/look.h). Everything is drawn by us (paint.h), the icons are
// the Material Symbols already in the menu, the typefaces are look_fonts.h.
//
// The sizes and colours are the approved mock-ups'.

#pragma once

#include <string>

#include "frame_xr/menu/look.h"
#include "frame_xr/menu/md3.h"

namespace UprisingVr::Look {

FrameXr::Menu::Look Make();

/// SetLook(Make()): once, before the menu's thread.
void Register();

/// One of Main's three ways to play, the chosen one peach in black.
void WayButton(FrameXr::Menu::Kit& kit, const FrameXr::Menu::Rect& r, char32_t icon,
               const std::string& label, bool chosen, FrameXr::Menu::State state);
/// A bar with an icon and words at its left; `icon_rgb` 0: the words' colour.
void IconBar(FrameXr::Menu::Kit& kit, const FrameXr::Menu::Rect& r, char32_t icon,
             uint32_t icon_rgb, const std::string& label, FrameXr::Menu::State state);

} // namespace UprisingVr::Look

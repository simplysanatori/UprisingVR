// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What the look (look.h) draws with beyond Kit's flat shapes: gradients, soft edges and the scroll
// ends of the bars. dp, on Kit's canvas and inside its clip. All of it is drawn here, nothing comes
// from the game.

#pragma once

#include <cstdint>

#include "frame_xr/menu/md3.h"

namespace UprisingVr::Look {

using FrameXr::Menu::Kit;
using FrameXr::Menu::Rect;

/// From one colour to another along a line of the rectangle's own (0,0 top left, 1,1 bottom right).
struct Gradient {
    uint32_t from = 0, to = 0;
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 1.0f;
};

/// A rounded rectangle in a gradient.
void FillGradient(Kit& kit, const Rect& r, float radius, const Gradient& g, float opacity = 1.0f);
/// A rounded rectangle whose edge fades over `soft` dp.
void FillSoft(Kit& kit, const Rect& r, float radius, float soft, uint32_t rgb,
              float opacity = 1.0f);
/// The panel's paper: pearl, with a white line inside its edge. Kept, so a redraw only copies it.
void Paper(Kit& kit, const Rect& r, float radius);
/// The menu's paper over `r` again, whole at its top (or its bottom) and gone at the other end.
void PaperFade(Kit& kit, const Rect& r, bool from_top);
/// A bar's scroll end, `side` 1 the left one (its outer edge at x), -1 the right one; `grow` dp
/// bigger all round.
void ScrollEnd(Kit& kit, float x, int side, float y0, float y1, float grow, uint32_t rgb);
/// Text with a rim of `halo` dp round its letters.
void HaloText(Kit& kit, FrameXr::Menu::Face face, float x, float baseline, float size, uint32_t rgb,
              uint32_t halo_rgb, float halo, const std::string& text, int align = 0,
              float opacity = 1.0f);

} // namespace UprisingVr::Look

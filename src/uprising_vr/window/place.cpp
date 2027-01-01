// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include "frame_xr/menu/tab_menu.h"
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/window/place.h"

namespace UprisingVr::Window {

Place PlaceFor(int width, int height, float strip_dp) {
    using FrameXr::Menu::kPanelH;
    using FrameXr::Menu::kPanelW;
    Place p;
    const float w = static_cast<float>(std::max(width, 1)),
                h = static_cast<float>(std::max(height, 1));
    p.px_per_dp = std::max(std::min(w / kPanelW, h / kPanelH), 0.25f);
    const int page_w = static_cast<int>(kPanelW * p.px_per_dp + 0.5f), // MenuPanel::Start's
        page_h = static_cast<int>(kPanelH * p.px_per_dp + 0.5f);
    const int x = (width - page_w) / 2, y = height - page_h;
    p.page = {x, y, x + page_w, y + page_h};
    const int strip = height - static_cast<int>(std::lround(strip_dp * p.px_per_dp));
    p.veil = {0, 0, width, strip};
    p.strip = {0, strip, width, height};
    return p;
}

VideoCore::OverlayBox CornerFor(int width, int height, const VideoCore::OverlayBox& top,
                                const VideoCore::OverlayBox& bottom, int picture_w,
                                int picture_h) {
    const int gap = std::max(8, height / 60);
    const auto at = [&](int x1, int y0) {
        return VideoCore::OverlayBox{x1 - picture_w, y0, x1, y0 + picture_h};
    };
    if (top.y0 >= picture_h + 2 * gap) { // the black strip over it, in its middle
        return at(width - gap, (top.y0 - picture_h) / 2);
    }
    const auto beside = at(width - gap, gap);
    const bool on_bottom = bottom.x1 > bottom.x0 && beside.x0 < bottom.x1 + gap &&
                           bottom.x0 < beside.x1 && beside.y1 + gap > bottom.y0;
    if (beside.x0 >= top.x1 + gap && !on_bottom) {
        return beside;
    }
    // In the row of the health bar and the score, left of the score.
    const float px = static_cast<float>(top.y1 - top.y0) / 240.0f;
    const int x1 = top.x1 - static_cast<int>(std::lround((Hud::kScoreWide + 3.0f) * px));
    const int mid = top.y0 + static_cast<int>(std::lround(Hud::kRowFoot * 0.5f * px));
    return at(x1, std::max(top.y0, mid - picture_h / 2));
}

VideoCore::OverlayBox StatsFor(int width, int height, const VideoCore::OverlayBox& top,
                               const VideoCore::OverlayBox& bottom, int picture_w, int picture_h) {
    const auto area = [](const VideoCore::OverlayBox& b) { return (b.x1 - b.x0) * (b.y1 - b.y0); };
    // Swapped, the bottom one is the large one.
    const bool swapped = area(bottom) > area(top);
    const VideoCore::OverlayBox& large = swapped ? bottom : top;
    const VideoCore::OverlayBox& small = swapped ? top : bottom;
    const int gap = std::max(8, height / 60);
    const int y = std::max(0, (large.y0 + large.y1 - picture_h) / 2);
    const auto at = [&](int x) {
        return VideoCore::OverlayBox{x, y, x + picture_w, y + picture_h};
    };
    const int left = large.x0 + gap, right = std::max(0, large.x1 - gap - picture_w);
    for (const int x : {large.x1 + gap, large.x0 - gap - picture_w, right, left}) {
        const auto b = at(x);
        if (b.x0 >= 0 && b.x1 <= width &&
            !(b.x0 < small.x1 && small.x0 < b.x1 && b.y0 < small.y1 && small.y0 < b.y1)) {
            return b;
        }
    }
    return at(right);
}

} // namespace UprisingVr::Window

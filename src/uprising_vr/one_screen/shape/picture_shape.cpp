// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include "common/settings.h"
#include "frame_xr/kiu_ui.h"
#include "uprising_vr/one_screen/shape/picture_shape.h"

namespace UprisingVr::Shape {

namespace {

constexpr u32 kGameHeight = 240; ///< of either screen

/// Integer Scaling: how many times the game's own height goes into `height`; 0: it's off, or not
/// even once.
u32 Whole(u32 height) {
    return Settings::values.use_integer_scaling.GetValue() ? height / kGameHeight : 0;
}

/// The largest rectangle of `shape` in the window, in its middle.
Common::Rectangle<u32> Fit(u32 width, u32 height, float shape) {
    u32 w = width, h = height;
    if (static_cast<float>(width) > static_cast<float>(height) * shape) {
        w = std::clamp(static_cast<u32>(std::lround(static_cast<float>(height) * shape)), 1u,
                       width);
    } else {
        h = std::clamp(static_cast<u32>(std::lround(static_cast<float>(width) / shape)), 1u,
                       height);
    }
    if (const u32 times = Whole(h); times != 0) {
        h = times * kGameHeight;
        w = std::clamp(static_cast<u32>(std::lround(static_cast<float>(h) * shape)), 1u, width);
    }
    const u32 x = (width - w) / 2, y = (height - h) / 2;
    return {x, y, x + w, y + h};
}

Common::Rectangle<u32> Corner(u32 width, u32 height, float shape) {
    const float gap = kCornerGap * static_cast<float>(height);
    float h = kCornerHeight * static_cast<float>(height), w = h * shape;
    if (w > 0.5f * static_cast<float>(width)) { // a tall window
        w = 0.5f * static_cast<float>(width);
        h = w / shape;
    }
    if (const u32 times = Whole(static_cast<u32>(h)); times != 0) {
        h = static_cast<float>(times * kGameHeight);
        w = h * shape;
    }
    const u32 right = width - std::min(static_cast<u32>(gap), width - 1);
    const u32 bottom = height - std::min(static_cast<u32>(gap), height - 1);
    const u32 iw = std::clamp(static_cast<u32>(std::lround(w)), 1u, right);
    const u32 ih = std::clamp(static_cast<u32>(std::lround(h)), 1u, bottom);
    return {right - iw, bottom - ih, right, bottom};
}

} // namespace

float ForWindow(u32 width, u32 height) {
    if (width == 0 || height == 0) {
        return kGame;
    }
    const float shape =
        std::clamp(static_cast<float>(width) / static_cast<float>(height), kTallest, kWidest);
    return std::abs(shape / kGame - 1.0f) < 0.005f ? kGame : shape;
}

float ForRow(u32 row) {
    switch (row) {
    case 1: // 16:9
    case kRowAutomatic:
        return 16.0f / 9.0f;
    case 2:
        return 21.0f / 9.0f;
    case kRowUltrawide32x9:
        return kWidest;
    case 3:
        return kTallest;
    case 4:
        return 3.0f / 2.0f;
    case 5:
        return 16.0f / 10.0f;
    default: // 5:3
        return kGame;
    }
}

float FarApart(const Common::FrameWay::Picture& on_view) {
    const bool menu = !on_view.battle && !on_view.film && on_view.page >= 0 &&
                      on_view.page < Common::FrameWay::kPause;
    return !menu                                        ? kFarBattle // or what I don't know
           : on_view.page == FrameXr::Kiu::Ui::kMenuHub ? kFarHub
                                                        : kFarMenu;
}

Layout::FramebufferLayout Battle(u32 width, u32 height, float shape, bool swap) {
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    constexpr float kBottom = 4.0f / 3.0f;
    Layout::FramebufferLayout l{width, height, true, true, {}, {}};
    l.top_screen = swap ? Corner(width, height, shape) : Fit(width, height, shape);
    l.bottom_screen = swap ? Fit(width, height, kBottom) : Corner(width, height, kBottom);
    if (!swap) {
        const auto& top = l.top_screen;
        auto& bottom = l.bottom_screen;
        const float high = static_cast<float>(top.GetHeight());
        const float words =
            0.5f * static_cast<float>(top.left + top.right) + kWordsAside * kGame * high;
        const u32 above = top.top + static_cast<u32>(kWordsTop * high);
        if (static_cast<float>(bottom.left) < words && bottom.bottom > above) {
            const u32 tall = bottom.GetHeight();
            bottom.bottom = std::max(above, tall);
            bottom.top = bottom.bottom - tall;
        }
    }
    return l;
}

} // namespace UprisingVr::Shape

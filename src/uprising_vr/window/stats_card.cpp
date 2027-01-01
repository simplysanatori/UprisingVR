// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include "frame_xr/menu/look.h"
#include "uprising_vr/window/stats_card.h"

namespace UprisingVr::Window {

using namespace FrameXr::Menu;

namespace {

constexpr float kWide = 216.0f, kPadX = 12.0f, kPadY = 8.0f, kRow = 17.0f, kGroupGap = 9.0f,
                kText = 12.5f;

} // namespace

StatGroups ForWindow(StatGroups groups) {
    for (auto& group : groups) {
        std::erase_if(group, [](const auto& row) {
            return row.first == "Display" || row.first == "Late Frames" ||
                   row.first == "Upscaling" || row.first.starts_with("Frame Gen");
        });
    }
    std::erase_if(groups, [](const auto& group) { return group.empty(); });
    return groups;
}

std::shared_ptr<const VideoCore::OverlayPicture> DrawStatsCard(Kit& kit, float px_per_dp,
                                                               const StatGroups& all) {
    StatGroups groups = all;
    std::size_t rows = 0;
    for (auto& group : groups) {
        std::erase_if(group, [](const auto& row) { return row.second == "-"; });
        rows += group.size();
    }
    std::erase_if(groups, [](const auto& group) { return group.empty(); });
    if (rows == 0) {
        return nullptr;
    }
    const float high = 2.0f * kPadY + static_cast<float>(rows) * kRow +
                       static_cast<float>(groups.size() - 1) * kGroupGap;
    Canvas canvas;
    canvas.Init(static_cast<int>(std::ceil(kWide * px_per_dp)),
                static_cast<int>(std::ceil(high * px_per_dp)));
    kit.Begin(canvas);
    const auto& colours = CurrentLook().toasts;
    kit.Fill({0.0f, 0.0f, kWide, high}, 10.0f, colours.ground, 0.78f);
    float y = kPadY;
    for (std::size_t g = 0; g < groups.size(); ++g) {
        if (g > 0) {
            kit.Line(kPadX, y + kGroupGap * 0.5f, kWide - kPadX, y + kGroupGap * 0.5f, 1.0f,
                     colours.text, 0.3f);
            y += kGroupGap;
        }
        for (const auto& [label, value] : groups[g]) {
            const float base = y + kRow * 0.5f + kit.CapHeightSized(kText, true) * 0.5f;
            kit.TextSized(kPadX, base, kText, false, colours.text, label);
            kit.TextSized(kWide - kPadX - kit.TextWidthSized(kText, true, value), base, kText, true,
                          colours.text, value);
            y += kRow;
        }
    }
    auto picture = std::make_shared<VideoCore::OverlayPicture>();
    picture->width = static_cast<u32>(canvas.w);
    picture->height = static_cast<u32>(canvas.h);
    picture->pixels = std::move(canvas.px);
    return picture;
}

} // namespace UprisingVr::Window

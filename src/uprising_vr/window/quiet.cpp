// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <utility>
#include "frame_xr/menu/look.h"
#include "frame_xr/menu/md3.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/look/paint.h"
#include "uprising_vr/window/quiet.h"

namespace UprisingVr::Window {

using namespace FrameXr::Menu;

std::shared_ptr<const VideoCore::OverlayPicture> DrawQuiet(int width, int height,
                                                           float px_per_dp) {
    constexpr float kName = 64.0f, kSize = 22.0f, kUnder = 26.0f, kRule = 340.0f;
    Kit kit(px_per_dp);
    Canvas canvas;
    canvas.Init(width, height);
    kit.Begin(canvas);
    const Rect all{0.0f, 0.0f, static_cast<float>(width) / px_per_dp,
                   static_cast<float>(height) / px_per_dp};
    Look::Paper(kit, all, 0.0f);
    // The name, the heading's line and the words, in the middle together.
    const float name_h = kit.CapHeightIn(Face::Heading, kName),
                line_h = kit.CapHeightSized(kSize, true);
    float y = all.Cy() - (name_h + kUnder * 2.0f + 3.0f + line_h) * 0.5f + name_h;
    kit.TextIn(Face::Heading, all.Cx(), y, kName, Look::Colour::kInk, "Uprising VR", 1);
    y += kUnder;
    const float mid = all.Cx();
    Look::FillGradient(kit, {mid - kRule * 0.5f, y, mid + 1.0f, y + 3.0f}, 1.5f,
                       {0xFF13DF, 0x4A2BE0, 0, 0, 1, 0});
    Look::FillGradient(kit, {mid - 1.0f, y, mid + kRule * 0.5f, y + 3.0f}, 1.5f,
                       {0x4A2BE0, 0x27E0D0, 0, 0, 1, 0});
    y += 3.0f + kUnder + line_h;
    kit.TextSized(mid, y, kSize, true, Look::Colour::kPurple, "Playing in the headset", 1);

    auto picture = std::make_shared<VideoCore::OverlayPicture>();
    picture->width = static_cast<u32>(canvas.w);
    picture->height = static_cast<u32>(canvas.h);
    picture->pixels = std::move(canvas.px);
    return picture;
}

} // namespace UprisingVr::Window

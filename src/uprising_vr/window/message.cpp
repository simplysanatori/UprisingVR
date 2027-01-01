// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include "frame_xr/menu/look.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/window/message.h"

namespace UprisingVr::Window {

using namespace FrameXr::Menu;

namespace {

constexpr float kGap = 8.0f, kMaxText = 460.0f;

/// A pill's sizes, dp: a message's, and the smaller one's with a ring.
struct Sizes {
    float h, pad, text, ring, ring_w, ring_gap;
};
constexpr Sizes kMessage{40.0f, 20.0f, 18.0f, 0.0f, 0.0f, 0.0f};
// At 5:3 there are 50 of the battle's pixels between a boss's card and the score.
constexpr Sizes kWait{22.0f, 7.0f, 11.0f, 11.0f, 2.2f, 5.0f};

const Sizes& SizesOf(const Message& m) {
    return m.progress >= 0.0f ? kWait : kMessage;
}

float WidthOf(const Kit& kit, const Message& m, std::string& line) {
    const Sizes& z = SizesOf(m);
    line = m.progress >= 0.0f ? m.text : kit.Fit(Type::Body, m.text, kMaxText);
    return z.pad * 2.0f + z.ring + z.ring_gap + kit.TextWidthSized(z.text, true, line);
}

void Ring(Canvas& canvas, float cx, float cy, float s, const Sizes& z, float progress) {
    const auto& colours = CurrentLook().toasts;
    const Color track = Rgb(colours.track), arc = Rgb(colours.mark);
    const float r = (z.ring - z.ring_w) * 0.5f * s, half = z.ring_w * 0.5f * s;
    const int reach = static_cast<int>(std::ceil(z.ring * 0.5f * s)) + 1;
    constexpr float kTurn = 6.2831853f;
    for (int y = static_cast<int>(cy) - reach; y <= static_cast<int>(cy) + reach; ++y) {
        for (int x = static_cast<int>(cx) - reach; x <= static_cast<int>(cx) + reach; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - cx,
                        dy = static_cast<float>(y) + 0.5f - cy;
            const float cover =
                std::clamp(half + 0.5f - std::fabs(std::hypot(dx, dy) - r), 0.0f, 1.0f);
            if (cover > 0.0f) {
                float angle = std::atan2(dx, -dy); // from the top, clockwise
                angle += angle < 0.0f ? kTurn : 0.0f;
                canvas.Blend(x, y, angle <= std::clamp(progress, 0.0f, 1.0f) * kTurn ? arc : track,
                             cover);
            }
        }
    }
}

std::shared_ptr<const VideoCore::OverlayPicture> PictureOf(Canvas& canvas) {
    auto picture = std::make_shared<VideoCore::OverlayPicture>();
    picture->width = static_cast<u32>(canvas.w);
    picture->height = static_cast<u32>(canvas.h);
    picture->pixels = std::move(canvas.px);
    return picture;
}

} // namespace

Message BadgeOf(const std::string& text, float progress) {
    if (text.empty()) {
        return {};
    }
    const float t = std::clamp(progress, 0.0f, 1.0f);
    return {"Shaders " + std::to_string(static_cast<int>(t * 100.0f)) + "%", t};
}

std::shared_ptr<const VideoCore::OverlayPicture> DrawMessages(Kit& kit, float px_per_dp,
                                                              const Message& left,
                                                              const Message& right) {
    const std::array<const Message*, 2> all{&left, &right};
    std::array<std::string, 2> lines;
    std::array<float, 2> widths{};
    float w = 0.0f, h = 0.0f;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!all[i]->text.empty()) {
            widths[i] = WidthOf(kit, *all[i], lines[i]);
            w += widths[i] + (w > 0.0f ? kGap : 0.0f);
            h = std::max(h, SizesOf(*all[i]).h);
        }
    }
    if (h == 0.0f) {
        return nullptr;
    }
    Canvas canvas;
    canvas.Init(static_cast<int>(std::ceil(w * px_per_dp)),
                static_cast<int>(std::ceil(h * px_per_dp)));
    kit.Begin(canvas);
    const auto& colours = CurrentLook().toasts;
    float x = 0.0f;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (lines[i].empty()) {
            continue;
        }
        const Sizes& z = SizesOf(*all[i]);
        const Rect r{x, (h - z.h) * 0.5f, x + widths[i], (h + z.h) * 0.5f};
        kit.Fill(r, z.h * 0.5f, colours.ground, 0.92f);
        float at = r.x0 + z.pad;
        if (z.ring > 0.0f) {
            Ring(canvas, (at + z.ring * 0.5f) * px_per_dp, r.Cy() * px_per_dp, px_per_dp, z,
                 all[i]->progress);
            at += z.ring + z.ring_gap;
        }
        kit.TextSized(at, r.Cy() + kit.CapHeightSized(z.text, true) * 0.5f, z.text, true,
                      colours.text, lines[i]);
        x = r.x1 + kGap;
    }
    return PictureOf(canvas);
}

std::shared_ptr<const VideoCore::OverlayPicture> DrawInStrip(Kit& kit, float px_per_dp, int width,
                                                             int height, const std::string& text) {
    if (text.empty() || width <= 0 || height <= 0) {
        return nullptr;
    }
    Canvas canvas;
    canvas.Init(width, height);
    kit.Begin(canvas);
    const Rect all{0.0f, 0.0f, static_cast<float>(width) / px_per_dp,
                   static_cast<float>(height) / px_per_dp};
    kit.Fill(all, 0.0f, Look::Colour::kInk);
    const float size = kMessage.text;
    const std::string line = kit.Fit(Type::Body, text, all.W() - 2.0f * kMessage.pad);
    kit.TextSized(all.Cx() - kit.TextWidthSized(size, true, line) * 0.5f,
                  all.Cy() + kit.CapHeightSized(size, true) * 0.5f, size, true,
                  CurrentLook().toasts.text, line);
    return PictureOf(canvas);
}

} // namespace UprisingVr::Window

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// vk_kiu_hud_layer.h.

#include "video_core/renderer_vulkan/vk_kiu_hud_layer.h"

namespace Vulkan {

namespace KA = VideoCore::KiuHudApart;

const KiuHudLayer::Picture& KiuHudLayer::Begin(TextureRuntime& runtime) {
    Picture& p = pictures[next];
    if (open) {
        return p;
    }
    open = true;
    if (!p.color) {
        VideoCore::SurfaceParams params;
        params.width = params.stride = KA::kHigh;
        params.height = 2 * KA::kWide;
        params.res_scale = 1;
        params.texture_type = VideoCore::TextureType::Texture2D;
        params.pixel_format = VideoCore::PixelFormat::RGBA8;
        params.UpdateParams();
        p.color = std::make_unique<Surface>(runtime, params);
        p.framebuffer = std::make_unique<Framebuffer>(runtime, VideoCore::FramebufferParams{},
                                                      p.color.get(), nullptr);
    }
    p.place = VideoCore::KiuHud::g_live.Get();
    p.rect = KA::RectFor(p.place, VideoCore::KiuHud2::g_live.GetLayout().part);
    p.used = {};
    p.fade = 1.0f;
    p.light = {};
    p.out = 0;
    for (const bool white : {false, true}) {
        const u32 from = white ? KA::kWide : 0;
        const float c = white ? 1.0f : 0.0f;
        VideoCore::TextureClear clear{};
        clear.texture_rect = {0, from + KA::kWide, KA::kHigh, from};
        clear.value.color = {c, c, c, 0.0f};
        runtime.ClearTexture(*p.color, clear);
    }
    return p;
}

void KiuHudLayer::Sent(u32 from, u32 to) {
    for (Picture& p : pictures) {
        if (p.out == to) {
            p.out = 0; // another is there now
        }
    }
    if (taker.Sent(from) && open) {
        open = false;
        pictures[next].out = to;
        next = (next + 1) % pictures.size();
    }
}

const KiuHudLayer::Picture* KiuHudLayer::For(u32 address) const {
    for (const Picture& p : pictures) {
        if (address != 0 && p.out == address) {
            return &p;
        }
    }
    return nullptr;
}

} // namespace Vulkan

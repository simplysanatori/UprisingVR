// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A battle's 2D into its own XR image (video_core/kiu_hud_apart.h): the game's own, from the two
// pictures it was drawn into (vk_kiu_hud_layer.h), and the bottom screen's pieces
// (renderer_vulkan_kiu_hud2.cpp). A part of RendererVulkan::RenderToXr.

#include <algorithm>
#include <array>
#include <vector>

#include "video_core/kiu_hud_apart.h"
#include "video_core/pica/pica_core.h"
#include "video_core/renderer_vulkan/renderer_vulkan.h"
#include "video_core/vulkan_hooks.h"

namespace Vulkan {

namespace KA = VideoCore::KiuHudApart;
namespace K2 = VideoCore::KiuHud2;

const KiuHudLayer::Picture* RendererVulkan::KiuHudOnView() const {
    const auto& top = pica.regs.framebuffer_config[0];
    const bool first = top.active_fb == 0;
    for (const PAddr eye : {first ? top.address_left1 : top.address_left2,
                            first ? top.address_right1 : top.address_right2}) {
        if (const auto* picture = rasterizer.KiuHudApart().For(eye)) {
            return picture; // whichever eye's the game draws first
        }
    }
    return nullptr;
}

bool RendererVulkan::KiuScreenshotWaits() {
    // A few pictures at most: a game that stands still draws none.
    constexpr u32 kLongest = 30;
    const bool wait = settings.screenshot_requested && KA::g_live.InUse() && KiuHudOnView() &&
                      kiu_screenshot_waited < kLongest;
    kiu_screenshot_waited = wait ? kiu_screenshot_waited + 1 : 0;
    KA::g_live.whole.store(wait, std::memory_order_relaxed);
    return wait;
}

void RendererVulkan::PrepareKiuHudApart(VideoCore::XrContentPose& content, bool held) {
    kiu_hud_apart = {};
    content.hud = false;
    if (!KA::g_live.InUse() || held) {
        return;
    }
    KiuHud2Pass();
    kiu_hud_apart.picture = KiuHudOnView();
    kiu_hud_apart.pieces = !kiu_hud2_sets.empty();
    const K2::ScreenRect part =
        kiu_hud_apart.pieces ? K2::g_live.GetLayout().part : K2::ScreenRect{};
    const KA::Rect rect = kiu_hud_apart.picture
                              ? kiu_hud_apart.picture->rect
                              : KA::Union(KA::RectFor(VideoCore::KiuHud::g_live.Get(), part), part);
    if (rect.Empty()) {
        return;
    }
    kiu_hud_apart.rect = rect;
    if (kiu_hud_apart.picture) {
        const auto set = present_heap.Commit();
        for (u32 index = 0; index < screen_infos.size(); index++) {
            update_queue.AddImageSampler(set, 0, index, kiu_hud_apart.picture->color->ImageView(),
                                         present_samplers[0]);
        }
        kiu_hud_apart.set = set;
    }
    content.hud = kiu_hud_apart.picture || kiu_hud_apart.pieces;
    const auto put = [](float (&to)[4], const KA::Rect& r) {
        to[0] = r.left;
        to[1] = r.right;
        to[2] = r.down;
        to[3] = r.up;
    };
    put(content.hud_rect, rect);
    put(content.hud_used,
        KA::Union(kiu_hud_apart.picture ? kiu_hud_apart.picture->used : KA::Rect{}, part));
}

void RendererVulkan::DrawKiuHudApart(const XrPresentTarget::Target& target) {
    const float w = static_cast<float>(target.width), h = static_cast<float>(target.height);
    scheduler.Record(
        [target, w, h, renderpass = xr_target->RenderPass()](vk::CommandBuffer cmdbuf) {
            const vk::ClearValue clear{
                .color = vk::ClearColorValue{.float32 = std::array{0.f, 0.f, 0.f, 0.f}}};
            cmdbuf.beginRenderPass(
                {
                    .renderPass = renderpass,
                    .framebuffer = target.framebuffer,
                    .renderArea = {.offset = {0, 0}, .extent = {target.fb_width, target.fb_height}},
                    .clearValueCount = 1,
                    .pClearValues = &clear,
                },
                vk::SubpassContents::eInline);
            cmdbuf.setViewport(0, vk::Viewport{0.0f, 0.0f, w, h, 0.0f, 1.0f});
            cmdbuf.setScissor(0, vk::Rect2D{{0, 0}, {target.width, target.height}});
        });
    if (const KiuHudLayer::Picture* picture = kiu_hud_apart.picture) {
        // The picture lies on its side: the image's right is where its rows begin, its top where
        // its columns end.
        const float bright =
            1.0f - std::clamp(KA::g_live.darker.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float left = picture->fade;
        const std::vector<KA::Cell> cells =
            KA::CellsFor(picture->place, picture->rect,
                         VideoCore::KiuHudFade::g_opacity.load(std::memory_order_relaxed));
        constexpr u32 kStride = sizeof(float) * KiuTalkPass::kFloats;
        const u64 size = cells.size() * 4 * kStride; // a strip each
        auto [data, offset, invalidate] = vertex_buffer.Map(size, kStride);
        float* out = reinterpret_cast<float*>(data);
        for (const KA::Cell& c : cells) {
            const auto corner = [&](float x, float y) {
                for (const float v :
                     {x, y, 1.0f - y, (1.0f - x) * 0.5f, left, 0.0f, 0.0f, c.opacity}) {
                    *out++ = v;
                }
            };
            corner(c.x0, c.y0);
            corner(c.x1, c.y0);
            corner(c.x0, c.y1);
            corner(c.x1, c.y1);
        }
        vertex_buffer.Commit(size);
        PresentUniformData info = draw_info;
        // clang-format off
        info.modelview = {2.f, 0.f, 0.f, -1.f,
                          0.f, 2.f, 0.f, -1.f,
                          0.f, 0.f, 1.f,  0.f,
                          0.f, 0.f, 0.f,  1.f};
        // clang-format on
        info.i_resolution = {picture->light[0], picture->light[1], picture->light[2], bright};
        info.screen_id_l = KA::kTev;
        const u32 first = static_cast<u32>(offset / kStride);
        const u32 count = static_cast<u32>(cells.size());
        scheduler.Record([this, first, count, info, set = kiu_hud_apart.set,
                          pipeline = kiu_hud2_pass->Over()](vk::CommandBuffer cmdbuf) {
            cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
            cmdbuf.bindVertexBuffers(0, vertex_buffer.Handle(), {0});
            cmdbuf.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *present_pipeline_layout, 0,
                                      set, {});
            cmdbuf.pushConstants(*present_pipeline_layout,
                                 vk::ShaderStageFlagBits::eFragment |
                                     vk::ShaderStageFlagBits::eVertex,
                                 0, sizeof(info), &info);
            for (u32 i = 0; i < count; i++) {
                cmdbuf.draw(4, 1, first + 4 * i, 0);
            }
        });
    }
    if (kiu_hud_apart.pieces) {
        const KA::Cell at = KA::CellOf(K2::g_live.GetLayout().part, kiu_hud_apart.rect, false);
        DrawKiuHud2Pieces(at.x0 * w, at.y0 * h, (at.x1 - at.x0) * w, (at.y1 - at.y0) * h);
    }
    scheduler.Record([](vk::CommandBuffer cmdbuf) { cmdbuf.endRenderPass(); });
}

} // namespace Vulkan

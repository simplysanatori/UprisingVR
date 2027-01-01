// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame kiuhud2: the bottom screen's HUD pieces in their part of the bottom screen's XR image
// (video_core/kiu_hud2.h): their own sprites (vk_kiu_hud2.h), drawn in the bottom screen's
// part of RendererVulkan::RenderToXr after everything else in it.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "video_core/kiu_hud2.h"
#include "video_core/renderer_vulkan/renderer_vulkan.h"
#include "video_core/vulkan_hooks.h"

namespace Vulkan {

namespace K2 = VideoCore::KiuHud2;

void RendererVulkan::KiuHud2Pass() {
    if (kiu_hud2_pass && kiu_hud2_generation == xr_target_generation) {
        return;
    }
    const auto format = static_cast<vk::Format>(VideoCore::GetXrScreenSink()->SwapchainFormat());
    kiu_hud2_generation = xr_target_generation;
    scheduler.Finish(); // the old ones may be in use
    kiu_hud2_pass = std::make_unique<KiuTalkPass>(
        instance, xr_target->RenderPass(), *present_pipeline_layout,
        format == vk::Format::eR8G8B8A8Srgb || format == vk::Format::eB8G8R8A8Srgb);
}

/// Outside the pass: the sprites' textures may be uploaded here.
void RendererVulkan::PrepareKiuHud2() {
    kiu_hud2_sets.clear();
    if (!K2::g_live.part.load(std::memory_order_relaxed)) {
        return;
    }
    KiuHud2Pass();
    if (!K2::g_live.shown.load(std::memory_order_relaxed)) {
        return;
    }
    // A set a draw: texture 0 in all three, texture 1 (an icon's alpha) in the second.
    std::vector<std::pair<vk::ImageView, vk::Sampler>> views;
    rasterizer.KiuHud2Textures(
        [&](vk::ImageView view, vk::Sampler sampler) { views.emplace_back(view, sampler); });
    if (views.size() != rasterizer.KiuHud2().Textures().size()) {
        return;
    }
    for (const auto& [t0, t1] : rasterizer.KiuHud2().Pairs()) {
        const auto set = present_heap.Commit();
        for (u32 index = 0; index < screen_infos.size(); index++) {
            const auto& [view, sampler] = views[index == 1 ? t1 : t0];
            update_queue.AddImageSampler(set, 0, index, view, sampler);
        }
        kiu_hud2_sets.push_back(set);
    }
}

/// `width`, `height`: the image's. Each piece is its own sprites (the game's textures and alpha,
/// no backdrop), moved from where the game draws them to the piece's place in the part.
void RendererVulkan::DrawKiuHud2(u32 width, u32 height, vk::DescriptorSet picture) {
    const K2::PixelRect part = K2::PartIn(width, height);
    if (part.width == 0) {
        return;
    }
    // Nothing behind the pieces: see-through (the pass begins opaque black; the gap too).
    scheduler.Record([part, width, height](vk::CommandBuffer cmdbuf) {
        const vk::ClearAttachment clear = {
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .colorAttachment = 0,
            .clearValue = {.color = {.float32 = std::array{0.f, 0.f, 0.f, 0.f}}},
        };
        const u32 top = part.y - K2::kGapPx;
        const vk::ClearRect rect = {
            .rect = {{0, static_cast<s32>(top)}, {width, height - top}},
            .baseArrayLayer = 0,
            .layerCount = 1,
        };
        cmdbuf.clearAttachments(clear, rect);
    });
    DrawKiuHud2Pieces(0.0f, static_cast<float>(part.y), static_cast<float>(part.width),
                      static_cast<float>(part.height));
}

/// In a pass of the XR images', the part there (pixels).
void RendererVulkan::DrawKiuHud2Pieces(float part_x, float part_y, float pw, float ph) {
    if (!K2::g_live.shown.load(std::memory_order_relaxed) || !kiu_hud2_pass ||
        kiu_hud2_sets.empty()) {
        return;
    }
    const K2::Layout layout = K2::g_live.GetLayout();
    const K2::Pieces pieces = K2::g_live.GetPieces();
    if (!layout.on || !(layout.opacity > 0.0f)) {
        return;
    }
    const KiuHud2Draws& draws = rasterizer.KiuHud2();
    const auto& sprites = draws.Sprites();
    const float opacity = std::clamp(layout.opacity, 0.0f, 1.0f);

    const auto within = [&](const K2::Box& box) {
        const s32 left = std::max(static_cast<s32>(std::floor(part_x + box.x0 * pw)), 0);
        const s32 top = std::max(static_cast<s32>(std::floor(part_y + box.y0 * ph)), 0);
        const s32 right = static_cast<s32>(std::ceil(part_x + box.x1 * pw));
        const s32 foot = static_cast<s32>(std::ceil(part_y + box.y1 * ph));
        return vk::Rect2D{{left, top},
                          {static_cast<u32>(std::max(right - left, 0)),
                           static_cast<u32>(std::max(foot - top, 0))}};
    };

    struct Item {
        vk::DescriptorSet set;
        int tev;
        vk::Rect2D scissor;
        u32 first, count;
    };
    std::vector<Item> items;
    std::vector<float> vertices;
    for (std::size_t i = 0; i < K2::kPieces; ++i) {
        if (!(pieces.alpha[i] * opacity * 1000.0f >= 1.0f)) {
            continue;
        }
        const auto piece = static_cast<K2::Piece>(i);
        const K2::Cut cut = K2::CutFor(layout, piece, pieces.at[i]);
        if (cut.dst.Empty() || !(cut.src.Width() > 0.0f) || !(cut.src.Height() > 0.0f)) {
            continue;
        }
        const float sx = (cut.dst.x1 - cut.dst.x0) * pw / cut.src.Width();
        const float sy = (cut.dst.y1 - cut.dst.y0) * ph / cut.src.Height();
        const float ox = cut.dst.x0 * pw - cut.src.x0 * sx;
        const float oy = cut.dst.y0 * ph - cut.src.y0 * sy;
        const vk::Rect2D scissor = within(cut.dst);
        const K2::Region region = K2::RegionFor(piece);
        const float share = piece == K2::Piece::Boss ? std::min(pieces.alpha[i], 1.0f) : 1.0f;
        for (std::size_t n = 0; n < sprites.size(); ++n) {
            const KiuHud2Draws::Sprite& sp = sprites[n];
            if (sp.region != region || !sp.plain || !draws.Keep(sp) ||
                sp.set >= kiu_hud2_sets.size()) {
                continue;
            }
            for (u32 k = 0; k < 4; ++k) {
                // The hearts' card (white at 0.8: grey over a dark sky) opaque, its rim as it is
                // (the texture's alpha); the marks and numbers on it as the game has them.
                // A boss's card in its own colours (dimmed behind the talk by the game), by its share.
                const u32 color =
                    (region == K2::Region::Hearts && sp.quad.color[k] == K2::kHeartsCard) ||
                            region == K2::Region::Boss
                        ? 0xFFFFFFFFu
                        : sp.quad.color[k];
                vertices.push_back(ox + sp.quad.x[k] * sx);
                vertices.push_back(oy + sp.quad.y[k] * sy);
                vertices.push_back(sp.quad.u[k]);
                vertices.push_back(sp.quad.v[k]);
                for (u32 c = 0; c < 4; ++c) {
                    float f = static_cast<float>(color >> (8 * c) & 0xFF) / 255.0f;
                    vertices.push_back(c == 3 ? f * opacity * share : f); // HUD Opacity
                }
            }
            items.push_back({kiu_hud2_sets[sp.set], sp.tev, scissor,
                             static_cast<u32>(vertices.size() / KiuTalkPass::kFloats) - 4, 4});
        }
    }
    // AzaharVR: what is at work, a strip for each of its sheets.
    if (const auto& to = layout.effects; !to.Empty()) {
        namespace KE = VideoCore::KiuEffects;
        KE::List work = KE::g_live.Get();
        work.count = std::min(work.count, layout.effects_count);
        const KE::Quads quads = KE::Draw(work, layout.effects_columns);
        const float sx = to.Width() * pw / std::max(KE::Wide(layout.effects_columns), 1.0f);
        const float sy = to.Height() * ph /
                         std::max(KE::High(KE::RowsOf(layout.effects_count,
                                                      layout.effects_columns)),
                                  1.0f);
        const float ox = to.x0 * pw, oy = to.y0 * ph;
        const auto put = [&](const std::vector<KE::Quad>& from, u32 sheet) {
            if (from.empty() || sheet >= kiu_hud2_sets.size()) {
                return;
            }
            const u32 first = static_cast<u32>(vertices.size() / KiuTalkPass::kFloats);
            for (const KE::Quad& q : from) {
                const auto corner = [&](float x, float y, float u, float v) {
                    vertices.insert(vertices.end(),
                                    {ox + x * sx, oy + y * sy, u, v, q.color[0], q.color[1],
                                     q.color[2], q.color[3] * opacity});
                };
                if (vertices.size() / KiuTalkPass::kFloats != first) {
                    std::array<float, KiuTalkPass::kFloats> last;
                    std::copy(vertices.end() - KiuTalkPass::kFloats, vertices.end(), last.begin());
                    vertices.insert(vertices.end(), last.begin(), last.end());
                    corner(q.x0, q.y0, q.u0, q.v0);
                }
                corner(q.x0, q.y0, q.u0, q.v0);
                corner(q.x1, q.y0, q.u1, q.v0);
                corner(q.x0, q.y1, q.u0, q.v1);
                corner(q.x1, q.y1, q.u1, q.v1);
            }
            items.push_back({kiu_hud2_sets[sheet], static_cast<int>(VideoCore::KiuTalk::Tev::Plain),
                             within({0.0f, 0.0f, 1.0f, 1.0f}), first,
                             static_cast<u32>(vertices.size() / KiuTalkPass::kFloats) - first});
        };
        put(quads.icons, draws.IconSheet());
        put(quads.ailments, draws.AilmentSheet());
        put(quads.rest, draws.DigitSheet());
    }
    if (items.empty()) {
        return;
    }
    constexpr u32 kStride = sizeof(float) * KiuTalkPass::kFloats;
    const u64 size = vertices.size() * sizeof(float);
    auto [data, offset, invalidate] = vertex_buffer.Map(size, kStride);
    std::memcpy(data, vertices.data(), size);
    vertex_buffer.Commit(size);

    PresentUniformData info = draw_info;
    // clang-format off
    info.modelview = {2.f / pw, 0.f,      0.f, -1.f,
                      0.f,      2.f / ph, 0.f, -1.f,
                      0.f,      0.f,      1.f,  0.f,
                      0.f,      0.f,      0.f,  1.f};
    // clang-format on
    info.screen_id_l = static_cast<int>(VideoCore::KiuTalk::Tev::Plain);
    const vk::Viewport viewport = {
        .x = part_x,
        .y = part_y,
        .width = pw,
        .height = ph,
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    scheduler.Record([this, viewport, pipeline = kiu_hud2_pass->Over()](vk::CommandBuffer cmdbuf) {
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
        cmdbuf.setViewport(0, viewport);
        cmdbuf.bindVertexBuffers(0, vertex_buffer.Handle(), {0});
    });
    for (const Item& item : items) {
        const u32 first = static_cast<u32>(offset / kStride) + item.first;
        info.screen_id_l = item.tev;
        scheduler.Record([this, first, info, count = item.count, scissor = item.scissor,
                          set = item.set](vk::CommandBuffer cmdbuf) {
            cmdbuf.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *present_pipeline_layout,
                                      0, set, {});
            cmdbuf.setScissor(0, scissor);
            cmdbuf.pushConstants(*present_pipeline_layout,
                                 vk::ShaderStageFlagBits::eFragment |
                                     vk::ShaderStageFlagBits::eVertex,
                                 0, sizeof(info), &info);
            cmdbuf.draw(count, 1, first, 0);
        });
    }
}

} // namespace Vulkan

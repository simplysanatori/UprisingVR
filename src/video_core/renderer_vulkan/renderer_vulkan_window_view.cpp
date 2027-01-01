// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The window's picture turned, or once for each eye (core/frontend/window_view.h), in place of
// DrawScreens' own drawing: the screens, and over them a program's one screen's parts, for each eye
// where its picture lies. Red and cyan lets each eye's draws at their own colours of the window,
// alternate rows at every other row. Azahar VR never comes here.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "common/frame_flat.h"
#include "common/settings.h"
#include "video_core/renderer_vulkan/renderer_vulkan.h"

namespace Vulkan {

namespace {

/// The texture's colour, opaque (vk_kiu_talk.cpp).
constexpr int kTevPicture = 7, kTevSharpPicture = 10;

using Eye = KiuTalkPass::Eye;

Eye PassOf(Layout::EyesShown eyes, int index) {
    switch (eyes) {
    case Layout::EyesShown::RedCyan:
        return index == 0 ? Eye::Red : Eye::Cyan;
    case Layout::EyesShown::Rows:
        return Eye::Rows;
    default:
        return Eye::Whole;
    }
}

std::array<f32, 16> Through(const std::array<f32, 16>& m, const Layout::Place& place) {
    // The same in clip space, where the middle is 0 and the edges are 1 away.
    const std::array<std::array<float, 3>, 2> p{place.x, place.y};
    std::array<f32, 16> out = m;
    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t i = 0; i < 4; ++i) {
            out[row * 4 + i] = p[row][0] * m[i] + p[row][1] * m[4 + i];
        }
        out[row * 4 + 3] += p[row][0] + p[row][1] + 2.0f * p[row][2] - 1.0f;
    }
    return out;
}

} // namespace

void RendererVulkan::ViewPlace::Apply(std::array<f32, 16>& modelview, vk::Viewport& viewport,
                                      vk::Rect2D& scissor, float width, float height) const {
    modelview = Through(modelview, place);
    const auto a = place.At(static_cast<float>(scissor.offset.x) / width,
                            static_cast<float>(scissor.offset.y) / height);
    const auto b = place.At(
        (static_cast<float>(scissor.offset.x) + static_cast<float>(scissor.extent.width)) / width,
        (static_cast<float>(scissor.offset.y) + static_cast<float>(scissor.extent.height)) /
            height);
    const auto span = [](float from, float to, float size) {
        const float low = std::clamp(std::min(from, to), 0.0f, 1.0f) * size;
        const float high = std::clamp(std::max(from, to), 0.0f, 1.0f) * size;
        const s32 at = static_cast<s32>(std::lround(low));
        return std::pair{
            at, static_cast<u32>(std::max<s32>(static_cast<s32>(std::lround(high)) - at, 0))};
    };
    const auto [x, w] = span(a.first, b.first, frame_width);
    const auto [y, h] = span(a.second, b.second, frame_height);
    scissor = vk::Rect2D{{x, y}, {w, h}};
    viewport.width = frame_width;
    viewport.height = frame_height;
}

void RendererVulkan::PrepareView() {
    const auto sampler = present_samplers[!Settings::values.filter_mode.GetValue()];
    for (std::size_t i = 0; i < screen_infos.size(); ++i) {
        view_sets[i] = present_heap.Commit();
        for (u32 index = 0; index < screen_infos.size(); index++) {
            update_queue.AddImageSampler(view_sets[i], 0, index, screen_infos[i].image_view,
                                         sampler);
        }
    }
}

void RendererVulkan::DrawView(const Layout::FramebufferLayout& layout, bool one_screen) {
    const auto& view = layout.view;
    const float width = static_cast<float>(layout.width),
                height = static_cast<float>(layout.height);

    struct Screen {
        u32 first; ///< vertex; the right eye's are after the left's
        bool top;
    };
    std::array<Screen, 3> screens;
    std::size_t count = 0;
    const auto add = [&](const Common::Rectangle<u32>& at, bool top) {
        const float x0 = static_cast<float>(at.left), x1 = static_cast<float>(at.right);
        const float y0 = static_cast<float>(at.top), y1 = static_cast<float>(at.bottom);
        std::array<std::array<float, 4 * KiuTalkPass::kFloats>, 2> vertices;
        for (std::size_t eye = 0; eye < 2; ++eye) {
            const auto& t = screen_infos[top ? eye : 2].texcoords;
            vertices[eye] = {x0, y0, t.bottom, t.left,  1.0f, 1.0f, 1.0f, 1.0f, //
                             x1, y0, t.bottom, t.right, 1.0f, 1.0f, 1.0f, 1.0f, //
                             x0, y1, t.top,    t.left,  1.0f, 1.0f, 1.0f, 1.0f, //
                             x1, y1, t.top,    t.right, 1.0f, 1.0f, 1.0f, 1.0f};
        }
        constexpr u32 kStride = sizeof(float) * KiuTalkPass::kFloats;
        auto [data, offset, invalidate] = vertex_buffer.Map(sizeof(vertices), kStride);
        std::memcpy(data, vertices.data(), sizeof(vertices));
        vertex_buffer.Commit(sizeof(vertices));
        screens[count++] = {static_cast<u32>(offset / kStride), top};
    };
    const bool swapped = Settings::WindowSwapScreen();
    if (swapped && layout.bottom_screen_enabled) {
        add(layout.bottom_screen, false);
    }
    if (layout.top_screen_enabled) {
        add(layout.top_screen, true);
    }
    if (!swapped && layout.bottom_screen_enabled) {
        add(layout.bottom_screen, false);
    }
    if (layout.additional_screen_enabled) {
        add(layout.additional_screen, !layout.additional_screen_is_bottom);
    }

    for (int index = 0; index < view.Eyes(); ++index) {
        const int eye = view.eyes == Layout::EyesShown::One
                            ? static_cast<int>(Settings::values.mono_render_option.GetValue())
                            : Layout::EyeOf(view, index);
        auto& pass = view_passes[static_cast<std::size_t>(PassOf(view.eyes, index))];
        if (!pass) {
            pass = std::make_unique<KiuTalkPass>(instance, main_present_window.Renderpass(),
                                                 *present_pipeline_layout, false,
                                                 PassOf(view.eyes, index));
        }
        const ViewPlace place{Layout::PlaceOf(view, view.Places() == 2 ? index : 0),
                              static_cast<float>(layout.FrameWidth()),
                              static_cast<float>(layout.FrameHeight()), pass->Over()};
        draw_info.o_resolution = {static_cast<float>(index), 0.0f, 0.0f, 0.0f}; // Rows'
        PresentUniformData info = draw_info;
        // clang-format off
        info.modelview = {2.0f / width, 0.0f,          0.0f, -1.0f,
                          0.0f,         2.0f / height, 0.0f, -1.0f,
                          0.0f,         0.0f,          1.0f,  0.0f,
                          0.0f,         0.0f,          0.0f,  1.0f};
        // clang-format on
        info.i_resolution = {};
        info.screen_id_l = view.sharp ? kTevSharpPicture : kTevPicture;
        vk::Viewport viewport{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        vk::Rect2D scissor{{0, 0}, {layout.width, layout.height}};
        place.Apply(info.modelview, viewport, scissor, width, height);
        scheduler.Record([this, info, viewport, scissor, screens, count, eye, sets = view_sets,
                          pipeline = place.pipeline](vk::CommandBuffer cmdbuf) {
            cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
            cmdbuf.setViewport(0, viewport);
            cmdbuf.setScissor(0, scissor);
            cmdbuf.bindVertexBuffers(0, vertex_buffer.Handle(), {0});
            cmdbuf.pushConstants(*present_pipeline_layout,
                                 vk::ShaderStageFlagBits::eFragment |
                                     vk::ShaderStageFlagBits::eVertex,
                                 0, sizeof(info), &info);
            for (std::size_t i = 0; i < count; ++i) {
                cmdbuf.bindDescriptorSets(
                    vk::PipelineBindPoint::eGraphics, *present_pipeline_layout, 0,
                    sets[screens[i].top ? static_cast<std::size_t>(eye) : 2], {});
                cmdbuf.draw(4, 1, screens[i].first + 4 * static_cast<u32>(eye), 0);
            }
        });
        if (one_screen && !kiu_one_screen.draws.empty()) {
            const auto& top = layout.top_screen;
            DrawKiuOneScreen(eye,
                             {static_cast<float>(top.left), static_cast<float>(top.top),
                              static_cast<float>(top.right), static_cast<float>(top.bottom)},
                             width, height, 0.0f, &place);
        }
    }
    draw_info.o_resolution = {};
}

} // namespace Vulkan

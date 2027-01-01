// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// vk_kiu_menu.h.

#include <cmath>
#include <utility>

#include "video_core/pica/regs_internal.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_kiu_menu.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {

namespace KM = VideoCore::KiuMenu;

const Framebuffer* KiuMenuLayer::Begin(TextureRuntime& runtime, u32 scale, u8 samples,
                                       bool is_greater, Layer layer) {
    Picture& p = pictures[next];
    const auto params_of = [&](VideoCore::PixelFormat format) {
        VideoCore::SurfaceParams params;
        params.width = params.stride = static_cast<u32>(KM::kHigh);
        params.height = static_cast<u32>(std::lround(KM::kTopWide * p.wide));
        params.res_scale = static_cast<u16>(p.scale);
        params.sample_count = p.samples;
        params.texture_type = VideoCore::TextureType::Texture2D;
        params.pixel_format = format;
        params.UpdateParams();
        return params;
    };
    const auto clear_color = [&](Layer of) {
        if (!p.color[of]) {
            p.color[of] =
                std::make_unique<Surface>(runtime, params_of(VideoCore::PixelFormat::RGBA8));
            p.framebuffer[of] = std::make_unique<Framebuffer>(
                runtime, VideoCore::FramebufferParams{}, p.color[of].get(), p.depth.get());
        }
        VideoCore::TextureClear clear{};
        clear.texture_rect = p.color[of]->GetScaledRect();
        clear.value.color = {0.0f, 0.0f, 0.0f, 1.0f};
        runtime.ClearTexture(*p.color[of], clear);
    };
    if (!open) {
        const std::shared_ptr<const KM::Table> table = KM::g_live.Get();
        if (!table) {
            return nullptr;
        }
        if (!p.depth || p.wide != table->wide || p.scale != scale || p.samples != samples) {
            runtime.GetScheduler().Finish(); // the old one may be in use
            p = {};
            p.wide = table->wide;
            p.scale = scale;
            p.samples = samples;
            p.depth = std::make_unique<Surface>(runtime, params_of(VideoCore::PixelFormat::D24S8));
        }
        p.has_other = false;
        begun = {};
        clear_color(First); // shown whether or not something is in them
        clear_color(Bottom);
        open = true;
    }
    if (!std::exchange(begun[layer], true)) {
        if (layer == Other) {
            clear_color(Other);
            p.has_other = true;
        }
        greater = is_greater;
        ClearDepth(runtime);
    }
    p.first_is_right = first_eye == 1;
    return p.framebuffer[layer].get();
}

void KiuMenuLayer::ClearDepth(TextureRuntime& runtime) {
    Surface& depth = *pictures[next].depth;
    VideoCore::TextureClear clear{};
    clear.texture_rect = depth.GetScaledRect();
    clear.value.depth = greater ? 0.0f : 1.0f;
    clear.value.stencil = 0;
    runtime.ClearTexture(depth, clear);
}

void KiuMenuLayer::Done() {
    top_address = 0;
    shown = std::exchange(open, false);
    if (shown) {
        next = 1 - next;
        KM::g_live.SetShapes(std::make_shared<const std::vector<KM::Shape>>(shapes));
    } else {
        KM::g_live.SetShapes(nullptr);
    }
    shapes.clear();
}

void KiuMenuLayer::Reset() {
    open = shown = false;
    top_address = 0;
    shapes.clear();
}

KiuMenuLayer::ByColor KiuMenuLayer::CoverByColor(Pica::RegsInternal& regs, bool pale) {
    using R = Pica::FramebufferRegs;
    using Op = Pica::TexturingRegs::TevStageConfig::Operation;
    const auto& m = regs.framebuffer.output_merger;
    auto& last = regs.texturing.tev_stage5;
    if (m.alphablend_enable == 0 || m.alpha_test.enable != 0 ||
        m.alpha_blending.blend_equation_rgb != R::BlendEquation::ReverseSubtract ||
        m.alpha_blending.factor_source_rgb != R::BlendFactor::SourceAlpha ||
        m.alpha_blending.factor_dest_rgb != R::BlendFactor::One || last.sources_raw != 0x0FFF0FFF ||
        last.modifiers_raw != 0 || last.ops_raw != 0 || last.scales_raw != 0) {
        return ByColor::No;
    }
    if (pale) { // it takes white less the sheet's: the sheet's own
        last.color_modifier1.Assign(
            Pica::TexturingRegs::TevStageConfig::ColorModifier::OneMinusSourceColor);
        return ByColor::Pale;
    }
    // Its input is the previous stage's everywhere: colour times alpha, alpha times red.
    last.color_modifier2.Assign(Pica::TexturingRegs::TevStageConfig::ColorModifier::SourceAlpha);
    last.alpha_modifier2.Assign(Pica::TexturingRegs::TevStageConfig::AlphaModifier::SourceRed);
    last.color_op.Assign(Op::Modulate);
    last.alpha_op.Assign(Op::Modulate);
    return ByColor::Taken;
}

void KiuMenuLayer::FadeOver(BlendingState& b) {
    b.src_color_blend_factor.Assign(Pica::FramebufferRegs::BlendFactor::OneMinusDestAlpha);
}

void KiuMenuLayer::Darken(BlendingState& b, bool behind) {
    using F = Pica::FramebufferRegs::BlendFactor;
    using E = Pica::FramebufferRegs::BlendEquation;
    b.blend_enable = 1;
    b.color_blend_eq.Assign(E::Add);
    b.src_color_blend_factor.Assign(F::Zero);
    b.dst_color_blend_factor.Assign(F::ConstantAlpha);
    b.alpha_blend_eq.Assign(E::Add);
    b.src_alpha_blend_factor.Assign(F::Zero);
    b.dst_alpha_blend_factor.Assign(behind ? F::ConstantAlpha : F::One);
    b.color_write_mask = 0xF;
}

void KiuMenuLayer::SeeThrough(BlendingState& b, ByColor by_color) {
    using F = Pica::FramebufferRegs::BlendFactor;
    using E = Pica::FramebufferRegs::BlendEquation;
    if (b.blend_enable == 0) {
        b.blend_enable = 1;
        b.color_blend_eq.Assign(E::Add);
        b.src_color_blend_factor.Assign(F::One);
        b.dst_color_blend_factor.Assign(F::Zero);
    }
    if (by_color == ByColor::Pale) {
        b.color_blend_eq.Assign(E::Add);
        b.dst_color_blend_factor.Assign(F::OneMinusSourceAlpha);
    }
    // Taken from what is there, it is as good as black over it, as far as CoverByColor says.
    const bool takes = b.color_blend_eq.Value() == E::ReverseSubtract;
    const F behind = [&] {
        switch (b.dst_color_blend_factor.Value()) {
        case F::One:
            return takes ? F::OneMinusSourceAlpha : F::One;
        case F::Zero:
        case F::SourceAlpha:
        case F::ConstantAlpha:
        case F::OneMinusConstantAlpha:
            return b.dst_color_blend_factor.Value();
        default:
            return F::OneMinusSourceAlpha;
        }
    }();
    if (by_color == ByColor::Taken) {
        b.src_color_blend_factor.Assign(F::One); // the alpha is in it
    }
    b.alpha_blend_eq.Assign(E::Add);
    b.src_alpha_blend_factor.Assign(F::Zero);
    b.dst_alpha_blend_factor.Assign(behind);
    if ((b.color_write_mask & 7) != 0) {
        b.color_write_mask |= 8;
    }
}

} // namespace Vulkan

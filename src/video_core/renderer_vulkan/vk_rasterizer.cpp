// Copyright 2023-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <chrono>
#include <cstdlib>
#include "common/alignment.h"
#include "common/frame_way.h" // AzaharVR
#include "common/literals.h"
#include "common/logging/log.h"
#include "common/math_util.h"
#include "common/microprofile.h"
#include "common/settings.h"
#include "common/stall_telemetry.h" // AzaharFrame flash3
#include "core/core.h"
#include "core/loader/loader.h"
#include "core/memory.h"
#include "video_core/pica/pica_core.h"
#include "video_core/draw_savings.h" // AzaharVR
#include "video_core/kiu_view_tap.h" // AzaharFrame kiuvr
#include "video_core/vr_immersive.h" // AzaharFrame oot
#include "video_core/renderer_vulkan/pica_to_vk.h"
#include "video_core/renderer_vulkan/renderer_vulkan.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#include "video_core/vr_depth_shift.h" // Next-gen 3D
#include "video_core/vr_hud_spacing.h" // Next-gen 3D: HUD Depth
#include "video_core/kiu_hud2.h" // AzaharFrame kiuhud2
#include "video_core/kiu_hud_apart.h" // AzaharVR
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture/texture_decode.h"

namespace Vulkan {

namespace {

MICROPROFILE_DEFINE(Vulkan_VS, "Vulkan", "Vertex Shader Setup", MP_RGB(192, 128, 128));
MICROPROFILE_DEFINE(Vulkan_GS, "Vulkan", "Geometry Shader Setup", MP_RGB(128, 192, 128));
MICROPROFILE_DEFINE(Vulkan_Drawing, "Vulkan", "Drawing", MP_RGB(128, 128, 192));

using TriangleTopology = Pica::PipelineRegs::TriangleTopology;
using VideoCore::SurfaceType;

using namespace Common::Literals;
using namespace Pica::Shader::Generator;

constexpr u64 STREAM_BUFFER_SIZE = 64_MiB;
constexpr u64 UNIFORM_BUFFER_SIZE = 8_MiB;
constexpr u64 TEXTURE_BUFFER_SIZE = 2_MiB;

constexpr vk::BufferUsageFlags BUFFER_USAGE =
    vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eIndexBuffer;

struct DrawParams {
    u32 vertex_count;
    s32 vertex_offset;
    u32 binding_count;
    std::array<u32, 16> bindings;
    bool is_indexed;
};

[[nodiscard]] u64 TextureBufferSize(const Instance& instance) {
    // Use the smallest texel size from the texel views
    // which corresponds to eR32G32Sfloat
    const u64 max_size = instance.MaxTexelBufferElements() * 8;
    return std::min(max_size, TEXTURE_BUFFER_SIZE);
}

} // Anonymous namespace

RasterizerVulkan::RasterizerVulkan(Memory::MemorySystem& memory, Pica::PicaCore& pica,
                                   VideoCore::CustomTexManager& custom_tex_manager,
                                   VideoCore::RendererBase& renderer,
                                   Frontend::EmuWindow& emu_window, const Instance& instance,
                                   Scheduler& scheduler, RenderManager& renderpass_cache,
                                   DescriptorUpdateQueue& update_queue_, u32 image_count)
    : RasterizerAccelerated{memory, pica}, instance{instance}, scheduler{scheduler},
      renderpass_cache{renderpass_cache}, update_queue{update_queue_},
      pipeline_cache{instance, scheduler, renderpass_cache, update_queue},
      runtime{instance, scheduler, renderpass_cache, update_queue, image_count},
      res_cache{memory, custom_tex_manager, runtime, regs, renderer},
      stream_buffer{instance, scheduler, BUFFER_USAGE, STREAM_BUFFER_SIZE},
      uniform_buffer{instance, scheduler, vk::BufferUsageFlagBits::eUniformBuffer,
                     UNIFORM_BUFFER_SIZE},
      texture_buffer{instance, scheduler, vk::BufferUsageFlagBits::eUniformTexelBuffer,
                     TextureBufferSize(instance)},
      texture_lf_buffer{instance, scheduler, vk::BufferUsageFlagBits::eUniformTexelBuffer,
                        TextureBufferSize(instance)},
      async_shaders{Settings::values.async_shader_compilation.GetValue()},
      kiu_hud_fade{instance, scheduler, renderpass_cache, update_queue}, // AzaharFrame kiuhs3a
      kiu_sky_sampler{instance, scheduler, renderpass_cache}, // AzaharVR
      kiu_sky_textures{instance, scheduler, renderpass_cache} { // AzaharVR

    vertex_buffers.fill(stream_buffer.Handle());

    // Query uniform buffer alignment.
    uniform_buffer_alignment = instance.UniformMinAlignment();
    uniform_size_aligned_vs_pica =
        Common::AlignUp<u32>(sizeof(VSPicaUniformData), uniform_buffer_alignment);
    uniform_size_aligned_vs = Common::AlignUp<u32>(sizeof(VSUniformData), uniform_buffer_alignment);
    uniform_size_aligned_fs = Common::AlignUp<u32>(sizeof(FSUniformData), uniform_buffer_alignment);

    // Define vertex layout for software shaders
    MakeSoftwareVertexLayout();
    pipeline_info.state.vertex_layout = software_layout;

    const vk::Device device = instance.GetDevice();
    texture_lf_view = device.createBufferViewUnique({
        .buffer = texture_lf_buffer.Handle(),
        .format = vk::Format::eR32G32Sfloat,
        .offset = 0,
        .range = VK_WHOLE_SIZE,
    });
    texture_rg_view = device.createBufferViewUnique({
        .buffer = texture_buffer.Handle(),
        .format = vk::Format::eR32G32Sfloat,
        .offset = 0,
        .range = VK_WHOLE_SIZE,
    });
    texture_rgba_view = device.createBufferViewUnique({
        .buffer = texture_buffer.Handle(),
        .format = vk::Format::eR32G32B32A32Sfloat,
        .offset = 0,
        .range = VK_WHOLE_SIZE,
    });

    scheduler.RegisterOnSubmit([&renderpass_cache] { // AzaharFrame gpupasses: the reason
        renderpass_cache.EndRendering(VideoCore::GpuPasses::Why::Submit);
    });

    // Prepare the static buffer descriptor set.
    const auto buffer_set = pipeline_cache.Acquire(DescriptorHeapType::Buffer);
    update_queue.AddBuffer(buffer_set, 0, uniform_buffer.Handle(), 0, sizeof(VSPicaUniformData));
    update_queue.AddBuffer(buffer_set, 1, uniform_buffer.Handle(), 0, sizeof(VSUniformData));
    update_queue.AddBuffer(buffer_set, 2, uniform_buffer.Handle(), 0, sizeof(FSUniformData));
    update_queue.AddTexelBuffer(buffer_set, 3, *texture_lf_view);
    update_queue.AddTexelBuffer(buffer_set, 4, *texture_rg_view);
    update_queue.AddTexelBuffer(buffer_set, 5, *texture_rgba_view);

    const auto texture_set = pipeline_cache.Acquire(DescriptorHeapType::Texture);
    Surface& null_surface = res_cache.GetSurface(VideoCore::NULL_SURFACE_ID);
    Sampler& null_sampler = res_cache.GetSampler(VideoCore::NULL_SAMPLER_ID);

    const vk::ImageView null_surface_view =
        instance.IsNullDescriptorSupported() ? vk::ImageView{} : null_surface.ImageView();
    const vk::ImageView null_surface_storage_view =
        instance.IsNullDescriptorSupported() ? vk::ImageView{} : null_surface.StorageView();

    // Prepare texture and utility descriptor sets.
    for (u32 i = 0; i < 4; i++) {
        update_queue.AddImageSampler(texture_set, i, 0, null_surface_view, null_sampler.Handle());
    }

    const auto utility_set = pipeline_cache.Acquire(DescriptorHeapType::Utility);
    update_queue.AddStorageImage(utility_set, 0, null_surface_storage_view);
    update_queue.AddImageSampler(utility_set, 1, 0, null_surface_view, null_sampler.Handle());
    update_queue.Flush();
}

RasterizerVulkan::~RasterizerVulkan() = default;

void RasterizerVulkan::TickFrame() {
    redrawn.Tick();        // AzaharVR
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    ++powers_tick; // AzaharFrame kiupowers
    kiu_talk.Tick(); // AzaharFrame kiutalk
    kiu_hud2.Tick(); // AzaharFrame kiuhud2
    if (!VideoCore::KiuMenu::g_live.On()) { // AzaharVR
        kiu_menu.Reset();
        kiu_question = VideoCore::KiuMenu::kLeave;
        kiu_under = {};
        kiu_dims = 0;
        VideoCore::KiuMenu::g_live.darker.store(0.0f, std::memory_order_relaxed);
    }
    scheduler.WaitWorker();
    res_cache.TickFrame();
}

void RasterizerVulkan::LoadDefaultDiskResources(
    const std::atomic_bool& stop_loading, const VideoCore::DiskResourceLoadCallback& callback) {

    u64 program_id;
    if (Core::System::GetInstance().GetAppLoader().ReadProgramId(program_id) !=
        Loader::ResultStatus::Success) {
        program_id = 0;
    }

    if (callback) {
        callback(VideoCore::LoadCallbackStage::Prepare, 0, 0, "");
    }
    LOG_INFO(Render_Vulkan, "draw savings: vr_draw_skip_copy_blend {}, vr_draw_viewport_depth {}, "
             "vr_draw_depth_only_shader {}, vr_draw_skip_black_lights {}",
             VideoCore::DrawSavings::g_skip_copy_blend.load(),
             VideoCore::DrawSavings::g_viewport_depth.load(),
             VideoCore::DrawSavings::g_depth_only_shader.load(),
             VideoCore::DrawSavings::g_skip_black_lights.load());

    pipeline_cache.SetAccurateMul(accurate_mul);
    if (pipeline_cache.LoadCacheCrashed(program_id)) {
        LOG_WARNING(Render_Vulkan,
                    "Last load of the shader cache of title_id={:016X} crashed, not loading it",
                    program_id);
    } else {
        pipeline_cache.SetProgramID(program_id);
        pipeline_cache.LoadCache(stop_loading, callback);
    }

    if (callback) {
        callback(VideoCore::LoadCallbackStage::Complete, 0, 0, "");
    }
}

void RasterizerVulkan::SyncDrawState() {
    SyncDrawUniforms();

    // SyncCullMode();
    pipeline_info.state.rasterization.cull_mode.Assign(regs.rasterizer.cull_mode);
    // If the framebuffer is flipped, request to also flip vulkan viewport
    const bool is_flipped = regs.framebuffer.framebuffer.IsFlipped();
    pipeline_info.state.rasterization.flip_viewport.Assign(is_flipped);
    // SyncBlendEnabled();
    pipeline_info.state.blending.blend_enable = regs.framebuffer.output_merger.alphablend_enable;
    // SyncBlendFuncs();
    pipeline_info.state.blending.color_blend_eq.Assign(
        regs.framebuffer.output_merger.alpha_blending.blend_equation_rgb);
    pipeline_info.state.blending.alpha_blend_eq.Assign(
        regs.framebuffer.output_merger.alpha_blending.blend_equation_a);
    pipeline_info.state.blending.src_color_blend_factor.Assign(
        regs.framebuffer.output_merger.alpha_blending.factor_source_rgb);
    pipeline_info.state.blending.dst_color_blend_factor.Assign(
        regs.framebuffer.output_merger.alpha_blending.factor_dest_rgb);
    pipeline_info.state.blending.src_alpha_blend_factor.Assign(
        regs.framebuffer.output_merger.alpha_blending.factor_source_a);
    pipeline_info.state.blending.dst_alpha_blend_factor.Assign(
        regs.framebuffer.output_merger.alpha_blending.factor_dest_a);
    // SyncBlendColor();
    const auto blend_color = PicaToVK::ColorRGBA8(regs.framebuffer.output_merger.blend_const.raw);
    if (fs_data.blend_color != blend_color) {
        fs_data.blend_color = blend_color;
        fs_data_dirty = true;
    }
    pipeline_info.dynamic_info.blend_color = regs.framebuffer.output_merger.blend_const.raw;
    // SyncLogicOp();
    // SyncColorWriteMask();
    pipeline_info.state.blending.logic_op = regs.framebuffer.output_merger.logic_op;

    const u32 color_mask = regs.framebuffer.framebuffer.allow_color_write != 0
                               ? (regs.framebuffer.output_merger.depth_color_mask >> 8) & 0xF
                               : 0;
    pipeline_info.state.blending.color_write_mask = color_mask;

    bool rgb_blend_emulation = false;
    bool alpha_blend_emulation = false;
    pipeline_cache.QueryBlendEmulation(regs, rgb_blend_emulation, alpha_blend_emulation);
    pipeline_info.state.blending.rgb_blend_emulation.Assign(rgb_blend_emulation);
    pipeline_info.state.blending.alpha_blend_emulation.Assign(alpha_blend_emulation);

    // SyncStencilTest();
    const auto& stencil_test = regs.framebuffer.output_merger.stencil_test;
    const bool test_enable = stencil_test.enable && regs.framebuffer.framebuffer.depth_format ==
                                                        Pica::FramebufferRegs::DepthFormat::D24S8;

    pipeline_info.state.depth_stencil.stencil_test_enable.Assign(test_enable);
    pipeline_info.state.depth_stencil.stencil_fail_op.Assign(stencil_test.action_stencil_fail);
    pipeline_info.state.depth_stencil.stencil_pass_op.Assign(stencil_test.action_depth_pass);
    pipeline_info.state.depth_stencil.stencil_depth_fail_op.Assign(stencil_test.action_depth_fail);
    pipeline_info.state.depth_stencil.stencil_compare_op.Assign(stencil_test.func);
    pipeline_info.dynamic_info.stencil_reference = stencil_test.reference_value;
    pipeline_info.dynamic_info.stencil_compare_mask = stencil_test.input_mask;
    // SyncStencilWriteMask();
    pipeline_info.dynamic_info.stencil_write_mask =
        (regs.framebuffer.framebuffer.allow_depth_stencil_write != 0)
            ? static_cast<u32>(regs.framebuffer.output_merger.stencil_test.write_mask)
            : 0;
    // SyncDepthTest();
    const bool test_enabled = regs.framebuffer.output_merger.depth_test_enable == 1 ||
                              regs.framebuffer.output_merger.depth_write_enable == 1;
    const auto compare_op = regs.framebuffer.output_merger.depth_test_enable == 1
                                ? regs.framebuffer.output_merger.depth_test_func.Value()
                                : Pica::FramebufferRegs::CompareFunc::Always;

    pipeline_info.state.depth_stencil.depth_test_enable.Assign(test_enabled);
    pipeline_info.state.depth_stencil.depth_compare_op.Assign(compare_op);
    // SyncDepthWriteMask();
    const bool write_enable = (regs.framebuffer.framebuffer.allow_depth_stencil_write != 0 &&
                               regs.framebuffer.output_merger.depth_write_enable);
    pipeline_info.state.depth_stencil.depth_write_enable.Assign(write_enable);
}

void RasterizerVulkan::SetupVertexArray() {
    const auto [vs_input_index_min, vs_input_index_max, vs_input_size] = vertex_info;
    auto [array_ptr, array_offset, invalidate] = stream_buffer.Map(vs_input_size, 16);

    /**
     * The Nintendo 3DS has 12 attribute loaders which are used to tell the GPU
     * how to interpret vertex data. The program firsts sets GPUREG_ATTR_BUF_BASE to the base
     * address containing the vertex array data. The data for each attribute loader (i) can be found
     * by adding GPUREG_ATTR_BUFi_OFFSET to the base address. Attribute loaders can be thought
     * as something analogous to Vulkan bindings. The user can store attributes in separate loaders
     * or interleave them in the same loader.
     **/
    const auto& vertex_attributes = regs.pipeline.vertex_attributes;
    const PAddr base_address = vertex_attributes.GetPhysicalBaseAddress(); // GPUREG_ATTR_BUF_BASE
    const u32 stride_alignment = instance.GetMinVertexStrideAlignment();

    VertexLayout& layout = pipeline_info.state.vertex_layout;
    layout.binding_count = 0;
    layout.attribute_count = 16;
    enable_attributes.fill(false);

    u32 buffer_offset = 0;
    for (const auto& loader : vertex_attributes.attribute_loaders) {
        if (loader.component_count == 0 || loader.byte_count == 0) {
            continue;
        }

        // Analyze the attribute loader by checking which attributes it provides
        u32 offset = 0;
        for (u32 comp = 0; comp < loader.component_count && comp < 12; comp++) {
            const u32 attribute_index = loader.GetComponent(comp);
            if (attribute_index >= 12) {
                // Attribute ids 12, to 15 signify 4, 8, 12 and 16-byte paddings respectively.
                offset = Common::AlignUp(offset, 4);
                offset += (attribute_index - 11) * 4;
                continue;
            }

            const u32 size = vertex_attributes.GetNumElements(attribute_index);
            if (size == 0) {
                continue;
            }

            offset =
                Common::AlignUp(offset, vertex_attributes.GetElementSizeInBytes(attribute_index));

            const u32 input_reg = regs.vs.GetRegisterForAttribute(attribute_index);
            const auto format = vertex_attributes.GetFormat(attribute_index);

            VertexAttribute& attribute = layout.attributes[input_reg];
            attribute.binding.Assign(layout.binding_count);
            attribute.location.Assign(input_reg);
            attribute.offset.Assign(offset);
            attribute.type.Assign(format);
            attribute.size.Assign(size);

            enable_attributes[input_reg] = true;
            offset += vertex_attributes.GetStride(attribute_index);
        }

        const PAddr data_addr =
            base_address + loader.data_offset + (vs_input_index_min * loader.byte_count);
        const u32 vertex_num = vs_input_index_max - vs_input_index_min + 1;
        u32 data_size = loader.byte_count * vertex_num;
        const VideoCore::GpuPasses::ReadbackTally::Scope why{"vertices"}; // AzaharFrame gpumerge
        res_cache.FlushRegion(data_addr, data_size);

        const MemoryRef src_ref = memory.GetPhysicalRef(data_addr);
        if (src_ref.GetSize() < data_size) {
            LOG_ERROR(Render_Vulkan,
                      "Vertex buffer size {} exceeds available space {} at address {:#016X}",
                      data_size, src_ref.GetSize(), data_addr);
        }

        const u8* src_ptr = src_ref.GetPtr();
        u8* dst_ptr = array_ptr + buffer_offset;

        // Align stride up if required by Vulkan implementation.
        const u32 aligned_stride =
            Common::AlignUp(static_cast<u32>(loader.byte_count), stride_alignment);
        if (aligned_stride == loader.byte_count) {
            std::memcpy(dst_ptr, src_ptr, data_size);
        } else {
            for (std::size_t vertex = 0; vertex < vertex_num; vertex++) {
                std::memcpy(dst_ptr + vertex * aligned_stride, src_ptr + vertex * loader.byte_count,
                            loader.byte_count);
            }
        }

        // Create the binding associated with this loader
        VertexBinding& binding = layout.bindings[layout.binding_count];
        binding.binding.Assign(layout.binding_count);
        binding.fixed.Assign(0);
        // Will be adjusted on pipeline build, to keep the info transferable.
        binding.byte_count.Assign(loader.byte_count);

        // Keep track of the binding offsets so we can bind the vertex buffer later
        binding_sizes[layout.binding_count] = aligned_stride * vertex_num; // AzaharVR: kiu_sky.h
        binding_offsets[layout.binding_count++] = static_cast<u32>(array_offset + buffer_offset);
        buffer_offset += Common::AlignUp(aligned_stride * vertex_num, 4);
    }

    stream_buffer.Commit(buffer_offset);

    // Assign the rest of the attributes to the last binding
    SetupFixedAttribs();
}

void RasterizerVulkan::SetupFixedAttribs() {
    const auto& vertex_attributes = regs.pipeline.vertex_attributes;
    VertexLayout& layout = pipeline_info.state.vertex_layout;

    auto [fixed_ptr, fixed_offset, _] = stream_buffer.Map(16 * sizeof(Common::Vec4f), 0);
    binding_offsets[layout.binding_count] = static_cast<u32>(fixed_offset);

    // Reserve the last binding for fixed and default attributes
    // Place the default attrib at offset zero for easy access
    static const Common::Vec4f default_attrib{0.f, 0.f, 0.f, 1.f};
    std::memcpy(fixed_ptr, default_attrib.AsArray(), sizeof(Common::Vec4f));

    // Find all fixed attributes and assign them to the last binding
    u32 offset = sizeof(Common::Vec4f);
    for (std::size_t i = 0; i < 16; i++) {
        if (vertex_attributes.IsDefaultAttribute(i)) {
            const u32 reg = regs.vs.GetRegisterForAttribute(i);
            if (!enable_attributes[reg]) {
                const auto& attr = pica.input_default_attributes[i];
                const std::array data = {attr.x.ToFloat32(), attr.y.ToFloat32(), attr.z.ToFloat32(),
                                         attr.w.ToFloat32()};

                const u32 data_size = sizeof(float) * static_cast<u32>(data.size());
                std::memcpy(fixed_ptr + offset, data.data(), data_size);

                VertexAttribute& attribute = layout.attributes[reg];
                attribute.binding.Assign(layout.binding_count);
                attribute.location.Assign(reg);
                attribute.offset.Assign(offset);
                attribute.type.Assign(Pica::PipelineRegs::VertexAttributeFormat::FLOAT);
                attribute.size.Assign(4);

                offset += data_size;
                enable_attributes[reg] = true;
            }
        }
    }

    // Loop one more time to find unused attributes and assign them to the default one
    // If the attribute is just disabled, shove the default attribute to avoid
    // errors if the shader ever decides to use it.
    for (u32 i = 0; i < 16; i++) {
        if (!enable_attributes[i]) {
            VertexAttribute& attribute = layout.attributes[i];
            attribute.binding.Assign(layout.binding_count);
            attribute.location.Assign(i);
            attribute.offset.Assign(0);
            attribute.type.Assign(Pica::PipelineRegs::VertexAttributeFormat::FLOAT);
            attribute.size.Assign(4);
        }
    }

    // Define the fixed+default binding
    binding_sizes[layout.binding_count] = offset; // AzaharVR: kiu_sky.h
    VertexBinding& binding = layout.bindings[layout.binding_count];
    binding.binding.Assign(layout.binding_count++);
    binding.fixed.Assign(1);
    binding.byte_count.Assign(offset);

    stream_buffer.Commit(offset);
}

bool RasterizerVulkan::SetupVertexShader() {
    MICROPROFILE_SCOPE(Vulkan_VS);
    return pipeline_cache.UseProgrammableVertexShader(regs, pica.vs_setup,
                                                      pipeline_info.state.vertex_layout);
}

bool RasterizerVulkan::SetupGeometryShader() {
    MICROPROFILE_SCOPE(Vulkan_GS);

    if (regs.pipeline.use_gs != Pica::PipelineRegs::UseGS::No) {
        LOG_ERROR(Render_Vulkan, "Accelerate draw doesn't support geometry shader");
        return false;
    }

    // Enable the quaternion fix-up geometry-shader only if we are actually doing per-fragment
    // lighting and care about proper quaternions. Otherwise just use standard vertex+fragment
    // shaders. We also don't need a geometry shader if the barycentric extension is supported,
    // but that will be decided later as the GS config needs to be cached anyways.
    if (regs.lighting.disable) {
        pipeline_cache.UseTrivialGeometryShader();
        return true;
    }

    return pipeline_cache.UseFixedGeometryShader(regs);
}

bool RasterizerVulkan::AccelerateDrawBatch(bool is_indexed) {
    if (IsKiuFilmPicture()) { // AzaharVR
        return false;
    }
    if (VideoCore::KiuOneScreen::g_on.load(std::memory_order_relaxed) &&
        (MayBeKiuFade() || IsKiuSubtitle())) { // both are noted
        return false; // AzaharVR: a battle on one screen
    }
    if (VideoCore::KiuMenu::g_live.On()) { // AzaharVR: a menu on one screen
        int part = 0;
        const KiuMenuAs as = AsKiuMenu(part);
        if (as != KiuMenuAs::Game) {
            return as == KiuMenuAs::Drop;
        }
    }
    if (AsKiuFilm() != KiuFilm::Game) { // AzaharVR
        return false;
    }
    // AzaharFrame kiu131: Reticle Size scales it on the CPU; kiu140: the HUD, the cloud sheets
    if (ReticleDraw() || ScopeMaskDraw() || HudDraw() != VideoCore::KiuHud::As::Not ||
        HudCensusDraw() ||
        (is_indexed && SheetDraw())) {
        return false;
    }
    if (regs.pipeline.use_gs != Pica::PipelineRegs::UseGS::No) {
        if (regs.pipeline.gs_config.mode != Pica::PipelineRegs::GSMode::Point) {
            return false;
        }
        if (regs.pipeline.triangle_topology != Pica::PipelineRegs::TriangleTopology::Shader) {
            return false;
        }
    }

    pipeline_info.state.rasterization.topology.Assign(regs.pipeline.triangle_topology);
    if (regs.pipeline.triangle_topology == TriangleTopology::Fan &&
        !instance.IsTriangleFanSupported()) {
        LOG_DEBUG(Render_Vulkan,
                  "Skipping accelerated draw with unsupported triangle fan topology");
        return false;
    }

    // Vertex data setup might involve scheduler flushes so perform it
    // early to avoid invalidating our state in the middle of the draw.
    vertex_info = AnalyzeVertexArray(is_indexed, instance.GetMinVertexStrideAlignment());
    if (vertex_info.Invalid()) {
        // Do not draw anything if the vertex array is invalid.
        return true;
    }
    SetupVertexArray();

    if (!SetupVertexShader()) {
        return false;
    }
    if (!SetupGeometryShader()) {
        return false;
    }

    return Draw(true, is_indexed);
}

bool RasterizerVulkan::MayLeaveOut() const {
    const auto& fb = regs.framebuffer.framebuffer;
    return VideoCore::Redrawn::g_on.load(std::memory_order_relaxed) &&
           redrawn.DrawnAgain(fb.GetColorBufferPhysicalAddress(),
                              fb.GetWidth() * fb.GetHeight() *
                                  Pica::FramebufferRegs::BytesPerColorPixel(fb.color_format));
}

bool RasterizerVulkan::AccelerateDrawBatchInternal(bool is_indexed) {
    draw_recorded = false; // AzaharVR: kiu_sky.h
    if (is_indexed) {
        SetupIndexArray();
    }

    const auto side = [](u32 half) { return Pica::f24::FromRaw(half).ToFloat32() * 2.0f; };
    const bool text = VideoCore::KiuHud::g_text_waits.load(std::memory_order_relaxed) && // AzaharVR
                      VideoCore::KiuHud::IsTextTarget(side(regs.rasterizer.viewport_size_x),
                                                      side(regs.rasterizer.viewport_size_y));
    const bool wait_built =
        !async_shaders || text || (regs.pipeline.num_vertices <= 6 && !MayLeaveOut());
    if (!pipeline_cache.BindPipeline(pipeline_info, wait_built)) {
        // AzaharFrame flash3: counted for the XR thread's per-second line
        Common::StallTelemetry::Get().draws_skipped.fetch_add(1, std::memory_order_relaxed);
        return true;
    }

    const DrawParams params = {
        .vertex_count = regs.pipeline.num_vertices,
        .vertex_offset = -static_cast<s32>(vertex_info.vs_input_index_min),
        .binding_count = pipeline_info.state.vertex_layout.binding_count,
        .bindings = binding_offsets,
        .is_indexed = is_indexed,
    };

    draw_recorded = true; // AzaharVR: kiu_sky.h
    eye_draw = {.valid = true,
                .software = false,
                .is_indexed = params.is_indexed,
                .vertex_count = params.vertex_count,
                .vertex_offset = params.vertex_offset,
                .binding_count = params.binding_count,
                .bindings = params.bindings}; // Next-gen 3D
    scheduler.Record([this, params](vk::CommandBuffer cmdbuf) {
        std::array<vk::DeviceSize, 16> offsets;
        std::transform(params.bindings.begin(), params.bindings.end(), offsets.begin(),
                       [](u32 offset) { return static_cast<vk::DeviceSize>(offset); });
        cmdbuf.bindVertexBuffers(0, params.binding_count, vertex_buffers.data(), offsets.data());
        if (params.is_indexed) {
            cmdbuf.drawIndexed(params.vertex_count, 1, 0, params.vertex_offset, 0);
        } else {
            cmdbuf.draw(params.vertex_count, 1, 0, 0);
        }
    });

    return true;
}

void RasterizerVulkan::SetupIndexArray() {
    const bool index_u8 = regs.pipeline.index_array.format == 0;
    const bool native_u8 = index_u8 && instance.IsIndexTypeUint8Supported();
    const u32 index_buffer_size = regs.pipeline.num_vertices * (native_u8 ? 1 : 2);
    const vk::IndexType index_type = native_u8 ? vk::IndexType::eUint8EXT : vk::IndexType::eUint16;

    const u8* index_data =
        memory.GetPhysicalPointer(regs.pipeline.vertex_attributes.GetPhysicalBaseAddress() +
                                  regs.pipeline.index_array.offset);

    auto [index_ptr, index_offset, _] = stream_buffer.Map(index_buffer_size, 2);

    if (index_u8 && !native_u8) {
        u16* index_ptr_u16 = reinterpret_cast<u16*>(index_ptr);
        for (u32 i = 0; i < regs.pipeline.num_vertices; i++) {
            index_ptr_u16[i] = index_data[i];
        }
    } else {
        std::memcpy(index_ptr, index_data, index_buffer_size);
    }

    stream_buffer.Commit(index_buffer_size);
    index_offset_now = index_offset; // AzaharVR: kiu_sky.h
    index_size_now = index_buffer_size;
    index_type_now = index_type;

    scheduler.Record(
        [this, index_offset = index_offset, index_type = index_type](vk::CommandBuffer cmdbuf) {
            cmdbuf.bindIndexBuffer(stream_buffer.Handle(), index_offset, index_type);
        });
}

void RasterizerVulkan::DrawTriangles() {
    if (vertex_batch.empty()) {
        return;
    }

    pipeline_info.state.rasterization.topology.Assign(Pica::PipelineRegs::TriangleTopology::List);
    pipeline_info.state.vertex_layout = software_layout;

    pipeline_cache.UseTrivialVertexShader();
    pipeline_cache.UseTrivialGeometryShader();

    if (IsKiuFilmPicture()) { // AzaharVR
        CutKiuFilmPicture();
    }
    if (VideoCore::KiuOneScreen::g_on.load(std::memory_order_relaxed)) { // AzaharVR
        NoteKiuFade();
    }
    if (VideoCore::KiuMenu::g_live.On()) { // AzaharVR
        DrawKiuMenu();
        if (vertex_batch.empty()) {
            return;
        }
    }
    if (const KiuFilm film = AsKiuFilm(); film == KiuFilm::Words) { // AzaharVR
        EdgeKiuFilmWords();
    } else if (film == KiuFilm::Title) {
        FadeKiuFilmTitle();
    }
    TurnSoftwareVertices(); // AzaharFrame kiu2d
    kiu_words_put = VideoCore::KiuOneScreen::g_on.load(std::memory_order_relaxed) && // AzaharVR
                    !VideoCore::KiuHud2::g_live.film.load(std::memory_order_relaxed) &&
                    IsKiuSubtitle();
    Draw(false, false);
    kiu_words_put = false;
}

void RasterizerVulkan::NoteKiuWords(const Surface& color) {
    const int eye = runtime.GetTrueStereo().EyeOf(color);
    KiuWords& words = kiu_words[eye == 1 ? 1 : 0];
    if (eye < 0) {
        kiu_words[1].texture.reset();
    }
    words.texture.reset();
    if (vertex_batch.size() != words.vertices.size()) {
        return;
    }
    for (std::size_t i = 0; i < vertex_batch.size(); ++i) {
        const HardwareVertex& v = vertex_batch[i];
        if (!(v.position.w > 1e-4f)) {
            return;
        }
        // The top screen's picture lies on its side: x is up, y to the left.
        words.vertices[i] = {-v.position.y / v.position.w,
                             -v.position.x / v.position.w,
                             v.tex_coord0.x,
                             v.tex_coord0.y,
                             {v.color.x, v.color.y, v.color.z, v.color.w}};
    }
    words.texture.emplace(regs.texturing.GetTextures()[0]);
    words.drawn = powers_tick;
}

VideoCore::KiuHud::Draw RasterizerVulkan::KiuTopDraw() const {
    const auto side = [](u32 half) { return Pica::f24::FromRaw(half).ToFloat32() * 2.0f; };
    const auto& om = regs.framebuffer.output_merger;
    const auto& texture = regs.texturing.texture0;
    return {.top_viewport = side(regs.rasterizer.viewport_size_x) == VideoCore::KiuMenu::kHigh &&
                            side(regs.rasterizer.viewport_size_y) == VideoCore::KiuMenu::kTopWide,
            .depth_test = om.depth_test_enable != 0,
            .blended = om.alphablend_enable != 0,
            .textured = regs.texturing.main_config.texture0_enable != 0,
            .texture = texture.GetPhysicalAddress(),
            .vertices = regs.pipeline.num_vertices,
            .width = texture.width,
            .height = texture.height,
            .format = static_cast<u32>(regs.texturing.texture0_format.Value())};
}

bool RasterizerVulkan::IsKiuSubtitle() const {
    return VideoCore::KiuHud::IsSubtitle(KiuTopDraw());
}

bool RasterizerVulkan::IsKiuFilmPicture() const {
    return Common::FrameWay::HasWays() && VideoCore::KiuHud::IsFilmPicture(KiuTopDraw());
}

void RasterizerVulkan::CutKiuFilmPicture() {
    namespace KM = VideoCore::KiuMenu;
    const auto& picture = regs.texturing.texture0;
    std::vector<KM::Point> uv;
    uv.reserve(vertex_batch.size());
    for (const HardwareVertex& v : vertex_batch) {
        uv.push_back({v.tex_coord0.x, v.tex_coord0.y});
    }
    KM::InTile(uv, static_cast<float>(picture.width), static_cast<float>(picture.height), 1.0f);
    for (std::size_t i = 0; i < uv.size(); ++i) {
        vertex_batch[i].tex_coord0 = {uv[i].x, uv[i].y};
    }
}

RasterizerVulkan::KiuFilm RasterizerVulkan::AsKiuFilm() const {
    if (!VideoCore::KiuHud2::g_live.film.load(std::memory_order_relaxed)) {
        return KiuFilm::Game;
    }
    const VideoCore::KiuHud::Draw d = KiuTopDraw();
    return VideoCore::KiuHud::IsSubtitle(d)       ? KiuFilm::Words
           : VideoCore::KiuHud::MayBeFilmTitle(d) ? KiuFilm::Title
                                                  : KiuFilm::Game;
}

RasterizerVulkan::KiuMenuAs RasterizerVulkan::AsKiuMenu(int& part) const {
    namespace KM = VideoCore::KiuMenu;
    const float high = Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f;
    if (Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f != KM::kHigh ||
        (high != KM::kTopWide && high != KM::kBottomWide)) {
        return KiuMenuAs::Game;
    }
    const std::shared_ptr<const KM::Table> table = KM::g_live.Get();
    if (!table) {
        return KiuMenuAs::Game;
    }
    if (MayBeKiuFade()) { // before the words, which may take or drop what is as large
        return KiuMenuAs::Fade;
    }
    const KM::Side& side = high == KM::kTopWide ? table->top : table->bottom;
    const auto& va = regs.pipeline.vertex_attributes;
    const u32 vertices = va.GetPhysicalBaseAddress() + va.attribute_loaders[0].data_offset;
    if (side.Knows(vertices)) {
        part = side.PartOf(vertices);
        return part == KM::kLeave  ? KiuMenuAs::Game
               : part == KM::kDrop ? KiuMenuAs::Drop
                                   : KiuMenuAs::Parts;
    }
    // Words: quads of no model, over everything. (Flat too: DrawKiuMenu.)
    const auto& om = regs.framebuffer.output_merger;
    if (side.words.empty() || om.depth_test_enable != 0 || om.alphablend_enable == 0 ||
        regs.pipeline.num_vertices % 6 != 0) {
        return KiuMenuAs::Game;
    }
    part = KM::kLeave;
    return KiuMenuAs::Parts;
}

bool RasterizerVulkan::IsKiuVeil() const {
    const auto& om = regs.framebuffer.output_merger;
    if (vertex_batch.size() != 6 || regs.texturing.main_config.texture0_enable != 0 ||
        om.depth_test_enable != 0 || om.alphablend_enable == 0 ||
        std::bit_cast<u32>(om.alpha_blending) != VideoCore::KiuHudApart::kVeilBlend) {
        return false;
    }
    int plain = 0;
    for (const auto& stage : regs.texturing.GetTevStages()) {
        if (stage.modifiers_raw != 0 || stage.ops_raw != 0) {
            return false;
        }
        if (stage.sources_raw == VideoCore::KiuHudApart::kVeilSources) {
            ++plain;
        } else if (stage.sources_raw != VideoCore::KiuHudApart::kStagePasses) {
            return false;
        }
    }
    const auto& c = vertex_batch.front().color;
    return plain == 1 &&
           std::all_of(vertex_batch.begin(), vertex_batch.end(), [&](const HardwareVertex& v) {
               return v.color.x == c.x && v.color.y == c.y && v.color.z == c.z &&
                      v.color.w == c.w &&
                      VideoCore::Immersive::IsWholePassCorner(v.position.x, v.position.y,
                                                              v.position.w);
           });
}

bool RasterizerVulkan::MayBeKiuFade() const {
    const auto& om = regs.framebuffer.output_merger;
    return VideoCore::KiuMenu::MayBeFade(
        {.vertices = regs.pipeline.num_vertices,
         .textured = regs.texturing.main_config.texture0_enable != 0,
         .depth_test = om.depth_test_enable != 0,
         .blended = om.alphablend_enable != 0,
         .blend = std::bit_cast<u32>(om.alpha_blending),
         .sources = regs.texturing.tev_stage0.sources_raw});
}

namespace {
/// Where some vertices are on a screen this wide.
template <class Vertex>
VideoCore::KiuMenu::Box BoxOf(const Vertex* from, std::size_t count, float screen) {
    namespace KM = VideoCore::KiuMenu;
    KM::Box b{1e9f, 1e9f, -1e9f, -1e9f};
    for (std::size_t k = 0; k < count; ++k) {
        const auto& v = from[k].position;
        const KM::Point p = KM::PixelOf({v.x, v.y, v.w}, screen);
        b = {std::min(b.x0, p.x), std::min(b.y0, p.y), std::max(b.x1, p.x), std::max(b.y1, p.y)};
    }
    return b;
}

/// A letter's quad again, dark, under itself on all sides.
template <class Vertex>
void Edge(std::vector<Vertex>& out, const Vertex* quad, std::size_t count,
          const VideoCore::KiuMenu::Place& place, float screen, float wide, bool light = false) {
    namespace KM = VideoCore::KiuMenu;
    constexpr float kFar = 0.55f;
    for (const auto& [x, y] : {std::pair{-kFar, 0.0f},
                               {kFar, 0.0f},
                               {0.0f, -kFar},
                               {0.0f, kFar},
                               {-kFar, -kFar},
                               {kFar, -kFar},
                               {-kFar, kFar},
                               {kFar, kFar},
                               {0.0f, 2.0f * kFar}}) {
        KM::Place to = place;
        to.at.x += x;
        to.at.y += y;
        for (std::size_t k = 0; k < count; ++k) {
            Vertex v = quad[k];
            const KM::Clip c =
                KM::Put({v.position.x, v.position.y, v.position.w}, to, screen, wide);
            v.position.x = c.x;
            v.position.y = c.y;
            v.color.x = v.color.y = v.color.z = light ? 1.0f : 0.0f;
            out.push_back(v);
        }
    }
}

/// The vertex so far from one to another.
template <class Vertex>
Vertex Between(const Vertex& a, const Vertex& b, float t) {
    Vertex v = a;
    const auto to = [&](auto Vertex::* of) { v.*of = a.*of * (1.0f - t) + b.*of * t; };
    to(&Vertex::position);
    to(&Vertex::color);
    to(&Vertex::tex_coord0);
    to(&Vertex::tex_coord1);
    to(&Vertex::tex_coord2);
    return v;
}

/// What of a quad, flat on the screen, is in the part's clip.
template <class Vertex>
std::vector<Vertex> InClip(const Vertex* quad, std::size_t count,
                           const VideoCore::KiuMenu::Part& part, float screen) {
    namespace KM = VideoCore::KiuMenu;
    std::vector<Vertex> out;
    const auto cut = [&](const KM::Box& clip) {
        const auto outline = KM::Outline(clip, part.round);
        for (std::size_t i = 0; i + 3 <= count; i += 3) {
            const auto some = KM::Cut(
                quad + i, outline,
                [screen](const Vertex& v) {
                    return KM::PixelOf({v.position.x, v.position.y, v.position.w}, screen);
                },
                Between<Vertex>);
            out.insert(out.end(), some.begin(), some.end());
        }
    };
    cut(part.clip);
    std::ranges::for_each(part.more, cut);
    return out;
}
} // namespace

void RasterizerVulkan::EdgeKiuFilmWords() {
    namespace KM = VideoCore::KiuMenu;
    constexpr std::size_t kQuad = 6; // the shadow's, then the line's
    if (vertex_batch.size() != 2 * kQuad) {
        return;
    }
    const KM::Place place{
        .scale = VideoCore::KiuHud::kFilmWordsSize,
        .at = {VideoCore::KiuHud::kFilmWordsLeft, VideoCore::KiuHud::kFilmWordsTop}};
    for (HardwareVertex& v : vertex_batch) {
        const KM::Clip c =
            KM::Put({v.position.x, v.position.y, v.position.w}, place, KM::kTopWide, 1.0f);
        v.position.x = c.x;
        v.position.y = c.y;
    }
    std::vector<HardwareVertex> edges;
    Edge(edges, &vertex_batch[kQuad], kQuad, KM::Place{}, KM::kTopWide, 1.0f);
    vertex_batch.insert(vertex_batch.begin(), edges.begin(), edges.end());
}

void RasterizerVulkan::FadeKiuFilmTitle() {
    namespace KM = VideoCore::KiuMenu;
    float left = 1e9f, foot = -1e9f;
    for (const HardwareVertex& v : vertex_batch) {
        const KM::Point at = KM::PixelOf({v.position.x, v.position.y, v.position.w}, KM::kTopWide);
        left = std::min(left, at.x);
        foot = std::max(foot, at.y);
    }
    if (VideoCore::KiuHud::InTitleCorner(left, foot)) {
        const float there = VideoCore::KiuHud2::g_live.quit.load(std::memory_order_relaxed);
        for (HardwareVertex& v : vertex_batch) {
            v.color.w *= there;
        }
    }
}

void RasterizerVulkan::NoteKiuFade() {
    namespace KM = VideoCore::KiuMenu;
    if (MayBeKiuFade() &&
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f == KM::kBottomWide &&
        KM::Covers(BoxOf(vertex_batch.data(), vertex_batch.size(), KM::kBottomWide),
                   KM::kBottomWide)) {
        kiu_fade_drawn *= static_cast<float>(regs.texturing.tev_stage0.const_a.Value()) / 255.0f;
    }
}

void RasterizerVulkan::LightKiuPlate() {
    namespace KM = VideoCore::KiuMenu;
    const auto at = KM::g_live.Pointed(KM::Live::Clock::now());
    if (!at) {
        return;
    }
    constexpr std::size_t kQuad = 6;
    std::vector<KM::Slice> slices;
    for (std::size_t i = 0; i + kQuad <= vertex_batch.size(); i += kQuad) {
        const auto& c = vertex_batch[i].color;
        slices.push_back(
            {BoxOf(&vertex_batch[i], kQuad, KM::kBottomWide), KM::IsPale({c.x, c.y, c.z})});
    }
    const auto [first, count] = KM::PlateAt(slices, *at);
    for (std::size_t k = first * kQuad; k < (first + count) * kQuad; ++k) {
        auto& c = vertex_batch[k].color;
        c = {KM::kPlateLit.r, KM::kPlateLit.g, KM::kPlateLit.b, c.w};
    }
}

void RasterizerVulkan::DrawKiuMenu() {
    namespace KM = VideoCore::KiuMenu;
    int part = 0;
    const KiuMenuAs as = AsKiuMenu(part);
    if (as != KiuMenuAs::Parts) {
        if (as == KiuMenuAs::Drop) {
            vertex_batch.clear();
        } else if (as == KiuMenuAs::Fade) {
            FadeKiuMenu();
        }
        return;
    }
    const std::shared_ptr<const KM::Table> table = KM::g_live.Get();
    const bool bottom =
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f == KM::kBottomWide;
    const float screen = bottom ? KM::kBottomWide : KM::kTopWide;
    const bool words = part == KM::kLeave;
    std::shared_ptr<const std::vector<KM::Shape>> last;
    const auto there = [&](int one) {
        if (one < 0) {
            return true;
        }
        const KM::Part& p = table->parts[static_cast<std::size_t>(one)];
        if (p.with == KM::kLeave && p.unless == KM::kLeave && p.also == KM::kLeave) {
            return true;
        }
        if (!last) {
            last = KM::g_live.Shapes();
        }
        return KM::There(p, last.get(), table->wide);
    };
    if (!words && !there(part)) {
        part = table->parts[static_cast<std::size_t>(part)].other;
        if (part < 0 || !there(part)) {
            vertex_batch.clear();
            return;
        }
    }
    const auto box_of = [&](std::size_t from, std::size_t count) {
        return BoxOf(&vertex_batch[from], count, screen);
    };
    const auto middle_of = [](const KM::Box& b) {
        return KM::Point{0.5f * (b.x0 + b.x1), 0.5f * (b.y0 + b.y1)};
    };
    KM::Point shift;
    std::size_t each = 0; // vertices of a piece
    if (!words) {
        const KM::Part& p = table->parts[static_cast<std::size_t>(part)];
        if (bottom && p.asks) {
            const KM::Box box = box_of(0, vertex_batch.size());
            const bool dim = KM::Covers(box, screen);
            const bool there = !dim && !KM::Beside(box, screen);
            if (part == table->unknown) {
                kiu_unknown_asks |= dim;
                if (there && !kiu_unknown_asks) {
                    KM::g_live.lost.store(true, std::memory_order_relaxed);
                }
            }
            if (!there || (part == table->unknown && !kiu_unknown_asks)) {
                vertex_batch.clear();
                return;
            }
            std::vector<HardwareVertex> box_batch = std::move(vertex_batch);
            BeginKiuQuestion(*table, part);
            vertex_batch = std::move(box_batch);
        }
        each = p.Moves() ? static_cast<std::size_t>(p.each) : 0;
        if (p.Moves() && each == 0) {
            shift = p.Shift(middle_of(box_of(0, vertex_batch.size())));
        }
    }
    if (!words) {
        if (const KM::Box& even = table->parts[static_cast<std::size_t>(part)].even;
            even.x1 > even.x0) {
            vertex_batch = KM::EvenOut(
                vertex_batch.data(), vertex_batch.size(), even,
                [screen](const HardwareVertex& v) {
                    return KM::PixelOf({v.position.x, v.position.y, v.position.w}, screen);
                },
                Between<HardwareVertex>,
                [](const HardwareVertex& v) {
                    return KM::Point{v.tex_coord0.x, v.tex_coord0.y};
                },
                [](HardwareVertex& v, KM::Point uv) { v.tex_coord0 = {uv.x, uv.y}; });
        }
    }
    const std::size_t step = words ? 6 : each != 0 ? each : 3;
    std::vector<HardwareVertex> game, edges, made;
    bool pale = false;
    std::vector<KM::Shape> shapes;
    made.reserve(vertex_batch.size());
    const auto draw = [&] { // what is made so far, in place of vertex_batch
        const bool some = !made.empty();
        if (!words && some && table->parts[static_cast<std::size_t>(part)].solid) {
            const std::vector<HardwareVertex> once = made;
            made.insert(made.end(), once.begin(), once.end());
            made.insert(made.end(), once.begin(), once.end());
        }
        vertex_batch = std::move(edges);
        vertex_batch.insert(vertex_batch.end(), made.begin(), made.end());
        edges.clear();
        made.clear();
        kiu_menu_clip.reset();
        if (!words && some) {
            // (One cut to several boxes is cut already: its scissor would keep the first only.)
            if (const KM::Part& at = table->parts[static_cast<std::size_t>(part)];
                at.Clips() && !(at.cut && !at.more.empty())) {
                const KM::Point a = at.place.To({at.clip.x0, at.clip.y0});
                const KM::Point b = at.place.To({at.clip.x1, at.clip.y1});
                kiu_menu_clip = KM::Box{a.x, a.y, b.x, b.y};
            }
        }
        const u32 color = regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress();
        const bool first = bottom || kiu_menu.IsFirst(color);
        if (some &&
            (first || !VideoCore::DepthShift::g_top_mono.load(std::memory_order_relaxed))) {
            if (first) {
                auto& all = kiu_menu.Shapes();
                all.insert(all.end(), shapes.begin(), shapes.end());
            }
            const auto last = regs.texturing.tev_stage5;
            kiu_menu_by_color = KiuMenuLayer::CoverByColor(regs, pale);
            kiu_menu_draw = true;
            Draw(false, false);
            kiu_menu_draw = false;
            regs.texturing.tev_stage5 = last;
        }
        shapes.clear();
    };
    if (words && bottom && kiu_question != KM::kLeave) {
        LightKiuPlate();
    }
    std::size_t again = 0; // a quad that is there twice: the line to look on from
    for (std::size_t i = 0; i + step <= vertex_batch.size(); i += again != 0 ? 0 : step) {
        const std::size_t from = std::exchange(again, 0);
        int to = part;
        KM::Box quad;
        if (words) {
            bool flat = true;
            for (std::size_t k = 0; k < step; ++k) {
                flat &= std::abs(vertex_batch[i + k].position.w - 1.0f) < 1e-3f;
            }
            quad = box_of(i, step);
            const auto& side = bottom ? table->bottom : table->top;
            if (bottom && kiu_question != KM::kLeave &&
                kiu_question < static_cast<int>(table->parts.size())) {
                to = flat ? table->AskedPart(kiu_question, quad) : KM::kLeave;
            } else {
                const auto it = std::find_if(
                    side.words.begin() + static_cast<std::ptrdiff_t>(from), side.words.end(),
                    [&](const KM::Words& w) { return w.Has(quad) && there(w.part); });
                if (flat && it != side.words.end() && it->also) {
                    again = static_cast<std::size_t>(it - side.words.begin()) + 1;
                }
                to = flat && it != side.words.end() ? it->part : KM::kLeave;
                if (bottom && from == 0) {
                    to = kiu_under.Of(*table, to, quad);
                }
                if (bottom && flat && it != side.words.end() && it->asks != KM::kLeave &&
                    kiu_under.Ready(*table)) {
                    kiu_question = it->asks;
                }
            }
        }
        if (to == KM::kLeave) {
            game.insert(game.end(), vertex_batch.begin() + i, vertex_batch.begin() + i + step);
        }
        if (to < 0) {
            continue;
        }
        const KM::Part& at = table->parts[static_cast<std::size_t>(to)];
        if (words && bottom && at.asks) {
            if (KM::Covers(quad, screen) || KM::Beside(quad, screen)) {
                continue;
            }
            if (!kiu_dimmed) {
                std::vector<HardwareVertex> batch = std::move(vertex_batch);
                draw();
                BeginKiuQuestion(*table, to);
                vertex_batch = std::move(batch);
                LightKiuPlate(); // its answers may come with its paper
            }
        }
        if (!words && at.no_lines && KM::IsLine(box_of(i, step))) {
            continue;
        }
        if (words && at.centred && !KM::OfPaper(quad)) {
            kiu_lines.Add(quad);
        }
        const KM::Box* block = nullptr;
        if (words && at.middle >= 0.0f) {
            kiu_blocks.Add(table->menu, to, quad);
            block = kiu_blocks.Of(table->menu, to);
            if (!block) {
                continue; // where it goes is known in the next picture
            }
        }
        if (at.onscreen) {
            const KM::Box b = words ? quad : box_of(0, vertex_batch.size());
            if (KM::Beside(b, screen)) {
                continue;
            }
        }
        if (at.under && !bottom) { // the game's picture is 400 from -1 to 1, ours as wide as it is
            for (std::size_t k = 0; k < step; ++k) {
                HardwareVertex v = vertex_batch[i + k];
                const KM::Clip c = KM::Put({v.position.x, v.position.y, v.position.w}, at.place,
                                           screen, table->wide);
                v.position.x = c.x;
                v.position.y = c.y * table->wide;
                game.push_back(v);
            }
            continue;
        }
        const HardwareVertex* piece = &vertex_batch[i];
        std::size_t count = step;
        std::vector<HardwareVertex> tile, cut;
        if (words && at.beyond > 0.0f) {
            tile.assign(piece, piece + count);
            KM::Beyond(
                std::span{tile}, quad, at.beyond, screen,
                [screen](const HardwareVertex& v) {
                    return std::pair{
                        KM::PixelOf({v.position.x, v.position.y, v.position.w}, screen),
                        KM::Point{v.tex_coord0.x, v.tex_coord0.y}};
                },
                [screen](HardwareVertex& v, KM::Point to, KM::Point uv) {
                    v.position.y = v.position.w * (1.0f - 2.0f * to.x / screen);
                    v.tex_coord0 = {uv.x, uv.y};
                });
            piece = tile.data();
        }
        if (at.tiles) {
            if (tile.empty()) {
                tile.assign(piece, piece + count);
            }
            const auto& sheet = regs.texturing.texture0;
            for (std::size_t k = 0; k + 3 <= count; k += 3) {
                KM::Point uv[3];
                for (std::size_t n = 0; n < 3; ++n) {
                    uv[n] = {tile[k + n].tex_coord0.x, tile[k + n].tex_coord0.y};
                }
                KM::InTile(uv, static_cast<float>(sheet.width), static_cast<float>(sheet.height),
                           words ? 1.0f : 0.5f);
                for (std::size_t n = 0; n < 3; ++n) {
                    tile[k + n].tex_coord0 = {uv[n].x, uv[n].y};
                }
            }
            piece = tile.data();
        }
        if ((words || at.cut) && at.Clips()) {
            cut = InClip(piece, count, at, screen);
            if (cut.empty()) {
                continue;
            }
            piece = cut.data();
            count = cut.size();
        }
        if (words && table->panel && !at.asks && !at.ends && KM::AtEdge(quad, screen)) {
            cut = KM::SoftEdge(
                piece, count, quad, screen,
                [screen](const HardwareVertex& v) {
                    return KM::PixelOf({v.position.x, v.position.y, v.position.w}, screen);
                },
                Between<HardwareVertex>,
                [](HardwareVertex& v, float there) { v.color.w *= there; });
            piece = cut.data();
            count = cut.size();
        }
        if (words) {
            shift = {}; // the last word's isn't this one's
        }
        if (at.Moves() && (words || each != 0)) {
            shift = at.Shift(middle_of(words ? quad : box_of(i, step)));
        }
        if (words && at.before >= 0) {
            constexpr float kGap = 5.0f; // as between two words
            const float end = at.place.To({at.right, 0.0f}).x;
            const auto drawn = KM::g_live.Shapes();
            const float left =
                drawn ? KM::LeftOf(*drawn, at.before, KM::kTopWide * table->wide) : 0.0f;
            shift.x = left - kGap - end;
        } else if (words && at.centred) {
            shift = {KM::OfPaper(quad) ? 0.0f : at.place.scale * kiu_lines.Off(quad), 0.0f};
        }
        KM::Place place =
            block ? KM::Middled(at.place, *block, at.middle, KM::kTopWide * table->wide, at.room)
                  : at.place;
        place.at.x += shift.x;
        place.at.y += shift.y;
        pale = words && at.pale;
        if (words && at.edge) {
            Edge(edges, piece, count, place, screen, table->wide, at.light);
        }
        const std::size_t begins = made.size();
        const bool paper = words && at.asks && KM::OfPaper(quad);
        for (std::size_t k = 0; k < count; ++k) {
            HardwareVertex v = piece[k];
            if (paper && at.wider > 0.0f) { // y goes to the left (kiu_menu.h Clip)
                const float x = KM::PixelOf({v.position.x, v.position.y, v.position.w}, screen).x;
                v.position.y =
                    v.position.w * (1.0f - 2.0f * KM::Wider(x, at.wider) / screen);
            }
            if (at.row >= 0.0f && !words) {
                v.tex_coord0.y = at.row;
            }
            const KM::Clip c =
                KM::Put({v.position.x, v.position.y, v.position.w}, place, screen, table->wide);
            v.position.x = c.x;
            v.position.y = c.y;
            made.push_back(v);
            if (k % 3 == 0) {
                shapes.push_back({.part = to, .shift = shift});
            }
            shapes.back().p[k % 3] = KM::PixelOf(c, KM::kTopWide * table->wide);
            if (k % 3 == 2 && place.Mirrors()) { // mirrored: keep its front to the front
                std::swap(made[made.size() - 1], made[made.size() - 2]);
            }
        }
        if (paper && at.solid) {
            const std::vector<HardwareVertex> once(
                made.begin() + static_cast<std::ptrdiff_t>(begins), made.end());
            made.insert(made.end(), once.begin(), once.end());
            made.insert(made.end(), once.begin(), once.end());
        }
    }
    draw();
    vertex_batch = std::move(game);
}

void RasterizerVulkan::BeginKiuQuestion(const VideoCore::KiuMenu::Table& table, int part) {
    if (std::exchange(kiu_dimmed, true)) {
        return;
    }
    kiu_question = part; // the box's paper, first of all
    vertex_batch.clear();
    for (const auto& [x, y] : {std::pair{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f},
                               {-1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}) {
        HardwareVertex& v = vertex_batch.emplace_back(HardwareVertex{});
        v.position = {x, y, -0.5f, 1.0f};
        v.color = {0.0f, 0.0f, 0.0f, 1.0f};
        v.normquat = {0.0f, 0.0f, 0.0f, 1.0f};
    }
    const std::vector<HardwareVertex> quad = vertex_batch;
    const auto merger = regs.framebuffer.output_merger;
    const auto cull = regs.rasterizer.cull_mode.Value();
    auto& om = regs.framebuffer.output_merger;
    om.alphablend_enable.Assign(1);
    om.alpha_test.enable.Assign(0);
    om.stencil_test.enable.Assign(0);
    om.depth_test_enable.Assign(0);
    om.depth_write_enable.Assign(0);
    const float leaves = VideoCore::KiuMenu::AskLeaves(
        kiu_dims + 1, table.parts[static_cast<std::size_t>(part)].leaves);
    om.blend_const.a.Assign(static_cast<u8>(std::lround(255.0f * leaves)));
    // In the room the world is a picture of its own (frame_xr/app.cpp), in linear light.
    VideoCore::KiuMenu::g_live.darker.store(table.panel ? 1.0f - std::pow(leaves, 2.2f) : 0.0f,
                                            std::memory_order_relaxed);
    regs.rasterizer.cull_mode.Assign(Pica::RasterizerRegs::CullMode::KeepAll);
    kiu_menu_clip.reset();
    kiu_menu_by_color = KiuMenuLayer::ByColor::No;
    kiu_menu_draw = true;
    // Floating, there is no picture behind it to darken: the parts alone, of both screens.
    for (const auto layer : {KiuMenuLayer::First, KiuMenuLayer::Other, KiuMenuLayer::Bottom}) {
        if (table.panel ? kiu_menu.Has(layer) : layer == KiuMenuLayer::Bottom) {
            kiu_menu_dim = layer;
            vertex_batch = quad;
            Draw(false, false);
        }
    }
    kiu_menu_dim.reset();
    kiu_menu_draw = false;
    regs.rasterizer.cull_mode.Assign(cull);
    regs.framebuffer.output_merger = merger;
    if (kiu_menu.Has(KiuMenuLayer::Bottom)) { // the page's pieces were moved, the box is over all
        kiu_menu.ClearDepth(runtime);
    }
}

void RasterizerVulkan::FadeKiuMenu() {
    namespace KM = VideoCore::KiuMenu;
    const std::shared_ptr<const KM::Table> table = KM::g_live.Get();
    const bool bottom =
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f == KM::kBottomWide;
    const float screen = bottom ? KM::kBottomWide : KM::kTopWide;
    if (!table || !KM::Covers(BoxOf(vertex_batch.data(), vertex_batch.size(), screen), screen)) {
        return;
    }
    // From -1 to 1 is all of our picture too. (A draw takes the triangles.)
    std::vector<HardwareVertex> game = vertex_batch;
    kiu_menu_clip.reset();
    kiu_menu_by_color = KiuMenuLayer::ByColor::No;
    kiu_menu_draw = kiu_menu_fade = true;
    Draw(false, false);
    kiu_menu_draw = kiu_menu_fade = false;
    vertex_batch = std::move(game);
    if (!bottom && !table->battle) { // the game's is as much narrower, and there is more of it
        for (HardwareVertex& v : vertex_batch) {
            v.position.y *= table->wide;
        }
    }
}

void RasterizerVulkan::NoteKiuPowersDraw() {
    namespace KP = VideoCore::KiuPowers;
    const VideoCore::KiuHud::Batch batch = KP::g_live.Get();
    if (batch.quads == 0) {
        powers_sprites.clear();
        powers_textures.clear();
        powers_offset = UINT32_MAX;
        return;
    }
    const auto& va = regs.pipeline.vertex_attributes;
    const auto& loader = va.attribute_loaders[0];
    const u32 base = va.GetPhysicalBaseAddress();
    // The bottom screen's, of the batch, its indices 16 bit and its vertices 24 bytes.
    if (Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f != 320.0f ||
        regs.pipeline.index_array.format.Value() == 0 ||
        !VideoCore::KiuHud::InBatch(batch, base, regs.pipeline.index_array.offset,
                                    regs.pipeline.num_vertices) ||
        loader.byte_count != 24 || regs.texturing.main_config.texture0_enable == 0) {
        return;
    }
    // A new picture's first draw: the batch's draws of one picture go up through its indices
    // (a picture may be drawn over two of the emulator's frames).
    if (regs.pipeline.index_array.offset <= powers_offset) {
        powers_sprites.clear();
        powers_textures.clear();
    }
    powers_offset = regs.pipeline.index_array.offset;
    powers_drawn = powers_tick;
    const u8* const index = memory.GetPhysicalPointer(base + regs.pipeline.index_array.offset);
    if (!index) {
        return;
    }
    // Drawn over what is there, coloured in one of the ways known (kiu_powers.h Tev).
    using Factor = Pica::FramebufferRegs::BlendFactor;
    const auto& om = regs.framebuffer.output_merger;
    const auto stages = regs.texturing.GetTevStages();
    std::array<KP::Stage, 6> tev_stages;
    for (std::size_t i = 0; i < 6; ++i) {
        tev_stages[i] = {stages[i].sources_raw, stages[i].modifiers_raw, stages[i].ops_raw,
                         stages[i].scales_raw};
    }
    u32 constant_stage = 0;
    const KP::Tev tev = KP::TevOf(tev_stages, &constant_stage);
    if (tev == KP::Tev::None || om.alphablend_enable == 0 ||
        om.alpha_blending.factor_source_rgb != Factor::SourceAlpha ||
        om.alpha_blending.factor_dest_rgb != Factor::OneMinusSourceAlpha) {
        return;
    }
    const float constant = static_cast<float>(stages[constant_stage].const_a.Value()) / 255.0f;
    const bool gold = KP::g_live.gold.load(std::memory_order_relaxed);
    bool texture_kept = false;
    for (u32 q = 0; q < regs.pipeline.num_vertices / 6; ++q) {
        u16 first = 0xFFFF;
        for (u32 k = 0; k < 6; ++k) {
            u16 i;
            std::memcpy(&i, index + (q * 6 + k) * 2, 2);
            first = std::min(first, i);
        }
        // Four vertices in a row: top left, top right, bottom left, bottom right.
        KP::Sprite s;
        u32 color = 0;
        bool ok = true;
        for (u32 k = 0; k < 4 && ok; ++k) {
            const u8* const v =
                memory.GetPhysicalPointer(base + loader.data_offset + (first + k) * 24u);
            ok = v != nullptr;
            if (ok) {
                float f[6];
                std::memcpy(f, v, sizeof f);
                std::memcpy(&color, v + 12, 4);
                s.x[k] = f[0];
                s.y[k] = f[1];
                s.u[k] = f[4];
                s.v[k] = f[5];
            }
        }
        if (!ok) {
            continue;
        }
        const auto [x0, x1] = std::minmax_element(s.x.begin(), s.x.end());
        const auto [y0, y1] = std::minmax_element(s.y.begin(), s.y.end());
        const auto [u0, u1] = std::minmax_element(s.u.begin(), s.u.end());
        const auto [v0, v1] = std::minmax_element(s.v.begin(), s.v.end());
        const KP::Part part = KP::PartOf({*x0, *y0, *x1, *y1, *u0, *v0, *u1, *v1, tev});
        if (!KP::Wanted(part, color, gold) || powers_sprites.size() >= kMostPowersSprites) {
            continue;
        }
        s.part = part;
        s.tev = tev;
        s.constant = constant;
        for (u32 c = 0; c < 4; ++c) {
            s.color[c] = static_cast<float>(color >> (8 * c) & 0xFF) / 255.0f;
        }
        if (!texture_kept) {
            texture_kept = true;
            powers_textures.push_back(regs.texturing.GetTextures()[0]);
        }
        s.texture = static_cast<u32>(powers_textures.size() - 1);
        powers_sprites.push_back(part == KP::Part::Arrow ? KP::Inset(s) : s);
    }
}

void RasterizerVulkan::ClearKiuPicture(bool world, const Common::Rectangle<u32>& rect) {
    if (Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f != 240.0f ||
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f != 400.0f) {
        return;
    }
    const PAddr depth = regs.framebuffer.framebuffer.GetDepthBufferPhysicalAddress();
    const bool clear = kiu_pictures.First(depth, world);
    if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // test aid
        LOG_INFO(Render, "kiu clear: depth {:08X} world {} cleared {}", depth, world, clear);
    }
    if (!clear) {
        return;
    }
    // AzaharVR: the sky's colour held instead of black (kiu_sky.h).
    std::array<float, 4> colour{};
    if (VideoCore::KiuSky::g_on.load(std::memory_order_relaxed)) {
        if (const auto sample = kiu_sky_sampler.Take()) {
            kiu_sky.Sampled(*sample);
        }
        colour = kiu_sky.ClearColour();
        kiu_sky_only = true;
        if (const u32 test = VideoCore::KiuSky::g_test_colour.load(std::memory_order_relaxed)) {
            colour = {static_cast<float>(test >> 16 & 0xFF) / 255.0f,
                      static_cast<float>(test >> 8 & 0xFF) / 255.0f,
                      static_cast<float>(test & 0xFF) / 255.0f, 1.0f}; // a test aid
        }
        if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // test aid
            LOG_INFO(Render, "kiu sky: cleared to {:.3f},{:.3f},{:.3f},{:.3f} (held {})",
                     colour[0], colour[1], colour[2], colour[3], kiu_sky.Held());
        }
    } else if (kiu_sky.Held()) {
        kiu_sky.Reset();
    }
    scheduler.Record([rect, colour](vk::CommandBuffer cmdbuf) {
        const vk::ClearAttachment attachment = {
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .colorAttachment = 0,
            .clearValue = {.color = {.float32 = colour}},
        };
        const vk::ClearRect area = {
            .rect =
                {
                    .offset = {static_cast<s32>(rect.left), static_cast<s32>(rect.bottom)},
                    .extent = {rect.GetWidth(), rect.GetHeight()},
                },
            .baseArrayLayer = 0,
            .layerCount = 1,
        };
        cmdbuf.clearAttachments(attachment, area);
    });
}

bool RasterizerVulkan::KiuSkyDraw() const {
    using F = Pica::FramebufferRegs::BlendFactor;
    const auto& om = regs.framebuffer.output_merger;
    const bool opaque = !om.alphablend_enable || (om.alpha_blending.factor_source_rgb == F::One &&
                                                  om.alpha_blending.factor_dest_rgb == F::Zero);
    return VideoCore::KiuSky::Candidate(vr_world_uniforms, regs.pipeline.num_vertices,
                                        regs.texturing.main_config.texture0_enable != 0, opaque,
                                        om.depth_write_enable != 0);
}

void RasterizerVulkan::NoteKiuSky(bool sky, const Framebuffer* framebuffer,
                                  const Common::Rectangle<u32>& rect) {
    if (vr_immersive_mode != 3 ||
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f != 240.0f ||
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f != 400.0f) {
        return;
    }
    if (!sky) {
        kiu_sky_only = false;
        return;
    }
    kiu_sky.SkyDrawn();
    if (!kiu_sky_only || !framebuffer->color_id || framebuffer->color_level != 0 ||
        !kiu_sky.SampleDue(static_cast<s64>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                               std::chrono::steady_clock::now().time_since_epoch())
                               .count()))) {
        return;
    }
    kiu_sky_sampler.Sample(res_cache.GetSurface(framebuffer->color_id).Image(), rect);
    if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // test aid
        LOG_INFO(Render, "kiu sky: sampled {}x{}", rect.GetWidth(), rect.GetHeight());
    }
}

void RasterizerVulkan::KiuSkyDrop() {
    kiu_sky_ages.Reset();
    kiu_sky_kept = {};
    kiu_sky_layers = {};
    kiu_sky_open = 0;
    kiu_sky_seen.Reset();
    kiu_sky_replays = {};
    kiu_sky_textures.Reset();
}

bool RasterizerVulkan::KiuSkyCopyTextures(u32 slot, u32 layer) {
    // Kept only as the GPU can draw it again: plain textures (copied now), no texture of the
    // picture itself, no procedural texture.
    if (kiu_sky_unit3 || regs.texturing.main_config.texture3_enable ||
        regs.framebuffer.IsShadowRendering()) {
        return false;
    }
    // The copies other eyes' kept draws name, and this one's layers kept before this one.
    std::array<bool, KiuSkyTextures::kCopies> in_use{};
    for (u32 i = 0; i < kiu_sky_kept.size(); ++i) {
        const u32 upto = i == slot ? layer : kiu_sky_ages.Fresh(i) ? kiu_sky_layers[i] : 0;
        for (u32 l = 0; l < upto; ++l) {
            for (const s32 t : kiu_sky_kept[i][l].textures) {
                if (t >= 0) {
                    in_use[t] = true;
                }
            }
        }
    }
    kiu_sky_copies = {-1, -1, -1};
    for (u32 u = 0; u < kiu_sky_units.size(); ++u) {
        const KiuSkyUnit& unit = kiu_sky_units[u];
        if (unit.kind == KiuSkyUnit::Kind::Other) {
            return false;
        }
        if (unit.kind == KiuSkyUnit::Kind::Plain) {
            Surface& surface = res_cache.GetTextureSurface(regs.texturing.GetTextures()[u]);
            kiu_sky_copies[u] = kiu_sky_textures.Get(surface, in_use);
            if (kiu_sky_copies[u] < 0) {
                return false;
            }
            in_use[kiu_sky_copies[u]] = true;
        }
    }
    return true;
}

VideoCore::KiuSky::Step RasterizerVulkan::KiuSkyLayer(bool is_indexed, PAddr colour) {
    namespace KS = VideoCore::KiuSky;
    const u32 slot = kiu_sky_slot;
    const u32 layer = kiu_sky_layers[slot];
    if (kiu_sky_open == 0 || colour != kiu_sky_open || layer == 0 || layer >= kKiuSkyLayers ||
        !KS::LayerCandidate(vr_world_uniforms, regs.pipeline.num_vertices,
                            regs.texturing.main_config.texture0_enable != 0,
                            regs.framebuffer.output_merger.depth_test_enable != 0)) {
        return KS::Step::None;
    }
    const u32 texture = regs.texturing.texture0.GetPhysicalAddress();
    const u32 vertices_at = regs.pipeline.vertex_attributes.GetPhysicalBaseAddress();
    const u64 key = KS::Seen::Key(texture, regs.pipeline.num_vertices, vertices_at,
                                  regs.pipeline.index_array.offset);
    int seen = kiu_sky_seen.Find(key);
    if (seen < 0) {
        seen = KiuSkyShape(is_indexed, colour, false) ? 1 : 0;
        kiu_sky_seen.Note(key, seen == 1);
        if (seen == 1) {
            LOG_INFO(Render, "kiu sky: tex {:08X} verts {} kept as a layer of the sky", texture,
                     regs.pipeline.num_vertices);
        }
    }
    if (seen != 1 || !KiuSkyCopyTextures(slot, layer)) {
        return KS::Step::None;
    }
    kiu_sky_layer = layer;
    return KS::Step::Keep;
}

VideoCore::KiuSky::Step RasterizerVulkan::KiuSkyBefore(bool is_indexed, PAddr colour,
                                                       PAddr depth) {
    namespace KS = VideoCore::KiuSky;
    if (Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f != 240.0f ||
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f != 400.0f) {
        return KS::Step::None;
    }
    if (!kiu_pictures.Peek(depth, true)) {
        return KiuSkyLayer(is_indexed, colour);
    }
    const bool log = VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed);
    kiu_sky_open = 0;
    const u32 slot = kiu_sky_ages.Begin(colour);
    kiu_sky_slot = slot;
    // A sky: a candidate whose shape round the game's eye is one (its vertices on the CPU).
    bool sky = false;
    if (KiuSkyDraw()) {
        sky = KiuSkyShape(is_indexed, colour, true);
    } else if (log) {
        LOG_INFO(Render, "kiu sky: first draw tex {:08X} verts {} colour {:08X}: no candidate",
                 regs.texturing.main_config.texture0_enable
                     ? regs.texturing.texture0.GetPhysicalAddress()
                     : 0u,
                 regs.pipeline.num_vertices, colour);
    }
    KS::Step step = KS::Decide(sky, kiu_sky_ages.Fresh(slot));
    if (step == KS::Step::Keep) {
        kiu_sky_layer = 0;
        kiu_sky_layers[slot] = 0; // the sky's layers kept again after it
        if (KiuSkyCopyTextures(slot, 0)) {
            kiu_sky_open = colour; // its layers are kept as they come
        } else {
            if (log) {
                LOG_INFO(Render, "kiu sky: not kept (its textures or state)");
            }
            step = KS::Step::None;
            sky = false;
        }
    } else if (step == KS::Step::Replay && !KiuSkyPrepare(slot)) {
        step = KS::Step::None;
    }
    if (step != KS::Step::Replay && kiu_sky_replays[slot] != 0) {
        LOG_INFO(Render, "kiu sky: the sky kept drawn in {} pictures of {:08X}, then {}",
                 kiu_sky_replays[slot], colour,
                 step == KS::Step::Keep ? "the game's again" : "none kept");
        kiu_sky_replays[slot] = 0;
    }
    return step;
}

bool RasterizerVulkan::KiuSkyShape(bool is_indexed, PAddr colour, bool first) {
    namespace KS = VideoCore::KiuSky;
    const int vm = vr_world_view_index;
    if (vm < 4 || vm + 2 >= 96 || regs.pipeline.use_gs != Pica::PipelineRegs::UseGS::No) {
        return false;
    }
    std::array<std::array<float, 4>, KS::kSamples> clip{};
    const u32 n = pica.SampleClip(is_indexed, clip.data(), KS::kSamples);
    float p[4][4];
    const auto& f = pica.vs_setup.uniforms.f;
    for (int i = 0; i < 4; ++i) {
        p[i][0] = f[vm - 4 + i].x.ToFloat32();
        p[i][1] = f[vm - 4 + i].y.ToFloat32();
        p[i][2] = f[vm - 4 + i].z.ToFloat32();
        p[i][3] = f[vm - 4 + i].w.ToFloat32();
    }
    const KS::Shape shape = KS::ShapeOf(p, clip.data(), n);
    const float near = KS::NearOf(p);
    const bool sky = KS::LooksLikeSky(shape, near);
    if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // test aid
        LOG_INFO(Render,
                 "kiu sky: shape{} tex {:08X} verts {} colour {:08X} | n {} near {:.1f}..{:.1f} "
                 "(near plane {:.2f}) behind {:.2f} gap {:.0f} | sky {}",
                 first ? "" : " later", regs.texturing.texture0.GetPhysicalAddress(),
                 regs.pipeline.num_vertices, colour, shape.n, shape.near, shape.far, near,
                 shape.behind, shape.gap, sky);
    }
    return sky;
}

bool RasterizerVulkan::KiuSkyPrepare(u32 slot) {
    using namespace Pica::Shader::Generator;
    const u32 layers = kiu_sky_layers[slot];
    const int vm = vr_world_view_index;
    if (layers == 0 || vm < 4 || vm + 2 >= 96) {
        return false;
    }
    // This draw's camera (the rows as patched for this eye now), read before anything is mapped.
    const VSPicaUniformData now = *reinterpret_cast<const VSPicaUniformData*>(
        uniform_buffer.MappedAt(pipeline_cache.Offsets()[0]));
    const auto& bound = pipeline_cache.BoundSets();
    const std::array<vk::DescriptorSet, 3> live_sets{bound[0], bound[1], bound[2]};
    bool sky = false;
    for (u32 l = 0; l < kKiuSkyLayers; ++l) {
        auto& r = kiu_sky_replay[l];
        r.ready = false;
        if (l >= layers) {
            continue;
        }
        const KiuSkyKept& k = kiu_sky_kept[slot][l];
        bool ok = k.view_index == vm && k.bindings != 0 && k.count != 0 && !k.vertices.empty();
        for (u32 u = 0; u < 3 && ok; ++u) {
            ok = k.textures[u] < 0 || kiu_sky_textures.View(k.textures[u]);
        }
        if (!ok) {
            if (l == 0) {
                return false; // no layer without its sky
            }
            continue;
        }
        VSPicaUniformData vs_pica = k.vs_pica;
        VideoCore::KiuSky::SpliceRows(reinterpret_cast<float(*)[4]>(vs_pica.f.data()),
                                      reinterpret_cast<const float(*)[4]>(now.f.data()), vm - 4,
                                      7);
        VSUniformData vs = k.vs;
        vs.vr_immersive_mode_factor = vs_data.vr_immersive_mode_factor;
        vs.vr_immersive_mode_factor_y = vs_data.vr_immersive_mode_factor_y;
        // The live values that follow the picture's size.
        FSUniformData fs = k.fs;
        fs.framebuffer_scale = fs_data.framebuffer_scale;
        fs.scissor_x1 = fs_data.scissor_x1;
        fs.scissor_y1 = fs_data.scissor_y1;
        fs.scissor_x2 = fs_data.scissor_x2;
        fs.scissor_y2 = fs_data.scissor_y2;
        fs.fog_lut_offset = fs_data.fog_lut_offset;
        std::memcpy(fs.lighting_lut_offset, fs_data.lighting_lut_offset,
                    sizeof(fs.lighting_lut_offset));

        // The vertices, each binding 16-aligned.
        u32 total = 0;
        for (u32 b = 0; b < k.bindings; ++b) {
            total += Common::AlignUp(k.sizes[b], 16u);
        }
        {
            auto [ptr, offset, _] = stream_buffer.Map(total, 16);
            u32 at = 0;
            for (u32 b = 0; b < k.bindings; ++b) {
                std::memcpy(ptr + at, k.vertices.data() + k.starts[b], k.sizes[b]);
                r.bindings[b] = offset + at;
                at += Common::AlignUp(k.sizes[b], 16u);
            }
            stream_buffer.Commit(total);
        }
        r.binding_count = k.bindings;
        if (k.indexed) {
            const u32 size = static_cast<u32>(k.indices.size());
            auto [ptr, offset, _] = stream_buffer.Map(size, 4);
            std::memcpy(ptr, k.indices.data(), size);
            stream_buffer.Commit(size);
            r.index_offset = offset;
        }
        {
            const u32 size =
                uniform_size_aligned_vs_pica + uniform_size_aligned_vs + uniform_size_aligned_fs;
            auto [ptr, offset, _] = uniform_buffer.Map(size, uniform_buffer_alignment);
            std::memcpy(ptr, &vs_pica, sizeof(vs_pica));
            std::memcpy(ptr + uniform_size_aligned_vs_pica, &vs, sizeof(vs));
            std::memcpy(ptr + uniform_size_aligned_vs_pica + uniform_size_aligned_vs, &fs,
                        sizeof(fs));
            uniform_buffer.Commit(size);
            r.offsets = {offset, offset + uniform_size_aligned_vs_pica,
                         offset + uniform_size_aligned_vs_pica + uniform_size_aligned_vs};
        }
        // Its textures' copies, in a set of its own (this draw's stays bound).
        const vk::DescriptorSet set = pipeline_cache.CommitUnbound(DescriptorHeapType::Texture);
        for (u32 u = 0; u < 3; ++u) {
            if (k.textures[u] >= 0) {
                update_queue.AddImageSampler(set, u, 0, kiu_sky_textures.View(k.textures[u]),
                                             k.samplers[u]);
                continue;
            }
            const Sampler& null_sampler = res_cache.GetSampler(VideoCore::NULL_SAMPLER_ID);
            if (instance.IsNullDescriptorSupported()) {
                update_queue.AddImageSampler(set, u, 0, vk::ImageView{}, null_sampler.Handle());
            } else {
                Surface& null_surface = res_cache.GetSurface(VideoCore::NULL_SURFACE_ID);
                update_queue.AddImageSampler(set, u, 0, null_surface.ImageView(),
                                             null_sampler.Handle());
            }
        }
        r.sets = {live_sets[0], set, live_sets[2]};
        // Its pipeline for this picture's attachments and foveation. A layer writes no depth
        // where that is dynamic: a sky the game draws late still covers it.
        r.info = k.info;
        r.info.state.attachments = pipeline_info.state.attachments;
        r.info.density = pipeline_info.density;
        if (l > 0 && instance.IsExtendedDynamicStateSupported()) {
            r.info.state.depth_stencil.depth_write_enable.Assign(0);
        }
        r.ready = true;
        sky = sky || l == 0;
    }
    return sky;
}

void RasterizerVulkan::KiuSkyReplay(const Common::Rectangle<s32>& viewport,
                                    const Common::Rectangle<u32>& scissor) {
    const bool log = VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed);
    for (u32 l = 0; l < kKiuSkyLayers; ++l) {
        auto& r = kiu_sky_replay[l];
        if (!r.ready) {
            continue;
        }
        const KiuSkyKept& k = kiu_sky_kept[kiu_sky_slot][l];
        r.info.dynamic_info.viewport = viewport;
        r.info.dynamic_info.scissor = scissor;
        if (!pipeline_cache.BindKept(r.info, r.sets, r.offsets)) {
            if (log || kiu_sky_replays[kiu_sky_slot] == 0) {
                LOG_INFO(Render, "kiu sky: the kept sky's pipeline ({}) is not there for this "
                                 "picture",
                         l);
            }
            if (l == 0) {
                return; // no layer without its sky
            }
            continue;
        }
        if (l == 0) {
            ++kiu_sky_replays[kiu_sky_slot];
            if (log) { // test aid
                LOG_INFO(Render,
                         "kiu sky: the kept sky drawn first in {:08X} (kept {} pictures ago, "
                         "{} layers)",
                         regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress(),
                         kiu_sky_ages.Since(kiu_sky_slot), kiu_sky_layers[kiu_sky_slot] - 1);
            }
        }
        scheduler.Record([buffer = stream_buffer.Handle(), bindings = r.bindings,
                          binding_count = r.binding_count, indexed = k.indexed,
                          index_offset = r.index_offset, index_type = k.index_type,
                          count = k.count,
                          vertex_offset = k.vertex_offset](vk::CommandBuffer cmdbuf) {
            std::array<vk::Buffer, 16> buffers;
            buffers.fill(buffer);
            std::array<vk::DeviceSize, 16> offsets{};
            for (u32 b = 0; b < binding_count; ++b) {
                offsets[b] = bindings[b];
            }
            cmdbuf.bindVertexBuffers(0, binding_count, buffers.data(), offsets.data());
            if (indexed) {
                cmdbuf.bindIndexBuffer(buffer, index_offset, index_type);
                cmdbuf.drawIndexed(count, 1, 0, vertex_offset, 0);
            } else {
                cmdbuf.draw(count, 1, 0, 0);
            }
        });
    }
}

void RasterizerVulkan::KiuSkyKeep(bool is_indexed) {
    using namespace Pica::Shader::Generator;
    KiuSkyKept& k = kiu_sky_kept[kiu_sky_slot][kiu_sky_layer];
    k.info = pipeline_info; // its shaders' ids set by BindPipeline
    k.bindings = pipeline_info.state.vertex_layout.binding_count;
    u32 total = 0;
    for (u32 b = 0; b < k.bindings; ++b) {
        k.starts[b] = total;
        k.sizes[b] = binding_sizes[b];
        total += binding_sizes[b];
    }
    k.vertices.resize(total);
    for (u32 b = 0; b < k.bindings; ++b) {
        std::memcpy(k.vertices.data() + k.starts[b], stream_buffer.MappedAt(binding_offsets[b]),
                    k.sizes[b]);
    }
    k.indexed = is_indexed;
    if (is_indexed) {
        const u8* const indices = stream_buffer.MappedAt(index_offset_now);
        k.indices.assign(indices, indices + index_size_now);
        k.index_type = index_type_now;
    }
    k.count = regs.pipeline.num_vertices;
    k.vertex_offset = -static_cast<s32>(vertex_info.vs_input_index_min);
    const auto& offsets = pipeline_cache.Offsets();
    std::memcpy(&k.vs_pica, uniform_buffer.MappedAt(offsets[0]), sizeof(VSPicaUniformData));
    std::memcpy(&k.vs, uniform_buffer.MappedAt(offsets[1]), sizeof(VSUniformData));
    std::memcpy(&k.fs, uniform_buffer.MappedAt(offsets[2]), sizeof(FSUniformData));
    k.view_index = vr_world_view_index;
    k.textures = kiu_sky_copies;
    for (u32 u = 0; u < 3; ++u) {
        k.samplers[u] = kiu_sky_units[u].sampler;
    }
    kiu_sky_layers[kiu_sky_slot] = kiu_sky_layer + 1;
    if (kiu_sky_layer == 0) {
        kiu_sky_ages.Kept(kiu_sky_slot);
    }
}

// A test aid (AZAHARFRAME_DRAW_KINDS=1): each kind of draw when it comes for the first time, and
// every second how many of each there were.
static void NoteDrawKind(const PipelineInfo& info, const Pica::RegsInternal& regs, bool accelerate,
                         u32 vertices, u32 width, u32 height, u64 instance_hash) {
    struct Kind {
        u32 number, draws, most;
        u64 total;
        s64 seen;
    };
    static std::unordered_map<u64, Kind> kinds;
    static auto since = std::chrono::steady_clock::now();
    static s64 second = 0;
    const auto& tex = regs.texturing;
    const auto& om = regs.framebuffer.output_merger;
    u64 key = instance_hash;
    for (const u64 id : info.state.shader_ids) {
        key = Common::HashCombine(key, id);
    }
    const auto units = tex.GetTextures();
    for (const auto& unit : units) {
        if (unit.enabled) {
            key = Common::HashCombine(key, static_cast<u64>(unit.config.width) << 40 |
                                               static_cast<u64>(unit.config.height) << 20 |
                                               static_cast<u64>(unit.format) << 8 |
                                               static_cast<u64>(unit.config.type.Value()));
        }
    }
    key = Common::HashCombine(key, static_cast<u64>(width) << 32 | height);
    auto [it, is_new] = kinds.try_emplace(key, Kind{static_cast<u32>(kinds.size()), 0, 0, 0, 0});
    Kind& k = it->second;
    if (is_new || second - k.seen > 20) {
        std::string t;
        for (u32 i = 0; i < 3; ++i) {
            if (units[i].enabled) {
                t += fmt::format(" t{} {:08X} {}x{} f{} type{} wrap{}{} filter{}{}{} lod{}-{} bias{}",
                                 i, units[i].config.GetPhysicalAddress(),
                                 units[i].config.width.Value(), units[i].config.height.Value(),
                                 static_cast<u32>(units[i].format),
                                 static_cast<u32>(units[i].config.type.Value()),
                                 static_cast<u32>(units[i].config.wrap_s.Value()),
                                 static_cast<u32>(units[i].config.wrap_t.Value()),
                                 static_cast<u32>(units[i].config.mag_filter.Value()),
                                 static_cast<u32>(units[i].config.min_filter.Value()),
                                 static_cast<u32>(units[i].config.mip_filter.Value()),
                                 units[i].config.lod.min_level.Value(),
                                 units[i].config.lod.max_level.Value(),
                                 units[i].config.lod.bias.Value());
            }
        }
        LOG_INFO(Render_Vulkan,
                 "kinds: {} #{}: vs {:016X} gs {:016X} fs {:016X} {} verts {} topo {} into {}x{} "
                 "colour {:08X} depth {:08X} | blend {} test {} write {} func {} stencil {} alpha "
                 "{} | light {} fog {} proctex {} shadow {} cull {}{}",
                 is_new ? "new" : "back", k.number, info.state.shader_ids[0],
                 info.state.shader_ids[2], info.state.shader_ids[1],
                 accelerate ? "gpu" : "cpu", vertices,
                 static_cast<u32>(regs.pipeline.triangle_topology.Value()), width, height,
                 regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress(),
                 regs.framebuffer.framebuffer.GetDepthBufferPhysicalAddress(),
                 om.alphablend_enable.Value(), om.depth_test_enable.Value(),
                 om.depth_write_enable.Value(), static_cast<u32>(om.depth_test_func.Value()),
                 om.stencil_test.enable.Value(), om.alpha_test.enable.Value(),
                 regs.lighting.disable.Value() == 0, static_cast<u32>(tex.fog_mode.Value()),
                 tex.main_config.texture3_enable.Value(), regs.framebuffer.IsShadowRendering(),
                 static_cast<u32>(regs.rasterizer.cull_mode.Value()), t);
    }
    k.seen = second;
    ++k.draws;
    k.total += vertices;
    k.most = std::max(k.most, vertices);
    const auto now = std::chrono::steady_clock::now();
    if (now - since >= std::chrono::seconds(1)) {
        std::string all;
        for (auto& [_, kind] : kinds) {
            if (kind.draws != 0) {
                all += fmt::format(" {}:{}/{}", kind.number, kind.draws, kind.total);
                kind.draws = 0;
                kind.total = 0;
            }
        }
        LOG_INFO(Render_Vulkan, "kinds: second{}", all);
        since = now;
        ++second;
    }
}

bool RasterizerVulkan::Draw(bool accelerate, bool is_indexed) {
    MICROPROFILE_SCOPE(Vulkan_Drawing);
    // AzaharFrame kiugrid: the test aid AZAHARFRAME_KIU_HIDE_TEX leaves these textures' draws out.
    if (regs.texturing.main_config.texture0_enable
            ? VideoCore::Immersive::HideTexture(regs.texturing.texture0.GetPhysicalAddress())
            : VideoCore::Immersive::HideTexture(0xFFFFFFFFu)) { // FFFFFFFF: the untextured draws
        return true;
    }
    if (regs.texturing.main_config.texture0_enable && // AzaharVR: the camera's cone
        VideoCore::Immersive::CameraConeDraw(
            regs.texturing.texture0.GetPhysicalAddress(), regs.texturing.texture0.width.Value(),
            regs.texturing.texture0.height.Value(),
            static_cast<u32>(regs.texturing.texture0_format.Value()),
            accelerate ? regs.pipeline.num_vertices : static_cast<u32>(vertex_batch.size()),
            regs.framebuffer.output_merger.depth_test_enable.Value() != 0)) {
        return true;
    }
    // AzaharFrame kiuhs3a: HUD Opacity: another draw, or another target, after the pieces.
    const u32 color_address = regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress();
    // AzaharVR: a battle's 2D into its own picture, once for both eyes (kiu_hud_apart.h).
    using HudTake = KiuHudLayer::Take;
    const bool hud_draw = !accelerate && std::exchange(hud_apart, false) && !kiu_menu_draw;
    const HudTake hud_take =
        hud_draw ? kiu_hud_layer.Ask(VideoCore::KiuHudApart::g_live.Takes(), color_address)
                 : HudTake::No;
    const bool hud_taken = hud_take == HudTake::Yes;
    if (hud_draw && VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) {
        LOG_INFO(Render, "kiu hud: apart: {} at {:08X}",
                 hud_taken                 ? "taken"
                 : hud_take == HudTake::No ? "left in the picture"
                                           : "the other eye's, dropped",
                 color_address);
    }
    const bool hud_fades = !accelerate && hud_piece.Fades() && hud_take == HudTake::No;
    if (kiu_hud_fade.Active() && !(hud_fades && kiu_hud_fade.On(color_address))) {
        if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) {
            LOG_INFO(Render, "kiu draw: the HUD's fade ends");
        }
        kiu_hud_fade.Finish();
    }
    SyncDrawState();
    if (hud_take == HudTake::Drop) { // after what the registers said: the next draw goes by it too
        vertex_batch.clear();
        return true;
    }
    if (kiu_hud_layer.Open() && !kiu_menu_draw &&
        Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f ==
            VideoCore::KiuMenu::kTopWide) { // AzaharVR: a fade, a veil
        if (MayBeKiuFade()) {
            const auto& stage = regs.texturing.tev_stage0;
            const auto share = [](u32 v) { return static_cast<float>(v) / 255.0f; };
            kiu_hud_layer.Fade(color_address, share(stage.const_a.Value()),
                               {share(stage.const_r.Value()), share(stage.const_g.Value()),
                                share(stage.const_b.Value())});
        } else if (!accelerate && IsKiuVeil()) {
            const auto& c = vertex_batch.front().color;
            kiu_hud_layer.Fade(color_address, 1.0f - c.w, {c.x * c.w, c.y * c.w, c.z * c.w});
        }
    }
    const bool one_screen = VideoCore::KiuOneScreen::g_on.load(std::memory_order_relaxed);
    // AzaharVR: with a page's part to float while he plays, the 2D's draws come by the CPU.
    const bool of_ui =
        accelerate ? is_indexed : !kiu_menu_draw && VideoCore::KiuMenu::g_live.Plays();
    if (of_ui &&
        (VideoCore::KiuPowers::g_live.strip.load(std::memory_order_relaxed) ||
         one_screen)) { // kiupowers
        NoteKiuPowersDraw();
    }
    if (of_ui &&
        (VideoCore::KiuTalk::g_live.strip.load(std::memory_order_relaxed) ||
         one_screen)) { // kiutalk
        kiu_talk.Note(regs, memory);
    }
    if (of_ui &&
        (VideoCore::KiuHud2::g_live.part.load(std::memory_order_relaxed) ||
         one_screen)) { // kiuhud2
        kiu_hud2.Note(regs, memory);
    }
    kiu_hud2.NoteBar(regs, memory); // AzaharVR
    if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // AzaharFrame kiu133
        const auto& om = regs.framebuffer.output_merger;
        const auto& va = regs.pipeline.vertex_attributes;
        LOG_INFO(Render,
                 "kiu draw: tex0 {} {:08X} {}x{} fmt {} | verts {} {} attr0 {:08X} idx {:08X} | "
                 "blend {} src {} dst {} | depth test {} write {} | colour {:08X} | view {}x{} | "
                 "scissor {} {},{}..{},{} | cull {}",
                 regs.texturing.main_config.texture0_enable.Value(),
                 regs.texturing.texture0.GetPhysicalAddress(),
                 regs.texturing.texture0.width.Value(), regs.texturing.texture0.height.Value(),
                 static_cast<u32>(regs.texturing.texture0_format.Value()),
                 accelerate ? regs.pipeline.num_vertices : static_cast<u32>(vertex_batch.size()),
                 accelerate ? "gpu" : "cpu",
                 va.GetPhysicalBaseAddress() + va.attribute_loaders[0].data_offset,
                 va.GetPhysicalBaseAddress() + regs.pipeline.index_array.offset,
                 om.alphablend_enable.Value(), static_cast<u32>(om.alpha_blending.factor_source_rgb.Value()),
                 static_cast<u32>(om.alpha_blending.factor_dest_rgb.Value()),
                 om.depth_test_enable.Value(), om.depth_write_enable.Value(),
                 regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress(),
                 Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f,
                 Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f,
                 static_cast<u32>(regs.rasterizer.scissor_test.mode.Value()), // AzaharFrame kiuheart
                 regs.rasterizer.scissor_test.x1.Value(), regs.rasterizer.scissor_test.y1.Value(),
                 regs.rasterizer.scissor_test.x2.Value(), regs.rasterizer.scissor_test.y2.Value(),
                 static_cast<u32>(regs.rasterizer.cull_mode.Value()));
    }

    const bool shadow_rendering = regs.framebuffer.IsShadowRendering();
    const bool has_stencil = regs.framebuffer.HasStencil();

    const bool write_color_fb = shadow_rendering || pipeline_info.GetFinalColorWriteMask(instance);
    const bool write_depth_fb = pipeline_info.IsDepthWriteEnabled();
    const auto& fb_cfg = regs.framebuffer.framebuffer;
    const PAddr fb_color_addr = fb_cfg.GetColorBufferPhysicalAddress();
    const PAddr fb_depth_addr = fb_cfg.GetDepthBufferPhysicalAddress();
    const bool using_color_fb = fb_color_addr != 0 && write_color_fb;
    bool using_depth_fb =
        !shadow_rendering && fb_depth_addr != 0 &&
        (write_depth_fb || regs.framebuffer.output_merger.depth_test_enable != 0 ||
         (has_stencil && pipeline_info.state.depth_stencil.stencil_test_enable));
    bool invalidate_depth = using_depth_fb;

    // Keep the active pass's depth attachment bound across depthless draws on the same target so
    // tilers (Adreno) do not flush and reload the framebuffer on every 2D/effect draw.
    if (using_color_fb && !using_depth_fb && !shadow_rendering && fb_depth_addr != 0 &&
        !(hud_fades && !kiu_hud_fade.Active()) && renderpass_cache.HasActiveDepth() &&
        !pipeline_info.state.depth_stencil.depth_write_enable &&
        !pipeline_info.state.depth_stencil.stencil_test_enable &&
        active_pass.color_addr == fb_color_addr && active_pass.depth_addr == fb_depth_addr &&
        active_pass.width == fb_cfg.GetWidth() && active_pass.height == fb_cfg.GetHeight() &&
        active_pass.color_format == fb_cfg.color_format &&
        active_pass.depth_format == fb_cfg.depth_format) {
        const u32 depth_bpp = fb_cfg.depth_format == Pica::FramebufferRegs::DepthFormat::D16
                                  ? 2u
                                  : (fb_cfg.depth_format == Pica::FramebufferRegs::DepthFormat::D24
                                         ? 3u
                                         : 4u);
        const u64 depth_size =
            static_cast<u64>(fb_cfg.GetWidth()) * fb_cfg.GetHeight() * depth_bpp;
        const u64 depth_end = static_cast<u64>(fb_depth_addr) + depth_size;
        bool depth_sampled = false;
        for (const auto& texture : regs.texturing.GetTextures()) {
            if (!texture.enabled) {
                continue;
            }
            const PAddr tex_addr = texture.config.GetPhysicalAddress();
            const u64 tex_max_end =
                static_cast<u64>(tex_addr) +
                static_cast<u64>(texture.config.width) * texture.config.height * 4u;
            if (static_cast<u64>(tex_addr) < depth_end &&
                tex_max_end > static_cast<u64>(fb_depth_addr)) {
                depth_sampled = true;
                break;
            }
        }
        if (!depth_sampled) {
            using_depth_fb = true;
            invalidate_depth = false;
        }
    }

    const auto fb_helper =
        res_cache.GetFramebufferSurfaces(using_color_fb, using_depth_fb, invalidate_depth,
                                         write_depth_fb); // AzaharVR passthrough
    const Framebuffer* framebuffer = fb_helper.Framebuffer();
    if (!framebuffer->Handle()) {
        return true;
    }

    auto draw_rect = fb_helper.DrawRect();
    if (draw_rect.GetArea() == 0) {
        return true;
    }
    auto scissor_rect = fb_helper.Scissor();
    if (kiu_menu_draw) { // AzaharVR: into the menu's own picture, all of it
        using Compare = Pica::FramebufferRegs::CompareFunc;
        const Compare compare = regs.framebuffer.output_merger.depth_test_func;
        const bool is_bottom =
            Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f ==
            VideoCore::KiuMenu::kBottomWide;
        const auto layer =
            kiu_menu_dim ? *kiu_menu_dim
            : is_bottom  ? KiuMenuLayer::Bottom
                      : kiu_menu.LayerOf(fb_color_addr,
                                         framebuffer->color_id
                                             ? runtime.GetTrueStereo().EyeOf(
                                                   res_cache.GetSurface(framebuffer->color_id))
                                             : -1);
        if (layer == KiuMenuLayer::None || (kiu_menu_fade && !kiu_menu.Has(layer))) {
            return true;
        }
        framebuffer = kiu_menu.Begin(
            runtime, framebuffer->Scale(), framebuffer->Samples(),
            compare == Compare::GreaterThan || compare == Compare::GreaterThanOrEqual, layer);
        if (!framebuffer || !framebuffer->Handle()) {
            return true;
        }
        draw_rect = {0, framebuffer->RateHeight(), framebuffer->RateWidth(), 0};
        scissor_rect = {0, static_cast<s32>(framebuffer->RateHeight()),
                        static_cast<s32>(framebuffer->RateWidth()), 0};
        if (kiu_menu_dim) {
            KiuMenuLayer::Darken(pipeline_info.state.blending, !VideoCore::KiuMenu::g_live.Panel());
        } else if (kiu_menu_fade) {
            KiuMenuLayer::FadeOver(pipeline_info.state.blending);
        } else {
            KiuMenuLayer::SeeThrough(pipeline_info.state.blending, kiu_menu_by_color);
        }
        pipeline_info.state.rasterization.flip_viewport.Assign(0);
        vs_data_dirty |= std::exchange(vs_data.flip_viewport, false);
    }
    VideoCore::KiuHudApart::Viewport hud_view;
    if (hud_taken) { // AzaharVR
        const KiuHudLayer::Picture& picture = kiu_hud_layer.Begin(runtime);
        VideoCore::KiuHudApart::Bounds box;
        for (const HardwareVertex& v : vertex_batch) {
            box.AddDrawn({v.position.x, v.position.y, v.position.z, v.position.w}, vr_factor,
                         vr_factor_y);
        }
        kiu_hud_layer.Use(box.OnScreen());
        framebuffer = picture.framebuffer.get();
        hud_view = VideoCore::KiuHudApart::ViewportFor(picture.rect);
        draw_rect = {0, framebuffer->RateHeight(), framebuffer->RateWidth(), 0};
        scissor_rect = {0, static_cast<s32>(framebuffer->RateHeight()),
                        static_cast<s32>(framebuffer->RateWidth()), 0};
        pipeline_info.state.rasterization.flip_viewport.Assign(0);
        vs_data_dirty |= std::exchange(vs_data.flip_viewport, false);
    }

    pipeline_info.state.attachments.color = framebuffer->Format(SurfaceType::Color);
    pipeline_info.state.attachments.depth = framebuffer->Format(SurfaceType::Depth);
    renderpass_cache.PrepareDensity(framebuffer, draw_rect); // AzaharVR foveation: may submit
    pipeline_info.density = static_cast<bool>(renderpass_cache.Density(framebuffer));
    pipeline_info.state.attachments.sample_count = framebuffer->Samples();

    // Update scissor uniforms
    const auto [scissor_x1, scissor_y2, scissor_x2, scissor_y1] = scissor_rect;
    if (fs_data.scissor_x1 != scissor_x1 || fs_data.scissor_x2 != scissor_x2 ||
        fs_data.scissor_y1 != scissor_y1 || fs_data.scissor_y2 != scissor_y2) {

        fs_data.scissor_x1 = scissor_x1;
        fs_data.scissor_x2 = scissor_x2;
        fs_data.scissor_y1 = scissor_y1;
        fs_data.scissor_y2 = scissor_y2;
        fs_data_dirty = true;
    }

    // AzaharFrame kiuhs3a: HUD Opacity: what is behind a piece is kept (not in a pass yet, or the
    // pass of the pieces before it).
    if (hud_fades && framebuffer->color_id && framebuffer->color_level == 0 &&
        !framebuffer->shadow_rendering) {
        const auto viewport = fb_helper.Viewport();
        if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) {
            LOG_INFO(Render, "kiu draw: the HUD's fade, {}", kiu_hud_fade.Active() ? "on" : "begins");
        }
        kiu_hud_fade.Begin(hud_piece, color_address, framebuffer,
                           res_cache.GetSurface(framebuffer->color_id), draw_rect, viewport.x,
                           viewport.y, viewport.width, viewport.height);
    }

    // Sync and bind the texture surfaces
    num_sampled = 0; // AzaharFrame gpumerge
    SyncTextureUnits(framebuffer);
    SyncUtilityTextures(framebuffer);

    // Sync and bind the shader
    // AzaharVR: with Z-buffering the viewport applies the PICA depth range, the shader writes no
    // depth and the GPU can reject hidden fragments early (video_core/draw_savings.h). The same
    // range goes to the draws made again from pipeline_info (True 3D's right eye, the sky kept).
    const auto depth_range = VideoCore::DrawSavings::DepthRangeOf(
        regs.rasterizer, shadow_rendering,
        instance.GetDriverID() == vk::DriverIdKHR::eMesaTurnip);
    VideoCore::DrawSavings::Note(depth_range.path);
    // A draw that writes no colour (a stencil mask, depth-only geometry) still has the scene's
    // lighting and combiner state set. Unless the alpha test can drop fragments by it, or the
    // shader writes a shadow map itself, what that state computes goes nowhere: such a draw
    // gets a shader without it (Azahar RF). No colour attachment is bound for it either, so
    // nothing drawn again from pipeline_info can turn its colour back on.
    const auto& alpha_test = regs.framebuffer.output_merger.alpha_test;
    const bool color_unused =
        !write_color_fb && !shadow_rendering &&
        (alpha_test.enable == 0 ||
         alpha_test.func == Pica::FramebufferRegs::CompareFunc::Always) &&
        VideoCore::DrawSavings::g_depth_only_shader.load(std::memory_order_relaxed);
    if (color_unused) {
        VideoCore::DrawSavings::g_colorless_draws.fetch_add(1, std::memory_order_relaxed);
    }
    pipeline_cache.UseFragmentShader(regs, user_config,
                                     {.depth_from_viewport = depth_range.FromViewport(),
                                      .color_unused = color_unused,
                                      .skip_black_lights =
                                          VideoCore::DrawSavings::g_skip_black_lights.load(
                                              std::memory_order_relaxed)});
    pipeline_info.dynamic_info.depth_min = depth_range.min;
    pipeline_info.dynamic_info.depth_max = depth_range.max;

    // Sync the LUTs within the texture buffer
    SyncAndUploadLUTs();
    SyncAndUploadLUTsLF();
    if (const float hud = HudShiftFor(framebuffer, false); hud != vs_data.vr_hud_shift) {
        vs_data.vr_hud_shift = hud; // Next-gen 3D: HUD Depth, this draw's eye
        vs_data_dirty = true;
    }
    if (kiu_words_put && framebuffer->color_id) { // AzaharVR
        NoteKiuWords(res_cache.GetSurface(framebuffer->color_id));
    }
    { // Next-gen 3D: True 3D's sky (vr_sky_draw.h)
        static const bool wanted =
            VideoCore::SkyDraw::Wanted(std::getenv("AZAHARVR_TRUE3D_SKY"));
        const u32 vertices = accelerate ? static_cast<u32>(regs.pipeline.num_vertices)
                                        : static_cast<u32>(vertex_batch.size());
        sky_draw = wanted && Settings::values.vr_synthetic_3d.GetValue() == 2 &&
                   using_color_fb && !shadow_rendering &&
                   sky_pictures.Draw(
                       fb_color_addr, fb_depth_addr,
                       regs.framebuffer.output_merger.depth_test_enable.Value() != 0, vertices);
    }
    SyncLeftEyeShift(framebuffer); // AzaharVR holo: Window Parallax with True 3D
    UploadUniforms(accelerate);
    // AzaharFrame oot: a draw through the game's patched world camera (vr_immersive.h).
    if (accelerate && vr_screen_texture) {
        NoteScreenTexture(); // AzaharVR
    }
    if (accelerate && vr_world_uniforms) {
        VideoCore::Immersive::OnWorldDraw(vr_world_tan_half_y, vr_world_aspect,
                                          vr_world_far_valid, vr_world_far_ndc,
                                          vr_world_near_k, vr_world_across, vr_world_eye,
                                          vr_world_p00);
        // AzaharFrame kiuvr: the same rows for Kid Icarus: Uprising's first person trace.
        if (VideoCore::Immersive::g_world_view_tap.wanted.load(std::memory_order_relaxed)) {
            VideoCore::Immersive::g_world_view_tap.Store(vr_world_eye);
        }
    }

    // AzaharFrame kiu133: Pit Opacity: his draws found (phase 1 and 2), and those the game
    // draws opaque blended with a constant alpha (the next draw's SyncDrawState puts it back).
    if (accelerate && regs.framebuffer.output_merger.depth_test_enable) {
        const auto& va = regs.pipeline.vertex_attributes;
        const u32 attr0 = va.GetPhysicalBaseAddress() + va.attribute_loaders[0].data_offset;
        auto& pit = VideoCore::Immersive::g_pit_draws;
        pit.Seen(attr0);
        const float alpha = pit.AlphaFor(attr0);
        auto& b = pipeline_info.state.blending;
        using F = Pica::FramebufferRegs::BlendFactor;
        const bool opaque = !b.blend_enable ||
                            (b.src_color_blend_factor == F::One && b.dst_color_blend_factor == F::Zero);
        if (alpha < 1.0f && opaque && !b.rgb_blend_emulation && !b.alpha_blend_emulation) {
            b.blend_enable = 1;
            b.color_blend_eq.Assign(Pica::FramebufferRegs::BlendEquation::Add);
            b.alpha_blend_eq.Assign(Pica::FramebufferRegs::BlendEquation::Add);
            b.src_color_blend_factor.Assign(F::ConstantAlpha);
            b.dst_color_blend_factor.Assign(F::OneMinusConstantAlpha);
            b.src_alpha_blend_factor.Assign(F::ConstantAlpha);
            b.dst_alpha_blend_factor.Assign(F::OneMinusConstantAlpha);
            const u32 a8 = static_cast<u32>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
            pipeline_info.dynamic_info.blend_color =
                (pipeline_info.dynamic_info.blend_color & 0x00FFFFFFu) | (a8 << 24);
        }
    }

    // AzaharVR: the sky kept, or the one kept drawn first where the game leaves it out (kiu_sky.h).
    kiu_sky_step = VideoCore::KiuSky::Step::None;
    if (!VideoCore::KiuSky::g_on.load(std::memory_order_relaxed)) {
        if (kiu_sky_ages.AnyKept()) {
            KiuSkyDrop();
        }
    } else if (accelerate && vr_world_uniforms && using_color_fb && vr_immersive_mode == 3 &&
               VideoCore::KiuClear::g_on.load(std::memory_order_relaxed)) {
        kiu_sky_step = KiuSkyBefore(is_indexed, fb_color_addr, fb_depth_addr);
    }

    // Begin rendering
    renderpass_cache.Sampling({sampled.data(), num_sampled}); // AzaharFrame gpumerge
    const u32 probe_vcount = accelerate ? static_cast<u32>(regs.pipeline.num_vertices)
                                        : static_cast<u32>(vertex_batch.size());
    EyeSceneProbe(framebuffer, draw_rect, probe_vcount,
                  accelerate && vr_world_uniforms); // Next-gen 3D: before this draw is recorded
    renderpass_cache.BeginRendering(framebuffer, draw_rect);
    active_pass = {
        .color_addr = using_color_fb && !kiu_menu_draw && !hud_taken ? fb_color_addr : 0u,
        .depth_addr = using_depth_fb && !kiu_menu_draw && !hud_taken ? fb_depth_addr : 0u,
        .width = fb_cfg.GetWidth(),
        .height = fb_cfg.GetHeight(),
        .color_format = fb_cfg.color_format,
        .depth_format = fb_cfg.depth_format,
    };
    if (renderpass_cache.Timing()) { // AzaharFrame gpupasses: the world's or 2D (as kiuhs3 tells)
        renderpass_cache.NoteDraw(
            (accelerate && vr_world_uniforms) ||
                regs.framebuffer.output_merger.depth_test_enable != 0,
            static_cast<u32>(Pica::f24::FromRaw(regs.rasterizer.viewport_size_x).ToFloat32() * 2.0f),
            static_cast<u32>(Pica::f24::FromRaw(regs.rasterizer.viewport_size_y).ToFloat32() * 2.0f));
    }
    if (using_color_fb && VideoCore::KiuClear::g_on.load(std::memory_order_relaxed)) {
        // AzaharFrame kiuhs3: the world's, or one of its draws shaded on the CPU (which comes first
        // is not always the same); the 2D's are not depth tested.
        ClearKiuPicture(vr_immersive_mode == 3 &&
                            ((accelerate && vr_world_uniforms) ||
                             regs.framebuffer.output_merger.depth_test_enable != 0),
                        draw_rect);
    }

    // Configure viewport and scissor
    const auto viewport = fb_helper.Viewport();
    pipeline_info.dynamic_info.viewport = Common::Rectangle<s32>{
        viewport.x,
        viewport.y,
        viewport.x + viewport.width,
        viewport.y + viewport.height,
    };
    if (kiu_menu_draw) { // AzaharVR
        pipeline_info.dynamic_info.viewport = {0, 0, static_cast<s32>(framebuffer->RateWidth()),
                                               static_cast<s32>(framebuffer->RateHeight())};
    }
    pipeline_info.dynamic_info.scissor = draw_rect;
    if (kiu_menu_draw && kiu_menu_clip) { // the picture is kept turned: x is up it, y to its left
        const float scale = static_cast<float>(framebuffer->Scale());
        const u32 wide = framebuffer->RateHeight(), high = framebuffer->RateWidth();
        const auto at = [scale](float v, u32 most) {
            return static_cast<u32>(
                std::lround(std::clamp(v * scale, 0.0f, static_cast<float>(most))));
        };
        const auto& c = *kiu_menu_clip;
        pipeline_info.dynamic_info.scissor = {high - at(c.y1, high), wide - at(c.x0, wide),
                                              high - at(c.y0, high), wide - at(c.x1, wide)};
    }
    if (hud_taken) { // AzaharVR: over black
        pipeline_info.dynamic_info.viewport = {hud_view.x, hud_view.y, hud_view.x + hud_view.width,
                                               hud_view.y + hud_view.height};
        pipeline_info.dynamic_info.scissor = {0, VideoCore::KiuHudApart::kWide,
                                              VideoCore::KiuHudApart::kHigh, 0};
    }
    if (kiu_sky_step == VideoCore::KiuSky::Step::Replay) { // AzaharVR: kiu_sky.h
        KiuSkyReplay(pipeline_info.dynamic_info.viewport, draw_rect);
    }

    if (using_color_fb) {
        redrawn.Note(fb_color_addr); // AzaharVR
    }

    // Draw the vertex batch
    draw_recorded = false;
    bool succeeded = true;
    if (accelerate) {
        succeeded = AccelerateDrawBatchInternal(is_indexed);
        // AzaharVR: the sky kept (kiu_sky.h); its colour sampled now and then too, for the clear
        // when the kept one cannot be drawn or has expired.
        if (kiu_sky_step == VideoCore::KiuSky::Step::Keep && draw_recorded) {
            KiuSkyKeep(is_indexed);
        }
        if (using_color_fb && VideoCore::KiuSky::g_on.load(std::memory_order_relaxed) &&
            VideoCore::KiuClear::g_on.load(std::memory_order_relaxed)) {
            NoteKiuSky(kiu_sky_step == VideoCore::KiuSky::Step::Keep && kiu_sky_layer == 0,
                       framebuffer, draw_rect);
        }
    } else {
        if (using_color_fb) {
            kiu_sky_only = false; // AzaharVR: kiu_sky.h
        }
        if (pipeline_cache.BindPipeline(pipeline_info, !async_shaders || !MayLeaveOut())) {
            const u32 vertex_count = static_cast<u32>(vertex_batch.size());
            const u32 vertex_size = vertex_count * sizeof(HardwareVertex);
            const auto [buffer, offset, _] = stream_buffer.Map(vertex_size, sizeof(HardwareVertex));

            std::memcpy(buffer, vertex_batch.data(), vertex_size);
            stream_buffer.Commit(vertex_size);

            draw_recorded = true;
            eye_draw = {.valid = true,
                        .software = true,
                        .vertex_count = vertex_count,
                        .software_offset = offset}; // Next-gen 3D

            scheduler.Record([this, offset = offset, vertex_count](vk::CommandBuffer cmdbuf) {
                cmdbuf.bindVertexBuffers(0, stream_buffer.Handle(), offset);
                cmdbuf.draw(vertex_count, 1, 0, 0);
            });
            if (hud_taken) { // AzaharVR: and over white
                constexpr u32 kHalf = VideoCore::KiuHudApart::kWide;
                auto& dynamic = pipeline_info.dynamic_info;
                dynamic.viewport.top += static_cast<s32>(kHalf);
                dynamic.viewport.bottom += static_cast<s32>(kHalf);
                dynamic.scissor = {0, 2 * kHalf, VideoCore::KiuHudApart::kHigh, kHalf};
                pipeline_cache.BindPipeline(pipeline_info, true);
                scheduler.Record([vertex_count](vk::CommandBuffer cmdbuf) {
                    cmdbuf.draw(vertex_count, 1, 0, 0);
                });
            }
        }
    }

    static const bool draw_kinds = std::getenv("AZAHARFRAME_DRAW_KINDS") != nullptr;
    if (draw_kinds) {
        NoteDrawKind(pipeline_info, regs, accelerate,
                     accelerate ? regs.pipeline.num_vertices
                                : static_cast<u32>(vertex_batch.size()),
                     draw_rect.GetWidth(), draw_rect.GetHeight(),
                     pipeline_info.state.OptimizedHash(instance));
    }
    if (succeeded) { // Next-gen 3D: True 3D's right eye
        DrawRightEye(framebuffer, draw_rect);
    }
    eye_draw.valid = false;
    vertex_batch.clear();
    return succeeded;
}

float RasterizerVulkan::HudShiftFor(const Framebuffer* framebuffer, bool right_draw) {
    const s32 hud_depth = Settings::values.vr_hud_depth.GetValue();
    // AzaharVR: a share of the picture's width: as deep in one wider than the game's own.
    const float wide = VideoCore::KiuHud::g_wide.factor.load(std::memory_order_relaxed);
    if (hud_depth == 0 || !framebuffer->color_id || framebuffer->shadow_rendering) {
        return 0.0f;
    }
    const Surface& color = res_cache.GetSurface(framebuffer->color_id);
    // A draw that reads a picture the game drew lays its scene in (Pokemon X): not a HUD piece
    for (const EyeUnitBound& unit : eye_units) {
        if (unit.surface && unit.surface != &color &&
            unit.surface->type == VideoCore::SurfaceType::Color &&
            True(unit.surface->flags & VideoCore::SurfaceFlagBits::RenderTarget)) {
            return 0.0f;
        }
    }
    // The sign of a shift along clip y on the screen (the transfer may flip the picture)
    const float axis = VideoCore::DepthShift::g_top_axis_sign.load(std::memory_order_relaxed);
    if (right_draw) { // True 3D's right eye
        return axis * VideoCore::HudSpacing::HudShiftNow(hud_depth, true) / wide;
    }
    auto& stereo = runtime.GetTrueStereo();
    if (VideoCore::DepthShift::g_top_mono.load(std::memory_order_relaxed)) {
        // One picture: only True 3D has a left eye of its own (Depth Shift moves its layers itself)
        const bool true_3d = Settings::values.vr_synthetic_3d.GetValue() == 2 &&
                             Settings::values.factor_3d.GetValue() > 0 && stereo.IsTarget(color);
        return true_3d ? axis * VideoCore::HudSpacing::HudShiftNow(hud_depth, false) / wide
                       : 0.0f;
    }
    const int eye = stereo.EyeOf(color); // a game that draws both eyes: the buffer's eye
    return eye < 0 ? 0.0f
                   : axis * VideoCore::HudSpacing::HudShiftNow(hud_depth, eye == 1) / wide;
}

void RasterizerVulkan::EyeSceneProbe(const Framebuffer* framebuffer,
                                     const Common::Rectangle<u32>& draw_rect, u32 vertex_count,
                                     bool is_world) {
    auto& stereo = runtime.GetTrueStereo();
    const u32 synth_mode = Settings::values.vr_synthetic_3d.GetValue();
    // Track PICA200 W-buffering (linear depth) vs Z-buffering (hyperbolic depth) per depth target,
    // weighted by 3D vertex count so tiny 2D Z-buffered quads can never outvote W-buffered 3D world
    // meshes. Also snapshot the 3D depth buffer before any 2D fullscreen depth-overwrite pass.
    if (framebuffer->depth_id && !framebuffer->shadow_rendering &&
        regs.framebuffer.output_merger.depth_write_enable.Value()) {
        Surface& depth_surface = res_cache.GetSurface(framebuffer->depth_id);
        const bool depth_tested = regs.framebuffer.output_merger.depth_test_enable.Value() != 0;
        const bool is_3d_world = depth_tested && (is_world || vertex_count > 6u);
        if (is_3d_world) {
            const u32 weight = std::max<u32>(1u, vertex_count);
            depth_surface.depth_shown = false; // new 3D depth: this frame's, not the shown one
            if (regs.rasterizer.depthmap_enable == Pica::RasterizerRegs::DepthBuffering::WBuffering) {
                depth_surface.depth_draws_w += weight;
            } else {
                depth_surface.depth_draws_z += weight;
            }
        } else if (synth_mode != 0 && depth_surface.depth_draws_w + depth_surface.depth_draws_z >= 12u) {
            // A 2D quad with depth_write enabled (e.g. fade/bloom/UI overwrite at constant depth)
            // is about to overwrite a populated 3D depth buffer: preserve the 3D depth first.
            stereo.KeepDepth(depth_surface, "2D depth overwrite");
            if (synth_mode == 2 && stereo.SceneNow().color && stereo.SceneNow().depth == &depth_surface) {
                runtime.GetDepthShift().ProbeScene(*stereo.SceneNow().color, depth_surface,
                                                   stereo.SceneNow().rect);
                stereo.SceneNow() = {};
            }
        }
    }
    if (synth_mode == 1) {
        // Depth Shift: the scene before its 2D layers (a draw without depth into the shown buffer)
        if (framebuffer->color_id && !framebuffer->shadow_rendering &&
            framebuffer->color_level == 0) {
            stereo.LayerDraw(res_cache.GetSurface(framebuffer->color_id),
                             framebuffer->depth_id &&
                                 regs.framebuffer.output_merger.depth_test_enable.Value());
        }
        return;
    }
    if (synth_mode != 2) {
        return;
    }
    auto& scene = stereo.SceneNow();
    Surface* color = framebuffer->color_id ? &res_cache.GetSurface(framebuffer->color_id) : nullptr;
    // The scene's buffer is left (a draw into another): its depth is the scene's, still
    if (scene.color && color != scene.color) {
        Surface* probe_depth = scene.depth;
        if (probe_depth) {
            if (Surface* kept = stereo.KeptDepthFor(*probe_depth)) {
                const u32 cur_v = probe_depth->depth_draws_w + probe_depth->depth_draws_z;
                const u32 kept_v = kept->depth_draws_w + kept->depth_draws_z;
                if (cur_v < 12u || kept_v >= cur_v) {
                    probe_depth = kept;
                }
            }
            if (probe_depth->depth_draws_w + probe_depth->depth_draws_z >= 12u) {
                runtime.GetDepthShift().ProbeScene(*scene.color, *probe_depth, scene.rect);
            }
        }
        scene = {};
    }
    if (color && framebuffer->depth_id && !framebuffer->shadow_rendering &&
        stereo.IsSource(*color)) {
        scene = {color, &res_cache.GetSurface(framebuffer->depth_id), draw_rect};
    }
}

namespace {
/// True 3D's vertex shift of one eye's worth at 3D Depth `depth_pct`, NDC across (NDC is 2 wide),
/// its sign on the screen from the transfer's. AZAHARVR_TRUE3D_SIDE=-1 turns it round.
float TrueThreeDEyeNdc(u32 depth_pct) {
    static const float side = [] {
        const char* v = std::getenv("AZAHARVR_TRUE3D_SIDE");
        return v && std::string_view{v} == "-1" ? -1.0f : 1.0f;
    }();
    return 2.0f * VideoCore::DepthShift::kMaxShiftPerEye *
           (static_cast<float>(std::min(depth_pct, 100u)) / 100.0f) * side *
           VideoCore::DepthShift::g_top_axis_sign.load(std::memory_order_relaxed);
}
} // namespace

void RasterizerVulkan::SyncLeftEyeShift(const Framebuffer* framebuffer) {
    float shift = 0.0f;
    parallax_holo = 0.0f;
    const float holo =
        std::clamp(VideoCore::DepthShift::g_holo_frame.load(std::memory_order_relaxed), -1.0f, 1.0f);
    const u32 depth_pct = std::min(Settings::values.factor_3d.GetValue(), 100u);
    if (holo != 0.0f && Settings::values.vr_synthetic_3d.GetValue() == 2 && depth_pct > 0 &&
        VideoCore::DepthShift::g_top_mono.load(std::memory_order_relaxed) &&
        framebuffer->color_id && !framebuffer->shadow_rendering &&
        framebuffer->color_level == 0) {
        auto& stereo = runtime.GetTrueStereo();
        Surface& color = res_cache.GetSurface(framebuffer->color_id);
        Surface* depth = framebuffer->depth_id ? &res_cache.GetSurface(framebuffer->depth_id)
                                               : nullptr;
        // The draws DrawRightEye draws again, less the passes over a right eye (no shift there)
        bool reads_right = false;
        for (const EyeUnitBound& unit : eye_units) {
            reads_right |= unit.surface && unit.surface != &color && stereo.Fresh(*unit.surface);
        }
        const bool target = stereo.IsTarget(color) || (reads_right && eye_units_ok);
        const bool post_process_reads_right =
            reads_right && (!depth || !regs.framebuffer.output_merger.depth_test_enable.Value());
        if (target && !post_process_reads_right) {
            parallax_holo = holo;
            shift = holo * TrueThreeDEyeNdc(depth_pct);
            const bool draw_wbuffer = regs.rasterizer.depthmap_enable ==
                                      Pica::RasterizerRegs::DepthBuffering::WBuffering;
            const auto set = [this](float& field, float value) {
                if (field != value) {
                    field = value;
                    vs_data_dirty = true;
                }
            };
            set(vs_data.vr_eye_conv,
                sky_draw ? 0.0f : runtime.GetDepthShift().Convergence(draw_wbuffer));
            set(vs_data.vr_eye_reversed,
                depth && VideoCore::DepthShift::Reversed(depth->sky_clear_depth) ? 1.0f : 0.0f);
            set(vs_data.vr_eye_depth_scale, fs_data.depth_scale);
            set(vs_data.vr_eye_depth_offset, fs_data.depth_offset);
            set(vs_data.vr_eye_wbuffer, draw_wbuffer ? 1.0f : 0.0f);
        }
    }
    if (vs_data.vr_eye_shift != shift) {
        vs_data.vr_eye_shift = shift;
        vs_data_dirty = true;
    }
}

void RasterizerVulkan::DrawRightEye(const Framebuffer* framebuffer,
                                    const Common::Rectangle<u32>& draw_rect) {
    auto& stereo = runtime.GetTrueStereo();
    const u32 depth_pct = std::min(Settings::values.factor_3d.GetValue(), 100u);
    // Only for a game that shows one picture: one that draws both eyes keeps its own
    const bool on = Settings::values.vr_synthetic_3d.GetValue() == 2 && depth_pct > 0 &&
                    VideoCore::DepthShift::g_top_mono.load(std::memory_order_relaxed);
    if (Settings::values.vr_synthetic_3d.GetValue() == 1) {
        stereo.DropEyes(); // Depth Shift keeps the targets and its layer copies
        return;
    }
    if (!on) {
        stereo.Clear(); // nothing when there was none
        return;
    }
    Surface* color = framebuffer->color_id ? &res_cache.GetSurface(framebuffer->color_id) : nullptr;
    Surface* depth = framebuffer->depth_id ? &res_cache.GetSurface(framebuffer->depth_id) : nullptr;
    // A draw into a target, or one that reads a right eye (a pass over a copy of a target): the
    // right eye's draw too
    bool reads_right = false;
    for (const EyeUnitBound& unit : eye_units) {
        reads_right |= unit.surface && unit.surface != color && stereo.Fresh(*unit.surface);
    }
    const bool target = color && !framebuffer->shadow_rendering && framebuffer->color_level == 0 &&
                        (stereo.IsTarget(*color) || (reads_right && eye_units_ok));
    if (target && stereo.IsTarget(*color)) {
        // What it reads that the game drew is a part of the picture: a target too, from the
        // next frame on
        for (const EyeUnitBound& unit : eye_units) {
            if (unit.surface && unit.surface != color &&
                unit.surface->type == VideoCore::SurfaceType::Color &&
                True(unit.surface->flags & VideoCore::SurfaceFlagBits::RenderTarget)) {
                stereo.MarkSource(*unit.surface);
            }
        }
    }
    if (!draw_recorded) {
        // Draw was skipped (e.g. Async Shader Compilation): nothing was written to the left eye,
        // so keep the right eye intact instead of marking it stale and overwriting it mid-frame.
        return;
    }
    if (!target || !eye_draw.valid) {
        // A write the right eyes do not get: they are copied again before their next draw
        if (color) {
            stereo.Stale(*color);
        }
        if (depth) {
            stereo.Stale(*depth);
        }
        return;
    }
    Surface* right_color = stereo.Right(*color);
    Surface* right_depth = depth ? stereo.Right(*depth) : nullptr;
    if (!right_color || (depth && !right_depth)) {
        return;
    }
    Framebuffer* right = stereo.FramebufferFor(*framebuffer, right_color, right_depth);
    if (!right || !right->Handle()) {
        return;
    }

    // The right eye's textures: a right eye where there is one (a copy of it where the left
    // read a copy: a feedback loop, blend emulation), else the left's. Before the pass begins:
    // a copy view records a copy.
    std::array<vk::ImageView, 4> right_views{};
    bool rebind = false;
    if (eye_units_ok) {
        for (std::size_t i = 0; i < eye_units.size(); i++) {
            const EyeUnitBound& unit = eye_units[i];
            right_views[i] = unit.view;
            if (!unit.surface) {
                continue;
            }
            Surface* r = unit.surface == color ? right_color
                         : stereo.Fresh(*unit.surface) ? stereo.RightIfAny(*unit.surface)
                                                       : nullptr;
            if (r) {
                right_views[i] = unit.copy ? r->CopyImageView() : r->ImageView();
                rebind = true;
            }
        }
    }
    const vk::DescriptorSet left_textures =
        pipeline_cache.BoundSets()[static_cast<u32>(DescriptorHeapType::Texture)];
    if (rebind) {
        const vk::DescriptorSet set = pipeline_cache.Acquire(DescriptorHeapType::Texture);
        for (std::size_t i = 0; i < eye_units.size(); i++) {
            if (eye_units[i].bound) {
                update_queue.AddImageSampler(set, static_cast<u32>(i), 0, right_views[i],
                                             eye_units[i].sampler);
            }
        }
    }

    // The right eye's vertex shift (glsl_shader_gen.cpp EyeShift): both eyes' worth, the left
    // is the game's own (moved by Window Parallax's parallax_holo, SyncLeftEyeShift: the right
    // by as much again). When `reads_right` is true on a depth-disabled post-process pass reading
    // an already-stereo right-eye target, do not apply a second vertex shift. Depth-tested 3D
    // meshes that sample an auxiliary render target (e.g. shadow/light/env pass) still keep their
    // full vertex shift.
    const bool post_process_reads_right =
        reads_right && (!depth || !regs.framebuffer.output_merger.depth_test_enable.Value());
    const bool draw_wbuffer =
        regs.rasterizer.depthmap_enable == Pica::RasterizerRegs::DepthBuffering::WBuffering;
    vs_data.vr_eye_shift =
        post_process_reads_right ? 0.0f : (2.0f + parallax_holo) * TrueThreeDEyeNdc(depth_pct);
    // Without a convergence depth EyeShift moves everything as the far plane: the sky
    vs_data.vr_eye_conv = sky_draw ? 0.0f : runtime.GetDepthShift().Convergence(draw_wbuffer);
    vs_data.vr_eye_reversed =
        depth && VideoCore::DepthShift::Reversed(depth->sky_clear_depth) ? 1.0f : 0.0f;
    vs_data.vr_eye_depth_scale = fs_data.depth_scale;
    vs_data.vr_eye_depth_offset = fs_data.depth_offset;
    vs_data.vr_hud_shift = HudShiftFor(framebuffer, true);
    vs_data.vr_eye_wbuffer = draw_wbuffer ? 1.0f : 0.0f;
    vs_data_dirty = true;
    UploadUniforms(false);

    const bool left_density = pipeline_info.density;
    renderpass_cache.PrepareDensity(right, draw_rect); // AzaharVR foveation: may submit
    pipeline_info.density = static_cast<bool>(renderpass_cache.Density(right));
    renderpass_cache.BeginRendering(right, draw_rect);
    if (pipeline_cache.BindPipeline(pipeline_info, true)) {
        if (eye_draw.software) {
            scheduler.Record([this, offset = eye_draw.software_offset,
                              count = eye_draw.vertex_count](vk::CommandBuffer cmdbuf) {
                cmdbuf.bindVertexBuffers(0, stream_buffer.Handle(), offset);
                cmdbuf.draw(count, 1, 0, 0);
            });
        } else {
            scheduler.Record([this, d = eye_draw, idx_off = index_offset_now,
                              idx_type = index_type_now](vk::CommandBuffer cmdbuf) {
                std::array<vk::DeviceSize, 16> offsets;
                std::transform(d.bindings.begin(), d.bindings.end(), offsets.begin(),
                               [](u32 offset) { return static_cast<vk::DeviceSize>(offset); });
                cmdbuf.bindVertexBuffers(0, d.binding_count, vertex_buffers.data(),
                                         offsets.data());
                if (d.is_indexed) {
                    cmdbuf.bindIndexBuffer(stream_buffer.Handle(), idx_off, idx_type);
                    cmdbuf.drawIndexed(d.vertex_count, 1, 0, d.vertex_offset, 0);
                } else {
                    cmdbuf.draw(d.vertex_count, 1, 0, 0);
                }
            });
        }
    }
    // Back to the left eye: the next draw's uniforms without the shift, its own pass
    renderpass_cache.EndRendering(VideoCore::GpuPasses::Why::Target);
    if (rebind) {
        pipeline_cache.RestoreBound(DescriptorHeapType::Texture, left_textures);
    }
    pipeline_info.density = left_density;
    vs_data.vr_eye_shift = 0.0f;
    vs_data.vr_hud_shift = HudShiftFor(framebuffer, false);
    vs_data_dirty = true;
}

void RasterizerVulkan::SyncTextureUnits(const Framebuffer* framebuffer) {
    using TextureType = Pica::TexturingRegs::TextureConfig::TextureType;

    const auto pica_textures = regs.texturing.GetTextures();
    const bool use_cube_heap =
        pica_textures[0].enabled && pica_textures[0].config.type == TextureType::ShadowCube;
    const auto texture_set = pipeline_cache.Acquire(use_cube_heap ? DescriptorHeapType::Texture
                                                                  : DescriptorHeapType::Texture);

    eye_units = {}; // Next-gen 3D: True 3D's right draw binds these again (DrawRightEye)
    eye_units_ok = true;
    kiu_sky_units = {}; // AzaharVR: kiu_sky.h
    kiu_sky_unit3 = false;
    for (u32 texture_index = 0; texture_index < pica_textures.size(); ++texture_index) {
        const auto& texture = pica_textures[texture_index];

        // If the texture unit is disabled bind a null surface to it
        if (!texture.enabled) {
            switch (texture.config.type.Value()) {
            case TextureType::TextureCube:
            case TextureType::ShadowCube: {
                // AzaharFrame savemem: the null sampler (there is one), never a surface's id:
                // NULL_SURFACE_CUBE_ID is 1, and sampler 1 does not exist in a fresh cache (right
                // after a state load, before the game's first texture), so its "handle" was
                // whatever lay past the sampler array, written into the descriptor set:
                // vkUpdateDescriptorSets crashed in Turnip (Kid Icarus, a disabled cube unit 1)
                const Sampler& null_sampler = res_cache.GetSampler(VideoCore::NULL_SAMPLER_ID);
                if (instance.IsNullDescriptorSupported()) {
                    EyeUnit(texture_set, texture_index, vk::ImageView{},
                                                 null_sampler.Handle());
                } else {
                    Surface& null_surface = res_cache.GetSurface(VideoCore::NULL_SURFACE_CUBE_ID);
                    EyeUnit(texture_set, texture_index,
                                                 null_surface.ImageView(), null_sampler.Handle());
                }
                break;
            }
            default: {
                const Sampler& null_sampler = res_cache.GetSampler(VideoCore::NULL_SAMPLER_ID);
                if (instance.IsNullDescriptorSupported()) {
                    EyeUnit(texture_set, texture_index, vk::ImageView{},
                                                 null_sampler.Handle());
                } else {
                    Surface& null_surface = res_cache.GetSurface(VideoCore::NULL_SURFACE_ID);
                    EyeUnit(texture_set, texture_index,
                                                 null_surface.ImageView(), null_sampler.Handle());
                }
                break;
            }
            }
            continue;
        }

        // Handle special tex0 configurations
        if (texture_index == 0) {
            if (texture.config.type.Value() != TextureType::Texture2D) { // AzaharVR: kiu_sky.h
                kiu_sky_units[0].kind = KiuSkyUnit::Kind::Other;
            }
            switch (texture.config.type.Value()) {
            case TextureType::Shadow2D: {
                Surface& surface = res_cache.GetTextureSurface(texture);
                Sampler& sampler = res_cache.GetSampler(texture.config);
                surface.flags |= VideoCore::SurfaceFlagBits::ShadowSource;
                NoteSampled(surface); // AzaharFrame gpumerge
                EyeUnit(texture_set, texture_index, surface.StorageView(),
                                             sampler.Handle());
                continue;
            }
            case TextureType::ShadowCube: {
                BindShadowCube(texture, texture_set);
                eye_units_ok = false;
                continue;
            }
            case TextureType::TextureCube: {
                BindTextureCube(texture, texture_set);
                eye_units_ok = false;
                continue;
            }
            default:
                break;
            }
        }

        // Bind the texture provided by the rasterizer cache
        Surface& surface = res_cache.GetTextureSurface(texture);
        Sampler& sampler = res_cache.GetSampler(texture.config);
        NoteSampled(surface); // AzaharFrame gpumerge
        const vk::ImageView color_view = framebuffer->ImageView(SurfaceType::Color);
        const bool is_feedback_loop = color_view == surface.FramebufferView();
        const vk::ImageView texture_view =
            is_feedback_loop ? surface.CopyImageView() : surface.ImageView();
        EyeUnit(texture_set, texture_index, texture_view, sampler.Handle(), &surface,
                is_feedback_loop);
        if (texture_index < kiu_sky_units.size()) { // AzaharVR: kiu_sky.h
            kiu_sky_units[texture_index] = {
                is_feedback_loop ? KiuSkyUnit::Kind::Other : KiuSkyUnit::Kind::Plain,
                sampler.Handle()};
        }
    }

    if ((pipeline_info.state.blending.rgb_blend_emulation ||
         pipeline_info.state.blending.alpha_blend_emulation) &&
        framebuffer->color_id) {
        const Sampler& null_sampler = res_cache.GetSampler(VideoCore::NULL_SAMPLER_ID);
        Surface& color_surface = res_cache.GetSurface(framebuffer->color_id);
        EyeUnit(texture_set, 3, color_surface.CopyImageView(), null_sampler.Handle(),
                &color_surface, true);
        kiu_sky_unit3 = true; // AzaharVR: kiu_sky.h
    }
}

void RasterizerVulkan::EyeUnit(vk::DescriptorSet set, u32 unit, vk::ImageView view,
                               vk::Sampler sampler, Surface* surface, bool copy) {
    update_queue.AddImageSampler(set, unit, 0, view, sampler);
    if (unit < eye_units.size()) {
        eye_units[unit] = {true, view, sampler, surface, copy};
    }
}

void RasterizerVulkan::SyncUtilityTextures(const Framebuffer* framebuffer) {
    const bool shadow_writing = regs.framebuffer.IsShadowRendering();
    bool shadow_reading = regs.lighting.config0.enable_shadow;
    // Ensure the shadow-texture slot is actually enabled
    if (shadow_reading) {
        const u32 shadow_texture_unit = regs.lighting.config0.shadow_selector.Value();
        const auto shadow_texture = regs.texturing.GetTextures()[shadow_texture_unit];
        shadow_reading &= shadow_texture.enabled;
    }

    const auto utility_set = pipeline_cache.Acquire(DescriptorHeapType::Utility);

    // Reading and writing are mutually exclusive
    assert(!(shadow_writing && shadow_reading));

    if (shadow_writing) {
        update_queue.AddStorageImage(utility_set, 0, framebuffer->ImageView(SurfaceType::Color));
    } else if (shadow_reading) {
        const u32 shadow_texture_unit = regs.lighting.config0.shadow_selector.Value();
        const auto shadow_texture = regs.texturing.GetTextures()[shadow_texture_unit];
        Surface& shadow_surface = res_cache.GetTextureSurface(shadow_texture);
        NoteSampled(shadow_surface); // AzaharFrame gpumerge
        update_queue.AddStorageImage(utility_set, 0, shadow_surface.StorageView());
    } else {
        if (instance.IsNullDescriptorSupported()) {
            update_queue.AddStorageImage(utility_set, 0, vk::ImageView{});
        } else {
            Surface& null_surface = res_cache.GetSurface(VideoCore::NULL_SURFACE_ID);
            update_queue.AddStorageImage(utility_set, 0, null_surface.StorageView());
        }
    }
}

void RasterizerVulkan::BindShadowCube(const Pica::TexturingRegs::FullTextureConfig& texture,
                                      vk::DescriptorSet texture_set) {
    using CubeFace = Pica::TexturingRegs::CubeFace;
    auto info = Pica::Texture::TextureInfo::FromPicaRegister(texture.config, texture.format);
    constexpr std::array faces = {
        CubeFace::PositiveX, CubeFace::NegativeX, CubeFace::PositiveY,
        CubeFace::NegativeY, CubeFace::PositiveZ, CubeFace::NegativeZ,
    };

    Sampler& sampler = res_cache.GetSampler(texture.config);

    for (CubeFace face : faces) {
        const u32 binding = static_cast<u32>(face);
        info.physical_address = regs.texturing.GetCubePhysicalAddress(face);

        const VideoCore::SurfaceId surface_id = res_cache.GetTextureSurface(info);
        Surface& surface = res_cache.GetSurface(surface_id);
        surface.flags |= VideoCore::SurfaceFlagBits::ShadowSource;
        NoteSampled(surface); // AzaharFrame gpumerge
        update_queue.AddImageSampler(texture_set, 0, binding, surface.StorageView(),
                                     sampler.Handle());
    }
}

void RasterizerVulkan::BindTextureCube(const Pica::TexturingRegs::FullTextureConfig& texture,
                                       vk::DescriptorSet texture_set) {
    using CubeFace = Pica::TexturingRegs::CubeFace;
    const VideoCore::TextureCubeConfig config = {
        .px = regs.texturing.GetCubePhysicalAddress(CubeFace::PositiveX),
        .nx = regs.texturing.GetCubePhysicalAddress(CubeFace::NegativeX),
        .py = regs.texturing.GetCubePhysicalAddress(CubeFace::PositiveY),
        .ny = regs.texturing.GetCubePhysicalAddress(CubeFace::NegativeY),
        .pz = regs.texturing.GetCubePhysicalAddress(CubeFace::PositiveZ),
        .nz = regs.texturing.GetCubePhysicalAddress(CubeFace::NegativeZ),
        .width = texture.config.width,
        .levels = texture.config.lod.max_level + 1,
        .format = texture.format,
    };

    Surface& surface = res_cache.GetTextureCube(config);
    Sampler& sampler = res_cache.GetSampler(texture.config);
    NoteSampled(surface); // AzaharFrame gpumerge
    update_queue.AddImageSampler(texture_set, 0, 0, surface.ImageView(), sampler.Handle());
}

void RasterizerVulkan::FlushAll() {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    res_cache.FlushAll();
}

void RasterizerVulkan::FlushRegion(PAddr addr, u32 size) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    const VideoCore::GpuPasses::ReadbackTally::Scope why{"cpu read"}; // AzaharFrame gpumerge
    res_cache.FlushRegion(addr, size);
}

void RasterizerVulkan::InvalidateRegion(PAddr addr, u32 size) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    res_cache.InvalidateRegion(addr, size);
}

void RasterizerVulkan::FlushAndInvalidateRegion(PAddr addr, u32 size) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    const VideoCore::GpuPasses::ReadbackTally::Scope why{"cpu write"}; // AzaharFrame gpumerge
    res_cache.FlushRegion(addr, size);
    res_cache.InvalidateRegion(addr, size);
}

void RasterizerVulkan::ClearAll(bool flush) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    KiuSkyDrop();          // AzaharVR: kiu_sky.h
    res_cache.ClearAll(flush);
}

bool RasterizerVulkan::AccelerateDisplayTransfer(const Pica::DisplayTransferConfig& config) {
    sky_pictures.Sent(config.GetPhysicalInputAddress()); // Next-gen 3D: True 3D's sky
    redrawn.Sent(config.GetPhysicalInputAddress(), config.output_width, // AzaharVR
                 config.output_height);
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    if (VideoCore::Immersive::g_draw_log.load(std::memory_order_relaxed)) { // AzaharVR
        LOG_INFO(Render, "kiu draw: transfer {:08X} {}x{} to {:08X}",
                 config.GetPhysicalInputAddress(), config.input_width.Value(),
                 config.input_height.Value(), config.GetPhysicalOutputAddress());
    }
    if (config.input_width >= 240 && config.input_height >= 400) { // AzaharVR: an eye's picture
        kiu_hud_layer.Sent(config.GetPhysicalInputAddress(), config.GetPhysicalOutputAddress());
    }
    if (config.input_width == 240 && config.input_height == 320) { // AzaharVR: the bottom screen's
        kiu_fade_shown = std::exchange(kiu_fade_drawn, 1.0f);
        if (VideoCore::KiuMenu::g_live.On()) {
            kiu_menu.Done();
            kiu_question = VideoCore::KiuMenu::kLeave;
            kiu_under.Done();
            kiu_lines.Done();
            kiu_blocks.Done();
            kiu_dims = std::exchange(kiu_dimmed, false)
                           ? std::min(kiu_dims + 1, VideoCore::KiuMenu::kAskComes)
                           : 0;
            if (kiu_dims == 0) {
                VideoCore::KiuMenu::g_live.darker.store(0.0f, std::memory_order_relaxed);
            }
            kiu_unknown_asks = false;
        }
    }
    return res_cache.AccelerateDisplayTransfer(config);
}

bool RasterizerVulkan::AccelerateTextureCopy(const Pica::DisplayTransferConfig& config) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    return res_cache.AccelerateTextureCopy(config);
}

bool RasterizerVulkan::AccelerateFill(const Pica::MemoryFillConfig& config) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    if (VideoCore::KiuClear::g_on.load(std::memory_order_relaxed)) { // AzaharFrame kiuhs3
        kiu_pictures.Fill(config.GetStartAddress(), config.GetEndAddress());
    }
    sky_pictures.Cleared(config.GetStartAddress(), config.GetEndAddress()); // True 3D's sky
    return res_cache.AccelerateFill(config);
}

bool RasterizerVulkan::AccelerateDisplay(const Pica::FramebufferConfig& config,
                                         PAddr framebuffer_addr, u32 pixel_stride,
                                         ScreenInfo& screen_info) {
    kiu_hud_fade.Finish(); // AzaharFrame kiuhs3a
    if (framebuffer_addr == 0) [[unlikely]] {
        return false;
    }

    VideoCore::SurfaceParams src_params;
    src_params.addr = framebuffer_addr;
    src_params.width = std::min(config.width.Value(), pixel_stride);
    src_params.height = config.height;
    src_params.stride = pixel_stride;
    src_params.is_tiled = false;
    src_params.pixel_format = VideoCore::PixelFormatFromGPUPixelFormat(config.color_format);
    src_params.UpdateParams();

    const auto [src_surface_id, src_rect] =
        res_cache.GetSurfaceSubRect(src_params, VideoCore::ScaleMatch::Ignore, true);

    if (!src_surface_id) {
        return false;
    }

    Surface& src_surface = res_cache.GetSurface(src_surface_id);
    const u32 scaled_width = src_surface.GetScaledWidth();
    const u32 scaled_height = src_surface.GetScaledHeight();

    screen_info.texcoords = Common::Rectangle<f32>(
        (float)src_rect.bottom / (float)scaled_height, (float)src_rect.left / (float)scaled_width,
        (float)src_rect.top / (float)scaled_height, (float)src_rect.right / (float)scaled_width);

    screen_info.image_view = src_surface.ImageView();
    // AzaharVR passthrough: See-Through Sky's mask of this picture, if it has one
    screen_info.sky_mask = runtime.GetSkyMask().ViewFor(src_surface_id.index);
    // Next-gen 3D: Depth Shift's eyes of this picture (the same size: the same texcoords)
    screen_info.shifted = {runtime.GetDepthShift().ViewFor(src_surface_id.index, 0),
                           runtime.GetDepthShift().ViewFor(src_surface_id.index, 1)};

    return true;
}

void RasterizerVulkan::MakeSoftwareVertexLayout() {
    constexpr std::array sizes = {4, 4, 2, 2, 2, 1, 4, 3};

    software_layout = VertexLayout{
        .binding_count = 1,
        .attribute_count = 8,
    };

    for (u32 i = 0; i < software_layout.binding_count; i++) {
        VertexBinding& binding = software_layout.bindings[i];
        binding.binding.Assign(i);
        binding.fixed.Assign(0);
        binding.byte_count.Assign(sizeof(HardwareVertex));
    }

    u32 offset = 0;
    for (u32 i = 0; i < 8; i++) {
        VertexAttribute& attribute = software_layout.attributes[i];
        attribute.binding.Assign(0);
        attribute.location.Assign(i);
        attribute.offset.Assign(offset);
        attribute.type.Assign(Pica::PipelineRegs::VertexAttributeFormat::FLOAT);
        attribute.size.Assign(sizes[i]);
        offset += sizes[i] * sizeof(float);
    }
}

void RasterizerVulkan::SyncAndUploadLUTsLF() {
    constexpr std::size_t max_size =
        sizeof(Common::Vec2f) * 256 * Pica::LightingRegs::NumLightingSampler +
        sizeof(Common::Vec2f) * 128; // fog

    if (!pica.lighting.lut_dirty && !pica.fog.lut_dirty) {
        return;
    }

    std::size_t bytes_used = 0;
    auto [buffer, offset, invalidate] = texture_lf_buffer.Map(max_size, sizeof(Common::Vec4f));

    if (invalidate) {
        pica.lighting.lut_dirty = pica.lighting.LutAllDirty;
        pica.fog.lut_dirty = true;
    }

    // Sync the lighting luts
    while (pica.lighting.lut_dirty) {
        u32 index = std::countr_zero(pica.lighting.lut_dirty);
        pica.lighting.lut_dirty &= ~(1 << index);

        Common::Vec2f* new_data = reinterpret_cast<Common::Vec2f*>(buffer + bytes_used);
        const auto& source_lut = pica.lighting.luts[index];
        for (u32 i = 0; i < source_lut.size(); i++) {
            new_data[i] = {source_lut[i].ToFloat(), source_lut[i].DiffToFloat()};
        }
        fs_data.lighting_lut_offset[index / 4][index % 4] =
            static_cast<int>((offset + bytes_used) / sizeof(Common::Vec2f));
        fs_data_dirty = true;
        bytes_used += source_lut.size() * sizeof(Common::Vec2f);
    }

    // Sync the fog lut
    if (pica.fog.lut_dirty) {
        Common::Vec2f* new_data = reinterpret_cast<Common::Vec2f*>(buffer + bytes_used);
        for (u32 i = 0; i < pica.fog.lut.size(); i++) {
            new_data[i] = {pica.fog.lut[i].ToFloat(), pica.fog.lut[i].DiffToFloat()};
        }
        fs_data.fog_lut_offset = static_cast<int>((offset + bytes_used) / sizeof(Common::Vec2f));
        fs_data_dirty = true;
        bytes_used += pica.fog.lut.size() * sizeof(Common::Vec2f);
        pica.fog.lut_dirty = false;
    }

    texture_lf_buffer.Commit(static_cast<u32>(bytes_used));
}

void RasterizerVulkan::SyncAndUploadLUTs() {
    const auto& proctex = pica.proctex;
    constexpr std::size_t max_size =
        sizeof(Common::Vec2f) * 128 * 3 + // proctex: noise + color + alpha
        sizeof(Common::Vec4f) * 256 +     // proctex
        sizeof(Common::Vec4f) * 256;      // proctex diff

    if (!pica.proctex.table_dirty) {
        return;
    }

    std::size_t bytes_used = 0;
    auto [buffer, offset, invalidate] = texture_buffer.Map(max_size, sizeof(Common::Vec4f));

    if (invalidate) {
        pica.proctex.table_dirty = pica.proctex.TableAllDirty;
    }

    // helper function for SyncProcTexNoiseLUT/ColorMap/AlphaMap
    const auto sync_proctex_value_lut =
        [&](const std::array<Pica::PicaCore::ProcTex::ValueEntry, 128>& lut, int& lut_offset) {
            Common::Vec2f* new_data = reinterpret_cast<Common::Vec2f*>(buffer + bytes_used);
            for (u32 i = 0; i < lut.size(); i++) {
                new_data[i] = {lut[i].ToFloat(), lut[i].DiffToFloat()};
            }
            lut_offset = static_cast<int>((offset + bytes_used) / sizeof(Common::Vec2f));
            fs_data_dirty = true;
            bytes_used += lut.size() * sizeof(Common::Vec2f);
        };

    // Sync the proctex noise lut
    if (pica.proctex.noise_lut_dirty) {
        sync_proctex_value_lut(proctex.noise_table, fs_data.proctex_noise_lut_offset);
    }

    // Sync the proctex color map
    if (pica.proctex.color_map_dirty) {
        sync_proctex_value_lut(proctex.color_map_table, fs_data.proctex_color_map_offset);
    }

    // Sync the proctex alpha map
    if (pica.proctex.alpha_map_dirty) {
        sync_proctex_value_lut(proctex.alpha_map_table, fs_data.proctex_alpha_map_offset);
    }

    // Sync the proctex lut
    if (pica.proctex.color_lut_dirty) {
        Common::Vec4f* new_data = reinterpret_cast<Common::Vec4f*>(buffer + bytes_used);
        for (u32 i = 0; i < proctex.color_table.size(); i++) {
            new_data[i] = proctex.color_table[i].ToVector() / 255.0f;
        }
        fs_data.proctex_lut_offset =
            static_cast<int>((offset + bytes_used) / sizeof(Common::Vec4f));
        fs_data_dirty = true;
        bytes_used += proctex.color_table.size() * sizeof(Common::Vec4f);
    }

    // Sync the proctex difference lut
    if (pica.proctex.color_diff_lut_dirty) {
        Common::Vec4f* new_data = reinterpret_cast<Common::Vec4f*>(buffer + bytes_used);
        for (u32 i = 0; i < proctex.color_diff_table.size(); i++) {
            new_data[i] = proctex.color_diff_table[i].ToVector() / 255.0f;
        }
        fs_data.proctex_diff_lut_offset =
            static_cast<int>((offset + bytes_used) / sizeof(Common::Vec4f));
        fs_data_dirty = true;
        bytes_used += proctex.color_diff_table.size() * sizeof(Common::Vec4f);
    }

    pica.proctex.table_dirty = 0;

    texture_buffer.Commit(static_cast<u32>(bytes_used));
}

void RasterizerVulkan::UploadUniforms(bool accelerate_draw) {
    const bool sync_vs_pica = accelerate_draw && pica.vs_setup.uniforms_dirty;
    if (!sync_vs_pica && !vs_data_dirty && !fs_data_dirty) {
        return;
    }

    const u32 uniform_size =
        uniform_size_aligned_vs_pica + uniform_size_aligned_vs + uniform_size_aligned_fs;
    auto [uniforms, offset, invalidate] =
        uniform_buffer.Map(uniform_size, uniform_buffer_alignment);

    u32 used_bytes = 0;

    if (vs_data_dirty || invalidate) {
        std::memcpy(uniforms + used_bytes, &vs_data, sizeof(vs_data));
        pipeline_cache.UpdateRange(1, offset + used_bytes);
        vs_data_dirty = false;
        used_bytes += uniform_size_aligned_vs;
    }

    if (fs_data_dirty || invalidate) {
        std::memcpy(uniforms + used_bytes, &fs_data, sizeof(fs_data));
        pipeline_cache.UpdateRange(2, offset + used_bytes);
        fs_data_dirty = false;
        used_bytes += uniform_size_aligned_fs;
    }

    if (sync_vs_pica || invalidate) {
        VSPicaUniformData vs_uniforms;
        vs_uniforms.SetFromRegs(pica.vs_setup);

        ApplyVRDataToPicaVSUniforms(vs_uniforms);
        std::memcpy(uniforms + used_bytes, &vs_uniforms, sizeof(vs_uniforms));
        pipeline_cache.UpdateRange(0, offset + used_bytes);
        pica.vs_setup.uniforms_dirty = false;
        used_bytes += uniform_size_aligned_vs_pica;
    }

    uniform_buffer.Commit(used_bytes);
}

bool RasterizerVulkan::DiskResourcesLoadCrashed(u64 title_id) {
    return pipeline_cache.LoadCacheCrashed(title_id);
}

void RasterizerVulkan::SwitchDiskResources(u64 title_id) {
    std::atomic_bool stop_loading = false;

    if (switch_disk_resources_callback) {
        switch_disk_resources_callback(VideoCore::LoadCallbackStage::Prepare, 0, 0, "");
    }

    pipeline_cache.SetAccurateMul(accurate_mul);
    pipeline_cache.SwitchCache(title_id, stop_loading, switch_disk_resources_callback);

    if (switch_disk_resources_callback) {
        switch_disk_resources_callback(VideoCore::LoadCallbackStage::Complete, 0, 0, "");
    }
}

} // namespace Vulkan

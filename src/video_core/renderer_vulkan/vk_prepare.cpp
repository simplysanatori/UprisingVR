// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <exception>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include "common/logging/log.h"
#include "common/settings.h"
#include "core/frontend/emu_window.h"
#include "video_core/renderer_vulkan/vk_descriptor_update_queue.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_pipeline_cache.h"
#include "video_core/renderer_vulkan/vk_prepare.h"
#include "video_core/renderer_vulkan/vk_render_manager.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {

namespace {

class NoWindow final : public Frontend::EmuWindow {
public:
    NoWindow() {
        window_info.type = Frontend::WindowSystemType::Headless;
    }
    void PollEvents() override {}
};

} // namespace

namespace {

/// `use` with a PipelineCache on a device of its own.
bool WithPipelineCache(const auto& use) {
    try {
        NoWindow window;
        const Instance instance{window, Settings::values.physical_device.GetValue()};
        Scheduler scheduler{instance};
        RenderManager renderpass_cache{instance, scheduler};
        DescriptorUpdateQueue update_queue{instance};
        PipelineCache pipelines{instance, scheduler, renderpass_cache, update_queue};
        // As GPU::ApplyPerProgramSettings, for a title without a rule of its own there.
        pipelines.SetAccurateMul(Settings::values.shaders_accurate_mul.GetValue());
        return use(pipelines);
    } catch (const std::exception& e) {
        LOG_ERROR(Render_Vulkan, "can't prepare the shaders: {}", e.what());
        return false;
    }
}

} // namespace

bool PrepareShaders(u64 title_id, const ShaderList& list, const PrepareHow& how,
                    PrepareProgress& progress, std::string& cache_file) {
    return WithPipelineCache([&](PipelineCache& pipelines) {
        cache_file = pipelines.GetDriverCacheFile(title_id);
        return pipelines.Prepare(title_id, list, how, progress);
    });
}

bool LoadPrepared(u64 title_id) {
    return WithPipelineCache([&](PipelineCache& pipelines) {
        pipelines.SetProgramID(title_id);
        pipelines.LoadCache();
        return true;
    });
}

std::string DriverNames() {
    std::string names;
    try {
        const Instance instance;
        for (const vk::PhysicalDevice device : instance.GetPhysicalDevices()) {
            const auto about = device.getProperties();
            names += fmt::format("{:X}:{:X} {:X} {:02x};", about.vendorID, about.deviceID,
                                 about.driverVersion, fmt::join(about.pipelineCacheUUID, ""));
        }
    } catch (const std::exception& e) {
        LOG_ERROR(Render_Vulkan, "no Vulkan: {}", e.what());
        return {};
    }
    return names;
}

} // namespace Vulkan

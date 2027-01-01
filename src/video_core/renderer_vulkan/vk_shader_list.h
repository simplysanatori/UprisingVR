// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What a game's pipelines are made from, with nothing compiled in it, so it's the same on every
// GPU: for building them all before the game runs (PipelineCache::Prepare).

#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "common/common_types.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/shader/generator/pica_fs_config.h"
#include "video_core/shader/generator/shader_gen.h"
#include "video_core/shader/generator/used_program.h"

namespace Vulkan {

struct ShaderList {
    std::vector<Pica::Shader::Generator::VertexProgram> programs;
    std::vector<Pica::Shader::Generator::PicaVSConfig> vertex; ///< with the hashes of a program
    std::vector<Pica::Shader::FSConfig> fragment;
    std::vector<Pica::Shader::Generator::PicaFixedGSConfig> geometry;
    std::vector<StaticPipelineInfo> pipelines; ///< with the hashes of configs, as shader_ids
};

/// Written by the thread that prepares, read by the one that shows it; `stop` the other way round.
struct PrepareProgress {
    std::atomic<u32> done{0};
    std::atomic<u32> total{0};
    std::atomic_bool stop{false};
    std::atomic<u32> pipelines{0}; ///< that there are to build

    int Percent() const {
        const u32 all = total;
        return all == 0 ? 0 : static_cast<int>(static_cast<u64>(done) * 100 / all);
    }
};

/// How PipelineCache::Prepare goes about it.
struct PrepareHow {
    /// Says what the pieces are good for (vk_cache_pieces.h): those of another key are thrown away.
    std::string key;
    u32 workers = 1;
    std::function<void()> begin{}; ///< on each worker, before its work
    /// On a worker after each shader and pipeline, with the seconds it took; the next one begins
    /// when this returns, which has to be soon once progress.stop is set.
    std::function<void(double seconds)> rest{};
};

} // namespace Vulkan

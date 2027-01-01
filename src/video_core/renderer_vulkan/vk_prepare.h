// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <atomic>
#include <string>

#include "common/common_types.h"

namespace Vulkan {

struct ShaderList;
struct PrepareHow;
struct PrepareProgress;

/// How many of the stored pipelines a start builds and keeps, the newest. The others are built when
/// they're drawn, which is quick as long as the driver's cache has them. All of them in Azahar VR.
inline std::atomic<u32> g_built_at_start{UINT32_MAX};

/// Whether each shader of the game's pipelines is compiled on its own, once, and the pipelines are
/// put together from VK_EXT_graphics_pipeline_library's parts. Turnip would compile a vertex shader
/// again for every fragment shader it's drawn with, and Uprising's take most of the time. What it
/// costs: a vertex shader keeps the outputs that no fragment shader reads. Set before the Instance
/// is made.
enum class ShadersApart { Never, OnTurnip, WhereItCan };
inline std::atomic<ShadersApart> g_shaders_apart{ShadersApart::Never};

/// PipelineCache::Prepare without a renderer: on the device a game would get now, with nothing
/// drawn. In VR the frontend's device is used, so that has to be up. False when it was stopped or
/// couldn't. `cache_file`: the driver's cache.
bool PrepareShaders(u64 title_id, const ShaderList& list, const PrepareHow& how,
                    PrepareProgress& progress, std::string& cache_file);

/// A game's start as far as the stored pipelines go, on the same device. For measuring it.
bool LoadPrepared(u64 title_id);

/// Every GPU with its driver, for telling whether what was prepared is still of use; "" when Vulkan
/// can't say. Makes a Vulkan instance of its own.
std::string DriverNames();

} // namespace Vulkan

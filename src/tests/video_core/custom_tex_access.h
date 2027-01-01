// Copyright Azahar for Frame contributors
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

// For the tests: a texture pack's manager that is given its textures without a pack on disk.

#pragma once

#include <memory>
#include "common/common_types.h"
#include "video_core/custom_textures/custom_tex_manager.h"
#include "video_core/custom_textures/material.h"

namespace VideoCore {
/// Gives the manager a material without a pack on disk (a friend of CustomTexManager)
struct CustomTexManagerTestAccess {
    static void Setup(CustomTexManager& manager, bool async, bool skip_mipmap) {
        manager.textures_loaded = true;
        manager.async_custom_loading = async;
        manager.skip_mipmap = skip_mipmap;
        manager.use_new_hash = true;
    }
    static Material& Add(CustomTexManager& manager, u64 hash) {
        auto& material = manager.material_map[hash];
        material = std::make_unique<Material>();
        material->hash = hash;
        material->per_level_files = !manager.skip_mipmap;
        return *material;
    }
};
} // namespace VideoCore

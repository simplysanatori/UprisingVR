// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <array>
#include <span>

#include "common/common_types.h"

namespace Vulkan {

/// Which components of its inputs a fragment shader's result depends on, a bit for each, by
/// location (Attributes in shader_gen.h). The generators load more than that and leave the rest to
/// the driver. In doubt a component counts as read; all of them do when `spirv` can't be made out.
[[nodiscard]] std::array<u8, 32> ComponentsRead(std::span<const u32> spirv);

} // namespace Vulkan

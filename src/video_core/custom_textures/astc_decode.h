// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A pack's ASTC picture as pixels: for a GPU that samples none (material.cpp), and for a picture
// that is painted on (painted.h), whatever the GPU does.

#pragma once

#include <span>
#include "common/common_types.h"
#include "video_core/custom_textures/custom_format.h"

namespace VideoCore {

[[nodiscard]] bool IsAstc(CustomPixelFormat format);

/// `rgba`: width * height * 4 bytes, rows in the order the file has them. Null: it's done, else
/// what is wrong.
[[nodiscard]] const char* DecodeAstcImage(CustomPixelFormat format, u32 width, u32 height,
                                          std::span<const u8> blocks, std::span<u8> rgba);

} // namespace VideoCore

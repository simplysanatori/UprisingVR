// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/shader_list.h"

#include "shader_lists.inc"

namespace UprisingVr::Shaders {

std::span<const u8> ListFor(u64 title) {
    switch (title) {
    case 0x0004000000030200:
        return kEurope;
    case 0x0004000000030100:
        return kAmerica;
    default:
        return {};
    }
}

} // namespace UprisingVr::Shaders

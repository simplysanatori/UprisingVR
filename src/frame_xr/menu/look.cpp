// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "frame_xr/menu/look.h"

namespace FrameXr::Menu {

namespace LookDetail {
constinit Look live{};
}

void SetLook(const Look& look) {
    LookDetail::live = look;
}

} // namespace FrameXr::Menu

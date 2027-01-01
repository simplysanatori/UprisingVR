// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include "common/settings.h"
#include "uprising_vr/display/values.h"

namespace UprisingVr::Display {

std::optional<Layout::FramebufferLayout> Arrange(Screens screens, u32 width, u32 height,
                                                 bool swap) {
    const auto& v = Settings::values;
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    switch (screens) {
    case Screens::Large:
        return Layout::LargeFrameLayout(width, height, swap, false,
                                        v.large_screen_proportion.GetValue(),
                                        v.small_screen_position.GetValue());
    case Screens::Beside:
        return Layout::LargeFrameLayout(width, height, swap, false, 1.0f,
                                        Settings::SmallScreenPosition::MiddleRight);
    case Screens::Stacked:
        return Layout::DefaultFrameLayout(width, height, swap, false);
    case Screens::Hybrid:
        return Layout::HybridScreenLayout(width, height, swap, false);
    case Screens::BottomOnly:
        return Layout::SingleFrameLayout(width, height, !swap, false);
    case Screens::SeparateWindows:
        return Layout::SingleFrameLayout(width, height, swap, false);
    case Screens::Corner:
    case Screens::Count:
        break;
    }
    return std::nullopt;
}

} // namespace UprisingVr::Display

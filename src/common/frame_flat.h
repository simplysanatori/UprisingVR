// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame: while Azahar for Frame runs flat (its window, no VR session; frame_xr), games see
// the 3D slider at 0 so they draw one eye. The 3D setting itself is left alone (never saved).
// Its own header so that setting it does not touch common/settings.h. The flat screen layout
// below is here too.

#pragma once

#include <atomic>

#include "common/frame_way.h" // AzaharVR
#include "common/settings.h"

namespace Settings {
inline std::atomic<bool> frame_flat_mono{false};

// AzaharVR: the window shows both of the game's eyes itself (a 3D TV, 3D glasses), so the game's 3D
// slider is 3D Depth there whatever frame_flat_mono says. A program with such a setting sets it,
// only while it plays in the window and has 3D on; Azahar VR never does. Off in the window: nobody
// sees the right eye's picture.
inline std::atomic<bool> frame_flat_both_eyes{false};

// AzaharFrame: the window's own screen layout in flat mode (citra_qt.cpp: the Frame's stick
// clicks and View > Screen Layout while flat), never saved. While `active`, the window is laid
// out with it in place of layout_option and swap_screen, which stay as set for VR (where the
// window's layout places the touch screen) and for the configuration.
struct FrameFlatLayout {
    std::atomic<bool> active{false};
    std::atomic<LayoutOption> layout{LayoutOption::LargeScreen};
    std::atomic<bool> swap{false};
};
inline FrameFlatLayout frame_flat_layout;

// AzaharVR: the second window (the bottom screen's) as a program shows and hides it itself while it
// plays in the window, whatever layout_option says. Azahar VR leaves it at ByLayout: it's there
// with Separate Windows.
enum class SecondWindow { ByLayout, Hidden, Shown };
inline std::atomic<SecondWindow> frame_second_window{SecondWindow::ByLayout};
/// Vulkan still draws into it: the program hides it only after that, its surface goes with it.
inline std::atomic<bool> frame_second_window_drawn{false};

inline bool SecondWindowShown() {
    const SecondWindow now = frame_second_window.load();
    return now == SecondWindow::ByLayout
               ? values.layout_option.GetValue() == LayoutOption::SeparateWindows
               : now == SecondWindow::Shown;
}

/// The layout the window uses: flat's own while it is active, else layout_option.
inline LayoutOption WindowLayoutOption() {
    return frame_flat_layout.active ? frame_flat_layout.layout.load()
                                    : values.layout_option.GetValue();
}
/// Swap Screens as the window uses it: flat's own while it is active, else swap_screen. (AzaharVR:
/// a program with ways that plays in its window has flat's own without OpenXR too, where it isn't
/// active.)
inline bool WindowSwapScreen() {
    using namespace Common::FrameWay;
    const bool window = g_now.way.load(std::memory_order_relaxed) == Way::Window;
    return window || frame_flat_layout.active ? frame_flat_layout.swap.load()
                                              : values.swap_screen.GetValue();
}
} // namespace Settings

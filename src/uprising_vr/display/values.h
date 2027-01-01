// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How Flat shows the game in its window, besides what Azahar has settings for. Each way to play
// keeps its own (one_screen/ways/way_values.cpp), but only Flat has rows for them, so in the others
// they stay as they are here.

#pragma once

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include "core/frontend/framebuffer_layout.h"
#include "core/frontend/window_view.h"

namespace UprisingVr::Display {

/// With Battle Screens on Both Screens. The numbers are kept in ways.ini.
enum class Screens : uint32_t {
    Corner = 0, ///< a battle's top screen as large as fits, the bottom one in its corner
    Large = 1,
    Beside = 2,
    Stacked = 3,
    Hybrid = 4,
    BottomOnly = 5,
    SeparateWindows = 6, ///< the bottom one in Azahar's second window (second_window.h)
    Count
};

inline std::atomic<uint32_t> g_screens{0}, g_turns{0};
/// Layout::EyesShown, never One: that's 3D Depth at 0.
inline std::atomic<uint32_t> g_eyes{static_cast<uint32_t>(Layout::EyesShown::Beside)};
inline std::atomic<bool> g_swap_eyes{false};
inline std::atomic<bool> g_sharp{false}; ///< Picture Filter, beside Azahar's filter_mode

/// The 3D Depth that the big screen's 3D comes back with. Off is 3D Depth at 0, as everywhere.
inline constexpr uint32_t kDepthStart = 50, kDepthLeast = 5;
inline std::atomic<uint32_t> g_depth_kept{kDepthStart};

inline std::mutex g_webcam_mutex;
inline std::string g_webcam;
/// The webcam for the game's camera, by its name in the menu (webcam.h); empty: the first one.
inline std::string Webcam() {
    const std::lock_guard lock{g_webcam_mutex};
    return g_webcam;
}
inline bool SetWebcam(std::string_view name) { ///< true: it changed
    const std::lock_guard lock{g_webcam_mutex};
    if (g_webcam == name) {
        return false;
    }
    g_webcam = name;
    return true;
}

/// The window's view as set, with 3D Depth in percent: at 0 there is one eye.
inline Layout::WindowView ViewNow(uint32_t depth) {
    const uint32_t eyes = depth == 0 ? 0 : g_eyes.load(std::memory_order_relaxed);
    return {.eyes = eyes < static_cast<uint32_t>(Layout::EyesShown::Count)
                        ? static_cast<Layout::EyesShown>(eyes)
                        : Layout::EyesShown::One,
            .turns = static_cast<u8>(g_turns.load(std::memory_order_relaxed) % 4),
            .swap_eyes = g_swap_eyes.load(std::memory_order_relaxed),
            .sharp = g_sharp.load(std::memory_order_relaxed)};
}

/// gamescope shows one window of a program's, the newest: a second one would cover the game.
inline bool OneWindowOnly(const char* desktop, const char* gamescope) {
    return (desktop && std::string_view{desktop} == "gamescope") || (gamescope && *gamescope);
}
/// What is picked, as far as it can be had here. What is kept stays as it is.
inline Screens Possible(uint32_t picked, bool one_window) {
    const bool there = picked < static_cast<uint32_t>(Screens::Count) &&
                       !(one_window && picked == static_cast<uint32_t>(Screens::SeparateWindows));
    return there ? static_cast<Screens>(picked) : Screens::Corner;
}
inline bool CanSeparateWindows() {
    static const bool can = !OneWindowOnly(std::getenv("XDG_CURRENT_DESKTOP"),
                                           std::getenv("GAMESCOPE_WAYLAND_DISPLAY"));
    return can;
}
/// g_screens, as far as it can be had here.
inline Screens ScreensNow() {
    return Possible(g_screens.load(std::memory_order_relaxed), !CanSeparateWindows());
}
/// The bottom screen leaves the game's window once the second one is there.
inline Screens InGamesWindow(Screens screens, bool second_window) {
    return screens == Screens::SeparateWindows && !second_window ? Screens::Corner : screens;
}

/// Both screens as picked; none for Corner, which the ways lay out themselves.
std::optional<Layout::FramebufferLayout> Arrange(Screens screens, u32 width, u32 height, bool swap);

} // namespace UprisingVr::Display

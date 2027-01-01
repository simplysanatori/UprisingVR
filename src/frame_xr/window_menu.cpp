// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <utility>
#include "common/settings.h"
#include "frame_xr/window_menu.h"

namespace FrameXr {

namespace {
WindowMenu g_window_menu;
bool g_has_window_menu = false;
std::atomic<bool (*)()> g_may_pause{nullptr};
std::atomic<bool (*)()> g_states_refused{nullptr};
std::atomic<bool (*)()> g_autosave_rests{nullptr};
} // namespace

void SetWindowMenu(WindowMenu menu) {
    g_has_window_menu = static_cast<bool>(menu.set_open);
    g_window_menu = std::move(menu);
}

const WindowMenu& GetWindowMenu() {
    return g_window_menu;
}

bool HasWindowMenu() {
    return g_has_window_menu;
}

bool MenuInWindow() {
    return g_has_window_menu && !VrShowing();
}

bool MenuShows() {
    return g_has_window_menu || VrShowing();
}

void SetMenuMayPause(bool (*may_pause)()) {
    g_may_pause = may_pause;
}

void SetStatesRefused(bool (*refused)()) {
    g_states_refused = refused;
}

bool StatesRefused() {
    const auto refused = g_states_refused.load();
    return refused && refused();
}

void SetAutosaveRests(bool (*rests)()) {
    g_autosave_rests = rests;
}

bool AutosaveRests() {
    const auto rests = g_autosave_rests.load();
    return rests && rests();
}

bool MenuPauses() {
    const auto may_pause = g_may_pause.load();
    return Settings::values.vr_menu_pauses_game.GetValue() && (!may_pause || may_pause());
}

} // namespace FrameXr

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The in-game menu and the messages for a program that also plays in its window. In the headset
// they are the menu's panel and the HUD's toasts. Out of it Azahar VR shows Azahar's window and its
// status bar. A program that calls SetWindowMenu has a place of its own there, and gets the same
// calls the headset's would.

#pragma once

#include <functional>
#include <string>
#include <vector>
#include "frame_xr/frame_xr.h"

namespace FrameXr {

/// All on the GUI thread, but `toast`, `hide_toast` and `badge` may come from any.
struct WindowMenu {
    std::function<void(bool open)> set_open;
    std::function<void(const std::string& title, const std::vector<MenuSaveSlot>& slots,
                       bool per_game)>
        set_info;
    std::function<void(const std::string& text, ToastTime time)> toast;
    std::function<void(const std::string& text)> hide_toast;
    std::function<void(const std::string& text, float progress)> badge;
    /// Any thread: the game or the menu asks for text (swkbd.h). Null: Azahar's dialogs do.
    std::function<void()> keyboard;
};

/// Once, before the frontend starts. Azahar VR never calls it.
void SetWindowMenu(WindowMenu menu);
const WindowMenu& GetWindowMenu();
/// There is one.
bool HasWindowMenu();
/// It's where the menu and the messages go now: the headset doesn't show.
bool MenuInWindow();
/// The in-game menu can show, in the headset or in such a window.
bool MenuShows();

/// An app's say in Menu Pauses Game: false, the menu leaves the game running now whatever the
/// setting is. Any thread. Null (Azahar VR): the setting alone.
void SetMenuMayPause(bool (*may_pause)());
/// The in-game menu pauses the game now.
bool MenuPauses();

/// An app's say in the player's save states: asked before one is saved or loaded, by the menu, a key
/// or a controller. True: not now, and the app has said why. GUI thread. Null (Azahar VR): never.
void SetStatesRefused(bool (*refused)());
bool StatesRefused();

/// An app's say in autosaves: true, none is made now. Asked before each one, so it says nothing to
/// the player. GUI thread. Null (Azahar VR): never.
void SetAutosaveRests(bool (*rests)());
bool AutosaveRests();

/// ShowToast's texts.
const char* ToastName(Toast kind);

} // namespace FrameXr

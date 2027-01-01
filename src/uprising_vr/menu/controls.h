// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The Controls tab's Buttons: what each button does in Kid Icarus: Uprising, in the way it is
// played now and with the player's own mapping. In VR the controllers and a page of holds, in the
// window the gamepad, then the keyboard and the mouse. Edit Controls stays Azahar VR's.

#pragma once

#include <string>
#include <vector>
#include "frame_xr/input/gamepads.h"
#include "frame_xr/menu/app_menu.h"
#include "frame_xr/vis/help_content.h"
#include "uprising_vr/one_screen/prompts/prompts.h"

namespace UprisingVr::Menu {

struct PadNow {
    FrameXr::Input::PadType type = FrameXr::Input::PadType::Unknown;
    FrameXr::Input::GamepadMapping mapping;
};

/// The player's mappings, from the program (keys.cpp); one that isn't set: the defaults. The
/// menu's drawing thread calls them.
struct ControlsCalls {
    FrameXr::Vis::HelpBindings (*bindings)() = nullptr;
    /// The gamepad that is connected; false: none is.
    bool (*pad)(PadNow& pad) = nullptr;
    std::string (*pad_id)() = nullptr; ///< its id, "" for none
    FrameXr::Input::GamepadMapping (*keys)() = nullptr;
    FrameXr::Input::GamepadMapping (*mouse)() = nullptr;
    /// Played with the keyboard and the mouse, not with a gamepad: their page is the first. It
    /// stays while the menu is open.
    bool (*keys_first)() = nullptr;
    /// R3 swaps the window's two screens: both are shown.
    bool (*swaps)() = nullptr;
    /// There are the headset's controllers to edit.
    bool (*headset)() = nullptr;
};
void SetControlsCalls(const ControlsCalls& calls); ///< before the menu's thread

FrameXr::Menu::AppControls ControlsPages();

/// The labels at the VR controllers' picture.
FrameXr::Vis::HelpDiagram ControllersDiagram(const FrameXr::Menu::MenuModel& model);
/// The second page in VR; `buttons`: and what is at the picture, for controllers with none.
std::vector<FrameXr::Vis::HelpRow> ShortcutRows(const FrameXr::Menu::MenuModel& model,
                                                bool buttons = false);

/// A label at the gamepad's picture.
struct PadLabel {
    FrameXr::Input::PadInput input = FrameXr::Input::PadInput::South; ///< a stick: its click's
    bool stick = false;
    std::string key;    ///< the button's name on this pad
    std::string action; ///< empty only with `held`
    bool special = false; ///< in the air it is the special attack
    std::string held{};   ///< what it does held, "" for nothing else
};
std::vector<PadLabel> PadLabels(const FrameXr::Menu::MenuModel& model);

/// There is a gamepad and it's used.
bool HasGamepad();
/// The page's line for the pair no mapping has, by the gamepad's own names.
std::string PadForwardLine();

/// The key that dodges in the window, 0 for none.
int DodgeKeyNow();

/// What the player presses for each button in the game's pictures (one_screen/prompts). In the
/// window the keyboard and the mouse, or the gamepad.
Prompts::Symbols PromptSymbols(bool window, bool keys);
/// The name of the button that is the 3DS's B now, on the gamepad or on the headset's controllers:
/// "A" as they come. "B" if there's none.
std::string ButtonForB(bool window);

struct KeyRow {
    std::string action;
    std::vector<std::string> keys, mouse;
};
std::vector<KeyRow> KeyRows();

} // namespace UprisingVr::Menu

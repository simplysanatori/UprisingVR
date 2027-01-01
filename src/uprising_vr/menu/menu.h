// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What Uprising VR's menu has (its look is look/): the plates, which rows are for which way to
// play, Main. The rows themselves are Azahar VR's (frame_xr/menu/app_menu.h).

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "common/frame_way.h"
#include "frame_xr/menu/app_menu.h"
#include "uprising_vr/one_screen/aim/values.h"

namespace UprisingVr::Menu {

FrameXr::Menu::AppMenu Make();

/// SetAppMenu(Make()): once, before the menu's thread.
void Register();

/// Ways a row is for, bits. rows.cpp has a line for each row that isn't for all three; a new row
/// is for all until it gets one.
enum Ways : uint8_t {
    kNoWay = 0, ///< not in this app
    kAim = 1,
    kScreen = 2,
    kWindow = 4,
    kVr = kAim | kScreen,
    kOneScreen = kScreen | kWindow,
    kAllWays = 7,
};
uint8_t WaysOf(FrameXr::Menu::Id id);

bool RowShown(FrameXr::Menu::Id id, const FrameXr::Menu::CoreCaps& core);
bool TabShown(FrameXr::Menu::Tab tab, const FrameXr::Menu::CoreCaps& core);

/// What the game's files have: Europe's five, America's three.
enum class Languages : uint8_t { None, Europe, America };
struct Language {
    const char* name; ///< in itself
    int console;      ///< Service::CFG::SystemLanguage
};
std::vector<Language> LanguagesOf(Languages which);

/// Where the aiming's rows keep their values (one_screen/aim/app.h); none set: in memory only.
struct AimCalls {
    Aim::Values (*get)() = nullptr;
    void (*set)(const Aim::Values& values) = nullptr;
    void (*calibrate)() = nullptr;
    bool (*calibrating)() = nullptr;
    bool (*mod_in_memory)() = nullptr; ///< a C-Stick mod's code is in the game
};
void SetAimCalls(const AimCalls& calls); ///< before the menu's thread
std::vector<FrameXr::Menu::AppRow> AimRows();
/// Big Screen's Aim With is Right Stick.
bool StickAims(const FrameXr::Menu::MenuModel& model);
/// A C-Stick mod does what the game itself can't: it aims by gyro, and it turns the camera at the
/// picture's edges. Only on Big Screen: Angel's Aim leaves such a mod out.
bool ModAims(Common::FrameWay::Way way);

/// Multiplayer's page in the headset, where the window's (window/rooms.h) can't show.
struct RoomsSeen {
    enum class At : uint8_t { Out, Busy, In };
    At at = At::Out;
    std::string name;     ///< mine in rooms; empty: I have none yet, and no way in
    bool internet = true; ///< the router is asked for the next room I create
    std::string says;     ///< Out: why the last try failed; Busy: at what; In: the room
    std::string players;  ///< In
    std::string code;     ///< In: my room's, to read out; empty: it has none
    std::string reach;    ///< In: about the code, or what stands in its place
    bool mine = false;    ///< In: I created it
    bool asks = false;    ///< In: Leave Room was pressed
    bool operator==(const RoomsSeen&) const = default;
};
/// What is pressed there; its targets' index.
enum class RoomsPart : int { Name, Internet, Create, Join, Leave, Stay, LeaveNow };
void RoomsPage(FrameXr::Menu::AppPage& page, const void* seen);

/// The app's own rows on top of Settings, General: what Azahar's window has the settings for.
/// None set: the values stay in memory.
struct AppCalls {
    bool (*fullscreen)() = nullptr;
    void (*set_fullscreen)(bool on) = nullptr;
    int (*volume)() = nullptr; ///< percent
    void (*set_volume)(int percent) = nullptr;
    Languages (*languages)() = nullptr; ///< of the game that runs
    int (*language)() = nullptr;        ///< which of LanguagesOf's
    void (*set_language)(int index) = nullptr;
    void (*open_folder)() = nullptr;
    bool (*display_rate)() = nullptr; ///< as many pictures as the display shows, not 60
    void (*set_display_rate)(bool on) = nullptr;
    std::string (*no_display_rate)() = nullptr; ///< why it can't be had; empty: it can
    void (*open_rooms)() = nullptr;
    bool (*in_room)() = nullptr;
    /// The same pointer until something changes. The menu's thread.
    std::shared_ptr<const RoomsSeen> (*rooms)() = nullptr;
    void (*rooms_press)(RoomsPart part) = nullptr;
    bool (*prepare_shaders)() = nullptr;
    void (*set_prepare_shaders)(bool on) = nullptr;
    bool settings_window = false; ///< a link to Azahar's settings window, for me
};
void SetAppCalls(const AppCalls& calls); ///< before the menu's thread
std::vector<FrameXr::Menu::AppRow> GeneralRows();
/// AppMenu::row_page: Multiplayer's.
FrameXr::Menu::AppMenu::RowPage RoomsRowPage();
bool SettingsWindowShown();
/// Why nothing is saved to a state and loaded from one now, null: it can be.
const char* NoStates();
/// Autosave's tooltip in a room, where it rests; else null.
const char* AutosaveTip();

/// Where the HUD's parts are (one_screen/hud/places.h), and the button that puts them back.
std::vector<FrameXr::Menu::AppRow> PlaceRows();
/// That button's in Angel's Aim: what Azahar VR has rows for and the player moved, its default.
std::vector<std::pair<FrameXr::Menu::Id, int>> UsualPlaces();
/// Any thread, when a place changed. Before the menu's thread.
void SetPlacesChanged(void (*changed)());

/// Pit and his camera (play/values.h).
std::vector<FrameXr::Menu::AppRow> PlayRows();
/// A flick of the stick dashes: always in Angel's Aim, which hasn't got the row.
bool FlickDashes(const FrameXr::Menu::MenuModel& model);

/// AppMenu::aim_group.
FrameXr::Menu::AimGroup GroupOf(FrameXr::Menu::Id id, FrameXr::Menu::AimGroup own,
                                const FrameXr::Menu::MenuModel& model);

/// Edit Controls shows the keyboard's and the mouse's own defaults (one_screen/aim/hands.h) while
/// the game is played in the window. keys.cpp, in the program only.
void ShowKeys();

/// Main: the three ways, Continue, the game's actions.
void MainPage(FrameXr::Menu::AppPage& page);

} // namespace UprisingVr::Menu

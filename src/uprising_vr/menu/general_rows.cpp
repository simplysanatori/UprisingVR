// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include "common/settings.h"
#include "frame_xr/menu/app_menu.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/prompts/app.h"
#include "uprising_vr/one_screen/shape/view_angle.h"
#include "video_core/kiu_effects.h"

namespace UprisingVr::Menu {

using Common::FrameWay::Way;
using FrameXr::Menu::AimGroup;
using FrameXr::Menu::AppRow;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;
using FrameXr::Menu::SettingsSection;

namespace {

AppCalls g_app;
bool g_fullscreen = false, g_display_rate = false,
     g_prepare_shaders = false; // without calls: the page dump, the tests
int g_volume = 100, g_language = 0;

/// After the aiming's (aim_rows.cpp).
enum Slot {
    Fullscreen = 32,
    Volume,
    LanguageEurope,
    LanguageAmerica,
    Folder,
    Rooms,
    RoomsInVr,
    FrameRate,
    ActivePowers,
    WindowAspect,
    FieldOfView,
    PortraitSize,
    FirstPart, ///< as many as Hud::kOwn
    LastPart = FirstPart + 7,
    ButtonPictures,
    PowerPlace,
    PowerAcross,
    PowerHeight,
    PowerOpacity,
    PrepareShaders
};
constexpr Id IdOf(Slot slot) {
    return static_cast<Id>(static_cast<int>(Id::AppRow) + slot);
}

constexpr std::array<Language, 5> kEurope{
    {{"English", 1}, {"Français", 2}, {"Deutsch", 3}, {"Italiano", 4}, {"Español", 5}}};
constexpr std::array<Language, 3> kAmerica{{{"English", 1}, {"Français", 2}, {"Español", 5}}};

Languages Now() {
    return g_app.languages ? g_app.languages() : Languages::Europe;
}

AppRow LanguageRow(Slot slot, Languages which, bool (*shown)(const MenuModel&)) {
    std::vector<std::string> names;
    for (const Language& language : LanguagesOf(which)) {
        names.emplace_back(language.name);
    }
    return {.id = IdOf(slot),
            .kind = AppRow::Kind::Menu,
            .label = "Game Language",
            .tip = "The game changes to it after Restart.",
            .shown = shown,
            .get = [] { return g_app.language ? g_app.language() : g_language; },
            .set =
                [](int value) {
                    g_app.set_language ? g_app.set_language(value) : void(g_language = value);
                },
            .options = std::move(names),
            .section = SettingsSection::General};
}

/// In a battle on Big Screen and in the window, unless each screen has its own.
bool OnOneScreen(const MenuModel& m) {
    return m.core.way != Way::AngelsAim && m.kiu_battle_screens == 0;
}

bool WithItems(const MenuModel& m) {
    return OnOneScreen(m) && m.kiu_bottom_hud_items;
}

bool WithPowers(const MenuModel& m) {
    return WithItems(m) && Hud::g_power_menu.load() != static_cast<uint32_t>(Hud::PowerMenu::Off);
}

/// Of Power Menu's, under More as in Angel's Aim. Its places are the picture's there, not the
/// room's: percent, not degrees.
template <auto& Value>
AppRow PowerRow(Slot slot, const char* label, const char* tip, float least) {
    return {.id = IdOf(slot),
            .group = AimGroup::BottomScreen,
            .kind = AppRow::Kind::Slider,
            .label = label,
            .tip = tip,
            .shown = &WithPowers,
            .get = [] { return static_cast<int>(Value.load()); },
            .set = [](int value) { Value.store(value); },
            .range = {least, 100.0f, 1.0f},
            .text = [](float value) { return std::to_string(std::lround(value)) + "%"; },
            .last = true,
            .more = true};
}

/// A part of the battle's HUD, shown or not (one_screen/hud/shown_parts.h). Draft words.
template <Hud::Own Part>
AppRow PartRow(const char* label, const char* tip, AimGroup group, bool more = false,
               bool (*shown)(const MenuModel&) = &OnOneScreen) {
    static_assert(LastPart - FirstPart + 1 == static_cast<int>(Hud::kOwn));
    return {.id = static_cast<Id>(static_cast<int>(IdOf(FirstPart)) + static_cast<int>(Part)),
            .group = group,
            .label = label,
            .tip = tip,
            .shown = shown,
            .get = [] { return static_cast<int>(!Hud::Hidden(Part)); },
            .set = [](int value) { Hud::Hide(Part, value == 0); },
            .last = true,
            .more = more};
}

/// Its page is the window's (window/rooms.h), or the menu's own in the headset (rooms_page.cpp).
AppRow RoomsRow(Slot slot, bool (*shown)(const MenuModel&)) {
    return {.id = IdOf(slot),
            .kind = AppRow::Kind::Button,
            .label = "Multiplayer",
            .tip = "Rooms for playing the game's Together, Nearby with others.",
            .shown = shown,
            .get = [] { return 0; },
            .set =
                [](int) {
                    if (g_app.open_rooms) {
                        g_app.open_rooms();
                    }
                },
            .options = {"Open", "Open"},
            .section = SettingsSection::General};
}

} // namespace

const char* NoStates() {
    return g_app.in_room && g_app.in_room() // draft
               ? "Save states are off in a room: the others' games can't go back with yours."
               : nullptr;
}

const char* AutosaveTip() {
    return g_app.in_room && g_app.in_room() // draft
               ? "Rests in a room, where each autosave would freeze your game for a moment."
               : nullptr;
}

std::vector<Language> LanguagesOf(Languages which) {
    switch (which) {
    case Languages::Europe:
        return {kEurope.begin(), kEurope.end()};
    case Languages::America:
        return {kAmerica.begin(), kAmerica.end()};
    case Languages::None:
        break;
    }
    return {};
}

void SetAppCalls(const AppCalls& calls) {
    g_app = calls;
}

bool SettingsWindowShown() {
    return g_app.settings_window;
}

FrameXr::Menu::AppMenu::RowPage RoomsRowPage() {
    return {.row = IdOf(RoomsInVr),
            .now = []() -> std::shared_ptr<const void> {
                return g_app.rooms ? g_app.rooms() : nullptr;
            },
            .draw = &RoomsPage,
            .press =
                [](int index) {
                    if (g_app.rooms_press && index >= 0) {
                        g_app.rooms_press(static_cast<RoomsPart>(index));
                    }
                },
            .opened =
                [] {
                    if (g_app.rooms_press) { // a question from the last time
                        g_app.rooms_press(RoomsPart::Stay);
                    }
                }};
}

std::vector<AppRow> GeneralRows() {
    return {
        {.id = IdOf(Fullscreen),
         .label = "Fullscreen",
         .tip = "F11 or Alt+Enter do the same.",
         .shown = [](const MenuModel& m) { return m.core.way == Way::Window; },
         .get =
             [] { return static_cast<int>(g_app.fullscreen ? g_app.fullscreen() : g_fullscreen); },
         .set =
             [](int value) {
                 g_app.set_fullscreen ? g_app.set_fullscreen(value != 0)
                                      : void(g_fullscreen = value != 0);
             },
         .section = SettingsSection::General},
        {.id = IdOf(Volume),
         .kind = AppRow::Kind::Slider,
         .label = "Volume",
         .tip = "How loud the game is.",
         .get = [] { return g_app.volume ? g_app.volume() : g_volume; },
         .set =
             [](int value) { g_app.set_volume ? g_app.set_volume(value) : void(g_volume = value); },
         .range = {0.0f, 100.0f, 5.0f},
         .text = [](float value) { return std::to_string(std::lround(value)) + "%"; },
         .section = SettingsSection::General},
        LanguageRow(LanguageEurope, Languages::Europe,
                    [](const MenuModel&) { return Now() == Languages::Europe; }),
        LanguageRow(LanguageAmerica, Languages::America,
                    [](const MenuModel&) { return Now() == Languages::America; }),
        RoomsRow(Rooms, [](const MenuModel& m) { return m.core.way == Way::Window; }),
        RoomsRow(RoomsInVr, [](const MenuModel& m) { return m.core.way != Way::Window; }),
        {.id = IdOf(ButtonPictures), // draft words
         .label = "Button Pictures",
         .tip = "Shows the buttons you press in the game's pictures, not the 3DS's.",
         .shown = [](const MenuModel& m) { return m.core.way != Way::AngelsAim; },
         .get = [] { return static_cast<int>(Prompts::g_wanted.load()); },
         .set = [](int value) { Prompts::g_wanted.store(value != 0); },
         .section = SettingsSection::General},
        {.id = IdOf(Folder),
         .kind = AppRow::Kind::Button,
         .label = "App Folder",
         .tip = "Saves, settings, mods and the log.",
         .shown = [](const MenuModel& m) { return m.core.way == Way::Window; },
         .get = [] { return 0; },
         .set =
             [](int) {
                 if (g_app.open_folder) {
                     g_app.open_folder();
                 }
             },
         .options = {"Open", "Open"},
         .section = SettingsSection::General},
        {.id = IdOf(FrameRate), // draft words
         .kind = AppRow::Kind::Choice,
         .label = "Frame Rate",
         .tip = "Display shows as many pictures a second as your screen, up to 144.",
         .shown = [](const MenuModel& m) { return m.core.way == Way::Window; },
         .get =
             [] {
                 return static_cast<int>(g_app.display_rate ? g_app.display_rate()
                                                            : g_display_rate);
             },
         .set =
             [](int value) {
                 g_app.set_display_rate ? g_app.set_display_rate(value != 0)
                                        : void(g_display_rate = value != 0);
             },
         .options = {"60", "Display"},
         .section = SettingsSection::Graphics,
         .why_not = [] { return g_app.no_display_rate ? g_app.no_display_rate() : std::string{}; }},
        {.id = IdOf(WindowAspect), // draft words
         .kind = AppRow::Kind::Menu,
         .label = "Aspect Ratio",
         .tip = "The picture's shape in a battle; Automatic is the window's own, from 4:3 to 32:9.",
         .shown = [](const MenuModel& m) { return m.core.way == Way::Window; },
         .get =
             [] {
                 return FrameXr::Menu::ShapeIndexOf(
                     static_cast<int>(Settings::values.vr_top_aspect.GetValue()));
             },
         .set =
             [](int index) {
                 Settings::values.vr_top_aspect.SetValue(
                     static_cast<uint32_t>(FrameXr::Menu::ShapeValueAt(index)));
             },
         .options = {"Automatic", "Standard (4:3)", "3DS (5:3)", "Widescreen (16:9)",
                     "Ultrawide (21:9)", "Super Ultrawide (32:9)"}, // AppMenu::shapes'
         .section = SettingsSection::Graphics},
        {.id = IdOf(FieldOfView), // draft words
         .kind = AppRow::Kind::Slider,
         .label = "Field of View",
         .tip = "How much of a battle is in the picture; 100% is the game's own.",
         .shown = [](const MenuModel& m) { return m.core.way != Way::AngelsAim; },
         .get = [] { return static_cast<int>(Shape::g_view.load()); },
         .set = [](int value) { Shape::g_view.store(static_cast<uint32_t>(value)); },
         .range = {static_cast<float>(Shape::kViewLeast), static_cast<float>(Shape::kViewMost),
                   5.0f},
         .text = [](float value) { return std::to_string(std::lround(value)) + "%"; },
         .section = SettingsSection::Graphics},
        {.id = IdOf(PrepareShaders),
         .label = "Prepare Shaders",
         .tip = "Prepares the game's shaders before you play; recommended for smoother gameplay on "
                "standalone.",
         .get =
             [] {
                 return static_cast<int>(g_app.prepare_shaders ? g_app.prepare_shaders()
                                                               : g_prepare_shaders);
             },
         .set =
             [](int value) {
                 g_app.set_prepare_shaders ? g_app.set_prepare_shaders(value != 0)
                                           : void(g_prepare_shaders = value != 0);
             },
         .section = SettingsSection::Graphics},
        PartRow<Hud::Own::HealthBar>("Health Bar", "Shows Pit's health in the top left corner.",
                                     AimGroup::Hud),
        PartRow<Hud::Own::Score>("Score", "Shows the score in the top right corner.",
                                 AimGroup::Hud),
        PartRow<Hud::Own::ViewHint>("View Hint",
                                    "Shows the button for Change View after you changed the view.",
                                    AimGroup::Hud),
        PartRow<Hud::Own::Autosave>("Autosave Icon", "Shows when the game saves.", AimGroup::Hud,
                                    true),
        PartRow<Hud::Own::WiFi>("Wi-Fi Icon", "Shows the game's connection in Together.",
                                AimGroup::Hud, true),
        PartRow<Hud::Own::Battery>("Battery Icon", "Shows the 3DS's battery next to the score.",
                                   AimGroup::Hud, true),
        {.id = IdOf(PowerPlace), // draft words: the tips, which in Angel's Aim have the hand and °
         .group = AimGroup::BottomScreen,
         .kind = AppRow::Kind::Choice,
         .label = FrameXr::Menu::kKiuPowerMenuRow,
         .tip = "Where your powers are in battles.",
         .shown = &WithItems,
         .get = [] { return static_cast<int>(Hud::g_power_menu.load()); },
         .set = [](int value) { Hud::g_power_menu.store(static_cast<uint32_t>(value)); },
         .options = {FrameXr::Menu::kKiuPowerMenuOff, FrameXr::Menu::kKiuPowerMenuHealthBar,
                     FrameXr::Menu::kKiuPowerMenuMiddle, FrameXr::Menu::kKiuPowerMenuScore},
         .last = true},
        PartRow<Hud::Own::SpecialAttack>("Special Attack", "Shows your special attacks in the air.",
                                         AimGroup::BottomScreen, false, &WithItems),
        PowerRow<Hud::g_power_across>(
            PowerAcross, FrameXr::Menu::kKiuPowerMenuAcrossRow,
            "How far left or right the power menu is. 0% is its usual place.",
            static_cast<float>(-Hud::kPowerMost)),
        PowerRow<Hud::g_power_height>(PowerHeight, FrameXr::Menu::kKiuPowerMenuHeightRow,
                                      "How high the power menu is. 0% is its usual place.",
                                      static_cast<float>(-Hud::kPowerMost)),
        PowerRow<Hud::g_power_opacity>(PowerOpacity, FrameXr::Menu::kKiuPowerMenuOpacityRow,
                                       FrameXr::Menu::kKiuPowerMenuOpacityTip,
                                       static_cast<float>(Hud::kPowerSolidLeast)),
        {.id = IdOf(PortraitSize), // draft words
         .group = AimGroup::BottomScreen,
         .kind = AppRow::Kind::Slider,
         .label = "Character Portraits Size",
         .tip = "How large the characters are when they talk.",
         .shown = [](const MenuModel& m) { return OnOneScreen(m) && m.kiu_talk_portraits; },
         .get = [] { return static_cast<int>(Hud::g_portrait_size.load()); },
         .set = [](int value) { Hud::g_portrait_size.store(static_cast<uint32_t>(value)); },
         .range = {static_cast<float>(Hud::kPortraitLeast), static_cast<float>(Hud::kPortraitMost),
                   5.0f},
         .text = [](float value) { return std::to_string(std::lround(value)) + "%"; },
         .last = true,
         .more = true},
        PartRow<Hud::Own::Match>("Match", "Shows the clock and the players in a match in Together.",
                                 AimGroup::BottomScreen, true),
        // Where the HUD's other rows are: Both Screens leaves the game's screens as they are.
        {.id = IdOf(ActivePowers), // draft words
         .group = FrameXr::Menu::AimGroup::Hud,
         .label = "Active Powers",
         .tip = "Shows powers, items and effects on Pit and how long they last.",
         .shown =
             [](const MenuModel& m) {
                 return OnOneScreen(m) ||
                        (m.core.way == Way::AngelsAim &&
                         FrameXr::Menu::AngelsAimRowsShown(true, m.immersive_mode));
             },
         .get = [] { return static_cast<int>(VideoCore::KiuEffects::g_live.wanted.load()); },
         .set = [](int value) { VideoCore::KiuEffects::g_live.wanted.store(value != 0); },
         .last = true},
    };
}

} // namespace UprisingVr::Menu

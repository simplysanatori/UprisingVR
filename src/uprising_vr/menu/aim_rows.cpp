// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The rows for aiming with a mouse, a gamepad's stick and its gyro (one_screen/aim), on pages of
// their own under Aiming. One set of values for the window and the big screen.

#include <cmath>
#include <cstdio>
#include "frame_xr/menu/app_menu.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Menu {

using Aim::Values;
using Common::FrameWay::Way;
using FrameXr::Menu::AimGroup;
using FrameXr::Menu::AppRow;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;

namespace {

Values g_values; // without calls: the page dump, the tests
AimCalls g_calls;

/// Its rows' places from Id::AppRow on: these to 31, general_rows.cpp's to 63.
enum Slot {
    LandMouse,
    MouseLand,
    MouseInvert,
    StickAir,
    StickLand,
    StickDeadZone,
    StickInvert,
    Gyro,
    GyroAir,
    GyroLand,
    GyroInvert,
    Calibrate,
    MouseInvertX,
    StickInvertX,
    GyroInvertX,
    GyroButton,
    AimWith
};

constexpr Id IdOf(Slot slot) {
    return static_cast<Id>(static_cast<int>(Id::AppRow) + slot);
}
int ValueOf(const MenuModel& m, Slot slot) {
    return FrameXr::Menu::AppRowValue(m, IdOf(slot));
}

Values Now() {
    return g_calls.get ? g_calls.get() : g_values;
}
void Keep(const Values& values) {
    g_calls.set ? g_calls.set(values) : void(g_values = values);
}

template <int Values::* Member>
int Whole() {
    return Now().*Member;
}
template <int Values::* Member>
void SetWhole(int value) {
    Values v = Now();
    v.*Member = value;
    Keep(v);
}
/// The menu's sliders are whole numbers: hundredths.
template <float Values::* Member>
int Hundredths() {
    return static_cast<int>(std::lround(Now().*Member * 100.0f));
}
template <float Values::* Member>
void SetHundredths(int value) {
    Values v = Now();
    v.*Member = static_cast<float>(value) / 100.0f;
    Keep(v);
}

std::string Times(float value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%.2fx", value / 100.0f);
    return text;
}
std::string Percent(float value) {
    return std::to_string(std::lround(value)) + "%";
}

/// The window, or the big screen when no beam aims; either way only Direct Aim is ours.
bool Aims(const MenuModel& m) {
    return m.gyro_aim == 2 && (m.core.way == Way::Window || m.core.way == Way::BigScreen);
}
bool Mouse(const MenuModel& m) {
    return Aims(m) && m.core.way == Way::Window;
}
bool LooksAround(const MenuModel& m) {
    return Mouse(m) && ValueOf(m, LandMouse) == 0;
}
bool GyroOn(const MenuModel& m) {
    return Aims(m) && ValueOf(m, Gyro) != 0;
}
bool OnBigScreen(const MenuModel& m) {
    return Aims(m) && m.core.way == Way::BigScreen;
}

template <float Values::* Member>
AppRow Slider(Slot slot, AimGroup group, const char* label, const char* tip,
              bool (*shown)(const MenuModel&), FrameXr::Menu::SliderRange range,
              std::string (*text)(float)) {
    return {.id = IdOf(slot),
            .group = group,
            .kind = AppRow::Kind::Slider,
            .label = label,
            .tip = tip,
            .shown = shown,
            .get = &Hundredths<Member>,
            .set = &SetHundredths<Member>,
            .range = range,
            .text = text};
}
template <int Values::* Member>
AppRow Switch(Slot slot, AimGroup group, const char* label, const char* tip,
              bool (*shown)(const MenuModel&)) {
    return {.id = IdOf(slot),
            .group = group,
            .label = label,
            .tip = tip,
            .shown = shown,
            .get = &Whole<Member>,
            .set = &SetWhole<Member>};
}

} // namespace

void SetAimCalls(const AimCalls& calls) {
    g_calls = calls;
}

std::vector<AppRow> AimRows() {
    using G = AimGroup;
    using V = Values;
    // The ranges are Aim::Rows()'.
    std::vector<std::string> buttons;
    for (const Aim::GyroButton& button : Aim::kGyroButtons) {
        buttons.emplace_back(button.name);
    }
    constexpr FrameXr::Menu::SliderRange kStick{25.0f, 300.0f, 5.0f}, kGyro{25.0f, 400.0f, 5.0f};
    return {
        {.id = IdOf(LandMouse),
         .group = G::Mouse,
         .kind = AppRow::Kind::Choice,
         .label = "On Land",
         .tip = "Look Around turns the camera with the mouse, Free Reticle turns it near the "
                "picture's edges.",
         .shown = &Mouse,
         .get = &Whole<&V::land_mouse>,
         .set = &SetWhole<&V::land_mouse>,
         .options = {"Look Around", "Free Reticle"}},
        Slider<&V::mouse_land>(MouseLand, G::Mouse, "Speed on Land",
                               "How fast the mouse turns the camera.", &LooksAround,
                               {10.0f, 500.0f, 10.0f}, &Times),
        Switch<&V::mouse_invert_x>(MouseInvertX, G::Mouse, "Invert Horizontal", // draft
                                   "Swaps left and right for the mouse on land.", &LooksAround),
        Switch<&V::mouse_invert_y>(MouseInvert, G::Mouse, "Invert Vertical",
                                   "Swaps up and down for the mouse on land.", &LooksAround),
        Slider<&V::stick_air>(StickAir, G::RightStick, "Speed in the Air",
                              "How fast the right stick moves the reticle.", &Aims, kStick, &Times),
        Slider<&V::stick_land>(StickLand, G::RightStick, "Speed on Land",
                               "How fast the right stick turns the camera.", &Aims, kStick, &Times),
        Slider<&V::stick_dead_zone>(StickDeadZone, G::RightStick, "Dead Zone",
                                    "How far the right stick moves before it aims.", &Aims,
                                    {15.0f, 50.0f, 1.0f}, &Percent),
        Switch<&V::stick_invert_x>(StickInvertX, G::RightStick, "Invert Horizontal", // draft
                                   "Swaps left and right for the right stick.", &Aims),
        Switch<&V::stick_invert_y>(StickInvert, G::RightStick, "Invert Vertical",
                                   "Swaps up and down for the right stick.", &Aims),
        {.id = IdOf(Gyro),
         .group = G::Gyro,
         .kind = AppRow::Kind::Choice,
         .label = "Gyro",
         .tip = "Tilting the gamepad or the controller moves the aim, on top of the right stick.",
         .shown = &Aims,
         .get = &Whole<&V::gyro>,
         .set = &SetWhole<&V::gyro>,
         .options = {"Off", "On", "While Held"}}, // draft: the last
        {.id = IdOf(GyroButton),                  // draft words
         .group = G::Gyro,
         .kind = AppRow::Kind::Menu,
         .label = "Gyro Button",
         .tip = "Hold it to aim with the gyro; it still does its own job in the game.",
         .shown = [](const MenuModel& m) { return Aims(m) && ValueOf(m, Gyro) == 2; },
         .get = &Whole<&V::gyro_button>,
         .set = &SetWhole<&V::gyro_button>,
         .options = std::move(buttons)},
        Slider<&V::gyro_air>(GyroAir, G::Gyro, "Speed in the Air",
                             "How fast the gyro moves the reticle.", &GyroOn, kGyro, &Times),
        Slider<&V::gyro_land>(GyroLand, G::Gyro, "Speed on Land",
                              "How fast the gyro turns the camera.", &GyroOn, kGyro, &Times),
        Switch<&V::gyro_invert_x>(GyroInvertX, G::Gyro, "Invert Horizontal", // draft
                                  "Swaps left and right for the gyro.", &GyroOn),
        Switch<&V::gyro_invert_y>(GyroInvert, G::Gyro, "Invert Vertical",
                                  "Swaps up and down for the gyro.", &GyroOn),
        {.id = IdOf(Calibrate),
         .group = G::Gyro,
         .kind = AppRow::Kind::Button,
         .label = "Calibrate Gyro",
         .tip = "Put the gamepad down first; it takes a second once the game runs.",
         .shown = &GyroOn,
         .get = [] { return g_calls.calibrating && g_calls.calibrating() ? 1 : 0; },
         .set =
             [](int) {
                 if (g_calls.calibrate) {
                     g_calls.calibrate();
                 }
             },
         .options = {"Start", "Calibrating"}},
        {.id = IdOf(AimWith), // draft words
         .group = G::Aiming,
         .kind = AppRow::Kind::Choice,
         .label = "Aim With",
         .tip = Standalone::g_on ? "Controller aims where you point it, Right Stick aims with the "
                                   "stick and the gyro."
                                 : "Controller aims where you point it, Right Stick aims as in "
                                   "Flat, with the gyro.",
         .shown = &OnBigScreen,
         .get = &Whole<&V::screen_stick>,
         .set = &SetWhole<&V::screen_stick>,
         .options = {"Controller", "Right Stick"},
         .last = true},
    };
}

bool StickAims(const MenuModel& m) {
    return OnBigScreen(m) && ValueOf(m, AimWith) != 0;
}

bool ModAims(Way way) {
    return way == Way::BigScreen && g_calls.mod_in_memory && g_calls.mod_in_memory();
}

/// The turning at the picture's edges: in the window it is the mouse's Free Reticle's, on the big
/// screen the beam's, with what else is for it, and only with a C-Stick mod. Without one the
/// right stick turns, and only its speed is left (kiu_probe.cpp, Kiu::Turn::RightStickOn).
AimGroup GroupOf(Id id, AimGroup own, const MenuModel& m) {
    const bool shots = id == Id::Projectiles || id == Id::ProjectileOpacity ||
                       id == Id::ProjectileSize || id == Id::ProjectileSpeed;
    if (shots && (StickAims(m) || !m.weapon_in_hand || m.gyro_aim == 0)) {
        return AimGroup::Count; // nothing flies without a hand that aims and its weapon
    }
    // The right stick's turn is one thing in both ways in VR (kiu_turn.cpp), but for a stick that
    // aims and for the mod's own.
    const bool turns = m.core.way == Way::AngelsAim ||
                       (m.core.way == Way::BigScreen && !StickAims(m) && !ModAims(m.core.way));
    if ((id == Id::KiuSnapTurn && !turns) ||
        (id == Id::TurnSpeed && turns && m.kiu_snap_turn != 0)) {
        return AimGroup::Count; // with Turning's degrees there is no speed
    }
    const bool edges = id == Id::TurnZone || id == Id::TurnZoneFrom || id == Id::TurnSpeedVertical;
    if (StickAims(m) &&
        (id == Id::LaserSight || id == Id::KeepOnScreen || id == Id::TurnSpeed || edges)) {
        return AimGroup::Count; // the beam's
    }
    if (edges && m.core.way != Way::Window && !ModAims(m.core.way)) {
        return AimGroup::Count;
    }
    if (m.core.way != Way::Window ||
        (id != Id::TurnZone && id != Id::TurnSpeed && id != Id::TurnSpeedVertical)) {
        return own;
    }
    return Mouse(m) && ValueOf(m, LandMouse) == 1 ? AimGroup::Mouse : AimGroup::Count;
}

} // namespace UprisingVr::Menu

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The rows for Pit and his camera on Big Screen and in the window (play/values.h). Draft words.

#include <cmath>
#include <string>
#include "frame_xr/menu/app_menu.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/play/values.h"

namespace UprisingVr::Menu {

using Common::FrameWay::Way;
using FrameXr::Menu::AimGroup;
using FrameXr::Menu::AppRow;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;

namespace {

/// 80 to 95 of the app's rows; the others' are in aim_rows.cpp and general_rows.cpp.
enum Slot { CameraDistance = 80, LookFurther, WalkByDefault, WalkSpeed, FlickToDash, Last = 95 };
constexpr Id IdOf(Slot slot) {
    return static_cast<Id>(static_cast<int>(Id::AppRow) + slot);
}

bool OneScreen(const MenuModel& m) {
    return m.core.way == Way::Window || m.core.way == Way::BigScreen;
}

template <auto& Value, const Play::Range& In>
AppRow Slider(Slot slot, AimGroup group, const char* label, const char* tip,
              std::string (*text)(float)) {
    return {.id = IdOf(slot),
            .group = group,
            .kind = AppRow::Kind::Slider,
            .label = label,
            .tip = tip,
            .shown = &OneScreen,
            .get = [] { return static_cast<int>(Value.load()); },
            .set = [](int v) { Value.store(In.Fit(static_cast<uint32_t>(v < 0 ? 0 : v))); },
            .range = {static_cast<float>(In.least), static_cast<float>(In.most),
                      static_cast<float>(In.step)},
            .text = text,
            .last = true};
}

template <std::atomic<bool>& Value>
AppRow Switch(Slot slot, AimGroup group, const char* label, const char* tip) {
    return {.id = IdOf(slot),
            .group = group,
            .label = label,
            .tip = tip,
            .shown = &OneScreen,
            .get = [] { return static_cast<int>(Value.load()); },
            .set = [](int v) { Value.store(v != 0); },
            .last = true};
}

std::string Percent(float value) {
    return std::to_string(std::lround(value)) + "%";
}

} // namespace

std::vector<AppRow> PlayRows() {
    using G = AimGroup;
    return {
        Slider<Play::g_camera_distance, Play::kCameraDistance>(
            CameraDistance, G::View, "Camera Distance", "How far behind Pit the camera is on land.",
            &Percent),
        Slider<Play::g_look_further, Play::kLookFurther>(
            LookFurther, G::View, "Look Further Up and Down",
            "How many degrees further than in the game the camera turns up and down on land.",
            [](float value) {
                const long degrees = std::lround(value);
                return degrees == 0 ? std::string{"Off"} : "+" + std::to_string(degrees) + "°";
            }),
        Switch<Play::g_walk_by_default>(
            WalkByDefault, G::Aiming, "Walk by Default",
            "With a keyboard Pit walks on land, and runs while you hold the walk key."),
        Slider<Play::g_walk_speed, Play::kWalkSpeed>(
            WalkSpeed, G::Aiming, "Walk Speed", "How fast Pit walks with a keyboard.", &Percent),
        Switch<Play::g_flick_to_dash>(
            FlickToDash, G::Aiming, "Flick to Dash",
            "A quick flick of the stick that moves Pit dashes on land and dodges in the air."),
    };
}

bool FlickDashes(const MenuModel& m) {
    return !OneScreen(m) || FrameXr::Menu::AppRowValue(m, IdOf(FlickToDash)) != 0;
}

} // namespace UprisingVr::Menu

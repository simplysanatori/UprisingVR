// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include "common/frame_way.h"
#include "common/settings.h"
#include "uprising_vr/display/rows.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Display {

using Common::FrameWay::Way;
using FrameXr::Menu::AppRow;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;
using FrameXr::Menu::SettingsSection;
using Layout::EyesShown;

namespace {

Calls g_calls;
Camera g_camera = Camera::None; // without calls

/// This folder's part of Id::AppRow's room.
enum Slot {
    ScreenLayout = 64,
    VSync,
    IntegerScaling,
    Rotation,
    Kind3d,
    Depth,
    SwapEyes,
    CameraSource,
    CameraPicture,
    WebcamName,
    Filter,
    Header3d,
    HeaderPicture,
    On3d,
    DepthVr
};
constexpr Id IdOf(Slot slot) {
    return static_cast<Id>(static_cast<int>(Id::AppRow) + slot);
}

bool InFlat(const MenuModel& m) {
    return m.core.way == Way::Window;
}

/// The game's camera is there for its own picture, wherever that is shown.
bool OnScreen(const MenuModel& m) {
    return InFlat(m) || m.core.way == Way::BigScreen;
}
/// A picture is chosen in Flat, and a standalone headset has neither that nor a webcam.
bool HasCamera(const MenuModel& m) {
    return OnScreen(m) && !Standalone::g_on;
}
std::string NeedsWindow() {
    return Common::FrameWay::g_now.way.load(std::memory_order_relaxed) == Way::BigScreen
               ? "Choose it in Flat."
               : std::string{};
}

void Changed() {
    if (g_calls.changed) {
        g_calls.changed();
    }
}

/// In the menu's order: full pictures before the squeezed ones, as in Boto VR.
constexpr std::array<EyesShown, 6> kEyes{EyesShown::Beside,  EyesShown::BesideHalf,
                                         EyesShown::Above,   EyesShown::AboveHalf,
                                         EyesShown::RedCyan, EyesShown::Rows};

int EyesIndex() {
    const auto it = std::find(kEyes.begin(), kEyes.end(), static_cast<EyesShown>(g_eyes.load()));
    return it == kEyes.end() ? 0 : static_cast<int>(it - kEyes.begin());
}

bool Has3d() {
    return Settings::values.factor_3d.GetValue() != 0;
}
std::string Needs3d() {
    return Has3d() ? std::string{} : "3D Depth is Off.";
}
bool OnBigScreen(const MenuModel& m) {
    return m.core.way == Way::BigScreen;
}
std::string Percent(float value) {
    return std::to_string(std::lround(value)) + "%";
}
void SetDepth(uint32_t percent) {
    Settings::values.factor_3d.SetValue(percent);
    Changed();
}

/// Picture Filter's choices.
enum Filters { Smooth, Sharp, Pixels };

const std::vector<std::string>& WebcamNames() {
    static const std::vector<std::string> kNone;
    return g_calls.webcams ? g_calls.webcams() : kNone;
}

Camera CameraNow() {
    return g_calls.camera ? g_calls.camera() : g_camera;
}

} // namespace

std::string Needs3dOn() {
    return Has3d() ? std::string{} : "3D is Off.";
}

void SetCalls(const Calls& calls) {
    g_calls = calls;
}

// All draft words.
std::vector<AppRow> Rows3d() {
    return {
        {.id = IdOf(Header3d),
         .kind = AppRow::Kind::Header,
         .label = "Stereoscopic 3D",
         .shown = &OnScreen,
         .section = SettingsSection::Graphics},
        {.id = IdOf(Depth),
         .kind = AppRow::Kind::Slider,
         .label = "3D Depth",
         .tip = "How strong the 3D is.",
         .shown = &InFlat,
         .get = [] { return static_cast<int>(Settings::values.factor_3d.GetValue()); },
         .set = [](int value) { SetDepth(static_cast<u32>(std::clamp(value, 0, 100))); },
         .range = {0.0f, 100.0f, 5.0f},
         .text = [](float value) { return value < 0.5f ? std::string{"Off"} : Percent(value); },
         .section = SettingsSection::Graphics},
        // On the big screen, in place of Azahar VR's 3D Depth. Off is the same as 0 there.
        {.id = IdOf(On3d),
         .label = "3D",
         .tip = "Off draws one picture for both eyes, which takes less power.",
         .shown = &OnBigScreen,
         .get = [] { return static_cast<int>(Has3d()); },
         .set =
             [](int value) {
                 const uint32_t depth = Settings::values.factor_3d.GetValue();
                 if ((value != 0) == (depth != 0)) {
                     return;
                 }
                 if (depth != 0) {
                     g_depth_kept = depth;
                 }
                 SetDepth(depth != 0 ? 0 : g_depth_kept.load());
             },
         .section = SettingsSection::Graphics},
        {.id = IdOf(DepthVr),
         .kind = AppRow::Kind::Slider,
         .label = "3D Depth",
         .tip = "How strong the 3D is.",
         .shown = &OnBigScreen,
         .get =
             [] {
                 const uint32_t depth = Settings::values.factor_3d.GetValue();
                 return static_cast<int>(depth != 0 ? depth : g_depth_kept.load());
             },
         .set =
             [](int value) {
                 if (Has3d()) {
                     SetDepth(std::clamp(static_cast<u32>(std::max(value, 0)), kDepthLeast, 100u));
                 }
             },
         .range = {static_cast<float>(kDepthLeast), 100.0f, 5.0f},
         .text = &Percent,
         .section = SettingsSection::Graphics,
         .why_not = &Needs3dOn},
        // Azahar's own name for it (its settings window).
        {.id = IdOf(Kind3d),
         .kind = AppRow::Kind::Menu,
         .label = "Stereoscopic 3D Mode",
         .tip = "How the window shows the two eyes' pictures, for 3D TVs and 3D glasses.",
         .shown = &InFlat,
         .get = &EyesIndex,
         .set =
             [](int value) {
                 g_eyes = static_cast<uint32_t>(kEyes[static_cast<std::size_t>(
                     std::clamp(value, 0, static_cast<int>(kEyes.size()) - 1))]);
                 Changed();
             },
         .options = {"Side-by-Side", "Half Side-by-Side", "Top-and-Bottom", "Half Top-and-Bottom",
                     "Anaglyph", "Interlaced"},
         .section = SettingsSection::Graphics,
         .why_not = &Needs3d},
        {.id = IdOf(SwapEyes),
         .label = "Swap Eyes",
         .tip = "Gives each eye the other eye's picture.",
         .shown = &InFlat,
         .get = [] { return static_cast<int>(g_swap_eyes.load()); },
         .set =
             [](int value) {
                 g_swap_eyes = value != 0;
                 Changed();
             },
         .section = SettingsSection::Graphics,
         .why_not = &Needs3d},
        {.id = IdOf(HeaderPicture),
         .kind = AppRow::Kind::Header,
         .label = "Picture",
         .shown = &OnScreen,
         .section = SettingsSection::Graphics},
    };
}

/// By Screens' numbers, Separate Windows last.
const std::vector<std::string>& ScreenLayouts() {
    static const std::vector<std::string> layouts = [] {
        std::vector<std::string> all{"Corner",  "Large Screen",  "Side by Side",
                                     "Stacked", "Hybrid Screen", "Secondary Only"};
        if (CanSeparateWindows()) {
            all.emplace_back("Separate Windows");
        }
        return all;
    }();
    return layouts;
}

std::vector<AppRow> Rows() {
    return {
        // Under Battle Screens, which the page has first.
        {.id = IdOf(ScreenLayout),
         .group = FrameXr::Menu::AimGroup::BottomScreen,
         .kind = AppRow::Kind::Menu,
         .label = "Screen Layout",
         .tip = "Where the two screens are in the window.",
         .shown = [](const MenuModel& m) { return InFlat(m) && m.kiu_battle_screens == 1; },
         .get = [] { return static_cast<int>(ScreensNow()); },
         .set =
             [](int value) {
                 g_screens = static_cast<uint32_t>(value);
                 Changed();
             },
         .last = true,
         .options_now = &ScreenLayouts},
        {.id = IdOf(VSync),
         .label = "V-Sync",
         .tip = "On prevents tearing, Off shows each picture as soon as it's ready.",
         .shown = &InFlat,
         .get = [] { return static_cast<int>(Settings::values.use_vsync.GetValue()); },
         .set =
             [](int value) {
                 Settings::values.use_vsync.SetValue(value != 0);
                 Changed();
             },
         .section = SettingsSection::Graphics},
        {.id = IdOf(IntegerScaling),
         .label = "Integer Scaling",
         .tip = "Scales the game only by whole numbers, with a border around it.",
         .shown = &InFlat,
         .get = [] { return static_cast<int>(Settings::values.use_integer_scaling.GetValue()); },
         .set =
             [](int value) {
                 Settings::values.use_integer_scaling.SetValue(value != 0);
                 Changed();
             },
         .section = SettingsSection::Graphics},
        {.id = IdOf(Rotation),
         .kind = AppRow::Kind::Choice,
         .label = "Rotation",
         .tip = "Turns the picture in the window clockwise.",
         .shown = &InFlat,
         .get = [] { return static_cast<int>(g_turns.load()); },
         .set =
             [](int value) {
                 g_turns = static_cast<uint32_t>(value);
                 Changed();
             },
         .options = {"0\u00b0", "90\u00b0", "180\u00b0", "270\u00b0"},
         .section = SettingsSection::Graphics},
        {.id = IdOf(Filter),
         .kind = AppRow::Kind::Choice,
         .label = "Picture Filter",
         .tip = "How the game's pixels are scaled to the window: blended, blended only at their "
                "edges, or not at all.",
         .shown = &InFlat,
         .get =
             [] {
                 return static_cast<int>(!Settings::values.filter_mode.GetValue() ? Pixels
                                         : g_sharp                                ? Sharp
                                                                                  : Smooth);
             },
         .set =
             [](int value) {
                 Settings::values.filter_mode.SetValue(value != Pixels);
                 g_sharp = value == Sharp;
                 Changed();
             },
         .options = {"Smooth", "Sharp", "Pixels"},
         .section = SettingsSection::Graphics},
        {.id = IdOf(CameraSource),
         .kind = AppRow::Kind::Choice,
         .label = "Camera",
         .tip = "What the game's camera sees, for AR Cards.",
         .shown = &HasCamera,
         .get = [] { return static_cast<int>(CameraNow()); },
         .set =
             [](int value) {
                 const auto camera = static_cast<Camera>(std::clamp(value, 0, 2));
                 g_calls.set_camera ? g_calls.set_camera(camera) : void(g_camera = camera);
             },
         .options = {"None", "Picture", "Webcam"},
         .section = SettingsSection::General},
        {.id = IdOf(CameraPicture),
         .kind = AppRow::Kind::Button,
         .label = "Camera Picture",
         .tip = "A picture file for the game's camera.",
         .shown = [](const MenuModel& m) { return HasCamera(m) && CameraNow() == Camera::Picture; },
         .get = [] { return 0; },
         .set =
             [](int) {
                 if (g_calls.choose_picture) {
                     g_calls.choose_picture();
                 }
             },
         .options = {"Choose", "Choose"},
         .section = SettingsSection::General,
         .why_not = &NeedsWindow},
        {.id = IdOf(WebcamName),
         .kind = AppRow::Kind::Menu,
         .label = "Webcam",
         .tip = "Which webcam the game's camera uses.",
         .shown =
             [](const MenuModel& m) {
                 return HasCamera(m) && CameraNow() == Camera::Webcam && WebcamNames().size() > 1;
             },
         .get =
             [] {
                 const auto& names = WebcamNames();
                 const auto it = std::find(names.begin(), names.end(), Webcam());
                 return it == names.end() ? 0 : static_cast<int>(it - names.begin());
             },
         .set =
             [](int value) {
                 const auto& names = WebcamNames();
                 if (value >= 0 && value < static_cast<int>(names.size()) &&
                     SetWebcam(names[static_cast<std::size_t>(value)]) && g_calls.webcam_changed) {
                     g_calls.webcam_changed();
                 }
             },
         .section = SettingsSection::General,
         .options_now = &WebcamNames},
    };
}

} // namespace UprisingVr::Display

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Which row is for which way to play. A row of another way isn't there, it isn't greyed.

#include <algorithm>
#include <array>
#include <utility>
#include "frame_xr/menu/core_rows.h"
#include "frame_xr/menu/md3_fonts.h"
#include "uprising_vr/display/rows.h"
#include "uprising_vr/menu/about.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/menu/reticle.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Menu {

using Common::FrameWay::Way;
using FrameXr::Menu::AimGroup;
using FrameXr::Menu::CoreCaps;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;
using FrameXr::Menu::Tab;

namespace {

constexpr std::pair<Id, Ways> kWays[]{
    // The ways replace them.
    {Id::SwitchToFlat, kNoWay},
    {Id::ImmersiveMode, kNoWay},
    {Id::AngelsAimLink, kNoWay},
    {Id::CheatsWindow, kNoWay}, // Add Cheat does it here
    {Id::MoreSettings, kNoWay}, // but SettingsWindowShown
    // Position (its tab isn't there in the window)
    {Id::ScreenShape, kScreen},
    {Id::ImmersiveOffset, kNoWay}, // first person's screen is where the eyes are
    // Settings: what the headset draws
    {Id::Background, kVr},
    {Id::KeyColor, kVr},
    {Id::WindowScale, kNoWay}, // Azahar's window in the headset
    {Id::DynamicResolution, kVr},
    {Id::RefreshRate, kVr},
    {Id::OptimizePreset, kVr},
    {Id::SuperResolution, kVr},
    {Id::SuperResolutionSharpness, kVr},
    {Id::MetaSuperResolution, kVr},
    {Id::FrameGen, kVr},
    {Id::ImportLosslessDll, kVr},
    {Id::FrameGenFlow, kVr},
    {Id::FoveatedRendering, kVr},
    {Id::FoveationInnerRadius, kVr},
    {Id::FoveationMiddleRadius, kVr},
    {Id::FoveationMiddleRate, kVr},
    {Id::FoveationOuterRate, kVr},
    {Id::EvenFramePacing, kVr},
    // 3D for games that show both eyes one picture; this one draws two.
    {Id::Synthetic3d, kNoWay},
    {Id::HoloWindow, kNoWay}, // only with it
    {Id::Depth3d, kAim}, // the big screen has its own (display/rows.cpp)
    {Id::HudDepth, kScreen},
    {Id::Convergence, kVr},
    {Id::EyeTrackedConvergence, kVr},
    {Id::EyeConvergenceSpeed, kVr},
    {Id::SeeThroughSky, kVr},
    {Id::CameraZoom, kAim}, // the others have a real Field of View (GeneralRows)
    {Id::MotionClarityNormal, kScreen},
    {Id::MatchBottomNormal, kScreen},
    {Id::New3dsClock, kNoWay}, // for games that ask for 804 MHz: this one doesn't
    // Azahar VR's Immersive section. In first person the picture always fills the view and one
    // metre is Pit's (Layout::SolveKiuFirstPerson), so these change nothing.
    {Id::FillView, kNoWay},
    {Id::WorldScale, kNoWay},
    {Id::FollowScreen, kNoWay},
    {Id::ScaleMode, kNoWay},
    {Id::ScaleX, kNoWay},
    {Id::ScaleY, kNoWay},
    {Id::MarginX, kNoWay},
    {Id::MarginY, kNoWay},
    {Id::GameFov, kNoWay},
    {Id::MatchCamera, kNoWay},
    // (what does: CameraRows, and the last three in Graphics)
    {Id::HudSpacingX, kAim},
    {Id::HudSpacingY, kAim},
    {Id::CameraPullback, kAim},
    {Id::ScreenAsPanel, kAim},
    {Id::MotionClarity, kAim},
    {Id::MatchBottom, kAim},
    // Controls: the VR controllers
    {Id::FaceButtons, kVr},
    {Id::PcFaceButtons, kVr},
    {Id::ControllerType, kVr},
    {Id::ShowControllers, kVr},
    {Id::ControllersInFront, kVr},
    {Id::TouchpadTouch, kVr},
    {Id::TouchpadSide, kVr},
    {Id::TouchpadTouchLeft, kVr},
    {Id::PointerDot, kVr},
    {Id::BottomScreenReticle, kVr},
    {Id::ReticleSpeed, kVr},
    {Id::ReticleAtEdge, kVr},
    {Id::ReticleCenter, kVr},
    {Id::ReticleStick, kVr},
    {Id::ReticleEdgeCStick, kVr},
    // Stats
    {Id::StatsPosition, kVr},
    {Id::WristSide, kVr},
    // Angel's Aim, Aiming
    {Id::KiuMarkerSize, kAim},
    {Id::LaserSight, kScreen}, // to where the hand meets the picture; Angel's Aim has none
    {Id::KeepOnScreen, kScreen}, // Angel's Aim aims into the world, past any screen's edge
    {Id::GripFreesAim, kVr},
    {Id::MotionControls, kVr},
    {Id::TurnZoneFrom, kScreen}, // with a C-Stick mod (aim_rows.cpp GroupOf)
    {Id::CalibrateAim, kNoWay}, // the reticle is where the beam is, nothing to correct
    // Angel's Aim, View
    {Id::KiuOverShoulder, kAim},
    {Id::KiuPitOpacity, kAim},
    {Id::KiuSnapTurn, kVr},
    {Id::KiuCutscenes, kAim},
    {Id::KiuStickClick, kAim},
    // Angel's Aim, HUD: the one screen has size, opacity and the bottom screen's parts
    {Id::KiuHud, kAim},
    {Id::KiuSubtitleSize, kAim},
    {Id::KiuSubtitleHeight, kAim},
    {Id::KiuPowerMenu, kAim},
    {Id::KiuPowerMenuAcross, kAim},
    {Id::KiuPowerMenuHeight, kAim},
    {Id::KiuPowerMenuOpacity, kAim},
    {Id::KiuHudLinked, kAim},
    {Id::KiuHudAcross, kAim},
    {Id::KiuHudHeight, kAim},
    {Id::KiuBarAcross, kAim},
    {Id::KiuBarHeight, kAim},
    {Id::KiuScoreAcross, kAim},
    {Id::KiuScoreHeight, kAim},
    // Angel's Aim, Bottom Screen
    {Id::KiuBottomScreen, kAim},
    {Id::KiuBattleScreens, kOneScreen},
    {Id::KiuBottomSize, kAim},
    {Id::KiuBottomOpacity, kAim},
    {Id::KiuWristAngle, kAim},
    {Id::KiuWristAlong, kAim},
    {Id::KiuBottomReset, kAim},
    {Id::KiuBottomHudHeader, kAim}, // "while it is Off": there is no such row in the others
    {Id::KiuPortraitsBoth, kAim},
    {Id::KiuPortraitsLinked, kAim},
    {Id::KiuPortraitsAcross, kAim},
    {Id::KiuPortraitsHeight, kAim},
    // Angel's Aim, Weapon: Pit's hand, and what the controller does with a shot
    // Drawn in the hand on Big Screen as well, by the same settings (controls.cpp).
    {Id::WeaponInHand, kVr},
    {Id::WeaponOpacity, kVr},
    {Id::WeaponSize, kVr},
    {Id::WeaponScale, kVr},
    {Id::MuzzleFlash, kVr},
    {Id::MuzzleFlashSize, kVr},
    // Drawn from the hand into the screen. In Angel's Aim the game's own shots leave the weapon.
    {Id::Projectiles, kScreen},
    {Id::ProjectileOpacity, kScreen},
    {Id::ProjectileSize, kScreen},
    {Id::ProjectileSpeed, kScreen},
    {Id::GyroSensitivity, kVr}, // the controllers'; a gamepad's gyro has rows of its own
    {Id::Recoil, kVr},          // in the hand that aims, on Big Screen as well (controls.cpp)
    {Id::RecoilCharged, kVr},
    {Id::RecoilRapid, kVr},
    {Id::KiuHideOffHand, kAim},
    {Id::KiuArm, kAim},
};

Ways WayBit(Way way) {
    switch (way) {
    case Way::BigScreen:
        return kScreen;
    case Way::Window:
        return kWindow;
    case Way::AngelsAim:
    case Way::None: // an Immersive Mode that is none of the three
        break;
    }
    return kAim;
}

} // namespace

uint8_t WaysOf(Id id) {
    const auto it = std::find_if(std::begin(kWays), std::end(kWays),
                                 [id](const auto& row) { return row.first == id; });
    return it == std::end(kWays) ? kAllWays : it->second;
}

bool RowShown(Id id, const CoreCaps& core) {
    if (id == Id::MoreSettings && SettingsWindowShown()) {
        return true;
    }
    return (WaysOf(id) & WayBit(core.way)) != 0;
}

/// The 3D's rows on the big screen while it is off, and a size that Screen Gap 0 decides
/// (frame_xr/app.cpp JoinSecond).
static std::string WhyNot(Id id, const MenuModel& m) {
    static constexpr std::array k3d{Id::HudDepth, Id::Convergence, Id::EyeTrackedConvergence,
                                    Id::EyeConvergenceSpeed};
    if (id == Id::SecondaryScreenSize && m.screen_gap == 0 && !m.second_free) {
        return "At Screen Gap 0 it's as high as the Primary Screen."; // draft
    }
    return m.core.way == Way::BigScreen && std::find(k3d.begin(), k3d.end(), id) != k3d.end()
               ? Display::Needs3dOn()
               : std::string{};
}

bool TabShown(Tab tab, const CoreCaps& core) {
    switch (tab) {
    case Tab::Games:
    case Tab::Homebrew:
        return false;
    case Tab::Position:
        return core.way != Way::Window;
    default:
        return true;
    }
}

static std::vector<FrameXr::Menu::AppRow> AllRows() {
    auto rows = AimRows();
    const auto stereo = Display::Rows3d();
    rows.insert(rows.end(), stereo.begin(), stereo.end());
    const auto general = GeneralRows();
    rows.insert(rows.end(), general.begin(), general.end());
    const auto places = PlaceRows();
    rows.insert(rows.end(), places.begin(), places.end());
    const auto play = PlayRows();
    rows.insert(rows.end(), play.begin(), play.end());
    const auto display = Display::Rows();
    rows.insert(rows.end(), display.begin(), display.end());
    return rows;
}

bool InTheWindow() {
    return Common::FrameWay::g_now.way.load(std::memory_order_relaxed) == Way::Window;
}

FrameXr::Menu::AppMenu Make() {
    return {
        .plates = {{Tab::Main},
                   {.tab = Tab::Mods,
                    .segment = FrameXr::Menu::ModsSegment::AngelsAim,
                    .label = "Angel's Aim",
                    .icon = FrameXr::Menu::Icon::kViewInAr},
                   {Tab::Position},
                   {Tab::Controls},
                   {.tab = Tab::Mods,
                    .segment = FrameXr::Menu::ModsSegment::Cheats,
                    .label = "Cheats",
                    .icon = FrameXr::Menu::Icon::kCode},
                   {Tab::Mods},
                   {Tab::Stats},
                   {Tab::Settings}},
        .row = &RowShown,
        .tab = &TabShown,
        .why_not = &WhyNot,
        .rows = AllRows(),
        .aim_group = &GroupOf,
        .main = &MainPage,
        .reticle = &GameReticle,
        .one_scope = true,
        .required_mod = false,
        .delete_cheats = true,
        .about = {Standalone::g_on
                      ? "Kid Icarus: Uprising in first person with full 6DoF, or on a big screen."
                      : "Kid Icarus: Uprising in first person with full 6DoF, on a big screen, or "
                        "flat in "
                        "a window."},
        .shapes = {6, 3, 0, 1, 2, 7},
        .camera_rows = {{AimGroup::View, Id::CameraPullback},
                        {AimGroup::Hud, Id::HudSpacingX},
                        {AimGroup::Hud, Id::HudSpacingY}},
        .words =
            {{.id = Id::QuickSave, .tip_now = &NoStates},
             {.id = Id::QuickLoad, .tip_now = &NoStates},
             {.id = Id::SaveState, .tip_now = &NoStates},
             {.id = Id::LoadState, .tip_now = &NoStates},
             {.id = Id::Autosave, .tip_now = &AutosaveTip},
             {.id = Id::CameraPullback,
              .tip = "Moves the camera forward or back from where Pit stands."},
             {.id = Id::KiuDodge, // draft
              .tip_now =
                  [] {
                      if (!Common::FrameWay::OnScreen()) {
                          return static_cast<const char*>(nullptr);
                      }
                      return InTheWindow() && DodgeKeyNow() != 0
                                 ? "Dodges the way the Left Stick is pushed; on the keyboard, "
                                   "Left Ctrl dodges."
                                 : "In battles, this button dodges the way the Left Stick is "
                                   "pushed.";
                  },
              .options_now = []() -> const std::vector<std::string>* {
                  // The third is the 3DS's B: called what the player has it on.
                  static thread_local std::vector<std::string> names{"Off", "L3", ""};
                  names.back() = ButtonForB(InTheWindow());
                  return &names;
              }},
             {.id = Id::GyroAim, // draft
              .tip_now =
                  [] {
                      return InTheWindow() ? "Direct Aim puts the reticle where the mouse, the "
                                             "right stick or the gyro moves it."
                                           : nullptr;
                  },
              .options_now = []() -> const std::vector<std::string>* {
                  // Gyro Aim is a C-Stick mod's: the game itself has no gyro.
                  static const std::vector<std::string> kNoMod{"Off", "Direct Aim"};
                  return ModAims(Common::FrameWay::g_now.way.load(std::memory_order_relaxed))
                             ? nullptr
                             : &kNoMod;
              }},
             {.id = Id::TurnSpeed, // draft
              .tip_now =
                  [] {
                      const Way way = Common::FrameWay::g_now.way.load(std::memory_order_relaxed);
                      return way == Way::Window || ModAims(way)
                                 ? nullptr
                                 : "How fast the right stick turns the camera on land.";
                  }},
             {.id = Id::KeepOnScreen, // draft: the turning is a C-Stick mod's
              .tip_now =
                  [] {
                      return ModAims(Common::FrameWay::g_now.way.load(std::memory_order_relaxed))
                                 ? nullptr
                                 : "Point off the Primary Screen and the reticle stays at its "
                                   "edge.";
                  }},
             {.id = Id::FastForwardSpeed, // draft
              .tip_now =
                  [] {
                      // With a gamepad it's its View and Right Trigger there too.
                      return InTheWindow() && !HasGamepad() ? "How fast Fast Forward runs the game."
                                                            : nullptr;
                  }},
             {.id = Id::HideBottomScreen, // draft: it is read when a run begins, a state's too
              .tip = "Shows only the Primary Screen, after Restart or a loaded state."},
             {.id = Id::HudSpacingX,
              .tip = "Lower brings the game's HUD in from the sides, higher spreads it out."},
             {.id = Id::HudSpacingY,
              .tip = "Lower brings the game's HUD in from above and below, higher spreads it out."},
             {.id = Id::TriggerLayout,
              .option_tips = {"The right trigger fires, the left one uses your power, and the "
                              "bumpers pick it; aiming with the left hand swaps the triggers.",
                              "The buttons press what they do on a 3DS; in VR both triggers fire "
                              "too."}},
             {.id = Id::ScreenAsPanel,
              .tip = "Draws the game's picture as a separate panel, which may double on fast head "
                     "turns."},
             {.id = Id::MotionClarity,
              .tip = "Adds a black frame after each picture for a clearer view on head turns; it "
                     "may flicker and needs a 120 Hz display."},
             {.id = Id::MotionClarityNormal,
              .tip = "Adds a black frame after each picture for clearer motion; it may flicker "
                     "and needs a 120 Hz display."},
             {.id = Id::RefreshRate,
              .tip = "Default keeps the headset's own rate, Auto picks one for the game's speed.",
              .off = "Default"}},
        .controls = ControlsPages(),
        .about_page = &AboutPage,
        .row_page = RoomsRowPage(),
    };
}

void Register() {
    FrameXr::Menu::SetAppMenu(Make());
    FrameXr::Menu::SetGraphicsRowsBehindPages(false); // my Graphics section is short
}

} // namespace UprisingVr::Menu

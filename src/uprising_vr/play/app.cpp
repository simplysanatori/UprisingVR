// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <numbers>
#include <string>
#include <utility>
#include "common/frame_flat.h"
#include "common/frame_test_switches.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "common/xr_pacer.h"
#include "frame_xr/input/key_device.h"
#include "frame_xr/input/kiu_dodge.h"
#include "frame_xr/input/kiu_turn.h"
#include "uprising_vr/game_patch.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/ways/way_values.h"
#include "uprising_vr/play/app.h"
#include "uprising_vr/play/code.h"
#include "uprising_vr/play/one_eye.h"
#include "uprising_vr/play/values.h"

namespace UprisingVr::Play {

namespace {

namespace FrameWay = Common::FrameWay;
using FrameWay::Way;
using GamePatch::Run;
using GamePatch::Words;

/// Test aid: values as in ways.ini, "dodge" (vr_kiu_dodge) and "right_eye" (1: the game draws
/// it all the same), divided by commas, each time it changes.
constexpr const char* kSwitch = "AZAHARFRAME_UPRISING_PLAY";

std::atomic<void (*)()> g_before{nullptr};
bool g_test_both_eyes = false; ///< the switch's "right_eye": drawn without 3D all the same

// The emulation thread's.
GamePatch::Switch g_distance{&DistanceCode}, g_pitch{&PitchCode}, g_no_flick{&NoFlickCode},
    g_no_reversal{&NoReversalCode}, g_any_dodge{&AnyDodgeCode}, g_one_eye{&OneEyeCode};
RightEyeAge g_right_eye_age;

void Number(Words& words, uint32_t at, float value) {
    const uint32_t bits = std::bit_cast<uint32_t>(value);
    if (words.Read(at) != bits) {
        words.Write(at, bits, false);
    }
}

/// What is there now, as asked but where the game's code isn't its own.
bool Put(Words& words, const Run& run, GamePatch::Switch& code, bool on, const char* what) {
    const bool there = code.Set(words, run, on);
    if (there != on) {
        static const char* said = nullptr;
        if (std::exchange(said, what) != what) {
            LOG_WARNING(Frontend, "play: no {}, the game's code there isn't its own", what);
        }
    }
    return there;
}

/// The number goes in with its words and stays while they are there.
void Set(Words& words, const Run& run, GamePatch::Switch& code, uint32_t at, float value,
         float game, const char* what) {
    if (value != game) {
        Number(words, at, value);
    }
    Put(words, run, code, value != game, what);
}

void LookAtSwitch() {
    static std::string seen;
    const std::string text = Common::FrameTestSwitches::Value(kSwitch).value_or("");
    if (text == seen) {
        return;
    }
    seen = text;
    Ways::Values values;
    for (std::size_t from = 0; from < text.size();) {
        const std::size_t to = std::min(text.find(',', from), text.size());
        const std::string one = text.substr(from, to - from);
        if (const auto eq = one.find('='); eq != one.npos) {
            values[one.substr(0, eq)] = one.substr(eq + 1);
        }
        from = to + 1;
    }
    if (const auto dodge = values.find("dodge"); dodge != values.end()) {
        Settings::values.vr_kiu_dodge = static_cast<uint32_t>(std::atoi(dodge->second.c_str()));
        values.erase(dodge);
    }
    if (const auto right = values.find("right_eye"); right != values.end()) {
        g_test_both_eyes = right->second == "1";
        values.erase(right);
    }
    LOG_INFO(Frontend, "play: {} values changed by the switch", Ways::Apply(values));
}

void OnVBlank() {
    if (const auto before = g_before.load(std::memory_order_acquire)) {
        before();
    }
    LookAtSwitch();
    const Way way = FrameWay::g_now.way.load(std::memory_order_relaxed);
    const bool ours = way == Way::Window || way == Way::BigScreen;
    const FrameWay::Picture picture = FrameWay::OnView();
    const bool plays = ours && picture.battle && picture.page == FrameWay::kNoPage &&
                       !FrameWay::g_menu_open.load(std::memory_order_relaxed);
    auto& walk = FrameXr::Input::g_key_walk;
    walk.scale.store(ours ? static_cast<float>(g_walk_speed.load()) / 100.0f
                          : FrameXr::Input::kKeyModifierScale,
                     std::memory_order_relaxed);
    // The window's key dodges whatever the gamepad's button is.
    FrameXr::Input::KiuDodge::g_shared.own_key.store(way == Way::Window, std::memory_order_relaxed);
    // In all three ways: with the hook off nothing asks for one.
    const bool dodges =
        way == Way::Window || (way != Way::None && Settings::values.vr_kiu_dodge.GetValue() !=
                                                       FrameXr::Input::KiuDodge::kOff);
    // Never in Angel's Aim; each VBlank, for 3D goes on and off in the middle of a battle.
    const bool has_3d = way == Way::Window      ? Settings::frame_flat_both_eyes.load()
                        : way == Way::BigScreen ? Settings::values.factor_3d.GetValue() != 0
                                                : true;
    const bool one_eye = !g_test_both_eyes && LeavesOut(way, has_3d);
    bool rides = false; // a vehicle has no walk, only a slower drive
    bool right_eye_new = true;
    const uint64_t shown = Common::XrPacer::Get().game_swaps.load(std::memory_order_relaxed);
    GamePatch::WithGame(
        [ours, dodges, one_eye, shown, &rides, &right_eye_new](Words& words, const Run& run) {
            rides = words.Read(FrameXr::Input::KiuTurn::kVehicle) != 0;
            const bool no_flick = ours && !g_flick_to_dash.load();
            Put(words, run, g_no_flick, no_flick, "dash without a flick");
            Put(words, run, g_no_reversal, no_flick, "dodge without a reversal");
            Put(words, run, g_any_dodge, dodges, "dodge after a hit");
            const bool left_out = Put(words, run, g_one_eye, one_eye, "leaving the right eye out");
            right_eye_new = g_right_eye_age.Step(run, left_out, shown);
            const float distance = static_cast<float>(g_camera_distance.load()) / 100.0f;
            const float pitch =
                static_cast<float>(g_look_further.load()) * std::numbers::pi_v<float> / 180.0f;
            Set(words, run, g_distance, kDistanceTimes, ours ? distance : 1.0f, 1.0f,
                "camera distance");
            Set(words, run, g_pitch, kMorePitch, ours ? pitch : 0.0f, 0.0f, "looking further");
        });
    if (g_right_eye_new.exchange(right_eye_new) != right_eye_new) {
        LOG_INFO(Frontend, "play: the right eye's picture is {} at the game's picture {}",
                 right_eye_new ? "new" : "old", shown);
    }
    // Here and not in Ways' step, which comes before this one: a loaded state's first picture has
    // to know it.
    FrameWay::g_now.one_eye.store(LeftForBoth(way, has_3d, right_eye_new),
                                  std::memory_order_relaxed);
    walk.unless_held.store(plays && g_walk_by_default.load() && !Aim::InTheAir() && !rides,
                           std::memory_order_relaxed);
}

void TakeOut(Words& words) {
    g_distance.TakeOut(words);
    g_pitch.TakeOut(words);
    g_no_flick.TakeOut(words);
    g_no_reversal.TakeOut(words);
    g_any_dodge.TakeOut(words);
    g_one_eye.TakeOut(words);
}

} // namespace

void Install() {
    GamePatch::AddBeforeState(&TakeOut);
    g_before.store(FrameWay::g_hooks.vblank.exchange(&OnVBlank));
}

void Uninstall() {
    FrameWay::g_hooks.vblank.store(g_before.exchange(nullptr));
}

} // namespace UprisingVr::Play

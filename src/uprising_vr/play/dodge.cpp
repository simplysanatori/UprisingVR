// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <mutex>
#include "common/frame_way.h"
#include "common/settings.h"
#include "frame_xr/input/kiu_dodge.h"
#include "uprising_vr/play/dodge.h"

namespace UprisingVr::Play {

namespace {

namespace KiuDodge = FrameXr::Input::KiuDodge;

std::mutex g_mutex; // the game's reads and the window's events
KiuDodge::Button g_button;
KiuDodge::Way g_way;

} // namespace

void DodgeLean(float x, float y) {
    std::scoped_lock lock{g_mutex};
    g_way.Update(x, y);
    KiuDodge::g_shared.SetWay(g_way);
}

void DodgeOnPads(Input::FrameDesktopPads::State& pads) {
    if (!Common::FrameWay::OnScreen()) {
        return;
    }
    const bool plays = Common::FrameWay::PlaysOnScreen();
    const auto [x, y] = pads.analogs[Settings::NativeAnalog::CirclePad];
    if (plays) {
        DodgeLean(x, y);
    }
    std::scoped_lock lock{g_mutex};
    if (!plays) {
        g_way = {}; // each battle starts with the left
        KiuDodge::g_shared.SetWay(g_way);
    }
    bool& b = pads.buttons[Settings::NativeButton::B];
    const auto dodge = g_button.Update({.setting = Settings::values.vr_kiu_dodge.GetValue(),
                                        .listens = plays,
                                        .stick_click = pads.stick_click,
                                        .b = b,
                                        .x = x,
                                        .y = y});
    if (dodge.press) {
        KiuDodge::g_shared.Press();
    }
    b = b && !dodge.take_b;
}

void DodgeOnKey() {
    if (Common::FrameWay::PlaysOnScreen()) {
        KiuDodge::g_shared.Press();
    }
}

} // namespace UprisingVr::Play

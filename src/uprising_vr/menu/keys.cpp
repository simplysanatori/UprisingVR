// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "common/frame_way.h"
#include "common/settings.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/input/devices.h"
#include "frame_xr/vis/visuals.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/window/host.h"

namespace UprisingVr::Menu {

namespace {

namespace Devices = FrameXr::Input::Devices;
using Common::FrameWay::Way;

std::optional<FrameXr::Input::GamepadMapping> WindowKeys(const std::string& id) {
    const Way way = Common::FrameWay::g_now.way.load(std::memory_order_relaxed);
    // With no game yet: on the desktop.
    if (way != Way::Window && (way != Way::None || FrameXr::IsStarted())) {
        return std::nullopt;
    }
    if (id == FrameXr::Input::kKeyboardDeviceId) {
        return Aim::DefaultKeys();
    }
    if (id == FrameXr::Input::kMouseDeviceId) {
        return Aim::DefaultMouse();
    }
    return std::nullopt;
}

/// Fire and Power for a gamepad where nobody changed its triggers and bumpers, as Angel's Aim has
/// it. There the gamepad's go through the controllers' own.
std::optional<FrameXr::Input::PadTriggers> Triggers() {
    const Way way = Common::FrameWay::g_now.way.load(std::memory_order_relaxed);
    if (way != Way::Window && way != Way::BigScreen) {
        return std::nullopt;
    }
    return FrameXr::Input::PadTriggers{
        .fire_and_power = Settings::values.vr_kiu_trigger_layout.GetValue() ==
                          FrameXr::Input::KiuTriggers::kFireAndPower,
        .air = Aim::InTheAir()};
}

std::optional<FrameXr::Input::DeviceInfo> Gamepad() {
    for (const auto& device : Devices::List()) {
        if (device.kind == FrameXr::Input::DeviceKind::Gamepad && device.connected) {
            return device;
        }
    }
    return std::nullopt;
}

bool FirstPad(PadNow& pad) {
    const auto device = Gamepad();
    if (device) {
        pad = {device->type, Devices::GetMapping(device->id)};
    }
    return device.has_value();
}

std::string FirstPadId() {
    const auto device = Gamepad();
    return device ? device->id : std::string{};
}

} // namespace

void ShowKeys() {
    Devices::SetOwnDefault(&WindowKeys);
    FrameXr::Input::g_pad_triggers.store(&Triggers);
    SetControlsCalls({
        .bindings = &FrameXr::Vis::CurrentHelpBindings,
        .pad = &FirstPad,
        .pad_id = &FirstPadId,
        .keys = [] { return Devices::GetMapping(FrameXr::Input::kKeyboardDeviceId); },
        .mouse = [] { return Devices::GetMapping(FrameXr::Input::kMouseDeviceId); },
        .keys_first = &Window::KeysFirst,
        .swaps = [] { return !Common::FrameWay::OneScreen(); },
        // The Frame has its controllers in a window too.
        .headset = [] { return !Common::FrameProduct::kPc || FrameXr::IsStarted(); },
    });
}

} // namespace UprisingVr::Menu

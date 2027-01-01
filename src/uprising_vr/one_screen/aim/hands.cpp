// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <cmath>
#include "frame_xr/input/key_names.h"
#include "uprising_vr/one_screen/aim/hands.h"

namespace UprisingVr::Aim {

namespace {

namespace Key = FrameXr::Input::Key;
namespace NB = Settings::NativeButton;
using FrameXr::Input::MouseInput;

/// Settings::NativeButton's 3DS pad bit, or 0.
uint32_t PadBit(std::size_t button) {
    switch (button) {
    case NB::A:
        return 1u << 0;
    case NB::B:
        return 1u << 1;
    case NB::Select:
        return 1u << 2;
    case NB::Start:
        return 1u << 3;
    case NB::Right:
        return 1u << 4;
    case NB::Left:
        return 1u << 5;
    case NB::Up:
        return 1u << 6;
    case NB::Down:
        return 1u << 7;
    case NB::R:
        return 1u << 8;
    case NB::L:
        return 1u << 9;
    case NB::X:
        return 1u << 10;
    case NB::Y:
        return 1u << 11;
    default:
        return 0;
    }
}

uint32_t Bits(const FrameXr::Input::ThreeDsPadState& state) {
    uint32_t bits = 0;
    for (std::size_t b = 0; b < state.buttons.size(); ++b) {
        bits |= state.buttons[b] ? PadBit(b) : 0u;
    }
    return bits;
}

} // namespace

// What the game's buttons do in a battle is from UprisingHack's bindings (MIT; fearkov, Patrick
// Mill): L fires, X changes the view, the D-pad's sides pick a power and its down uses it.
GamepadMapping DefaultKeys() {
    GamepadMapping m = FrameXr::Input::EmptyMapping();
    const auto set = [&m](std::size_t button, int key) {
        m.buttons[button] = static_cast<int8_t>(key);
    };
    constexpr int kTab = 15, kBackspace = 14, kE = 18, kR = 19, kC = 46;
    m.stick_keys = {Key::W, Key::S, Key::A, Key::D, -1, -1, -1, -1};
    m.modifier = Key::LeftShift;
    set(NB::L, Key::Space);
    set(NB::R, Key::F);
    set(NB::A, Key::Enter);
    set(NB::B, kBackspace);
    set(NB::X, Key::V);
    set(NB::Y, kC);
    set(NB::Left, Key::Q);
    set(NB::Down, kE);
    set(NB::Right, kR);
    set(NB::Up, Key::T);
    set(NB::Select, kTab);
    set(NB::Start, Key::P);
    return m;
}

GamepadMapping DefaultMouse() {
    GamepadMapping m = FrameXr::Input::EmptyMapping();
    const auto set = [&m](std::size_t button, MouseInput input) {
        m.buttons[button] = static_cast<int8_t>(input);
    };
    set(NB::L, MouseInput::LeftClick);
    set(NB::Down, MouseInput::MiddleClick);
    set(NB::X, MouseInput::RightClick);
    set(NB::Left, MouseInput::WheelUp);
    set(NB::Right, MouseInput::WheelDown);
    return m;
}

GamepadMapping KeysFrom(const GamepadMapping& saved) {
    return saved == FrameXr::Input::DefaultKeyboardMapping() ? DefaultKeys() : saved;
}

GamepadMapping MouseFrom(const GamepadMapping& saved) {
    return saved == FrameXr::Input::DefaultMouseMapping() ? DefaultMouse() : saved;
}

int DodgeKey(const GamepadMapping& key_map) {
    constexpr int kLeftCtrl = 29;
    return key_map.enabled && !Uses(key_map, kLeftCtrl) ? kLeftCtrl : 0;
}

bool Uses(const GamepadMapping& key_map, int key) {
    if (key <= 0 || key >= FrameXr::Input::kNumKeys || !key_map.enabled) {
        return false;
    }
    if (key == Key::Esc || key == key_map.modifier) {
        return true;
    }
    for (const int8_t k : key_map.buttons) {
        if (k == key) {
            return true;
        }
    }
    for (const int8_t k : key_map.StickKeys(0)) {
        if (k == key) {
            return true;
        }
    }
    return false;
}

Pressed Press(const KeysHeld& keys, const GamepadMapping& key_map, const MouseHeld& mouse,
              const GamepadMapping& mouse_map, bool battle, List list) {
    Pressed out;
    if (key_map.enabled) {
        const auto state = FrameXr::Input::ApplyKeyboardMapping(keys, key_map);
        out.buttons = Bits(state);
        const auto circle = state.analogs[Settings::NativeAnalog::CirclePad];
        out.circle = {circle.x, circle.y};
        bool esc_given = false;
        for (const int8_t k : key_map.buttons) {
            esc_given |= k == Key::Esc;
        }
        if (keys[Key::Esc] && !esc_given) {
            out.buttons |= PadBit(battle ? NB::Start : NB::B);
        }
    }
    MouseHeld buttons = mouse;
    if (list != List::None) {
        auto& up = buttons[static_cast<std::size_t>(MouseInput::WheelUp)];
        auto& down = buttons[static_cast<std::size_t>(MouseInput::WheelDown)];
        const bool across = list == List::Across;
        out.buttons |= up ? PadBit(across ? NB::Left : NB::Up) : 0u;
        out.buttons |= down ? PadBit(across ? NB::Right : NB::Down) : 0u;
        up = down = false;
    }
    if (mouse_map.enabled) {
        out.buttons |= Bits(FrameXr::Input::ApplyMouseMapping(buttons, mouse_map));
    }
    return out;
}

bool Capture::Update(const Now& now) {
    if (!now.battle) {
        free_ = false;
    } else if (paused_ && !now.paused) {
        free_ = false; // the pause is over
    }
    paused_ = now.battle && now.paused;
    on_ = now.window && now.focus && now.battle && now.running && !now.paused && !free_;
    return on_;
}

void Capture::LetGo() {
    free_ = true;
    on_ = false;
}

LookMouse::Moved LookMouse::Move(Vec2 at, Vec2 middle, Vec2 size) {
    const auto off = [&](Vec2 from) { return std::hypot(at.x - from.x, at.y - from.y); };
    // The first event nearer to the middle than to where the pointer was is after the warp.
    if (warped_ && off(middle) < off(last_)) {
        last_ = middle;
        warped_ = false;
    }
    Moved out;
    out.by = {at.x - last_.x, at.y - last_.y};
    last_ = at;
    if (std::fabs(at.x - middle.x) > size.x / 4.0f || std::fabs(at.y - middle.y) > size.y / 4.0f) {
        out.warp = !warped_;
        warped_ = true;
    } else {
        warped_ = false;
    }
    return out;
}

} // namespace UprisingVr::Aim

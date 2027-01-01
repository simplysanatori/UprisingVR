// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <cmath>
#include "core/3ds.h"
#include "uprising_vr/one_screen/hud/power_tap.h"

namespace UprisingVr::Hud {

Touch PowerTap::Update(const Touch& touch, bool on_power) {
    const Touch lifted{at_.x, at_.y, false};
    const auto next = [this](Do what) {
        now_ = what;
        held_ = 0;
    };
    ++held_;
    switch (now_) {
    case Do::Nothing:
        if (!touch.pressed) {
            taken_ = false;
            return touch;
        }
        if (taken_ || !on_power) {
            taken_ = true;
            return touch;
        }
        taken_ = true;
        up_ = false;
        at_ = touch;
        next(Do::Down);
        return at_;
    case Do::Down:
        if (touch.pressed && !up_) {
            if (std::hypot((touch.x - at_.x) * Core::kScreenBottomWidth,
                           (touch.y - at_.y) * Core::kScreenBottomHeight) > kDrag) {
                next(Do::Drag);
                return touch;
            }
            return at_;
        }
        up_ = true;
        if (held_ < kTap) { // the game has seen it by then
            return at_;
        }
        next(held_ > kLong ? Do::Rest : Do::Over);
        return lifted;
    case Do::Drag:
        if (!touch.pressed) {
            next(Do::Nothing);
        }
        return touch;
    case Do::Rest:
        if (held_ < kRest) {
            return lifted;
        }
        next(Do::Tap);
        return at_;
    case Do::Tap:
        if (held_ < kTap) {
            return at_;
        }
        next(Do::Over);
        return lifted;
    case Do::Over:
        if (held_ >= kRest) {
            next(Do::Nothing);
            taken_ = false;
        }
        return lifted;
    }
    return touch;
}

} // namespace UprisingVr::Hud

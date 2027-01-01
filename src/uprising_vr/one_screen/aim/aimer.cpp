// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include "uprising_vr/one_screen/aim/aimer.h"

namespace UprisingVr::Aim {

namespace {

constexpr float kCalibrationS = 1.0f, kStillS = 0.8f;
constexpr float kMoved = 5.0f; // degrees a second: more than a hand's tremble
constexpr float kStillSpread = 1.5f, kRestMost = 6.0f; // degrees a second

Vec2 Inside(Vec2 v) {
    return {std::clamp(v.x, 0.0f, 1.0f), std::clamp(v.y, 0.0f, 1.0f)};
}

/// How deep in the edge, -1 to 1.
float EdgeDepth(float at, float edge) {
    if (!(edge > 0.0f)) {
        return 0.0f;
    }
    const float past = std::max(edge - at, at - (1.0f - edge)) / edge;
    return std::copysign(std::clamp(past, 0.0f, 1.0f), at - 0.5f);
}

} // namespace

Vec2 StickCurve(Vec2 hub, float dead_zone) {
    const float length = std::hypot(hub.x, hub.y);
    if (!(length > 0.0f) || !std::isfinite(length)) {
        return {};
    }
    const float lean = kHubDeadZone + (1.0f - kHubDeadZone) * std::min(length, 1.0f);
    const float past = std::max(0.0f, (lean - dead_zone) / (1.0f - dead_zone));
    const float scale = past * past / length;
    return {hub.x * scale, -hub.y * scale};
}

GyroRest::Reading GyroRest::Update(const Reading& reading, float dt) {
    const auto all = [&](auto&& test) { return test(0) && test(1) && test(2); };
    const auto start = [&] {
        first_ = sum_ = reading;
        seconds_ = 0.0f;
        count_ = 1;
    };
    const auto settle = [&] {
        for (std::size_t i = 0; i < 3; ++i) {
            rest_[i] = sum_[i] / static_cast<float>(count_);
        }
        count_ = 0;
        calibrating_ = false;
    };
    const auto add = [&] {
        for (std::size_t i = 0; i < 3; ++i) {
            sum_[i] += reading[i];
        }
        ++count_;
        seconds_ += dt;
    };
    if (!all([&](std::size_t i) { return std::isfinite(reading[i]); })) {
        return {};
    }
    if (calibrating_) {
        if (count_ == 0) {
            start();
        } else {
            add();
        }
        if (seconds_ >= kCalibrationS) {
            settle();
        }
        return {};
    }
    const bool resting = all([&](std::size_t i) { return std::fabs(reading[i]) <= kRestMost; });
    const bool near = count_ != 0 && all([&](std::size_t i) {
                          return std::fabs(reading[i] - first_[i]) <= kStillSpread;
                      });
    if (!resting) {
        count_ = 0;
    } else if (!near) {
        start();
    } else {
        add();
        if (seconds_ >= kStillS) {
            settle();
        }
    }
    return {reading[0] - rest_[0], reading[1] - rest_[1], reading[2] - rest_[2]};
}

void GyroRest::Calibrate() {
    calibrating_ = true;
    count_ = 0;
    seconds_ = 0.0f;
}

Out Aimer::Update(const Step& step, const Values& values) {
    if (step.where == Where::Nowhere) {
        Reset();
        return {};
    }
    if (step.where != where_) {
        where_ = step.where;
        at_ = Inside(step.reticle);
        past_ = 0.0f;
    }
    const bool land = step.where == Where::Land;
    const float dt = std::clamp(step.dt, 0.0f, 0.1f);
    const auto flip = [](int inverted, float v) { return inverted != 0 ? -v : v; };

    // The stick and the gyro, degrees in this step.
    const Vec2 stick = StickCurve(step.stick, values.stick_dead_zone);
    const float full = land ? kStickLand * values.stick_land : kStickAir * values.stick_air;
    const bool gyro_on = values.gyro == 1 || (values.gyro == 2 && step.gyro_held);
    const float gyro = !gyro_on ? 0.0f : land ? values.gyro_land : values.gyro_air;
    Vec2 turn{(flip(values.stick_invert_x, stick.x) * full +
               flip(values.gyro_invert_x, step.gyro.x) * gyro) *
                  dt,
              (flip(values.stick_invert_y, stick.y) * full +
               flip(values.gyro_invert_y, step.gyro.y) * gyro) *
                  dt};
    if (step.pointer) {
        at_ = Inside(*step.pointer);
    }
    // The reticle's pixels a degree, 200 from the picture's middle to its side.
    const float pixels = 200.0f / step.half_width * std::numbers::pi_v<float> / 180.0f;
    if (!land) {
        at_ = Inside({at_.x + turn.x * pixels / std::max(step.wide, 0.5f) / 400.0f,
                      at_.y + turn.y * pixels / 240.0f});
        return {.aims = true, .at = at_};
    }
    turn.y *= kLandPitch;
    if (step.free_reticle && values.land_mouse != 0) {
        turn.x += EdgeDepth(at_.x, step.edge) * step.edge_speed * kEdgeTurn * dt;
        turn.y += EdgeDepth(at_.y, step.edge) * step.edge_speed_up * kEdgeTurn * dt;
        return {.aims = true, .at = at_, .turn = turn};
    }
    const float look = kDegreesPerCount * values.mouse_land;
    turn.x += flip(values.mouse_invert_x, step.look.x) * look;
    turn.y += flip(values.mouse_invert_y, step.look.y) * look;
    if (step.to_middle || std::hypot(turn.x, turn.y) > kMoved * dt) {
        at_ = {0.5f, kLandMiddleY};
        const float most = 90.0f / pixels; // the picture's edge is 104 away, or more
        past_ = std::clamp(past_ + step.refused, -most, most);
        if (past_ != 0.0f) {
            const float was = past_;
            past_ = std::clamp(past_ + turn.y, -most, most);
            turn.y = 0.0f;
            if ((past_ < 0.0f) != (was < 0.0f)) { // through the middle: the rest is the camera's
                turn.y = std::exchange(past_, 0.0f);
            }
            at_.y += past_ * pixels / 240.0f;
        }
    }
    return {.aims = true, .at = at_, .turn = turn};
}

} // namespace UprisingVr::Aim

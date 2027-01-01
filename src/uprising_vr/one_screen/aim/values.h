// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How the mouse, a gamepad's stick and its gyro aim: what the player sets, in aim.ini beside
// ways.ini. Pure (tests/aim.cpp). The rows the menu needs are Rows().

#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace UprisingVr::Aim {

struct Values {
    /// On land the mouse: 0 looks around with the reticle in the middle, 1 moves the reticle and
    /// the camera turns at the picture's edges.
    int land_mouse = 0;
    /// The mouse in the air has no speed: the reticle is where it points.
    float mouse_land = 1.0f;
    float stick_air = 1.0f, stick_land = 1.0f;
    float gyro_air = 1.0f, gyro_land = 1.0f;
    float stick_dead_zone = 0.15f; ///< of the stick's way
    int gyro = 1;                  ///< 0 off, 1 on, 2 while its button is held
    int gyro_button = 0;           ///< of kGyroButtons
    int screen_stick = 0; ///< on the big screen the right stick and the gyro aim, not the beam
    int mouse_invert_x = 0, stick_invert_x = 0, gyro_invert_x = 0;
    int mouse_invert_y = 0, stick_invert_y = 0, gyro_invert_y = 0;
    bool operator==(const Values&) const = default;
};

/// What can be held for the gyro, on the gamepad: SDL_GameControllerButton, the triggers after
/// them.
struct GyroButton {
    int input;
    const char* name;
};
inline constexpr int kLeftTrigger = 21, kRightTrigger = 22;
inline constexpr std::array<GyroButton, 11> kGyroButtons{{{7, "Left Stick Click"},
                                                          {8, "Right Stick Click"},
                                                          {9, "Left Bumper"},
                                                          {10, "Right Bumper"},
                                                          {kLeftTrigger, "Left Trigger"},
                                                          {kRightTrigger, "Right Trigger"},
                                                          {16, "Paddle 1"},
                                                          {17, "Paddle 2"},
                                                          {18, "Paddle 3"},
                                                          {19, "Paddle 4"},
                                                          {20, "Touchpad"}}};

struct Row {
    const char* key;
    int Values::* whole; ///< one of the two
    float Values::* number;
    float min, max;
};
std::span<const Row> Rows();

/// Each "key=value", divided by line ends or commas, into `values`; what is out of range is put at
/// the range's end, what isn't known is left out.
void Read(std::string_view text, Values& values);
std::string Write(const Values& values);

} // namespace UprisingVr::Aim

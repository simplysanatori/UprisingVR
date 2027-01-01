// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Aiming without a headset in the running app, and without a beam on the big screen: the reticle by
// the mouse, a gamepad's stick and its gyro (aimer.h), the keyboard and the mouse's buttons in the
// window (hands.h). Two halves: app.cpp at the game's VBlanks, window.cpp on Qt's thread.

#pragma once

#include "uprising_vr/one_screen/aim/values.h"

namespace UprisingVr::Aim {

void Install();   ///< before the frontend starts, after Ways::Install
void Uninstall(); ///< after it ended, before Ways::Uninstall

/// Any thread. The menu's rows are Rows(); Set keeps them in aim.ini.
Values Get();
void Set(const Values& values);

/// Any thread: the mouse aims now, so its clicks are the game's buttons and never a touch.
bool MouseAims();
/// Any thread: in this game it's the app that aims, not the game's own stylus. / A C-Stick mod
/// does.
bool AppAims();
bool ModAims();
/// Emulation thread, each time the game reads its touch screen: the big screen's battle is aimed
/// without a beam and nothing touches, so the stylus rests in the middle as it does while the
/// mouse aims (hands.h Pressed::stylus).
void HoldStylus(float& x, float& y, bool& pressed);
/// Any thread: an air battle is on.
bool InTheAir();

/// The gyro's rest, from the next second with the controller lying still.
void CalibrateGyro();
bool CalibratingGyro();

} // namespace UprisingVr::Aim

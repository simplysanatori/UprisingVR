// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A dash (land battles) or a dodge (air battles) without a flick of the Circle Pad, where no VR
// controller asks for it (frame_xr/input/input_bridge.cpp has those): the window's key and the
// gamepads of a start without OpenXR. The game does it, frame_xr/input/kiu_dodge.h.
//
// UprisingHack (MIT; fearkov, Patrick Mill) has it on Left Ctrl too.

#pragma once

#include "core/frontend/frame_desktop_pads.h"

namespace UprisingVr::Play {

/// The gamepads' filter, each time they are read: Dodge's button (vr_kiu_dodge).
void DodgeOnPads(Input::FrameDesktopPads::State& pads);
/// The key went down.
void DodgeOnKey();
/// The Circle Pad by the keys, right and up: an air dodge with no lean goes the way he last moved.
void DodgeLean(float x, float y);

} // namespace UprisingVr::Play

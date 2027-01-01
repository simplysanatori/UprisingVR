// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

namespace UprisingVr {

class StartFlow;

/// The next LaunchQtFrontend (without a game) shows `flow` over its whole window, in VR on the
/// panel the window is on, with the beam as the mouse. The window closes when the flow is through.
/// It looks like the menu's dialogs. A gamepad moves through it as through every window
/// (citra_qt/frame_pad_nav.h). The texts and steps are start_flow.cpp's.
void ShowStartPage(StartFlow& flow);

} // namespace UprisingVr

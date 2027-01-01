// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A webcam for the console's cameras on Linux, straight from the kernel (Video4Linux). The package
// has no Qt Multimedia backend there: Qt's need FFmpeg's or GStreamer's libraries, which a SteamOS
// update moves. On Windows Qt's own uses the system's.

#pragma once

#include <string>
#include <vector>

namespace UprisingVr::Display {

/// What the cameras' setting calls it.
#ifdef __linux__
constexpr const char* kWebcam = "v4l2";
#else
constexpr const char* kWebcam = "qt"; // citra_qt.cpp registers it
#endif

void RegisterWebcam();
void WebcamChosen(); ///< GUI thread: the player picked it

/// The names of those there are, looked at again after a second. None is opened for it. Any thread;
/// a list stays as it is and is never freed.
const std::vector<std::string>& Webcams();
/// GUI thread: another one of them is picked (values.h SetWebcam). `reopen`: the game's cameras.
void WebcamPicked(void (*reopen)());

} // namespace UprisingVr::Display

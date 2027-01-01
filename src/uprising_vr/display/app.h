// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Flat's window in the running app: what values.h has put into the places the shared code asks
// (core/frontend/window_view.h, common/frame_flat.h), and its rows' calls.

#pragma once

#include "common/frame_way.h"

namespace UprisingVr::Display {

void Install(); ///< before the frontend starts

/// Each VBlank and after a row changed, with the way that is now. True: the window needs a new
/// layout.
bool Follow(Common::FrameWay::Way way);

/// AZAHARFRAME_UPRISING_FLAT="flat_3d=1 flat_turns=1 ...": those rows of way_values.cpp, each time
/// it changes. GUI thread.
void TestAid();

} // namespace UprisingVr::Display

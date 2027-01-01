// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "common/frame_way.h"
#include "core/state_mods.h"
#include "frame_xr/frame_xr.h"
#include "uprising_vr/window/state_mods.h"

namespace UprisingVr::Window {

void InstallStateMods() {
    Core::StateMods::g_on = true;
}

void StateModsTick() {
    static LeftOutNote note;
    if (note.Tick(Common::FrameWay::LoadsSeen(), Core::StateMods::LeftOut())) {
        FrameXr::ShowToastText("Restart to Use Your Mods", FrameXr::ToastTime::Long); // draft
    }
}

} // namespace UprisingVr::Window

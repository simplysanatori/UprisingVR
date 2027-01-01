// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "frame_xr/frame_xr.h"
#include "uprising_vr/shaders/gently.h"

namespace UprisingVr::Shaders {

HeadsetWatch::HeadsetWatch() : seen{std::make_shared<Seen>()} {
    seen->running = FrameXr::VrShowing();
    frames = FrameXr::AddFrameCallback(
        [seen = seen](const FrameXr::FrameInfo&) { seen->Frame(Clock::now()); });
    states = FrameXr::AddStateCallback([seen = seen](XrSessionState state) {
        seen->Runs(state == XR_SESSION_STATE_SYNCHRONIZED || state == XR_SESSION_STATE_VISIBLE ||
                   state == XR_SESSION_STATE_FOCUSED);
        // Not when the player changed to the window.
        if ((state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) &&
            FrameXr::WantsVr()) {
            seen->gone = true;
        }
    });
}

HeadsetWatch::~HeadsetWatch() {
    FrameXr::RemoveFrameCallback(frames);
    FrameXr::RemoveStateCallback(states);
}

} // namespace UprisingVr::Shaders

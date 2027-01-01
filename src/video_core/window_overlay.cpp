// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <utility>
#include "video_core/window_overlay.h"

namespace VideoCore {

namespace {
std::atomic<WindowOverlay*> g_overlay{nullptr};
} // namespace

void WindowOverlay::Show(std::shared_ptr<const OverlayFrame> frame) {
    std::scoped_lock lock{mutex};
    if (!frame && !current) {
        return;
    }
    active = frame != nullptr;
    current = std::move(frame);
    if (waker) {
        waker();
    }
}

std::shared_ptr<const OverlayFrame> WindowOverlay::Get() const {
    std::scoped_lock lock{mutex};
    return current;
}

void WindowOverlay::SetWaker(std::function<void()> wake) {
    std::scoped_lock lock{mutex};
    waker = std::move(wake);
}

WindowOverlay* GetWindowOverlay() {
    return g_overlay;
}

void SetWindowOverlay(WindowOverlay* overlay) {
    g_overlay = overlay;
}

} // namespace VideoCore

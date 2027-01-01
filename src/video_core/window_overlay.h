// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Pictures a program shows over the game's in the main window (its menu over the paused game).
// Plain colours and premultiplied RGBA pictures in window pixels (`view`: or in the picture's). The
// renderer's present thread draws them after the game's frame, and again by itself while the game
// is paused and makes no frames. Azahar VR sets no overlay, and then nothing here runs.

#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>
#include "common/common_types.h"
#include "core/frontend/window_view.h"

namespace VideoCore {

struct OverlayPicture {
    u32 width = 0, height = 0;
    std::vector<u32> pixels; ///< premultiplied RGBA8, rows top down
};

/// Window pixels from the top left.
struct OverlayBox {
    s32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool operator==(const OverlayBox&) const = default;
};

/// What shows, from the back to the front: the colours, then the pictures.
struct OverlayFrame {
    static constexpr std::size_t kImages = 3;

    struct Fill {
        OverlayBox box;
        std::array<float, 4> colour{}; ///< premultiplied
    };
    struct Image {
        OverlayBox box;
        std::shared_ptr<const OverlayPicture> picture; ///< null: none
    };
    u32 width = 0, height = 0; ///< the window's, in pixels
    /// How the boxes, which are in the picture's pixels, lie in the window: over the game's.
    Layout::WindowView view{};
    std::vector<Fill> fills;
    std::array<Image, kImages> images;
};

class WindowOverlay {
public:
    /// Any thread. Null: nothing shows, and nothing is drawn.
    void Show(std::shared_ptr<const OverlayFrame> frame);
    std::shared_ptr<const OverlayFrame> Get() const;
    bool Active() const {
        return active.load(std::memory_order_relaxed);
    }
    /// The renderer's: called by Show, under the overlay's lock.
    void SetWaker(std::function<void()> wake);

private:
    mutable std::mutex mutex;
    std::shared_ptr<const OverlayFrame> current;
    std::function<void()> waker;
    std::atomic<bool> active{false};
};

/// The program's overlay for the main window, set before the first game starts. Null: none.
WindowOverlay* GetWindowOverlay();
void SetWindowOverlay(WindowOverlay* overlay);

} // namespace VideoCore

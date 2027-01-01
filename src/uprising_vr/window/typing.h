// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game's keyboard in the window: the headset's (frame_xr/swkbd.h, frame_xr/menu/swkbd_view.h)
// over the paused game, for a real keyboard, the mouse and a gamepad. Drawn on a thread of its own.

#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include "frame_xr/menu/focus.h"
#include "frame_xr/menu/swkbd_model.h"
#include "video_core/window_overlay.h"

class QKeyEvent;

namespace UprisingVr::Window {

class Typing {
public:
    Typing();
    ~Typing();

    /// The request that waits, if there's one. `focus`: a gamepad or the keys were used last.
    void Open(bool focus);
    bool Shows() const {
        return model_.has_value();
    }
    /// The headset has it now, or the program stops.
    void Leave();

    struct Input {
        std::optional<FrameXr::Menu::Focus::Point> pointer; ///< dp on the panel, the mouse's
        bool pressed = false, held = false;                 ///< the left button, or A
        bool back = false;                                  ///< B held
        FrameXr::Menu::Focus::Dir move = FrameXr::Menu::Focus::Dir::None;
    };
    /// Each tick. False: it's answered or gone.
    bool Step(int64_t now_ns, const Input& in);
    void Key(const QKeyEvent* event);

    /// A new drawing when something changed or `px_per_dp` did; null: none.
    std::shared_ptr<const VideoCore::OverlayPicture> Take(float px_per_dp);

    bool FocusShows() const {
        return focus_.shown();
    }
    void HideFocus() {
        focus_.Hide();
    }

private:
    struct Job {
        FrameXr::Swkbd::Model model;
        int hover, pressed;
        float px_per_dp;
    };

    FrameXr::Menu::MenuLayout Keys() const;
    void Answer(const FrameXr::Swkbd::Result& result);
    void Work();

    std::optional<FrameXr::Swkbd::Model> model_;
    uint64_t request_ = 0;
    FrameXr::Menu::Focus::PageFocus focus_;
    int hover_ = -1, pressed_ = -1;
    bool held_ = false, back_ = false;
    int64_t repeat_at_ns_ = 0;

    uint64_t drawn_revision_ = 0;
    int drawn_hover_ = -1, drawn_pressed_ = -1;
    float drawn_scale_ = 0.0f;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Job> job_;
    std::shared_ptr<const VideoCore::OverlayPicture> done_;
    uint64_t opened_ = 0; ///< a drawing of the last one is late then
    bool quit_ = false;
    std::thread worker_; ///< from the first Open on
};

} // namespace UprisingVr::Window

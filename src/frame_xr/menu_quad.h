// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: the in-game menu (menu_panel.h) in VR, on a quad in front of the paused game, on the
// XR thread: casts the controller rays at the quad (the menu's pointer, the trigger its button),
// uploads the menu's drawings without waiting (vis/async_overlay.h) and submits the quad.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "frame_xr/menu_panel.h"
#include "frame_xr/vis/async_overlay.h"

namespace FrameXr {

class Runtime;

class MenuQuad : public MenuPanel {
public:
    ~MenuQuad();

    /// After a session exists: the swapchain, the drawing thread.
    void Create(Runtime& rt);
    /// Before the session is destroyed.
    void DestroyXr();

    /// XR thread: the menu opens here, this wide (metres); `stats` as MenuPanel::Open's.
    void Open(const XrPosef& pose, float width_m,
              std::vector<std::vector<std::pair<std::string, std::string>>> stats);
    /// XR thread: back from Azahar's window, on the tab it was on.
    void Resume();

    /// XR thread, each frame the menu shows: input, a redraw when anything changed, the quad.
    /// `cursor` gets the pointer dot's pose while a beam is on the menu.
    void Frame(const FrameInfo& info, const Input::InputFrame& in, bool have_input, Host& host,
               std::vector<Quad>& layers, std::optional<XrPosef>& cursor);

    XrPosef Pose() const {
        return pose;
    }
    /// XR thread: AzaharVR menugrab: moved by a grip (VrUi::MoveMenuByGrip).
    void Move(const XrPosef& at) {
        pose = at;
    }
    float Width() const {
        return width_m;
    }
    float Height() const {
        return width_m * Menu::kPanelH / Menu::kPanelW;
    }
    /// AzaharFrame kbd: the game's keyboard (swkbd_panel.h) draws on this swapchain while the
    /// menu is closed; Forget then makes the menu draw itself again before it next shows.
    Vis::AsyncOverlay& Chain() {
        return chain;
    }
    void Forget() {
        MenuPanel::Forget();
        stale = true;
        stale_uploaded = false;
    }

private:
    Vis::AsyncOverlay chain;
    XrPosef pose{{0, 0, 0, 1}, {0, 0, -1}};
    float width_m = 1.0f;
    std::array<bool, 2> trigger_down{};
    int active_hand = 1;
    int press_hand = -1; ///< the hand that holds a press (-1: none)
    bool stale = false, stale_uploaded = false; ///< AzaharFrame kbd: Forget
};

} // namespace FrameXr

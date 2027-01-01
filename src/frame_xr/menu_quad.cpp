// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "common/logging/log.h"
#include "frame_xr/input/geometry.h"
#include "frame_xr/menu_quad.h"
#include "frame_xr/session.h"

namespace FrameXr {

namespace {

// 1.75 pixels a dp: 1470 x 980, under the 1000 rows past which SteamVR's foveated rendering
// starts to soften a quad on the Frame.
constexpr float kPxPerDp = 1.75f;
constexpr int kTexW = static_cast<int>(Menu::kPanelW * kPxPerDp + 0.5f);
constexpr int kTexH = static_cast<int>(Menu::kPanelH * kPxPerDp + 0.5f);
constexpr float kPress = 0.55f, kLetGo = 0.40f; ///< trigger hysteresis

Input::Posef ToInput(const XrPosef& p) {
    return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w},
            {p.position.x, p.position.y, p.position.z}};
}

XrPosef ToXr(const Input::Posef& p) {
    return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w},
            {p.position.x, p.position.y, p.position.z}};
}

} // namespace

MenuQuad::~MenuQuad() {
    DestroyXr();
}

void MenuQuad::Create(Runtime& rt) {
    chain.Create(rt.session, rt.vulkan->Device(), rt.vulkan->PhysicalDevice(),
                 rt.vulkan->QueueFamily(), rt.queue_lock, rt.swapchain_format, kTexW, kTexH);
    Start(kPxPerDp);
    LOG_INFO(Frontend, "xr: in-game menu: {}x{} swapchain", kTexW, kTexH);
}

void MenuQuad::DestroyXr() {
    Stop();
    chain.Destroy();
}

void MenuQuad::Open(const XrPosef& at, float width,
                    std::vector<std::vector<std::pair<std::string, std::string>>> rows) {
    pose = at;
    width_m = width;
    MenuPanel::Open(std::move(rows));
    trigger_down = {true, true}; // as Resume
}

void MenuQuad::Resume() {
    MenuPanel::Resume();
    // Triggers held from opening click nothing until let go.
    trigger_down = {true, true};
}

void MenuQuad::Frame(const FrameInfo& info, const Input::InputFrame& in, bool have_input,
                     Host& host, std::vector<Quad>& layers, std::optional<XrPosef>& cursor) {
    if (!IsOpen()) {
        return;
    }
    chain.Poll();

    // ---- The beams ----
    if (!Pressing()) {
        press_hand = -1;
    }
    const Input::PanelQuad quad{ToInput(pose), width_m, Height(), true};
    std::array<Input::QuadHit, 2> hit{};
    std::array<bool, 2> edge{};
    for (int h = 0; h < Input::kNumHands; h++) {
        const auto& hand = in.hand[static_cast<std::size_t>(h)];
        const bool down = have_input && hand.trigger > (trigger_down[h] ? kLetGo : kPress);
        edge[h] = down && !trigger_down[h];
        trigger_down[h] = down;
        if (have_input && hand.active) {
            hit[h] = Input::IntersectQuad(Input::RayFromPose(hand.aim), quad);
        }
        if (edge[h] && hit[h].in_bounds) {
            active_hand = h;
        }
    }
    int p = -1;
    if (press_hand >= 0) {
        p = press_hand;
    } else if (hit[active_hand].in_bounds) {
        p = active_hand;
    } else if (hit[1 - active_hand].in_bounds) {
        p = 1 - active_hand;
    }
    Pointer pointer;
    if (p >= 0) {
        pointer.here = true;
        pointer.press = edge[p];
        pointer.held = trigger_down[p];
        if (hit[p].on_plane) {
            pointer.on_plane = true;
            pointer.x = hit[p].u * Menu::kPanelW;
            pointer.y = hit[p].v * Menu::kPanelH;
            if (hit[p].in_bounds) {
                pointer.on_panel = true;
                Input::Posef dot = ToInput(pose);
                dot.position = hit[p].point_world;
                cursor = ToXr(dot);
            }
        }
    } else {
        pointer.press_beside = edge[0] || edge[1];
    }

    MenuPanel::Frame(info.display_time, pointer, in, have_input, host);
    if (Pressing()) {
        press_hand = p;
    }

    // ---- A redraw when anything changed; the newest drawing to the swapchain ----
    if (chain.Valid()) {
        Redraw();
        if (Take([this](const uint32_t* px) {
                chain.Upload(reinterpret_cast<const uint8_t*>(px));
            })) {
            stale_uploaded = true; // AzaharFrame kbd
        }
    }
    if (stale && stale_uploaded && !chain.Busy()) {
        stale = false; // AzaharFrame kbd: the keyboard's pixels are gone
    }
    if (chain.HasImage() && info.should_render && !stale) {
        Quad q;
        q.swapchain = chain.Handle();
        q.image_rect = {{0, 0}, {kTexW, kTexH}};
        q.pose = pose;
        q.size = {width_m, Height()};
        q.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        layers.push_back(q);
    }
}

} // namespace FrameXr

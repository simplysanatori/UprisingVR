// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>
#include <utility>
#include "common/frame_flat.h"
#include "common/frame_test_switches.h"
#include "common/settings.h"
#include "core/frontend/framebuffer_layout.h"
#include "frame_xr/kiu_scene.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/hud/app.h"
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/one_screen/hud/dim.h"
#include "uprising_vr/one_screen/hud/pointer_moved.h"
#include "uprising_vr/one_screen/hud/power_tap.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/menus/app.h"
#include "uprising_vr/one_screen/shape/hud_place.h"
#include "video_core/kiu_hud.h"
#include "video_core/kiu_menu.h"
#include "video_core/redrawn_targets.h"

namespace UprisingVr::Hud {

namespace {

namespace FrameWay = Common::FrameWay;
namespace One = VideoCore::KiuOneScreen;

/// Pictures shown after the last with something along the foot: the game draws every other one.
constexpr int kFootHold = 60;
/// Test aid: 1, Both Screens; 0, one; whatever the player's choice is.
constexpr const char* kSwitchBoth = "AZAHARFRAME_UPRISING_BOTH";

Dim g_dim; ///< the emulation thread's
std::mutex g_mutex;
Plan g_last;
/// On a power of the list or a tab of the arena now, 0 to 1 of the bottom screen. Not on the
/// special attack: the game takes that as the finger comes down (0xA12EE0 in the European game), a
/// second tap is another.
std::optional<std::pair<float, float>> g_pointed;
std::atomic<bool> g_tapping{false};
/// The practice arena's Players and the arrow out of the Practice Range and Try It! have no button
/// in the game: Select is a tap on them (emulation thread).
TabButton g_select;
std::atomic<bool> g_select_busy{false};
constexpr std::pair<float, float> kPlayersTab{82.0f, 13.0f}, kArrow{24.5f, 20.5f};
std::pair<float, float> g_select_at = kPlayersTab;

// Emulation thread, at each picture shown.
Plan PlanNow(const In& in) {
    static int foot = 0;
    foot = Shape::g_foot.exchange(false, std::memory_order_relaxed) ? kFootHold
                                                                    : std::max(foot - 1, 0);
    const auto& v = Settings::values;
    const auto share = [](auto percent) { return static_cast<float>(percent) / 100.0f; };
    Plan plan =
        PlanFor(in, {.size = share(v.vr_kiu_hud_size.GetValue()),
                     .opacity = share(v.vr_kiu_hud_opacity.GetValue()),
                     .portraits = v.vr_kiu_talk_portraits.GetValue()
                                      ? share(v.vr_kiu_talk_portraits_opacity.GetValue())
                                      : 0.0f,
                     .portrait_size = share(g_portrait_size.load(std::memory_order_relaxed)),
                     .powers = static_cast<PowerMenu>(g_power_menu.load(std::memory_order_relaxed)),
                     .across = share(g_power_across.load(std::memory_order_relaxed)),
                     .height = share(g_power_height.load(std::memory_order_relaxed)),
                     .powers_opacity = share(g_power_opacity.load(std::memory_order_relaxed)),
                     .special = !Hidden(Own::SpecialAttack),
                     .match = !Hidden(Own::Match),
                     .foot = foot != 0,
                     .places = PlacesNow()});
    g_dim.Apply(plan);
    std::scoped_lock lock{g_mutex};
    g_last = plan;
    return plan;
}

/// The How to Play film's Quit is there for the game's five seconds when the film begins, the
/// pointer moves or a button goes down: it covers what the film shows.
PointerMoved g_quit_moved;
void LookForQuit(float x, float y, bool held, bool on_quit) {
    auto& live = VideoCore::KiuHud2::g_live;
    if (live.film.load(std::memory_order_relaxed) &&
        (g_quit_moved.Update(x, y) || held || on_quit)) {
        live.quit_wake.store(true, std::memory_order_relaxed);
    }
}

// Any thread. common/frame_way.h Hooks::point.
bool Point(float& u, float& v, bool held) {
    if (VideoCore::KiuMenu::g_live.On()) {
        return Menus::Point(u, v, held);
    }
    const float x = u * One::kWide * FrameWay::OnView().wide, y = v * One::kHigh;
    std::scoped_lock lock{g_mutex};
    Part on{};
    auto at = TouchAt(g_last, x, y, &on);
    LookForQuit(x, y, held, at && on == Part::Quit);
    if (at && on == Part::Quit && !held &&
        VideoCore::KiuHud2::g_live.quit.load(std::memory_order_relaxed) < 1.0f) {
        at.reset(); // it is coming back, and takes no touch yet
    }
    if (at) {
        u = at->first / 320.0f;
        v = at->second / One::kHigh;
    }
    if (!held) {
        const bool taps = // the game takes a tap for each
            on == Part::Powers || on == Part::Tabs || on == Part::Back;
        g_pointed = at && taps ? std::optional{std::pair{u, v}} : std::nullopt;
    }
    return at.has_value();
}

// GUI thread. While the mouse aims a click is a shot, and the D-pad's keys pick the powers.
std::optional<std::pair<float, float>> TouchNow(const Layout::FramebufferLayout& layout, u32 x,
                                                u32 y, bool held) {
    const FrameWay::Picture picture = FrameWay::OnView();
    const auto& top = layout.top_screen;
    if (Aim::MouseAims() || !picture.parts || x < top.left || x >= top.right || y < top.top ||
        y >= top.bottom) {
        VideoCore::KiuMenu::g_live.PointAt(std::nullopt);
        return std::nullopt;
    }
    float u = static_cast<float>(x - top.left) / static_cast<float>(top.GetWidth());
    float v = static_cast<float>(y - top.top) / static_cast<float>(top.GetHeight());
    return Point(u, v, held) ? std::optional{std::pair{u, v}} : std::nullopt;
}

} // namespace

void FadeFor(const Fighters& fighters, float seconds) {
    g_dim.Step(fighters, FrameWay::OnView().wide, seconds);
}

bool SelectTaps(float& x, float& y, bool& pressed) {
    if (g_select.Busy()) {
        x = g_select_at.first / 320.0f;
        y = g_select_at.second / One::kHigh;
        pressed = g_select.Taps();
    }
    return g_select.Busy();
}

void OnTouch(float& x, float& y, bool& pressed) {
    if (SelectTaps(x, y, pressed)) {
        return;
    }
    // The way to the game goes over the window's whole pixels.
    constexpr float kNear = 0.0125f;
    static PowerTap tap;
    const bool was = tap.Busy();
    if (!was && !pressed) {
        tap.Update({x, y, false}, false);
        return;
    }
    if (!FrameWay::OnView().parts || // paused, a cutscene, Both Screens
        FrameWay::g_menu_open.load(std::memory_order_relaxed)) {
        tap = {};
        tap.Update({x, y, pressed}, false); // a press held over it uses nothing later
    } else {
        bool on_power = false;
        if (!was) {
            std::scoped_lock lock{g_mutex};
            on_power = g_pointed && std::abs(g_pointed->first - x) < kNear &&
                       std::abs(g_pointed->second - y) < kNear;
        }
        const Touch out = tap.Update({x, y, pressed}, on_power);
        x = out.x;
        y = out.y;
        pressed = out.pressed;
    }
    if (tap.Busy() != was) {
        g_tapping.store(tap.Busy(), std::memory_order_relaxed);
    }
}

void OnButtons(uint32_t& buttons) {
    // HID's bit for it; the game opens Options with both Start and Select there.
    constexpr uint32_t kSelect = 1 << 2;
    static uint32_t was = 0;
    if ((buttons & ~std::exchange(was, buttons)) != 0) {
        VideoCore::KiuHud2::g_live.quit_wake.store(true, std::memory_order_relaxed);
    }
    const auto& live = VideoCore::KiuHud2::g_live;
    const FrameWay::Picture picture = FrameWay::OnView();
    const bool plays = picture.parts && picture.page == FrameWay::kNoPage;
    const bool arena =
        plays && live.room.load(std::memory_order_relaxed) == VideoCore::KiuHud2::Together::Arena;
    const bool practice = (plays && live.back.load(std::memory_order_relaxed)) ||
                          picture.page == FrameXr::Kiu::Scene::kPracticePause;
    if (!g_select.Busy()) {
        g_select_at = practice ? kArrow : kPlayersTab;
    }
    g_select.Update((buttons & kSelect) != 0, arena || practice);
    g_select_busy.store(g_select.Busy(), std::memory_order_relaxed);
    if (g_select.Holds()) {
        buttons &= ~kSelect;
    }
}

bool Tapping() {
    return g_tapping.load(std::memory_order_relaxed) ||
           g_select_busy.load(std::memory_order_relaxed);
}

bool OneScreenNow(FrameWay::Way way) {
    const auto text = Common::FrameTestSwitches::Value(kSwitchBoth);
    if ((text && !text->empty() ? *text == "1"
                                : FrameWay::g_both_screens.load(std::memory_order_relaxed)) ||
        Settings::GetWorkingGraphicsAPI() != Settings::GraphicsAPI::Vulkan) {
        return false;
    }
    return way == FrameWay::Way::BigScreen ||
           (way == FrameWay::Way::Window &&
            Settings::values.render_3d.GetValue() == Settings::StereoRenderOption::Off);
}

void Install() {
    VideoCore::KiuHud::g_text_waits.store(true, std::memory_order_relaxed);
    VideoCore::Redrawn::g_on.store(true, std::memory_order_relaxed);
    One::g_plan.store(&PlanNow, std::memory_order_release);
    Layout::g_app_touch.store(&TouchNow, std::memory_order_release);
    FrameWay::g_hooks.point.store(&Point, std::memory_order_release);
}

void Uninstall() {
    VideoCore::Redrawn::g_on.store(false, std::memory_order_relaxed);
    VideoCore::KiuHud::g_text_waits.store(false, std::memory_order_relaxed);
    FrameWay::g_hooks.point.store(nullptr);
    Layout::g_app_touch.store(nullptr);
    One::g_plan.store(nullptr);
}

} // namespace UprisingVr::Hud

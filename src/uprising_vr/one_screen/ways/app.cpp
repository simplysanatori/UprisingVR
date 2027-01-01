// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <QApplication>
#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include "citra_qt/citra_qt.h"
#include "common/file_util.h"
#include "common/frame_flat.h"
#include "common/frame_test_switches.h"
#include "common/frame_vr_depth.h"
#include "common/frame_way.h"
#include "common/guest_refresh.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/frontend/framebuffer_layout.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/input/gyro_aim.h"
#include "frame_xr/input/kiu_hooks.h"
#include "frame_xr/kiu_first_person.h"
#include "uprising_vr/display/app.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/game_patch.h"
#include "uprising_vr/menu/reticle.h"
#include "uprising_vr/one_screen/hud/app.h"
#include "uprising_vr/one_screen/hud/dim.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/menus/app.h"
#include "uprising_vr/one_screen/menus/pages.h"
#include "uprising_vr/one_screen/prompts/app.h"
#include "uprising_vr/one_screen/shape/hud_place.h"
#include "uprising_vr/one_screen/shape/picture_shape.h"
#include "uprising_vr/one_screen/shape/view_angle.h"
#include "uprising_vr/one_screen/ways/app.h"
#include "uprising_vr/one_screen/ways/pick.h"
#include "uprising_vr/one_screen/ways/ways.h"
#include "uprising_vr/standalone.h"
#include "video_core/gpu.h"
#include "video_core/kiu_effects.h"
#include "video_core/kiu_hud2.h"
#include "video_core/renderer_base.h"
#include "video_core/vr_hud_spacing.h"

namespace UprisingVr::Ways {

namespace {

namespace FrameWay = Common::FrameWay;

constexpr int kCaptureMs = 1000;
/// Test aid: aim, screen or window: that way is picked, each time the switch changes.
constexpr const char* kSwitchWay = "AZAHARFRAME_UPRISING_WAY";
/// Test aid: Field of View, percent, whatever the row says.
constexpr const char* kSwitchView = "AZAHARFRAME_UPRISING_VIEW";
/// Test aid: the game's parts of the HUD that are away as well, a bit each (Hud::Own), hex.
constexpr const char* kSwitchHide = "AZAHARFRAME_UPRISING_HIDE";

std::atomic<bool> g_on{false};
std::atomic<float> g_window_shape{Shape::kGame};

Keeper& TheKeeper() {
    static Keeper keeper;
    return keeper;
}

/// The way's settings are looked at and changed with it.
std::mutex g_step;
Rest g_rest; ///< under g_step
constexpr uint32_t kModeOff = 0, kModeAngelsAim = 4;

/// With g_step, `way`: the way that is. The one that is to be.
Way RestInRooms(Way way) {
    auto& mode = Settings::values.vr_immersive_mode;
    switch (g_rest.Update(FrameWay::OnView().room, way)) {
    case Rest::Do::Begin:
        mode.SetValue(kModeOff);
        FrameXr::ShowToastText("Together Plays on the Big Screen", // draft
                               FrameXr::ToastTime::Long);
        return Way::BigScreen;
    case Rest::Do::End:
        mode.SetValue(kModeAngelsAim);
        // A row changed meanwhile has put the rest into the file.
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [] {
                if (Core::System::GetInstance().IsPoweredOn()) {
                    SavePick(FrameXr::GameTitleId());
                }
            },
            Qt::QueuedConnection);
        return way == Way::BigScreen ? Way::AngelsAim : way;
    case Rest::Do::Nothing:
        break;
    }
    return way;
}

/// Relayout was asked for while a state was loaded: the next VBlank does it.
std::atomic<bool> g_relayout_owed{false};

/// A new layout for the window's size as it is.
void Relayout() {
    const std::unique_lock console{FrameWay::g_console, std::chrono::milliseconds(20)};
    if (!console) {
        g_relayout_owed = true;
        return;
    }
    Core::System& system = Core::System::GetInstance();
    if (system.IsPoweredOn()) {
        system.GPU().Renderer().UpdateCurrentFramebufferLayout();
    }
}

/// The window has both screens, whole (menus/pages.h Keeper).
std::atomic<bool> g_both{false};

/// For what is on view; true: it changed.
bool UpdateBoth(const FrameWay::Picture& picture, bool vblank) {
    static std::mutex mutex; // a way that is picked comes from the GUI thread
    const std::lock_guard lock{mutex};
    static Menus::Keeper keeper;
    // The headset's Swap Screens isn't in there, that one isn't for here.
    const bool one_screen = FrameWay::g_now.one_screen.load(std::memory_order_relaxed);
    const bool both = keeper.Update(picture, one_screen, vblank);
    return g_both.exchange(both, std::memory_order_relaxed) != both;
}

float WindowShape() {
    const uint32_t row = Settings::values.vr_top_aspect.GetValue();
    return row == Shape::kRowAutomatic ? g_window_shape.load(std::memory_order_relaxed)
                                       : Shape::ForRow(row);
}

/// Emulation thread. In a battle the camera's angle is wider than the game's by the row, and in a
/// picture less wide than the game's.
GamePatch::Switch g_angle{&Shape::AngleCode};
/// The game's health bar, score and subtitles where the player has them: with one screen, while
/// nothing of the game's is over the battle.
void SetPlaces(const FrameWay::Picture& picture, bool ours) {
    Shape::Moved moved;
    if (ours && FrameWay::OneScreen() && picture.battle && picture.page == FrameWay::kNoPage &&
        !VideoCore::KiuHud::g_wide.rules.load(std::memory_order_relaxed)) {
        const Hud::GameParts parts =
            Hud::GamePartsFor(Hud::PlacesNow(), 400.0f * std::max(picture.wide, 1.0f),
                              240.0f / std::min(picture.wide, 1.0f));
        moved = {parts.bar_moved, parts.score_moved, parts.words_moved};
    }
    Shape::g_moved = moved;
}

void SetAngle(const FrameWay::Picture& picture) {
    const Way way = FrameWay::g_now.way.load(std::memory_order_relaxed);
    const bool ours = way == Way::BigScreen || way == Way::Window;
    const auto text = Common::FrameTestSwitches::Value(kSwitchView);
    const float field = text && !text->empty() ? static_cast<float>(std::atof(text->c_str()))
                                               : static_cast<float>(Shape::g_view.load());
    const float times = ours && picture.battle && picture.play
                            ? Shape::AngleTimes(field / 100.0f, picture.wide)
                            : 1.0f;
    static float told = 1.0f;
    const bool other = ours && picture.battle && (picture.wide != 1.0f || field != 100.0f);
    SetPlaces(picture, ours);
    VideoCore::KiuHud::g_wide.always.store(other || Shape::g_moved.Any(),
                                           std::memory_order_relaxed);
    if (!other) {
        Shape::g_camera.up.store(0.0f, std::memory_order_relaxed);
    }
    GamePatch::WithGame([times, other](GamePatch::Words& words, const GamePatch::Run& run) {
        if (times != 1.0f) {
            const uint32_t bits = std::bit_cast<uint32_t>(times);
            if (words.Read(Shape::kAngleNumber) != bits) {
                words.Write(Shape::kAngleNumber, bits, false);
            }
        }
        if (other) { // for the reticle, with the game's zooms
            namespace KH = FrameXr::Input::KiuHooks;
            const float up = std::tan(0.5f * std::bit_cast<float>(words.Read(KH::kSceneFovY)));
            Shape::g_camera.across.store(up * std::bit_cast<float>(words.Read(KH::kSceneAspect)),
                                         std::memory_order_relaxed);
            Shape::g_camera.up.store(up, std::memory_order_relaxed);
        }
        const bool in = g_angle.Set(words, run, times != 1.0f);
        const float now = in ? times : 1.0f;
        if (std::exchange(told, now) != now) {
            LOG_INFO(Frontend, "ways: the battle's view is the game's angle times {:.3f}", now);
        }
    });
}

/// Emulation thread: the game's parts of the HUD that are switched off.
template <std::size_t... I>
std::array<GamePatch::Switch, sizeof...(I)> Without(std::index_sequence<I...>) {
    return {GamePatch::Switch{
        [](bool usa) { return Hud::WithoutCode(static_cast<Hud::Own>(I), usa); }}...};
}
std::array<GamePatch::Switch, Hud::kGameOwn> g_without =
    Without(std::make_index_sequence<Hud::kGameOwn>{});
GamePatch::Switch g_boxes{&Hud::BoxesCode}, g_fade_places{&Hud::FadePlacesCode};
/// For the parts in the picture that fade while Pit is behind them. `sixtieth`: another 60th of a
/// second has passed.
void Fade(bool sixtieth) {
    // The game doesn't look in the pause and in a film; a film goes on, so what is there then
    // comes back.
    constexpr int kNobody = 30;
    static int since = 0;
    since += sixtieth ? 1 : 0;
    GamePatch::WithGame([](GamePatch::Words& words, const GamePatch::Run& run) {
        std::optional<Hud::Fighters> fighters;
        const bool moved = Shape::g_moved.bar.Any() || Shape::g_moved.score.Any();
        if (moved) {
            Hud::WriteFadePlaces(words, Shape::g_moved.bar, Shape::g_moved.score);
        }
        g_fade_places.Set(words, run, moved);
        if (g_boxes.Set(words, run, FrameWay::OnView().parts)) {
            fighters = Hud::TakeFighters(words);
        }
        if (!fighters && since > kNobody) {
            fighters.emplace();
        }
        if (fighters) {
            Hud::FadeFor(*fighters, static_cast<float>(since) / 60.0f);
            since = 0;
        }
    });
}

void SetParts() {
    const Way way = FrameWay::g_now.way.load(std::memory_order_relaxed);
    const bool ours = way == Way::BigScreen || way == Way::Window;
    const auto text = Common::FrameTestSwitches::Value(kSwitchHide);
    const unsigned long asked = text ? std::strtoul(text->c_str(), nullptr, 16) : 0;
    const bool both = FrameWay::g_both_screens.load(std::memory_order_relaxed);
    auto& effects = VideoCore::KiuEffects::g_live;
    const FrameWay::Picture view = FrameWay::OnView();
    static Hud::BarAsked asks;
    if (asks.Update(!view.battle &&
                        (view.page < FrameWay::kPause || view.page >= FrameWay::kLoading),
                    FrameWay::LoadsSeen())) {
        effects.bar_seen.store(false, std::memory_order_relaxed);
    }
    const bool wait = effects.wanted.load(std::memory_order_relaxed) &&
                      !effects.bar_seen.load(std::memory_order_relaxed);
    bool bar = false;
    GamePatch::WithGame([&](GamePatch::Words& words, const GamePatch::Run& run) {
        for (std::size_t i = 0; i < g_without.size(); ++i) {
            const auto part = static_cast<Hud::Own>(i);
            const bool without = ours && (Hud::LeftOut(part, both) || (asked >> i & 1)) &&
                                 !(part == Hud::Own::HealthBar && wait);
            g_without[i].Set(words, run, without);
            bar |= part == Hud::Own::HealthBar && without;
        }
    });
    effects.bar_kept.store(bar, std::memory_order_relaxed);
}

/// How wide over high Angel's Aim's menus are on one screen: as the big screen has them, with its
/// Aspect Ratio. 0 for the bottom screen on the free hand, where it has everything of a menu's too,
/// and without the renderer that draws the parts.
float PageShape(bool look) {
    static float shape = 0.0f; // under g_step, as the row only changes in the other way
    if (look || shape == 0.0f) {
        const Store store = TheKeeper().Copy();
        Values values = Defaults(Way::BigScreen);
        if (const auto it = store.ways.find(Way::BigScreen); it != store.ways.end()) {
            for (const auto& [key, value] : it->second) {
                values.insert_or_assign(key, value);
            }
        }
        shape = Shape::ForRow(static_cast<uint32_t>(std::atoi(values["vr_top_aspect"].c_str())));
    }
    namespace FirstPerson = FrameXr::Kiu::FirstPerson;
    return Hud::OneScreenNow(Way::BigScreen) &&
                   FirstPerson::BottomScreenNow().mode != FirstPerson::BottomScreen::Wrist
               ? shape
               : 0.0f;
}

/// The way that is now, with its values. At the game's VBlanks, and after a way was picked: the
/// menu pauses the game.
void Step(bool vblank) {
    const std::lock_guard lock{g_step};
    if (!Core::System::GetInstance().IsPoweredOn()) {
        return;
    }
    const auto& v = Settings::values;
    const Way way = RestInRooms(WayOf(
        {.vr = FrameXr::IsStarted() && !Settings::frame_flat_mono.load(std::memory_order_relaxed),
         .immersive_mode = v.vr_immersive_mode.GetValue()}));
    const Change change = TheKeeper().Update(way, FrameXr::Kiu::FirstPerson::RunCount());
    using FrameXr::Input::GyroAimMode;
    if ((way != Way::BigScreen || !FrameXr::Kiu::FirstPerson::CStickModLoaded()) &&
        v.vr_gyro_aim.GetValue() == static_cast<uint32_t>(GyroAimMode::Gyro)) {
        // Not offered without a C-Stick mod (menu/rows.cpp): kept from an older build.
        Settings::values.vr_gyro_aim.SetValue(static_cast<uint32_t>(GyroAimMode::LightGun));
    }

    auto& now = FrameWay::g_now;
    const Policy policy = PolicyOf(way);
    now.shape.store(way == Way::BigScreen ? Shape::ForRow(v.vr_top_aspect.GetValue())
                    : way == Way::Window  ? WindowShape()
                                          : 0.0f,
                    std::memory_order_relaxed);
    now.page_shape.store(way == Way::AngelsAim ? PageShape(change != Change::None) : 0.0f,
                         std::memory_order_relaxed);
    const bool big = way == Way::BigScreen || FrameWay::PageOnOneScreen();
    // The 3D's limit is the headset's: how far off a program's window is nobody knows.
    const FrameWay::Picture on_view = FrameWay::OnView();
    now.far_apart.store(big ? Shape::FarApart(on_view) : 0.0f, std::memory_order_relaxed);
    now.film.store(big && on_view.film, std::memory_order_relaxed);
    VideoCore::HudSpacing::g_no_hud_depth.store(way != Way::BigScreen, std::memory_order_relaxed);
    if (way == Way::Window) { // VR's last ones would stay
        Settings::frame_vr_depth_scale = 1.0f;
        VideoCore::HudSpacing::g_hud_share.store(1.0f, std::memory_order_relaxed);
    }
    { // Angel's Aim's own places, degrees
        const bool aim = way == Way::AngelsAim;
        const auto degrees = [aim](const std::atomic<int32_t>& value) {
            return aim ? static_cast<float>(std::clamp(value.load(std::memory_order_relaxed),
                                                       -Hud::kPlaceMostDeg, Hud::kPlaceMostDeg))
                       : 0.0f;
        };
        VideoCore::KiuHud::g_subtitle_across.store(
            degrees(Hud::PlaceOf(Hud::Placed::Subtitles).across), std::memory_order_relaxed);
        std::size_t i = 0;
        for (const Hud::Placed part :
             {Hud::Placed::Hearts, Hud::Placed::Held, Hud::Placed::Effects}) {
            VideoCore::KiuHud2::g_live.moves[i++].store(degrees(Hud::PlaceOf(part).across),
                                                        std::memory_order_relaxed);
            VideoCore::KiuHud2::g_live.moves[i++].store(degrees(Hud::PlaceOf(part).height),
                                                        std::memory_order_relaxed);
        }
    }
    now.aims.store(policy.aims, std::memory_order_relaxed);
    now.turns.store(policy.turns, std::memory_order_relaxed);
    const bool one_screen = Hud::OneScreenNow(way);
    now.one_screen.store(one_screen, std::memory_order_relaxed);
    now.way.store(way, std::memory_order_relaxed);
    // One screen has nothing to swap: both of them again later start in their places.
    const bool back = way == Way::Window && one_screen && Settings::frame_flat_layout.swap;
    if (back) {
        Settings::frame_flat_layout.swap = false;
    }
    if (change == Change::Way) {
        now.middle.store(true, std::memory_order_relaxed);
    }
    if (vblank) {
        Menus::WatchLayouts();
        Menus::TellPlaces();
    }
    bool relayout = UpdateBoth(FrameWay::OnView(), vblank) || change != Change::None || back;
    if (Display::Follow(way)) {
        relayout = true;
    }
    if (vblank && g_relayout_owed.exchange(false)) {
        relayout = true;
    }
    if (relayout) {
        Relayout();
    }
}

// Emulation thread, before the game's hook.
void OnVBlank() {
    Step(Common::GuestRefresh::Sixtieth());
    if (Core::System::GetInstance().IsPoweredOn()) {
        GamePatch::Keep();
        SetAngle(FrameWay::OnView());
        SetParts();
        Fade(Common::GuestRefresh::Sixtieth());
        Menu::LookForReticle();
        Prompts::AtVBlank();
    }
}

// Emulation thread.
void OnPicture(FrameWay::Picture picture) {
    UpdateBoth(picture, false);
    SetAngle(picture);
    LOG_INFO(Frontend, "ways: the picture is {} (menu {}), {:.3f} times as wide as the game's, {}",
             picture.battle ? "a battle's" : "not a battle's", picture.page, picture.wide,
             picture.parts ? "one screen" : "both screens");
    Relayout();
}

// Emulation thread.
void OnError(bool internet, const std::string& text) {
    LOG_INFO(Frontend, "ways: the game shows an error, {}",
             internet       ? "no internet"
             : text.empty() ? "a code"
                            : "a text");
    std::string line = text;
    std::replace(line.begin(), line.end(), '\n', ' ');
    FrameXr::ShowToastText(internet       ? "Nintendo's Online Service Has Closed" // drafts
                           : line.empty() ? "Connection Error"
                                          : line,
                           FrameXr::ToastTime::Long);
}

std::optional<Layout::FramebufferLayout> LayoutFor(u32 width, u32 height, bool swap) {
    const bool window = FrameWay::g_now.way.load(std::memory_order_relaxed) == Way::Window;
    if (window && !FrameWay::OneScreen()) {
        const auto screens =
            Display::InGamesWindow(Display::ScreensNow(), Settings::SecondWindowShown());
        if (auto layout = Display::Arrange(screens, width, height, swap)) {
            g_window_shape.store(Shape::kGame, std::memory_order_relaxed);
            return layout;
        }
    }
    g_window_shape.store(Shape::ForWindow(width, height), std::memory_order_relaxed);
    const FrameWay::Picture picture = FrameWay::OnView();
    if (!window) {
        return std::nullopt;
    }
    if (g_both.load(std::memory_order_relaxed)) {
        return Menus::BothScreens(width, height);
    }
    if (!picture.battle && !picture.parts && !FrameWay::OneScreen()) {
        return std::nullopt; // a menu: the player's own layout
    }
    auto layout = Shape::Battle(width, height, Shape::kGame * picture.wide, swap);
    layout.bottom_screen_enabled = !FrameWay::OneScreen(); // or a moment between two menus
    return layout;
}

// GUI thread.
void DoPick(Way way) {
    LOG_INFO(Frontend, "ways: {} picked", Name(way));
    if (way == Way::Window) {
        FrameSwitchVr(false);
        Step(false);
        return;
    }
    if (!FrameXr::IsStarted()) {
        FrameSwitchVr(true); // says why it can't
        return;
    }
    if (!Core::System::GetInstance().IsPoweredOn()) {
        return; // it stopped meanwhile: the settings are no game's
    }
    bool other = false;
    {
        const std::lock_guard lock{g_step};
        // Picked where Angel's Aim only rested: his own now.
        other = way == Way::BigScreen && g_rest.Drop();
        other |= SetPick(way);
    }
    if (other) {
        SavePick(FrameXr::GameTitleId());
    }
    if (!FrameXr::VrShowing()) {
        FrameSwitchVr(true);
    }
    Step(false);
}

void OnPick(Way way) {
    if (way == Way::Window && Standalone::g_on) {
        return; // there's none
    }
    if (way != Way::None && QCoreApplication::instance()) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(), [way] { DoPick(way); }, Qt::QueuedConnection);
    }
}

/// Every end of the game goes through ShutdownGame, which says so before the settings are read
/// again (GUI thread).
void WatchForTheEnd() {
    static QPointer<GMainWindow> watched;
    if (watched) {
        return;
    }
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* window = qobject_cast<GMainWindow*>(widget)) {
            watched = window;
            QObject::connect(window, &GMainWindow::EmulationStopping, [] {
                TheKeeper().Stop(FrameXr::Kiu::FirstPerson::RunCount());
                bool rested = false;
                {
                    const std::lock_guard lock{g_step};
                    rested = g_rest.Drop() && SetPick(Way::AngelsAim);
                }
                if (rested) {
                    SavePick(FrameXr::GameTitleId());
                }
            });
            return;
        }
    }
}

// GUI thread. The game may be paused with a menu open, so not at its VBlanks.
void OnTimer() {
    WatchForTheEnd();
    if (Core::System::GetInstance().IsPoweredOn()) {
        TheKeeper().Capture(FrameXr::Kiu::FirstPerson::RunCount());
    }
    Display::TestAid();
    static std::string seen;
    const std::string asked = Common::FrameTestSwitches::Value(kSwitchWay).value_or(std::string{});
    if (asked != seen) {
        seen = asked;
        OnPick(asked == "aim"      ? Way::AngelsAim
               : asked == "screen" ? Way::BigScreen
               : asked == "window" ? Way::Window
                                   : Way::None);
    }
}

void OnQtStart() {
    if (!g_on.load()) {
        return; // a helper mode
    }
    auto* timer = new QTimer(QCoreApplication::instance());
    QObject::connect(timer, &QTimer::timeout, &OnTimer);
    timer->start(kCaptureMs);
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void Changed() {
    Step(false);
    auto& limiter = Core::System::GetInstance().frame_limiter;
    if (limiter.IsFrameAdvancing()) { // paused: one picture, so that the change shows behind it
        limiter.AdvanceFrame();
    }
}

void ShowChange() {
    if (!QCoreApplication::instance()) {
        return;
    }
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [] {
            static QTimer* const timer = [] {
                auto* one = new QTimer(QCoreApplication::instance());
                one->setSingleShot(true);
                QObject::connect(one, &QTimer::timeout, [] {
                    for (const int ms : {0, 60, 120}) {
                        QTimer::singleShot(ms, QCoreApplication::instance(), &Changed);
                    }
                });
                return one;
            }();
            timer->start(120);
        },
        Qt::QueuedConnection);
}

/// Any thread: Angel's Aim's Bottom Screen, which a menu of the game's goes by (PageShape). The
/// first picture after it still lacks what was moved.
static void OnChanged() {
    namespace FirstPerson = FrameXr::Kiu::FirstPerson;
    if (!QCoreApplication::instance() || (FirstPerson::MenuUp() < 0 && !FirstPerson::Asks())) {
        return;
    }
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [] {
            for (const int ms : {0, 60, 120}) {
                QTimer::singleShot(ms, QCoreApplication::instance(), &Changed);
            }
        },
        Qt::QueuedConnection);
}

void Install() {
    g_on = true;
    GamePatch::AddBeforeState([](GamePatch::Words& words) {
        g_angle.TakeOut(words);
        g_boxes.TakeOut(words);
        g_fade_places.TakeOut(words);
        for (GamePatch::Switch& part : g_without) {
            part.TakeOut(words);
        }
    });
    FrameXr::Input::KiuHooks::g_app_from.store(Refresh::kCave);
    FrameXr::Input::KiuHooks::g_app_to.store(GamePatch::kWordsEnd);
    VideoCore::KiuEffects::g_live.wanted.store(true, std::memory_order_relaxed); // the default
    TheKeeper().Open(FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "ways.ini");
    VideoCore::KiuHud::g_wide.place.store(&Shape::PlaceWide);
    Menus::Install();
    Layout::g_app_layout.store(&LayoutFor);
    Hud::Install();
    FrameWay::g_hooks.picture.store(&OnPicture);
    FrameWay::g_hooks.pick.store(&OnPick);
    FrameWay::g_hooks.error.store(&OnError);
    FrameWay::g_hooks.vblank.store(&OnVBlank);
    FrameWay::g_hooks.changed.store(&OnChanged);
}

void Uninstall() {
    FrameWay::g_hooks.changed.store(nullptr);
    FrameWay::g_hooks.vblank.store(nullptr);
    FrameWay::g_hooks.error.store(nullptr);
    FrameWay::g_hooks.pick.store(nullptr);
    FrameWay::g_hooks.picture.store(nullptr);
    Hud::Uninstall();
    Prompts::Uninstall();
    Layout::g_app_layout.store(nullptr);
    VideoCore::KiuHud::g_wide.place.store(nullptr);
    VideoCore::KiuHud::g_wide.always.store(false);
    Menus::Uninstall();
}

} // namespace UprisingVr::Ways

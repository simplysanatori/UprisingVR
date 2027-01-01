// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QScreen>
#include <QThreadPool>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>
#include "citra_qt/bootmanager.h"
#include "citra_qt/citra_qt.h"
#include "citra_qt/frame_mirror.h"
#include "citra_qt/frame_mode.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/frontend/frame_desktop_pads.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/input/click_gesture.h"
#include "frame_xr/input/devices.h"
#include "frame_xr/input/key_names.h"
#include "frame_xr/input/mapper.h"
#include "frame_xr/menu/focus.h"
#include "frame_xr/menu/look.h"
#include "frame_xr/menu_panel.h"
#include "frame_xr/swkbd.h"
#include "frame_xr/ui_sound.h"
#include "frame_xr/vis/visuals.h"
#include "frame_xr/window_menu.h"
#include "uprising_vr/display/second_window.h"
#include "uprising_vr/look/look_fonts.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/play/dodge.h"
#include "uprising_vr/rooms/session.h"
#include "uprising_vr/window/dialog_frame.h"
#include "uprising_vr/window/host.h"
#include "uprising_vr/window/let_go.h"
#include "uprising_vr/window/message.h"
#include "uprising_vr/window/pad_gate.h"
#include "uprising_vr/window/place.h"
#include "uprising_vr/window/quiet.h"
#include "uprising_vr/window/rooms.h"
#include "uprising_vr/window/state_mods.h"
#include "uprising_vr/window/stats_card.h"
#include "uprising_vr/window/typing.h"
#include "video_core/window_overlay.h"

namespace UprisingVr::Window {

namespace {

namespace Focus = FrameXr::Menu::Focus;
using Focus::Dir;
using FrameXr::Input::InputFrame;
using FrameXr::Menu::Id;
using FrameXr::Menu::Target;

constexpr int kTickMs = 8, kPadMs = 20, kSizeSettledMs = 150;
constexpr int64_t kMenuHoldNs = 1'000'000'000; ///< Menu held opens and closes, as in the headset
constexpr QSize kQuietWindow{640, 360}; ///< the window, while the headset has the game
constexpr int64_t kShortNs = 2'000'000'000, kLongNs = 5'000'000'000, kBadgeEveryNs = 250'000'000,
                  kStatsEveryNs = 1'000'000'000;
constexpr float kMouseMoved = 3.0f; ///< pixels: less isn't the player's hand
constexpr int64_t kMouseRestsNs = 250'000'000;
constexpr int64_t kDoneNs = 400'000'000; ///< the badge stays that long once all is done
/// Over the game behind the menu, premultiplied: a warm grey-brown.
constexpr std::array<float, 4> kVeil{0.115f, 0.095f, 0.080f, 0.52f};
constexpr std::array<float, 4> kStrip{0.039f, 0.031f, 0.027f, 1.0f}; ///< Look's kInk

VideoCore::WindowOverlay g_overlay;

int64_t NowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

GRenderWindow* FindWindow() {
    for (QWidget* widget : QApplication::allWidgets()) {
        auto* window = qobject_cast<GRenderWindow*>(widget);
        if (window && window->isVisible() && !window->isSecondary()) {
            return window;
        }
    }
    return nullptr;
}

/// What the game is played with, by its last press outside the menu.
enum class Played { Unknown, Keys, Pad };
std::atomic<bool> g_keys_first{true};
std::atomic<bool> g_plays_with_keys{true};
std::atomic<bool> g_pads_ours{false};      ///< our menu or a keyboard has the gamepads
std::atomic<bool> g_pads_were_ours{false}; ///< since the game last asked, it's paused meanwhile

bool PadConnected() {
    const auto devices = FrameXr::Input::Devices::List();
    return std::any_of(devices.begin(), devices.end(), [](const auto& d) {
        return d.kind == FrameXr::Input::DeviceKind::Gamepad && d.connected;
    });
}

/// The menu's dp in the window's logical pixels, also before the window shows: as large as it
/// starts then (two thirds of the screen high).
float DialogScale() {
    using FrameXr::Menu::kPanelH;
    float s = 1.0f;
    if (const GRenderWindow* window = FindWindow()) {
        s = PlaceFor(window->width(), window->height(), 0.0f).px_per_dp;
    } else if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        s = static_cast<float>(screen->availableSize().height()) * 2.0f / 3.0f / kPanelH;
    }
    return std::clamp(s, 1.0f, 3.0f);
}

/// A press for the menu, one a tick: it looks at what is held, so a quick one is still one.
struct Press {
    enum class What { Click, Yes, Back } what;
    bool down = false;
    QPointF at; ///< Click
};

Dir DirOf(int key) {
    switch (key) {
    case Qt::Key_Up:
        return Dir::Up;
    case Qt::Key_Down:
        return Dir::Down;
    case Qt::Key_Left:
        return Dir::Left;
    case Qt::Key_Right:
        return Dir::Right;
    default:
        return Dir::None;
    }
}

/// Runs f(Host&) on the GUI thread, or not at all once there's none. Any thread.
template <typename F>
void OnGui(F&& f);

class Host final : public QObject {
public:
    explicit Host(QObject* parent) : QObject(parent) {
        tick_.setTimerType(Qt::PreciseTimer);
        QObject::connect(&tick_, &QTimer::timeout, this, [this] { Tick(); });
        QObject::connect(&pad_look_, &QTimer::timeout, this, [this] { LookAtPad(); });
        pad_look_.start(kPadMs);
        host_.request = [](const FrameXr::MenuRequest& request) {
            // Not from inside the panel: it may close it.
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [request] { FrameMenuRequested(request); },
                Qt::QueuedConnection);
        };
        host_.passthrough_ok = false;
    }

    // ---- The shared code's calls (frame_xr/window_menu.h) ----

    void SetInfo(const std::string& title, const std::vector<FrameXr::MenuSaveSlot>& saves,
                 bool per_game) {
        panel_.SetInfo(title, saves, per_game);
    }

    void SetOpen(bool open) {
        if (open == panel_.IsOpen()) {
            return;
        }
        if (!open) {
            Close();
            return;
        }
        window_ = FindWindow();
        if (!window_) {
            return;
        }
        LetGoOfGame(*window_);
        g_keys_first = played_ == Played::Keys || (played_ == Played::Unknown && !PadConnected());
        panel_.Open(Stats());
        presses_.clear();
        clicking_ = yes_ = back_ = false;
        pad_waits_ = true;
        focus_.Hide();
        focus_wanted_ = true;
        pointer_on_ = false;
        mouse_ = InWindow(QCursor::pos()); // Continue has the focus till it moves
        mouse_rests_until_ns_ = NowNs() + kMouseRestsNs;
        page_.reset();
        messages_changed_ = true;
        LOG_INFO(Frontend, "window: the menu opens");
        tick_.start(kTickMs);
        Tick();
    }

    void TellPads() {
        const bool ours = Shows() || typing_.Shows();
        if (ours || g_pads_ours) {
            g_pads_were_ours = true;
        }
        g_pads_ours = ours;
    }

    /// The game or a page of the menu asks for text.
    void OpenKeyboard() {
        window_ = FindWindow();
        InputFrame pad;
        typing_.Open(focus_.shown() || (!Shows() && FrameMode::ReadGamepad(pad)));
        if (!typing_.Shows()) {
            return;
        }
        typing_on_ = true;
        if (window_) {
            LetGoOfGame(*window_);
        }
        TellPads();
        presses_.clear();
        clicking_ = yes_ = back_ = false;
        pad_waits_ = true;
        tick_.start(kTickMs);
    }

    void ShowToast(const std::string& text, FrameXr::ToastTime time) {
        toast_ = {.text = text};
        toast_until_ns_ = NowNs() + (time == FrameXr::ToastTime::Long ? kLongNs : kShortNs);
        MessagesChanged();
    }

    void HideToast(const std::string& text) {
        if (toast_.text == text) {
            toast_ = {};
            MessagesChanged();
        }
    }

    void SetBadge(const std::string& text, float progress) {
        const Message now = BadgeOf(text, progress);
        if (now == badge_) {
            return;
        }
        done_ns_ = now.progress >= 1.0f ? NowNs() : 0;
        const bool in_or_out = now.text.empty() != badge_.text.empty();
        badge_ = now;
        if (in_or_out || NowNs() - badge_drawn_ns_ >= kBadgeEveryNs) {
            MessagesChanged();
        } else {
            messages_changed_ = true; // the timer has it
            if (!tick_.isActive()) {
                tick_.start(kTickMs);
            }
        }
    }

    // ---- The window's events ----

    bool eventFilter(QObject* object, QEvent* event) override {
        switch (event->type()) {
        case QEvent::ShortcutOverride:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseMove:
        case QEvent::Wheel:
            break;
        default:
            return false;
        }
        auto* widget = qobject_cast<QWidget*>(object);
        if (!widget || QApplication::activeModalWidget() || QApplication::activePopupWidget()) {
            return false;
        }
        if (!window_ && event->type() == QEvent::ShortcutOverride) {
            window_ = FindWindow();
        }
        const bool key = event->type() == QEvent::ShortcutOverride ||
                         event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease;
        if (!window_ ||
            (widget->window() != window_->window() && !(key && Display::InSecondWindow(widget)))) {
            return false;
        }
        if (!Covered() && Plays(*event)) {
            played_ = Played::Keys;
            g_plays_with_keys = true;
        }
        switch (event->type()) {
        case QEvent::ShortcutOverride:
            if (Takes(static_cast<QKeyEvent*>(event))) {
                event->accept();
                return true;
            }
            return false;
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            return Key(static_cast<QKeyEvent*>(event), event->type() == QEvent::KeyPress);
        case QEvent::Wheel:
            if (Shows() && !typing_.Shows()) {
                Wheel(static_cast<QWheelEvent*>(event));
            }
            return Covered();
        default:
            if (Covered()) {
                Mouse(static_cast<QMouseEvent*>(event));
                return true;
            }
            return false;
        }
    }

private:
    bool Shows() const {
        return panel_.IsOpen();
    }
    /// The game has nothing of the mouse and the keys.
    bool Covered() const {
        return Shows() || typing_.Shows();
    }

    /// A press for the game, none of the window's own keys.
    static bool Plays(const QEvent& event) {
        if (event.type() == QEvent::MouseButtonPress) {
            return true;
        }
        if (event.type() != QEvent::KeyPress) {
            return false;
        }
        const auto& key = static_cast<const QKeyEvent&>(event);
        return key.key() != Qt::Key_Escape && key.key() < Qt::Key_F1 &&
               !(key.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    }

    // ---- Keys ----

    static bool Fullscreen(const QKeyEvent* event) {
        return (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
               (event->modifiers() & ~Qt::KeypadModifier) == Qt::AltModifier;
    }

    bool Takes(const QKeyEvent* event) const {
        if (Fullscreen(event)) {
            return true;
        }
        if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
            return false; // the window's own: volume, screenshot, quit
        }
        if (typing_.Shows()) {
            return true;
        }
        if (!Shows()) {
            return event->key() == Qt::Key_Escape && FrameXr::MenuInWindow() &&
                   Core::System::GetInstance().IsPoweredOn();
        }
        return event->key() < Qt::Key_F1 || event->key() > Qt::Key_F35;
    }

    bool Key(const QKeyEvent* event, bool down) {
        if (!Takes(event)) {
            return false;
        }
        const bool again = event->isAutoRepeat();
        if (Fullscreen(event)) {
            if (down && !again) {
                FrameToggleFullscreen();
            }
            return true;
        }
        if (typing_.Shows()) {
            if (down) {
                typing_.Key(event);
                esc_opened_ = event->key() == Qt::Key_Escape;
                HideCursor(true);
            }
            return true;
        }
        if (!Shows()) {
            if (down && !again) {
                FrameToggleMenu();
                esc_opened_ = true;
            }
            return true;
        }
        if (down && !again && panel_.GiveKey(Platform::KeyCode(event->nativeScanCode()), host_)) {
            return true; // Edit Controls waited for it
        }
        if (const Dir dir = DirOf(event->key()); dir != Dir::None) {
            if (down) {
                Go(dir);
            }
            return true;
        }
        switch (event->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            if (!again) {
                if (down && !focus_.shown() && !PointerOnRow()) {
                    ShowFocus(); // the next one presses: nothing showed what this one would
                } else {
                    presses_.push_back({Press::What::Yes, down, {}});
                }
            }
            break;
        case Qt::Key_Escape:
        case Qt::Key_Backspace:
            if (!again && !std::exchange(esc_opened_, esc_opened_ && down)) {
                presses_.push_back({Press::What::Back, down, {}});
            }
            break;
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            if (down) {
                Tab(event->key() == Qt::Key_PageUp ? -1 : 1);
            }
            break;
        default:
            break;
        }
        return true;
    }

    // ---- The mouse ----

    /// In the picture's pixels: the window can show it turned or once for each eye (display/).
    QPointF InWindow(const QPointF& global) const {
        const QPointF at = window_->mapFromGlobal(global) * window_->devicePixelRatioF();
        const auto [x, y] = Layout::InPicture(view_, static_cast<float>(at.x()),
                                              static_cast<float>(at.y()), frame_w_, frame_h_);
        return {x, y};
    }

    void Mouse(const QMouseEvent* event) {
        const QPointF at = InWindow(event->globalPosition());
        if (event->type() == QEvent::MouseMove) {
            if (!pointer_on_ && Shows() && NowNs() < mouse_rests_until_ns_) {
                mouse_ = at; // the aim lets go of it as the menu opens, that moves it too
                return;
            }
            const QPointF by = at - mouse_;
            if (pointer_on_ || std::hypot(by.x(), by.y()) >= kMouseMoved * Dpr()) {
                mouse_ = at;
                UseMouse();
            }
            return;
        }
        const bool down = event->type() != QEvent::MouseButtonRelease;
        switch (event->button()) {
        case Qt::LeftButton:
            presses_.push_back({Press::What::Click, down, at});
            break;
        case Qt::RightButton:
        case Qt::BackButton:
            presses_.push_back({Press::What::Back, down, {}});
            break;
        default:
            break;
        }
    }

    void UseMouse() {
        pointer_on_ = true;
        into_page_ = false;
        focus_.Hide();
        typing_.HideFocus();
        HideCursor(false);
    }

    void Wheel(const QWheelEvent* event) {
        const float notches = static_cast<float>(event->angleDelta().y()) /
                              static_cast<float>(QWheelEvent::DefaultDeltasPerStep);
        panel_.ScrollBy(-notches * std::max(panel_.Layout().scroll_step, 24.0f));
    }

    float Dpr() const {
        return static_cast<float>(window_->devicePixelRatioF());
    }

    Focus::Point InPage(const QPointF& at) const {
        return {
            (static_cast<float>(at.x()) - static_cast<float>(place_.page.x0)) / place_.px_per_dp,
            (static_cast<float>(at.y()) - static_cast<float>(place_.page.y0)) / place_.px_per_dp};
    }

    // ---- The focus ----

    void ShowFocus() {
        const auto near = pointer_on_ ? std::optional{InPage(mouse_)} : std::nullopt;
        focus_.Show(panel_.Layout(), focus_.On(), near);
        if (focus_.shown()) {
            pointer_on_ = false;
            HideCursor(true);
        }
    }

    bool PointerOnRow() const {
        const auto at = InPage(mouse_);
        return pointer_on_ && panel_.Layout().HitTest(at.x, at.y).id != Id::None;
    }

    float Scroll() const {
        const auto& view = panel_.View();
        return view.scroll[static_cast<std::size_t>(view.tab)];
    }

    void Did(const Focus::PageFocus::Moved& moved) {
        if (moved.scroll != 0.0f) {
            panel_.ScrollBy(moved.scroll);
        }
        if (moved.step != 0) {
            panel_.StepSlider(focus_.On().id, moved.step, host_);
        }
    }

    void Go(Dir dir) {
        if (!focus_.shown()) {
            ShowFocus(); // where the mouse was; the next one moves it
            return;
        }
        const bool on_rail = focus_.On().id == Id::TabButton;
        Did(focus_.Move(dir, panel_.Layout(), Scroll()));
        if (!on_rail && focus_.On().id == Id::TabButton) { // back to its own tab, not the nearest
            focus_.Show(panel_.Layout(), panel_.TabOn(), std::nullopt);
        }
    }

    void Tab(int by) {
        if (!focus_.shown()) {
            ShowFocus();
        }
        panel_.StepTab(by, host_);
        into_page_ = true;
    }

    void HideCursor(bool hide) {
        if (hide != cursor_hidden_) {
            cursor_hidden_ = hide;
            if (hide) {
                QApplication::setOverrideCursor(Qt::BlankCursor);
            } else {
                QApplication::restoreOverrideCursor();
            }
        }
    }

    // ---- The gamepad ----

    static bool AnyHeld(const InputFrame& in) {
        const auto held = [](const FrameXr::Input::HandInput& hand) {
            return hand.bumper || hand.stick_click || hand.trigger > 0.4f ||
                   std::hypot(hand.stick.x, hand.stick.y) > 0.4f;
        };
        return in.a || in.b || in.x || in.y || in.menu || in.view || in.dpad_up || in.dpad_down ||
               in.dpad_left || in.dpad_right || held(in.hand[0]) || held(in.hand[1]);
    }

    /// Closed: whether the game is played with it, Menu held, and R3. With OpenXR its loop has the
    /// two (VrUi::FlatFrame).
    void LookAtPad() {
        CloseRoomsInVr();
        const bool dialog = QApplication::activeModalWidget() || QApplication::activePopupWidget();
        if (dialog_.Came(dialog) && !FrameXr::VrShowing()) { // there the touch is a beam's
            if (auto* window = window_ ? window_.data() : FindWindow()) {
                LetGoOfGame(*window);
            }
        }
        if (QApplication::activeModalWidget()) {
            return; // frame_pad_nav has the gamepad there
        }
        const bool on = Core::System::GetInstance().IsPoweredOn();
        Quiet(on && FrameXr::VrShowing());
        ShowStats(on && !quiet_ && !Covered() && Settings::values.vr_show_stats.GetValue());
        if (quiet_ || typing_.Shows() || !on) {
            return;
        }
        InputFrame in;
        const bool there = FrameMode::ReadGamepad(in);
        if (there && !Covered() && AnyHeld(in) && !in.menu) {
            played_ = Played::Pad;
            g_plays_with_keys = false;
        }
        if (FrameXr::IsStarted()) {
            return;
        }
        const FrameXr::Input::HandInput right = there ? in.hand[1] : FrameXr::Input::HandInput{};
        const FrameXr::Input::MapperConfig times;
        if (r3_.Update(right.stick_click, std::hypot(right.stick.x, right.stick.y), NowNs(),
                       times.stick_click_hold_ns, times.reset_click_max_deflection) ==
                FrameXr::Input::ClickGesture::Result::Tap &&
            !Covered()) {
            FrameSwapFlatScreens();
        }
        const bool menu = there && in.menu;
        if (!menu) {
            menu_since_ns_ = 0;
        } else if (menu_since_ns_ == 0) {
            menu_since_ns_ = NowNs();
        } else if (menu_since_ns_ > 0 && NowNs() - menu_since_ns_ >= kMenuHoldNs) {
            menu_since_ns_ = -1; // once a hold
            FrameToggleMenu();
        }
    }

    InputFrame ReadPad() {
        InputFrame in;
        if (!FrameMode::ReadGamepad(in)) {
            pad_waits_ = false;
            return {};
        }
        if (pad_waits_) {
            pad_waits_ = AnyHeld(in);
            return {};
        }
        if (!typing_.Shows() && panel_.Listening()) {
            return in; // a button for Edit Controls
        }
        const Dir pad = in.dpad_up      ? Dir::Up
                        : in.dpad_down  ? Dir::Down
                        : in.dpad_left  ? Dir::Left
                        : in.dpad_right ? Dir::Right
                                        : Dir::None;
        if (const Dir dir =
                repeat_.Update(true, pad, in.hand[0].stick.x, in.hand[0].stick.y, NowNs());
            dir != Dir::None) {
            if (typing_.Shows()) {
                typing_move_ = dir;
            } else {
                Go(dir);
            }
        }
        if (typing_.Shows()) {
            return in;
        }
        const int tabs = (in.hand[1].bumper ? 1 : 0) - (in.hand[0].bumper ? 1 : 0);
        if (tabs != std::exchange(bumpers_, tabs) && tabs != 0) {
            Tab(tabs);
        }
        if (in.a && !focus_.shown() && !PointerOnRow()) {
            ShowFocus();
            pad_shows_ = true;
        }
        pad_shows_ = pad_shows_ && in.a;
        InputFrame out; // what the panel may see of it: the focus has the rest
        out.a = in.a && !pad_shows_;
        out.b = in.b;
        out.hand[1].stick = in.hand[1].stick;
        return out;
    }

    // ---- Each tick ----

    void Tick() {
        const int64_t now = NowNs();
        if (toast_until_ns_ != 0 && now >= toast_until_ns_) {
            toast_ = {};
            toast_until_ns_ = 0;
            messages_changed_ = true;
        }
        if (Shows() && (!window_ || !FrameXr::MenuInWindow())) {
            Close(); // the headset has it now
        }
        if (typing_.Shows() && (!window_ || !FrameXr::MenuInWindow())) {
            typing_.Leave();
        }
        Resize(now);
        if (typing_.Shows()) {
            TickTyping(now);
        }
        if (!typing_.Shows()) {
            if (std::exchange(typing_on_, false)) {
                StopTyping();
            }
            if (Shows()) {
                TickMenu(now);
            }
        }
        TellPads();
        if (done_ns_ != 0 && now - done_ns_ >= kDoneNs) { // the notice itself stays for seconds
            done_ns_ = 0;
            badge_ = {};
            messages_changed_ = true;
        }
        if (corner_ && in_strip_ != OverPage()) {
            messages_changed_ = true; // the menu's page came or went under it
        }
        if (messages_changed_ && (badge_.text.empty() || now - badge_drawn_ns_ >= kBadgeEveryNs)) {
            DrawCorner(now);
        }
        if (corner_ && window_ && !quiet_page_ && CornerNow() != corner_at_) {
            changed_ = true; // the game's screens moved: a battle began
        }
        Publish();
        if (!Covered() && toast_until_ns_ == 0 && !messages_changed_ && badge_.text.empty()) {
            tick_.stop();
        }
    }

    void TickTyping(int64_t now) {
        typing_move_ = Dir::None;
        const InputFrame pad = QApplication::activeModalWidget() ? InputFrame{} : ReadPad();
        Typing::Input in{.move = typing_move_};
        if (!presses_.empty()) {
            const Press press = presses_.front();
            presses_.pop_front();
            if (press.what == Press::What::Click) {
                mouse_ = press.at;
                UseMouse();
                in.pressed = press.down;
                clicking_ = press.down;
            }
        }
        if (pointer_on_ && width_ != 0) {
            in.pointer = InPage(mouse_);
        }
        in.held = clicking_ || pad.a;
        in.back = pad.b;
        if (in.move != Dir::None) {
            HideCursor(true);
        }
        if (!typing_.Step(now, in)) {
            return;
        }
        if (auto picture = typing_.Take(place_.px_per_dp)) {
            typing_page_ = std::move(picture);
            changed_ = true;
        }
    }

    void StopTyping() {
        typing_page_.reset();
        presses_.clear();
        clicking_ = false;
        pad_waits_ = true;
        changed_ = true;
        if (!Shows()) {
            HideCursor(false);
            FrameXr::Input::Devices::Hub().Release();
        }
    }

    void TickMenu(int64_t now) {
        const QWidget* const dialog = QApplication::activeModalWidget();
        const bool here = !dialog;
        InputFrame in = here ? ReadPad() : InputFrame{};
        if (!here) {
            pad_waits_ = true;
        }
        const QRect covered = dialog ? dialog->frameGeometry() : QRect{};
        if (std::exchange(covered_, covered) != covered) {
            changed_ = true; // where the dialog was: the paused game presents nothing by itself
        }
        FrameXr::MenuPanel::Pointer pointer;
        std::optional<QPointF> clicked;
        if (!presses_.empty()) {
            const Press press = presses_.front();
            presses_.pop_front();
            switch (press.what) {
            case Press::What::Click:
                clicked = press.at;
                mouse_ = press.at;
                UseMouse();
                pointer.press = press.down && !clicking_;
                clicking_ = press.down;
                break;
            case Press::What::Yes:
                yes_ = press.down;
                break;
            case Press::What::Back:
                back_ = press.down;
                break;
            }
        }
        in.a |= yes_;
        if (in.a && focus_.On().id == Id::TabButton) {
            into_page_ = true;
        }
        in.b |= back_;
        pointer.held = clicking_;
        std::optional<Focus::Point> at;
        if (focus_.shown()) {
            at = focus_.At();
            if (focus_.OnSlider(panel_.Layout())) {
                in.a = false;
            }
        } else if (pointer_on_) {
            at = InPage(mouse_);
        }
        if (at) {
            pointer.on_plane = true;
            pointer.x = at->x;
            pointer.y = at->y;
            pointer.on_panel = at->x >= 0.0f && at->x < FrameXr::Menu::kPanelW && at->y >= 0.0f &&
                               at->y < FrameXr::Menu::kPanelH;
        }
        pointer.here = pointer.on_panel || panel_.Pressing();
        pointer.press_beside = pointer.press && !pointer.here;
        panel_.no_tooltip = !toast_.text.empty(); // a long one is higher than the strip
        panel_.Frame(now, pointer, in, true, host_);
        if (!Shows()) {
            return;
        }
        panel_.Redraw();
        const bool fresh = panel_.Take([this](const uint32_t* pixels) {
            if (focus_wanted_ && !panel_.Current()) {
                return; // still the page that showed when the menu closed
            }
            auto picture = std::make_shared<VideoCore::OverlayPicture>();
            picture->width = static_cast<u32>(panel_.PixelsW());
            picture->height = static_cast<u32>(panel_.PixelsH());
            picture->pixels.assign(pixels, pixels + static_cast<std::size_t>(panel_.PixelsW()) *
                                                        static_cast<std::size_t>(panel_.PixelsH()));
            SquareStrip(*picture);
            page_ = std::move(picture);
        });
        if (into_page_ && focus_.shown() && !in.a && panel_.Current()) {
            into_page_ = false;
            focus_.Show(panel_.Layout(), {Id::Continue}, std::nullopt);
        }
        if (!fresh || (focus_wanted_ && !panel_.Current())) {
            return;
        }
        changed_ = true;
        if (std::exchange(focus_wanted_, false)) {
            focus_.Show(panel_.Layout(), {Id::Continue}, std::nullopt);
            HideCursor(focus_.shown());
        } else {
            Did(focus_.Follow(panel_.Layout(), Scroll()));
        }
    }

    /// The strip goes on to the window's edges: without the panel's round corners in it.
    void SquareStrip(VideoCore::OverlayPicture& page) const {
        constexpr float kCorner = 34.0f; // dp, more than the panel's radius
        constexpr u32 kInk = 0xFF07080A;
        const u32 strip = static_cast<u32>(place_.strip.y1 - place_.strip.y0);
        const u32 corner = static_cast<u32>(kCorner * place_.px_per_dp);
        if (strip >= page.height || corner * 2 >= page.width || drawn_scale_ != place_.px_per_dp) {
            return; // or still of the last size
        }
        for (u32 y = page.height - strip; y < page.height; ++y) {
            u32* row = page.pixels.data() + static_cast<std::size_t>(y) * page.width;
            const bool edge = y == page.height - strip; // soft, but not at the corners
            std::fill_n(row, edge ? page.width : corner, kInk);
            std::fill_n(row + page.width - corner, corner, kInk);
        }
    }

    /// The page is drawn at the window's size, once that stays: till then the old one is
    /// stretched.
    void Resize(int64_t now) {
        if (!window_) {
            window_ = FindWindow();
        }
        if (!window_) {
            return;
        }
        const int w = static_cast<int>(std::lround(window_->width() * Dpr())),
                  h = static_cast<int>(std::lround(window_->height() * Dpr()));
        if (w <= 0 || h <= 0) {
            return;
        }
        const Layout::WindowView view =
            FrameXr::VrShowing() ? Layout::WindowView{} : Layout::g_window_view.load();
        if (static_cast<u32>(w) != frame_w_ || static_cast<u32>(h) != frame_h_ || view != view_) {
            frame_w_ = static_cast<u32>(w);
            frame_h_ = static_cast<u32>(h);
            view_ = view;
            const auto picture = Layout::PictureSize(view, frame_w_, frame_h_);
            width_ = static_cast<int>(picture.first);
            height_ = static_cast<int>(picture.second);
            place_ = PlaceFor(width_, height_, FrameXr::Menu::CurrentLook().sizes.strip_h);
            sized_ns_ = now;
            changed_ = messages_changed_ = true;
        }
        if (Shows() && place_.px_per_dp != drawn_scale_ &&
            (drawn_scale_ == 0.0f || !page_ || now - sized_ns_ >= kSizeSettledMs * 1'000'000)) {
            const bool started = drawn_scale_ != 0.0f;
            drawn_scale_ = place_.px_per_dp;
            if (started) {
                panel_.Stop();
                panel_.Start(drawn_scale_);
                panel_.Resume();
            } else {
                panel_.Start(drawn_scale_);
            }
        }
    }

    void Close() {
        FrameXr::CancelMenuKeyboard(); // what the menu asked for goes with it
        panel_.Close();
        TellPads();
        tick_.start(kTickMs); // the messages' last look, then it stops itself
        page_.reset();
        presses_.clear();
        focus_.Hide();
        HideCursor(false);
        MessagesChanged(); // the badge is back
        changed_ = true;
        FrameXr::Input::Devices::Hub().Release(); // what is still held isn't for the game
        LOG_INFO(Frontend, "window: the menu is closed");
        Publish();
    }

    // ---- What shows ----

    void MessagesChanged() {
        messages_changed_ = true;
        badge_drawn_ns_ = 0;
        tick_.start(kTickMs);
    }

    /// The window while the headset has the game: small, as the renderer still presents it once a
    /// second, that costs by its size, and the headset's thread waits for the queue meanwhile. (No
    /// present at all is worse: NVIDIA's driver then keeps a thread of its own busy.)
    void Small(bool on) {
        QWidget* main = window_ ? window_->window() : nullptr;
        if (!main || on == size_before_.isValid()) {
            return;
        }
        if (!on) {
            main->setMinimumSize(least_before_);
            if (main->size() == small_) { // else it has the player's own already, or a new one
                main->resize(size_before_);
            }
            size_before_ = {};
        } else if (!main->isMaximized() && !main->isFullScreen()) {
            FrameMirror::KeepWindow(*main); // this can come before its own resize
            size_before_ = main->size();
            least_before_ = main->minimumSize();
            main->setMinimumSize(1, 1);
            main->resize(kQuietWindow);
            small_ = main->size();
        }
    }

    /// While the headset has the game the window has a page of ours, drawn once.
    void Quiet(bool on) {
        if (!on && !quiet_) {
            return;
        }
        window_ = window_ ? window_ : QPointer{FindWindow()};
        Small(on);
        if (!on || !window_) {
            quiet_ = false;
            quiet_page_.reset();
            quiet_size_ = {};
            changed_ = true;
            Publish();
            return;
        }
        quiet_ = true;
        Resize(NowNs());
        const QSize size{width_, height_};
        if (size == quiet_size_ || size.isEmpty()) {
            return;
        }
        quiet_size_ = size;
        // It may be done after this is gone, so it only comes back through OnGui.
        QThreadPool::globalInstance()->start([size, scale = place_.px_per_dp] {
            OnGui([size, page = DrawQuiet(size.width(), size.height(), scale)](Host& host) {
                if (host.quiet_ && size == host.quiet_size_) {
                    host.quiet_page_ = page;
                    host.changed_ = true;
                    host.Publish();
                }
            });
        });
    }

    /// Show Stats, over the game: drawn once a second.
    void ShowStats(bool on) {
        const int64_t now = NowNs();
        if (!on) {
            stats_drawn_ns_ = 0;
            if (stats_card_) {
                stats_card_.reset();
                changed_ = true;
                Publish();
            }
            return;
        }
        if (stats_drawn_ns_ != 0 && now - stats_drawn_ns_ < kStatsEveryNs) {
            return;
        }
        Resize(now);
        if (!window_ || width_ == 0) {
            return;
        }
        stats_drawn_ns_ = now;
        const float scale = std::max(place_.px_per_dp, 1.0f);
        stats_card_ = DrawStatsCard(KitAt(scale), scale, Stats());
        changed_ = true;
        Publish();
    }

    FrameXr::Menu::Kit& KitAt(float scale) {
        if (!kit_ || kit_scale_ != scale) {
            kit_ = std::make_unique<FrameXr::Menu::Kit>(scale);
            kit_scale_ = scale;
        }
        return *kit_;
    }

    void DrawCorner(int64_t now) {
        messages_changed_ = false;
        badge_drawn_ns_ = now;
        changed_ = true;
        // The game waits, and the shaders' progress would lie on the page's heading.
        const Message badge = Shows() ? Message{} : badge_;
        if ((badge.text.empty() && toast_.text.empty()) || width_ == 0) {
            corner_.reset();
            return;
        }
        const float scale = std::max(place_.px_per_dp, 1.0f);
        FrameXr::Menu::Kit& kit = KitAt(scale);
        in_strip_ = OverPage();
        corner_ = in_strip_ ? DrawInStrip(kit, scale, place_.page.x1 - place_.page.x0,
                                          place_.strip.y1 - place_.strip.y0, toast_.text)
                            : DrawMessages(kit, scale, toast_, badge);
    }

    bool OverPage() const {
        return Shows() && page_ && !typing_page_;
    }

    /// The messages' place now: the menu's strip, else by the game's screens.
    VideoCore::OverlayBox CornerNow() const {
        const int w = static_cast<int>(corner_->width), h = static_cast<int>(corner_->height);
        if (in_strip_) {
            const int x = place_.page.x0, y = place_.strip.y0;
            return {x, y, x + w, y + h};
        }
        const auto [top, bottom] = GameScreens();
        return CornerFor(width_, height_, top, bottom, w, h);
    }

    /// Where the window has the game's two screens; the bottom one can be empty.
    std::pair<VideoCore::OverlayBox, VideoCore::OverlayBox> GameScreens() const {
        const auto& layout = window_->GetFramebufferLayout();
        const auto box = [](bool on, const Common::Rectangle<u32>& r) {
            return on ? VideoCore::OverlayBox{static_cast<s32>(r.left), static_cast<s32>(r.top),
                                              static_cast<s32>(r.right), static_cast<s32>(r.bottom)}
                      : VideoCore::OverlayBox{};
        };
        const auto bottom = box(layout.bottom_screen_enabled, layout.bottom_screen);
        auto top = box(layout.top_screen_enabled, layout.top_screen);
        if (top.x1 <= top.x0) {
            top = {0, 0, width_, height_};
        }
        return {top, bottom};
    }

    void Publish() {
        if (!std::exchange(changed_, false)) {
            return;
        }
        if (quiet_page_ && !FrameXr::MenuInWindow()) {
            if (quiet_shown_ == quiet_page_) {
                return; // the messages are in the headset, so no present for one
            }
            quiet_shown_ = quiet_page_;
            auto frame = std::make_shared<VideoCore::OverlayFrame>();
            frame->width = quiet_page_->width;
            frame->height = quiet_page_->height;
            frame->images[0] = {
                {0, 0, static_cast<s32>(quiet_page_->width), static_cast<s32>(quiet_page_->height)},
                quiet_page_};
            g_overlay.Show(std::move(frame));
            return;
        }
        quiet_shown_.reset();
        const bool menu = OverPage();
        const bool stats = stats_card_ && window_ && !Covered();
        if (!menu && !corner_ && !typing_page_ && !stats) {
            g_overlay.Show(nullptr);
            return;
        }
        auto frame = std::make_shared<VideoCore::OverlayFrame>();
        frame->width = frame_w_;
        frame->height = frame_h_;
        frame->view = view_;
        if (menu) {
            frame->fills = {{place_.veil, kVeil}, {place_.strip, kStrip}};
            frame->images[0] = {place_.page, page_};
        }
        if (typing_page_) {
            frame->fills = {{{0, 0, width_, height_}, kVeil}, {}};
            frame->images[0] = {place_.page, typing_page_};
        }
        if (corner_ && window_) {
            corner_at_ = CornerNow();
            frame->images[1] = {corner_at_, corner_};
        }
        if (stats) {
            const auto [top, bottom] = GameScreens();
            frame->images[2] = {StatsFor(width_, height_, top, bottom,
                                         static_cast<int>(stats_card_->width),
                                         static_cast<int>(stats_card_->height)),
                                stats_card_};
        }
        g_overlay.Show(std::move(frame));
    }

    StatGroups Stats() {
        if (!stats_) {
            stats_ = std::make_unique<FrameXr::Vis::Visuals>();
        }
        return ForWindow(stats_->MenuStats());
    }

    QTimer tick_, pad_look_;
    Cover dialog_;
    QPointer<GRenderWindow> window_;
    FrameXr::MenuPanel panel_;
    FrameXr::MenuPanel::Host host_;
    std::unique_ptr<FrameXr::Vis::Visuals> stats_;

    int width_ = 0, height_ = 0; ///< the picture's, as the player sees it: all here is in it
    uint32_t frame_w_ = 0, frame_h_ = 0; ///< the window's
    Layout::WindowView view_;            ///< how the one lies in the other
    Place place_;
    float drawn_scale_ = 0.0f;
    int64_t sized_ns_ = 0;
    VideoCore::OverlayBox corner_at_; ///< where the message shows now

    std::deque<Press> presses_;
    bool clicking_ = false, yes_ = false, back_ = false;
    bool esc_opened_ = false; ///< its release isn't a press in the menu
    QPointF mouse_;
    int64_t mouse_rests_until_ns_ = 0;
    bool pointer_on_ = false, cursor_hidden_ = false;
    Focus::PageFocus focus_;
    bool focus_wanted_ = false;
    bool into_page_ = false; ///< another tab was opened: the focus goes to its first row
    Focus::DirRepeat repeat_;
    bool pad_waits_ = true;
    QRect covered_; ///< by a dialog over the menu
    bool pad_shows_ = false; ///< A held from only showing the focus
    int bumpers_ = 0;
    int64_t menu_since_ns_ = 0;
    FrameXr::Input::ClickGesture r3_;

    Typing typing_;
    bool typing_on_ = false;
    Dir typing_move_ = Dir::None;

    std::shared_ptr<const VideoCore::OverlayPicture> page_, corner_, typing_page_, stats_card_;
    bool changed_ = false, messages_changed_ = false;
    bool in_strip_ = false; ///< corner_ was drawn for the menu's strip
    Message toast_, badge_;
    int64_t toast_until_ns_ = 0, badge_drawn_ns_ = 0, done_ns_ = 0, stats_drawn_ns_ = 0;
    std::shared_ptr<const VideoCore::OverlayPicture> quiet_page_, quiet_shown_;
    QSize quiet_size_;
    QSize size_before_, least_before_, small_; ///< the window's, while Small has it
    bool quiet_ = false; ///< the headset has the game
    Played played_ = Played::Unknown;
    std::unique_ptr<FrameXr::Menu::Kit> kit_;
    float kit_scale_ = 0.0f;
};

Host* g_host = nullptr; ///< GUI thread
bool g_on = false;

template <typename F>
void OnGui(F&& f) {
    if (auto* app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(
            app,
            [f = std::forward<F>(f)] {
                if (g_host) {
                    f(*g_host);
                }
            },
            Qt::AutoConnection);
    }
}

void OnQtStart() {
    if (!g_on) {
        return; // a helper mode
    }
    auto* const application = QCoreApplication::instance();
    application->installEventFilter(new DialogFrame(application, &DialogScale));
    // Once the event loop runs: Qt's fonts are there, and the last filter gets events first.
    QTimer::singleShot(0, QCoreApplication::instance(), [] {
        auto* app = QCoreApplication::instance();
        AddFonts();
        g_host = new Host(app);
        app->installEventFilter(g_host);
        auto* const every_second = new QTimer(app);
        QObject::connect(every_second, &QTimer::timeout, app, &StateModsTick);
        every_second->start(1000);
        WatchRoom([] { OnGui([](Host&) { FrameTogetherChanged(); }); });
        QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] {
            Rooms::End();
            g_overlay.Show(nullptr);
            delete std::exchange(g_host, nullptr);
        });
    });
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void Install() {
    g_on = true;
    InstallStateMods();
    VideoCore::SetWindowOverlay(&g_overlay);
    namespace Pads = Input::FrameDesktopPads;
    Pads::SetFilter([](Pads::State& state, int64_t now_ns) {
        static PadGate<Settings::NativeButton::NumButtons> gate;
        const bool were = g_pads_were_ours.exchange(false);
        gate.Update(state.buttons, Settings::NativeButton::Start, were || g_pads_ours, now_ns);
        Play::DodgeOnPads(state);
    });
    // The others in a room can't wait: whoever stops loses the battle for all of them.
    Common::FrameWay::g_hooks.together = &InRoom;
    FrameXr::SetMenuMayPause([] { return !InRoom(); });
    FrameXr::SetStatesRefused([] {
        const bool room = InRoom();
        if (room) {
            FrameXr::ShowToastText("No Save States in a Room", FrameXr::ToastTime::Long); // draft
        }
        return room;
    });
    FrameXr::Input::g_pad_forward = [](bool asked) {
        if (asked) { // the gamepads are locked here
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [] { FrameFastForward(); }, Qt::QueuedConnection);
        }
        return !g_pads_ours && Common::FrameWay::g_now.way.load(std::memory_order_relaxed) ==
                                   Common::FrameWay::Way::Window;
    };
    // Each one holds the game up for a third of a second: a freeze in a battle with others.
    FrameXr::SetAutosaveRests(&InRoom);
    FrameXr::SetWindowMenu({
        .set_open = [](bool open) { OnGui([open](Host& host) { host.SetOpen(open); }); },
        .set_info =
            [](const std::string& title, const std::vector<FrameXr::MenuSaveSlot>& saves,
               bool per_game) { OnGui([=](Host& host) { host.SetInfo(title, saves, per_game); }); },
        .toast =
            [](const std::string& text, FrameXr::ToastTime time) {
                OnGui([=](Host& host) { host.ShowToast(text, time); });
            },
        .hide_toast =
            [](const std::string& text) { OnGui([=](Host& host) { host.HideToast(text); }); },
        .badge = [](const std::string& text,
                    float progress) { OnGui([=](Host& host) { host.SetBadge(text, progress); }); },
        .keyboard =
            [] {
                // Not from inside the panel: the menu asks while it goes through a press.
                QMetaObject::invokeMethod(
                    QCoreApplication::instance(),
                    [] {
                        if (g_host) {
                            g_host->OpenKeyboard();
                        }
                    },
                    Qt::QueuedConnection);
            },
    });
}

void AddFonts() {
    for (const char* font : {Look::Fonts::kText500, Look::Fonts::kText600, Look::Fonts::kHead}) {
        QFontDatabase::addApplicationFontFromData(QByteArray::fromBase64(font));
    }
}

bool KeysFirst() {
    return g_keys_first;
}

bool PlaysWithKeys() {
    return g_plays_with_keys;
}

void Uninstall() {
    FrameXr::SetWindowMenu({});
    Common::FrameWay::g_hooks.together = nullptr;
    FrameXr::SetMenuMayPause(nullptr);
    FrameXr::SetStatesRefused(nullptr);
    FrameXr::SetAutosaveRests(nullptr);
    FrameXr::Input::g_pad_forward = nullptr;
    Input::FrameDesktopPads::SetFilter(nullptr);
    VideoCore::SetWindowOverlay(nullptr);
}

} // namespace UprisingVr::Window

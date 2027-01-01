// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Qt's thread: the picture's window. An event filter on the application, so the shared window code
// knows nothing of it.

#include <algorithm>
#include <cmath>
#include <vector>
#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>
#include <QWindow>
#include "citra_qt/bootmanager.h"
#include "citra_qt/citra_qt.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/frontend/framebuffer_layout.h"
#include "core/hle/service/hid/hid.h"
#include "frame_xr/input/devices.h"
#include "frame_xr/input/key_names.h"
#include "frame_xr/swkbd.h"
#include "uprising_vr/display/second_window.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/one_screen/aim/pointer_hold.h"
#include "uprising_vr/one_screen/aim/shared.h"
#include "uprising_vr/one_screen/hud/app.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/play/dodge.h"

namespace UprisingVr::Aim {

namespace {

using FrameXr::Input::MouseInput;
namespace Devices = FrameXr::Input::Devices;

constexpr int kTickMs = 20;
constexpr int64_t kStaleNs = 200'000'000;
/// After a touch's click, so the game sees the stylus lifted before it's held in the middle.
constexpr int kTouchOver = 6;
/// The focus is there this long before the mouse is taken, in ticks: a click into the window brings
/// the focus first and the press after it, and that press may be one on a power.
constexpr int kFocusSettles = 3;
/// A notch of the wheel is a press this long, then a pause, in ticks: the game looks 30 times a
/// second.
constexpr int kNotchDown = 4, kNotchUp = 3, kNotchesKept = 4;

GRenderWindow* FindWindow() {
    for (QWidget* widget : QApplication::allWidgets()) {
        auto* window = qobject_cast<GRenderWindow*>(widget);
        if (window && window->isVisible() && !window->isSecondary()) {
            return window;
        }
    }
    return nullptr;
}

class Window final : public QObject {
public:
    explicit Window(QObject* parent) : QObject(parent) {
        auto* timer = new QTimer(this);
        QObject::connect(timer, &QTimer::timeout, this, [this] { Tick(); });
        timer->start(kTickMs);
    }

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
        const auto* widget = qobject_cast<QWidget*>(object);
        if (!window_ || !widget || !seen_.window || !Fresh()) {
            return false;
        }
        const bool key = event->type() == QEvent::ShortcutOverride ||
                         event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease;
        if (!Ours(widget) && !(key && Display::InSecondWindow(widget))) {
            return false;
        }
        switch (event->type()) {
        case QEvent::ShortcutOverride:
            if (TakesKey(static_cast<QKeyEvent*>(event))) {
                event->accept(); // the key, not the shortcut (Esc leaves the full screen)
                return true;
            }
            return false;
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            return Key(static_cast<QKeyEvent*>(event), event->type() == QEvent::KeyPress);
        case QEvent::Wheel:
            return Wheel(static_cast<QWheelEvent*>(event));
        default:
            return Mouse(static_cast<QMouseEvent*>(event));
        }
    }

private:
    /// The picture's; anything of its window while the pointer is held there, unseen.
    bool Ours(const QWidget* widget) const {
        return widget == window_ || window_->isAncestorOf(widget) ||
               (hold_ && holds_ && widget->window() == window_->window());
    }

    bool Fresh() const {
        return seen_.at_ns != 0 && NowNs() - seen_.at_ns < kStaleNs;
    }

    static int CodeOf(const QKeyEvent* event) {
        const int code = Platform::KeyCode(event->nativeScanCode());
        return code < FrameXr::Input::kNumKeys ? code : 0;
    }

    bool TakesKey(const QKeyEvent* event) const {
        const int code = CodeOf(event), dodge = DodgeKey(key_map_);
        const bool dodges = code != 0 && code == dodge && Common::FrameWay::PlaysOnScreen();
        auto with = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        if (dodges || keys_[static_cast<std::size_t>(dodge)]) {
            with &= ~Qt::ControlModifier; // Ctrl is the game's: its other keys go on beside it
        }
        return with == Qt::NoModifier && (dodges || Uses(key_map_, code));
    }

    bool Key(const QKeyEvent* event, bool down) {
        const int code = CodeOf(event);
        if (code == 0 || (down ? !TakesKey(event) : !keys_[static_cast<std::size_t>(code)])) {
            return false;
        }
        if (event->isAutoRepeat()) {
            return true;
        }
        keys_[static_cast<std::size_t>(code)] = down;
        if (down && code == DodgeKey(key_map_)) {
            Play::DodgeOnKey();
            return true;
        }
        if (down && code == FrameXr::Input::Key::Esc && seen_.battle && !seen_.paused) {
            capture_.LetGo();
            Follow();
        }
        Send();
        return true;
    }

    /// Where a point of the window is in the picture, shares of it; `clear`: a click there
    /// touches nothing, not the bottom screen's corner and not its parts in the picture (hud/).
    Vec2 InPicture(QPointF at, bool* inside = nullptr, bool* clear = nullptr) const {
        const auto [x, y] = window_->ScaleTouch(at);
        const auto& layout = window_->GetFramebufferLayout();
        const auto& top = layout.top_screen;
        const auto& bottom = layout.bottom_screen;
        const auto in = [x = x, y = y](const auto& r) {
            return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
        };
        if (inside) {
            *inside = in(top);
        }
        if (clear) {
            const auto touch = Layout::g_app_touch.load(std::memory_order_acquire);
            *clear = layout.bottom_screen_enabled
                         ? !in(bottom)
                         : !(touch && touch(layout, x, y, false).has_value());
        }
        const auto share = [](float v, float from, float to) {
            return std::clamp((v - from) / std::max(to - from, 1.0f), 0.0f, 1.0f);
        };
        return {share(static_cast<float>(x), static_cast<float>(top.left),
                      static_cast<float>(top.right)),
                share(static_cast<float>(y), static_cast<float>(top.top),
                      static_cast<float>(top.bottom))};
    }

    bool Looks() const {
        return looks_;
    }

    bool Mouse(const QMouseEvent* event) {
        const QPointF at = window_->mapFromGlobal(event->globalPosition());
        const int input = event->button() == Qt::LeftButton      ? int(MouseInput::LeftClick)
                          : event->button() == Qt::RightButton   ? int(MouseInput::RightClick)
                          : event->button() == Qt::MiddleButton  ? int(MouseInput::MiddleClick)
                          : event->button() == Qt::BackButton    ? int(MouseInput::Back)
                          : event->button() == Qt::ForwardButton ? int(MouseInput::Forward)
                                                                 : -1;
        if (event->type() == QEvent::MouseMove) {
            if (!capture_.on()) {
                return back_ != 0;
            }
            Moved(at);
            return true;
        }
        if (input < 0) {
            return capture_.on();
        }
        const uint32_t bit = 1u << input;
        if (event->type() == QEvent::MouseButtonRelease) {
            if ((back_ & bit) != 0) {
                back_ &= ~bit;
                return true;
            }
            if (!mouse_[static_cast<std::size_t>(input)]) {
                return false; // a touch's end
            }
            mouse_[static_cast<std::size_t>(input)] = false;
            Send();
            return true;
        }
        if (capture_.on()) {
            mouse_[static_cast<std::size_t>(input)] = true;
            Send();
            return true;
        }
        // A click in the picture takes the mouse back and does nothing else.
        bool inside = false, clear = false;
        InPicture(at, &inside, &clear);
        if (!seen_.battle || !seen_.aims || seen_.paused || !inside || !clear) {
            touch_ticks_ = kTouchOver;
            return false;
        }
        back_ |= bit;
        capture_.Click();
        Follow();
        return true;
    }

    void Look(Vec2 by) {
        Shared& shared = TheShared();
        std::scoped_lock lock{shared.mutex};
        shared.look.x += by.x;
        shared.look.y += by.y;
    }

    void Moved(QPointF at) {
        Shared& shared = TheShared();
        const Vec2 here{static_cast<float>(at.x()), static_cast<float>(at.y())};
        const Vec2 size{static_cast<float>(window_->width()),
                        static_cast<float>(window_->height())};
        if (!Looks()) {
            {
                std::scoped_lock lock{shared.mutex};
                shared.pointer = InPicture(at);
            }
            const Vec2 kept{std::clamp(here.x, 0.0f, size.x - 1.0f),
                            std::clamp(here.y, 0.0f, size.y - 1.0f)};
            if (!hold_ && !(kept == here)) {
                QCursor::setPos(window_->mapToGlobal(QPointF(kept.x, kept.y)).toPoint());
            }
            return;
        }
        if (hold_) {
            return; // its movement comes on its own
        }
        const Vec2 middle{std::floor(size.x / 2.0f), std::floor(size.y / 2.0f)};
        const LookMouse::Moved moved = look_.Move(here, middle, size);
        Look(moved.by);
        if (moved.warp) {
            QCursor::setPos(window_->mapToGlobal(QPointF(middle.x, middle.y)).toPoint());
        }
    }

    /// A menu of the game's in its picture, and how its list goes: the chapters are side by side.
    static List InMenu() {
        const int page = Common::FrameWay::OnView().page;
        constexpr int kChapters = 1;
        return page == Common::FrameWay::kNoPage ? List::None
               : page == kChapters               ? List::Across
                                                 : List::Down;
    }

    bool Wheel(const QWheelEvent* event) {
        if (!capture_.on() && InMenu() == List::None) {
            return false;
        }
        wheel_rest_ += event->angleDelta().y();
        while (std::abs(wheel_rest_) >= QWheelEvent::DefaultDeltasPerStep) {
            const int way = wheel_rest_ > 0 ? 1 : -1;
            wheel_rest_ -= way * QWheelEvent::DefaultDeltasPerStep;
            notches_ = std::clamp(notches_ + way, -kNotchesKept, kNotchesKept);
        }
        return true;
    }

    void TickWheel() {
        auto& up = mouse_[static_cast<std::size_t>(MouseInput::WheelUp)];
        auto& down = mouse_[static_cast<std::size_t>(MouseInput::WheelDown)];
        if (notch_ticks_ > 0 && --notch_ticks_ == kNotchUp) {
            up = down = false;
            Send();
        }
        if (notch_ticks_ == 0 && notches_ != 0) {
            (notches_ > 0 ? up : down) = true;
            notches_ += notches_ > 0 ? -1 : 1;
            notch_ticks_ = kNotchDown + kNotchUp;
            Send();
        }
    }

    void Tick() {
        {
            Shared& shared = TheShared();
            std::scoped_lock lock{shared.mutex};
            seen_ = shared.seen;
        }
        if (!window_ || !window_->isVisible()) {
            window_ = FindWindow();
        }
        if (++map_ticks_ >= 25) { // Edit Controls changed them
            map_ticks_ = 0;
            key_map_ = KeysFrom(Devices::GetMapping("keyboard"));
            mouse_map_ = MouseFrom(Devices::GetMapping("mouse"));
        }
        const bool look = seen_.where == Where::Land && ValuesNow().land_mouse == 0;
        if (look != looks_) {
            looks_ = look;
            StartLook();
        }
        if (touch_ticks_ > 0 && QApplication::mouseButtons() == Qt::NoButton && !Hud::Tapping()) {
            --touch_ticks_;
        }
        const bool focus = Focus(), keys = focus || KeysFromSecond();
        focus_ticks_ = focus ? std::min(focus_ticks_ + 1, kFocusSettles) : 0;
        Follow();
        if (!keys || !seen_.window || !Fresh()) {
            if (!(keys_ == KeysHeld{}) || !(mouse_ == MouseHeld{})) {
                LetGoOfAll();
            }
            back_ = 0;
        }
        if (hold_ && holds_ && window_) {
            Hold(); // looking or not, and the window can be made anew
        }
        TickWheel();
        Send(); // Esc is another button in a menu than in a battle
    }

    bool Focus() const {
        return window_ && window_->window()->isActiveWindow() && NothingOver();
    }

    /// The keys are the game's in the bottom screen's window too, the mouse isn't.
    bool KeysFromSecond() const {
        return Display::InSecondWindow(QApplication::activeWindow()) && NothingOver();
    }

    static bool NothingOver() {
        return !FrameMenuOpen() && !FrameXr::GameKeyboardOpen() &&
               !QApplication::activeModalWidget() && !QApplication::activePopupWidget();
    }

    /// The compositor's hold, on the window's own surface: some know no other. The picture is a
    /// surface on top of it that must not take the mouse then; Qt finds the widget either way.
    void Hold() {
        QWindow* const top = window_->window()->windowHandle();
        for (const QWidget* widget : window_->findChildren<QWidget*>()) {
            QWindow* const part = widget->windowHandle();
            if (part && part != top && !(part->flags() & Qt::WindowTransparentForInput)) {
                part->setFlag(Qt::WindowTransparentForInput);
                let_through_.emplace_back(part);
            }
        }
        hold_->Hold(looks_ ? PointerHold::Kind::Lock : PointerHold::Kind::Keep, top);
    }

    /// The picture takes the mouse again: pointing at a menu's parts needs its moves.
    void EndHold() {
        hold_->LetGo();
        for (const QPointer<QWindow>& part : let_through_) {
            if (part) {
                part->setFlag(Qt::WindowTransparentForInput, false);
            }
        }
        let_through_.clear();
    }

    void StartLook() {
        if (window_) {
            const QPointF at = window_->mapFromGlobal(QPointF(QCursor::pos()));
            look_.Start({static_cast<float>(at.x()), static_cast<float>(at.y())});
        }
    }

    /// The capture as the game, the window and the player have it now.
    void Follow() {
        const bool on =
            capture_.Update({.window = window_ && seen_.window && seen_.aims,
                             .focus = focus_ticks_ >= kFocusSettles && Focus() && touch_ticks_ == 0,
                             .battle = seen_.battle,
                             .paused = seen_.paused,
                             .running = Fresh()});
        if (on == holds_) {
            return;
        }
        holds_ = on;
        {
            Shared& shared = TheShared();
            std::scoped_lock lock{shared.mutex};
            shared.captured = on;
            shared.look = {};
            shared.pointer.reset();
        }
        LOG_INFO(Frontend, "aim: the mouse is {}", on ? "the game's" : "free");
        if (on) {
            if (!asked_) {
                asked_ = true;
                hold_ = PointerHold::Create([this](Vec2 by) {
                    if (holds_ && looks_) {
                        Look(by);
                    }
                });
            }
            QApplication::setOverrideCursor(Qt::BlankCursor);
            if (!hold_) {
                window_->grabMouse();
            }
            StartLook();
            return;
        }
        if (hold_) {
            EndHold();
        } else if (window_) {
            window_->releaseMouse();
        }
        QApplication::restoreOverrideCursor();
        mouse_ = {};
        notches_ = notch_ticks_ = 0;
        wheel_rest_ = 0;
        Send();
    }

    void LetGoOfAll() {
        keys_ = {};
        mouse_ = {};
        notches_ = notch_ticks_ = 0;
        Send();
    }

    /// To the game, beside whatever a gamepad does.
    void Send() {
        Pressed pressed = Press(keys_, key_map_, mouse_, mouse_map_, seen_.battle,
                                capture_.on() ? List::None : InMenu());
        Play::DodgeLean(pressed.circle.x, pressed.circle.y);
        // Not while a button is a tap elsewhere (hud/power_tap.h TabButton).
        pressed.stylus = capture_.on() && seen_.where != Where::Nowhere && !Hud::Tapping();
        const std::unique_lock console{Common::FrameWay::g_console, std::try_to_lock};
        Core::System& system = Core::System::GetInstance();
        if (!console || !system.IsPoweredOn()) {
            return; // a state is loaded: the next Tick
        }
        const auto hid = Service::HID::GetModule(system);
        if (!hid || !told_.Due(pressed, hid)) {
            return;
        }
        constexpr float kCircle = 0x9A; // hid.cpp's most
        Service::HID::Module::InputOverride input;
        input.buttons = pressed.buttons;
        input.circle_pad_set = !(pressed.circle == Vec2{});
        input.circle_pad_x = static_cast<s16>(std::lround(pressed.circle.x * kCircle));
        input.circle_pad_y = static_cast<s16>(std::lround(pressed.circle.y * kCircle));
        input.touch_pressed = pressed.stylus;
        input.touch_x = 160;
        input.touch_y = 120;
        hid->SetInputOverride(input);
    }

    QPointer<GRenderWindow> window_;
    std::vector<QPointer<QWindow>> let_through_; ///< the picture's surfaces, during a hold
    Seen seen_;
    GamepadMapping key_map_ = DefaultKeys(), mouse_map_ = DefaultMouse();
    int map_ticks_ = 0;
    KeysHeld keys_{};
    MouseHeld mouse_{};
    uint32_t back_ = 0; ///< buttons whose press took the mouse back
    Told told_;
    Capture capture_;
    bool holds_ = false, looks_ = false;
    int touch_ticks_ = 0; ///< a click that touches: the mouse isn't taken till it's over
    int focus_ticks_ = 0;
    LookMouse look_;
    std::unique_ptr<PointerHold> hold_; ///< Wayland's; none: the pointer is moved back
    bool asked_ = false;
    int wheel_rest_ = 0, notches_ = 0, notch_ticks_ = 0;
};

} // namespace

void StartWindow() {
    auto* app = QCoreApplication::instance();
    app->installEventFilter(new Window(app));
}

} // namespace UprisingVr::Aim

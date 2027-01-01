// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <mutex>
#include <QCoreApplication>
#include <QMouseEvent>
#include "citra_qt/bootmanager.h"
#include "core/frontend/framebuffer_layout.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/hud/app.h"
#include "uprising_vr/one_screen/menus/app.h"
#include "uprising_vr/one_screen/menus/pages.h"
#include "uprising_vr/one_screen/menus/pointer.h"
#include "video_core/kiu_menu.h"

namespace UprisingVr::Menus {

namespace {

namespace FrameWay = Common::FrameWay;
namespace KM = VideoCore::KiuMenu;

/// How far a press may move and still be a click. A pixel is about 0.12 degrees of the
/// big screen, 1 m high and 2 m away.
constexpr float kHandRests = 10.0f, kMouseRests = 3.0f;

std::mutex g_mutex;
Pointer::In g_at; ///< what is pointed at

/// What a press belongs to: the panel in Angel's Aim's view has the pause's pages too.
int PageNow(const FrameWay::Picture& picture) {
    return KM::g_live.Panel() ? KM::g_live.page.load(std::memory_order_relaxed) : picture.page;
}

/// Emulation thread, each time the game's screen is read.
void OnTouch(float& x, float& y, bool& pressed) {
    static Pointer pointer;
    static bool up = false;
    static HeldOver held_over;
    // Under our own menu the game gets nothing, nor what began there as it closes.
    const bool menu = KM::g_live.On() && !FrameWay::g_menu_open.load(std::memory_order_relaxed);
    pressed = !held_over.Update(menu, pressed) && pressed;
    if (!menu) {
        if (up) {
            up = false;
            pointer = {};
            const std::scoped_lock lock{g_mutex};
            g_at = {};
        }
        Hud::OnTouch(x, y, pressed);
        Aim::HoldStylus(x, y, pressed);
        return;
    }
    up = true;
    if (Hud::SelectTaps(x, y, pressed)) {
        pointer = {};
        return;
    }
    Pointer::In in;
    {
        const std::scoped_lock lock{g_mutex};
        in = g_at;
    }
    in.page = PageNow(FrameWay::OnView());
    in.touch = {x, y, pressed};
    in.outlined = KM::g_live.outlined.load(std::memory_order_relaxed);
    // Files: nothing is picked while a book still moves. Down to down 0.35 s was too soon, 0.45 not.
    in.settles = in.page == 2 ? 110 : 0;
    const Touch out = pointer.Update(in);
    x = out.x;
    y = out.y;
    pressed = out.pressed;
}

/// GUI thread: the mouse over the window without a button.
class Hover : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object, QEvent* event) override {
        if (event->type() == QEvent::MouseMove &&
            (KM::g_live.OnOneScreen() ||
             VideoCore::KiuHud2::g_live.film.load(std::memory_order_relaxed))) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            auto* window = qobject_cast<GRenderWindow*>(object);
            for (QObject* o = object; !window && o; o = o->parent()) {
                window = qobject_cast<GRenderWindow*>(o);
            }
            const auto touch = Layout::g_app_touch.load(std::memory_order_acquire);
            if (window && touch && mouse->buttons() == Qt::NoButton) {
                const auto [x, y] =
                    window->ScaleTouch(window->mapFromGlobal(mouse->globalPosition()));
                touch(window->GetFramebufferLayout(), x, y, false);
            }
        }
        if (event->type() == QEvent::Leave) {
            KM::g_live.PointAt(std::nullopt);
        }
        return QObject::eventFilter(object, event);
    }
};

} // namespace

bool Point(float& u, float& v, bool held) {
    uint32_t id = 0;
    const FrameWay::Picture picture = FrameWay::OnView();
    const int page = PageNow(picture);
    const float laid = KM::g_live.Wide();
    if (picture.battle && picture.wide < laid &&
        !KM::g_live.Panel()) { // in a narrow battle's middle
        v = 0.5f + (v - 0.5f) * laid / picture.wide;
    }
    const bool mouse = FrameWay::g_now.way.load(std::memory_order_relaxed) == FrameWay::Way::Window;
    const auto at = TouchAt(u * KM::kTopWide * laid, v * KM::kHigh, held, &id,
                            mouse ? kMouseRests : kHandRests);
    if (at) {
        u = at->first;
        v = at->second;
    }
    if (!held) {
        const std::scoped_lock lock{g_mutex};
        g_at.of = page;
        g_at.under = id;
        g_at.x = at ? u : 0.0f;
        g_at.y = at ? v : 0.0f;
    }
    KM::g_live.PointAt(at ? std::optional{KM::Point{u * KM::kBottomWide, v * KM::kHigh}}
                          : std::nullopt,
                       mouse, KM::Live::Clock::now());
    return at.has_value();
}

void Install() {
    FrameXr::Kiu::Scene::g_lay.store(&Lay, std::memory_order_release);
    FrameWay::g_hooks.touch.store(&OnTouch, std::memory_order_release);
    FrameWay::g_hooks.buttons.store(&Hud::OnButtons, std::memory_order_release);
}

void Uninstall() {
    FrameWay::g_hooks.buttons.store(nullptr);
    FrameWay::g_hooks.touch.store(nullptr);
    FrameXr::Kiu::Scene::g_lay.store(nullptr);
}

namespace {
void OnQtStart() {
    auto* app = QCoreApplication::instance();
    app->installEventFilter(new Hover(app));
}
} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

} // namespace UprisingVr::Menus

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <QApplication>
#include <QCloseEvent>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include "citra_qt/bootmanager.h"
#include "citra_qt/citra_qt.h"
#include "citra_qt/uisettings.h"
#include "common/frame_flat.h"
#include "common/logging/log.h"
#include "core/core.h"
#include "uprising_vr/display/second_window.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/one_screen/ways/app.h"

namespace UprisingVr::Display {

namespace {

using Settings::SecondWindow;

constexpr int kAgainMs = 20;

std::atomic<bool> g_wanted{false}, g_asked{false};
bool g_waits = false; ///< GUI thread: Reconcile comes again

void Reconcile();

void Again() {
    if (!g_waits) {
        g_waits = true;
        QTimer::singleShot(kAgainMs, QCoreApplication::instance(), [] {
            g_waits = false;
            Reconcile();
        });
    }
}

/// Closed by the player, however far it has come: both screens are in the one window again.
class Closing final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object, QEvent* event) override {
        if (event->type() != QEvent::Close || !event->spontaneous()) {
            return QObject::eventFilter(object, event);
        }
        event->ignore();
        if (g_screens == static_cast<uint32_t>(Screens::SeparateWindows)) {
            g_screens = static_cast<uint32_t>(Screens::Corner);
        }
        Ways::Changed();
        return true;
    }
};

GRenderWindow* Second() {
    static QPointer<GRenderWindow> second;
    if (!second) {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            auto* window = qobject_cast<GRenderWindow*>(widget);
            if (window && window->isSecondary()) {
                second = window;
                window->installEventFilter(new Closing(window));
            } else if (auto* main = qobject_cast<GMainWindow*>(widget)) {
                // The game's end hides it, before the settings are anyone else's.
                QObject::connect(main, &GMainWindow::EmulationStopping, main, [] {
                    g_wanted = false;
                    Settings::frame_second_window = SecondWindow::Hidden;
                });
            }
        }
    }
    return second;
}

/// GUI thread. The window is there before Vulkan draws into it, and until after.
void Reconcile() {
    GRenderWindow* const window = Second();
    if (!window) {
        return;
    }
    const bool running = Core::System::GetInstance().IsPoweredOn();
    const bool wanted = g_wanted && running;
    if (wanted == (Settings::frame_second_window == SecondWindow::Shown)) {
        if (!wanted && window->isVisible()) {
            if (running && Settings::frame_second_window_drawn) {
                Again();
                return;
            }
            UISettings::values.secondarywindow_geometry = window->saveGeometry();
            window->hide();
            LOG_INFO(Frontend, "display: one window");
        }
        return;
    }
    if (!wanted) {
        Settings::frame_second_window = SecondWindow::Hidden;
        if (running) {
            Ways::Changed();
        }
        Again();
        return;
    }
    if (!window->isVisible()) {
        QWidget* const before = QApplication::activeWindow();
        const QByteArray& place = UISettings::values.secondarywindow_geometry;
        if (place.isEmpty()) {
            window->resize(640, 480);
        } else {
            window->restoreGeometry(place);
        }
        window->show();
        if (before) {
            before->activateWindow();
        }
    }
    if (!window->windowHandle() || !window->windowHandle()->isExposed()) {
        Again();
        return;
    }
    window->RefreshWindowInfo();
    Settings::frame_second_window = SecondWindow::Shown;
    LOG_INFO(Frontend, "display: the bottom screen has a window of its own");
    Ways::Changed();
}

} // namespace

void InstallSecondWindow() {
    Settings::frame_second_window = SecondWindow::Hidden;
}

void WantSecondWindow(bool wanted) {
    g_wanted = wanted;
    if (wanted != (Settings::frame_second_window == SecondWindow::Shown) &&
        !g_asked.exchange(true)) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [] {
                g_asked = false;
                Reconcile();
            },
            Qt::QueuedConnection);
    }
}

bool InSecondWindow(const QWidget* widget) {
    const auto* const window =
        widget ? qobject_cast<const GRenderWindow*>(widget->window()) : nullptr;
    return window && window->isSecondary();
}

} // namespace UprisingVr::Display

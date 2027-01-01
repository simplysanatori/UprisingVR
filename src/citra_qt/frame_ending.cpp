// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <memory>
#include <utility>

#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QThread>
#include <QTimer>

#include "citra_qt/frame_ending.h"
#include "common/logging/log.h"

namespace FrameEnding {

namespace {

bool g_ending = false;

// exec() of a dialog or a menu runs in the app's own loop (level 1), or in another one's.
bool SomethingAsks() {
    return QThread::currentThread()->loopLevel() > 1;
}

void CancelOne() {
    QWidget* open = QApplication::activePopupWidget();
    if (!open) {
        open = QApplication::activeModalWidget();
    }
    if (!open) {
        return;
    }
    LOG_INFO(Frontend, "ending: {} is open, cancelled", open->metaObject()->className());
    if (auto* box = qobject_cast<QMessageBox*>(open)) {
        box->close(); // as its Cancel or No; one without those doesn't close
        if (box->isVisible()) {
            box->reject();
        }
    } else if (auto* dialog = qobject_cast<QDialog*>(open)) {
        dialog->reject();
    } else {
        open->close();
    }
}

// The question may be the last window that shows (in VR the main one doesn't): Qt would quit as it
// closes, before `then` has stopped the game and saved.
struct NoQuitMeanwhile {
    NoQuitMeanwhile() {
        if (waits++ == 0) {
            before = QGuiApplication::quitOnLastWindowClosed();
            QGuiApplication::setQuitOnLastWindowClosed(false);
        }
    }
    ~NoQuitMeanwhile() {
        if (--waits == 0) {
            QGuiApplication::setQuitOnLastWindowClosed(before);
        }
    }
    NoQuitMeanwhile(const NoQuitMeanwhile&) = delete;
    NoQuitMeanwhile& operator=(const NoQuitMeanwhile&) = delete;
    static inline int waits = 0;
    static inline bool before = true;
};

struct Wait {
    std::function<void()> then;
    int limit_ms;
    QElapsedTimer time{};
    NoQuitMeanwhile no_quit{};
};

void Step(QObject* context, const std::shared_ptr<Wait>& wait) {
    if (SomethingAsks()) {
        if (wait->time.elapsed() < wait->limit_ms) {
            CancelOne();
            QTimer::singleShot(10, context, [context, wait] { Step(context, wait); });
            return;
        }
        LOG_WARNING(Frontend, "ending: a dialog is still open, going on without its answer");
    }
    std::exchange(wait->then, {})();
}

} // namespace

void WhenNothingAsks(QObject* context, std::function<void()> then, int limit_ms) {
    const std::shared_ptr<Wait> wait{new Wait{.then = std::move(then), .limit_ms = limit_ms}};
    wait->time.start();
    Step(context, wait);
}

void End() {
    if (std::exchange(g_ending, true)) {
        return;
    }
    // Again and again: exit() does nothing before the loop runs (a stop while the app starts).
    auto* timer = new QTimer(QCoreApplication::instance());
    QObject::connect(timer, &QTimer::timeout, timer, [] { QCoreApplication::exit(0); });
    timer->start(0);
}

bool Ending() {
    return g_ending;
}

} // namespace FrameEnding

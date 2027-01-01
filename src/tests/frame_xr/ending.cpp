// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: the app's end while questions are open (citra_qt/frame_ending.h). What asked must be
// through, with "no", before the end takes the window and the game away. On Qt's offscreen
// platform.

#include <memory>
#include <string>

#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QMessageBox>
#include <QThread>
#include <QTimer>
#include <catch2/catch_test_macros.hpp>

#include "citra_qt/frame_ending.h"

namespace {

QApplication& App() {
    static int argc = 1;
    static char arg0[] = "frame_qt_tests";
    static char* argv[] = {arg0, nullptr};
    if (auto* app = qobject_cast<QApplication*>(QApplication::instance())) {
        return *app;
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");
    return *new QApplication(argc, argv); // (kept to the end, as in offscreen_modal.cpp)
}

/// Runs the app's loop with `ask` in it; 100 ms later the end is asked for. What happened, in
/// order.
template <typename Ask>
std::string EndWhile(Ask ask, int limit_ms = 2000) {
    App();
    std::string log;
    QObject window;
    QTimer::singleShot(0, &window, [&] {
        ask(log);
        log += "through ";
    });
    QTimer::singleShot(100, &window, [&] {
        FrameEnding::WhenNothingAsks(
            &window,
            [&] {
                log += "end ";
                QCoreApplication::exit(0);
            },
            limit_ms);
    });
    QTimer::singleShot(5000, &window, [&] {
        log += "too late ";
        QCoreApplication::exit(1);
    });
    QApplication::exec();
    QCoreApplication::removePostedEvents(&App(), QEvent::Quit); // not for the next test
    return log;
}

} // namespace

TEST_CASE("The end waits for the code that asked, which gets a no", "[frame_xr][ending]") {
    CHECK(EndWhile([](std::string&) {}) == "through end ");
    CHECK(EndWhile([](std::string& log) {
              const auto answer =
                  QMessageBox::question(nullptr, "", "Stop?", QMessageBox::Yes | QMessageBox::No);
              log += answer == QMessageBox::No ? "no " : "something else ";
          }) == "no through end ");
    CHECK(EndWhile([](std::string& log) {
              bool ok = true;
              QInputDialog::getText(nullptr, "", "Name", QLineEdit::Normal, "Pit", &ok);
              log += ok ? "ok " : "cancelled ";
          }) == "cancelled through end ");
}

TEST_CASE("A question that is closed for the player has no answer", "[frame_xr][ending]") {
    // As the switch to VR closes them: neither Yes nor No, so only Yes may count as yes.
    App();
    auto answer = QMessageBox::Yes;
    QTimer::singleShot(0, [&] {
        answer = QMessageBox::question(nullptr, "", "Reset?", QMessageBox::Yes | QMessageBox::No);
        QCoreApplication::exit(0);
    });
    QTimer::singleShot(50, [] {
        if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            box->reject();
        }
    });
    QApplication::exec();
    QCoreApplication::removePostedEvents(&App(), QEvent::Quit);
    CHECK(answer != QMessageBox::Yes);
    CHECK(answer != QMessageBox::No);
}

TEST_CASE("The end goes through a question on a dialog, and one asked after another",
          "[frame_xr][ending]") {
    CHECK(EndWhile([](std::string& log) {
              QDialog settings;
              QTimer::singleShot(0, &settings, [&] {
                  QMessageBox::warning(&settings, "", "Reset?");
                  log += "question ";
              });
              settings.exec();
              log += "settings ";
              QMessageBox::information(nullptr, "", "One more");
              log += "next ";
          }) == "question settings next through end ");
}

TEST_CASE("The end can wait for the game's thread, which waits for a dialog",
          "[frame_xr][ending]") {
    // The game's keyboard and Mii choice (applets/swkbd.cpp): the game's thread asks for the dialog
    // and stands still until it's answered. Stopping the game waits for that thread.
    App();
    QObject window;
    bool stopped = false;
    std::unique_ptr<QThread> game{QThread::create([&] {
        QMetaObject::invokeMethod(&window, [] { QDialog().exec(); }, Qt::BlockingQueuedConnection);
    })};
    game->start();
    QTimer::singleShot(100, &window, [&] {
        FrameEnding::WhenNothingAsks(&window, [&] {
            stopped = game->wait(2000);
            QCoreApplication::exit(0);
        });
    });
    QApplication::exec();
    QCoreApplication::removePostedEvents(&App(), QEvent::Quit);
    CHECK(stopped);
    game->wait();
}

TEST_CASE("A dialog that can't be cancelled doesn't keep the app open", "[frame_xr][ending]") {
    struct Stubborn : QDialog {
        void reject() override {}
    };
    QElapsedTimer time;
    time.start();
    CHECK(EndWhile([](std::string&) { Stubborn().exec(); }, 300) == "end through ");
    CHECK(time.elapsed() < 2000);
}

TEST_CASE("Nothing runs for a window that is gone", "[frame_xr][ending]") {
    App();
    bool ran = false;
    auto* window = new QObject;
    QTimer::singleShot(0, [&] { QMessageBox::question(nullptr, "", "Stop?"); });
    QTimer::singleShot(50, [&] {
        FrameEnding::WhenNothingAsks(window, [&] { ran = true; });
        delete window;
    });
    QTimer::singleShot(200, [] { QCoreApplication::exit(0); });
    QApplication::exec();
    QCoreApplication::removePostedEvents(&App(), QEvent::Quit);
    CHECK_FALSE(ran);
    CHECK(QGuiApplication::quitOnLastWindowClosed()); // as it was
}

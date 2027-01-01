// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/raise.h"

#include <cstdint>
#include <memory>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QWindow>

#include "citra_qt/frame_ending.h"
#include "frame_xr/frame_xr.h"
#include "uprising_vr/instance_lock.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace UprisingVr {

namespace {

constexpr int kConnectMs = 1000, kAnswerMs = 3000, kSettleMs = 500, kRetryMs = 250;

QString g_name;
RaiseWindow g_window;
QPointer<QLocalServer> g_server;

/// The same for both, short enough for a Unix socket's path.
QString NameFor(const std::string& user) {
    // FNV-1a: it only has to tell one folder from another.
    std::uint64_t hash = 0xcbf29ce484222325;
    for (const char c : user) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001b3;
    }
    const QString name = QStringLiteral("uprising-vr-") + QString::number(hash, 16);
#ifdef _WIN32
    return name;
#else
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return (runtime.isEmpty() ? QDir::tempPath() : runtime) + QLatin1Char('/') + name;
#endif
}

QWidget* MainWindow() {
    if (qobject_cast<QApplication*>(QCoreApplication::instance()) == nullptr ||
        FrameEnding::Ending()) { // "closing", the second start waits and takes over
        return nullptr;
    }
    QWidget* other = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (!widget->isVisible()) {
            continue;
        }
        if (qobject_cast<QMainWindow*>(widget) != nullptr) {
            return widget;
        }
        other = widget;
    }
    return other;
}

void Bring(const std::string& token) {
    QWidget* window = MainWindow();
    if (window == nullptr || FrameXr::VrShowing()) {
        return; // in VR a window coming up would only be in the way
    }
    if (!token.empty()) {
        qputenv("XDG_ACTIVATION_TOKEN", token.c_str()); // Qt's Wayland takes it from there
    }
    window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
    window->show();
    window->raise();
    window->activateWindow();
    if (QWidget* dialog = QApplication::activeModalWidget()) {
        dialog->raise();
        dialog->activateWindow();
    }
}

bool InFront() {
    return FrameXr::VrShowing() || QGuiApplication::applicationState() == Qt::ApplicationActive;
}

bool There() {
    return MainWindow() != nullptr;
}

void Reply(QLocalSocket* socket) {
    if (!socket->canReadLine()) {
        return;
    }
    const QByteArray line = socket->readLine().trimmed();
    if (!line.startsWith("raise")) {
        return;
    }
    if (!g_window.there()) {
        socket->write("closing\n");
        socket->flush();
        return;
    }
    g_window.bring(line.mid(6).toStdString());
    QTimer::singleShot(kSettleMs, socket, [socket] {
        socket->write(g_window.in_front() ? "front\n" : "behind\n");
        socket->flush();
    });
}

void Listen() {
    if (g_name.isEmpty() || !g_server.isNull()) {
        return;
    }
    g_server = new QLocalServer(QCoreApplication::instance());
    g_server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(g_name); // one a crash left: the lock says nobody else has it
    QObject::connect(g_server, &QLocalServer::newConnection, g_server, [] {
        while (QLocalSocket* socket = g_server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket] { Reply(socket); });
            socket->write(QByteArray::number(QCoreApplication::applicationPid()) + '\n');
            socket->flush();
        }
    });
    g_server->listen(g_name);
    // From here on nobody is asked to wait for an answer: the next start waits for the lock.
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, g_server,
                     &QLocalServer::close);
}

void OnQtStart() {
    Listen(); // nothing without ServeRaise: a helper mode, a second start
}

enum class Answer {
    Front,
    Behind,
    None, ///< nobody there, no window there, or nothing said
};

/// The next line, or "" when it doesn't come.
QByteArray ReadLine(QLocalSocket& socket) {
    QElapsedTimer time;
    time.start();
    while (!socket.canReadLine()) {
        const int left = kAnswerMs - static_cast<int>(time.elapsed());
        if (left <= 0 || !socket.waitForReadyRead(left)) {
            return {};
        }
    }
    return socket.readLine().trimmed();
}

/// Asks the copy that holds `user` to come forward.
Answer Ask(const std::string& user) {
    QLocalSocket socket;
    socket.connectToServer(NameFor(user));
    if (!socket.waitForConnected(kConnectMs)) {
        return Answer::None;
    }
    const QByteArray pid = ReadLine(socket);
    if (pid.isEmpty()) {
        return Answer::None; // no event loop there
    }
#ifdef _WIN32
    AllowSetForegroundWindow(static_cast<DWORD>(pid.toULong()));
#endif
    socket.write("raise " + qgetenv("XDG_ACTIVATION_TOKEN") + '\n');
    socket.waitForBytesWritten(kConnectMs);
    const QByteArray said = ReadLine(socket);
    return said == "front" ? Answer::Front : said == "behind" ? Answer::Behind : Answer::None;
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void ServeRaise(const std::string& user, RaiseWindow window) {
    g_name = NameFor(user);
    g_window = window.bring ? std::move(window)
                            : RaiseWindow{.bring = Bring, .in_front = InFront, .there = There};
    if (QCoreApplication::instance() != nullptr) {
        Listen();
    }
}

void StopServingRaise() {
    g_name.clear();
    delete g_server.data();
}

SecondStart TakeOrRaise(InstanceLock& lock, const std::string& user, int& argc, char** argv,
                        std::chrono::milliseconds wait) {
    const std::string path = user + "uprising-vr.lock";
    const auto end = std::chrono::steady_clock::now() + wait;
    std::unique_ptr<QCoreApplication> app;
    auto result = lock.Take(path, std::chrono::milliseconds{0});
    while (result == InstanceLock::Result::Busy) {
        if (!app && QCoreApplication::instance() == nullptr) {
            app = std::make_unique<QCoreApplication>(argc, argv);
        }
        if (const Answer answer = Ask(user); answer != Answer::None) {
            return answer == Answer::Front ? SecondStart::Front : SecondStart::Behind;
        }
        if (std::chrono::steady_clock::now() >= end) {
            return SecondStart::Behind;
        }
        result = lock.Take(path, std::chrono::milliseconds{kRetryMs});
    }
    return result == InstanceLock::Result::Taken ? SecondStart::Ours : SecondStart::NoLock;
}

} // namespace UprisingVr

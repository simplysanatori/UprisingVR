// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/start_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <QApplication>
#include <QEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMainWindow>
#include <QPainter>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include "common/logging/log.h"
#include "uprising_vr/launcher/problem_page.h"
#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/standalone.h"
#include "uprising_vr/window/host.h"

namespace UprisingVr {

namespace {

StartFlow* g_flow = nullptr;

constexpr float kWide = 620.0f, kRim = 4.0f, kRadius = 17.0f; ///< dp, as the menu's dialogs

/// The menu's colours (look/colours.h) and sizes, `s` pixels a dp.
QString SheetFor(float s) {
    const auto px = [s](float dp) { return QString::number(std::lround(dp * s)); };
    return QStringLiteral(
               "QLabel { color: #3A3966; background: transparent; font-size: %1px;"
               " font-family: 'Uprising Text Medium', 'Uprising Text', 'Montserrat', sans-serif; }"
               "QLabel#Title { font-family: 'Uprising Head'; font-size: %2px; color: #0A0807; }"
               "QPushButton { color: #6B4E2E; background: #F8F3E5; outline: none;"
               " border: %3px solid #C7A786; border-radius: %4px; font-size: %1px;"
               " font-family: 'Uprising Text Medium', 'Uprising Text', 'Montserrat', sans-serif;"
               " min-width: %5px; min-height: %6px; padding: %7px %8px; }"
               "QPushButton[main=\"true\"] { color: #0A0807; background: #FFAB87;"
               " border-color: #180F0F; }"
               "QPushButton:hover, QPushButton:focus { border-color: #F00000; }"
               "QProgressBar { background: #F8F3E5; border: %3px solid #C7A786;"
               " border-radius: %4px; min-height: %8px; max-height: %8px; }"
               "QProgressBar::chunk { background: #C24E2C; border-radius: %9px; }")
        .arg(px(18.0f), px(28.0f), px(3.0f), px(10.0f), px(110.0f), px(28.0f), px(4.0f), px(16.0f),
             px(6.0f));
}

/// The menu's dialog: yellowish paper in a black frame.
class Card final : public QWidget {
public:
    using QWidget::QWidget;
    float scale = 1.0f;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const double rim = std::max(2.0, static_cast<double>(kRim * scale));
        const double r = kRadius * scale - rim / 2;
        painter.setPen(QPen(QColor(Look::Colour::kInk), rim));
        painter.setBrush(QColor(Look::Colour::kDialog));
        painter.drawRoundedRect(QRectF(rect()).adjusted(rim / 2, rim / 2, -rim / 2, -rim / 2), r,
                                r);
    }
};

class StartPage final : public QWidget {
public:
    StartPage(QMainWindow* window_, StartFlow& flow_)
        : QWidget{window_}, window{window_}, flow{flow_} {
        Window::AddFonts();
        card = new Card(this);
        layout = new QVBoxLayout(card);
        title = new QLabel(card);
        title->setObjectName(QStringLiteral("Title"));
        title->setWordWrap(true);
        title->setAlignment(Qt::AlignCenter);
        layout->addWidget(title);
        text = new QLabel(card);
        text->setWordWrap(true);
        text->setAlignment(Qt::AlignCenter);
        text->setTextFormat(Qt::PlainText); // a file's name can be in it
        layout->addWidget(text);
        bar = new QProgressBar(card);
        bar->setTextVisible(false); // the title says it
        layout->addWidget(bar);
        buttons = new QHBoxLayout;
        layout->addLayout(buttons);

        timer.setInterval(100);
        connect(&timer, &QTimer::timeout, this, [this] { Tick(); });
        timer.start();
        window->installEventFilter(this);
        // The display or SteamVR can end the app without closing the window.
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { flow.WindowCloses(); });
        Cover();
        Update();
        show();
    }

protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if (object == window && event->type() == QEvent::Close) {
            flow.WindowCloses();
        }
        return false;
    }
    /// The menu's paper.
    void paintEvent(QPaintEvent*) override {
        QLinearGradient paper(0, 0, width(), height());
        paper.setColorAt(0.0, QColor(0xFBE3F8));
        paper.setColorAt(0.35, QColor(0xFCFCFC));
        paper.setColorAt(0.7, QColor(0xF4FCFB));
        paper.setColorAt(1.0, QColor(0xDFE3FA));
        QPainter(this).fillRect(rect(), paper);
    }
    void resizeEvent(QResizeEvent*) override {
        Arrange();
    }

private:
    /// The card in the middle, as large as the menu's dialogs are in this window.
    void Arrange() {
        const float s = std::clamp(
            std::min(static_cast<float>(width()) / 840.0f, static_cast<float>(height()) / 560.0f),
            0.6f, 4.0f);
        const auto of = [s](float dp) { return static_cast<int>(std::lround(dp * s)); };
        if (s != card->scale || card->styleSheet().isEmpty()) {
            card->scale = s;
            card->setStyleSheet(SheetFor(s));
            layout->setContentsMargins(of(32), of(26), of(32), of(26));
            layout->setSpacing(of(18));
            buttons->setSpacing(of(14));
        }
        for (QWidget* part : {static_cast<QWidget*>(title), static_cast<QWidget*>(text)}) {
            part->ensurePolished();
            part->updateGeometry();
        }
        layout->invalidate();
        layout->activate();
        const int wide = std::min(of(kWide), width() - of(24));
        const int high = std::min(layout->totalHeightForWidth(wide), height());
        card->setGeometry((width() - wide) / 2, (height() - high) / 2, wide, high);
    }

    /// Over the whole window, menu bar and all; the window puts more into itself after this.
    void Cover() {
        if (geometry() != window->rect()) {
            setGeometry(window->rect());
        }
        const auto& all = window->children();
        for (auto it = all.rbegin(); it != all.rend(); ++it) {
            auto* widget = qobject_cast<QWidget*>(*it);
            if (widget == nullptr || widget->isWindow()) {
                continue;
            }
            if (widget != this) {
                raise();
            }
            break;
        }
        for (QObject* child : all) { // no button or key of the library's
            if (auto* widget = qobject_cast<QWidget*>(child);
                widget != nullptr && widget != this && !widget->isWindow() && widget->isEnabled()) {
                widget->setEnabled(false);
            }
        }
    }

    void Tick() {
        Cover();
        if (!flow.Works()) {
            return;
        }
        if (flow.Poll()) {
            Update();
            return;
        }
        const StartFlow::View now = flow.Show();
        title->setText(QString::fromStdString(now.title));
        bar->setValue(now.percent);
    }

    void Update() {
        shown = flow.Show();
        LOG_INFO(Frontend, "first start: \"{}\"", shown.title);
        for (const std::string& line : shown.lines) {
            LOG_INFO(Frontend, "first start:   {}", line);
        }
        if (shown.page == StartFlow::Page::Done) {
            timer.stop();
            QTimer::singleShot(0, window, &QWidget::close);
            return;
        }
        title->setText(QString::fromStdString(shown.title));
        QStringList lines;
        for (const std::string& line : shown.lines) {
            lines += QString::fromStdString(line);
        }
        text->setText(lines.join(QStringLiteral("\n\n")));
        text->setVisible(!lines.isEmpty());
        bar->setVisible(shown.percent >= 0);
        bar->setValue(shown.percent);
        while (QLayoutItem* item = buttons->takeAt(0)) {
            if (item->widget() != nullptr) {
                item->widget()->hide();
                item->widget()->deleteLater(); // one of them may have brought us here
            }
            delete item;
        }
        for (const StartFlow::Button& button : shown.buttons) {
            auto* push = new QPushButton(QString::fromUtf8(button.label), card);
            push->setProperty("main", button.main);
            push->setAutoDefault(true); // Enter presses the one with the keys
            connect(push, &QPushButton::clicked, this,
                    [this, action = button.action] { Press(action); });
            buttons->addWidget(push, 1);
            push->show();
            if (button.main || shown.buttons.size() == 1) {
                push->setFocus();
            }
        }
        Arrange();
    }

    void Press(StartFlow::Action action) {
        LOG_INFO(Frontend, "first start: button {}", static_cast<int>(action));
        if (action == StartFlow::Action::ChooseFile) {
            ChooseFile();
            return;
        }
        flow.Press(action);
        Update();
    }

    void ChooseFile() {
        const QString shared = qEnvironmentVariable(Standalone::kSharedVariable);
        // Qt's own window: VR shows it on the panel, the desktop's own one it can't.
        const QString file = QFileDialog::getOpenFileName(
            window, QStringLiteral("Choose Your Game"),
            Standalone::g_on && !shared.isEmpty() && !Standalone::NoFileAccess()
                ? shared // the home folder is the app's own there
                : QStandardPaths::writableLocation(QStandardPaths::HomeLocation),
            QStringLiteral("3DS games (*.3ds *.cci *.cxi *.app *.zcci *.zcxi)"), nullptr,
            QFileDialog::DontUseNativeDialog);
        if (!file.isEmpty()) {
            flow.ChooseGame(file.toStdString());
            Update();
        }
    }

    QMainWindow* window;
    StartFlow& flow;
    StartFlow::View shown;
    Card* card;
    QVBoxLayout* layout;
    QLabel* title;
    QLabel* text;
    QProgressBar* bar;
    QHBoxLayout* buttons;
    QTimer timer;
};

/// Puts the page over the main window the moment that shows, so the library is never seen.
class WindowWatch final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object, QEvent* event) override {
        if (event->type() == QEvent::Show && page.isNull() && g_flow != nullptr) {
            if (auto* window = qobject_cast<QMainWindow*>(object);
                window != nullptr && window->isWindow()) {
                page = new StartPage(window, *g_flow);
            }
        }
        return false;
    }

private:
    QPointer<StartPage> page;
};

void OnQtStart() {
    if (g_flow != nullptr) {
        qApp->installEventFilter(new WindowWatch(qApp));
    }
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void ShowStartPage(StartFlow& flow) {
    g_flow = &flow;
}

namespace {

std::string g_problem; ///< what the box says when Qt gives up on opening a window

void BoxWhenQtGivesUp(QtMsgType type, const QMessageLogContext&, const QString& message) {
    fprintf(stderr, "%s\n", qPrintable(message));
    if (type == QtFatalMsg) {
        Platform::ShowError(g_problem); // Qt ends the process when this returns
    }
}

} // namespace

void ShowProblem(int& argc, char** argv, const std::string& title, const std::string& line) {
#ifndef _WIN32
    // Qt ends the process when it has no display to open; an offscreen one nobody can close.
    const QString platform = qEnvironmentVariable("QT_QPA_PLATFORM");
    if (platform == QStringLiteral("offscreen") || platform == QStringLiteral("minimal") ||
        (qEnvironmentVariableIsEmpty("DISPLAY") &&
         qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))) {
        return;
    }
#endif
    g_problem = title + "\n" + line;
    const auto before = qInstallMessageHandler(BoxWhenQtGivesUp);
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("Uprising VR"));
    window.resize(840, 560);
    window.show();
    StartFlow flow{{.problem = title, .problem_line = line}};
    (new StartPage(&window, flow))->show();
    QApplication::exec();
    qInstallMessageHandler(before);
}

} // namespace UprisingVr

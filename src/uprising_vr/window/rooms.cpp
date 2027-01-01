// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <mutex>
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QStandardItemModel>
#include <QTextEdit>
#include <QTimer>
#include <QTranslator>
#include <QTreeView>
#include <QValidator>
#include <QWindow>
#include "citra_qt/frame_ending.h"
#include "citra_qt/game_list_p.h"
#include "citra_qt/multiplayer/state.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "common/string_util.h"
#include "core/core.h"
#include "core/hle/service/cfg/cfg.h"
#include "frame_xr/frame_xr.h"
#include "network/network.h"
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/rooms/session.h"
#include "uprising_vr/window/room_words.h"
#include "uprising_vr/window/rooms.h"

namespace UprisingVr::Window {

namespace {

/// Azahar knows no public list by itself: the address is a setting that starts empty (Network, in
/// its settings window), and a build without the web service can't ask one.
bool PublicRooms() {
#ifdef UPRISING_VR_PUBLIC_ROOMS
    return !Settings::values.web_api_url.GetValue().empty();
#else
    return false;
#endif
}
constexpr const char* kGame = "Kid Icarus: Uprising";
constexpr qulonglong kEurope = 0x0004000000030200, kAmerica = 0x0004000000030100;
constexpr const char* kUnnamed = "AZAHAR"; ///< the console's user name until I give it one

MultiplayerState* State() {
    for (QWidget* window : QApplication::topLevelWidgets()) {
        if (auto* state = window->findChild<MultiplayerState*>()) {
            return state;
        }
    }
    return nullptr;
}

/// The console, for its settings. A state that is being loaded is waited for, but not for good:
/// the load may wait for this thread.
std::unique_lock<std::recursive_timed_mutex> HoldConsole() {
    std::unique_lock console{Common::FrameWay::g_console, std::chrono::seconds(2)};
    if (!console) {
        LOG_WARNING(Frontend, "rooms: the console's settings can't be read now");
    }
    return console;
}

/// Our words in their windows. It says it's empty, so Qt sends no LanguageChange for it.
class Words final : public QTranslator {
public:
    using QTranslator::QTranslator;
    QString translate(const char* context, const char* source, const char*, int) const override {
        const char* const ours = source ? RoomWords::For(source) : nullptr;
        // The app is in English, on a system where Azahar isn't too.
        return QString::fromUtf8(ours                                     ? ours
                                 : context && RoomWords::InRooms(context) ? source
                                                                          : nullptr);
    }
    bool isEmpty() const override {
        return true;
    }
};

/// Azahar's windows look for games in its list; the bare window's has none.
QStandardItemModel* Games(QObject* parent) {
    auto* const games = new QStandardItemModel(parent);
    auto* const folder = new QStandardItem;
    const qulonglong here = FrameXr::GameTitleId();
    for (const qulonglong id : {here, here == kEurope ? kAmerica : kEurope}) {
        auto* const game = new GameListItemPath(QString::fromUtf8(kGame), {}, id, 0,
                                                Service::FS::MediaType::GameCard, false, false);
        game->setData(QString::fromUtf8(kGame), GameListItemPath::TitleRole);
        folder->appendRow(game);
    }
    games->appendRow(folder);
    return games;
}

QBoxLayout* RowOf(QDialog& box, QWidget* part) {
    for (auto* row : box.findChildren<QBoxLayout*>()) {
        if (row->indexOf(part) >= 0) {
            return row;
        }
    }
    return nullptr;
}

QPushButton* CloseButton(QDialog& box) {
    auto* const close = new QPushButton(QStringLiteral("Close"), &box);
    close->setAutoDefault(false);
    QObject::connect(close, &QPushButton::clicked, &box, &QDialog::close);
    return close;
}

void AddHeading(QDialog& box) {
    auto* const heading = new QLabel(box.windowTitle(), &box);
    heading->setObjectName(QStringLiteral("headline"));
    heading->setTextFormat(Qt::PlainText); // a room's name is anybody's
    QObject::connect(&box, &QWidget::windowTitleChanged, heading, &QLabel::setText);
    if (auto* const column = qobject_cast<QBoxLayout*>(box.layout())) {
        column->insertWidget(0, heading);
    }
}

/// The menu's dp there: dialog_frame.h has seen its first part.
int Dp(const QDialog& box, float dp) {
    const float s = box.property("uprisingFramed").toFloat();
    return static_cast<int>(std::lround(dp * (s > 0.0f ? s : 1.0f)));
}

/// The address field takes a room's code too: it says whether the text will do, and lets everything
/// be typed.
class WayValidator final : public QValidator {
public:
    WayValidator(const QValidator* theirs, QObject* parent) : QValidator(parent), theirs_(theirs) {}
    State validate(QString& text, int& at) const override {
        const auto way = RoomWords::ReadWay(text.toStdString());
        QString address = way ? QString::fromStdString(way->address) : QString{};
        return way && theirs_->validate(address, at) == Acceptable ? Acceptable : Intermediate;
    }

private:
    const QValidator* theirs_;
};

void TakeCodes(QDialog& box) {
    auto* const ip = box.findChild<QLineEdit*>(QStringLiteral("ip"));
    auto* const port = box.findChild<QLineEdit*>(QStringLiteral("port"));
    auto* const connect = box.findChild<QPushButton*>(QStringLiteral("connect"));
    if (!ip || !port || !connect || !ip->validator()) {
        return;
    }
    ip->setValidator(new WayValidator(ip->validator(), ip));
    // Before their own clicked, by the keyboard too: they get an address and a port.
    QObject::connect(connect, &QPushButton::pressed, ip, [ip, port] {
        if (const auto way = RoomWords::ReadWay(ip->text().toStdString());
            way && ip->hasAcceptableInput()) {
            ip->setText(QString::fromStdString(way->address));
            if (way->port) {
                port->setText(QString::number(way->port));
            }
        }
    });
}

/// Without a frame of the system's they have no title and no way out, and the player's name is on
/// the page. By the names in multiplayer/*.ui.
void Dress(QDialog& box) {
    const auto part = [&box](const char* name) {
        return box.findChild<QWidget*>(QString::fromLatin1(name));
    };
    const auto hide = [&part](std::initializer_list<const char*> names) {
        for (const char* name : names) {
            if (QWidget* const w = part(name)) {
                w->hide();
            }
        }
    };
    const auto close_beside = [&box](QWidget* button, int after) {
        if (QBoxLayout* const row = button ? RowOf(box, button) : nullptr) {
            row->insertWidget(row->indexOf(button) + after, CloseButton(box));
        }
    };
    box.setWindowModality(Qt::ApplicationModal); // over the menu, and only it has the keys
    AddHeading(box);
    box.layout()->setContentsMargins(24, 20, 24, 20); // the page's
    const auto wide = [&](const char* name, float dp) {
        if (QWidget* const w = part(name)) {
            w->setMaximumWidth(QWIDGETSIZE_MAX);
            w->setMinimumWidth(Dp(box, dp));
        }
    };
    if (box.inherits("HostRoomWindow")) {
        hide({"label_6", "username", "label_3", "game_list"});
        // A public one needs an account at the list, and there's nowhere to put one in.
        if (auto* const type = box.findChild<QComboBox*>(QStringLiteral("host_type"))) {
            type->setCurrentIndex(1); // Unlisted
            type->hide();
        }
        for (const char* name : {"room_name", "password", "max_player", "port"}) {
            wide(name, 130.0f);
        }
        if (auto* const about = box.findChild<QTextEdit*>(QStringLiteral("room_description"))) {
            about->setTabChangesFocus(true);
        }
        auto* const ask = new QCheckBox(QStringLiteral("Let Friends Join over the Internet"), &box);
        ask->setChecked(Rooms::g_internet);
        ask->setToolTip(QStringLiteral(
            "Asks your router to open the room's port, and to close it with the room."));
        QObject::connect(ask, &QCheckBox::toggled, ask, [](bool on) { Rooms::g_internet = on; });
        if (QBoxLayout* const row = RowOf(box, part("load_ban_list"))) {
            row->insertWidget(0, ask);
        }
        close_beside(part("host"), 0);
    } else if (box.inherits("DirectConnectWindow")) {
        hide({"label_5", "nickname"});
        TakeCodes(box);
        wide("ip", 220.0f);
        wide("port", 90.0f);
        close_beside(part("connect"), 0);
    } else if (box.inherits("ClientRoomWindow")) {
        wide("player_view", 260.0f);
        wide("chat_message", 220.0f);
        wide("disconnect", 150.0f);
        for (auto* button : box.findChildren<QPushButton*>()) {
            button->setDefault(false); // none is what everybody came for
            button->setAutoDefault(false);
        }
        close_beside(part("disconnect"), 1);
        // The first thing I see after Create: the code, or what's left to do. The page says it all.
        if (auto* const column = qobject_cast<QBoxLayout*>(box.layout())) {
            auto* const reach = new QLabel(&box);
            reach->setTextFormat(Qt::PlainText);
            reach->setWordWrap(true);
            column->insertWidget(1, reach); // under the heading
            const auto update = [reach] {
                const std::string all = RoomWords::Reach(Rooms::RoomPort());
                const std::size_t line = all.find('\n'); // two: with a code, whom to give it to
                reach->setText(QString::fromStdString(
                    line == all.npos ? all : all.substr(0, all.find('\n', line + 1))));
                reach->setVisible(!all.empty());
            };
            auto* const often = new QTimer(reach);
            QObject::connect(often, &QTimer::timeout, reach, update);
            often->start(500);
            update();
        }
    } else if (box.inherits("Lobby")) {
        hide({"label", "nickname", "label_2"});
        wide("search", 130.0f);
        auto* const list = box.findChild<QTreeView*>(QStringLiteral("room_list"));
        auto* const column = qobject_cast<QBoxLayout*>(box.layout());
        if (!list || !column) {
            return;
        }
        if (auto* const owned = box.findChild<QCheckBox*>(QStringLiteral("games_owned"))) {
            owned->setChecked(true);
        }
        auto* const join = new QPushButton(QStringLiteral("Join"), &box); // a double click there
        join->setEnabled(false);
        QObject::connect(join, &QPushButton::clicked, list, [list] {
            if (const QModelIndex at = list->currentIndex(); at.isValid()) {
                emit list->doubleClicked(at);
            }
        });
        const auto follow = [list, join] { join->setEnabled(list->currentIndex().isValid()); };
        QObject::connect(list->selectionModel(), &QItemSelectionModel::currentChanged, join,
                         follow);
        QObject::connect(list->model(), &QAbstractItemModel::modelReset, join, follow);
        auto* const row = new QHBoxLayout;
        row->addStretch();
        row->addWidget(CloseButton(box));
        row->addWidget(join);
        column->addLayout(row);
    }
}

bool IsRoomWindow(const QObject& object) {
    return object.inherits("HostRoomWindow") || object.inherits("DirectConnectWindow") ||
           object.inherits("ClientRoomWindow") || object.inherits("Lobby");
}

QPointer<QDialog> g_page;

/// One card at a time: the page is out of the way while a room's window is open.
void FollowWindows() {
    // Not back as the app ends and closes the others: it would stay behind, alone.
    if (!g_page || FrameXr::VrShowing() || FrameEnding::Ending()) {
        return;
    }
    const bool open = std::ranges::any_of(QApplication::topLevelWidgets(), [](const QWidget* w) {
        return w->isVisible() && IsRoomWindow(*w);
    });
    g_page->setVisible(!open);
}

/// Dresses each once, before its first show and before dialog_frame.h sizes it.
class Dresser final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object, QEvent* event) override {
        if (event->type() == QEvent::Polish && IsRoomWindow(*object) &&
            !object->property("uprisingRoom").toBool()) {
            object->setProperty("uprisingRoom", true);
            Dress(*static_cast<QDialog*>(object));
        }
        // What Azahar asks and says about rooms has no parent: over the game, not in the middle of
        // the screen.
        if (auto* const box = qobject_cast<QMessageBox*>(object);
            box && event->type() == QEvent::Show && !box->parentWidget()) {
            if (MultiplayerState* const state = State()) {
                if (FrameXr::VrShowing()) {
                    // No window of Qt's shows in VR (citra_qt/frame_offscreen.h), it would be open
                    // unseen.
                    FrameXr::ShowToastText(box->text().simplified().toStdString(),
                                           FrameXr::ToastTime::Long);
                    QTimer::singleShot(0, box, &QDialog::reject);
                    return false;
                }
                const QWidget* const window = state->window();
                box->windowHandle()->setTransientParent(window->windowHandle());
                QTimer::singleShot(0, box, [box, window] { // it has its size then
                    box->move(window->mapToGlobal(window->rect().center()) - box->rect().center());
                });
            }
        }
        // Enter presses them, as in the menu, though none of them is Enter's while I type.
        if (event->type() == QEvent::KeyPress) {
            auto* const button = qobject_cast<QPushButton*>(object);
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (button && !button->autoDefault() && button->isEnabled() &&
                (key == Qt::Key_Return || key == Qt::Key_Enter) &&
                (button->window() == g_page || IsRoomWindow(*button->window()))) {
                button->click();
                return true;
            }
        }
        if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) &&
            IsRoomWindow(*object)) {
            QTimer::singleShot(0, this, &FollowWindows); // one may follow another
        }
        return false;
    }
};

class Page final : public QDialog {
public:
    Page(QWidget* parent, MultiplayerState& state) : QDialog(parent), state_(state) {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowModality(Qt::ApplicationModal);
        auto* const column = new QVBoxLayout(this);
        column->setContentsMargins(24, 20, 24, 20);
        column->setSpacing(10);
        auto* const heading = new QLabel(QStringLiteral("Multiplayer"), this);
        heading->setObjectName(QStringLiteral("headline"));
        column->addWidget(heading);
        says_ = new QLabel(this);
        says_->setTextFormat(Qt::PlainText);
        says_->setWordWrap(true);
        column->addWidget(says_);
        says_->setMinimumWidth(Dp(*this, 440.0f));

        auto* const name_row = new QHBoxLayout;
        name_label_ = new QLabel(QStringLiteral("Your Name"), this);
        name_ = new QLineEdit(QString::fromStdString(Name()), this);
        name_->setMaxLength(10);
        name_->setPlaceholderText(QStringLiteral("4 to 10 letters"));
        name_->setValidator(new QRegularExpressionValidator(
            QRegularExpression(QStringLiteral("[a-zA-Z0-9._\\- ]*")), name_));
        name_row->addWidget(name_label_);
        name_row->addWidget(name_, 1);
        column->addLayout(name_row);

        const auto button = [&](const char* text, void (MultiplayerState::*open)()) {
            auto* const b = new QPushButton(QString::fromUtf8(text), this);
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, [this, open] {
                SetName(name_->text().toStdString());
                state_.UpdateGameList(Games(this));
                (state_.*open)();
            });
            column->addWidget(b);
            return b;
        };
        if (PublicRooms()) {
            ways_.push_back(button("Browse Public Rooms", &MultiplayerState::OnViewLobby));
        }
        reach_ = new QLabel(this);
        reach_->setTextFormat(Qt::PlainText);
        reach_->setWordWrap(true);
        column->addWidget(reach_);
        auto* const copies = new QHBoxLayout;
        const auto copy = [&](const char* text, std::string (*what)(const Rooms::Endpoint&)) {
            auto* const b = new QPushButton(QString::fromUtf8(text), this);
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, [what] {
                if (const auto now = Rooms::RoomPort(); now.state == Rooms::PortState::Open) {
                    QApplication::clipboard()->setText(QString::fromStdString(what(now.room)));
                }
            });
            copies->addWidget(b);
            return b;
        };
        copy_code_ = copy("Copy Code", &Rooms::MakeCode);
        copy_address_ = copy("Copy Address", &RoomWords::AddressLine);
        copy_address_->setToolTip(QStringLiteral("For friends with Azahar, which knows no codes."));
        column->addLayout(copies);
        ways_.push_back(button("Create Room", &MultiplayerState::OnCreateRoom));
        ways_.push_back(button("Join Room", &MultiplayerState::OnDirectConnectToRoom));
        show_ = button("Show Room", &MultiplayerState::OnOpenNetworkRoom);
        leave_ = new QPushButton(QStringLiteral("Leave Room"), this);
        leave_->setAutoDefault(false);
        connect(leave_, &QPushButton::clicked, this, [this] {
            state_.OnCloseRoom();
            Update();
        });
        column->addWidget(leave_);
        column->addWidget(CloseButton(*this));

        connect(name_, &QLineEdit::textChanged, this, [this] { Update(); });
        connect(&state_, &MultiplayerState::NetworkStateChanged, this,
                [this](const Network::RoomMember::State&) {
                    const auto member = Network::GetRoomMember().lock();
                    const auto now = member ? member->GetState() : Network::RoomMember::State::Idle;
                    // Its window is open now, the way there isn't needed. Not on the way in: that
                    // window says so, and it's the place to try again.
                    if (now == Network::RoomMember::State::Joined ||
                        now == Network::RoomMember::State::Moderator) {
                        for (QWidget* w : QApplication::topLevelWidgets()) {
                            if (IsRoomWindow(*w) && !w->inherits("ClientRoomWindow")) {
                                w->close();
                            }
                        }
                    }
                    Update();
                });
        auto* const often = new QTimer(this); // who is in it
        connect(often, &QTimer::timeout, this, [this] { Update(); });
        often->start(500);
        Update();
        if (in_) {
            show_->setFocus();
        } else if (RoomWords::NameFits(Name())) {
            ways_.front()->setFocus();
        } else {
            name_->setFocus();
        }
    }

protected:
    void keyPressEvent(QKeyEvent* event) override {
        const int key = event->key(); // from the name on
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Down) {
            focusNextChild();
            return;
        }
        QDialog::keyPressEvent(event);
    }
    void hideEvent(QHideEvent* event) override {
        SetName(name_->text().toStdString());
        QDialog::hideEvent(event);
    }

private:
    void Update() {
        const bool in = InRoom();
        QString text = QStringLiteral(
            "Players in the same room find each other in the game: Together, Nearby.");
        if (in) {
            const auto member = Network::GetRoomMember().lock();
            std::vector<std::string> players;
            for (const auto& one : member->GetMemberInformation()) {
                players.push_back(one.nickname);
            }
            const auto room = member->GetRoomInformation();
            text = QString::fromStdString(
                RoomWords::Line(room.name, players.size(), room.member_slots) + "\n" +
                RoomWords::Names(players));
        }
        if (says_->text() != text) {
            says_->setText(text);
        }
        const Rooms::PortAnswer port = in ? Rooms::RoomPort() : Rooms::PortAnswer{};
        const QString reach = QString::fromStdString(RoomWords::Reach(port));
        if (reach_->text() != reach) {
            reach_->setText(reach);
            QTimer::singleShot(0, this, [this] { adjustSize(); });
        }
        reach_->setVisible(!reach.isEmpty());
        copy_code_->setVisible(port.state == Rooms::PortState::Open);
        copy_address_->setVisible(port.state == Rooms::PortState::Open);
        const bool named = RoomWords::NameFits(name_->text().toStdString());
        for (QPushButton* way : ways_) {
            way->setVisible(!in);
            way->setEnabled(named);
        }
        name_label_->setVisible(!in);
        name_->setVisible(!in);
        show_->setVisible(in);
        leave_->setVisible(in);
        if (in != in_ && isVisible()) {
            (in ? show_ : ways_.front())->setFocus();
            QTimer::singleShot(0, this, [this] { adjustSize(); });
        }
        in_ = in;
    }

    MultiplayerState& state_;
    QLabel *says_, *name_label_, *reach_;
    QPushButton *copy_code_, *copy_address_;
    QLineEdit* name_;
    std::vector<QPushButton*> ways_;
    QPushButton *show_, *leave_;
    bool in_ = false;
};

/// The router's port goes with the room I created. GUI thread, after each change of mine in a room.
void FollowRoom() {
    static bool asked = false;
    const auto room = Network::GetRoom().lock();
    const bool open = room && room->GetState() == Network::Room::State::Open;
    if (open == asked) {
        return;
    }
    asked = open;
    if (!open) {
        Rooms::CloseRoomPort(0);
    } else if (Rooms::g_internet) {
        Rooms::OpenRoomPort(room->GetRoomInformation().port);
    } else {
        Rooms::KeepRoomPortHome(room->GetRoomInformation().port);
    }
}

} // namespace

std::string Name() {
    const auto held = HoldConsole();
    if (!held) {
        return {};
    }
    std::string name = Service::CFG::GetUsername(Core::System::GetInstance());
    return name == kUnnamed ? std::string{} : name;
}

void SetName(const std::string& name) {
    const auto held = HoldConsole();
    if (!held || !RoomWords::NameFits(name) || name == Name()) {
        return;
    }
    const auto console = Service::CFG::GetModule(Core::System::GetInstance());
    console->SetUsername(Common::UTF8ToUTF16(name));
    console->UpdateConfigNANDSavegame();
}

void WatchRoom(void (*changed)()) {
    MultiplayerState::shown_elsewhere = &FrameXr::VrShowing;
    static void (*tell)();
    tell = changed;
    Rooms::Follow(
        [] {
            tell();
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [] { FollowRoom(); }, Qt::QueuedConnection);
        },
        [](Rooms::Fault why) {
            if (FrameXr::VrShowing()) { // the menu is closed in a battle
                FrameXr::ShowToastText(RoomWords::Why(why), FrameXr::ToastTime::Long);
            }
        });
}

bool InRoom() {
    const auto member = Network::GetRoomMember().lock();
    return member && member->IsConnected();
}

void OpenRooms() {
    MultiplayerState* const state = State();
    if (!state || g_page || !Core::System::GetInstance().IsPoweredOn()) {
        return;
    }
    static const bool once = [] {
        auto* const app = QCoreApplication::instance();
        app->installEventFilter(new Dresser(app));
        app->installTranslator(new Words(app));
        return true;
    }();
    (void)once;
    g_page = new Page(state->window(), *state);
    g_page->show();
}

void CloseRoomsInVr() {
    if (!FrameXr::VrShowing() || (!g_page && !QApplication::activeModalWidget())) {
        return;
    }
    if (QDialog* const page = g_page) {
        g_page = nullptr; // hidden for another window, close() wouldn't delete it
        page->hide();
        page->deleteLater();
    }
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (w->isVisible() && IsRoomWindow(*w)) {
            w->close();
        }
    }
}

} // namespace UprisingVr::Window

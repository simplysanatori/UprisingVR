// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <QCoreApplication>
#include <QString>
#include "citra_qt/uisettings.h"
#include "common/frame_way.h"
#include "core/core.h"
#include "core/hle/service/cfg/cfg.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/swkbd.h"
#include "network/network.h"
#include "network/room.h"
#include "uprising_vr/rooms/room_code.h"
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/rooms/session.h"
#include "uprising_vr/window/room_words.h"
#include "uprising_vr/window/rooms.h"
#include "uprising_vr/window/rooms_in_vr.h"

namespace UprisingVr::Window {

namespace {

std::atomic<bool> g_asks{false}; ///< Leave Room was pressed, and not answered yet

/// My name without a wait: this is asked for each picture of the menu.
std::string NameNow() {
    static std::string name;
    const std::unique_lock held{Common::FrameWay::g_console, std::try_to_lock};
    if (held && Core::System::GetInstance().IsPoweredOn()) {
        name = Name();
    }
    return RoomWords::NameFits(name) ? name : std::string{};
}

/// GUI thread. Nothing without a running console or a name that fits.
std::optional<Rooms::Me> Myself() {
    const std::unique_lock held{Common::FrameWay::g_console, std::chrono::seconds(1)};
    Core::System& system = Core::System::GetInstance();
    if (!held || !system.IsPoweredOn()) {
        return std::nullopt;
    }
    Rooms::Me me{Name(), Service::CFG::GetConsoleIdHash(system),
                 Service::CFG::GetConsoleMacAddress(system)};
    return RoomWords::NameFits(me.name) ? std::optional{std::move(me)} : std::nullopt;
}

template <typename F>
void OnGui(F&& f) {
    QMetaObject::invokeMethod(QCoreApplication::instance(), std::forward<F>(f),
                              Qt::QueuedConnection);
}

void Create() {
    const auto me = Myself();
    if (!me) {
        return;
    }
    const auto& last = UISettings::values;
    const std::string name = last.room_name.trimmed().toStdString();
    Rooms::Create(*me, {.name = name.empty() ? "Kid Icarus" : name,
                        .port = Rooms::kRoomPort,
                        .places = std::clamp<uint32_t>(last.max_player, 2, 16),
                        .game = "Kid Icarus: Uprising",
                        .game_id = FrameXr::GameTitleId()});
}

/// The last room I joined, from here or the window, as I'd type it: a code, or an address.
std::string LastWay() {
    const std::string address = UISettings::values.ip.trimmed().toStdString();
    const unsigned port = UISettings::values.port.toUInt();
    const auto number = Rooms::ReadAddress(address);
    const bool usual = port == 0 || port == Rooms::kRoomPort;
    if (number && *number && !Rooms::IsShared(*number)) {
        return Rooms::MakeCode(
            {*number, usual ? Rooms::kRoomPort : static_cast<uint16_t>(port)});
    }
    return address.empty() || usual ? address : address + ":" + std::to_string(port);
}

void JoinBy(const std::string& text) {
    const auto me = Myself();
    const auto way = RoomWords::ReadWay(text);
    if (!me || !way) {
        return;
    }
    const auto port = static_cast<uint16_t>(way->port ? way->port : Rooms::kRoomPort);
    UISettings::values.ip = QString::fromStdString(way->address);
    UISettings::values.port = QString::number(port);
    Rooms::Join(*me, way->address, port);
}

FrameXr::Swkbd::Spec Keyboard(const char* hint, const char* confirm, int most) {
    FrameXr::Swkbd::Spec spec;
    spec.hint = hint;
    spec.max_length = most;
    spec.buttons = {{"Cancel", 0, false}, {"Clear", 2, false, true}, {confirm, 1, true}};
    spec.over_menu = true;
    return spec;
}

void AskName() {
    auto spec = Keyboard("Your Name", "OK", 10); // drafts
    spec.initial = Name();
    spec.validate = [](const std::string& text) {
        return RoomWords::NameFits(text) ? "" : "Your name needs 4 to 10 letters or numbers.";
    };
    FrameXr::OpenGameKeyboard(std::move(spec), [](const FrameXr::SwkbdOutcome& o) {
        if (o.shown && o.button == 1) {
            OnGui([name = o.text] { SetName(name); });
        }
    });
}

void AskWay() {
    auto spec = Keyboard("Room Code or Address", "Join", 60); // drafts
    spec.initial = LastWay();
    spec.validate = [](const std::string& text) {
        return RoomWords::ReadWay(text) ? ""
                                        : "That's neither an address nor a room's code. Check "
                                          "every letter.";
    };
    FrameXr::OpenGameKeyboard(std::move(spec), [](const FrameXr::SwkbdOutcome& o) {
        if (o.shown && o.button == 1) {
            OnGui([text = o.text] { JoinBy(text); });
        }
    });
}

void Leave() {
    if (const auto room = Network::GetRoom().lock();
        room && room->GetState() == Network::Room::State::Open) {
        UISettings::values.ban_list = room->GetBanList(); // as Azahar's own way out
    }
    Rooms::Leave();
}

} // namespace

std::shared_ptr<const Menu::RoomsSeen> RoomsNow() {
    using At = Menu::RoomsSeen::At;
    const Rooms::Session now = Rooms::Now();
    Menu::RoomsSeen seen{.name = NameNow(), .internet = Rooms::g_internet};
    switch (now.stage) {
    case Rooms::Stage::Out:
        seen.says = RoomWords::Why(now.fault);
        break;
    case Rooms::Stage::Creating: // drafts
        seen.at = At::Busy;
        seen.says = "Creating the room...";
        break;
    case Rooms::Stage::Joining:
        seen.at = At::Busy;
        seen.says = "Joining the room...";
        break;
    case Rooms::Stage::Leaving:
        seen.at = At::Busy;
        seen.says = "Leaving the room...";
        break;
    case Rooms::Stage::In: {
        seen.at = At::In;
        seen.says = RoomWords::Line(now.room, now.players.size(), now.places);
        seen.players = RoomWords::Names(now.players);
        seen.mine = now.mine;
        if (now.mine) {
            const Rooms::PortAnswer port = Rooms::RoomPort();
            seen.code = RoomWords::Code(port);
            seen.reach = RoomWords::UnderCode(port);
        }
        break;
    }
    }
    if (seen.at != At::In) {
        g_asks = false;
    }
    seen.asks = g_asks;
    static std::mutex mutex;
    static std::shared_ptr<const Menu::RoomsSeen> last;
    const std::lock_guard lock{mutex};
    if (!last || !(*last == seen)) {
        last = std::make_shared<const Menu::RoomsSeen>(std::move(seen));
    }
    return last;
}

void PressInRooms(Menu::RoomsPart part) {
    using Menu::RoomsPart;
    switch (part) {
    case RoomsPart::Name:
        OnGui(&AskName);
        break;
    case RoomsPart::Internet:
        Rooms::g_internet = !Rooms::g_internet;
        break;
    case RoomsPart::Create:
        OnGui(&Create);
        break;
    case RoomsPart::Join:
        OnGui(&AskWay);
        break;
    case RoomsPart::Leave:
        g_asks = true;
        break;
    case RoomsPart::Stay:
        g_asks = false;
        break;
    case RoomsPart::LeaveNow:
        g_asks = false;
        OnGui(&Leave);
        break;
    }
}

} // namespace UprisingVr::Window

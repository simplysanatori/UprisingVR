// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include "common/logging/log.h"
#include "network/network.h"
#include "network/room.h"
#include "network/room_member.h"
#include "network/verify_user.h"
#include "uprising_vr/rooms/session.h"

namespace UprisingVr::Rooms {

namespace {

using Member = Network::RoomMember;

struct State {
    std::mutex mutex; ///< of all but `job` and `starting`
    std::string room;
    std::vector<std::string> players;
    std::size_t places = 0;
    Fault fault = Fault::None;
    bool in = false; ///< I was let in, and didn't leave yet
    Stage working = Stage::Out;
    bool ended = false;

    std::mutex starting;
    std::thread job;
};
State& S() {
    static State state;
    return state;
}
std::atomic<void (*)()> g_changed{nullptr};
std::atomic<void (*)(Fault)> g_lost{nullptr};

void Changed() {
    if (const auto changed = g_changed.load()) {
        changed();
    }
}

bool IsIn(Member::State state) {
    return state == Member::State::Joined || state == Member::State::Moderator;
}

bool RoomIsOpen() {
    const auto room = Network::GetRoom().lock();
    return room && room->GetState() == Network::Room::State::Open;
}

Fault FaultOf(Member::Error error, bool was_in) {
    using Error = Member::Error;
    switch (error) {
    case Error::LostConnection:
        return Fault::Lost;
    case Error::HostKicked:
        return Fault::Kicked;
    case Error::NameCollision:
        return Fault::Name;
    case Error::MacCollision:
    case Error::ConsoleIdCollision:
        return Fault::Copy;
    case Error::WrongVersion:
        return Fault::Version;
    case Error::WrongPassword:
        return Fault::Password;
    case Error::RoomIsFull:
        return Fault::Full;
    case Error::HostBanned:
        return Fault::Banned;
    case Error::PermissionDenied: // of a moderator's doings, which only the window has
    case Error::NoSuchUser:
        return Fault::None;
    case Error::UnknownError:
    case Error::CouldNotConnect:
        break;
    }
    return was_in ? Fault::Lost : Fault::NoAnswer;
}

void SetFault(Fault fault) {
    const std::lock_guard lock{S().mutex};
    S().fault = fault;
}

void LeaveNow() {
    {
        const std::lock_guard lock{S().mutex};
        S().in = false;
    }
    if (const auto member = Network::GetRoomMember().lock(); member && member->IsConnected()) {
        member->Leave();
    }
    if (const auto room = Network::GetRoom().lock();
        room && room->GetState() == Network::Room::State::Open) {
        room->Destroy();
    }
}

bool Start(Stage what, std::function<void()> work) {
    State& s = S();
    const std::lock_guard starting{s.starting};
    {
        const std::lock_guard lock{s.mutex};
        if (s.working != Stage::Out || s.ended) {
            return false;
        }
        s.working = what;
        s.fault = Fault::None;
    }
    if (s.job.joinable()) {
        s.job.join(); // it's done
    }
    s.job = std::thread([work = std::move(work)] {
        work();
        {
            const std::lock_guard lock{S().mutex};
            S().working = Stage::Out;
        }
        Changed();
    });
    return true;
}

} // namespace

void Follow(void (*changed)(), void (*lost)(Fault why)) {
    g_changed = changed;
    g_lost = lost;
    const auto member = Network::GetRoomMember().lock();
    if (!member) {
        return;
    }
    // All three on the network's thread, the only one that writes the list of players.
    member->BindOnRoomInformationChanged([weak = std::weak_ptr{member}](
                                             const Network::RoomInformation& information) {
        const auto m = weak.lock();
        if (!m) {
            return;
        }
        {
            const std::lock_guard lock{S().mutex};
            S().room = information.name;
            S().places = information.member_slots;
            S().players.clear();
            for (const auto& one : m->GetMemberInformation()) {
                S().players.push_back(one.nickname);
            }
        }
        Changed();
    });
    member->BindOnStateChanged([](const Member::State& state) {
        {
            const std::lock_guard lock{S().mutex};
            if (state == Member::State::Joining) {
                S().in = false;
                S().fault = Fault::None;
                S().players.clear();
            } else if (IsIn(state)) {
                S().in = true;
            }
        }
        Changed();
    });
    member->BindOnError([](const Member::Error& error) {
        bool was_in;
        Fault fault;
        {
            const std::lock_guard lock{S().mutex};
            was_in = S().in;
            fault = FaultOf(error, was_in);
            if (fault == Fault::None) {
                return;
            }
            S().in = false;
            S().fault = fault;
        }
        if (const auto lost = g_lost.load(); lost && was_in) {
            lost(fault);
        }
        Changed();
    });
}

Session Now() {
    Session out;
    const auto member = Network::GetRoomMember().lock();
    const Member::State state = member ? member->GetState() : Member::State::Idle;
    out.mine = RoomIsOpen();
    const std::lock_guard lock{S().mutex};
    out.stage = S().working != Stage::Out          ? S().working
                : IsIn(state)                      ? Stage::In
                : state == Member::State::Joining ? Stage::Joining
                                                   : Stage::Out;
    if (out.stage == Stage::In) {
        out.room = S().room;
        out.players = S().players;
        out.places = S().places;
    } else {
        out.fault = S().fault;
    }
    return out;
}

bool Create(const Me& me, const NewRoom& room) {
    return Start(Stage::Creating, [me, room] {
        LeaveNow();
        const auto own = Network::GetRoom().lock();
        const auto member = Network::GetRoomMember().lock();
        if (!own || !member ||
            !own->Create(room.name, "", "", room.port, "", room.places, me.name, room.game,
                         room.game_id, std::make_unique<Network::VerifyUser::NullBackend>())) {
            LOG_ERROR(Network, "rooms: the room couldn't be created on port {}", room.port);
            SetFault(Fault::NotCreated);
            return;
        }
        member->Join(me.name, me.console, "127.0.0.1", room.port, 0, me.mac);
        if (!member->IsConnected()) {
            own->Destroy();
            SetFault(Fault::NotCreated);
        }
    });
}

bool Join(const Me& me, const std::string& address, uint16_t port) {
    return Start(Stage::Joining, [me, address, port] {
        LeaveNow();
        if (const auto member = Network::GetRoomMember().lock()) {
            member->Join(me.name, me.console, address.c_str(), port, 0, me.mac);
        }
    });
}

bool Leave() {
    return Start(Stage::Leaving, &LeaveNow);
}

void End() {
    State& s = S();
    {
        const std::lock_guard lock{s.mutex};
        s.ended = true;
    }
    const std::lock_guard starting{s.starting};
    if (s.job.joinable()) {
        s.job.join();
    }
}

} // namespace UprisingVr::Rooms

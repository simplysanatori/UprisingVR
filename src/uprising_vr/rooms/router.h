// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Opens the room's port on the player's own router while the room is there, and gives it back. Only
// a room that is created asks for it, and only the router in the home network is asked: PCP, then
// NAT-PMP, then UPnP. Nothing else hears of it, no service on the internet, the router itself says
// what its address outside is.

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include "uprising_vr/rooms/room_code.h"

class QThread;

namespace UprisingVr::Rooms {

/// Where to ask. The defaults are the real ones, only a test has others.
struct Neighbours {
    uint32_t gateway = 0; ///< the router, 0: not known, only the call below finds one
    uint32_t own = 0;     ///< this device in the home network, 0: whichever way leads to the router
    uint16_t pmp_port = 5351;
    uint32_t call = 0xEFFFFFFA; ///< 239.255.255.250
    uint16_t call_port = 1900;
};
/// The router this device's way to the internet goes through (Linux, nothing elsewhere).
uint32_t Gateway();

enum class PortState {
    Off,
    Asking,
    Open,      ///< room is where friends reach it
    Refused,   ///< a router said no
    NoRouter,  ///< none answered
    Shared,    ///< open, but the router has no address of its own outside
    Untouched, ///< a test run: nobody is asked
};
struct PortAnswer {
    PortState state = PortState::Off;
    Endpoint room;         ///< Open: outside
    uint32_t own = 0;      ///< this device's address in the home network
    uint16_t port = 0;     ///< the room's port here
    bool for_good = false; ///< the router only opens ports without an end; it goes as the room does
};

/// One port, from Open() to Close(), on a thread of its own.
class RouterPort {
public:
    RouterPort();
    ~RouterPort();
    void Open(uint16_t port, const Neighbours& where);
    /// Gives it back. Waits for the router that long at most.
    void Close(int wait_ms);
    /// Any thread, the others are the window's.
    PortAnswer Get() const;

    /// Seconds a router keeps it open unless it's asked again, half of that between two times.
    static constexpr uint32_t kLease = 3600;
    uint32_t lease = kLease;

private:
    struct Job;
    static void Run(const std::shared_ptr<Job>& job);
    mutable std::mutex mutex_; ///< of job_ itself
    std::shared_ptr<Job> job_, last_;
    std::unique_ptr<QThread> thread_;
};

/// The app's one. Asks nobody in a run by a test driver, unless that says the router is made up
/// (AZAHARFRAME_TEST_ROUTER=1).
void OpenRoomPort(uint16_t port);
/// Asks nobody: RoomPort() is Off then, with this device's address at home.
void KeepRoomPortHome(uint16_t port);
void CloseRoomPort(int wait_ms);
PortAnswer RoomPort();
bool TestDriven();

} // namespace UprisingVr::Rooms

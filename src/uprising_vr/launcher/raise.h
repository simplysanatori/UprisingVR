// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A second start brings the open window to the front. The running app listens on a socket named
// after its user folder, the second one asks there. It has to be asked: under Wayland only an app
// itself can bring its window forward, and Windows lets it only when the one just started says so.
// Whether a copy is open at all is for the lock (instance_lock.h); the socket only says whether
// that copy is staying.

#pragma once

#include <chrono>
#include <functional>
#include <string>

namespace UprisingVr {

class InstanceLock;

struct RaiseWindow {
    /// Brings the window forward; `token` is the second start's XDG activation token, or "".
    std::function<void(const std::string& token)> bring;
    /// Whether it's in front, asked a moment later. In VR the game is all there is to see: yes.
    std::function<bool()> in_front;
    /// Whether there's a window at all. None: the app is on its way out, or not up yet.
    std::function<bool()> there;
};

/// This process holds the lock on `user` and has the window, or will: it answers from the moment
/// there's a Qt application with a running event loop until that quits. `window`: for tests.
void ServeRaise(const std::string& user, RaiseWindow window = {});
/// The answering ends.
void StopServingRaise();

enum class SecondStart {
    Ours,   ///< no other copy, or it has ended meanwhile: the lock is taken
    NoLock, ///< the lock file can't be made
    Front,  ///< another copy is open and in front now: nothing more to do
    Behind, ///< another copy is open and the player has to get to it
};

/// Takes the lock on `user`. When another copy has it, that one is asked to come forward at once.
/// While it doesn't answer or has no window (closing, or still starting), this waits for the lock
/// and asks again, for up to `wait`. Makes a QCoreApplication for the time if there's none.
SecondStart TakeOrRaise(InstanceLock& lock, const std::string& user, int& argc, char** argv,
                        std::chrono::milliseconds wait = std::chrono::seconds(20));

} // namespace UprisingVr

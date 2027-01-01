// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/gently.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "common/logging/log.h"

namespace UprisingVr::Shaders {

double Pace::Rest(double worked, std::optional<float> cpu_c) {
    if (!cpu_c) {
        return worked; // half the time
    }
    if (*cpu_c >= kHot && !hot) {
        hot = true;
        rested = 0.0;
    } else if (*cpu_c <= kCool) {
        hot = false;
    }
    if (!hot) {
        return worked / 4;
    }
    if (*cpu_c < kStop && rested >= kTrickle) {
        rested = 0.0;
        return 0.0;
    }
    rested += kLook;
    return kLook;
}

void HeadsetWatch::Seen::Frame(Clock::time_point now) {
    // At 72 to 144 Hz several pictures are missing then.
    constexpr auto kLate = std::chrono::milliseconds(50);
    const auto before = last.exchange(now);
    if (running && before != Clock::time_point{} && now - before > kLate) {
        late = now;
    }
}

void HeadsetWatch::Seen::Runs(bool runs) {
    last = Clock::time_point{}; // the first one after a pause isn't late
    running = runs;
}

bool HeadsetWatch::Seen::Struggles(Clock::time_point now) const {
    constexpr auto kSettles = std::chrono::seconds(5);
    constexpr auto kMissing = std::chrono::milliseconds(100);
    if (!running) {
        return false; // nobody wears it, or there's none
    }
    const auto was_late = late.load(), was = last.load();
    return (was_late != Clock::time_point{} && now - was_late < kSettles) ||
           (was != Clock::time_point{} && now - was > kMissing);
}

void LowestPriority() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
#else
    const pid_t thread = static_cast<pid_t>(syscall(SYS_gettid));
    const sched_param none{};
    const bool nice = setpriority(PRIO_PROCESS, thread, 19) == 0;
    const bool idle = sched_setscheduler(thread, SCHED_IDLE, &none) == 0;
#ifdef __ANDROID__ // an app is ended for a call Android does not let it make, and this may be one
    const bool drive = true;
#else
    constexpr int kIoprioWhoProcess = 1;
    constexpr int kIoprioIdle = 3 << 13;
    const bool drive = syscall(SYS_ioprio_set, kIoprioWhoProcess, thread, kIoprioIdle) == 0;
#endif
    if (!nice || !idle || !drive) {
        LOG_WARNING(Frontend, "shaders: nice {}, idle class {}, idle drive class {}", nice, idle,
                    drive);
    }
#endif
}

} // namespace UprisingVr::Shaders

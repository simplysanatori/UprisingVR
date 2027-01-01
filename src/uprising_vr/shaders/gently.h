// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Keeps the preparing (prepare.h) out of the headset's way. On the Steam Frame the player wears the
// computer it runs on: SteamVR's own threads need the same cores, and a hot processor slows all of
// them down.

#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>

#include "common/common_types.h"

namespace UprisingVr::Shaders {

/// When to work and when to rest, from the processor's temperature. No clock and no sensor in it.
class Pace {
public:
    static constexpr float kHot = 80.0f;  ///< rests from here
    static constexpr float kCool = 70.0f; ///< until here
    static constexpr float kStop = 88.0f; ///< nothing at all from here
    static constexpr double kLook = 0.5;  ///< seconds from one look at the sensor to the next
    /// So long between two pieces of work while it stays between the two: some places are never
    /// cooler.
    static constexpr double kTrickle = 10.0;

    /// The seconds to rest before asking again; 0: work. `worked`: seconds since the last answer of
    /// 0, or 0 while resting. `cpu_c`: nothing when there's no sensor.
    double Rest(double worked, std::optional<float> cpu_c);
    bool Hot() const {
        return hot;
    }

private:
    bool hot = false;
    double rested = 0.0;
};

/// Whether the headset gets its pictures in time, as the page's own XR loop sees it.
class HeadsetWatch {
public:
    using Clock = std::chrono::steady_clock;
    /// Listens to frame_xr, when it's up.
    HeadsetWatch();
    ~HeadsetWatch();
    HeadsetWatch(const HeadsetWatch&) = delete;
    HeadsetWatch& operator=(const HeadsetWatch&) = delete;

    /// The pictures came late in the last seconds, or don't come at all.
    bool Struggles() const {
        return seen->Struggles(Clock::now());
    }
    /// SteamVR ended the session.
    bool Gone() const {
        return seen->gone;
    }

    struct Seen {
        void Frame(Clock::time_point now);
        void Runs(bool runs);
        bool Struggles(Clock::time_point now) const;

        std::atomic_bool gone{false};
        std::atomic_bool running{false};
        std::atomic<Clock::time_point> last{};
        std::atomic<Clock::time_point> late{};
    };

private:
    std::shared_ptr<Seen> seen; ///< the XR loop may still have it after this
    int frames = 0;
    int states = 0;
};

/// This thread from now on only gets what no other one wants, of the processor and of the drive.
void LowestPriority();

} // namespace UprisingVr::Shaders

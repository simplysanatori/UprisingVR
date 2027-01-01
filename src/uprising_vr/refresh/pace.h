// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// How fast the game goes: the display's rate where the PC can, the console's 60 where it can't.
// Pure (tests/refresh.cpp); app.cpp asks at each of the game's VBlanks.

#pragma once

#include <algorithm>
#include <utility>

namespace UprisingVr::Refresh {

inline constexpr double kMost = 144.0; ///< pictures a second, for now

/// The game's rate on a display with this many pictures a second. 0: the console's, the display
/// has no more. Above kMost a whole part of the display's rate, so that each picture is on it as
/// long as the next (240: 120), where there is one near enough, else kMost.
constexpr double RateFor(double display) {
    if (!(display >= 70.0) || display > 1000.0) {
        return 0.0;
    }
    if (display <= kMost + 0.5) {
        return display;
    }
    for (int part = 2; part <= 9; ++part) {
        if (const double rate = display / part; rate <= kMost + 0.5) {
            return rate >= 110.0 ? rate : kMost;
        }
    }
    return kMost;
}

/// Falls back to 60 before the game gets slower, and tries again when there is room.
class Pace {
public:
    struct VBlank {
        double emulated_ms = 0.0; ///< of the game's time since the last one
        double work_ms = 0.0;     ///< the PC worked for it, without waiting
        double guest_ms = 0.0;    ///< of the game's time its processor worked
        bool building = false;    ///< shaders were built: not a measure
        int updates = 1;          ///< the game made
    };

    /// The game loses time once more than 25 ms are owed (FrameLimiter): kOwed for kInARow VBlanks
    /// is too much. One long picture isn't (a state is saved), it counts for kOnce at most.
    static constexpr double kOwed = 12.0, kOnce = 5.0;
    static constexpr int kInARow = 4;
    /// So much of the time is let go: a display that is a hair slower than it says holds the game
    /// back without the PC being slow.
    static constexpr double kLet = 0.005;
    /// Updates too few, the same for the game's own processor. (Two for a picture that took two
    /// VBlanks are right: it makes up for them itself.) So many VBlanks without one in a row are no
    /// slow game but one that loads (or stands), and what comes right after isn't measured.
    static constexpr double kMissed = 4.0, kMissesLet = 0.03;
    static constexpr int kLoads = 8;
    static constexpr double kAfter = 1000.0;
    /// Of a picture's time, as measured at 60: go on. A PC that has little to do goes slower to
    /// save power, a picture that takes 5 ms at 120 took 8 at 60 on one: so with less room than
    /// that it may still work, and is tried, but only after a wait that is longer by kMaybe.
    static constexpr double kRoom = 0.70, kGuestRoom = 0.85, kMaybeRoom = 1.25, kMaybe = 8.0;
    /// Half a second at a time; one without room takes back so many with it.
    static constexpr double kBack = 4.0, kStretch = 500.0, kWait = 8000.0,
                            kMostWait = 300000.0; ///< ms
    static constexpr double kHeld = 60000.0;      ///< ms at the display's rate: that was no mistake

    /// Whether the time to the next VBlank is to be the display's (`fast_ms`).
    bool Next(const VBlank& v, double fast_ms) {
        const int still = std::exchange(still_, v.updates > 0 ? 0 : still_ + 1);
        if (still_ >= kLoads || still >= kLoads) {
            after_ = std::max(after_, kAfter);
        }
        // A state's load is a jump in the game's time.
        const double passed = std::clamp(v.emulated_ms, 0.0, 50.0);
        after_ = std::max(after_ - passed, 0.0);
        if (after_ > 0.0 || v.building || v.emulated_ms <= 0.0 || v.work_ms > 250.0) {
            Forget();
            return fast_;
        }
        since_ += v.emulated_ms;
        if (!fast_) {
            return Slow(v, fast_ms);
        }
        if (v.updates > 0) {
            missed_ = std::max(missed_ + still + 1 - v.updates - kMissesLet, 0.0);
        }
        return Fast(v);
    }
    bool IsFast() const {
        return fast_;
    }
    /// Something else began (a state was loaded, the window is back): not a measure for a while.
    void Rest() {
        after_ = 2.0 * kAfter;
    }
    /// How far behind it was as it fell back to 60.
    double OwedMs() const {
        return owed_ms_;
    }
    double Missed() const {
        return missed_then_;
    }

private:
    bool Fast(const VBlank& v) {
        owed_ = std::max(owed_ + std::min(v.work_ms - (1.0 + kLet) * v.emulated_ms, kOnce), 0.0);
        row_ = owed_ > kOwed ? row_ + 1 : 0;
        if ((row_ >= kInARow && still_ == 0) || missed_ > kMissed) {
            owed_ms_ = owed_;
            missed_then_ = missed_;
            wait_ = since_ >= kHeld ? kWait : std::min(wait_ * 2.0, kMostWait);
            Turn(false);
        }
        return fast_;
    }
    bool Slow(const VBlank& v, double fast_ms) {
        time_ += v.emulated_ms;
        work_ += v.work_ms;
        guest_ += v.guest_ms;
        ++vblanks_;
        if (time_ < kStretch) {
            return false;
        }
        const double all = fast_ms * vblanks_;
        if (guest_ >= kGuestRoom * all || work_ >= kMaybeRoom * all) {
            room_ = std::max(room_ - kBack * time_, 0.0);
        } else {
            room_ += work_ < kRoom * all ? time_ : time_ / kMaybe;
        }
        Forget();
        if (room_ >= wait_) {
            Turn(true);
        }
        return fast_;
    }
    void Turn(bool fast) {
        fast_ = fast;
        since_ = room_ = 0.0;
        Forget();
    }
    void Forget() {
        time_ = work_ = guest_ = owed_ = missed_ = 0.0;
        vblanks_ = row_ = 0;
    }

    bool fast_ = true;
    double since_ = 0.0, wait_ = kWait / 2.0, room_ = 0.0, after_ = 0.0;
    double time_ = 0.0, work_ = 0.0, guest_ = 0.0, owed_ = 0.0, missed_ = 0.0;
    double owed_ms_ = 0.0, missed_then_ = 0.0;
    int vblanks_ = 0, row_ = 0, still_ = 0;
};

} // namespace UprisingVr::Refresh

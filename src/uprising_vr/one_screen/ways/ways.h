// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The three ways to play, changed while the game runs. The way in force isn't kept anywhere: it is
// what the app does now (a VR session or not, Immersive Mode), looked at on each VBlank of the
// game, so whatever changed it (a card, the chord, the window's button) goes the same road.
// On a change, all in one VBlank: its values, its camera shape, the patches (the game's hook runs
// right after, frame_xr/kiu_hooks.cpp), its aim with the reticle in the middle, its picture.
//
// Where the next parts go: kPolicy says who aims and turns in a way (the window's aim: J3).

#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include "uprising_vr/one_screen/ways/way_values.h"

namespace UprisingVr::Ways {

/// What the app does now.
struct State {
    bool vr = false;             ///< the game is on view in a headset
    uint32_t immersive_mode = 0; ///< Settings vr_immersive_mode
};
/// The way that is; None: a VR mode this app doesn't offer (the game's own picture, nothing of
/// ours).
Way WayOf(const State& state);

/// Who does it where the headset doesn't have the camera.
struct Policy {
    bool aims = false;  ///< the app puts the game's reticle where the player points
    bool turns = false; ///< the right stick turns the land camera
};
Policy PolicyOf(Way way);

enum class Change {
    None,
    Start, ///< the first of a run: the run's own settings were read again
    Way,   ///< another way than at the last VBlank, the player's choice
};

/// Angel's Aim has nothing in a room's battle (Together's arena and match): his player isn't Pit's
/// actor, so there is no eye, no hand and no shot of ours, only the game's camera all around the
/// player. So it rests there and the game is on the big screen, until the next menu. The player's
/// pick stays Angel's Aim.
class Rest {
public:
    enum class Do {
        Nothing,
        Begin, ///< to the big screen
        End,   ///< back to Angel's Aim
    };
    /// At each look at the way. `room`: FrameWay::Picture::room.
    Do Update(bool room, Way way);
    /// The big screen was picked, or the game stops. True: it rested.
    bool Drop();

private:
    bool rests_ = false;
};

class Keeper {
public:
    /// `file`: where the values are kept. Before the game starts.
    void Open(std::string file);

    // `run`: which start of the game it is, counted from 1. A start reads the settings from the
    // app's own file again, whichever way they were saved in: until Update has seen the run they
    // are no way's.

    /// A VBlank of the game, the way that is now.
    Change Update(Way way, uint32_t run);
    /// What the player changed since, into the file. While a game runs, any thread.
    void Capture(uint32_t run);
    /// The same as the game stops, the last time for this run: what is set after it is no way's.
    void Stop(uint32_t run);

    Way Now() const;
    Store Copy() const;

private:
    void CaptureLocked(uint32_t run);
    void SaveLocked();
    /// A file from before a setting was in the table: what the player had set until now is Angel's
    /// Aim's, not that way's starting value. At the first VBlank, nothing applied yet.
    void FillAngelsAimLocked();

    mutable std::mutex mutex_;
    std::string file_;
    Store store_, saved_;
    Way now_ = Way::None;
    uint32_t run_ = 0, stopped_ = 0; ///< the last run Update saw, and Stop
    /// What was set when run `read_run_` started: what differs at its first VBlank is the player's,
    /// from the menu while the game loaded.
    Values read_;
    uint32_t read_run_ = 0;
};

} // namespace UprisingVr::Ways

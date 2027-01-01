// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: a save state brings the game's code and its open game files along. Loaded into a run
// with mods, a state made without them leaves them out until the game starts again. This says when
// that happened. Off unless an app asks for it (g_on), Azahar VR doesn't.

#pragma once

#include <atomic>
#include <cstddef>
#include <span>
#include <vector>
#include "common/common_types.h"

namespace Core::StateMods {

inline std::atomic<bool> g_on{false};

/// A byte of the code that this run's mods changed.
struct Spot {
    std::size_t at = 0;
    u8 before = 0, after = 0;
    bool operator==(const Spot&) const = default;
};
/// Some of them, spread over the whole code. Empty: no mod changes it.
std::vector<Spot> SpotsOf(std::span<const u8> before, std::span<const u8> after);
/// `code` has the game's own bytes at them and not the mods'.
bool Without(std::span<const u8> code, std::span<const Spot> spots);

/// A game starts, with the code its mods changed. Emulation thread, as the next three.
void NewRun(u64 title_id, std::vector<Spot> spots);
/// A state starts to load.
void LoadStarts();
/// The state's game files are the game's own, this run's have a mod's among them.
void FilesWithoutMods();
/// The state's code is here.
void CodeLoaded(u64 title_id, std::span<const u8> code);

/// The game plays without a mod that this run has. Any thread.
bool LeftOut();

} // namespace Core::StateMods

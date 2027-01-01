// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What changes in Kid Icarus's own code when its updates come faster than 60 a second. Nearly all
// of it goes by an update's length (STEP) and a picture's seconds (SECONDS), found by UprisingHack
// (MIT, am/variable_step.rs), so those two are made shorter. What is left counts whole updates.
// That goes by the gate: open once every 60th of a second, counted in the update itself, so that
// such a thing counts as often as at 60.
//
// Each place is one instruction that goes through words of ours in the text segment's unused tail,
// past the shared hooks' (frame_xr/input/kiu_hooks.h). Pure: the words only (tests/refresh.cpp).

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace UprisingVr::Refresh {

inline constexpr uint32_t kCave = 0xC95A00, kCaveEnd = 0xC95F00;

/// The data at the cave's start: what the stubs read, words from kCave.
enum Data : uint32_t {
    kShare,     ///< f32 an update's length, in 60ths (1: the console's rate)
    kInverse,   ///< f32 1 / kShare
    kPhase,     ///< f32 the 60th so far (STEP's stub counts it)
    kGate,      ///< f32 0, or kInverse in the update that ends a 60th
    kTick,      ///< u32 0, or 1 in that update
    kUpdates,   ///< u32 the updates so far
    kZero,      ///< f32 0
    kOne,       ///< f32 1
    kNearOne,   ///< f32 as good as 1: the phase is a sum
    kSixtieths, ///< u32 the 60ths that VBlanks ended (the app counts them)
    kSeen,      ///< u32 those before this update
    kElapsed,   ///< u32 those since the update before: more than one after a long picture
    kScaled,    ///< f32 each Kind::Constant place's constant, times kShare
    kScaledEnd = kScaled + 4,
    kDataWords = kScaledEnd,
};

enum class Kind : uint8_t {
    Step,     ///< the update's length is stored: shorter, and the 60ths are counted
    Seconds,  ///< the VBlanks' seconds: shorter
    Count,    ///< adds or takes one an update: only when the gate is open
    Constant, ///< loads seconds that an update stands for: shorter
    Gated,    ///< a time that starts again from 0 each time: moves by whole 60ths
    Elapsed,  ///< loads how many VBlanks passed: the 60ths since the update before
    Entry,    ///< a function's first instruction: it returns at once unless the gate is open
    Skip,     ///< the instruction after this one runs only when the gate is open
};

struct Site {
    Kind kind;
    uint32_t eur, usa; ///< where (0: not in this game)
    uint32_t game;     ///< the instruction there, the same in both games
    /// Constant: its bits. Gated: the s register, plus kBefore where it is changed before the
    /// instruction and not after it.
    uint32_t value = 0;
};
inline constexpr uint32_t kBefore = 0x100;

std::span<const Site> Sites();

struct Word {
    uint32_t address, value;
    bool operator==(const Word&) const = default;
};
struct Branch {
    uint32_t address, game, ours;
};
/// All of it for one game: first the stubs, that are written once and stay (a thread may be in
/// one), then the branches to them, that are what turns it on and off.
struct Code {
    std::vector<Word> stubs;
    std::vector<Branch> branches;
};
Code MakeCode(bool usa);

/// `share`, or the next number up whose gate gives the 60ths back to the bit (one of them, three
/// of them, and one in seconds: what the game adds to its times): it asks whether such a sum is
/// more than a whole number, and a hair too much is a shot too early.
float Exact(float share);

/// The data words that go with an update's length of `share` 60ths. Not among them is what the
/// stubs and the app count.
std::vector<Word> DataFor(float share);
/// What those are to begin with: an open gate.
std::vector<Word> FirstData();

/// A branch into the cave from `address`, of this version or another.
bool IntoCave(uint32_t address, uint32_t word);

} // namespace UprisingVr::Refresh

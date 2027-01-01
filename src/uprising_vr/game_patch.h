// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The app's own changes to Kid Icarus's code, each a switch: one instruction is another, or goes
// through a few words of ours in the text segment's unused tail. The tail's use, from 0xC95A00 on
// (what is before that is frame_xr/input/kiu_hooks.h's):
//   0xC95A00  refresh/game_code.h
//   0xC95C4C  five numbers of one_screen/hud/dim.h's
//   0xC95C60  what the player can change about Pit and his camera
//   0xC95DA0  one eye's picture without 3D (play/one_eye.h)
//   0xC95E38  where the game's own HUD fades (one_screen/hud/dim.h)
//   0xC95E80  the view's angle (one_screen/shape/view_angle.h)
//   0xC95ECC  whom the HUD fades for (one_screen/hud/dim.h)
//   0xC95F00  the end
// The words are looked at anew with each run of the game and each loaded state, and a save state is
// made without them: another program that loads it wouldn't know them.
//
// Pure but for the last part (game_patch.cpp).

#pragma once

#include <functional>
#include <optional>
#include "uprising_vr/refresh/patch.h"

namespace UprisingVr::GamePatch {

using Refresh::Branch;
using Refresh::Code;
using Refresh::Run;
using Refresh::Word;
using Refresh::Words;

inline constexpr uint32_t kPitWords = 0xC95C60, kViewWords = 0xC95E80;
inline constexpr uint32_t kFadeWords = 0xC95E38;
inline constexpr uint32_t kDimMore = 0xC95C4C, kDimWords = 0xC95ECC;
inline constexpr uint32_t kWordsEnd = Refresh::kCaveEnd;

/// b (or with a condition) from one address to another.
constexpr uint32_t B(uint32_t from, uint32_t to, uint32_t condition = 0xE0000000u) {
    return condition | 0x0A000000u | (((to - from - 8u) >> 2) & 0x00FFFFFFu);
}

class Switch {
public:
    explicit Switch(Code (*make)(bool usa)) : make_{make} {}
    /// At a VBlank. What is there now: in (true) or the game's own.
    bool Set(Words& words, const Run& run, bool on) {
        if (run_ != run) {
            if (!run_ || run_->usa != run.usa) {
                code_ = make_(run.usa);
            }
            run_ = run;
            on_.reset();
        }
        if (on_ == on) {
            return on;
        }
        for (const Branch& b : code_.branches) {
            const uint32_t word = words.Read(b.address);
            if (word != b.game && word != b.ours && !Refresh::IntoCave(b.address, word)) {
                return false; // somebody else's: looked at again the next time
            }
        }
        const auto write = [&](uint32_t at, uint32_t value) {
            if (words.Read(at) != value) {
                words.Write(at, value, true);
            }
        };
        if (on) {
            for (const Word& w : code_.stubs) {
                write(w.address, w.value);
            }
        }
        for (const Branch& b : code_.branches) {
            write(b.address, on ? b.ours : b.game);
        }
        on_ = on;
        return on;
    }
    /// Before a save state; the next Set puts it in again.
    void TakeOut(Words& words) {
        if (run_ && on_ == true) {
            Set(words, *run_, false);
            on_.reset();
        }
    }

private:
    Code (*make_)(bool usa);
    Code code_;
    std::optional<Run> run_;
    std::optional<bool> on_; ///< none: not known
};

/// The running game's memory and which run it is, on the emulation thread at a VBlank; false: no
/// game this app knows is running.
bool WithGame(const std::function<void(Words& words, const Run& run)>& use);
/// Called before each save state with the game's memory (Switch::TakeOut); at the app's start.
void AddBeforeState(void (*out)(Words& words));
/// Sets the save state's hook again: a game's start clears it. Each VBlank.
void Keep();

} // namespace UprisingVr::GamePatch

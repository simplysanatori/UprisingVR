// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Without 3D the window and the big screen show the left eye's picture, but the game draws the
// right one's too, 3D slider at 0 or not. Each part of the top screen that it draws once per eye
// (the world, the HUD, the texts) turns to the right eye with the same function and then back; here
// that function goes straight to where the part turns back. The places and the way are
// UprisingHack's (MIT, its Single View), these numbers looked up in both games' code. Parts that
// aren't in the list draw both.
//
// Pure (tests/play.cpp); app.cpp has the game's memory.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include "common/frame_way.h"
#include "uprising_vr/game_patch.h"

namespace UprisingVr::Play {

struct RightEye {
    uint32_t from = 0;   ///< where the function that turns to an eye returns to
    uint32_t to = 0;     ///< where the part turns back to the left eye, or is done
    bool second = false; ///< of a loop over both eyes, whose counters end as after both
};
using RightEyes = std::array<RightEye, 9>;
const RightEyes& RightEyesOf(bool usa);

GamePatch::Code OneEyeCode(bool usa);

/// `has_3d`: both of the game's eyes are wanted that way, always in Angel's Aim.
constexpr bool LeavesOut(Common::FrameWay::Way way, bool has_3d) {
    using enum Common::FrameWay::Way;
    return (way == Window || way == BigScreen) && !has_3d;
}
/// Whether the left eye's picture is to be shown to both (Common::FrameWay::Now::one_eye): always
/// on the big screen without 3D (the window shows one anyway), and until the right one is new.
constexpr bool LeftForBoth(Common::FrameWay::Way way, bool has_3d, bool right_eye_new) {
    using enum Common::FrameWay::Way;
    return way != None && (has_3d ? !right_eye_new : way == BigScreen);
}

/// The right eye's picture on view is a whole one of the game's, no older than the left one's.
/// False while it's left out, and after that until the pictures from before are gone: show the left
/// one to both. Said at each VBlank, before its picture goes out; true with no game running. Any
/// thread.
inline std::atomic<bool> g_right_eye_new{true};

/// When that is.
class RightEyeAge {
public:
    /// The pictures the game shows after the right eye comes back, up to the first one that has a
    /// whole one: one may be done and waiting, and the next half drawn.
    static constexpr uint64_t kPictures = 3;
    /// At a VBlank. `shown`: how many pictures the game has put on the top screen; not VBlanks, one
    /// picture can take several.
    bool Step(const GamePatch::Run& run, bool left_out, uint64_t shown) {
        // A loaded state may have been made without it.
        const bool loaded = run_ && run_ != run;
        run_ = run;
        if (left_out || was_left_out_ || loaded) {
            since_ = shown;
        }
        was_left_out_ = left_out;
        if (since_ && !left_out && shown - *since_ >= kPictures) {
            since_.reset();
        }
        return !since_;
    }

private:
    std::optional<GamePatch::Run> run_;
    bool was_left_out_ = false;
    std::optional<uint64_t> since_; ///< none: it's new
};

} // namespace UprisingVr::Play

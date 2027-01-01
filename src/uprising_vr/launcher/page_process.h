// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <string>

namespace UprisingVr {

inline constexpr const char* kStartPage = "--start-page";
inline constexpr const char* kShaderPage = "--shader-page"; ///< builds the game's shaders

/// The page was closed without going on.
inline constexpr int kPageQuit = 5;
/// Start Fresh on a copy that isn't finished: it's to be taken back (Copy::Undo).
inline constexpr int kPageTakeBack = 6;

/// Runs `program PAGE MODE` and waits for it. A process of its own, because the window
/// saves its settings when it closes, over anything copied before that. Returns its exit code, -1
/// when it crashed or couldn't start. A signal to end goes on to it, and it ends with this one.
/// Android has an activity for it (android/app.h).
///
/// `user`: our user folder; what VR shows once at the first start is kept for the game.
/// `game`: the one that can't be played, "" for the first start's page.
/// `page`: kStartPage or kShaderPage, which needs a game that can be played.
int RunPageProcess(const char* program, const std::string& mode, const std::string& user,
                   const std::string& game = {}, const char* page = kStartPage);

} // namespace UprisingVr

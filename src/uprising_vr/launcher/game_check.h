// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <span>
#include <string>

#include "common/common_types.h"

namespace UprisingVr {

/// Whether a file is a Kid Icarus: Uprising the app can play: the European game or USA Rev 1. The
/// others would start, with Angel's Aim off and nothing to say why.
enum class GameCheck {
    Usable,
    Missing,      ///< no such file
    OtherGame,    ///< another game, or no 3DS game
    OtherVersion, ///< Japan, or the European title with code the app doesn't know
    FirstUsa,     ///< the American title with other code: the first revision
    Encrypted,
    NeedsInstall, ///< a .cia
    Damaged,      ///< the right title, but its code can't be read, or a file that can't be opened
};

struct CheckedGame {
    GameCheck check = GameCheck::Missing;
    u64 title = 0;             ///< 0 when it couldn't be read
    const char* build = "";    ///< "European game", "USA Rev 1" when usable

    bool Usable() const {
        return check == GameCheck::Usable;
    }
    /// Kid Icarus: Uprising, if not one the app can play.
    bool IsTheGame() const;
};

/// Reads the file's header and, for the two titles, its code. Never writes. Uses the mods in the
/// app's own user folder as a start would (a code.bin there replaces the game's), so the folders
/// have to be set first (FileUtil::SetUserPath).
CheckedGame CheckGame(const std::string& path);

/// The title and code check alone: `code` is the unpacked .code section, its first byte is at
/// 0x100000 in the running game.
CheckedGame CheckCode(u64 title, std::span<const u8> code);

/// What the player is told; "" for Usable. Drafts.
const char* MessageFor(GameCheck check);
/// No game anywhere. Draft.
inline constexpr const char* kNoGameMessage = "Choose your copy of Kid Icarus: Uprising.";

} // namespace UprisingVr

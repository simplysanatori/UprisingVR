// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <string>
#include <vector>

#include "common/common_types.h"
#include "uprising_vr/launcher/game_check.h"

namespace UprisingVr {

/// GamePlaces::folder as the player is told: ~/ and this.
inline constexpr const char* kGameFolder = "Games/UprisingVR";

/// Where the game may be, besides the command line.
struct GamePlaces {
    /// An emulator's folders: its settings file and its SD card folder ("" or missing: none).
    struct Emulator {
        std::string config;
        std::string sdmc;
        std::string games{}; ///< a game folder its settings needn't name, with its subfolders
    };
    std::string saved;            ///< the file with the last game's path
    Emulator own;                 ///< the app's own user folder
    std::vector<Emulator> azahar; ///< Azahar VR's, only ever read
    std::string folder;           ///< where the player is told to put the game; "" none
    /// `folder` in a sentence: "Put it in ...".
    std::string told = std::string{"the folder "} + kGameFolder + " in your home folder";
};

enum class GameSource { CommandLine, Saved, OwnFolder, Installed, AzaharFolder, AzaharInstalled };
const char* SourceName(GameSource source);

struct FoundGame {
    std::string path; ///< "" when there's no usable game; `message` then says why
    GameSource source = GameSource::CommandLine;
    CheckedGame game;
    std::string message;
    std::string wrong; ///< the file `message` is about, "" when it's about none
};

/// The usual places. After the user folder is set.
GamePlaces DefaultPlaces();

/// In this order: the path that was asked for (then nothing else is tried), the last game's, the
/// folder the player is told of, an installed copy in the app's own folder, Azahar VR's game
/// folders and installed titles. The
/// first one the app can play. When none is: what was wrong with the first Kid Icarus on the way,
/// else that the last game is gone, else that there's none.
FoundGame FindGame(const std::string& asked, const GamePlaces& places);

/// The installed main file of a title under an SD card folder, "" when there's none.
std::string InstalledPath(const std::string& sdmc, u64 title);

std::string ReadSavedPath(const std::string& file);
/// Whole or not at all (a temporary file, then a rename).
bool WriteSavedPath(const std::string& file, const std::string& path);

} // namespace UprisingVr

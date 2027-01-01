// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace UprisingVr {

/// What the game finder needs of Azahar's qt-config.ini. Only ever read.
struct AzaharConfig {
    struct GameDir {
        std::string path;
        bool deep = false; ///< with its subfolders
    };
    std::vector<GameDir> game_dirs; ///< the player's folders, in order (not Installed and System)
    std::string sdmc;               ///< the SD card folder, when the player moved it; else ""
};

/// From the file's text, as QSettings writes it (Paths\gamedirs\N\path under [UI]).
AzaharConfig ParseAzaharConfig(std::string_view text);

/// The Steam Frame's Azahar VR (steam-frame/azaharframe.sh), its user folder with a slash. Beside
/// our own under $XDG_DATA_HOME, so a run with folders of its own never reads the player's.
std::string FrameAzaharUser();

/// A value as QSettings writes it: quotes, \" \\ \n and \xNNNN taken out. UTF-8.
std::string IniValue(std::string_view raw);

} // namespace UprisingVr

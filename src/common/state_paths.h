// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: a save state keeps the full path of every folder the game had open: its save, its
// extra data, the SD card, the console's own storage, the mods. Loaded in another app, on another
// device or after the user folder moved, those are another app's folders, or none. Here each one
// becomes the same place in the folders of the app that's running. The state itself doesn't change.

#pragma once

#include <string>
#include <string_view>

namespace Common::StatePaths {

/// The running app's folders, each with a slash at its end.
struct Roots {
    std::string sdmc;
    std::string nand;
    std::string load;
};
Roots OurRoots();

/// Anything in a title's save, in extra data or in system save data, by the console's own folders
/// in the path ("Nintendo 3DS/<id>/<id>/", "data/<id>/extdata/", "data/<id>/sysdata/"). A path
/// with none of them comes back as it is.
std::string SaveHere(std::string_view saved, const Roots& roots);

/// The NAND archives' folder: "rw/" or "ro/".
std::string NandHere(std::string_view saved, const Roots& roots);

/// A game's mods, by "mods/<title>/". Anything else comes back as it is.
std::string ModsHere(std::string_view saved, const Roots& roots);

/// A 3GX plugin on the SD card. `asked`: the path a homebrew asked for ("/..."), or "".
std::string PluginHere(std::string_view saved, std::string_view asked, const Roots& roots);

/// On the running app's SD card or in its NAND: the only places a game's open file can be.
bool IsOurs(std::string_view path, const Roots& roots);

} // namespace Common::StatePaths

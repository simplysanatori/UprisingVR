// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Whether the game's shaders are to be built before it's played (prepare.h does it), and what they
// were built for: config/prepare-shaders.txt.

#pragma once

#include <string>
#include <string_view>

namespace UprisingVr::Shaders {

struct Prepared {
    enum class Wish { Unasked, Yes, No };
    Wish wish = Wish::Unasked;
    std::string vr;   ///< the key it's done for in the headset
    std::string flat; ///< and in the window
    /// It began and neither came to its end nor was skipped: it crashed, was killed, or SteamVR
    /// quit. The player is asked again then: it never begins by itself after that.
    bool unfinished = false;
    std::string cache; ///< the driver's cache file, that has it, from the user folder on; "" when
                       ///< it couldn't be built
    std::size_t cache_size = 0;
};

Prepared ReadPrepared(const std::string& user);
bool WritePrepared(const std::string& user, const Prepared& prepared);
/// The row in the settings.
bool Wanted(const std::string& user);
void Want(const std::string& user, bool wanted);

/// What's built is of use as long as all of this is the same. `list`: the list's bytes; `drivers`:
/// Vulkan::DriverNames; `settings`: qt-config.ini's text, `game`: that of the game's own
/// settings, of which what changes a shader or a pipeline counts and only where it isn't the
/// default.
std::string KeyFor(std::string_view list, std::string_view drivers, std::string_view app,
                   std::string_view settings, std::string_view game, bool vr);

/// Built for this key, and the driver's cache is still there: not much smaller than it was then, as
/// one the driver began anew would be.
bool Done(const std::string& user, const Prepared& prepared, const std::string& key, bool vr);
/// The page asks before it builds.
bool Asks(const Prepared& prepared);
/// There's something to ask or to build.
bool Needed(const std::string& user, const Prepared& prepared, const std::string& key, bool vr);

} // namespace UprisingVr::Shaders

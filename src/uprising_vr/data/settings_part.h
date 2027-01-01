// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Which of Azahar VR's settings come along, and how they get into this app's files. Text in, text
// out: the lines are carried over as QSettings wrote them, a value with its \default and
// \use_global lines, because the reader needs those too.

#pragma once

#include <span>
#include <string>
#include <string_view>

#include "common/common_types.h"

namespace UprisingVr::Copy {

/// The keys of qt-config.ini's [VR] that are copied: the headset's, the controls', and this
/// game's where the player set them for every game. Nothing else of that file is, but for
/// [Controls] (whole) and, with a texture pack, [Utility]'s three (kPackKeys). So no folder, no
/// account, no window setting, and nothing of the DS, GBA or other games'.
std::span<const std::string_view> GlobalKeys();
/// custom_textures, preload_textures, async_custom_loading.
std::span<const std::string_view> PackKeys();

/// The part of Azahar VR's qt-config.ini that is copied.
std::string GlobalPart(std::string_view ini, bool with_pack);
/// Azahar VR's file for the game: all of it, but for the way to play (Immersive Mode other than
/// Angel's Aim, which the first start has anyway: Off would be the big screen here), and a screen
/// shader the player picked from Azahar VR's own folder.
std::string GamePart(std::string_view ini);

/// `ours` with everything of `part` in it: a value replaces ours, [Controls] as a whole (its
/// profiles are a numbered list).
std::string MergeIni(std::string_view ours, std::string_view part);

/// The lines of a "one line per game" file (the screens' places) that are this title's.
std::string LinesOf(std::string_view text, u64 title);
/// `ours` with `lines` in place of its own for the same titles.
std::string MergeLines(std::string_view ours, std::string_view lines);

} // namespace UprisingVr::Copy

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What PipelineCache::Prepare has built, as small files of a few megabytes, each written once: the
// driver's cache of a whole game can have hundreds, and copying and writing all of it again and
// again stalls the headset. A piece is a driver cache of its own with the names of what was built
// into it. The game reads them beside the title's .bin until they're merged into it.

#pragma once

#include <atomic>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "common/common_types.h"

namespace Vulkan::CachePieces {

struct Piece {
    std::vector<u64> built;
    std::vector<u8> cache;
};

/// The folder's pieces, oldest first.
std::vector<std::string> List(const std::string& folder);
/// A new one, through a temporary file. False when it can't be written.
bool Write(const std::string& folder, const Piece& piece);
/// Nothing when it's cut short or damaged.
std::optional<Piece> Read(const std::string& path);

/// Writes a file through a temporary one, a megabyte at a time with a pause after each, so that the
/// drive and the memory are never full of it. `hurry`: from then on without the pauses.
bool WriteSlowly(const std::string& path, std::span<const u8> data, const std::atomic_bool& hurry);

} // namespace Vulkan::CachePieces

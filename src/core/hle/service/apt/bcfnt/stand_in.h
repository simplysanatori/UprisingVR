// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The font that stands in for a 3DS's own has no ~ and no ～ (U+FF5E): it shows its question mark
// for them. Their places are in it, with their widths, but empty and not in its table. And the
// second L and R of a 3DS's (U+E052, U+E053) are boxes, all the codes there have the same. Pure
// (tests/core/bcfnt_stand_in.cpp). What it does have beside ASCII is mostly broken pictures (é, ö,
// ß, ¿, the quotes, the wide A and B): those are drawn anew from its letters.

#pragma once

#include <cstddef>
#include <span>
#include "common/common_types.h"

namespace Service::APT::BCFNT {

/// Draws the two and puts them in the table, draws the broken ones anew, and has the boxes show the first L and R (U+E004,
/// U+E005). `memory` starts with the font as it is in its file (a
/// CFNT, not relocated yet) and has room after it. The font's size after that; 0: it's another
/// font, or it has them, and nothing was changed.
std::size_t MendStandIn(std::span<u8> memory);

} // namespace Service::APT::BCFNT

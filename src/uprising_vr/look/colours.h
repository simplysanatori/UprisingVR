// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The look's colours, 0xRRGGBB.

#pragma once

#include <cstdint>

namespace UprisingVr::Look::Colour {

inline constexpr uint32_t kInk = 0x0A0807;
inline constexpr uint32_t kPurple = 0x3A3966; ///< the bars' words and icons, 5.2 : 1 on their grey
inline constexpr uint32_t kPoint = 0xF00000;  ///< the thin rim of what I point at
inline constexpr uint32_t kDanger = 0xB00000;

// The dialog's two buttons: the chosen one peach in black, the others cream in tan.
inline constexpr uint32_t kChosen = 0xFFAB87;
inline constexpr uint32_t kChosenRing = 0x180F0F;
inline constexpr uint32_t kCream = 0xF8F3E5;
inline constexpr uint32_t kTan = 0xC7A786;
inline constexpr uint32_t kBrown = 0x6B4E2E; ///< words on cream
inline constexpr uint32_t kSand = 0xEFDDBF;  ///< a chip: between the two, no frame
inline constexpr uint32_t kDialog = 0xF9F6DF;

inline constexpr uint32_t kBarTop = 0xC6C6C6, kBarBottom = 0xA9A8A8;
inline constexpr uint32_t kBarHotTop = 0xC0C8E9, kBarHotBottom = 0xA3B0E3;

inline constexpr uint32_t kTrack = 0x6D6D74;
inline constexpr uint32_t kKnob = 0xF2F1F0;
inline constexpr uint32_t kGrip = 0x7A7A80;

} // namespace UprisingVr::Look::Colour

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/one_screen/prompts/prompts.h"

namespace UprisingVr::Prompts {

namespace {

constexpr uint32_t kRGBA4 = 4, kIA4 = 9, kETC1A4 = 13; // VideoCore::PixelFormat

/// The battle's HUD: what a dropped thing says, the pause, and a row of letters ("X: Change View").
constexpr Patch kHud[]{{Input::A, {157, 157, 181, 181}},  {Input::B, {187, 157, 211, 181}},
                       {Input::X, {217, 158, 241, 182}},  {Input::Y, {194, 188, 218, 212}},
                       {Input::DPad, {66, 212, 82, 228}}, {Input::CirclePad, {65, 229, 83, 247}},
                       {Input::A, {156, 98, 169, 111}},   {Input::B, {169, 98, 182, 111}},
                       {Input::X, {182, 98, 195, 111}},   {Input::Y, {195, 98, 208, 111}},
                       {Input::L, {208, 98, 221, 111}},   {Input::R, {221, 98, 234, 111}}};

/// An idol's page: Rotate, Move, Zoom In, Zoom Out.
constexpr Patch kIdol[]{{Input::CirclePad, {1, 1, 18, 18}},
                        {Input::DPad, {82, 1, 99, 18}},
                        {Input::X, {146, 0, 162, 16}},
                        {Input::Y, {198, 0, 214, 16}}};

/// The idol before and the next.
constexpr Patch kNextIdol[]{{Input::L, {29, 47, 41, 60}}, {Input::R, {41, 47, 53, 60}}};

/// The sets of powers, and other pages that turn with L and R.
constexpr Patch kTurn[]{{Input::L, {2, 1, 12, 10}}, {Input::R, {15, 1, 25, 10}}};

/// A light letter on a dark disc, in a field with a colour of its own.
constexpr Patch Disc(Input input, Box box, uint32_t ground, uint32_t ink, bool sideways = false) {
    return {.input = input,
            .box = box,
            .way = Way::Ink,
            .ground = ground,
            .ink = ink,
            .round = true,
            .sideways = sideways};
}
/// Lists of weapons: Equipped, and the order's X on a bar that lies on its side.
constexpr Patch kLilacY[]{Disc(Input::Y, {1, 16, 16, 31}, 0x000000, 0xDDDDEE),
                          Disc(Input::X, {109, 34, 124, 49}, 0x000000, 0xEEEEEE, true)};
constexpr Patch kGreenY[]{Disc(Input::Y, {3, 16, 18, 31}, 0x000000, 0xDDEEDD),
                          Disc(Input::X, {237, 34, 252, 49}, 0x000000, 0xEEEEEE, true)};
constexpr Patch kWhiteX[]{Disc(Input::X, {131, 46, 146, 61}, 0x000000, 0xFFFFFF)};
constexpr Patch kDarkX[]{Disc(Input::X, {12, 10, 25, 23}, 0x203928, 0xFFFFFF)};

constexpr Sheet kSheets[]{
    {"the battle's HUD", 256, 256, kIA4, {157, 157, 181, 181}, 0x4BCB44344920D553ull, kHud},
    {"an idol", 256, 32, kETC1A4, {146, 0, 162, 16}, 0x5CE7BC8998C9E5E4ull, kIdol},
    {"the next idol", 128, 128, kETC1A4, {29, 47, 41, 60}, 0x7EC4534E4AFBF9BCull, kNextIdol},
    {"L and R", 64, 32, kIA4, {2, 1, 12, 10}, 0x2142955793B51DCCull, kTurn},
    {"a lilac list", 128, 64, kRGBA4, {1, 16, 16, 31}, 0x4148FDFF2B61EBDDull, kLilacY},
    {"a green list", 256, 64, kRGBA4, {3, 16, 18, 31}, 0x13B7B6D1C401FEEDull, kGreenY},
    {"a white X", 256, 64, kRGBA4, {131, 46, 146, 61}, 0xBFC1F4C69603F129ull, kWhiteX},
    {"a dark X", 64, 32, kETC1A4, {12, 10, 25, 23}, 0x662745421C0409E0ull, kDarkX},
};

} // namespace

std::span<const Sheet> Sheets() {
    return kSheets;
}

} // namespace UprisingVr::Prompts

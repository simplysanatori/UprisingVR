// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Button Pictures: the buttons in the game's pictures and words as what the player presses for
// them: a key, a mouse button, his gamepad's or his controller's button. The game has them in a few
// of its textures and in the console's font, and those are painted on as they are loaded
// (video_core/custom_textures/painted.h). Nothing of the game's is in here: where the buttons are,
// and a number to know each texture by.
//
// After UprisingHack's Dynamic Input Textures (window/credits.md): which textures, and where.
// Pure (tests/prompts.cpp); the program's part is app.cpp.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "video_core/custom_textures/painted.h"

namespace UprisingVr::Prompts {

using VideoCore::Painted::Picture;

/// What of the 3DS a picture stands for.
enum class Input : uint8_t { A, B, X, Y, L, R, DPad, CirclePad };
inline constexpr std::size_t kInputs = 8;

struct Symbol {
    enum class Shape : uint8_t {
        None,  ///< nothing is bound: the game's own stays
        Round, ///< a button with a letter
        Cross, ///< PlayStation's four, as shapes
        Circle,
        Square,
        Triangle,
        Shoulder, ///< a bumper, a trigger
        Key,
        Mouse, ///< `which` lit: 0 left, 1 right, 2 the wheel, 3 a side button
        DPad,  ///< `which` lit: 0 up, 1 down, 2 left, 3 right, -1 all of it
        Stick,
        Four ///< four keys: up, down, left, right
    };
    Shape shape = Shape::None;
    std::string text;
    int which = -1;
    std::array<std::string, 4> four{};
    bool operator==(const Symbol&) const = default;
};
using Symbols = std::array<Symbol, kInputs>;

/// By a key's name (frame_xr/input/key_names.h), short enough for a small picture.
Symbol ForKey(const std::string& name);
/// By a mouse button's (frame_xr/input/mouse.h) or the wheel's.
Symbol ForMouse(const std::string& name);
/// By the name of a button on a gamepad or a VR controller, as our Controls page has it.
Symbol ForPad(const std::string& name);

struct Box {
    uint16_t x0 = 0, y0 = 0, x1 = 0, y1 = 0; ///< the texture's pixels, from the left top
    constexpr int W() const {
        return x1 - x0;
    }
    constexpr int H() const {
        return y1 - y0;
    }
};
/// How the game's own is replaced.
enum class Way : uint8_t {
    Button, ///< the whole button: light, with a dark edge
    Ink,    ///< on the picture's own button: `ground` is what is under the letter
    Glyph   ///< a letter of the font: only its alpha
};
struct Patch {
    Input input;
    Box box;
    Way way = Way::Button;
    uint32_t ground = 0; ///< 0xRRGGBB
    uint32_t ink = 0;
    bool round = false; ///< the ground is an ellipse
    bool sideways = false; ///< the game turns it as it draws it: its top is on the left here
};
struct Sheet {
    const char* name; ///< for the log
    uint32_t width, height, format;
    /// Known by this box of it, not by all of it: the same sheet has other words in each language.
    Box known;
    uint64_t hash; ///< HashOf that box
    std::span<const Patch> patches;
};
std::span<const Sheet> Sheets();
uint64_t HashOf(const Picture& picture, const Box& box);
/// The sheet this picture of the game's is.
const Sheet* Find(const Picture& game, uint32_t format, std::span<const Sheet> sheets = Sheets());
/// One of the sheets has this size.
bool SizeOfASheet(uint32_t width, uint32_t height, uint32_t format);

/// The least a picture is enlarged before it's painted on: words of 24 pixels aren't readable.
inline constexpr uint32_t kScale = 4;
/// `picture`, a whole number of times the texture's `width`, at least kScale times as large.
void Enlarge(Picture& picture, uint32_t width);
/// False: none of its buttons is another now.
bool Paint(Picture& picture, uint32_t width, std::span<const Patch> patches,
           const Symbols& symbols);

/// The console's font as it is in its memory (a BCFNT, its offsets are addresses): where its
/// buttons are. `base`: the address the file starts at.
struct FontSheet {
    uint32_t address = 0; ///< of the texture
    uint32_t width = 0, height = 0, format = 0;
    std::vector<Patch> patches;
};
std::vector<FontSheet> FontButtons(std::span<const uint8_t> font, uint32_t base);

} // namespace UprisingVr::Prompts

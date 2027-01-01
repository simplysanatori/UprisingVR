// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>
#include <tuple>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "common/settings.h"
#include "frame_xr/input/key_names.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/one_screen/prompts/prompts.h"

using namespace UprisingVr::Prompts;
using Shape = Symbol::Shape;

namespace {

Picture Plain(uint32_t width, uint32_t height, uint8_t grey) {
    Picture p{width, height, {}};
    p.rgba.assign(std::size_t{4} * width * height, grey);
    return p;
}

const uint8_t* At(const Picture& p, uint32_t x, uint32_t y) {
    return &p.rgba[(std::size_t{y} * p.width + x) * 4];
}

Symbols Only(Input input, Symbol symbol) {
    Symbols s;
    s[static_cast<std::size_t>(input)] = std::move(symbol);
    return s;
}

void Put(std::vector<uint8_t>& to, std::size_t at, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++) {
        to[at + i] = static_cast<uint8_t>(value >> (8 * i));
    }
}

} // namespace

TEST_CASE("prompts: names are short enough for a small picture", "[uprising][prompts]") {
    for (int code = 0; code < FrameXr::Input::kNumKeys; code++) {
        const std::string name = FrameXr::Input::KeyName(code);
        CAPTURE(name);
        CHECK(ForKey(name).shape == (name.empty() ? Shape::None : Shape::Key));
        CHECK(ForKey(name).text.size() <= 8);
    }
    CHECK(ForKey("Backspace").text == "Bksp");
    CHECK(ForKey("Keypad 8").text == "8");
    CHECK(ForMouse("Right Click") == Symbol{.shape = Shape::Mouse, .which = 1});
    CHECK(ForMouse("").shape == Shape::None);
    CHECK(ForPad("Cross").shape == Shape::Cross);
    CHECK(ForPad("D-Pad Left") == Symbol{.shape = Shape::DPad, .which = 2});
    CHECK(ForPad("Left Bumper") == Symbol{.shape = Shape::Shoulder, .text = "LB"});
    CHECK(ForPad("L1") == Symbol{.shape = Shape::Shoulder, .text = "L1"});
    CHECK(ForPad("A") == Symbol{.shape = Shape::Round, .text = "A"});
}

TEST_CASE("prompts: the sheets are whole", "[uprising][prompts]") {
    for (const Sheet& sheet : Sheets()) {
        CAPTURE(sheet.name);
        CHECK(SizeOfASheet(sheet.width, sheet.height, sheet.format));
        CHECK(!sheet.patches.empty());
        const auto in = [&](const Box& b) {
            return b.W() > 0 && b.H() > 0 && b.x1 <= sheet.width && b.y1 <= sheet.height;
        };
        CHECK(in(sheet.known));
        for (const Patch& a : sheet.patches) {
            CHECK(in(a.box));
            for (const Patch& b : sheet.patches) {
                CHECK((&a == &b || a.box.x1 <= b.box.x0 || b.box.x1 <= a.box.x0 ||
                       a.box.y1 <= b.box.y0 || b.box.y1 <= a.box.y0));
            }
        }
    }
}

TEST_CASE("prompts: a sheet is known by a button, not by its words", "[uprising][prompts]") {
    Picture p = Plain(32, 32, 7);
    p.rgba[4 * (5 * 32 + 5)] = 200;
    constexpr Patch kPatch[]{{Input::A, {4, 4, 12, 12}}};
    const Sheet sheets[]{{"test", 32, 32, 9, {4, 4, 12, 12}, HashOf(p, {4, 4, 12, 12}), kPatch}};
    CHECK(Find(p, 9, sheets) == &sheets[0]);
    CHECK(Find(p, 8, sheets) == nullptr);
    p.rgba[4 * (20 * 32 + 20)] = 1; // a word of another language
    CHECK(Find(p, 9, sheets) == &sheets[0]);
    p.rgba[4 * (6 * 32 + 6)] = 1;
    CHECK(Find(p, 9, sheets) == nullptr);
}

TEST_CASE("prompts: painted in its box, larger, and nowhere else", "[uprising][prompts]") {
    constexpr Patch kPatches[]{{Input::A, {8, 8, 32, 32}}, {Input::B, {40, 8, 64, 32}}};
    Picture p = Plain(64, 64, 100);
    CHECK_FALSE(Paint(p, 64, kPatches, Symbols{}));
    CHECK(p.width == 64);
    REQUIRE(Paint(p, 64, kPatches, Only(Input::A, ForKey("Enter"))));
    REQUIRE(p.width == 64 * kScale);
    REQUIRE(p.rgba.size() == std::size_t{4} * p.width * p.height);
    int light = 0, dark = 0;
    for (uint32_t y = 0; y < p.height; y++) {
        for (uint32_t x = 0; x < p.width; x++) {
            const uint8_t* px = At(p, x, y);
            if (x >= 32 && x < 128 && y >= 32 && y < 128) {
                light += px[3] == 255 && px[0] > 230;
                dark += px[3] == 255 && px[0] < 40;
            } else if (px[0] != 100 || px[3] != 100) {
                FAIL("painted at " << x << ", " << y);
            }
        }
    }
    CHECK(light > 2000);
    CHECK(dark > 500);
    // A pack's picture is large enough already.
    Picture pack = Plain(64 * 8, 64 * 8, 100);
    REQUIRE(Paint(pack, 64, kPatches, Only(Input::A, ForPad("Cross"))));
    CHECK(pack.width == 64 * 8);
}

namespace {

/// What Enlarge did before it went to whole numbers: the same smoothing in floats.
Picture EnlargedInFloats(const Picture& picture, uint32_t k) {
    Picture out{picture.width * k, picture.height * k, {}};
    const auto step = [k](uint32_t at, uint32_t most) {
        const float f = (static_cast<float>(at) + 0.5f) / static_cast<float>(k) - 0.5f;
        const int a = static_cast<int>(std::floor(f));
        return std::tuple{static_cast<uint32_t>(std::max(a, 0)),
                          static_cast<uint32_t>(std::min(a + 1, static_cast<int>(most) - 1)),
                          f - std::floor(f)};
    };
    for (uint32_t y = 0; y < out.height; y++) {
        const auto [y0, y1, down] = step(y, picture.height);
        for (uint32_t x = 0; x < out.width; x++) {
            const auto [x0, x1, across] = step(x, picture.width);
            for (int c = 0; c < 4; c++) {
                const auto of = [&, c](uint32_t px, uint32_t py) {
                    return static_cast<float>(At(picture, px, py)[c]);
                };
                const float high = std::lerp(of(x0, y0), of(x1, y0), across);
                const float low = std::lerp(of(x0, y1), of(x1, y1), across);
                out.rgba.push_back(static_cast<uint8_t>(std::lround(std::lerp(high, low, down))));
            }
        }
    }
    return out;
}

} // namespace

TEST_CASE("prompts: enlarging in whole numbers is the same picture as in floats",
          "[uprising][prompts]") {
    std::mt19937 random{20261225};
    // The picture, and the texture's width: four times as large, twice, three times
    const auto [width, height, texture] = GENERATE(table<uint32_t, uint32_t, uint32_t>(
        {{64, 32, 64}, {128, 16, 64}, {24, 7, 16}, {1, 1, 1}, {2, 1, 2}}));
    CAPTURE(width, height, texture);
    Picture picture{width, height, {}};
    for (uint32_t i = 0; i < 4 * width * height; i++) {
        // Half of them black or white: the steepest edges
        const uint32_t r = random();
        picture.rgba.push_back(static_cast<uint8_t>((r & 0x300) == 0       ? 0
                                                    : (r & 0x300) == 0x100 ? 255
                                                                           : r & 0xFF));
    }
    const uint32_t k = (texture * kScale + width - 1) / width;
    const Picture floats = EnlargedInFloats(picture, k);
    Enlarge(picture, texture);
    REQUIRE(picture.width == floats.width);
    REQUIRE(picture.height == floats.height);
    REQUIRE(picture.rgba.size() == floats.rgba.size());
    int most = 0;
    for (std::size_t i = 0; i < floats.rgba.size(); i++) {
        most = std::max(most, std::abs(int{picture.rgba[i]} - int{floats.rgba[i]}));
    }
    CHECK(most <= 1);
}

TEST_CASE("prompts: painting again on the enlarged picture that was kept", "[uprising][prompts]") {
    constexpr Patch kPatches[]{{Input::A, {8, 8, 32, 32}}};
    Picture game = Plain(64, 64, 100);
    for (uint32_t i = 0; i < 64 * 64; i++) {
        game.rgba[4 * i] = static_cast<uint8_t>(i * 7);
    }
    Picture kept = game;
    Enlarge(kept, 64);
    CHECK(kept.width == 64 * kScale);
    for (const Symbol& symbol : {ForKey("Enter"), ForPad("Cross"), ForKey("Enter")}) {
        Picture from_kept = kept, from_game = game;
        REQUIRE(Paint(from_kept, 64, kPatches, Only(Input::A, symbol)));
        REQUIRE(Paint(from_game, 64, kPatches, Only(Input::A, symbol)));
        CHECK(from_kept.rgba == from_game.rgba);
    }
}

TEST_CASE("prompts: every shape has something to see", "[uprising][prompts]") {
    constexpr Patch kPatch[]{{Input::L, {0, 0, 24, 24}}};
    constexpr Patch kInk[]{
        {.input = Input::L, .box = {0, 0, 16, 11}, .way = Way::Ink, .ground = 0xFFFFFF}};
    constexpr Patch kGlyph[]{{Input::L, {0, 0, 24, 24}, Way::Glyph}};
    Symbol four{.shape = Shape::Four, .four = {"W", "S", "A", "D"}};
    for (const Symbol& s :
         {ForKey("Space"), ForKey("Q"), ForMouse("Left Click"), ForMouse("Middle Click"),
          ForMouse("Back"), ForPad("A"), ForPad("Circle"), ForPad("Square"), ForPad("Triangle"),
          ForPad("Cross"), ForPad("Right Trigger"), ForPad("Left Stick Click"), ForPad("D-Pad Up"),
          Symbol{.shape = Shape::DPad}, four}) {
        CAPTURE(static_cast<int>(s.shape), s.text);
        for (const auto& patches : {std::span<const Patch>(kPatch), std::span<const Patch>(kInk),
                                    std::span<const Patch>(kGlyph)}) {
            Picture p = Plain(24, 24, 0);
            REQUIRE(Paint(p, 24, patches, Only(Input::L, s)));
            const bool glyph = patches[0].way == Way::Glyph;
            int drawn = 0;
            for (uint32_t y = 0; y < patches[0].box.H() * kScale; y++) {
                for (uint32_t x = 0; x < patches[0].box.W() * kScale; x++) {
                    const uint8_t* px = At(p, x, y);
                    drawn += px[3] > 200 && (glyph || px[0] < 100);
                }
            }
            CHECK(drawn > 60);
        }
    }
}

TEST_CASE("prompts: one that lies on its side has its top on the left", "[uprising][prompts]") {
    constexpr Patch kUp{.input = Input::X, .box = {0, 0, 24, 24}, .way = Way::Ink, .ink = 0xFFFFFF};
    Patch turned = kUp;
    turned.sideways = true;
    const Symbols symbols = Only(Input::X, ForKey("V"));
    Picture up = Plain(24, 24, 0), side = Plain(24, 24, 0);
    REQUIRE(Paint(up, 24, {&kUp, 1}, symbols));
    REQUIRE(Paint(side, 24, {&turned, 1}, symbols));
    int ink = 0, other = 0;
    for (uint32_t y = 0; y < up.height; y++) {
        for (uint32_t x = 0; x < up.width; x++) {
            ink += At(up, x, y)[0] > 200;
            other += At(up, x, y)[0] != At(side, y, up.height - 1 - x)[0];
        }
    }
    CHECK(ink > 100);
    CHECK(other == 0);
}

TEST_CASE("prompts: the buttons in the console's font", "[uprising][prompts]") {
    // A font of 3 x 2 letters a sheet: A at glyph 7, B by a list at glyph 1.
    constexpr uint32_t kBase = 0x1000;
    std::vector<uint8_t> f(0x100);
    std::memcpy(&f[0], "CFNU", 4);
    Put(f, 6, 0x14, 2);
    Put(f, 16, 3, 4);
    std::memcpy(&f[0x14], "TGLP", 4);
    Put(f, 0x18, 0x20, 4);
    f[0x1C] = 24; // a letter's cell
    f[0x1D] = 30;
    Put(f, 0x20, 0x800, 4); // a sheet's bytes
    Put(f, 0x24, 2, 2);     // sheets
    Put(f, 0x26, 11, 2);    // A4
    Put(f, 0x28, 3, 2);
    Put(f, 0x2A, 2, 2);
    Put(f, 0x2C, 128, 2);
    Put(f, 0x2E, 64, 2);
    Put(f, 0x30, 0x9000, 4); // where they are
    std::memcpy(&f[0x34], "CMAP", 4);
    Put(f, 0x38, 0x18, 4);
    Put(f, 0x3C, 0xE000, 2);
    Put(f, 0x3E, 0xE000, 2);
    Put(f, 0x48, 7, 2);
    std::memcpy(&f[0x4C], "CMAP", 4);
    Put(f, 0x50, 0x20, 4);
    Put(f, 0x54, 0, 2);
    Put(f, 0x56, 0xFFFF, 2);
    Put(f, 0x58, 2, 2);
    Put(f, 0x60, 1, 2);
    Put(f, 0x62, 0xE001, 2);
    Put(f, 0x64, 1, 2);
    const auto sheets = FontButtons(f, kBase);
    REQUIRE(sheets.size() == 2);
    CHECK(sheets[0].address == 0x9800);
    CHECK(sheets[0].width == 128);
    CHECK(sheets[0].format == 11);
    REQUIRE(sheets[0].patches.size() == 1);
    CHECK(sheets[0].patches[0].input == Input::A);
    CHECK(sheets[0].patches[0].box.x0 == 26); // the second of the first row
    CHECK(sheets[0].patches[0].box.y0 == 1);
    CHECK(sheets[1].address == 0x9000);
    CHECK(sheets[1].patches[0].input == Input::B);
    CHECK(FontButtons(std::span(f).first(40), kBase).empty());
    f[0] = 'X';
    CHECK(FontButtons(f, kBase).empty());
}

TEST_CASE("prompts: what the player presses", "[uprising][prompts]") {
    namespace NB = Settings::NativeButton;
    UprisingVr::Menu::SetControlsCalls({});
    const auto of = [](const Symbols& s, Input i) { return s[static_cast<std::size_t>(i)]; };
    const Symbols keys = UprisingVr::Menu::PromptSymbols(true, true);
    const auto defaults = UprisingVr::Aim::DefaultKeys();
    CHECK(of(keys, Input::A) == ForKey(FrameXr::Input::KeyName(defaults.buttons[NB::A])));
    CHECK(of(keys, Input::X) == ForKey(FrameXr::Input::KeyName(defaults.buttons[NB::X])));
    CHECK(of(keys, Input::L).shape != Shape::None);
    CHECK(of(keys, Input::CirclePad).shape != Shape::None);
    // No gamepad: the game's own.
    CHECK(UprisingVr::Menu::PromptSymbols(true, false) == Symbols{});
    UprisingVr::Menu::SetControlsCalls({.pad = [](UprisingVr::Menu::PadNow& pad) {
        pad.type = FrameXr::Input::PadType::PS5;
        pad.mapping = FrameXr::Input::DefaultGamepadMapping(pad.type, true);
        return true;
    }});
    const Symbols pad = UprisingVr::Menu::PromptSymbols(true, false);
    CHECK(of(pad, Input::A).shape == Shape::Circle); // by position: the right one
    CHECK(UprisingVr::Menu::ButtonForB(true) == "Cross");
    CHECK(of(pad, Input::L) == ForPad("L1"));
    CHECK(of(pad, Input::DPad).shape == Shape::DPad);
    UprisingVr::Menu::SetControlsCalls({.pad = [](UprisingVr::Menu::PadNow& pad) {
        pad.type = FrameXr::Input::PadType::Xbox360;
        pad.mapping = FrameXr::Input::DefaultGamepadMapping(pad.type, true);
        pad.mapping.buttons[NB::B] = static_cast<int>(FrameXr::Input::PadInput::RightShoulder);
        return true;
    }});
    CHECK(UprisingVr::Menu::ButtonForB(true) == "RB"); // short: it's one of three choices
    UprisingVr::Menu::SetControlsCalls({});
    // In the headset every button of the game's is on the controllers.
    CHECK(UprisingVr::Menu::ButtonForB(true) == "A");
    CHECK(UprisingVr::Menu::ButtonForB(false) == "A");
    const Symbols vr = UprisingVr::Menu::PromptSymbols(false, false);
    for (const Input i : {Input::A, Input::B, Input::X, Input::Y, Input::L}) {
        CHECK(of(vr, i).shape != Shape::None);
    }
}

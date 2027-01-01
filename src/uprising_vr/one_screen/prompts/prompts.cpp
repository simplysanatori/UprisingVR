// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <string_view>
#include <utility>
#include "frame_xr/menu/md3.h"
#include "frame_xr/ui/ui_canvas.h"
#include "uprising_vr/one_screen/prompts/prompts.h"

namespace UprisingVr::Prompts {

using Shape = Symbol::Shape;
using FrameXr::Menu::Kit;
using FrameXr::Menu::Rect;

// ---- What a button is called, and its picture ----

Symbol ForKey(const std::string& name) {
    if (name.empty()) {
        return {};
    }
    static constexpr std::pair<std::string_view, const char*> kShort[]{
        {"Backspace", "Bksp"},     {"Left Shift", "Shift"},   {"Right Shift", "Shift"},
        {"Left Ctrl", "Ctrl"},     {"Right Ctrl", "Ctrl"},    {"Left Alt", "Alt"},
        {"Right Alt", "Alt"},      {"Caps Lock", "Caps"},     {"Up Arrow", "Up"},
        {"Down Arrow", "Down"},    {"Left Arrow", "Left"},    {"Right Arrow", "Right"},
        {"Page Up", "PgUp"},       {"Page Down", "PgDn"},     {"Insert", "Ins"},
        {"Delete", "Del"},         {"Print Screen", "PrtSc"}, {"Scroll Lock", "ScrLk"},
        {"Num Lock", "NumLk"},     {"Left Meta", "Super"},    {"Right Meta", "Super"},
        {"Keypad Enter", "Enter"}, {"Non-US \\", "\\"}};
    Symbol s{.shape = Shape::Key, .text = name};
    const auto it = std::find_if(std::begin(kShort), std::end(kShort),
                                 [&](const auto& k) { return k.first == name; });
    if (it != std::end(kShort)) {
        s.text = it->second;
    } else if (name.starts_with("Keypad ")) {
        s.text = name.substr(7);
    }
    return s;
}

Symbol ForMouse(const std::string& name) {
    static constexpr std::pair<std::string_view, int> kLit[]{
        {"Left Click", 0}, {"Right Click", 1}, {"Middle Click", 2}, {"Wheel Up", 2},
        {"Wheel Down", 2}, {"Back", 3},        {"Forward", 3}};
    for (const auto& [mouse, lit] : kLit) {
        if (name == mouse) {
            return {.shape = Shape::Mouse, .which = lit};
        }
    }
    return {};
}

Symbol ForPad(const std::string& name) {
    if (name.empty()) {
        return {};
    }
    static constexpr std::pair<std::string_view, Shape> kPlayStation[]{
        {"Cross", Shape::Cross},
        {"Circle", Shape::Circle},
        {"Square", Shape::Square},
        {"Triangle", Shape::Triangle}};
    for (const auto& [button, shape] : kPlayStation) {
        if (name == button) {
            return {.shape = shape};
        }
    }
    static constexpr std::pair<std::string_view, int> kDirections[]{
        {"Up", 0}, {"Down", 1}, {"Left", 2}, {"Right", 3}};
    if (name.starts_with("D-Pad ")) {
        for (const auto& [way, at] : kDirections) {
            if (name.substr(6) == way) {
                return {.shape = Shape::DPad, .which = at};
            }
        }
    }
    static constexpr std::pair<std::string_view, const char*> kShoulders[]{
        {"Left Bumper", "LB"},    {"Right Bumper", "RB"},    {"Left Trigger", "LT"},
        {"Right Trigger", "RT"},  {"Left Grip", "LG"},       {"Right Grip", "RG"},
        {"Paddle 1", "P1"},       {"Paddle 2", "P2"},        {"Paddle 3", "P3"},
        {"Paddle 4", "P4"},       {"Touchpad Click", "Pad"}, {"Left Trackpad", "Pad"},
        {"Right Trackpad", "Pad"}};
    for (const auto& [long_name, text] : kShoulders) {
        if (name == long_name) {
            return {.shape = Shape::Shoulder, .text = text};
        }
    }
    if (name == "Left Stick Click" || name == "L3") {
        return {.shape = Shape::Stick, .text = "L3"};
    }
    if (name == "Right Stick Click" || name == "R3") {
        return {.shape = Shape::Stick, .text = "R3"};
    }
    if (name == "L" || name == "R" || name == "ZL" || name == "ZR" ||
        (name.size() == 2 && (name[0] == 'L' || name[0] == 'R'))) {
        return {.shape = Shape::Shoulder, .text = name};
    }
    return {.shape = name.size() == 1 ? Shape::Round : Shape::Key, .text = name};
}

// ---- The game's sheets ----

uint64_t HashOf(const Picture& picture, const Box& box) {
    uint64_t hash = 0xCBF29CE484222325ull;
    for (uint32_t y = box.y0; y < box.y1 && y < picture.height; y++) {
        for (uint32_t x = box.x0; x < box.x1 && x < picture.width; x++) {
            for (int c = 0; c < 4; c++) {
                hash ^= picture.rgba[(std::size_t{y} * picture.width + x) * 4 + c];
                hash *= 0x100000001B3ull;
            }
        }
    }
    return hash;
}

const Sheet* Find(const Picture& game, uint32_t format, std::span<const Sheet> sheets) {
    for (const Sheet& sheet : sheets) {
        if (sheet.width == game.width && sheet.height == game.height && sheet.format == format &&
            HashOf(game, sheet.known) == sheet.hash) {
            return &sheet;
        }
    }
    return nullptr;
}

bool SizeOfASheet(uint32_t width, uint32_t height, uint32_t format) {
    const auto sheets = Sheets();
    return std::any_of(sheets.begin(), sheets.end(), [&](const Sheet& s) {
        return s.width == width && s.height == height && s.format == format;
    });
}

// ---- Painting ----

void Enlarge(Picture& picture, uint32_t width) {
    if (picture.width == 0 || picture.height == 0 || picture.width >= width * kScale) {
        return;
    }
    const uint32_t k = (width * kScale + picture.width - 1) / picture.width;
    Picture out{picture.width * k, picture.height * k, {}};
    out.rgba.resize(std::size_t{4} * out.width * out.height);
    // As the console's texture unit smooths it, so that nothing else of it looks different. In
    // whole numbers: pixel `at` of the large one lies n / 2k of the way from a to b, and the last
    // sum of the two ways is rounded once.
    struct Step {
        uint32_t a, b, n;
    };
    const auto step = [k](uint32_t at, uint32_t most) {
        const uint32_t from_before = 2 * at + 1 + k; // in 2k-ths, from the pixel before the first
        const uint32_t next = from_before / (2 * k);
        return Step{next == 0 ? 0 : next - 1, std::min(next, most - 1), from_before % (2 * k)};
    };
    const std::size_t row = std::size_t{4} * out.width;
    // Rows of the picture made wide, each times 2k; two are needed at a time.
    std::vector<uint32_t> wide[2]{std::vector<uint32_t>(row), std::vector<uint32_t>(row)};
    uint32_t in_wide[2]{picture.height, picture.height}; // none
    const auto widen = [&](uint32_t y) -> const uint32_t* {
        const uint32_t which = y % 2;
        if (in_wide[which] != y) {
            in_wide[which] = y;
            const uint8_t* const from = &picture.rgba[std::size_t{4} * y * picture.width];
            uint32_t* to = wide[which].data();
            for (uint32_t x = 0; x < out.width; x++) {
                const Step s = step(x, picture.width);
                for (int c = 0; c < 4; c++) {
                    *to++ = from[4 * s.a + c] * (2 * k - s.n) + from[4 * s.b + c] * s.n;
                }
            }
        }
        return wide[which].data();
    };
    const uint32_t whole = 4 * k * k;
    const auto blend = [&](auto divide) {
        for (uint32_t y = 0; y < out.height; y++) {
            const Step s = step(y, picture.height);
            const uint32_t *const high = widen(s.a), *const low = widen(s.b);
            uint8_t* const to = &out.rgba[y * row];
            for (std::size_t i = 0; i < row; i++) {
                to[i] = static_cast<uint8_t>(
                    divide(high[i] * (2 * k - s.n) + low[i] * s.n + whole / 2));
            }
        }
    };
    if (std::has_single_bit(whole)) { // always, as kScale is 4: quicker
        blend([shift = std::countr_zero(whole)](uint32_t v) { return v >> shift; });
    } else {
        blend([whole](uint32_t v) { return v / whole; });
    }
    picture = std::move(out);
}

namespace {

constexpr uint32_t kOn = 0xFFFFFF, kOff = 0x000000;

/// Two pictures of how much: what the button covers, and the dark (or, in the font, all) of it.
struct Drawn {
    frame_xr::ui::Canvas body, ink;
    static float Of(const frame_xr::ui::Canvas& c, int x, int y) {
        return static_cast<float>(c.px[static_cast<std::size_t>(y) * c.w + x] & 0xFF) / 255.0f;
    }
};

/// The longest text there is room for, in the middle of `r`.
void Text(Kit& kit, const Rect& r, const std::string& s, uint32_t rgb) {
    constexpr float kTry = 100.0f;
    const float w = kit.TextWidthSized(kTry, true, s), h = kit.CapHeightSized(kTry, true);
    const float size = kTry * std::min(r.W() / std::max(w, 1.0f), r.H() / std::max(h, 1.0f));
    kit.TextSized(r.Cx(), 0.5f * (r.y0 + r.y1) + 0.5f * kit.CapHeightSized(size, true), size, true,
                  rgb, s, 1);
}

/// `edges`: with the button's own outline; without, what is on it alone.
Drawn Draw(const Symbol& s, int w, int h, bool edges) {
    Drawn d;
    for (auto* c : {&d.body, &d.ink}) {
        c->Init(w, h);
        c->Clear(frame_xr::ui::rgb(0, 0, 0));
    }
    Kit body{1.0f}, ink{1.0f};
    body.Begin(d.body);
    ink.Begin(d.ink);
    const float u = static_cast<float>(std::min(w, h)) / 24.0f;
    const float cx = 0.5f * static_cast<float>(w), cy = 0.5f * static_cast<float>(h);
    const float line = 1.7f * u;
    const auto box = [&](float x, float y, float half_w, float half_h) {
        return Rect{cx + (x - half_w) * u, cy + (y - half_h) * u, cx + (x + half_w) * u,
                    cy + (y + half_h) * u};
    };
    /// A button's shape: covered, with a dark edge.
    const auto plate = [&](const Rect& r, float radius) {
        if (edges) {
            body.Fill(r, radius, kOn);
            ink.Fill(r, radius, kOn);
            ink.Fill({r.x0 + line, r.y0 + line, r.x1 - line, r.y1 - line},
                     std::max(radius - line, 0.0f), kOff);
        }
    };
    // As wide as the box is, for the words.
    const float half = 0.5f * static_cast<float>(w) / u - 0.6f;
    const auto stroke = [&](float x0, float y0, float x1, float y1) {
        ink.Line(cx + x0 * u, cy + y0 * u, cx + x1 * u, cy + y1 * u, 2.4f * u, kOn);
    };
    const float text = edges ? 1.0f : 1.35f; // alone it can be larger
    switch (s.shape) {
    case Shape::None:
        break;
    case Shape::Round:
    case Shape::Stick:
        plate(box(0, 0, 11.4f, 11.4f), 11.4f * u);
        if (s.shape == Shape::Stick && edges) {
            const Rect r = box(0, 0, 7.6f, 7.6f);
            ink.Stroke(r, 7.6f * u, 0.9f * u, kOn);
        }
        Text(ink, box(0, 0, (s.shape == Shape::Stick ? 5.4f : 7.0f) * text, 6.2f * text), s.text,
             kOn);
        break;
    case Shape::Cross:
        plate(box(0, 0, 11.4f, 11.4f), 11.4f * u);
        stroke(-5, -5, 5, 5);
        stroke(-5, 5, 5, -5);
        break;
    case Shape::Circle:
        plate(box(0, 0, 11.4f, 11.4f), 11.4f * u);
        ink.Stroke(box(0, 0, 5.4f, 5.4f), 5.4f * u, 2.4f * u, kOn);
        break;
    case Shape::Square:
        plate(box(0, 0, 11.4f, 11.4f), 11.4f * u);
        ink.Stroke(box(0, 0, 4.9f, 4.9f), 0.5f * u, 2.4f * u, kOn);
        break;
    case Shape::Triangle:
        plate(box(0, 0, 11.4f, 11.4f), 11.4f * u);
        stroke(0, -6.2f, 5.6f, 3.8f);
        stroke(5.6f, 3.8f, -5.6f, 3.8f);
        stroke(-5.6f, 3.8f, 0, -6.2f);
        break;
    case Shape::Shoulder:
        plate(box(0, 0, half, 8.4f), 4.5f * u);
        Text(ink, box(0, 0, edges ? half - 3.4f : half, 5.0f * text * 1.3f), s.text, kOn);
        break;
    case Shape::Key: {
        plate(box(0, 0, half, 11.0f), 4.0f * u);
        if (edges) { // the front of the key
            const Rect r = box(0, 9.0f, half - 0.8f, 1.6f);
            ink.Fill(r, 1.0f * u, kOn);
        }
        Text(ink, box(0, edges ? -1.6f : 0.0f, edges ? half - 2.6f : half, 5.6f * text), s.text,
             kOn);
        break;
    }
    case Shape::Mouse: {
        plate(box(0, 0, 7.6f, 11.4f), 7.2f * u);
        if (!edges) { // alone it still needs its shape
            ink.Stroke(box(0, 0, 7.0f, 10.8f), 6.6f * u, line, kOn);
        }
        const Rect whole = box(0, 0, 7.0f, 10.8f);
        const float split = cy - 1.0f * u;
        if (s.which == 0 || s.which == 1) { // one half of its top
            const float x0 = s.which == 0 ? whole.x0 : cx, x1 = s.which == 0 ? cx : whole.x1;
            const float r = 6.4f * u;
            ink.FillCorners({x0, whole.y0, x1, split}, s.which == 0 ? r : 0, s.which == 1 ? r : 0,
                            0, 0, kOn);
        } else if (s.which == 2) {
            ink.Fill(box(0, -5.4f, 1.9f, 3.8f), 1.9f * u, kOn);
        } else {
            ink.Fill(box(-6.0f, 1.8f, 1.8f, 3.4f), 1.0f * u, kOn);
        }
        ink.Line(whole.x0, split, whole.x1, split, 1.2f * u, kOn);
        ink.Line(cx, whole.y0, cx, split, 1.0f * u, kOn);
        break;
    }
    case Shape::DPad: {
        const auto cross = [&](Kit& kit, float less, uint32_t rgb) {
            kit.Fill(box(0, 0, 11.2f - less, 4.4f - less), 1.4f * u, rgb);
            kit.Fill(box(0, 0, 4.4f - less, 11.2f - less), 1.4f * u, rgb);
        };
        if (edges) {
            cross(body, 0, kOn);
        }
        cross(ink, 0, kOn);
        cross(ink, 1.6f, kOff);
        if (s.which >= 0) {
            constexpr float kX[]{0, 0, -7.0f, 7.0f}, kY[]{-7.0f, 7.0f, 0, 0};
            const bool up = s.which < 2;
            ink.Fill(box(kX[s.which], kY[s.which], up ? 4.4f : 4.2f, up ? 4.2f : 4.4f), 1.2f * u,
                     kOn);
        }
        break;
    }
    case Shape::Four: {
        constexpr float kX[]{0, 0, -7.9f, 7.9f}, kY[]{-4.1f, 4.1f, 4.1f, 4.1f};
        for (std::size_t i = 0; i < 4; i++) {
            plate(box(kX[i], kY[i], 3.9f, 4.0f), 1.6f * u);
            if (edges) { // thinner edges on keys as small as these
                const Rect r = box(kX[i], kY[i], 3.9f - 0.9f, 4.0f - 0.9f);
                ink.Fill(r, 1.0f * u, kOff);
            }
            Text(ink, box(kX[i], kY[i], edges ? 2.4f : 3.5f, edges ? 2.4f : 3.0f), s.four[i], kOn);
        }
        break;
    }
    }
    return d;
}

uint8_t Byte(float v) {
    return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
}

void Put(Picture& picture, const Patch& patch, int k, const Symbol& symbol) {
    const int w = patch.box.W() * k, h = patch.box.H() * k;
    const bool turned = patch.sideways;
    const Drawn d = Draw(symbol, turned ? h : w, turned ? w : h, patch.way != Way::Ink);
    constexpr float kLight = 0.96f, kDark = 0.07f;
    const auto channel = [](uint32_t rgb, int c) {
        return static_cast<float>(rgb >> (16 - 8 * c) & 0xFF) / 255.0f;
    };
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const std::size_t px = patch.box.x0 * k + x, py = patch.box.y0 * k + y;
            if (px >= picture.width || py >= picture.height) {
                continue;
            }
            uint8_t* to = &picture.rgba[(py * picture.width + px) * 4];
            const int dx = turned ? h - 1 - y : x, dy = turned ? x : y;
            const float ink = Drawn::Of(d.ink, dx, dy), body = Drawn::Of(d.body, dx, dy);
            if (patch.way == Way::Glyph) {
                to[3] = Byte(ink);
            } else if (patch.way == Way::Button) {
                const float v =
                    std::lerp(kLight, kDark, body > 0.0f ? std::min(ink / body, 1.0f) : 1.0f);
                to[0] = to[1] = to[2] = Byte(v);
                to[3] = Byte(std::max(body, ink));
            } else {
                float in = 1.0f;
                if (patch.round) {
                    const float rx = (static_cast<float>(x) + 0.5f) / static_cast<float>(w) * 2 - 1;
                    const float ry = (static_cast<float>(y) + 0.5f) / static_cast<float>(h) * 2 - 1;
                    in = std::clamp((1.0f - std::hypot(rx, ry)) * 0.5f * static_cast<float>(w) +
                                        0.5f,
                                    0.0f, 1.0f);
                }
                for (int c = 0; c < 3; c++) {
                    const float ours =
                        std::lerp(channel(patch.ground, c), channel(patch.ink, c), ink);
                    to[c] = Byte(std::lerp(static_cast<float>(to[c]) / 255.0f, ours, in));
                }
                to[3] = Byte(std::lerp(static_cast<float>(to[3]) / 255.0f, 1.0f, in));
            }
        }
    }
}

} // namespace

bool Paint(Picture& picture, uint32_t width, std::span<const Patch> patches,
           const Symbols& symbols) {
    const auto of = [&symbols](const Patch& p) -> const Symbol& {
        return symbols[static_cast<std::size_t>(p.input)];
    };
    if (width == 0 || std::none_of(patches.begin(), patches.end(),
                                   [&](const Patch& p) { return of(p).shape != Shape::None; })) {
        return false;
    }
    Enlarge(picture, width);
    for (const Patch& patch : patches) {
        if (of(patch).shape != Shape::None) {
            Put(picture, patch, static_cast<int>(picture.width / width), of(patch));
        }
    }
    return true;
}

// ---- The console's font ----

std::vector<FontSheet> FontButtons(std::span<const uint8_t> font, uint32_t base) {
    const auto u8_at = [&](std::size_t at) -> uint32_t { return at < font.size() ? font[at] : 0; };
    const auto u16_at = [&](std::size_t at) { return u8_at(at) | u8_at(at + 1) << 8; };
    const auto u32_at = [&](std::size_t at) { return u16_at(at) | u16_at(at + 2) << 16; };
    const auto is = [&](std::size_t at, const char* magic) {
        return at + 4 <= font.size() && std::memcmp(&font[at], magic, 4) == 0;
    };
    if (!is(0, "CFNT") && !is(0, "CFNU")) {
        return {};
    }
    std::size_t tglp = 0, at = u16_at(6); // the header's size
    std::vector<std::size_t> cmaps;
    for (uint32_t i = 0, n = u32_at(16); i < n && at + 8 <= font.size(); i++) {
        if (is(at, "TGLP")) {
            tglp = at;
        } else if (is(at, "CMAP")) {
            cmaps.push_back(at);
        }
        const uint32_t size = u32_at(at + 4);
        if (size == 0) {
            break;
        }
        at += size;
    }
    if (tglp == 0) {
        return {};
    }
    const uint32_t cell_w = u8_at(tglp + 8), cell_h = u8_at(tglp + 9);
    const uint32_t sheet_size = u32_at(tglp + 12), sheets = u16_at(tglp + 16);
    const uint32_t format = u16_at(tglp + 18), columns = u16_at(tglp + 20),
                   rows = u16_at(tglp + 22);
    const uint32_t width = u16_at(tglp + 24), height = u16_at(tglp + 26);
    const uint32_t data = u32_at(tglp + 28);
    if (columns == 0 || rows == 0 || cell_w == 0 || cell_h == 0 || data < base) {
        return {};
    }
    const auto glyph_of = [&](uint32_t code) -> std::optional<uint32_t> {
        for (const std::size_t c : cmaps) {
            const uint32_t first = u16_at(c + 8), last = u16_at(c + 10);
            if (code < first || code > last) {
                continue;
            }
            uint32_t glyph = 0xFFFF;
            switch (u16_at(c + 12)) {
            case 0:
                glyph = code - first + u16_at(c + 20);
                break;
            case 1:
                glyph = u16_at(c + 20 + 2 * (code - first));
                break;
            case 2:
                for (uint32_t i = 0, n = u16_at(c + 20); i < n; i++) {
                    if (u16_at(c + 22 + 4 * i) == code) {
                        glyph = u16_at(c + 24 + 4 * i);
                    }
                }
                break;
            default:
                break;
            }
            if (glyph != 0xFFFF) {
                return glyph;
            }
        }
        return std::nullopt;
    };
    constexpr std::pair<uint32_t, Input> kButtons[]{
        {0xE000, Input::A}, {0xE001, Input::B},        {0xE002, Input::X},    {0xE003, Input::Y},
        {0xE004, Input::L}, {0xE005, Input::R},        {0xE006, Input::DPad}, {0xE052, Input::L},
        {0xE053, Input::R}, {0xE077, Input::CirclePad}};
    std::vector<FontSheet> out;
    for (const auto& [code, input] : kButtons) {
        const auto glyph = glyph_of(code);
        if (!glyph || *glyph / (columns * rows) >= sheets) {
            continue;
        }
        const uint32_t address = data + *glyph / (columns * rows) * sheet_size;
        const uint32_t in_sheet = *glyph % (columns * rows);
        const uint32_t x = in_sheet % columns * (cell_w + 1) + 1,
                       y = in_sheet / columns * (cell_h + 1) + 1;
        auto it = std::find_if(out.begin(), out.end(),
                               [&](const FontSheet& s) { return s.address == address; });
        if (it == out.end()) {
            it = out.insert(out.end(), {address, width, height, format, {}});
        }
        const Patch patch{input,
                          {static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                           static_cast<uint16_t>(x + cell_w), static_cast<uint16_t>(y + cell_h)},
                          Way::Glyph};
        // The stand-in font has one L and one R for both codes.
        if (std::ranges::none_of(it->patches,
                                 [&](const Patch& p) { return p.box.x0 == x && p.box.y0 == y; })) {
            it->patches.push_back(patch);
        }
    }
    return out;
}

} // namespace UprisingVr::Prompts

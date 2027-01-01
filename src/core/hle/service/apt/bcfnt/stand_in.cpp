// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <tuple>
#include <utility>
#include <vector>
#include "core/hle/service/apt/bcfnt/bcfnt.h"
#include "core/hle/service/apt/bcfnt/stand_in.h"

namespace Service::APT::BCFNT {

namespace {

constexpr u16 kMappingList = 2, kFormatA4 = 11;

struct Entry {
    u16_le code, glyph;
};
static_assert(sizeof(Entry) == 4);

template <typename T>
bool Read(std::span<const u8> memory, std::size_t at, T& out) {
    if (at > memory.size() || memory.size() - at < sizeof(T)) {
        return false;
    }
    std::memcpy(&out, memory.data() + at, sizeof(T));
    return true;
}

/// Where a pixel of an A4 texture is, in half bytes.
std::size_t Texel(u32 x, u32 y, u32 width) {
    std::size_t in_tile = 0;
    for (u32 bit = 0; bit < 3; bit++) {
        in_tile |= (x >> bit & 1) << (2 * bit) | (y >> bit & 1) << (2 * bit + 1);
    }
    return (std::size_t{y / 8} * (width / 8) + x / 8) * 64 + in_tile;
}

// What the stand-in has beside ASCII is from another, thinner pixel font, with holes in its
// strokes: those are made anew here from its own letters and signs.

enum class Mark { None, Grave, Acute, Circumflex, Tilde, Diaeresis, Cedilla };

struct Made {
    u16 code, base;
    Mark mark = Mark::None;
};
constexpr Made kLetters[] = {
    {0xC0, 'A', Mark::Grave},      {0xC1, 'A', Mark::Acute},      {0xC2, 'A', Mark::Circumflex},
    {0xC4, 'A', Mark::Diaeresis},  {0xC7, 'C', Mark::Cedilla},    {0xC8, 'E', Mark::Grave},
    {0xC9, 'E', Mark::Acute},      {0xCA, 'E', Mark::Circumflex}, {0xCB, 'E', Mark::Diaeresis},
    {0xCC, 'I', Mark::Grave},      {0xCD, 'I', Mark::Acute},      {0xCE, 'I', Mark::Circumflex},
    {0xCF, 'I', Mark::Diaeresis},  {0xD1, 'N', Mark::Tilde},      {0xD2, 'O', Mark::Grave},
    {0xD3, 'O', Mark::Acute},      {0xD4, 'O', Mark::Circumflex}, {0xD6, 'O', Mark::Diaeresis},
    {0xD9, 'U', Mark::Grave},      {0xDA, 'U', Mark::Acute},      {0xDB, 'U', Mark::Circumflex},
    {0xDC, 'U', Mark::Diaeresis},  {0xE0, 'a', Mark::Grave},      {0xE1, 'a', Mark::Acute},
    {0xE2, 'a', Mark::Circumflex}, {0xE4, 'a', Mark::Diaeresis},  {0xE7, 'c', Mark::Cedilla},
    {0xE8, 'e', Mark::Grave},      {0xE9, 'e', Mark::Acute},      {0xEA, 'e', Mark::Circumflex},
    {0xEB, 'e', Mark::Diaeresis},  {0xEC, 'i', Mark::Grave},      {0xED, 'i', Mark::Acute},
    {0xEE, 'i', Mark::Circumflex}, {0xEF, 'i', Mark::Diaeresis},  {0xF1, 'n', Mark::Tilde},
    {0xF2, 'o', Mark::Grave},      {0xF3, 'o', Mark::Acute},      {0xF4, 'o', Mark::Circumflex},
    {0xF6, 'o', Mark::Diaeresis},  {0xF9, 'u', Mark::Grave},      {0xFA, 'u', Mark::Acute},
    {0xFB, 'u', Mark::Circumflex}, {0xFC, 'u', Mark::Diaeresis},
    // The wide ones the game's "A x B" is written with, and their like.
    {0xFF05, '%'}, {0xFF08, '('}, {0xFF0B, '+'}, {0xFF1A, ':'}, {0xFF1F, '?'}, {0xFF21, 'A'},
    {0xFF22, 'B'},
};

constexpr u32 kTop = 5, kCapTop = 6, kSmallTop = 9, kBase = 20; // rows of a cell 30 high

/// A cell of the sheets, drawn into.
struct Cell {
    u32 wide, high;
    std::vector<u8> ink = std::vector<u8>(std::size_t{wide} * high);

    u8 Get(u32 x, u32 y) const {
        return x < wide && y < high ? ink[std::size_t{y} * wide + x] : 0;
    }
    void Set(u32 x, u32 y, u8 value) {
        if (x < wide && y < high) {
            u8& at = ink[std::size_t{y} * wide + x];
            at = std::max(at, value);
        }
    }
    /// A straight stroke as thick as the letters'.
    void Line(float x0, float y0, float x1, float y1, float thick = 2.2f) {
        const float dx = x1 - x0, dy = y1 - y0, length = std::max(dx * dx + dy * dy, 0.001f);
        for (u32 y = 0; y < high; y++) {
            for (u32 x = 0; x < wide; x++) {
                const float px = static_cast<float>(x) + 0.5f - x0,
                            py = static_cast<float>(y) + 0.5f - y0;
                const float t = std::clamp((px * dx + py * dy) / length, 0.0f, 1.0f);
                const float away = std::hypot(px - t * dx, py - t * dy);
                Set(x, y, static_cast<u8>(std::lround(
                              std::clamp(0.5f * thick + 0.5f - away, 0.0f, 1.0f) * 15.0f)));
            }
        }
    }
    /// The columns with ink: [first, second); empty: {0, 0}.
    std::pair<u32, u32> Across() const {
        u32 from = wide, to = 0;
        for (u32 y = 0; y < high; y++) {
            for (u32 x = 0; x < wide; x++) {
                if (Get(x, y) > 4) {
                    from = std::min(from, x);
                    to = std::max(to, x + 1);
                }
            }
        }
        return from < to ? std::pair{from, to} : std::pair{0u, 0u};
    }
    /// `other` moved by (dx, dy); `turned`: half a turn first, about its ink's middle.
    void Add(const Cell& other, int dx, int dy, bool turned = false) {
        u32 top = high, bottom = 0;
        const auto [from, to] = other.Across();
        for (u32 y = 0; y < high; y++) {
            for (u32 x = 0; x < wide; x++) {
                if (other.Get(x, y) > 4) {
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                }
            }
        }
        for (u32 y = 0; y < high; y++) {
            for (u32 x = 0; x < wide; x++) {
                const u32 sx = turned ? from + to - 1 - x : x, sy = turned ? top + bottom - y : y;
                if (const u8 v = other.Get(sx, sy)) {
                    Set(static_cast<u32>(static_cast<int>(x) + dx),
                        static_cast<u32>(static_cast<int>(y) + dy), v);
                }
            }
        }
    }
    /// The accent over the letter's middle, or the cedilla under it.
    void Put(Mark mark, bool capital) {
        const auto [from, to] = Across();
        const float m = 0.5f * static_cast<float>(from + to);
        // Over a capital there are only the cell's first rows.
        const float a = capital ? 1.4f : 4.4f, b = capital ? 3.9f : 7.0f;
        switch (mark) {
        case Mark::Grave:
            Line(m - 2.0f, a, m + 1.0f, b);
            break;
        case Mark::Acute:
            Line(m - 1.0f, b, m + 2.0f, a);
            break;
        case Mark::Circumflex:
            Line(m - 3.0f, b, m, a);
            Line(m, a, m + 3.0f, b);
            break;
        case Mark::Tilde:
            Line(m - 3.5f, b, m - 1.5f, a, 1.8f);
            Line(m - 1.5f, a, m + 1.5f, b, 1.8f);
            Line(m + 1.5f, b, m + 3.5f, a, 1.8f);
            break;
        case Mark::Diaeresis:
            Line(m - 2.5f, a + 0.8f, m - 2.5f, b - 0.6f, 2.4f);
            Line(m + 2.5f, a + 0.8f, m + 2.5f, b - 0.6f, 2.4f);
            break;
        case Mark::Cedilla:
            Line(m, static_cast<float>(kBase), m + 1.0f, 22.0f, 1.8f);
            Line(m + 1.0f, 22.0f, m - 1.5f, 24.0f, 1.8f);
            break;
        case Mark::None:
            break;
        }
    }
};

} // namespace

std::size_t MendStandIn(std::span<u8> memory) {
    CFNT head;
    if (!Read(memory, 0, head) || std::memcmp(head.magic, "CFNT", 4) != 0 ||
        head.file_size > memory.size()) {
        return 0;
    }
    const std::size_t size = head.file_size;
    TGLP sheets{};
    CWDH widths{};
    CMAP table{};
    std::size_t widths_at = 0, table_at = 0;
    int tables = 0;
    for (std::size_t at = head.header_size, i = 0; i < head.num_blocks; i++) {
        SectionHeader section;
        if (!Read(memory, at, section) || section.section_size < sizeof(section)) {
            return 0;
        }
        if (std::memcmp(section.magic, "TGLP", 4) == 0) {
            Read(memory, at, sheets);
        } else if (std::memcmp(section.magic, "CWDH", 4) == 0) {
            Read(memory, at, widths);
            widths_at = at;
        } else if (std::memcmp(section.magic, "CMAP", 4) == 0) {
            Read(memory, at, table);
            table_at = at;
            tables++;
        }
        at += section.section_size;
    }
    // As the stand-in is: one table, a sorted list, the last thing in it.
    const std::size_t list_at = table_at + sizeof(CMAP) + sizeof(u16);
    u16_le count{};
    if (tables != 1 || table.mapping_method != kMappingList || widths_at == 0 ||
        table_at + table.section_size != size || !Read(memory, list_at - sizeof(u16), count) ||
        list_at + std::size_t{count} * sizeof(Entry) > size ||
        sheets.sheet_image_format != kFormatA4 || sheets.num_columns == 0 || sheets.num_rows == 0 ||
        std::size_t{sheets.sheet_data_offset} + std::size_t{sheets.sheet_size} * sheets.num_sheets >
            size) {
        return 0;
    }
    std::vector<Entry> list(count);
    std::memcpy(list.data(), &memory[list_at], list.size() * sizeof(Entry));
    const auto find = [&list](u16 code) {
        return std::lower_bound(list.begin(), list.end(), code,
                                [](const Entry& e, u16 c) { return e.code < c; });
    };

    struct Wave {
        u32 glyph, wide;
    };
    std::vector<Wave> waves;
    // Each has its place behind the closing brace before it.
    for (const u16 code : {u16{0x7E}, u16{0xFF5E}}) {
        const auto brace = find(code - 1);
        if (brace == list.end() || brace->code != code - 1) {
            return 0;
        }
        const u16 glyph = brace->glyph + 1;
        const auto place = brace + 1;
        std::array<u8, 3> width; // from the left, the letter's, to the next one
        if ((place != list.end() && place->code == code) ||
            std::any_of(list.begin(), list.end(),
                        [glyph](const Entry& e) { return e.glyph == glyph; }) ||
            glyph < widths.start_index || glyph > widths.end_index ||
            glyph / (sheets.num_columns * sheets.num_rows) >= sheets.num_sheets ||
            !Read(memory, widths_at + sizeof(CWDH) + std::size_t{3} * (glyph - widths.start_index),
                  width)) {
            return 0;
        }
        waves.push_back({glyph, std::min<u32>(width[1], sheets.cell_width)});
        Entry entry;
        entry.code = code;
        entry.glyph = glyph;
        list.insert(place, entry);
    }
    const auto pixel = [&](u32 glyph, u32 x, u32 y) {
        const u32 per_sheet = u32{sheets.num_columns} * sheets.num_rows;
        const u32 in_sheet = glyph % per_sheet;
        const std::size_t texel = Texel(
            in_sheet % sheets.num_columns * (sheets.cell_width + 1u) + 1 + x,
            in_sheet / sheets.num_columns * (sheets.cell_height + 1u) + 1 + y, sheets.sheet_width);
        const std::size_t at = sheets.sheet_data_offset +
                               std::size_t{sheets.sheet_size} * (glyph / per_sheet) + texel / 2;
        return at < size ? memory[at] >> 4 * (texel & 1) & 15 : 0;
    };
    const auto l = find(0xE004), r = find(0xE005), l2 = find(0xE052), r2 = find(0xE053);
    const auto is = [&list](auto at, u16 code) { return at != list.end() && at->code == code; };
    if (is(l, 0xE004) && is(r, 0xE005) && is(l2, 0xE052) && is(r2, 0xE053)) {
        bool boxes = true;
        for (u32 y = 0; y < sheets.cell_height; y++) {
            for (u32 x = 0; x < sheets.cell_width; x++) {
                boxes &= pixel(l2->glyph, x, y) == pixel(r2->glyph, x, y);
            }
        }
        if (boxes) {
            l2->glyph = l->glyph;
            r2->glyph = r->glyph;
        }
    }
    const std::size_t more = waves.size() * sizeof(Entry);
    if (memory.size() - size < more) {
        return 0;
    }

    for (const Wave& wave : waves) {
        const u32 in_sheet = wave.glyph % (sheets.num_columns * sheets.num_rows);
        const u32 x0 = in_sheet % sheets.num_columns * (sheets.cell_width + 1) + 1;
        const u32 y0 = in_sheet / sheets.num_columns * (sheets.cell_height + 1) + 1;
        u8* const sheet = &memory[sheets.sheet_data_offset +
                                  std::size_t{sheets.sheet_size} *
                                      (wave.glyph / (sheets.num_columns * sheets.num_rows))];
        // At the height of the minus, as thick as the letters.
        const float middle = 0.45f * sheets.cell_height, high = 0.075f * sheets.cell_height;
        constexpr float kThick = 2.4f;
        const float turn = 2.0f * std::numbers::pi_v<float> / static_cast<float>(wave.wide);
        for (u32 y = 0; y < sheets.cell_height; y++) {
            for (u32 x = 0; x < wave.wide; x++) {
                const float at = (static_cast<float>(x) + 0.5f) * turn;
                const float off = static_cast<float>(y) + 0.5f - (middle - high * std::sin(at));
                const float slope = high * turn * std::cos(at);
                const float away = std::abs(off) / std::sqrt(1.0f + slope * slope);
                const float ink = std::clamp(0.5f * kThick + 0.5f - away, 0.0f, 1.0f);
                const u8 alpha = static_cast<u8>(std::lround(ink * 15.0f));
                const std::size_t texel = Texel(x0 + x, y0 + y, sheets.sheet_width);
                if (texel / 2 < sheets.sheet_size) {
                    u8& pair = sheet[texel / 2];
                    pair = texel & 1 ? static_cast<u8>((pair & 0x0F) | alpha << 4)
                                     : static_cast<u8>((pair & 0xF0) | alpha);
                }
            }
        }
    }
    // The rest, where the font has both the sign and what it is made of.
    const auto glyph_of = [&](u16 code) -> int {
        const auto at = find(code);
        if (at == list.end() || at->code != code || at->glyph < widths.start_index ||
            at->glyph > widths.end_index ||
            at->glyph / (sheets.num_columns * sheets.num_rows) >= sheets.num_sheets) {
            return -1;
        }
        return at->glyph;
    };
    const auto width_at = [&](int glyph) {
        return widths_at + sizeof(CWDH) + std::size_t{3} * (glyph - widths.start_index);
    };
    const auto load = [&](u16 code) {
        Cell cell{sheets.cell_width, sheets.cell_height};
        std::array<u8, 3> width{};
        if (const int glyph = glyph_of(code); glyph >= 0 && Read(memory, width_at(glyph), width)) {
            for (u32 y = 0; y < cell.high; y++) {
                // Past its width a cell has bits the game never shows.
                for (u32 x = 0; x < std::min<u32>(width[1], cell.wide); x++) {
                    cell.Set(x, y, static_cast<u8>(pixel(glyph, x, y)));
                }
            }
        }
        return cell;
    };
    // `width`: from the left, the sign's, to the next one.
    const auto store = [&](u16 code, const Cell& cell, const std::array<u8, 3>& width) {
        const int glyph = glyph_of(code);
        if (glyph < 0 || width_at(glyph) + 3 > size) {
            return;
        }
        const u32 per_sheet = u32{sheets.num_columns} * sheets.num_rows;
        const u32 in_sheet = static_cast<u32>(glyph) % per_sheet;
        const u32 x0 = in_sheet % sheets.num_columns * (sheets.cell_width + 1u) + 1;
        const u32 y0 = in_sheet / sheets.num_columns * (sheets.cell_height + 1u) + 1;
        u8* const sheet =
            &memory[sheets.sheet_data_offset +
                    std::size_t{sheets.sheet_size} * (static_cast<u32>(glyph) / per_sheet)];
        for (u32 y = 0; y < cell.high; y++) {
            for (u32 x = 0; x < cell.wide; x++) {
                const std::size_t texel = Texel(x0 + x, y0 + y, sheets.sheet_width);
                if (texel / 2 < sheets.sheet_size) {
                    u8& pair = sheet[texel / 2];
                    const u8 alpha = cell.Get(x, y);
                    pair = texel & 1 ? static_cast<u8>((pair & 0x0F) | alpha << 4)
                                     : static_cast<u8>((pair & 0xF0) | alpha);
                }
            }
        }
        std::memcpy(&memory[width_at(glyph)], width.data(), width.size());
    };
    const auto width_of = [&](u16 code) {
        std::array<u8, 3> width{};
        if (const int glyph = glyph_of(code); glyph >= 0) {
            Read(memory, width_at(glyph), width);
        }
        return width;
    };
    const auto has = [&](u16 code) { return glyph_of(code) >= 0; };

    for (const Made& made : kLetters) {
        if (!has(made.code) || !has(made.base)) {
            continue;
        }
        Cell cell = load(made.base);
        const bool capital = made.base >= 'A' && made.base <= 'Z';
        std::array<u8, 3> width = width_of(made.base);
        if (made.base == 'i') { // without its dot, and room for an accent wider than it is
            std::fill_n(cell.ink.begin(), std::size_t{kSmallTop} * cell.wide, u8{0});
            Cell moved{sheets.cell_width, sheets.cell_height};
            moved.Add(cell, 2, 0);
            cell = moved;
            width = {static_cast<u8>(width[0] - 2), static_cast<u8>(width[1] + 4), width[2]};
        }
        cell.Put(made.mark, capital);
        store(made.code, cell, width);
    }
    const Cell none{sheets.cell_width, sheets.cell_height};
    // ¿ and ¡: ? and ! on their heads, hanging below the line.
    for (const auto& [code, base] : {std::pair<u16, u16>{0xBF, '?'}, {0xA1, '!'}}) {
        if (has(base)) {
            Cell cell = none;
            cell.Add(load(base), 0, static_cast<int>(kSmallTop - kCapTop), true);
            store(code, cell, width_of(base));
        }
    }
    // The quotes are commas, set high or low and turned as they open or close.
    if (has(',')) {
        const Cell comma = load(',');
        const std::array<u8, 3> one = width_of(',');
        const std::array<u8, 3> two{one[0], static_cast<u8>(one[1] + 4),
                                    static_cast<u8>(one[2] + 4)};
        constexpr int kHigh = -12;
        struct Quote {
            u16 code;
            bool turned, pair;
            int down;
        };
        for (const Quote& q : {Quote{0x2018, true, false, kHigh}, Quote{0x2019, false, false, kHigh},
                               Quote{0x201C, true, true, kHigh}, Quote{0x201D, false, true, kHigh},
                               Quote{0x201E, false, true, 0}}) {
            Cell cell = none;
            cell.Add(comma, 0, q.down, q.turned);
            if (q.pair) {
                cell.Add(comma, 4, q.down, q.turned);
            }
            store(q.code, cell, q.pair ? two : one);
        }
    }
    if (has('.')) {
        const Cell dot = load('.');
        Cell cell = none;
        for (const int x : {0, 5, 10}) {
            cell.Add(dot, x, 0);
        }
        store(0x2026, cell, {1, 13, 15});
    }
    if (has('n')) { // « and »
        for (const u16 code : {u16{0xAB}, u16{0xBB}}) {
            Cell cell = none;
            const float open = code == 0xAB ? 0.0f : 3.5f, tip = 3.5f - open;
            for (const float x : {0.8f, 6.3f}) {
                cell.Line(x + tip, 10.5f, x + open, 14.5f, 2.0f);
                cell.Line(x + open, 14.5f, x + tip, 18.5f, 2.0f);
            }
            store(code, cell, {1, 12, 14});
        }
    }
    if (has('x')) { // ×
        Cell cell = none;
        cell.Line(1.5f, 10.5f, 9.5f, 18.5f);
        cell.Line(1.5f, 18.5f, 9.5f, 10.5f);
        store(0xD7, cell, {1, 11, 13});
    }
    if (has('B')) { // ß
        Cell cell = none;
        constexpr float kBowls[][2]{{2.2f, 20.0f}, {2.2f, 8.5f},  {3.4f, 6.6f},  {5.8f, 5.9f},
                                    {8.4f, 6.8f},  {9.2f, 9.0f},  {8.2f, 11.2f}, {5.8f, 12.6f},
                                    {8.8f, 13.8f}, {10.4f, 16.2f}, {9.4f, 18.8f}, {6.8f, 19.4f},
                                    {5.4f, 19.0f}};
        for (std::size_t i = 1; i < std::size(kBowls); i++) {
            cell.Line(kBowls[i - 1][0], kBowls[i - 1][1], kBowls[i][0], kBowls[i][1]);
        }
        store(0xDF, cell, width_of('b'));
    }
    // œ and Œ: the two letters, narrower, sharing a stroke.
    for (const auto& [code, left, right] :
         {std::tuple<u16, u16, u16>{0x153, 'o', 'e'}, {0x152, 'O', 'E'}}) {
        if (!has(left) || !has(right)) {
            continue;
        }
        Cell cell = none;
        u32 at = 0;
        for (const u16 base : {left, right}) {
            const Cell letter = load(base);
            const auto [from, to] = letter.Across();
            const u32 narrow = (to - from) * 3 / 4;
            for (u32 y = 0; y < cell.high; y++) {
                for (u32 x = 0; x < narrow; x++) {
                    cell.Set(at + x, y, letter.Get(from + x * (to - from) / narrow, y));
                }
            }
            at += narrow - 1;
        }
        const u8 wide = static_cast<u8>(std::min(at + 1, cell.wide));
        store(code, cell, {1, wide, static_cast<u8>(wide + 2)});
    }
    count = static_cast<u16>(list.size());
    std::memcpy(&memory[list_at - sizeof(u16)], &count, sizeof(count));
    std::memcpy(&memory[list_at], list.data(), list.size() * sizeof(Entry));
    table.section_size += static_cast<u32>(more);
    std::memcpy(&memory[table_at], &table, sizeof(table));
    head.file_size += static_cast<u32>(more);
    std::memcpy(memory.data(), &head, sizeof(head));
    return size + more;
}

} // namespace Service::APT::BCFNT

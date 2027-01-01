// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <cstring>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "core/hle/service/apt/bcfnt/bcfnt.h"
#include "core/hle/service/apt/bcfnt/stand_in.h"

using namespace Service::APT::BCFNT;

namespace {

constexpr std::size_t kSheet = 128 * 32 / 2, kSheets = 0x100, kWidths = kSheets + 2 * kSheet,
                      kTable = kWidths + 16 + 3 * 10, kSize = kTable + 22 + 2 * 4;

template <typename T>
void Put(std::vector<u8>& f, std::size_t at, const T& v) {
    std::memcpy(&f[at], &v, sizeof(v));
}
u16 At(const std::vector<u8>& f, std::size_t at) {
    return static_cast<u16>(f[at] | f[at + 1] << 8);
}

/// Two sheets of five letters. The braces are 3 and 7, so the waves go to 4 and 8.
std::vector<u8> Font(std::size_t room) {
    std::vector<u8> f(kSize + room);
    CFNT head{};
    std::memcpy(head.magic, "CFNT", 4);
    head.header_size = 20;
    head.file_size = kSize;
    head.num_blocks = 3;
    Put(f, 0, head);
    TGLP sheets{};
    std::memcpy(sheets.magic, "TGLP", 4);
    sheets.section_size = kWidths - 20;
    sheets.cell_width = 24;
    sheets.cell_height = 30;
    sheets.sheet_size = kSheet;
    sheets.num_sheets = 2;
    sheets.sheet_image_format = 11;
    sheets.num_columns = 5;
    sheets.num_rows = 1;
    sheets.sheet_width = 128;
    sheets.sheet_height = 32;
    sheets.sheet_data_offset = kSheets;
    Put(f, 20, sheets);
    CWDH widths{};
    std::memcpy(widths.magic, "CWDH", 4);
    widths.section_size = kTable - kWidths;
    widths.end_index = 9;
    Put(f, kWidths, widths);
    for (std::size_t g = 0; g < 10; g++) {
        f[kWidths + 16 + 3 * g + 1] = g == 8 ? 20 : 13;
    }
    CMAP table{};
    std::memcpy(table.magic, "CMAP", 4);
    table.section_size = kSize - kTable;
    table.code_end = 0xFFFF;
    table.mapping_method = 2;
    Put(f, kTable, table);
    const u16 list[]{2, 0x7D, 3, 0xFF5D, 7};
    Put(f, kTable + 20, list);
    return f;
}

/// How many half bytes of a sheet have ink.
int Ink(const std::vector<u8>& f, std::size_t sheet) {
    int n = 0;
    for (std::size_t i = 0; i < kSheet; i++) {
        const u8 b = f[kSheets + sheet * kSheet + i];
        n += ((b & 15) != 0) + (b >> 4 != 0);
    }
    return n;
}

} // namespace

TEST_CASE("The stand-in font gets its two waves", "[core][bcfnt]") {
    auto f = Font(64);
    REQUIRE(MendStandIn(f) == kSize + 8);
    CFNT head;
    std::memcpy(&head, f.data(), sizeof(head));
    CHECK(head.file_size == kSize + 8);
    const u16 want[]{4, 0x7D, 3, 0x7E, 4, 0xFF5D, 7, 0xFF5E, 8};
    for (std::size_t i = 0; i < std::size(want); i++) {
        CHECK(At(f, kTable + 20 + 2 * i) == want[i]);
    }
    CHECK(Ink(f, 0) > 30);
    CHECK(Ink(f, 1) > Ink(f, 0)); // the wide one
    CHECK(MendStandIn(f) == 0);   // it has them now
}

TEST_CASE("The stand-in font's second L and R are its first", "[core][bcfnt]") {
    // The four codes in the list, on the places 0, 1, 2 and 9.
    const u16 list[]{6, 0x7D, 3, 0xE004, 0, 0xE005, 1, 0xE052, 2, 0xE053, 9, 0xFF5D, 7};
    auto f = Font(64);
    CFNT head;
    std::memcpy(&head, f.data(), sizeof(head));
    head.file_size = kSize + 16;
    Put(f, 0, head);
    CMAP table;
    std::memcpy(&table, &f[kTable], sizeof(table));
    table.section_size = table.section_size + 16;
    Put(f, kTable, table);
    Put(f, kTable + 20, list);
    auto other = f;
    REQUIRE(MendStandIn(f) == kSize + 24);
    const u16 want[]{8,      0x7D, 3,      0x7E, 4,      0xE004, 0,      0xE005, 1,
                     0xE052, 0,    0xE053, 1,    0xFF5D, 7,      0xFF5E, 8};
    for (std::size_t i = 0; i < std::size(want); i++) {
        CHECK(At(f, kTable + 20 + 2 * i) == want[i]);
    }
    // One with pictures of its own for them keeps those.
    other[kSheets + kSheet + (128 / 8 + 104 / 8) * 32] = 0xFF;
    REQUIRE(MendStandIn(other) == kSize + 24);
    CHECK(At(other, kTable + 20 + 2 * 10) == 2);
}

TEST_CASE("The stand-in font's accented letters are its letters with the accent", "[core][bcfnt]") {
    // The braces, e on place 0 (inked in one corner) and é on place 1.
    const u16 list[]{4, 'e', 0, 0x7D, 3, 0xE9, 1, 0xFF5D, 7};
    auto f = Font(64);
    CFNT head;
    std::memcpy(&head, f.data(), sizeof(head));
    head.file_size = kSize + 8;
    Put(f, 0, head);
    CMAP table;
    std::memcpy(&table, &f[kTable], sizeof(table));
    table.section_size = table.section_size + 8;
    Put(f, kTable, table);
    Put(f, kTable + 20, list);
    f[kWidths + 16 + 1] = 11;
    REQUIRE(MendStandIn(f) == kSize + 16);
    CHECK(f[kWidths + 16 + 3 + 1] == 11); // é is as wide as e
    CHECK(Ink(f, 0) > 40);                // the waves' and the accent's
}

TEST_CASE("Another font stays as it is", "[core][bcfnt]") {
    const auto same = [](std::vector<u8> f) {
        const auto before = f;
        return MendStandIn(f) == 0 && f == before;
    };
    CHECK(same(Font(4))); // no room
    CHECK(same({}));
    auto f = Font(64);
    f[0] = 'X';
    CHECK(same(f));
    f = Font(64);
    f[kTable + 12] = 0; // another kind of table
    CHECK(same(f));
    f = Font(64);
    f[kTable + 22 + 6] = 4; // the first wave's place is another letter's
    CHECK(same(f));
    f = Font(64);
    f.resize(kTable); // cut short
    CHECK(same(f));
}

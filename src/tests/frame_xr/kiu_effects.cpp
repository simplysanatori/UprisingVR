// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <limits>
#include <map>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_effects.h"

using Catch::Approx;
using namespace FrameXr::Kiu::Effects;
namespace KE = VideoCore::KiuEffects;

namespace {

struct Memory {
    std::map<uint32_t, uint32_t> words;
    bool Read32(uint32_t addr, uint32_t& out) const {
        const auto it = words.find(addr);
        out = it == words.end() ? 0 : it->second;
        return it != words.end();
    }
    void Byte(uint32_t addr, int8_t v) {
        uint32_t& w = words[addr & ~3u];
        const uint32_t at = 8 * (addr & 3u);
        w = (w & ~(0xFFu << at)) | static_cast<uint32_t>(static_cast<uint8_t>(v)) << at;
    }
    void Float(uint32_t addr, float v) {
        words[addr] = std::bit_cast<uint32_t>(v);
    }
};

struct One {
    uint32_t id;
    float left, lasts;
    uint32_t flags = 0;
};
constexpr uint32_t kRecords = 0x14B00000;

/// The game's list with these, in its places by turns.
Memory Game(const std::vector<One>& list) {
    Memory m;
    m.Byte(kPowerKinds + 5, 2);
    m.Byte(kPowerKinds + 6, 3);
    m.Byte(kPowerKinds + 7, 4);
    m.Byte(kKindIcons + 2, 17);
    m.Byte(kKindIcons + 3, 0x32);
    m.Byte(kKindIcons + 4, -1);
    m.Byte(kItemIcons + 0, -1);
    m.Byte(kItemIcons + 3, 9);
    uint32_t before = kHead + 4;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const uint32_t at = kEntries + static_cast<uint32_t>((i * 3) % kEntryCount) * kEntryBytes;
        const uint32_t record = kRecords + static_cast<uint32_t>(i) * 0x80;
        m.words[before] = at;
        m.words[at] = at;
        m.words[at + kId] = list[i].id;
        m.words[at + kRecord] = record;
        m.Float(at + kLeft, list[i].left);
        m.words[at + kFlags] = list[i].flags;
        m.Float(record + kRecordLasts, list[i].lasts);
        before = at + 4;
    }
    m.words[before] = kHead;
    return m;
}
std::vector<Entry> ReadOf(const std::vector<One>& list) {
    std::vector<Entry> out;
    REQUIRE(Read(Game(list), out));
    return out;
}

} // namespace

TEST_CASE("Kid Icarus effects: only the known game", "[frame_xr][kiu_effects]") {
    for (const bool usa : {false, true}) {
        Memory m;
        for (const auto& c : usa ? kCodeUsaRev1 : kCodeEur) {
            m.words[c.addr] = c.word;
        }
        CHECK(CodeMatches(m, usa));
        CHECK_FALSE(CodeMatches(m, !usa));
        m.words.begin()->second ^= 1;
        CHECK_FALSE(CodeMatches(m, usa));
        Memory a;
        for (const auto& c : usa ? kAilmentCodeUsaRev1 : kAilmentCodeEur) {
            a.words[c.addr] = c.word;
        }
        CHECK(AilmentCodeMatches(a, usa));
        CHECK_FALSE(AilmentCodeMatches(a, !usa));
        a.words.begin()->second ^= 1;
        CHECK_FALSE(AilmentCodeMatches(a, usa));
    }
}

TEST_CASE("Kid Icarus effects: the game's list", "[frame_xr][kiu_effects]") {
    CHECK(ReadOf({}).empty());
    const auto list = ReadOf({{0x01000005, 12.5f, 20.0f},
                              {0x01000007, 9.0f, 20.0f}, // no icon in the game
                              {0x02000003, 4.0f, 16.0f},
                              {0x02000000, 4.0f, 16.0f},     // nor this
                              {0x01000006, -1.0f, -1.0f, 1}, // runs until something ends it
                              {0x03000005, 4.0f, 16.0f},     // no such kind
                              {0x01FFFFFF, 4.0f, 16.0f},
                              {0x01000005, std::numeric_limits<float>::quiet_NaN(), 20.0f}});
    REQUIRE(list.size() == 3);
    CHECK(list[0].icon == 17);
    CHECK(list[0].left == 12.5f);
    CHECK(list[0].lasts == 20.0f);
    CHECK(list[1].icon == 9);
    CHECK(list[2].icon == 0x32);
    CHECK_FALSE(list[2].ends);

    // A list that isn't one: nothing, and no end is waited for.
    std::vector<Entry> out;
    Memory m = Game({{0x01000005, 12.5f, 20.0f}});
    m.words[kEntries + 4] = kEntries;
    CHECK_FALSE(Read(m, out));
    CHECK(out.empty());
    m.words[kEntries + 4] = 0x1000;
    CHECK_FALSE(Read(m, out));
    m.words[kEntries + 4] = kEntries + 4;
    CHECK_FALSE(Read(m, out));
    CHECK_FALSE(Read(Memory{}, out));
}

TEST_CASE("Kid Icarus effects: how long one was", "[frame_xr][kiu_effects]") {
    Tracker t;
    CHECK(t.Update(ReadOf({{0x01000005, 19.75f, 20.0f}})).at[0] == KE::Effect{17, 19.75f, 20.0f});
    CHECK(t.Update(ReadOf({{0x01000005, 5.0f, 20.0f}})).at[0] == KE::Effect{17, 5.0f, 20.0f});
    // A cheat's half an hour, down to its end.
    CHECK(t.Update(ReadOf({{0x01000005, 1800.0f, 20.0f}})).at[0].whole == 1800.0f);
    CHECK(t.Update(ReadOf({{0x01000005, 900.0f, 20.0f}})).at[0].whole == 1800.0f);
    // Come in play: the game's own time for it, not the record's (Pit may shorten it).
    CHECK(t.Update(ReadOf({})).count == 0);
    CHECK(t.Update(ReadOf({{0x02000003, 8.0f, 16.0f}})).at[0].whole == 8.0f);
    CHECK(t.Update(ReadOf({{0x02000003, 2.0f, 16.0f}})).at[0].whole == 8.0f);
    // Over a pause it keeps its length; one that came unseen has its record's.
    t.Gap();
    const auto after = t.Update(ReadOf({{0x02000003, 1.0f, 16.0f}, {0x01000005, 5.0f, 20.0f}}));
    REQUIRE(after.count == 2);
    CHECK(after.at[0].whole == 8.0f);
    CHECK(after.at[1].whole == 20.0f);
    Tracker u;
    CHECK(u.Update(ReadOf({{0x01000006, -1.0f, -1.0f, 1}})).at[0] == KE::Effect{0x32, 0.0f, 0.0f});
}

TEST_CASE("Kid Icarus effects: several at once", "[frame_xr][kiu_effects]") {
    Tracker t;
    const auto two = t.Update(
        ReadOf({{0x01000005, 3.0f, 20.0f}, {0x02000003, 9.0f, 16.0f}, {0x01000005, 12.0f, 20.0f}}));
    REQUIRE(two.count == 2); // the same picture once, for as long as it is there
    CHECK(two.at[0] == KE::Effect{17, 12.0f, 20.0f});
    CHECK(two.at[1] == KE::Effect{9, 9.0f, 16.0f});

    std::vector<Entry> many;
    for (uint32_t i = 0; i < 8; ++i) {
        many.push_back({.at = i,
                        .id = i,
                        .icon = static_cast<int>(i),
                        .left = i == 2 ? 50.0f : 10.0f + static_cast<float>(i),
                        .lasts = 60.0f,
                        .ends = i != 0});
    }
    const auto most = t.Update(many);
    REQUIRE(most.count == KE::kMost); // without the endless one and the longest
    for (std::size_t i = 0; i < most.count; ++i) {
        CHECK(most.at[i].icon != 0);
        CHECK(most.at[i].icon != 2);
    }
}

TEST_CASE("Kid Icarus effects: what enemies did to Pit", "[frame_xr][kiu_effects]") {
    constexpr uint32_t fighter = 0x141EBBC0, part = 0x141ED220, handle = 0x33B9C;
    Memory m;
    m.words[kPitHandle] = handle;
    m.words[kFighters + 8 * (handle & 0x1FF)] = fighter;
    m.words[kFighters + 8 * (handle & 0x1FF) + 4] = handle >> 9;
    m.words[fighter + kHealthPart] = part;
    m.words[part + kStates] = 0x801;
    // The game's tables: 1 to 11 are bits 11 to 1, all in a sheet of 8 a row.
    constexpr int kFields[] = {0, 12, 2, 1, 10, 9, 8, 11, 4, 3, 5, 6};
    for (uint32_t i = 0; i < kPictureCount; ++i) {
        m.words[kPictureBits + 4 * i] = i == 0 ? 0 : 1u << (kPictureCount - i);
        m.Float(kPictures + i * kPictureBytes + kPictureLeft,
                static_cast<float>(kFields[i] % 8 * 32 + 1));
        m.Float(kPictures + i * kPictureBytes + kPictureLeft + 4,
                static_cast<float>(kFields[i] / 8 * 32));
    }
    for (uint32_t i = 0; i < kAilmentCount; ++i) {
        m.Float(part + kAilmentLeft + 4 * i, -12.5f); // as freezing leaves its own
    }
    m.words[part + kAilmentBits] = 0;
    std::vector<Entry> out;
    CHECK(ReadAilments(m, out));
    CHECK(out.empty());

    m.words[part + kAilmentBits] = 1u << 0 | 1u << 2 | 1u << 7 | 1u << 9;
    m.Float(part + kAilmentLeft + 0, 1.0f); // kills: no picture
    m.Float(part + kAilmentLeft + 4 * 2, 7.0f);
    m.Float(part + kAilmentLeft + 4 * 7, 4.0f);
    CHECK(ReadAilments(m, out));
    REQUIRE(out.size() == 2); // the last one's time is over
    CHECK(out[0].icon == 5);  // the eggplant
    CHECK(out[1].icon == 9);  // poison
    CHECK(out[1].left == 4.0f);
    CHECK(out[1].ends);

    // Beside a power whose icon has the same number; its length is the longest it has had.
    Tracker t;
    out.push_back({.at = 1, .id = 0x02000003, .icon = 9, .left = 9.0f, .lasts = 16.0f});
    t.Update({});
    KE::List l = t.Update(out);
    REQUIRE(l.count == 3);
    CHECK(l.at[1] == KE::Effect{9, 4.0f, 4.0f, true});
    CHECK(l.at[2] == KE::Effect{9, 9.0f, 9.0f});
    out[1].left = 3.0f;
    CHECK(t.Update(out).at[1].whole == 4.0f);
    out[1].left = 6.0f; // poisoned again
    CHECK(t.Update(out).at[1].whole == 6.0f);
    // Each is from its own sheet.
    const KE::Quads q = KE::Draw(l);
    CHECK(q.icons.size() == 1);
    REQUIRE(q.ailments.size() == 2);
    CHECK(q.ailments[1].u0 == Approx(33.0f / 256));
    CHECK(q.ailments[1].v0 == Approx(1.0f - 32.0f / 256));
    CHECK(q.ailments[1].u1 == Approx(64.0f / 256));
    CHECK(q.ailments[1].v1 == Approx(1.0f - 63.0f / 256));
    l.Keep([](const KE::Effect& e) { return e.ailment; });
    CHECK(l.count == 2);
    CHECK(l.at[2] == KE::Effect{});

    // Its time stands: no bar.
    out.clear();
    m.words[part + kStates] |= kTimeStands;
    CHECK(ReadAilments(m, out));
    REQUIRE(out.size() == 3);
    CHECK(t.Update(out).at[0].whole == 0.0f);

    // Not there, or not as known.
    out.clear();
    m.words[kFighters + 8 * (handle & 0x1FF) + 4] = 1;
    CHECK_FALSE(ReadAilments(m, out));
    m.words[kPitHandle] = 0xFFFFFFFF;
    CHECK_FALSE(ReadAilments(m, out));
    CHECK_FALSE(ReadAilments(Memory{}, out));
    CHECK(out.empty());
}

TEST_CASE("Kid Icarus effects: the health bar's picture", "[frame_xr][kiu_effects]") {
    const auto at = [](float x, float y, float size, float left, float top) {
        return KE::IsBarsPicture(x, y, x + size, y + size, left / 256, 1 - top / 256,
                                 (left + size) / 256, 1 - (top + size) / 256);
    };
    CHECK(at(4.0f, 5.0f, 31.0f, 1.0f, 0.0f));   // the wing
    CHECK(at(4.2f, 7.5f, 31.0f, 33.0f, 32.0f)); // poison
    CHECK_FALSE(at(4.0f, 5.0f, 32.0f, 1.0f, 0.0f));
    CHECK_FALSE(at(4.0f, 5.0f, 31.0f, 10.0f, 0.0f));
}

TEST_CASE("Kid Icarus effects: how they are drawn", "[frame_xr][kiu_effects]") {
    const auto draw = [](float left, float whole) {
        KE::List l;
        l.count = 2;
        l.at[0] = {9, left, whole};
        l.at[1] = {0x32, 0.0f, 0.0f};
        return KE::Draw(l);
    };
    CHECK(KE::Draw({}).icons.empty());
    CHECK(KE::Wide(0) == 0.0f);
    CHECK(KE::Wide(2) == 68.0f);
    KE::Quads q = draw(15.0f, 20.0f);
    REQUIRE(q.icons.size() == 2);
    CHECK(q.icons[0].u0 == Approx(1.0f / 8)); // the second of the second row
    CHECK(q.icons[0].v0 == Approx(1.0f - 1.0f / 8));
    CHECK(q.icons[0].v1 == Approx(1.0f - 2.0f / 8));
    CHECK(q.icons[1].x0 == 36.0f);
    CHECK(q.icons[1].v1 == Approx(1.0f - 7.0f / 8));
    REQUIRE(q.rest.size() == 2); // the bar, three quarters full; none for the endless one
    CHECK(q.rest[1].x1 - q.rest[1].x0 == Approx(28.0f * 0.75f));
    CHECK(draw(10.0f, 20.0f).rest.size() == 4); // 1 and 0
    CHECK(draw(9.2f, 20.0f).rest.size() == 4);  // still the tenth
    CHECK(draw(9.0f, 20.0f).rest.size() == 3);
    const auto digit = [&](float left) {
        return static_cast<int>(draw(left, 20.0f).rest[2].u0 * 256.0f / 13.0f + 0.5f);
    };
    CHECK(digit(8.5f) == 9);
    CHECK(digit(3.0f) == 3);
    CHECK(digit(0.1f) == 1);
    // The last three seconds: red, and it blinks by its own time.
    CHECK(draw(3.0f, 20.0f).rest[1].color[1] > 0.5f);
    CHECK(draw(2.9f, 20.0f).rest[1].color[1] < 0.5f);
    CHECK_FALSE(KE::Dimmed(3.1f));
    CHECK(KE::Dimmed(2.6f));
    CHECK_FALSE(KE::Dimmed(2.9f));
    CHECK(draw(100.0f, 20.0f).rest[1].x1 == q.rest[0].x1 - 2.0f); // never wider than its ground
}

TEST_CASE("Kid Icarus effects: nothing for a program that doesn't ask", "[frame_xr][kiu_effects]") {
    KE::Live live;
    CHECK_FALSE(live.wanted.load());
    KE::List l;
    l.count = 1;
    live.Set(l); // whatever wrote it
    CHECK_FALSE(live.Any());
    CHECK(live.Get().count == 0);
    live.wanted = true;
    CHECK(live.Get() == l);
    live.wanted = false; // switched off with the game standing still
    CHECK(live.Get().count == 0);
    live.wanted = true;
    live.Set({});
    CHECK(live.Get().count == 0);
}

TEST_CASE("Kid Icarus effects: the game's own icon", "[frame_xr][kiu_effects]") {
    CHECK(KE::IsGamesIcon(2, 284.0f, 54.0f, 316.0f, 94.8f));  // at rest
    CHECK(KE::IsGamesIcon(2, 284.0f, 57.0f, 316.0f, 101.0f)); // its shadow lower
    CHECK(KE::IsGamesIcon(2, 320.0f, 54.0f, 352.0f, 94.8f));  // coming in
    CHECK_FALSE(KE::IsGamesIcon(1, 284.0f, 54.0f, 316.0f, 86.0f));
    CHECK_FALSE(KE::IsGamesIcon(2, 220.0f, 4.0f, 312.0f, 38.0f));    // the hearts
    CHECK_FALSE(KE::IsGamesIcon(2, 286.0f, 206.0f, 320.0f, 240.0f)); // the item held
}

TEST_CASE("Kid Icarus effects: in two rows", "[frame_xr][kiu_effects]") {
    KE::List l;
    l.count = 5;
    const auto one = KE::Draw(l), two = KE::Draw(l, 3);
    REQUIRE(one.icons.size() == 5);
    REQUIRE(two.icons.size() == 5);
    CHECK(one.icons[4].x1 == KE::Wide(5));
    CHECK(two.icons[2].x1 == KE::Wide(3));
    CHECK(two.icons[2].y0 == 0.0f);
    CHECK(two.icons[4].x1 == KE::Wide(2));
    CHECK(two.icons[4].y0 == KE::kHigh + KE::kBetween);
    CHECK(KE::RowsOf(5, 3) == 2);
    CHECK(KE::RowsOf(6, 3) == 2);
    CHECK(KE::RowsOf(5, 5) == 1);
    CHECK(KE::High(2) == 2.0f * KE::kHigh + KE::kBetween);
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: what is at work on Pit in Kid Icarus: Uprising, read from the game's memory, never
// written: the powers that last and the items picked up that do (Happy Trigger, Speed Boots and so
// on). The game has them in one list of the player's object with the seconds left, counted down by
// its own clock (EUR 0x7C77A4). One function puts them in (0x411C58), called for the powers with 1
// (0x3EFA3C) and for the items with 2 (0x6E6A60, which ends the item before); a time starts as what
// the record says, by chance between its two, times a factor of Pit's (0x42FEA4). Tables say which
// picture each has on the bottom screen (0x6E5928). What has none there has none here. Nothing
// about any power is in this file.
//
// What an enemy does to Pit (poison, the eggplant) isn't in this list: the part of a fighter that
// has his health has twelve times and a bit for each that is on (EUR 0x5C9324 puts one on, 0x573A44
// takes it off, 0x573918 counts them down). The health bar shows one of them, by a table of which
// bit is which picture and one of where the pictures are (0x58D6EC, 0x9F5478). All read here.
//
// Pure, unit tested (src/tests/frame_xr/kiu_effects.cpp).

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

#include "frame_xr/input/kiu_turn.h"
#include "video_core/kiu_effects.h"

namespace FrameXr::Kiu::Effects {

using Input::KiuTurn::CodeWord;
using VideoCore::KiuEffects::Effect;
using VideoCore::KiuEffects::List;

/// The code that says what the fields and the tables are; any other word and nothing is read.
inline constexpr std::array<CodeWord, 26> kCodeEur{{
    {0x54F1CC, 0x00E3F728}, // the battle's object
    {0x561C0C, 0xE2800A0B}, // add r0, r0, #0xB000 (the players in it)
    {0x561C10, 0xE2800FFE}, // add r0, r0, #0x3F8
    {0x6E596C, 0xE590473C}, // ldr r4, [r0, #0x73C] (a player's list)
    {0x7C77EC, 0xE5954464}, // ldr r4, [r5, #0x464] (the same, from +0x2D8)
    {0x7C77F4, 0xE2856E46}, // add r6, r5, #0x460 (its head)
    {0x7C7858, 0xE5D02018}, // ldrb r2, [r0, #0x18]
    {0x7C785C, 0xE3120001}, // tst r2, #1 (it doesn't run out)
    {0x7C7864, 0xED900A05}, // vldr s0, [r0, #0x14] (the seconds left)
    {0x7C7868, 0xEE300A48}, // vsub.f32 s0, s0, s16
    {0xA5B9F0, 0xE590200C}, // ldr r2, [r0, #0xC] (which it is)
    {0xA5B9F4, 0xE1A00C22}, // lsr r0, r2, #24 (1 a power, 2 an item)
    {0x4AF68C, 0x119100D0}, // ldrsbne r0, [r1, r0]
    {0x4AF694, 0x00CA84A0}, // a power's kind
    {0x75D714, 0xE19100D0}, // ldrsb r0, [r1, r0]
    {0x75D71C, 0x00CA866C}, // a kind's icon
    {0x75D8D8, 0xE19100D0}, // ldrsb r0, [r1, r0]
    {0x75D8E0, 0x00CA86AA}, // the items' icons
    {0xA1426C, 0xE3510033}, // cmp r1, #0x33 (so many icons)
    {0xA144B8, 0xE3C01007}, // bic r1, r0, #7 (8 a row)
    {0x4124AC, 0xE3500018}, // cmp r0, #0x18 (so many places in the list)
    {0x42FEC4, 0xE5801010}, // str r1, [r0, #0x10] (its record)
    {0x42FEC8, 0xE2811044}, // add r1, r1, #0x44 (its shortest and longest time)
    {0x42FF70, 0x35C40018}, // strblo r0, [r4, #0x18] (both below 0: no end)
    {0x42FF78, 0xE1850C06}, // orr r0, r5, r6, lsl #24
    {0x42FF84, 0xED840A05}, // vstr s0, [r4, #0x14]
}};
inline constexpr std::array<CodeWord, 26> kCodeUsaRev1{{
    {0x54F0FC, 0x00E3F728}, {0x561B3C, 0xE2800A0B}, {0x561B40, 0xE2800FFE}, {0x6E5820, 0xE590473C},
    {0x7C7654, 0xE5954464}, {0x7C765C, 0xE2856E46}, {0x7C76C0, 0xE5D02018}, {0x7C76C4, 0xE3120001},
    {0x7C76CC, 0xED900A05}, {0x7C76D0, 0xEE300A48}, {0xA5B770, 0xE590200C}, {0xA5B774, 0xE1A00C22},
    {0x4AF5F4, 0x119100D0}, {0x4AF5FC, 0x00CA84A0}, {0x75D57C, 0xE19100D0}, {0x75D584, 0x00CA866C},
    {0x75D740, 0xE19100D0}, {0x75D748, 0x00CA86AA}, {0xA13FE8, 0xE3510033}, {0xA14234, 0xE3C01007},
    {0x412414, 0xE3500018}, {0x42FE2C, 0xE5801010}, {0x42FE30, 0xE2811044}, {0x42FED8, 0x35C40018},
    {0x42FEE0, 0xE1850C06}, {0x42FEEC, 0xED840A05},
}};
/// The same for what enemies do to Pit.
inline constexpr std::array<CodeWord, 28> kAilmentCodeEur{{
    {0x54F1CC, 0x00E3F728}, // the battle's object
    {0x49C78C, 0xE15204A1}, // cmp r2, r1, lsr #9 (a handle of none: all its upper bits)
    {0x49C798, 0xE0012742}, // and r2, r1, r2, asr #14 (its place, the low 9 bits)
    {0x49C79C, 0xE0800182}, // add r0, r0, r2, lsl #3
    {0x49C7A4, 0xE15204A1}, // cmp r2, r1, lsr #9 (its number)
    {0x49C7BC, 0x00E11614}, // the fighters by their handles
    {0x557360, 0xE2800A0B}, // add r0, r0, #0xB000 (Pit's handle in the battle's object)
    {0x557370, 0xE2800F9E}, // add r0, r0, #0x278
    {0x54E454, 0xE5900208}, // ldr r0, [r0, #0x208] (the part with the health)
    {0x573940, 0xED900A84}, // vldr s0, [r0, #0x210] (the seconds left, 4 bytes each)
    {0x57395C, 0xE59521DC}, // ldr r2, [r5, #0x1DC] (a bit each)
    {0x573960, 0xE1120419}, // tst r2, sb, lsl r4
    {0x573968, 0xE5951174}, // ldr r1, [r5, #0x174]
    {0x573974, 0xE3110601}, // tst r1, #0x100000 (their time stands)
    {0x57397C, 0xEE700AC0}, // vsub.f32 s1, s1, s0
    {0x573A2C, 0xE354000C}, // cmp r4, #0xC (so many)
    {0x58D708, 0x13A0200B}, // movne r2, #0xB (as many pictures, by turns down to 1)
    {0x58D710, 0xE793C102}, // ldr ip, [r3, r2, lsl #2]
    {0x58D714, 0xE11C0001}, // tst ip, r1
    {0x58D770, 0x00CA94A4}, // the pictures' bits
    {0x9F54AC, 0xE0600180}, // rsb r0, r0, r0, lsl #3 (28 bytes each)
    {0x9F54B8, 0xE0810100}, // add r0, r1, r0, lsl #2
    {0x9F54D0, 0xED909A05}, // vldr s18, [r0, #0x14] (a picture's left)
    {0x9F54D4, 0xED908A06}, // vldr s16, [r0, #0x18] (its top)
    {0x9F54E0, 0xEE780A2A}, // vadd.f32 s1, s16, s21
    {0x9F4E98, 0x00CA9288}, // the pictures' places
    {0x9F5700, 0x41F80000}, // 31.0f (their size)
    {0x9F5704, 0x3B800000}, // 1 / 256.0f (the sheet's)
}};
inline constexpr std::array<CodeWord, 28> kAilmentCodeUsaRev1{{
    {0x54F0FC, 0x00E3F728}, {0x49C6F4, 0xE15204A1}, {0x49C700, 0xE0012742}, {0x49C704, 0xE0800182},
    {0x49C70C, 0xE15204A1}, {0x49C724, 0x00E11614}, {0x557290, 0xE2800A0B}, {0x5572A0, 0xE2800F9E},
    {0x54E384, 0xE5900208}, {0x573870, 0xED900A84}, {0x57388C, 0xE59521DC}, {0x573890, 0xE1120419},
    {0x573898, 0xE5951174}, {0x5738A4, 0xE3110601}, {0x5738AC, 0xEE700AC0}, {0x57395C, 0xE354000C},
    {0x58D638, 0x13A0200B}, {0x58D640, 0xE793C102}, {0x58D644, 0xE11C0001}, {0x58D6A0, 0x00CA94A4},
    {0x9F5228, 0xE0600180}, {0x9F5234, 0xE0810100}, {0x9F524C, 0xED909A05}, {0x9F5250, 0xED908A06},
    {0x9F525C, 0xEE780A2A}, {0x9F4C14, 0x00CA9288}, {0x9F547C, 0x41F80000}, {0x9F5480, 0x3B800000},
}};
template <class Reader, std::size_t N>
bool Matches(const Reader& m, const std::array<CodeWord, N>& code) {
    return std::all_of(code.begin(), code.end(), [&m](const CodeWord& c) {
        uint32_t w = 0;
        return m.Read32(c.addr, w) && w == c.word;
    });
}
template <class Reader>
bool CodeMatches(const Reader& m, bool usa) {
    return Matches(m, usa ? kCodeUsaRev1 : kCodeEur);
}
template <class Reader>
bool AilmentCodeMatches(const Reader& m, bool usa) {
    return Matches(m, usa ? kAilmentCodeUsaRev1 : kAilmentCodeEur);
}

// The same in both games.
inline constexpr uint32_t kPlayer = 0xE3F728 + 0xB3F8;
inline constexpr uint32_t kHead = kPlayer + 0x738; ///< {itself, the first, the last}
inline constexpr uint32_t kEntries = kHead + 0xC;  ///< {itself, the next, the one before, ...}
inline constexpr uint32_t kEntryBytes = 0x20, kEntryCount = 0x18;
inline constexpr uint32_t kId = 0xC, kRecord = 0x10, kLeft = 0x14, kFlags = 0x18;
inline constexpr uint32_t kRecordLasts = 0x48; ///< float in its record: the longest it lasts
inline constexpr uint32_t kPowerKinds = 0xCA84A0, kKindIcons = 0xCA866C, kItemIcons = 0xCA86AA;
inline constexpr uint32_t kPowerCount = kKindIcons - kPowerKinds;
inline constexpr uint32_t kKindCount = kItemIcons - kKindIcons;
inline constexpr uint32_t kItemCount = 19; ///< 0 to 18; other numbers follow
inline constexpr int kIconCount = 0x33;

/// The icon the game has for one, -1: none.
template <class Reader>
int IconOf(const Reader& m, uint32_t id) {
    const auto entry = [&m](uint32_t table, uint32_t count, uint32_t i) {
        uint32_t w = 0;
        if (i >= count || !m.Read32((table + i) & ~3u, w)) {
            return -1;
        }
        return static_cast<int>(static_cast<int8_t>(w >> (8 * ((table + i) & 3u))));
    };
    const uint32_t kind = id >> 24, which = id & 0xFFFFFFu;
    int icon = -1;
    if (kind == 1) {
        const int power = entry(kPowerKinds, kPowerCount, which);
        icon = power < 0 ? -1 : entry(kKindIcons, kKindCount, static_cast<uint32_t>(power));
    } else if (kind == 2) {
        icon = entry(kItemIcons, kItemCount, which);
    }
    return icon < kIconCount ? icon : -1;
}

// What enemies do to Pit, the same in both games.
inline constexpr uint32_t kPitHandle = 0xE3F728 + 0xB278, kFighters = 0xE11614;
inline constexpr uint32_t kHealthPart = 0x208;
inline constexpr uint32_t kStates = 0x174, kTimeStands = 0x100000; ///< in that part
inline constexpr uint32_t kAilmentBits = 0x1DC, kAilmentLeft = 0x210, kAilmentCount = 12;
inline constexpr uint32_t kPictureBits = 0xCA94A4, kPictures = 0xCA9288, kPictureCount = 12;
inline constexpr uint32_t kPictureBytes = 0x1C, kPictureLeft = 0x14; ///< floats: its left, its top
inline constexpr uint32_t kAilmentKind = 3; ///< an Entry's id: ours, the game has 1 and 2

struct Entry {
    uint32_t at = 0, id = 0; ///< its place, which it is
    int icon = 0;
    float left = 0.0f;
    float lasts = 0.0f; ///< by its record; 0: not known
    bool ends = true;
    bool operator==(const Entry&) const = default;
};
/// Those with an icon, in the game's order. False: the list isn't as known (or half changed).
template <class Reader>
bool Read(const Reader& m, std::vector<Entry>& out) {
    out.clear();
    uint32_t at = 0;
    if (!m.Read32(kHead + 4, at)) {
        return false;
    }
    for (uint32_t n = 0; at != kHead; ++n) {
        const uint32_t off = at - kEntries;
        uint32_t self = 0, next = 0, id = 0, record = 0, left = 0, flags = 0, lasts = 0;
        if (n == kEntryCount || at < kEntries || off >= kEntryCount * kEntryBytes ||
            off % kEntryBytes != 0 || !m.Read32(at, self) || self != at ||
            !m.Read32(at + 4, next) || !m.Read32(at + kId, id) || !m.Read32(at + kRecord, record) ||
            !m.Read32(at + kLeft, left) || !m.Read32(at + kFlags, flags)) {
            out.clear();
            return false;
        }
        Entry e{.at = at, .id = id, .left = std::bit_cast<float>(left), .ends = (flags & 1) == 0};
        e.icon = IconOf(m, id);
        if (record >= 0x08000000u && record < 0x40000000u && (record & 3u) == 0 &&
            m.Read32(record + kRecordLasts, lasts)) {
            const float f = std::bit_cast<float>(lasts);
            e.lasts = std::isfinite(f) && f > 0.0f ? f : 0.0f;
        }
        if (e.icon >= 0 && (!e.ends || (std::isfinite(e.left) && e.left > 0.0f))) {
            out.push_back(e);
        }
        at = next;
    }
    return true;
}

/// The field of the health bar's sheet the game has for the ailment of this bit, -1: none (the first,
/// that kills at once, and what isn't as known).
template <class Reader>
int PictureOf(const Reader& m, uint32_t bit) {
    for (uint32_t i = 1; i < kPictureCount; ++i) { // 0 is the wing
        uint32_t w = 0, left = 0, top = 0;
        const uint32_t at = kPictures + i * kPictureBytes + kPictureLeft;
        if (!m.Read32(kPictureBits + 4 * i, w) || w != bit) {
            continue;
        }
        if (!m.Read32(at, left) || !m.Read32(at + 4, top)) {
            return -1;
        }
        const float x = (std::bit_cast<float>(left) - 1.0f) / 32.0f;
        const float y = std::bit_cast<float>(top) / 32.0f;
        return x >= 0.0f && x < 8.0f && y >= 0.0f && y < 8.0f && x == std::floor(x) &&
                       y == std::floor(y)
                   ? static_cast<int>(x) + 8 * static_cast<int>(y)
                   : -1;
    }
    return -1;
}

/// Adds what enemies did to Pit. False: he isn't there, or isn't as known.
template <class Reader>
bool ReadAilments(const Reader& m, std::vector<Entry>& out) {
    const auto pointer = [](uint32_t p) {
        return p >= 0x08000000u && p < 0x40000000u && (p & 3u) == 0;
    };
    uint32_t handle = 0, fighter = 0, number = 0, part = 0, bits = 0, states = 0;
    if (!m.Read32(kPitHandle, handle)) {
        return false;
    }
    const uint32_t place = kFighters + (handle & 0x1FFu) * 8;
    if (handle >> 9 == 0x7FFFFFu || !m.Read32(place, fighter) || !m.Read32(place + 4, number) ||
        number != handle >> 9 || !pointer(fighter) || !m.Read32(fighter + kHealthPart, part) ||
        !pointer(part) || !m.Read32(part + kAilmentBits, bits) ||
        !m.Read32(part + kStates, states)) {
        return false;
    }
    for (uint32_t i = 0; i < kAilmentCount; ++i) {
        uint32_t left = 0;
        const uint32_t at = part + kAilmentLeft + 4 * i;
        if ((bits >> i & 1u) == 0 || !m.Read32(at, left)) {
            continue;
        }
        Entry e{.at = at,
                .id = kAilmentKind << 24 | i,
                .icon = PictureOf(m, 1u << i),
                .left = std::bit_cast<float>(left),
                .ends = (states & kTimeStands) == 0};
        if (e.icon >= 0 && (!e.ends || (std::isfinite(e.left) && e.left > 0.0f))) {
            out.push_back(e);
        }
    }
    return true;
}

/// What is shown of them. One's length is the time it has as it comes. Where it may have come
/// unseen (after a save state's load, a pause) that is its record's, if it's more.
class Tracker {
public:
    /// Not looked for a while.
    void Gap() {
        gap_ = true;
    }
    List Update(const std::vector<Entry>& now) {
        std::vector<Seen> seen;
        for (const Entry& e : now) {
            float whole = gap_ ? std::max(e.lasts, e.left) : e.left;
            const auto before = std::find_if(seen_.begin(), seen_.end(), [&e](const Seen& s) {
                return s.entry.at == e.at && s.entry.id == e.id;
            });
            if (before != seen_.end() && e.left <= before->entry.left) {
                whole = before->whole;
            }
            seen.push_back({e, whole});
        }
        seen_ = std::move(seen);
        gap_ = false;
        std::vector<Effect> all;
        for (const Seen& s : seen_) {
            const Effect e{static_cast<uint8_t>(s.entry.icon), s.entry.ends ? s.entry.left : 0.0f,
                           s.entry.ends ? s.whole : 0.0f, s.entry.id >> 24 == kAilmentKind};
            const auto same = std::find_if(all.begin(), all.end(), [&e](const Effect& o) {
                return o.icon == e.icon && o.ailment == e.ailment;
            });
            if (same == all.end()) {
                all.push_back(e);
            } else if (Longer(e, *same)) { // the same picture twice says nothing
                *same = e;
            }
        }
        while (all.size() > VideoCore::KiuEffects::kMost) { // those that end first are in
            all.erase(
                std::max_element(all.begin(), all.end(),
                                 [](const Effect& a, const Effect& b) { return Longer(b, a); }));
        }
        List out;
        out.count = all.size();
        std::copy(all.begin(), all.end(), out.at.begin());
        return out;
    }

private:
    struct Seen {
        Entry entry;
        float whole = 0.0f;
    };
    static bool Longer(const Effect& a, const Effect& b) {
        return b.whole > 0.0f && (a.whole <= 0.0f || a.left > b.left);
    }
    std::vector<Seen> seen_;
    bool gap_ = true;
};

} // namespace FrameXr::Kiu::Effects

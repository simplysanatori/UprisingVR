// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <cmath>
#include "frame_xr/input/kiu_hooks.h"
#include "uprising_vr/refresh/game_code.h"

namespace UprisingVr::Refresh {

namespace {

namespace Hooks = FrameXr::Input::KiuHooks;
static_assert(kCave >= Hooks::kImageBase + Hooks::kImageBytes && kCaveEnd <= Hooks::kMailbox);

constexpr uint32_t kThirtieth = 0x3D088889, kSixtieth = 0x3C888889;

constexpr Site kSites[] = {
    {Kind::Step, 0x828FAC, 0x828E14, 0xED800A08},    // vstr s0, [r0, #32]
    {Kind::Seconds, 0x8291F0, 0x829058, 0xEE200A20}, // vmul s0, s0, s1
    // The save's play time and the battle's own clock: VBlanks since the last picture, many while
    // a level loads. (When the game is late it makes two updates for a picture and each adds all
    // of it: too much.)
    {Kind::Elapsed, 0x6F5194, 0x6F5048, 0xE59040B0}, // ldr r4, [r0, #0xb0]
    {Kind::Elapsed, 0x6F47B0, 0x6F4664, 0xE59150B0}, // ldr r5, [r1, #0xb0]
    // The pad's and the touch screen's samples, one an update: a dash's flick, a double tap, a
    // drag, and the menus' own drag.
    {Kind::Constant, 0xA41C10, 0xA4198C, 0xED9F8ADD, kSixtieth},  // vldr s16, [pc, #884]
    {Kind::Constant, 0x5071DC, 0x50710C, 0xEDDF2A7F, kSixtieth},  // vldr s5, [pc, #508]
    {Kind::Constant, 0x4DBA7C, 0x4DB9AC, 0x8D9F3A3A, kSixtieth},  // vldrhi s6, [pc, #232]
    {Kind::Constant, 0xA42234, 0xA41FB0, 0xED9F0A15, kThirtieth}, // vldr s0, [pc, #84]
    {Kind::Count, 0x71C7C4, 0x71C62C, 0xE2800001},                // add r0, r0, #1
    // The time since the weapon's last shot, and until the next one of a cannon on Hades (Chapter
    // 25, CHID_BOSS_HADEC): started again at 0, so a shorter update would shoot faster.
    {Kind::Gated, 0x4D4708, 0x4D4670, 0xEE300A80, kBefore | 0}, // vadd s0, s1, s0
    {Kind::Gated, 0x4D4780, 0x4D46E8, 0xEEB08A40, 16},          // vmov s16, s0
    {Kind::Gated, 0x4AD190, 0x4AD0F8, 0xED958A03, 16},          // vldr s16, [r5, #12]
    {Kind::Gated, 0x620CA4, 0x620B58, 0xEDD60A03, 1},           // vldr s1, [r6, #12]
    // What a beaten fighter drops in Together: the call that takes an update off its 4 seconds.
    {Kind::Skip, 0x6E1858, 0x6E170C, 0xE59D0024}, // ldr r0, [sp, #0x24]
    // The sounds' own update (their fades, delays and ends, counted in calls).
    {Kind::Entry, 0x1660A4, 0x16608C, 0xE92D47F0}, // push {r4-r10, lr}
    // The trail under the stylus: a spark each third count.
    {Kind::Count, 0x72C3BC, 0x72C224, 0xE2800001}, // add r0, r0, #1
    {Kind::Entry, 0x72B1B0, 0x72B018, 0xE92D41F0}, // push {r4-r8, lr}
    // Counters of whole updates.
    {Kind::Count, 0xA40B48, 0xA408C4, 0xE2811001}, // add r1, r1, #1   the events' clocks
    {Kind::Count, 0x6F7A18, 0x6F78CC, 0xE2800001}, // add r0, r0, #1   a scene's age
    {Kind::Count, 0x60E2B4, 0x60E168, 0xE2401001}, // sub r1, r0, #1   a figure's last 6 updates
    {Kind::Count, 0x41F470, 0x41F3D8,
     0xE2800001}, // add r0, r0, #1   off the ground for more than 6
    {Kind::Count, 0x703E0C, 0x703C74, 0xE2401001}, // sub r1, r0, #1   a boss's 3
    {Kind::Count, 0x3232BC, 0x323224,
     0xE2400001}, // sub r0, r0, #1   the title's every other update
    {Kind::Count, 0x2D7808, 0x2D7770, 0xE2411001}, // sub r1, r1, #1   menus: a wait
    {Kind::Count, 0x2327D4, 0x2327F4, 0xE2800001}, // add r0, r0, #1   menus: a fade's wait
};

constexpr uint32_t kAlways = 0xE0000000u;

constexpr uint32_t B(uint32_t from, uint32_t to, uint32_t condition = kAlways) {
    return condition | 0x0A000000u | (((to - from - 8u) >> 2) & 0x00FFFFFFu);
}

/// Writes instructions one after the other.
class Writer {
public:
    explicit Writer(uint32_t at) : at_{at} {}
    uint32_t At() const {
        return at_;
    }
    void Put(uint32_t word) {
        words.push_back({at_, word});
        at_ += 4;
    }
    void Go(uint32_t to, uint32_t condition = kAlways) {
        Put(B(at_, to, condition));
    }
    /// ldr rN / vldr sN / vstr sN / str rN of a data word, pc-relative.
    void Ldr(uint32_t r, uint32_t data, uint32_t condition = kAlways) {
        Put(condition | 0x051F0000u | r << 12 | Back(data));
    }
    void Str(uint32_t r, uint32_t data) {
        Put(kAlways | 0x050F0000u | r << 12 | Back(data));
    }
    void Vldr(uint32_t s, uint32_t data, uint32_t condition = kAlways) {
        Put(condition | 0x0D1F0A00u | Sd(s) | Back(data) / 4);
    }
    void Vstr(uint32_t s, uint32_t data) {
        Put(kAlways | 0x0D0F0A00u | Sd(s) | Back(data) / 4);
    }
    void Vmul(uint32_t d, uint32_t n, uint32_t m) {
        Put(kAlways | 0x0E200A00u | Sd(d) | Sn(n) | Sm(m));
    }
    void Vadd(uint32_t d, uint32_t n, uint32_t m) {
        Put(kAlways | 0x0E300A00u | Sd(d) | Sn(n) | Sm(m));
    }
    void Vsub(uint32_t d, uint32_t n, uint32_t m, uint32_t condition = kAlways) {
        Put(condition | 0x0E300A40u | Sd(d) | Sn(n) | Sm(m));
    }
    void VcmpeFlags(uint32_t d, uint32_t m) {
        Put(kAlways | 0x0EB40AC0u | Sd(d) | Sm(m));
        Put(0xEEF1FA10); // vmrs APSR_nzcv, fpscr
    }
    static constexpr uint32_t Sd(uint32_t s) {
        return (s >> 1) << 12 | (s & 1) << 22;
    }
    static constexpr uint32_t Sn(uint32_t s) {
        return (s >> 1) << 16 | (s & 1) << 7;
    }
    static constexpr uint32_t Sm(uint32_t s) {
        return s >> 1 | (s & 1) << 5;
    }
    std::vector<Word> words;

private:
    uint32_t Back(uint32_t data) const {
        return at_ + 8 - (kCave + 4 * data);
    }
    uint32_t at_;
};

constexpr uint32_t kLess = 0xB0000000u, kNotLess = 0xA0000000u, kEqual = 0;

/// `constants`: how many Kind::Constant places there were.
void PutStub(Writer& w, const Site& site, uint32_t at, uint32_t& constants) {
    const uint32_t back = at + 4;
    switch (site.kind) {
    case Kind::Step: // free here: r1 to r3, r12, s1 to s15, the flags (the function ends)
        w.Vldr(1, kShare);
        w.Vmul(0, 0, 1);
        w.Put(site.game);
        w.Vldr(2, kPhase);
        w.Vadd(2, 2, 1);
        w.Vldr(3, kNearOne);
        w.VcmpeFlags(2, 3);
        w.Vldr(3, kOne);
        w.Vsub(2, 2, 3, kNotLess);
        w.Vldr(4, kInverse);
        w.Vldr(4, kZero, kLess);
        w.Put(0xE3A01001); // mov r1, #1
        w.Put(0xB3A01000); // movlt r1, #0
        w.Vstr(2, kPhase);
        w.Vstr(4, kGate);
        w.Str(1, kTick);
        w.Ldr(1, kUpdates);
        w.Put(0xE2811001); // add r1, r1, #1
        w.Str(1, kUpdates);
        w.Ldr(1, kSixtieths);
        w.Ldr(2, kSeen);
        w.Str(1, kSeen);
        w.Put(0xE0411002); // sub r1, r1, r2
        w.Str(1, kElapsed);
        w.Go(back);
        return;
    case Kind::Seconds: // free: s2 and on (a call follows)
        w.Vldr(2, kShare);
        w.Put(site.game);
        w.Vmul(0, 0, 2);
        w.Go(back);
        return;
    case Kind::Count: {
        const uint32_t rn = site.game >> 16 & 15, rd = site.game >> 12 & 15;
        const uint32_t rt = rn != 2 && rd != 2 ? 2 : 3;
        w.Put(0xE52D0004u | rt << 12); // push {rt}
        w.Ldr(rt, kTick);
        w.Put((site.game & ~0x02000FFFu) | rt); // the same with the tick for #1
        w.Put(0xE49D0004u | rt << 12);          // pop {rt}
        w.Go(back);
        return;
    }
    case Kind::Constant: {
        const uint32_t s = (site.game >> 12 & 15) << 1 | (site.game >> 22 & 1);
        w.Vldr(s, kScaled + constants++);
        w.Go(back);
        return;
    }
    case Kind::Gated: {
        const uint32_t s = site.value & 0xFF, t = s != 2 ? 2 : 3;
        const uint32_t push = 0xED2D0A01u | Writer::Sd(t), pop = 0xECBD0A01u | Writer::Sd(t);
        if (!(site.value & kBefore)) {
            w.Put(site.game);
        }
        w.Put(push); // vpush {st}
        w.Vldr(t, kGate);
        w.Vmul(s, s, t);
        w.Put(pop);
        if (site.value & kBefore) {
            w.Put(site.game);
        }
        w.Go(back);
        return;
    }
    case Kind::Elapsed:
        w.Ldr(site.game >> 12 & 15, kElapsed);
        w.Go(back);
        return;
    case Kind::Entry: // free: r12 and the flags
    case Kind::Skip:  // likewise: a call follows
        if (site.kind == Kind::Skip) {
            w.Put(site.game);
        }
        w.Ldr(12, kTick);
        w.Put(0xE35C0000); // cmp r12, #0
        if (site.kind == Kind::Skip) {
            w.Go(back + 4, kEqual);
        } else {
            w.Put(0x012FFF1E); // bxeq lr
            w.Put(site.game);
        }
        w.Go(back);
        return;
    }
}

constexpr uint32_t Bits(float f) {
    return std::bit_cast<uint32_t>(f);
}

} // namespace

std::span<const Site> Sites() {
    return kSites;
}

Code MakeCode(bool usa) {
    Code code;
    uint32_t constants = 0;
    Writer w{kCave + 4 * kDataWords};
    for (const Site& site : kSites) {
        const uint32_t at = usa ? site.usa : site.eur;
        // A conditional instruction's branch has its condition: else the game goes on as before.
        code.branches.push_back({at, site.game, B(at, w.At(), site.game & 0xF0000000u)});
        PutStub(w, site, at, constants);
    }
    code.stubs = std::move(w.words);
    return code;
}

float Exact(float share) {
    float s = share;
    for (int i = 0; i < 4096; ++i, s = std::nextafter(s, 2.0f)) {
        const float whole = 1.0f / s;
        const auto back = [&](float at_60) { return at_60 * s * whole == at_60; };
        if (back(1.0f) && back(3.0f) && back(std::bit_cast<float>(kSixtieth))) {
            return s;
        }
    }
    return share;
}

std::vector<Word> DataFor(float share) {
    share = Exact(share);
    std::vector<Word> words;
    const auto put = [&](uint32_t data, uint32_t value) {
        words.push_back({kCave + 4 * data, value});
    };
    put(kShare, Bits(share));
    put(kInverse, Bits(1.0f / share));
    put(kZero, 0);
    put(kOne, Bits(1.0f));
    put(kNearOne, Bits(0.9999f));
    uint32_t constant = kScaled;
    for (const Site& site : kSites) {
        if (site.kind == Kind::Constant) {
            put(constant++, Bits(std::bit_cast<float>(site.value) * share));
        }
    }
    return words;
}

std::vector<Word> FirstData() {
    return {{kCave + 4 * kPhase, 0},   {kCave + 4 * kGate, Bits(1.0f)}, {kCave + 4 * kTick, 1},
            {kCave + 4 * kUpdates, 0}, {kCave + 4 * kSixtieths, 0},     {kCave + 4 * kSeen, 0},
            {kCave + 4 * kElapsed, 1}};
}

bool IntoCave(uint32_t address, uint32_t word) {
    if ((word & 0x0F000000u) != 0x0A000000u) {
        return false;
    }
    const uint32_t to = address + 8u + static_cast<uint32_t>(static_cast<int32_t>(word << 8) >> 6);
    return to >= kCave && to < kCaveEnd;
}

} // namespace UprisingVr::Refresh

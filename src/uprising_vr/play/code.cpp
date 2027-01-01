// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <initializer_list>
#include "frame_xr/input/kiu_hooks.h"
#include "uprising_vr/play/code.h"

namespace UprisingVr::Play {

namespace {

using GamePatch::B;
using GamePatch::Code;

// The words of each, from these on.
constexpr uint32_t kDistance = 0xC95C80, kPitch = 0xC95CA0, kNoFlick = 0xC95CC0,
                   kNoReversal = 0xC95CE0, kAnyDodge = 0xC95D00;

/// vldr s`reg`, [pc, ...]: the float at `from`, for an instruction at `at`.
constexpr uint32_t LoadFloat(uint32_t reg, uint32_t at, uint32_t from) {
    const uint32_t off = from - at - 8;
    const uint32_t up = static_cast<int32_t>(off) >= 0 ? 1u << 23 : 0u;
    const uint32_t words = (up ? off : 0u - off) >> 2;
    return 0xED1F0A00u | up | (reg & 1u) << 22 | (reg >> 1) << 12 | words;
}

void Put(Code& code, uint32_t at, std::initializer_list<uint32_t> words) {
    for (const uint32_t word : words) {
        code.stubs.push_back({at, word});
        at += 4;
    }
}

} // namespace

Code DistanceCode(bool usa) {
    // s16 the distance it wants, whichever way it came by it; s19 is about to be 1.0.
    const uint32_t site = usa ? 0x7EF3B0 : 0x7EF548;
    constexpr uint32_t one = kDistance + 4 * 4;
    Code code;
    Put(code, kDistance,
        {
            LoadFloat(19, kDistance, kDistanceTimes),
            0xEE288A29u,                       // vmul.f32 s16, s16, s19
            LoadFloat(19, kDistance + 8, one), // its own
            B(kDistance + 12, site + 4),       //
            0x3F800000u,                       // 1.0
        });
    code.branches = {{site, 0xEDDF9A3C, B(site, kDistance)}};
    return code;
}

Code PitchCode(bool usa) {
    // s18 how far down, s19 how far up (below 0), both in radians; s0 is about to be 80 degrees.
    const uint32_t site = usa ? 0x7464F8 : 0x746690;
    constexpr uint32_t most = kPitch + 5 * 4;
    Code code;
    Put(code, kPitch,
        {
            LoadFloat(0, kPitch, kMorePitch),
            0xEE399A00u,                     // vadd.f32 s18, s18, s0
            0xEE799AC0u,                     // vsub.f32 s19, s19, s0
            LoadFloat(0, kPitch + 12, most), // its own
            B(kPitch + 16, site + 4),        //
            0x3FB2B8C2u,                     // 80 degrees
        });
    code.branches = {{site, 0xED9F0A54, B(site, kPitch)}};
    return code;
}

// (Both keep away from the words the dodge button's hook looks at: kiu_hooks.h, Group::Dodge.)
Code NoFlickCode(bool usa) {
    // mov r8, #0x800: the stick flicked; r4 = the pad. r0 is written next.
    const uint32_t site = usa ? 0x60FAB8 : 0x60FC04;
    constexpr uint32_t pad = kNoFlick + 4 * 4;
    Code code;
    Put(code, kNoFlick,
        {
            0xE59F0000u | (pad - kNoFlick - 8u), // ldr r0, pad
            0xE1500004u,                         // cmp r0, r4
            0x13A08B02u,                         // movne r8, #0x800
            B(kNoFlick + 12, site + 4),          //
            FrameXr::Input::KiuHooks::kPad,
        });
    code.branches = {{site, 0xE3A08B02, B(site, kNoFlick)}};
    return code;
}

Code NoReversalCode(bool usa) {
    // ble: the stick hasn't turned by more than 120 degrees. Now it never has.
    const uint32_t site = usa ? 0x4E3C0C : 0x4E3CDC;
    Code code;
    Put(code, kNoReversal, {B(kNoReversal, site + 0x18)});
    code.branches = {{site, 0xDA000004, B(site, kNoReversal)}};
    return code;
}

Code AnyDodgeCode(bool usa) {
    // vldr s0, [r8, #0xc]: every flight state's message handler, once it may dodge (r4 = its block,
    // r5 = the controller, r8 = the pad) and has made the way the stick asks for (r5 + 0x48).
    // Free: r0 to r3, r12 and the flags. Asked for in each of the press's two updates: a dodge that
    // has begun doesn't read it, and a state that doesn't dodge may be over by the second.
    const uint32_t site = usa ? 0x4E3AE4 : 0x4E3BB4;
    constexpr uint32_t back = kAnyDodge + 29 * 4;
    Code code;
    Put(code, kAnyDodge,
        {
            0xE59F1070u,       // ldr r1, mailbox
            0xE5912064u,       // ldr r2, [r1, #0x64]; the app asks for
            0xE3120002u,       // tst r2, #2; a dodge in the air?
            0x0A000017u,       // beq out
            0xE5910008u,       // ldr r0, [r1, #8]; the player's actor
            0xE3500000u,       // cmp r0, #0
            0x0A000014u,       // beq out
            0xE595C030u,       // ldr r12, [r5, #0x30]; this controller's
            0xE15C0000u,       // cmp r12, r0
            0x1A000011u,       // bne out
            0xE5950080u,       // ldr r0, [r5, #0x80]; the game's own two: no dodge while above 0
            0xE3500000u,       // cmp r0, #0
            0xCA00000Eu,       // bgt out
            0xE5D80010u,       // ldrb r0, [r8, #0x10]; nor with this one of the pad's
            0xE3500000u,       // cmp r0, #0
            0x1A00000Bu,       // bne out
            0xE5950048u,       // ldr r0, [r5, #0x48]; the way the stick asks for
            0xE595C04Cu,       // ldr r12, [r5, #0x4c]
            0xE18CC000u,       // orr r12, r12, r0
            0xE1B0C08Cu,       // lsls r12, r12, #1; none: the way he last moved
            0x0591006Cu,       // ldreq r0, [r1, #0x6c]
            0x05850048u,       // streq r0, [r5, #0x48]
            0x0591C070u,       // ldreq r12, [r1, #0x70]
            0x0585C04Cu,       // streq r12, [r5, #0x4c]
            0xE3500000u,       // cmp r0, #0
            0xC3A00002u,       // movgt r0, #2; right
            0xD3A00001u,       // movle r0, #1; left
            0xE5C40018u,       // strb r0, [r4, #0x18]; what the reversal writes
            0xED980A03u,       // vldr s0, [r8, #0xc]; out: its own
            B(back, site + 4), //
            FrameXr::Input::KiuHooks::kMailbox, //
        });
    code.branches = {{site, 0xED980A03, B(site, kAnyDodge)}};
    return code;
}

} // namespace UprisingVr::Play

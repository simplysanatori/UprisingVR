// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/play/one_eye.h"

namespace UprisingVr::Play {

const RightEyes& RightEyesOf(bool usa) {
    static constexpr RightEyes eur{{
        {0x99F65C, 0x99F688},       // a battle's world
        {0x72803C, 0x728068},       // the menus' layers
        {0x60D894, 0x60D8C0},       // the HUD
        {0x725A00, 0x725A2C},       // what is over it
        {0xA35CEC, 0xA35D88},       // the texts
        {0x6F2D00, 0x6F2F68},       // a battle's own commands
        {0x98EB40, 0x98EBF0, true}, // what it draws into both eyes in turn
        {0x98FD98, 0x98FE54, true}, //
        {0x7EE7A8, 0x7EE93C},       // who talks
    }};
    static constexpr RightEyes us{{
        {0x99F4C4, 0x99F4F0},
        {0x727EA4, 0x727ED0},
        {0x60D748, 0x60D774},
        {0x725868, 0x725894},
        {0xA35A68, 0xA35B04},
        {0x6F2BB4, 0x6F2E1C},
        {0x98E9A8, 0x98EA58, true},
        {0x98FC00, 0x98FCBC, true},
        {0x7EE610, 0x7EE7A4},
    }};
    return usa ? us : eur;
}

GamePatch::Code OneEyeCode(bool usa) {
    // add r0, r0, r1, lsl #4: the first of the function (r0 the screen's state, r1 the eye: 2 the
    // right one). Free: r2, r3, r12 and the flags, for who calls it and for itself.
    const uint32_t site = usa ? 0x916588 : 0x916720;
    constexpr uint32_t at = 0xC95DA0;
    GamePatch::Code code;
    const auto put = [&code](uint32_t word) {
        code.stubs.push_back({at + static_cast<uint32_t>(code.stubs.size()) * 4, word});
    };
    for (const uint32_t word : {
             0xE3510002u, // cmp r1, #2
             0x1A00000Eu, // bne own
             0xE28F203Cu, // adr r2, list
             0xE4923008u, // next: ldr r3, [r2], #8
             0xE3530000u, // cmp r3, #0
             0x0A00000Au, // beq own
             0xE153000Eu, // cmp r3, lr
             0x1AFFFFFAu, // bne next
             0xE5123004u, // ldr r3, [r2, #-4]
             0xE3130001u, // tst r3, #1: of a loop?
             0x0A000004u, // beq go
             0xE3540001u, // cmp r4, #1: its second turn?
             0x1A000003u, // bne own
             0xE3A04002u, // mov r4, #2
             0xE3A05C01u, // mov r5, #0x100
             0xE3C33001u, // bic r3, r3, #1
             0xE12FFF13u, // go: bx r3
         }) {
        put(word);
    }
    constexpr uint32_t game = 0xE0800201;
    put(game); // own
    put(GamePatch::B(at + 18 * 4, site + 4));
    for (const RightEye& eye : RightEyesOf(usa)) { // list
        put(eye.from);
        put(eye.to | (eye.second ? 1u : 0u));
    }
    put(0);
    code.branches = {{site, game, GamePatch::B(site, at)}};
    return code;
}

} // namespace UprisingVr::Play

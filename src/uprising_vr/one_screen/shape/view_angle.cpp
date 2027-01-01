// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include "frame_xr/input/kiu_hooks.h"
#include "uprising_vr/one_screen/shape/view_angle.h"

namespace UprisingVr::Shape {

float AngleTimes(float field, float wide) {
    constexpr float kHalf = 0.39269908f; // half of 45 degrees
    const float higher = std::clamp(field, 0.8f, 1.5f) / std::clamp(wide, 0.8f, 1.0f);
    if (!std::isfinite(higher) || std::abs(higher - 1.0f) < 1e-3f) {
        return 1.0f;
    }
    return std::atan(std::tan(kHalf) * higher) / kHalf;
}

GamePatch::Code AngleCode(bool usa) {
    // The setter's second instruction: r0 the camera's node, s0 the angle asked for, s1 the one it
    // has. Its first is Angel's Aim's (Group::WideCamera). It keeps s0; r1, r12, s1 and the flags
    // are free.
    const uint32_t site = usa ? 0x45DFB8 : 0x45E050;
    constexpr uint32_t kCompare = 0xEEF40A40; // vcmp.f32 s1, s0
    constexpr uint32_t kNotEqual = 0x10000000u;
    constexpr uint32_t start = kAngleNumber + 4;
    constexpr uint32_t kPass = start + 14 * 4, kNode = start + 16 * 4, kNumber = kNode + 4;
    const auto ldr12 = [](uint32_t at, uint32_t from) { return 0xE59FC000u | (from - at - 8); };
    GamePatch::Code code;
    uint32_t at = start;
    for (const uint32_t word : {
             ldr12(start, kNode),                       // ldr r12, the scene's node
             0xE15C0000u,                               // cmp r12, r0
             GamePatch::B(start + 8, kPass, kNotEqual), //
             ldr12(start + 12, kNumber),                // ldr r12, the number's address
             0xEDDC0A00u,                               // vldr s1, [r12]
             0xEE600A20u,                               // vmul.f32 s1, s0, s1
             0xEE10CA90u,                               // vmov r12, s1
             0xE590103Cu,                               // ldr r1, [r0, #0x3C]
             0xE151000Cu,                               // cmp r1, r12
             0x012FFF1Eu,                               // bxeq lr
             0xE580C03Cu,                               // str r12, [r0, #0x3C]
             0xE590106Cu,                               // ldr r1, [r0, #0x6C]
             0xE3C1105Cu,                               // bic r1, r1, #0x5C
             GamePatch::B(start + 13 * 4, usa ? 0x45DFD0 : 0x45E068), // its own str r1 and bx lr
             kCompare,
             GamePatch::B(start + 15 * 4, site + 4),
             FrameXr::Input::KiuHooks::kSceneNode,
             kAngleNumber,
         }) {
        code.stubs.push_back({at, word});
        at += 4;
    }
    code.branches = {{site, kCompare, GamePatch::B(site, start)}};
    return code;
}

} // namespace UprisingVr::Shape

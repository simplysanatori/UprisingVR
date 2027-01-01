// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/one_screen/hud/shown_parts.h"

namespace UprisingVr::Hud {

GamePatch::Code WithoutCode(Own part, bool usa) {
    // Each passes the part by with no other work: "tst r0, #its flag" asks for no flag at all, the
    // score's "blo" (fewer than two digits' groups) is always taken.
    constexpr uint32_t kNothing = 0xE3100000; // tst r0, #0
    const auto site = [&](uint32_t eur, uint32_t usa_at, uint32_t game, uint32_t ours) {
        return GamePatch::Code{.stubs = {}, .branches = {{usa ? usa_at : eur, game, ours}}};
    };
    switch (part) {
    case Own::HealthBar: // the top pass's parts, [r5 + 0x1BC]
        return site(0x60D738, 0x60D5EC, 0xE3100001, kNothing);
    case Own::Score: // in the part with the hint
        return site(0x9F3204, 0x9F2F80, 0x3A000002, 0xEA000002);
    case Own::ViewHint:
        return site(0x9F3218, 0x9F2F94, 0xE3100004, kNothing);
    case Own::Autosave: // the console's marks, [r6 + 0x274]
        return site(0x724D7C, 0x724BE4, 0xE3100001, kNothing);
    case Own::WiFi:
        return site(0x724E10, 0x724C78, 0xE3100002, kNothing);
    case Own::Battery:
        return site(0x724F68, 0x724DD0, 0xE3100004, kNothing);
    case Own::SpecialAttack:
    case Own::Match:
        break;
    }
    return {};
}

} // namespace UprisingVr::Hud

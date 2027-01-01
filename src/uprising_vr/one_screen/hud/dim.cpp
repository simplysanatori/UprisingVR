// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <bit>
#include <cmath>
#include "uprising_vr/one_screen/hud/dim.h"

namespace UprisingVr::Hud {

namespace {

namespace One = VideoCore::KiuOneScreen;

constexpr uint32_t kFirst = GamePatch::kDimWords + 9 * 4; ///< left, top, right, bottom
constexpr uint32_t kSecond = GamePatch::kDimMore;         ///< the same, then how many
constexpr uint32_t kCount = kSecond + 4 * 4;
constexpr uint32_t kNotLooked = 0xFFFFFFFF;
static_assert(kFirst + 4 * 4 == GamePatch::kWordsEnd);

constexpr float kSpeed = 1.0f / 0.3f; ///< a second
constexpr float kLeast = 0.2f;
constexpr float kEmptyTop = 0.25f; ///< of a portrait's picture, over the head

} // namespace

GamePatch::Code BoxesCode(bool usa) {
    // Before the loop over its own pieces: r5 how many, the boxes from sp + 0x18. r0 to r3, r12
    // and lr are free, r6 is what the instruction there loads.
    const uint32_t site = usa ? 0xA3250C : 0xA32790;
    constexpr uint32_t kGame = 0xE5946138; // ldr r6, [r4, #0x138]
    constexpr uint32_t start = GamePatch::kDimWords;
    static_assert(kFirst == start + 2 * 4 + 8 + 0x14 && kFirst - kSecond == 0x2A4);
    GamePatch::Code code;
    uint32_t at = start;
    for (const uint32_t word : {
             0xE28DE018u, // add lr, sp, #0x18
             0xE8BE000Fu, // ldmia lr!, {r0-r3}
             0xE28FC014u, // add r12, pc, #0x14 (kFirst)
             0xE88C000Fu, // stmia r12, {r0-r3}
             0xE89E000Fu, // ldmia lr, {r0-r3}
             0xE24CCFA9u, // sub r12, r12, #0x2A4 (kSecond)
             0xE88C002Fu, // stmia r12, {r0-r3, r5}
             kGame,       //
             GamePatch::B(start + 32, site + 4),
         }) {
        code.stubs.push_back({at, word});
        at += 4;
    }
    code.branches = {{site, kGame, GamePatch::B(site, start)}};
    return code;
}

std::optional<Fighters> TakeFighters(GamePatch::Words& words) {
    const uint32_t count = words.Read(kCount);
    if (count > 2) {
        return std::nullopt;
    }
    words.Write(kCount, kNotLooked, false);
    Fighters out;
    for (uint32_t i = 0; i < count; ++i) {
        std::array<float, 4> edge{};
        for (uint32_t k = 0; k < 4; ++k) {
            edge[k] = std::bit_cast<float>(words.Read((i == 0 ? kFirst : kSecond) + 4 * k));
        }
        if (std::all_of(edge.begin(), edge.end(), [](float v) { return std::isfinite(v); })) {
            out.push_back({edge[0], edge[1], edge[2], edge[3]});
        }
    }
    return out;
}

GamePatch::Code FadePlacesCode(bool usa) {
    // In the loop over its own two: r0 the piece (left, top, width, height from +0xC), r3 is
    // written next, s1 and s4 too. The score's left is 332, the health bar's 10.
    const uint32_t site = usa ? 0xA3252C : 0xA327B0, down = site + 0x1C;
    constexpr uint32_t kLeft = 0xED900A03,
                       kTop = 0xEDD00A04; // vldr s0, [r0, #0xc]; s1, [r0, #0x10]
    constexpr uint32_t start = GamePatch::kFadeWords + 4 * 4;
    GamePatch::Code code;
    uint32_t at = start;
    for (const uint32_t word : {
             0xE590300Cu, // ldr r3, [r0, #0xc]
             0xE3530443u, // cmp r3, #128.0
             0xBD5F0A08u, // vldrlt s1, the bar's across
             0xAD5F0A08u, // vldrge s1, the score's across
             kLeft,       //
             0xEE300A20u, // vadd.f32 s0, s0, s1
             GamePatch::B(start + 24, site + 4),
             0xE590300Cu, // ldr r3, [r0, #0xc]
             0xE3530443u, // cmp r3, #128.0
             0xBD1F2A0Du, // vldrlt s4, the bar's down
             0xAD1F2A0Du, // vldrge s4, the score's down
             kTop,        //
             0xEE700A82u, // vadd.f32 s1, s1, s4
             GamePatch::B(start + 52, down + 4),
         }) {
        code.stubs.push_back({at, word});
        at += 4;
    }
    code.branches = {{site, kLeft, GamePatch::B(site, start)},
                     {down, kTop, GamePatch::B(down, start + 28)}};
    return code;
}

void WriteFadePlaces(GamePatch::Words& words, const Move& bar, const Move& score) {
    // The game looks in the picture it squeezes into 400 x 240.
    const float to[] = {400.0f * bar.across, 400.0f * score.across, -One::kHigh * bar.up,
                        -One::kHigh * score.up};
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t at = GamePatch::kFadeWords + 4 * i, bits = std::bit_cast<uint32_t>(to[i]);
        if (words.Read(at) != bits) {
            words.Write(at, bits, false);
        }
    }
}

void Dim::Step(const Fighters& fighters, float wide, float seconds) {
    const float step = std::clamp(seconds, 0.0f, 0.1f) * kSpeed;
    for (Part& part : parts_) {
        const bool behind =
            !part.at.Empty() && std::any_of(fighters.begin(), fighters.end(), [&](const Box& f) {
                // The game has half his height for half his width, right at its own shape only.
                const float middle = 0.5f * (f.x0 + f.x1) * wide, half = 0.5f * f.Width();
                return part.at.x0 < middle + half && middle - half < part.at.x1 &&
                       part.at.y0 < f.y1 && f.y0 < part.at.y1;
            });
        part.level = part.at.Empty() ? 1.0f
                     : behind        ? std::max(part.level - step, 0.0f)
                                     : std::min(part.level + step, 1.0f);
    }
}

void Dim::Apply(Plan& plan) {
    for (std::size_t i = 0; i < plan.size(); ++i) {
        One::Place& place = plan[i];
        Part& part = parts_[i];
        if (!(place.opacity > 0.0f) || place.to.Empty()) {
            part = {};
            continue;
        }
        part.at = place.to;
        if (i == static_cast<std::size_t>(One::Part::PortraitLeft) ||
            i == static_cast<std::size_t>(One::Part::PortraitRight)) {
            part.at.y0 += kEmptyTop * place.to.Height();
        }
        place.opacity *= kLeast + (1.0f - kLeast) * part.level;
    }
}

} // namespace UprisingVr::Hud

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <mutex>
#include "uprising_vr/menu/reticle.h"

namespace UprisingVr::Menu {

namespace {

constexpr int kSheet = 64;
constexpr int kRing = 20, kDiamond = 16; ///< the quarters' sides
constexpr int kRingX = 44, kRingY = 28, kDiamondX = 48, kDiamondY = 48;

struct Texel {
    int light = 0, alpha = 0; ///< 0 to 15
};
/// The picture's top row first; the bytes are in the 3DS' 8x8 blocks, bottom row first.
Texel At(std::span<const uint8_t> sheet, int x, int y) {
    y = kSheet - 1 - y;
    int in_block = 0;
    for (int bit = 0; bit < 3; bit++) {
        in_block |= (x >> bit & 1) << (bit * 2) | (y >> bit & 1) << (bit * 2 + 1);
    }
    const uint8_t v =
        sheet[static_cast<std::size_t>((y / 8 * (kSheet / 8) + x / 8) * 64 + in_block)];
    return {v >> 4, v & 15};
}

std::mutex g_mutex;
Reticle g_reticle;

} // namespace

Reticle ReticleFrom(std::span<const uint8_t> sheet) {
    if (sheet.size() != kSheetBytes) {
        return nullptr;
    }
    // It is the sheet when the ring is there, white and solid across its quarter, with nothing in
    // the corner outside it, and the diamond's middle is white and solid.
    int white = 0;
    for (int i = 0; i < kRing; i++) {
        const Texel t = At(sheet, kRingX + i, kRingY + i);
        white += t.light == 15 && t.alpha >= 14 ? 1 : 0;
    }
    const Texel corner = At(sheet, kRingX, kRingY), middle = At(sheet, 63, 63);
    if (white < 1 || white > 6 || corner.alpha > 2 || middle.light != 15 || middle.alpha < 14) {
        return nullptr;
    }
    auto out = std::make_shared<FrameXr::Menu::AutosavePicture>();
    const int size = kRing * 2;
    out->w = out->h = size;
    out->rgba.assign(static_cast<std::size_t>(size * size * 4), 0);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            // Each quarter mirrored both ways, its last texel in the middle.
            const int from_x = x < kRing ? kRing - 1 - x : x - kRing;
            const int from_y = y < kRing ? kRing - 1 - y : y - kRing;
            const Texel ring = At(sheet, kRingX + kRing - 1 - from_x, kRingY + kRing - 1 - from_y);
            const Texel diamond = from_x < kDiamond && from_y < kDiamond
                                      ? At(sheet, kDiamondX + kDiamond - 1 - from_x,
                                           kDiamondY + kDiamond - 1 - from_y)
                                      : Texel{};
            // The diamond over the ring.
            const float over = static_cast<float>(diamond.alpha) / 15.0f;
            const float under = static_cast<float>(ring.alpha) / 15.0f * (1.0f - over);
            const float alpha = over + under;
            const float light = alpha <= 0.0f ? 0.0f
                                              : (static_cast<float>(diamond.light) * over +
                                                 static_cast<float>(ring.light) * under) /
                                                    (15.0f * alpha);
            uint8_t* p = &out->rgba[static_cast<std::size_t>((y * size + x) * 4)];
            p[0] = static_cast<uint8_t>(255.0f * light + 0.5f);
            p[1] = p[2] = static_cast<uint8_t>(24.0f * light + 0.5f);
            p[3] = static_cast<uint8_t>(255.0f * alpha + 0.5f);
        }
    }
    return out;
}

Reticle GameReticle() {
    std::scoped_lock lock{g_mutex};
    return g_reticle;
}

namespace Detail {
void Keep(Reticle reticle) {
    std::scoped_lock lock{g_mutex};
    g_reticle = std::move(reticle);
}
} // namespace Detail

} // namespace UprisingVr::Menu

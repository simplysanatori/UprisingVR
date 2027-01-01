// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Textures of the game's that the app paints on as they are loaded: the buttons in its pictures.
// They go the way of a texture pack's, at the scale the painter asks for. Off (no painter, always
// in Azahar VR): one look at a pointer for each texture that is loaded.

#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace VideoCore::Painted {

struct Texture {
    uint32_t addr = 0; ///< physical
    uint32_t width = 0, height = 0;
    uint32_t format = 0; ///< VideoCore::PixelFormat
};

/// RGBA8, straight alpha, rows from the top.
struct Picture {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
};

/// Rows are uploaded from the bottom.
inline void TurnRows(Picture& p) {
    const std::size_t row = p.width * std::size_t{4};
    for (uint32_t y = 0; y < p.height / 2; y++) {
        const auto a = p.rgba.begin() + y * row;
        std::swap_ranges(a, a + row, p.rgba.begin() + (p.height - 1 - y) * row);
    }
}

/// Called on the emulation thread, but for what says otherwise.
struct Painter {
    /// Quick: it's asked for every texture that is loaded.
    bool (*wants)(const Texture& texture) = nullptr;
    /// `game`: the game's own pixels. False: none of what it paints is in it, and that stays so.
    bool (*knows)(const Texture& texture, const Picture& game) = nullptr;
    /// `picture` is the game's, or a texture pack's for it, a whole number of times as large: made
    /// as large as `paint` needs it. It's kept, so that painting again costs only the painting. Any
    /// thread: with `later` it runs on a worker.
    void (*ready)(const Texture& texture, Picture& picture) = nullptr;
    /// On a copy of that one. False: nothing to paint.
    bool (*paint)(const Texture& texture, const Picture& game, Picture& picture) = nullptr;
    /// `paint` as it would paint now, for a worker: what it needs is copied into it, so it touches
    /// nothing of the painter's. A pack's file is read and painted on there, and until that's done
    /// the texture shows what it does without a painter. None: `paint` alone, on this thread.
    std::function<bool(Picture& picture)> (*later)(const Texture& texture,
                                                   const Picture& game) = nullptr;
};
inline std::atomic<const Painter*> g_painter{nullptr};
/// Another number: what is painted now is painted again.
inline std::atomic<uint32_t> g_again{0};

} // namespace VideoCore::Painted

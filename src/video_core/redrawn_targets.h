// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

/// AzaharVR: which pictures the game draws again every frame.
///
/// A draw left out while its shader is built (Async Shader Compilation) is there a moment later in
/// a picture that is drawn again, and stays missing in one that is drawn once and kept. Few
/// vertices alone don't tell the two apart: with this on, a small draw waits only for a picture
/// that isn't drawn every frame. The screens' own pictures are, whatever came before: right after a
/// change of scene, when most shaders are new, no count of frames tells it yet.
namespace VideoCore::Redrawn {

/// Set by a program that wants it. Off: every small draw waits.
inline std::atomic<bool> g_on{false};

class Targets {
public:
    /// A draw into the picture at `address` (0: none).
    void Note(uint32_t address) {
        if (address == 0) {
            return;
        }
        Entry* oldest = &entries[0];
        for (Entry& e : entries) {
            if (e.address == address) {
                e.frames |= 1;
                return;
            }
            if (e.address == 0 || (oldest->address != 0 && e.frames < oldest->frames)) {
                oldest = &e;
            }
        }
        *oldest = {address, 1};
    }

    /// A display transfer read from `address` and made a picture of width x height: a screen's.
    void Sent(uint32_t address, uint32_t width, uint32_t height) {
        if (address == 0 || width != 240 || (height != 400 && height != 320)) {
            return;
        }
        for (const uint32_t s : screens) {
            if (s == address) {
                return;
            }
        }
        screens[next_screen++ % screens.size()] = address;
    }

    /// A draw into the picture of `bytes` at `address` may be left out: it's drawn again next
    /// frame. What goes to a screen can start inside it (400 lines of a picture of 512).
    [[nodiscard]] bool DrawnAgain(uint32_t address, uint32_t bytes) const {
        if (address == 0) {
            return false;
        }
        for (const uint32_t s : screens) {
            if (s >= address && s - address < bytes) {
                return true;
            }
        }
        return EveryFrame(address);
    }

    /// Drawn into in each of the last kFrames frames, this one not counted.
    [[nodiscard]] bool EveryFrame(uint32_t address) const {
        for (const Entry& e : entries) {
            if (address != 0 && e.address == address) {
                return (e.frames >> 1 & kMask) == kMask;
            }
        }
        return false;
    }

    /// The frame is over.
    void Tick() {
        for (Entry& e : entries) {
            e.frames = (e.frames << 1) & (kMask << 1 | 1);
            if (e.frames == 0) {
                e.address = 0;
            }
        }
    }

private:
    static constexpr uint32_t kFrames = 3;
    static constexpr uint32_t kMask = (1u << kFrames) - 1;
    struct Entry {
        uint32_t address = 0;
        uint32_t frames = 0; ///< bit 0: this frame, bit 1: the one before, ...
    };
    std::array<Entry, 24> entries{};
    std::array<uint32_t, 4> screens{}; ///< both screens', two buffers or two eyes each
    std::size_t next_screen = 0;
};

} // namespace VideoCore::Redrawn

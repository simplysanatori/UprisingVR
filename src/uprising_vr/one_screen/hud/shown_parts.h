// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The parts of the battle's HUD a player can switch off one by one, on Big Screen and in the
// window. The game's own on the top screen by its own tests for them (one instruction each, seen
// in both builds with each in turn); the powers and the special attack by this app's plan, which
// also has the powers' place.
// Pure (tests/hud.cpp); the memory is ways/app.cpp's.

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <utility>
#include "uprising_vr/game_patch.h"

namespace UprisingVr::Hud {

enum class Own : uint8_t {
    HealthBar,
    Score,
    ViewHint, ///< "X: Change View", on land after the view was changed
    Autosave,
    WiFi,
    Battery, ///< the last of the game's
    SpecialAttack,
    Match ///< Together's: the clock and the players
};
inline constexpr std::size_t kOwn = 8, kGameOwn = 6;

inline std::array<std::atomic<bool>, kOwn> g_hidden{}; ///< the way's that is now
inline bool Hidden(Own part) {
    return g_hidden[static_cast<std::size_t>(part)].load(std::memory_order_relaxed);
}
/// Whether the game is to leave it out. With both screens nothing is: the switches' rows aren't
/// there then (menu/general_rows.cpp), so there'd be no way to get a part back.
inline bool LeftOut(Own part, bool both_screens) {
    return !both_screens && Hidden(part);
}
inline void Hide(Own part, bool hidden) {
    g_hidden[static_cast<std::size_t>(part)].store(hidden, std::memory_order_relaxed);
}

/// The characters' size, percent. At 100 they are as large as there is room for.
inline constexpr uint32_t kPortraitLeast = 50, kPortraitMost = 100;
inline std::atomic<uint32_t> g_portrait_size{100};

/// Power Menu: Angel's Aim's places without the hand's (vr_kiu_power_menu, which stays that way's).
/// The special attack goes there in the air; Off, it is under the health bar.
enum class PowerMenu : uint32_t { Off, HealthBar, Middle, Score, Count };
inline std::atomic<uint32_t> g_power_menu{static_cast<uint32_t>(PowerMenu::HealthBar)};
/// From there, percent of the picture: to the right, up.
inline constexpr int32_t kPowerMost = 100;
inline std::atomic<int32_t> g_power_across{0}, g_power_height{0};
inline constexpr uint32_t kPowerSolidLeast = 20;
inline std::atomic<uint32_t> g_power_opacity{100}; ///< percent, of HUD Opacity's

/// Active Powers needs the health bar drawn once in each battle (kiu_effects.h), and once more
/// after a save state: the renderer starts anew with it.
class BarAsked {
public:
    /// True: what was seen of the bar no longer counts.
    bool Update(bool away, uint32_t loads) {
        return std::exchange(loads_, loads) != loads || away;
    }

private:
    uint32_t loads_ = 0;
};

/// The change that leaves out one of the game's own (up to Battery).
GamePatch::Code WithoutCode(Own part, bool usa);

} // namespace UprisingVr::Hud

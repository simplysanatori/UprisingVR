// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The app's own cheats for Kid Icarus: Uprising, the European game and USA Rev 1. Values only, no
// code of the game: at each VBlank of a chapter the numbers that are on are written again, and the
// ones the game wouldn't put right by itself (what a hit costs, what an attack does) go back when
// a cheat is switched off, the chapter ends or somebody else is in the battle, also in a save state
// made with it on: ours can be told from the game's.
//
// The addresses were found in the running game (notes/CHEATS.md). Data and bss are at the same
// places in both games, only the vtables aren't.

#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "frame_xr/kiu_ui.h"

namespace UprisingVr::Cheats {

enum class Cheat : uint8_t { Health, Attacks, Stamina, Special, Powers, Hearts };
inline constexpr std::size_t kCheatCount = 6;

// The words the player sees (drafts, to be approved).
struct Text {
    const char* key; ///< in cheats.ini
    const char* name;
    const char* tooltip;
};
inline constexpr std::array<Text, kCheatCount> kTexts{{
    {"health", "Infinite Health", "Your health stays full, and so does your vehicle's."},
    {"attacks", "Stronger Attacks", "Your attacks do four times the damage."},
    {"stamina", "Endless Stamina", "You never get tired from running."},
    {"special", "Endless Special Attacks", "Your special attack is always ready in air battles."},
    {"powers", "Endless Powers", "Your powers never run out."},
    {"hearts", "999,999 Hearts", "You keep these hearts when you save, even with the cheat off."},
}};
inline constexpr const char* kUnavailable = "Doesn't work with this version of the game.";
inline constexpr const char* kWrong =
    "Writes to the wrong place on land, use Infinite Health instead.";

/// A downloaded cheat's code that writes health where only an air battle has it ([E4F100] + 1150):
/// on land another object's pointer is there.
bool WrongOnLand(std::string_view code);

/// Which are on.
using Switches = std::array<bool, kCheatCount>;
inline bool On(const Switches& s, Cheat c) {
    return s[static_cast<std::size_t>(c)];
}

/// cheats.ini: a game's (title) switches, the ones that are on.
using Store = std::map<uint64_t, Switches>;
std::string Write(const Store& store);
Store Read(std::string_view text);

/// The game's memory.
class Memory {
public:
    virtual ~Memory() = default;
    /// False: nothing there.
    virtual bool Read32(uint32_t addr, uint32_t& value) const = 0;
    virtual void Write32(uint32_t addr, uint32_t value) = 0;
};

/// What differs between the two games.
struct Build {
    uint32_t owner_vtable;   ///< the player's part the aim points at
    uint32_t status_vtable;  ///< a fighter's health and what hits it
    uint32_t fighter_vtable; ///< a fighter
    FrameXr::Kiu::Ui::MenuClasses menus;
};
inline constexpr Build kBuildEur{0xCEAC40, 0xCFBDCC, 0xCFC844, FrameXr::Kiu::Ui::kMenuEur};
inline constexpr Build kBuildUsaRev1{0xCEABA0, 0xCFBD2C, 0xCFC7A4, FrameXr::Kiu::Ui::kMenuUsaRev1};

// ---- the places ----

inline constexpr uint32_t kBattle = 0xE3F728;            ///< the battle's object, always there
inline constexpr uint32_t kBattleMode = kBattle + 0x12C; ///< s8: 4 a chapter, -1 no battle
inline constexpr uint8_t kChapter = 4;
inline constexpr uint32_t kSpecial = kBattle + 0x1238; ///< float, 0 to 2
inline constexpr float kSpecialFull = 2.0f;
inline constexpr uint32_t kPowers = kBattle + 0x1258; ///< 12 x {id, uses, 0, most uses}
inline constexpr uint32_t kPowerBytes = 16;
inline constexpr uint32_t kPowerCount = 12;
inline constexpr uint32_t kNoPower = 0xFFFF;
inline constexpr uint32_t kPlayers = kBattle + 0xB3F8; ///< 6, the first the player; 0: nobody
inline constexpr uint32_t kPlayerBytes = 0xB98;
inline constexpr uint32_t kPlayerCount = 6;
inline constexpr uint32_t kAttacks = kPlayers + 0x2D8; ///< what each kind of attack is times
inline constexpr std::size_t kAttackCount = 12;        ///< 8 shots, 3 melee, another
inline constexpr uint32_t kCharacters = 0xD636B4;      ///< pointer; first s16: who the player is
inline constexpr uint32_t kPlaces = 0xE4F0E0;          ///< whoever fights; the first the player
inline constexpr uint32_t kPlaceBytes = 0x3C;
inline constexpr std::size_t kPlaceCount = 24;
inline constexpr uint32_t kPlaceHandle = 0x8;   ///< who it is, his kind in its top bits
inline constexpr uint32_t kPlaceTaken = 0xC;    ///< high half 1: somebody is in it
inline constexpr uint32_t kPlaceFighter = 0x20; ///< pointer
inline constexpr uint32_t kVehicle = 5;         ///< a handle's kind
inline constexpr uint32_t kRidden = 0xE5E03C;   ///< the handle of the vehicle he's in, 0: none
inline constexpr uint32_t kPage =
    0xEE3098 + 0x140;                   ///< pointer: the battle's page on the top screen
inline constexpr uint32_t kBar = 0x134; ///< in it: the health bar
inline constexpr uint32_t kHearts = 0xEE9820;
inline constexpr uint32_t kHeartsFull = 999999;
/// The game's main menu (its hub is Ui::kMenuHub). It only opens with a file picked, and the hub
/// after it: the file's hearts are there by then. The files, How to Play and a new file's name come
/// before that.
inline constexpr int kMainMenu = 4;
inline constexpr uint32_t kAimRoot = 0xE14504;     ///< [[root] + 8] - 0x10: the aim
inline constexpr uint32_t kAimOwner = 0x8C - 0x10; ///< from [root] + 8's
inline constexpr uint32_t kFighterSelf = 0x4;      ///< its own address
inline constexpr uint32_t kFighterActor = 0x1C;    ///< its body
inline constexpr uint32_t kOwnerLand = 0x2C;       ///< 0 in the air
inline constexpr uint32_t kOwnerStamina = 0x53C;   ///< on land: 1.0, 0, now, most, 1.0
inline constexpr uint32_t kActorStatus = 0x208;
inline constexpr uint32_t kStatusHealth = 0x178; ///< now, most
inline constexpr uint32_t kStatusHurt = 0x1C4;   ///< a hit is times this (1.0)

/// The health bar. The game only tells it about a hit or a heal; what the picture has
/// moves there by itself (kMoves).
namespace Bar {
inline constexpr uint32_t kFlags = 0x4;
inline constexpr uint32_t kGrows = 0x8, kGrew = 0x10, kBlinks = 0x40, kSmall = 0x102000;
inline constexpr uint32_t kBlink = 0x34;   ///< two times, two steps
inline constexpr uint32_t kSparkle = 0x44; ///< 3 counters of the growing end
inline constexpr uint32_t kHealth = 0x6C;  ///< now, most
inline constexpr uint32_t kMoves = 0x10C;  ///< two of them, 0x18 apart: how, to, from, speed
inline constexpr float kWide = 90.0f, kNarrow = 57.0f; ///< full, in pixels
} // namespace Bar

/// Who the player can be in a chapter, by the game's numbers. (700 is a player in Together.)
inline constexpr std::array<uint16_t, 14> kPlayable{
    1,   // Pit
    2,   // Dark Pit
    800, // Magnus
    801, // the dog
    802, // the girl
    804, // the Lightning Chariot
    805, // Pit falling, in the last chapter
    806, // Pit caught
    807, // the ring
    808, // the Three Sacred Treasures
    809, // the same, another of the game's
    810, // Pit charging
    811, // the last shot
    812, // the Great Sacred Treasure
};

/// What a hit is times with Infinite Health on: nothing is left of any, and no number of the
/// game's is so small.
inline constexpr float kNoHurt = 1.0e-20f;

/// An attack's number four times as strong, marked as ours in its last bits, and back.
uint32_t Stronger(uint32_t bits);
bool IsStronger(uint32_t bits);
uint32_t Weaker(uint32_t bits);

/// One game's run, on the emulation thread.
class Runner {
public:
    /// A VBlank. `online`: a multiplayer room is open, nothing is on.
    void Step(Memory& memory, const Build& build, const Switches& on, bool online);

private:
    void Health(Memory& memory, const Build& build, bool on, bool chapter);
    void Health(Memory& memory, uint32_t status, float& hurt, bool on);
    /// The player's bar in the picture, once his health is full.
    void HealthBar(Memory& memory, uint32_t status);
    void Attacks(Memory& memory, bool on);
    void PutBack(Memory& memory, const Build& build);

    std::array<float, kPlaceCount> hurt_ = [] { ///< the game's own, before ours
        std::array<float, kPlaceCount> one;
        one.fill(1.0f);
        return one;
    }();
    std::array<uint32_t, kAttackCount> attacks_{}, stronger_{};
};

} // namespace UprisingVr::Cheats

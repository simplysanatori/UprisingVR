// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "uprising_vr/cheats/own_cheats.h"

using namespace UprisingVr::Cheats;
using Catch::Approx;

namespace {

constexpr uint32_t kCharactersAt = 0xEB7858, kRootAt = 0x14100000, kAimAt = 0x14101000;
constexpr uint32_t kOwnerAt = 0x141EC3D8, kActorAt = 0x141EB808, kStatusAt = 0x141ECE70;

/// A chapter's memory; what isn't in it isn't mapped.
struct Game final : Memory {
    std::map<uint32_t, uint32_t> words;
    int writes = 0;

    bool Read32(uint32_t addr, uint32_t& value) const override {
        const auto it = words.find(addr);
        if (it == words.end()) {
            return false;
        }
        value = it->second;
        return true;
    }
    void Write32(uint32_t addr, uint32_t value) override {
        REQUIRE(words.contains(addr));
        words[addr] = value;
        ++writes;
    }
    void SetF(uint32_t addr, float v) {
        words[addr] = std::bit_cast<uint32_t>(v);
    }
    float F(uint32_t addr) const {
        return std::bit_cast<float>(words.at(addr));
    }

    explicit Game(const Build& build = kBuildEur, bool land = true) {
        words[kBattleMode] = 0x00FFFF04;
        for (uint32_t i = 0; i < kPlayerCount; i++) {
            words[kPlayers + i * kPlayerBytes] = i == 0 ? 0x10000000 : 0;
        }
        words[kCharacters] = kCharactersAt;
        words[kCharactersAt] = 0x00000001;
        for (uint32_t i = 0; i < kAttackCount; i++) {
            SetF(kAttacks + 4 * i, i < 8 ? 1.267f : i < 10 ? 1.12f : 1.0f);
        }
        SetF(kSpecial, 0.377f);
        for (uint32_t i = 0; i < kPowerCount; i++) {
            words[kPowers + 16 * i] = i < 2 ? 31 + i : kNoPower;
            words[kPowers + 16 * i + 4] = i == 0 ? 1 : 0;
            words[kPowers + 16 * i + 8] = 0;
            words[kPowers + 16 * i + 12] = i < 2 ? 3 : 0;
        }
        words[kHearts] = 2372;
        words[kAimRoot] = kRootAt;
        words[kRootAt + 8] = kAimAt + 0x10;
        words[kAimAt + 0x8C] = kOwnerAt;
        words[kOwnerAt] = build.owner_vtable;
        words[kOwnerAt + kOwnerLand] = land ? 0x141EE128 : 0;
        if (land) {
            SetF(kOwnerAt + kOwnerStamina, 3.0f);
            SetF(kOwnerAt + kOwnerStamina + 4, 8.5f);
            SetF(kOwnerAt + kOwnerStamina + 8, 1.0f);
        } else { // pointers there
            words[kOwnerAt + kOwnerStamina] = 0x141EF7F0;
            words[kOwnerAt + kOwnerStamina + 4] = 0x141EF920;
            words[kOwnerAt + kOwnerStamina + 8] = 0x141EFA58;
        }
        words[kRidden] = 0;
        Place(build, 0, 0x10000000, kActorAt, kStatusAt, 40.0f, 70.0f);
    }
    /// Somebody in one of the fighters' places.
    void Place(const Build& build, uint32_t place, uint32_t handle, uint32_t actor, uint32_t status,
               float now, float most) {
        const uint32_t at = kPlaces + place * kPlaceBytes, fighter = 0x14300000 + place * 0x1000;
        words[at + kPlaceHandle] = handle;
        words[at + kPlaceTaken] = 0x00010000 + place;
        words[at + kPlaceFighter] = fighter;
        words[fighter] = build.fighter_vtable;
        words[fighter + kFighterSelf] = fighter;
        words[fighter + kFighterActor] = actor;
        words[actor + kActorStatus] = status;
        words[status] = build.status_vtable;
        SetF(status + kStatusHealth, now);
        SetF(status + kStatusHealth + 4, most);
        SetF(status + kStatusHurt, 1.0f);
    }
};

Switches Only(Cheat c) {
    Switches s{};
    s[static_cast<std::size_t>(c)] = true;
    return s;
}
constexpr Switches kAll{true, true, true, true, true, true};
constexpr Switches kNone{};

} // namespace

TEST_CASE("Own cheats: nothing on, nothing written", "[cheats]") {
    Game game;
    Runner runner;
    runner.Step(game, kBuildEur, kNone, false);
    CHECK(game.writes == 0);
}

TEST_CASE("Own cheats: health stays full, and a hit counts again after", "[cheats]") {
    for (const Build& build : {kBuildEur, kBuildUsaRev1}) {
        Game game{build};
        Runner runner;
        runner.Step(game, build, Only(Cheat::Health), false);
        CHECK(game.F(kStatusAt + kStatusHealth) == 70.0f);
        CHECK(game.F(kStatusAt + kStatusHurt) * 1.0e6f < 1.0e-10f);
        runner.Step(game, build, kNone, false);
        CHECK(game.F(kStatusAt + kStatusHurt) == 1.0f);
        CHECK(game.F(kStatusAt + kStatusHealth) == 70.0f);
    }
    // The game's own number comes back.
    Game game;
    game.SetF(kStatusAt + kStatusHurt, 0.5f);
    Runner runner;
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    runner.Step(game, kBuildEur, kNone, false);
    CHECK(game.F(kStatusAt + kStatusHurt) == 0.5f);
    // At 0 he is falling: left alone.
    game.SetF(kStatusAt + kStatusHealth, 0.0f);
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    CHECK(game.F(kStatusAt + kStatusHealth) == 0.0f);
}

TEST_CASE("Own cheats: whoever the player is, also without an aim", "[cheats]") {
    for (const Build& build : {kBuildEur, kBuildUsaRev1}) {
        for (const uint16_t who : kPlayable) {
            Game game{build};
            game.words[kCharactersAt] = who;
            if (who == 804) { // the Lightning Chariot
                game.words[kAimRoot] = 0;
            }
            Runner runner;
            runner.Step(game, build, kAll, false);
            CHECK(game.F(kStatusAt + kStatusHealth) == 70.0f);
            CHECK(game.F(kAttacks) > 5.0f);
            CHECK(game.F(kOwnerAt + kOwnerStamina) == (who == 804 ? 3.0f : 8.5f));
            runner.Step(game, build, kNone, false);
            CHECK(game.F(kStatusAt + kStatusHurt) == 1.0f);
            CHECK(game.F(kAttacks) == 1.267f);
        }
    }
    // The next one in the same place, as in chapter 18
    Game game;
    Runner runner;
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    game.Place(kBuildEur, 0, 0x10000000, 0x14400000, 0x14401000, 5.0f, 100.0f);
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    CHECK(game.F(0x14401000 + kStatusHealth) == 100.0f);
    // Nobody in it
    game.SetF(0x14401000 + kStatusHealth, 5.0f);
    game.words[kPlaces + kPlaceTaken] = 0xFFFFFE00;
    runner.Step(game, kBuildEur, Only(Cheat::Health), false);
    CHECK(game.F(0x14401000 + kStatusHealth) == 5.0f);
}

TEST_CASE("Own cheats: the health of the vehicle he's in", "[cheats]") {
    constexpr uint32_t kTank = 0x51F50000, kOther = 0x51F60000, kEnemy = 0x20140000;
    constexpr uint32_t kTankAt = 0x14500000, kOtherAt = 0x14600000, kEnemyAt = 0x14700000;
    Game game;
    game.Place(kBuildEur, 3, kTank, 0x14510000, kTankAt, 71.0f, 85.0f);
    game.Place(kBuildEur, 7, kOther, 0x14610000, kOtherAt, 20.0f, 85.0f);
    game.Place(kBuildEur, 8, kEnemy, 0x14710000, kEnemyAt, 9.0f, 17.0f);
    const Switches health = Only(Cheat::Health);
    const auto own = [&](uint32_t at) { return game.F(at + kStatusHurt) == 1.0f; };
    Runner runner;
    runner.Step(game, kBuildEur, health, false); // on foot
    CHECK(own(kTankAt));
    CHECK(game.F(kTankAt + kStatusHealth) == 71.0f);
    game.words[kRidden] = kTank;
    runner.Step(game, kBuildEur, health, false);
    CHECK(game.F(kTankAt + kStatusHealth) == 85.0f);
    CHECK_FALSE(own(kTankAt));
    CHECK(own(kOtherAt));
    CHECK(own(kEnemyAt));
    CHECK(game.F(kEnemyAt + kStatusHealth) == 9.0f);
    game.words[kRidden] = kOther; // from one into the other
    runner.Step(game, kBuildEur, health, false);
    CHECK(own(kTankAt));
    CHECK(game.F(kOtherAt + kStatusHealth) == 85.0f);
    game.words[kRidden] = 0;
    runner.Step(game, kBuildEur, health, false);
    CHECK(own(kOtherAt));
    CHECK_FALSE(own(kStatusAt));
    // Broken: the game's business
    game.words[kRidden] = kTank;
    game.SetF(kTankAt + kStatusHealth, 0.0f);
    runner.Step(game, kBuildEur, health, false);
    CHECK(game.F(kTankAt + kStatusHealth) == 0.0f);
    // The chapter ends while he's in it
    REQUIRE_FALSE(own(kTankAt));
    game.words[kBattleMode] = 0x00FFFFFF;
    runner.Step(game, kBuildEur, health, false);
    CHECK(own(kTankAt));
    CHECK(own(kStatusAt));
}

TEST_CASE("Own cheats: the health bar in the picture follows", "[cheats]") {
    constexpr uint32_t kPageAt = 0x1414BC20, kBarAt = kPageAt + kBar, kTank = 0x51F50000;
    constexpr uint32_t kTankAt = 0x14500000, kMove = kBarAt + Bar::kMoves;
    const Switches health = Only(Cheat::Health);
    // Drawn at 20 of 70 with the health already full, or not yet.
    const auto game_with = [&](float now, float shown, uint32_t flags) {
        Game game;
        game.SetF(kStatusAt + kStatusHealth, now);
        game.words[kPage] = kPageAt;
        for (uint32_t at = 0; at < Bar::kMoves + 0x30; at += 4) {
            game.words[kBarAt + at] = 7;
        }
        game.words[kBarAt + Bar::kFlags] = flags;
        game.SetF(kBarAt + Bar::kHealth, shown);
        game.SetF(kBarAt + Bar::kHealth + 4, 70.0f);
        game.SetF(kMove + 4, 25.0f);
        game.SetF(kMove + 8, 26.0f);
        return game;
    };
    for (const float now : {20.0f, 70.0f}) {
        for (const uint32_t small : {0u, 0x2000u, 0x100000u}) {
            Game game = game_with(now, 20.0f, 0x38000 | Bar::kBlinks | small);
            Runner runner;
            runner.Step(game, kBuildEur, health, false);
            CHECK(game.F(kStatusAt + kStatusHealth) == 70.0f);
            CHECK(game.F(kBarAt + Bar::kHealth) == 70.0f);
            CHECK(game.words[kBarAt + Bar::kFlags] == (0x38000 | Bar::kGrows | small));
            CHECK(game.words[kBarAt + Bar::kSparkle] == 0);
            for (const uint32_t move : {kMove, kMove + 0x18}) {
                CHECK(game.words[move] == 2);
                CHECK(game.F(move + 4) == (small != 0 ? 57.0f : 90.0f));
                CHECK(game.F(move + 8) == 26.0f); // from where it is
                CHECK(game.F(move + 12) == 0.25f);
            }
            game.writes = 0; // once, the game moves it from here
            runner.Step(game, kBuildEur, health, false);
            CHECK(game.writes == 0);
        }
    }
    // Off, full already, somebody else's, none, or empty
    Game off = game_with(20.0f, 20.0f, 0x38040);
    Runner{}.Step(off, kBuildEur, kNone, false);
    CHECK(off.writes == 0);
    for (const auto& [shown, most, page] : {std::tuple{70.0f, 70.0f, true},
                                            {20.0f, 85.0f, true},
                                            {20.0f, 70.0f, false},
                                            {0.0f, 70.0f, true}}) {
        Game game = game_with(70.0f, shown, 0x38040);
        game.SetF(kBarAt + Bar::kHealth + 4, most);
        if (!page) {
            game.words[kPage] = 0;
        }
        Runner{}.Step(game, kBuildEur, health, false);
        CHECK(game.F(kBarAt + Bar::kHealth) == shown);
        CHECK(game.words[kBarAt + Bar::kFlags] == 0x38040);
    }
    // In a vehicle it's still his
    Game game = game_with(50.0f, 50.0f, 0x38000);
    game.Place(kBuildEur, 3, kTank, 0x14510000, kTankAt, 71.0f, 85.0f);
    game.words[kRidden] = kTank;
    Runner{}.Step(game, kBuildEur, health, false);
    CHECK(game.F(kBarAt + Bar::kHealth) == 70.0f);
}

TEST_CASE("Own cheats: a save state made with them on is put right with them off", "[cheats]") {
    Game game;
    Runner before;
    before.Step(game, kBuildEur, kAll, false);
    Runner after; // another start
    after.Step(game, kBuildEur, kNone, false);
    CHECK(game.F(kStatusAt + kStatusHurt) == 1.0f);
    for (uint32_t i = 0; i < kAttackCount; i++) {
        const float own = i < 8 ? 1.267f : i < 10 ? 1.12f : 1.0f;
        CHECK(game.F(kAttacks + 4 * i) == Approx(own).epsilon(0.001));
    }
    // And with them still on, it isn't four times again.
    Game other;
    Runner{}.Step(other, kBuildEur, kAll, false);
    const auto words = other.words;
    Runner{}.Step(other, kBuildEur, kAll, false);
    CHECK(other.words == words);
}

TEST_CASE("Own cheats: attacks four times as strong, the game's numbers back after", "[cheats]") {
    Game game;
    const auto before = game.words;
    Runner runner;
    for (int i = 0; i < 3; i++) {
        runner.Step(game, kBuildEur, Only(Cheat::Attacks), false);
    }
    CHECK(game.writes == static_cast<int>(kAttackCount));
    CHECK(game.F(kAttacks) == Approx(4 * 1.267f).epsilon(0.001));
    CHECK(game.F(kAttacks + 40) == Approx(4.0f).epsilon(0.001));
    // The next chapter's weapon.
    game.SetF(kAttacks, 2.74f);
    runner.Step(game, kBuildEur, Only(Cheat::Attacks), false);
    CHECK(game.F(kAttacks) == Approx(4 * 2.74f).epsilon(0.001));
    runner.Step(game, kBuildEur, kNone, false);
    CHECK(game.F(kAttacks) == 2.74f);
    game.words[kAttacks] = before.at(kAttacks);
    CHECK(game.words == before);
    // Not there yet.
    Game empty;
    empty.SetF(kAttacks, 0.0f);
    runner.Step(empty, kBuildEur, Only(Cheat::Attacks), false);
    CHECK(empty.writes == 0);
}

TEST_CASE("Own cheats: nothing of the attacks and hits stays past the chapter", "[cheats]") {
    const auto fresh = [](uint32_t i) { return i < 8 ? 1.267f : i < 10 ? 1.12f : 1.0f; };
    Switches both = Only(Cheat::Attacks);
    both[static_cast<std::size_t>(Cheat::Health)] = true;
    // Its end, somebody else in the battle, a room that opens
    for (int how = 0; how < 3; how++) {
        Game game;
        Runner runner;
        runner.Step(game, kBuildEur, both, false);
        REQUIRE(game.F(kAttacks) > 5.0f);
        if (how == 0) {
            game.words[kBattleMode] = 0x00FFFFFF;
        } else if (how == 1) {
            game.words[kPlayers + kPlayerBytes] = 0x10000001;
        }
        runner.Step(game, kBuildEur, both, how == 2);
        for (uint32_t i = 0; i < kAttackCount; i++) {
            CHECK(game.F(kAttacks + 4 * i) == fresh(i));
        }
        CHECK(game.F(kStatusAt + kStatusHurt) == 1.0f);
        const int writes = game.writes;
        runner.Step(game, kBuildEur, both, how == 2);
        CHECK(game.writes == writes);
        // The next chapter, alone: once four times
        game = Game{};
        runner.Step(game, kBuildEur, both, false);
        CHECK(game.F(kAttacks) == Approx(4 * 1.267f).epsilon(0.001));
    }
    // The game has cleared a few already: the others still go back, and 0 stays 0
    Game game;
    Runner runner;
    runner.Step(game, kBuildEur, both, false);
    game.words[kBattleMode] = 0x00FFFFFF;
    game.SetF(kAttacks, 0.0f);
    game.SetF(kAttacks + 4, 3.5f);
    runner.Step(game, kBuildEur, both, false);
    CHECK(game.F(kAttacks) == 0.0f);
    CHECK(game.F(kAttacks + 4) == 3.5f);
    CHECK(game.F(kAttacks + 8) == 1.267f);
    // Something else is where the hits' number was
    game.words[kStatusAt + kStatusHurt] = 5;
    const int writes = game.writes;
    runner.Step(game, kBuildEur, both, false);
    CHECK(game.writes == writes);
}

TEST_CASE("Own cheats: stamina on land, the special attack in the air", "[cheats]") {
    for (const bool land : {true, false}) {
        Game game{kBuildEur, land};
        Runner runner;
        runner.Step(game, kBuildEur, Only(Cheat::Stamina), false);
        CHECK(game.writes == (land ? 1 : 0));
        if (land) {
            CHECK(game.F(kOwnerAt + kOwnerStamina) == 8.5f);
        }
        runner.Step(game, kBuildEur, Only(Cheat::Special), false);
        CHECK(game.F(kSpecial) == (land ? 0.377f : 2.0f));
    }
    for (const uint16_t who : kPlayable) {
        Game game{kBuildEur, false};
        game.words[kCharactersAt] = who;
        Runner{}.Step(game, kBuildEur, Only(Cheat::Special), false);
        CHECK(game.writes == (who == 1 || who == 2 || who == 808 ? 1 : 0));
    }
}

TEST_CASE("Own cheats: powers keep their uses, empty places stay empty", "[cheats]") {
    Game game;
    Runner runner;
    runner.Step(game, kBuildEur, Only(Cheat::Powers), false);
    CHECK(game.words[kPowers + 4] == 3);
    CHECK(game.words[kPowers + 20] == 3);
    CHECK(game.words[kPowers + 36] == 0);
    CHECK(game.writes == 2);
}

TEST_CASE("Own cheats: hearts, once there is a save", "[cheats]") {
    Game game;
    Runner runner;
    runner.Step(game, kBuildEur, Only(Cheat::Hearts), false);
    CHECK(game.words[kHearts] == kHeartsFull);
    game.words[kHearts] = 1234567; // more already
    runner.Step(game, kBuildEur, Only(Cheat::Hearts), false);
    CHECK(game.words[kHearts] == 1234567);
    // None: a chapter of How to Play may be on before a file is picked.
    game.words[kHearts] = 0;
    runner.Step(game, kBuildEur, Only(Cheat::Hearts), false);
    CHECK(game.words[kHearts] == 0);

    namespace Ui = FrameXr::Kiu::Ui;
    constexpr uint32_t kHolderAt = 0x14300000, kBodyAt = 0x14300100;
    for (const Build& build : {kBuildEur, kBuildUsaRev1}) {
        Game menu(build);
        menu.words[kBattleMode] = 0x00FFFFFF;
        const auto hearts = [&](int id, uint32_t had) {
            menu.words[Ui::kMenuHolder] = kHolderAt;
            menu.words[kHolderAt] = build.menus.holder;
            menu.words[kHolderAt + Ui::kMenuBody] = kBodyAt;
            menu.words[kBodyAt] = build.menus.body;
            menu.words[kBodyAt + Ui::kMenuId] = 0x01000000u | static_cast<uint32_t>(id);
            menu.words[kHearts] = had;
            runner.Step(menu, build, Only(Cheat::Hearts), false);
            return menu.words[kHearts];
        };
        for (const int before : {0, 2, 8, 45}) { // the title, the files, How to Play, a new name
            CHECK(hearts(before, 0) == 0);
        }
        CHECK(hearts(kMainMenu, 0) == kHeartsFull);
        CHECK(hearts(Ui::kMenuHub, 0) == kHeartsFull);
        CHECK(hearts(Ui::kMenuCauldron, 12) == kHeartsFull);
        CHECK(hearts(Ui::kMenuHub, 1234567) == 1234567);
        menu.words[Ui::kMenuHolder] = 0; // between two
        menu.words[kHearts] = 0;
        runner.Step(menu, build, Only(Cheat::Hearts), false);
        CHECK(menu.words[kHearts] == 0);
    }
}

TEST_CASE("Own cheats: only alone, in a chapter, with the known game", "[cheats]") {
    const auto untouched = [](Game game, const Build& build, bool online) {
        game.words[kHearts] = kHeartsFull;
        Runner{}.Step(game, build, kAll, online);
        return game.writes == 0;
    };
    CHECK_FALSE(untouched(Game{}, kBuildEur, false));
    CHECK(untouched(Game{}, kBuildEur, true)); // a room is open
    Game menu;
    menu.words[kBattleMode] = 0x00FFFFFF;
    CHECK(untouched(menu, kBuildEur, false));
    Game second;
    second.words[kPlayers + 3 * kPlayerBytes] = 0x10000003;
    CHECK(untouched(second, kBuildEur, false));
    Game kind;
    for (const uint32_t who : {0u, 5u, 700u, 803u, 0xFFFFu}) {
        kind.words[kCharactersAt] = who;
        CHECK(untouched(kind, kBuildEur, false));
    }
    CHECK(untouched(
        [] {
            Game g;
            g.words.clear();
            g.words[kHearts] = kHeartsFull;
            return g;
        }(),
        kBuildEur, false));
    // Another object where the player's should be: his health and stamina aren't written.
    Game wrong{kBuildUsaRev1};
    Runner{}.Step(wrong, kBuildEur, kAll, false);
    CHECK(wrong.F(kStatusAt + kStatusHealth) == 40.0f);
    CHECK(wrong.F(kOwnerAt + kOwnerStamina) == 3.0f);
    // A companion of the game's is no second player.
    Game companion;
    companion.words[kCharactersAt + 2 * 0x370] = 800;
    Runner{}.Step(companion, kBuildEur, kAll, false);
    CHECK(companion.F(kStatusAt + kStatusHealth) == 70.0f);
}

TEST_CASE("Downloaded cheats: the one that is wrong on land is known by its code", "[cheats]") {
    CHECK(WrongOnLand("60EE31D8 00000000\nB0EE31D8 00000000\n000001A0 42C80000\n"
                      "D2000000 00000000\n60E4F100 00000000\nB0E4F100 00000000\n"
                      "00001150 42C80000\nD2000000 00000000\n"));
    CHECK_FALSE(WrongOnLand("B0EE31D8 00000000\n00001150 42C80000\n"));
    CHECK_FALSE(WrongOnLand("B0E4F100 00000000\nD2000000 00000000\n00001150 42C80000\n"));
    CHECK_FALSE(WrongOnLand("00EE9820 000F423F\n"));
    CHECK_FALSE(WrongOnLand(""));
}

TEST_CASE("Own cheats: their file, for each game", "[cheats]") {
    Store store;
    store[0x0004000000030200] = Only(Cheat::Health);
    store[0x0004000000030100] = kAll;
    CHECK(Read(Write(store)) == store);
    CHECK(Read("health=1\n[zz]\nhealth=1\n[0004000000030200]\nhearts = 1\nother=1\npowers=0\r\n") ==
          Store{{0x0004000000030200, Only(Cheat::Hearts)}});
    CHECK(Read("").empty());
}

TEST_CASE("Own cheats: their names", "[cheats]") {
    std::set<std::string> names, keys;
    for (const Text& t : kTexts) {
        names.insert(t.name);
        keys.insert(t.key);
        CHECK(std::string{t.tooltip}.size() <= 80);
    }
    CHECK(names.size() == kCheatCount);
    CHECK(keys.size() == kCheatCount);
}

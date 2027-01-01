// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "core/state_mods.h"

using namespace Core;

TEST_CASE("A save state without this run's mods is noticed by its code", "[core][state_mods]") {
    constexpr u64 kGame = 0x0004000000030200;
    std::vector<u8> own(4096);
    for (std::size_t i = 0; i < own.size(); ++i) {
        own[i] = static_cast<u8>(i * 7);
    }
    std::vector<u8> modded = own;
    for (std::size_t i = 100; i < 1100; ++i) {
        modded[i] ^= 0x55;
    }
    modded.resize(5000, 1); // code of the mod's own after the game's

    const auto spots = StateMods::SpotsOf(own, modded);
    REQUIRE(spots.size() >= 32);
    REQUIRE(spots.size() <= 64);
    REQUIRE(spots.front().at == 100);
    REQUIRE(spots.back().at > 1000); // over the whole change
    REQUIRE(StateMods::SpotsOf(own, own).empty());
    REQUIRE(StateMods::SpotsOf({}, own).empty()); // no mods folder: nothing read
    REQUIRE(StateMods::Without(own, spots));
    REQUIRE_FALSE(StateMods::Without(modded, spots));
    REQUIRE_FALSE(StateMods::Without(own, {}));

    StateMods::NewRun(kGame, spots);
    REQUIRE_FALSE(StateMods::LeftOut());
    StateMods::LoadStarts();
    StateMods::CodeLoaded(kGame, modded); // made with the same mods
    REQUIRE_FALSE(StateMods::LeftOut());
    StateMods::CodeLoaded(kGame + 1, own); // another program's code
    REQUIRE_FALSE(StateMods::LeftOut());
    StateMods::CodeLoaded(kGame, own);
    REQUIRE(StateMods::LeftOut());
    StateMods::LoadStarts(); // the next state
    REQUIRE_FALSE(StateMods::LeftOut());
    StateMods::FilesWithoutMods();
    REQUIRE(StateMods::LeftOut());
    StateMods::NewRun(kGame, {}); // a restart
    REQUIRE_FALSE(StateMods::LeftOut());
    StateMods::CodeLoaded(kGame, own); // a run without mods
    REQUIRE_FALSE(StateMods::LeftOut());
}

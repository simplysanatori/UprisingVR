// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <set>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "common/guest_refresh.h"
#include "uprising_vr/refresh/game_code.h"
#include "uprising_vr/refresh/pace.h"
#include "uprising_vr/refresh/patch.h"

using namespace UprisingVr::Refresh;
using Catch::Approx;

namespace {

constexpr uint64_t kConsole = 4481136, kClock = 268111856;

/// VBlanks that end a 60th in `seconds` at `hz`.
int Ends(Common::GuestRefresh::Sixtieths& counted, double hz, double seconds) {
    const auto ticks = static_cast<uint64_t>(std::lround(kClock / hz));
    int ends = 0;
    for (int i = 0; i < static_cast<int>(hz * seconds); ++i) {
        counted.Plan(ticks);
        ends += counted.Arrive(kConsole);
    }
    return ends;
}

/// A PC: how long a picture takes it.
struct Machine {
    Pace pace;
    double ms = 0.0;
    int turns = 0;
    /// `work` ms a picture, on a display with 120.
    void Run(double work, double seconds, Pace::VBlank v = {}) {
        for (double t = 0.0; t < seconds * 1000.0;) {
            const bool fast = pace.IsFast();
            v.emulated_ms = fast ? 1000.0 / 120.0 : 1000.0 / 59.83;
            v.work_ms = work;
            t += v.emulated_ms;
            turns += pace.Next(v, 1000.0 / 120.0) != fast;
        }
    }
};

/// A game just started: its own code, a place of it changed by a code mod.
struct Game final : Words {
    std::map<uint32_t, uint32_t> words;
    int code_writes = 0;
    explicit Game(bool usa, uint32_t mod = 0) {
        for (const Branch& b : MakeCode(usa).branches) {
            words[b.address] = b.address == mod ? kMod : b.game;
        }
    }
    uint32_t Read(uint32_t address) const override {
        const auto it = words.find(address);
        return it != words.end() ? it->second : 0;
    }
    void Write(uint32_t address, uint32_t value, bool code) override {
        words[address] = value;
        code_writes += code;
    }
    static constexpr uint32_t kMod = 0xE320F000; ///< nop
};

} // namespace

TEST_CASE("Uprising VR refresh: 60ths are counted at any rate", "[uprising_vr][refresh]") {
    for (const double hz : {59.83, 75.0, 90.0, 119.88, 120.0, 143.98, 144.0}) {
        INFO(hz);
        Common::GuestRefresh::Sixtieths counted;
        CHECK(std::abs(Ends(counted, hz, 100.0) - 100.0 * kClock / kConsole) <= 2.0);
    }
    // Twice the console's: every other one, also after an odd number of ticks.
    Common::GuestRefresh::Sixtieths counted;
    int ends = 0;
    for (int i = 0; i < 100; ++i) {
        counted.Plan(kConsole / 2);
        const bool end = counted.Arrive(kConsole);
        CHECK(end == (i % 2 == 1));
        ends += end;
    }
    // Back at the console's rate every one is, whatever was left over.
    counted.Plan(kConsole / 2);
    counted.Arrive(kConsole);
    for (int i = 0; i < 10; ++i) {
        counted.Plan(kConsole);
        CHECK(counted.Arrive(kConsole));
    }
    CHECK(Common::GuestRefresh::Sixtieth()); // where nobody counts
}

TEST_CASE("Uprising VR refresh: which rate for which display", "[uprising_vr][refresh]") {
    for (const double same : {0.0, 30.0, 59.94, 60.0, 60.02}) {
        CHECK(RateFor(same) == 0.0);
    }
    CHECK(RateFor(std::nan("")) == 0.0);
    for (const double own : {75.0, 90.0, 119.88, 120.0, 143.98, 144.0}) {
        CHECK(RateFor(own) == own);
    }
    CHECK(RateFor(240.0) == 120.0);
    CHECK(RateFor(239.76) == Approx(119.88));
    CHECK(RateFor(360.0) == 120.0);
    CHECK(RateFor(165.0) == 144.0);
    CHECK(RateFor(180.0) == 144.0);
}

TEST_CASE("Uprising VR refresh: back to 60 before the game gets slower", "[uprising_vr][refresh]") {
    Machine pc;
    pc.Run(3.0, 60.0);
    CHECK((pc.pace.IsFast() && pc.turns == 0));

    // One long picture is nothing, nor is a PC that is just quick enough.
    pc.Run(40.0, 0.009);
    pc.Run(3.0, 1.0);
    pc.Run(8.3, 60.0);
    CHECK(pc.turns == 0);

    // Too slow by a tenth: at 60 before the limiter's 25 ms are owed.
    double owed = 0.0;
    while (pc.pace.IsFast()) {
        pc.pace.Next({.emulated_ms = 1000.0 / 120.0, .work_ms = 9.2}, 1000.0 / 120.0);
        owed += 9.2 - 1000.0 / 120.0;
    }
    CHECK(owed < 25.0);

    // It stays at 60 while there is no room for more, and doesn't go back and forth.
    pc.turns = 0;
    pc.Run(10.5, 600.0);
    CHECK(pc.turns == 0);
    pc.Run(3.0, 7.0);
    CHECK(!pc.pace.IsFast());
    pc.Run(3.0, 3.0);
    CHECK(pc.pace.IsFast());
}

TEST_CASE("Uprising VR refresh: a scene that is too much at the fast rate only",
          "[uprising_vr][refresh]") {
    // At 60 it looks as if there was room, at 120 there isn't: each time it waits longer.
    Machine pc;
    int falls = 0;
    for (double t = 0.0; t < 1200.0; t += 0.1) {
        const bool fast = pc.pace.IsFast();
        pc.Run(fast ? 9.5 : 5.0, 0.1);
        falls += fast && !pc.pace.IsFast();
    }
    CHECK(falls <= 10); // 8 s, 16, 32 ... 300
}

TEST_CASE("Uprising VR refresh: a PC that goes slower with less to do", "[uprising_vr][refresh]") {
    // 5 ms at 120, 8 at 60: one bad moment doesn't keep it at 60 for good.
    Machine pc;
    pc.Run(5.0, 10.0);
    pc.Run(20.0, 1.0);
    CHECK(!pc.pace.IsFast());
    pc.Run(8.0, 30.0);
    CHECK(!pc.pace.IsFast());
    pc.Run(8.0, 40.0);
    CHECK(pc.pace.IsFast());
    // One where that was no room falls back at once, and tries less and less often.
    int falls = 0;
    for (double t = 0.0; t < 3600.0; t += 0.1) {
        const bool fast = pc.pace.IsFast();
        pc.Run(fast ? 9.5 : 9.0, 0.1);
        falls += fast && !pc.pace.IsFast();
    }
    CHECK(falls <= 6);
}

TEST_CASE("Uprising VR refresh: loading and new shaders aren't a slow PC",
          "[uprising_vr][refresh]") {
    Machine pc;
    pc.Run(40.0, 5.0, {.building = true});
    pc.Run(3.0, 2.0);
    pc.Run(40.0, 5.0, {.updates = 0});
    pc.Run(40.0, 0.5); // the first pictures after it
    CHECK((pc.pace.IsFast() && pc.turns == 0));
    pc.Run(3.0, 2.0);
    pc.Run(40.0, 1.0);
    CHECK(pc.turns != 0);

    // A state's load: the game's time jumps, and the first pictures are long.
    Machine loaded;
    loaded.pace.Rest();
    loaded.pace.Next({.emulated_ms = 90000.0, .work_ms = 20.0}, 1000.0 / 120.0);
    loaded.Run(20.0, 1.0);
    CHECK(loaded.pace.IsFast());
}

TEST_CASE("Uprising VR refresh: the game's own processor can't", "[uprising_vr][refresh]") {
    // Its updates take more than a VBlank: at 60 they don't.
    Pace pace;
    for (int i = 0; i < 60; ++i) {
        pace.Next({.emulated_ms = 8.33, .work_ms = 3.0, .updates = i % 2}, 8.33);
    }
    CHECK(!pace.IsFast());
    // Two at once every other VBlank: it isn't slow.
    Pace pairs;
    for (int i = 0; i < 6000; ++i) {
        pairs.Next({.emulated_ms = 8.33, .work_ms = 3.0, .updates = i % 2 * 2}, 8.33);
    }
    CHECK(pairs.IsFast());
    // At 60 it works for 9 ms of each 16.7: no room at 120, whatever the PC has.
    for (int i = 0; i < 36000; ++i) {
        pace.Next({.emulated_ms = 16.71, .work_ms = 3.0, .guest_ms = 9.0}, 8.33);
    }
    CHECK(!pace.IsFast());
    // One late update in two seconds is nothing.
    Pace fine;
    for (int i = 0; i < 24000; ++i) {
        fine.Next({.emulated_ms = 8.33, .work_ms = 3.0, .updates = i % 240 != 0}, 8.33);
    }
    CHECK(fine.IsFast());
}

TEST_CASE("Uprising VR refresh: the game's code", "[uprising_vr][refresh]") {
    const Code eur = MakeCode(false), usa = MakeCode(true);
    for (const Code& code : {eur, usa}) {
        CHECK(code.stubs.front().address == kCave + 4 * kDataWords);
        CHECK(code.stubs.back().address + 4 <= kCaveEnd);
        std::set<uint32_t> starts;
        for (const Branch& b : code.branches) {
            INFO(std::hex << b.address);
            CHECK((b.address != 0 && b.address % 4 == 0));
            CHECK(!IntoCave(b.address, b.game));
            CHECK(IntoCave(b.address, b.ours));
            CHECK((b.ours & 0xF0000000u) == (b.game & 0xF0000000u));
            const uint32_t to =
                b.address + 8 + static_cast<uint32_t>(static_cast<int32_t>(b.ours << 8) >> 6);
            CHECK(to >= code.stubs.front().address);
            CHECK(starts.insert(to).second);
        }
        CHECK(code.branches.size() == Sites().size());
        // Each stub goes back to where it came from: a branch out of the cave right behind.
        for (const Branch& b : code.branches) {
            CHECK(std::ranges::any_of(code.stubs, [&](const Word& w) {
                const uint32_t to =
                    w.address + 8 + static_cast<uint32_t>(static_cast<int32_t>(w.value << 8) >> 6);
                return (w.value & 0xFF000000u) == 0xEA000000u && to == b.address + 4;
            }));
        }
    }
    CHECK(eur.stubs.size() == usa.stubs.size());
}

TEST_CASE("Uprising VR refresh: an update's words", "[uprising_vr][refresh]") {
    const auto at = [](const std::vector<Word>& words, uint32_t data) {
        for (const Word& w : words) {
            if (w.address == kCave + 4 * data) {
                return std::bit_cast<float>(w.value);
            }
        }
        FAIL("not there");
        return 0.0f;
    };
    const auto words = DataFor(0.5f);
    CHECK(at(words, kShare) == 0.5f);
    CHECK(at(words, kInverse) == 2.0f);
    CHECK(at(words, kScaled) == Approx(1.0f / 120.0f));
    CHECK(at(words, kScaledEnd - 1) == Approx(1.0f / 60.0f)); // the menus' drag has 1/30 at 60
    for (const double hz : {61.0, 75.0, 90.0, 119.88, 120.0, 143.98, 144.0}) {
        const auto share = static_cast<float>(kClock / hz / kConsole);
        const float s = Exact(share);
        CHECK(s == Approx(share).epsilon(1e-5));
        CHECK((s * (1.0f / s) == 1.0f && s * 3.0f * (1.0f / s) == 3.0f));
    }
    // At 60 every one is the game's own, for a thread that is still in a stub.
    CHECK(at(DataFor(1.0f), kScaled) == std::bit_cast<float>(0x3C888889u));
    CHECK(at(FirstData(), kGate) == 1.0f);
}

TEST_CASE("Uprising VR refresh: a code mod over one of the places", "[uprising_vr][refresh]") {
    constexpr uint32_t kFast = 2234266;
    for (const bool usa : {false, true}) {
        const Code code = MakeCode(usa);
        const auto fast = [&](const Game& game) {
            return std::ranges::all_of(
                code.branches, [&](const Branch& b) { return game.Read(b.address) == b.ours; });
        };
        for (const Branch& place : code.branches) {
            INFO(std::hex << place.address);
            Patch patch;
            Run run{.process = 10, .start = 1, .usa = usa};
            // A fast run, then the mod is on and Restart: the same process id, no state loaded.
            Game before{usa};
            REQUIRE(patch.Look(before, run));
            CHECK(patch.Set(before, kFast, kConsole));
            CHECK(fast(before));
            Game with{usa, place.address};
            const auto its_own = with.words;
            run.start = 2;
            CHECK_FALSE(patch.Look(with, run));
            CHECK(patch.Strange() == Word{place.address, Game::kMod});
            CHECK_FALSE(patch.Set(with, 0, kConsole));
            CHECK_FALSE(patch.Set(with, kFast, kConsole));
            CHECK(with.words == its_own);
            CHECK_FALSE(patch.Look(with, run)); // the VBlank after
            // Off, and Restart: fast again.
            Game after{usa};
            run.start = 3;
            REQUIRE(patch.Look(after, run));
            CHECK(patch.Set(after, kFast, kConsole));
            CHECK(fast(after));
            // Restart from a fast run: not known to be fast, the code has to be put there again.
            Game again{usa};
            run.start = 4;
            REQUIRE(patch.Look(again, run));
            CHECK(patch.Set(again, kFast, kConsole));
            CHECK(fast(again));
        }
        // A state with the game's own code, in the same run
        Patch patch;
        Game game{usa};
        Run run{.process = 10, .start = 1, .usa = usa};
        REQUIRE(patch.Look(game, run));
        patch.Set(game, kFast, kConsole);
        game = Game{usa};
        ++run.loads;
        REQUIRE(patch.Look(game, run));
        CHECK(patch.Set(game, 0, kConsole) == false);
        CHECK(game.code_writes == 0);
        patch.Set(game, kFast, kConsole);
        CHECK(fast(game));
        const int writes = game.code_writes;
        REQUIRE(patch.Look(game, run));
        CHECK_FALSE(patch.Set(game, kFast, kConsole));
        CHECK(game.code_writes == writes);
    }
}

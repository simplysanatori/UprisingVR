// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The refresh's words on the emulator's own processor: each changed place run for a few seconds of
// updates at several rates, and what it did counted.

#include <bit>
#include <cmath>
#include <map>
#include <memory>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "common/guest_refresh.h"
#include "common/memory_ref.h"
#include "core/arm/dyncom/arm_dyncom.h"
#include "core/core.h"
#include "core/core_timing.h"
#include "core/memory.h"
#include "uprising_vr/refresh/game_code.h"

using namespace UprisingVr::Refresh;
using Catch::Approx;

namespace {

constexpr uint32_t kFirst = 0x100000, kSize = 0xE00000;
/// Where the test's own calls go back to, its stack, and things for the game's code to work on.
constexpr uint32_t kReturn = 0xE00000, kStack = 0xE10000, kThing = 0xE20000, kUpdate = 0xE21000;
constexpr uint32_t kBxLr = 0xE12FFF1E, kHere = 0xEAFFFFFE, kAddR7 = 0xE2877001;
constexpr double kRates[] = {60.0, 75.0, 90.0, 119.88, 120.0, 143.98, 144.0};
constexpr float kSixtieth = std::bit_cast<float>(0x3C888889u);

/// The game's updates at `hz`, with the refresh's words in.
class Game {
public:
    Game(bool usa_, double hz) : usa{usa_}, share{Exact(static_cast<float>(60.0 / hz))} {
        memory.MapMemoryRegion(*table, kFirst, kSize,
                               MemoryRef{std::make_shared<BufferMem>(kSize)});
        memory.SetCurrentPageTable(table);
        const Code code = MakeCode(usa);
        for (const Word& w : code.stubs) {
            Set(w.address, w.value);
        }
        for (const Branch& b : code.branches) {
            Set(b.address, b.ours);
        }
        for (const auto& words : {FirstData(), DataFor(share)}) {
            for (const Word& w : words) {
                Set(w.address, w.value);
            }
        }
        // STEP's store is the last but one of its function.
        Set(At(Sites()[0]) + 4, kBxLr);
        Set(kReturn, kHere);
        for (uint32_t i = 4; i < 13; ++i) {
            cpu.SetReg(static_cast<int>(i), 0x11110000 + i);
        }
        cpu.SetReg(13, kStack);
    }
    uint32_t At(const Site& site) const {
        return usa ? site.usa : site.eur;
    }
    void Set(uint32_t address, uint32_t value) {
        memory.Write32(address, value);
    }
    void SetF(uint32_t address, float value) {
        Set(address, std::bit_cast<uint32_t>(value));
    }
    uint32_t Get(uint32_t address) {
        return memory.Read32(address);
    }
    float GetF(uint32_t address) {
        return std::bit_cast<float>(Get(address));
    }
    /// From `pc` until it returns, or comes by `end`.
    void Run(uint32_t pc, uint32_t end = kReturn) {
        cpu.SetReg(14, kReturn);
        cpu.SetPC(pc);
        for (int i = 0; i < 200; ++i) {
            cpu.Step();
            if (cpu.GetPC() == end || cpu.GetPC() == kReturn) {
                return;
            }
        }
        FAIL("the code didn't come back");
    }
    /// The app's part: a VBlank, and the 60th if it ends one.
    bool VBlank() {
        sixtieths.Plan(static_cast<uint64_t>(std::lround(kConsole * share)));
        const bool ends = sixtieths.Arrive(kConsole);
        if (ends) {
            const uint32_t at = kCave + 4 * kSixtieths;
            Set(at, Get(at) + 1);
        }
        return ends;
    }
    /// An update begins: the game stores its length (1: a 60th).
    void Update() {
        cpu.SetReg(0, kUpdate);
        cpu.SetVFPReg(0, std::bit_cast<uint32_t>(1.0f));
        Run(At(Sites()[0]));
        SetF(kUpdate + 0xC, GetF(kUpdate + 0x20) * kSixtieth); // its seconds
    }

    static constexpr uint64_t kConsole = 4481136;
    const bool usa;
    const float share;
    Common::GuestRefresh::Sixtieths sixtieths;
    Core::System system;
    Memory::MemorySystem memory{system};
    std::shared_ptr<Memory::PageTable> table = std::make_shared<Memory::PageTable>();
    Core::ARM_DynCom cpu{system, memory, USER32MODE, 0, nullptr};
};

const Site& SiteAt(uint32_t eur) {
    for (const Site& site : Sites()) {
        if (site.eur == eur) {
            return site;
        }
    }
    FAIL("no such place");
    return Sites()[0];
}

} // namespace

TEST_CASE("Uprising VR refresh code: whole updates count 60ths", "[uprising_vr][refresh]") {
    for (const bool usa : {false, true}) {
        for (const double hz : kRates) {
            for (const Site& site : Sites()) {
                if (site.kind == Kind::Step || site.kind == Kind::Seconds ||
                    site.kind == Kind::Constant || site.kind == Kind::Gated) {
                    continue;
                }
                INFO(std::hex << site.eur << (usa ? " usa " : " eur ") << hz);
                Game game{usa, hz};
                const uint32_t at = game.At(site);
                const int rd = static_cast<int>(site.game >> 12 & 15);
                const int rn = static_cast<int>(site.game >> 16 & 15);
                int64_t sum = 0;
                const int updates = static_cast<int>(std::lround(hz * 5.0));
                for (int i = 0; i < updates; ++i) {
                    game.VBlank();
                    game.Update();
                    game.Set(at + 4, site.kind == Kind::Skip ? kAddR7 : kBxLr);
                    game.Set(at + 8, kBxLr);
                    game.cpu.SetReg(7, 0);
                    for (int r = 0; r < 4; ++r) {
                        game.cpu.SetReg(r, 0x1000 + r);
                    }
                    const auto before = [&] {
                        std::map<int, uint32_t> all;
                        for (int r = 0; r < 14; ++r) {
                            all[r] = game.cpu.GetReg(r);
                        }
                        return all;
                    }();
                    int may_change = 12; // free where a call begins or follows
                    if (site.kind == Kind::Entry) {
                        game.Run(at, at + 4);
                        const bool in = game.cpu.GetPC() == at + 4;
                        sum += in;
                        // Its push, which nothing takes back here.
                        CHECK(game.cpu.GetReg(13) ==
                              kStack - (in ? 4 * std::popcount(site.game & 0xFFFF) : 0));
                        game.cpu.SetReg(13, kStack);
                    } else if (site.kind == Kind::Skip) {
                        game.Run(at);
                        sum += game.cpu.GetReg(7);
                        game.cpu.SetReg(7, 0);
                        game.cpu.SetReg(rd, before.at(rd));
                    } else {
                        may_change = -1;
                        game.Run(at);
                        sum += site.kind == Kind::Elapsed
                                   ? static_cast<int64_t>(game.cpu.GetReg(rd))
                                   : std::abs(
                                         static_cast<int32_t>(game.cpu.GetReg(rd) - before.at(rn)));
                        game.cpu.SetReg(rd, before.at(rd));
                    }
                    for (const auto& [r, value] : before) {
                        if (r != may_change) {
                            CHECK(game.cpu.GetReg(r) == value);
                        }
                    }
                }
                CHECK(std::abs(sum - 300) <= 1);
            }
        }
    }
}

TEST_CASE("Uprising VR refresh code: the play time through long pictures",
          "[uprising_vr][refresh]") {
    // A picture may last many VBlanks (a level loads), and then two updates come at once.
    constexpr int kVBlanks[] = {1, 1, 2, 0, 1, 40, 0, 1, 7, 3, 0, 1, 200};
    for (const uint32_t eur : {0x6F5194u, 0x6F47B0u}) {
        const Site& site = SiteAt(eur);
        for (const bool usa : {false, true}) {
            for (const double hz : kRates) {
                Game game{usa, hz};
                const uint32_t at = game.At(site);
                game.Set(at + 4, kBxLr);
                uint32_t sum = 0, passed = 0;
                for (int i = 0; i < 300; ++i) {
                    for (int v = 0; v < kVBlanks[i % std::size(kVBlanks)]; ++v) {
                        passed += game.VBlank();
                    }
                    game.Update();
                    game.Run(at);
                    sum += game.cpu.GetReg(static_cast<int>(site.game >> 12 & 15));
                    INFO((usa ? "USA " : "EUR ") << hz << " update " << i);
                    CHECK(sum == passed);
                }
            }
        }
    }
}

TEST_CASE("Uprising VR refresh code: Hades shoots as often as at 60", "[uprising_vr][refresh]") {
    const Site& site = SiteAt(0x620CA4);
    for (const bool usa : {false, true}) {
        for (const float wait : {0.25f, 0.5f, 1.0f, 1.3f}) {
            std::map<double, std::vector<double>> shots;
            for (const double hz : kRates) {
                Game game{usa, hz};
                const uint32_t at = game.At(site);
                // The game's own: the update's seconds off the time left, at the cannon's +0x104.
                game.Set(at + 4, 0xED940A41);  // vldr s0, [r4, #0x104]
                game.Set(at + 8, 0xEE300A60);  // vsub.f32 s0, s0, s1
                game.Set(at + 12, 0xED840A41); // vstr s0, [r4, #0x104]
                game.Set(at + 16, kBxLr);
                game.SetF(kThing + 0x104, wait);
                for (int i = 1; i <= std::lround(hz * 10.0); ++i) {
                    game.Update();
                    game.cpu.SetReg(4, kThing);
                    game.cpu.SetReg(6, kUpdate);
                    game.Run(at);
                    if (game.GetF(kThing + 0x104) < 0.0f) {
                        shots[hz].push_back(i / hz);
                        game.SetF(kThing + 0x104, wait);
                    }
                }
            }
            for (const double hz : kRates) {
                INFO(wait << " s at " << hz);
                REQUIRE(std::abs(static_cast<int>(shots[hz].size()) -
                                 static_cast<int>(shots[60.0].size())) <= 1);
                for (std::size_t i = 0; i < std::min(shots[hz].size(), shots[60.0].size()); ++i) {
                    CHECK(std::abs(shots[hz][i] - shots[60.0][i]) < 1.0 / 60.0 + 1e-3);
                }
            }
        }
    }
}

TEST_CASE("Uprising VR refresh code: a dropped item's 4 seconds", "[uprising_vr][refresh]") {
    const Site& site = SiteAt(0x6E1858);
    for (const bool usa : {false, true}) {
        const uint32_t timer = usa ? 0x7C5E24 : 0x7C5FBC;
        for (const double hz : kRates) {
            INFO(hz);
            Game game{usa, hz};
            const uint32_t at = game.At(site);
            // As it is in the game: the call, and the function with the hooks' 1/60 in it.
            game.Set(at + 4, usa ? 0xEB0391C3 : 0xEB0391D6);
            game.Set(at + 8, kHere);
            game.Set(timer, 0xED900A1D);      // vldr s0, [r0, #0x74]
            game.Set(timer + 4, 0xEDDF0A02);  // vldr s1, [pc, #8]
            game.Set(timer + 8, 0xEE300A60);  // vsub.f32 s0, s0, s1
            game.Set(timer + 12, 0xED800A1D); // vstr s0, [r0, #0x74]
            game.Set(timer + 16, kBxLr);
            game.SetF(timer + 20, kSixtieth);
            game.Set(kStack + 0x24, kThing);
            game.SetF(kThing + 0x74, 4.0f);
            int updates = 0;
            while (game.GetF(kThing + 0x74) > 0.0f && updates < 2000) {
                game.Update();
                game.Run(at, at + 8);
                ++updates;
            }
            CHECK(updates / hz == Approx(4.0).margin(1.0 / 60.0 + 1.0 / hz));
        }
    }
}

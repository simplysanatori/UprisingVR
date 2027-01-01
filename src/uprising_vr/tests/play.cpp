// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <array>
#include <bit>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "common/frame_way.h"
#include "common/settings.h"
#include "frame_xr/input/gamepads.h"
#include "frame_xr/input/kiu_dodge.h"
#include "frame_xr/input/kiu_hooks.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/one_screen/hud/dim.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/shape/view_angle.h"
#include "uprising_vr/one_screen/ways/way_values.h"
#include "uprising_vr/play/code.h"
#include "uprising_vr/play/dodge.h"
#include "uprising_vr/play/one_eye.h"
#include "uprising_vr/play/values.h"

using namespace UprisingVr;
using Catch::Approx;
using GamePatch::Code;

namespace {

using Make = Code (*)(bool);
constexpr Make kAll[]{&Play::DistanceCode,   &Play::PitchCode,    &Play::NoFlickCode,
                      &Play::NoReversalCode, &Play::AnyDodgeCode, &Play::OneEyeCode};

struct Game final : GamePatch::Words {
    std::map<uint32_t, uint32_t> words;
    uint32_t Read(uint32_t address) const override {
        const auto it = words.find(address);
        return it != words.end() ? it->second : 0;
    }
    void Write(uint32_t address, uint32_t value, bool) override {
        words[address] = value;
    }
    /// The s registers after the game's instruction at `site`, by what is in memory: only what
    /// the words of play/code.cpp use.
    std::map<uint32_t, float> Run(uint32_t site, std::map<uint32_t, float> s) const {
        uint32_t pc = site;
        for (int i = 0; i < 40; ++i) {
            const uint32_t w = Read(pc);
            const uint32_t d = (w >> 12 & 15) << 1 | (w >> 22 & 1);
            const uint32_t n = (w >> 16 & 15) << 1 | (w >> 7 & 1);
            const uint32_t m = (w & 15) << 1 | (w >> 5 & 1);
            const uint32_t next = pc + 4;
            if (w >> 24 == 0xEA) {
                pc += 8 + static_cast<uint32_t>(static_cast<int32_t>(w << 8) >> 6);
                if (pc == site + 4) {
                    return s;
                }
                continue;
            }
            if ((w & 0x0F3F0F00) == 0x0D1F0A00) {
                const uint32_t off = (w & 0xFF) * 4;
                s[d] = std::bit_cast<float>(Read((w >> 23 & 1) != 0 ? pc + 8 + off : pc + 8 - off));
            } else if ((w & 0x0FB00F50) == 0x0E200A00) {
                s[d] = s[n] * s[m];
            } else if ((w & 0x0FB00F50) == 0x0E300A00) {
                s[d] = s[n] + s[m];
            } else if ((w & 0x0FB00F50) == 0x0E300A40) {
                s[d] = s[n] - s[m];
            } else {
                FAIL("a word I don't know");
            }
            pc = next;
        }
        FAIL("no way back");
        return s;
    }
};

void Put(Game& game, const Code& code, bool ours) {
    for (const auto& w : code.stubs) {
        game.words[w.address] = w.value;
    }
    for (const auto& b : code.branches) {
        game.words[b.address] = ours ? b.ours : b.game;
    }
}

} // namespace

TEST_CASE("Uprising VR play: the words don't overlap anybody's", "[uprising_vr][play]") {
    for (const bool usa : {false, true}) {
        std::set<uint32_t> used{Play::kDistanceTimes, Play::kMorePitch}, sites;
        for (const Make make : kAll) {
            const Code code = make(usa);
            for (const auto& w : code.stubs) {
                INFO(std::hex << w.address);
                CHECK(used.insert(w.address).second);
                CHECK((w.address >= GamePatch::kPitWords && w.address < GamePatch::kViewWords));
            }
            for (const auto& b : code.branches) {
                CHECK(sites.insert(b.address).second);
                CHECK(b.address < Refresh::kCave);
                CHECK(b.game != b.ours);
            }
        }
        for (const auto& w : Refresh::MakeCode(usa).stubs) {
            CHECK(w.address < GamePatch::kPitWords);
        }
        for (const auto& b : Refresh::MakeCode(usa).branches) {
            CHECK(sites.insert(b.address).second);
        }
        // The HUD's and the view's.
        for (uint32_t i = 0; i < 4; ++i) {
            CHECK(used.insert(GamePatch::kFadeWords + 4 * i).second);
        }
        std::vector<Code> others{Hud::FadePlacesCode(usa), Hud::BoxesCode(usa),
                                 Shape::AngleCode(usa)};
        for (std::size_t i = 0; i < Hud::kGameOwn; ++i) {
            others.push_back(Hud::WithoutCode(static_cast<Hud::Own>(i), usa));
        }
        for (const Code& code : others) {
            for (const auto& w : code.stubs) {
                INFO(std::hex << w.address);
                CHECK(used.insert(w.address).second);
                CHECK(w.address < GamePatch::kWordsEnd);
            }
            for (const auto& b : code.branches) {
                INFO(std::hex << b.address);
                CHECK(sites.insert(b.address).second);
            }
        }
    }
}

TEST_CASE("Uprising VR play: the camera's distance and pitch", "[uprising_vr][play]") {
    for (const bool usa : {false, true}) {
        Game game;
        const Code distance = Play::DistanceCode(usa), pitch = Play::PitchCode(usa);
        Put(game, distance, true);
        Put(game, pitch, true);
        game.words[Play::kDistanceTimes] = std::bit_cast<uint32_t>(1.5f);
        game.words[Play::kMorePitch] = std::bit_cast<uint32_t>(0.25f);
        auto s = game.Run(distance.branches[0].address, {{16, 34.0f}, {18, 5.0f}});
        CHECK(s[16] == Approx(51.0f));
        CHECK(s[19] == 1.0f); // the game's own
        CHECK(s[18] == 5.0f);
        s = game.Run(pitch.branches[0].address, {{18, 0.26f}, {19, -0.21f}});
        CHECK(s[18] == Approx(0.51f));
        CHECK(s[19] == Approx(-0.46f));
        CHECK(s[0] == Approx(80.0f * 3.14159265f / 180.0f));
    }
}

TEST_CASE("Uprising VR play: no dash by a flick, no dodge by a reversal", "[uprising_vr][play]") {
    namespace KH = FrameXr::Input::KiuHooks;
    const auto to = [](uint32_t at, uint32_t word) {
        CHECK((word >> 24) == 0xEA);
        return at + 8 + static_cast<uint32_t>(static_cast<int32_t>(word << 8) >> 6);
    };
    for (const bool usa : {false, true}) {
        const Code flick = Play::NoFlickCode(usa), air = Play::NoReversalCode(usa);
        const auto& site = flick.branches[0];
        const auto& own = flick.stubs;
        const uint32_t at = own[0].address;
        CHECK(to(site.address, site.ours) == at);
        CHECK((own[0].value & 0xFFFFF000) == 0xE59F0000);
        CHECK(at + 8 + (own[0].value & 0xFFF) == own[4].address);
        CHECK(own[4].value == KH::kPad);
        CHECK(own[2].value == ((site.game & 0x0FFFFFFF) | 0x10000000)); // the same, if it isn't his
        CHECK(to(own[3].address, own[3].value) == site.address + 4);

        const auto& turn = air.branches[0];
        CHECK(to(turn.address, turn.ours) == air.stubs[0].address);
        const uint32_t always = (turn.game & 0x00FFFFFF) | 0xEA000000; // where the game's ble goes
        CHECK(to(air.stubs[0].address, air.stubs[0].value) == to(turn.address, always));
    }
    for (const bool usa : {false, true}) {
        const Code any = Play::AnyDodgeCode(usa);
        const auto& site = any.branches[0];
        const auto& own = any.stubs;
        REQUIRE(own.size() == 31);
        const uint32_t out = own[28].address;
        CHECK(to(site.address, site.ours) == own[0].address);
        CHECK(own[28].value == site.game);
        CHECK(to(own[29].address, own[29].value) == site.address + 4);
        const auto literal = [&](std::size_t i) { // ldr rN, [pc, ...]
            const uint32_t from = own[i].address + 8 + (own[i].value & 0xFFF);
            return own.at((from - own[0].address) / 4).value;
        };
        CHECK(literal(0) == KH::kMailbox);
        for (std::size_t i = 0; i < 28; ++i) { // each way out runs the game's own instruction
            if ((own[i].value >> 24 & 0xF) == 0xA) {
                CHECK(to(own[i].address, (own[i].value & 0x00FFFFFF) | 0xEA000000) == out);
            }
        }
        // What it reads of the app's (kiu_hooks.h, Mailbox).
        CHECK((own[1].value & 0xFFF) == KH::Stubs::kMbDodgeFlags);
        CHECK((own[4].value & 0xFFF) == KH::Stubs::kMbPlayer);
        CHECK((own[20].value & 0xFFF) == KH::Stubs::kMbDodgeX);
        CHECK((own[22].value & 0xFFF) == KH::Stubs::kMbDodgeY);
    }
    // The dodge button's hook must not take these for a mod's.
    for (const Make make : kAll) {
        for (const auto& b : make(false).branches) {
            for (const auto& guard : KH::kContext) {
                CHECK(guard.addr != b.address);
            }
        }
        for (const auto& b : make(true).branches) {
            for (const auto& guard : KH::kContextUsaRev1) {
                CHECK(guard.addr != b.address);
            }
        }
    }
}

TEST_CASE("Uprising VR play: when the right eye's picture is new", "[uprising_vr][play]") {
    constexpr uint64_t kPictures = Play::RightEyeAge::kPictures;
    Play::RightEyeAge age;
    GamePatch::Run run{.process = 1, .start = 1, .loads = 0, .usa = false};
    CHECK(age.Step(run, false, 100)); // the game started with it
    CHECK_FALSE(age.Step(run, true, 100));
    CHECK_FALSE(age.Step(run, true, 200)); // however long it is left out
    // The one shown just before it comes back doesn't count.
    for (uint64_t i = 0; i < kPictures; ++i) {
        CHECK_FALSE(age.Step(run, false, 201 + i));
        CHECK_FALSE(age.Step(run, false, 201 + i)); // a VBlank without a new picture
    }
    CHECK(age.Step(run, false, 201 + kPictures));
    CHECK(age.Step(run, false, 201 + kPictures)); // and stays so
    // On and off again before it was new.
    CHECK_FALSE(age.Step(run, true, 300));
    CHECK_FALSE(age.Step(run, false, 301));
    CHECK_FALSE(age.Step(run, true, 302));
    CHECK_FALSE(age.Step(run, false, 303));
    CHECK_FALSE(age.Step(run, false, 303 + kPictures - 1));
    CHECK(age.Step(run, false, 303 + kPictures));
    // A loaded state may have been made without one, and Restart is another run.
    run.loads = 1;
    CHECK_FALSE(age.Step(run, false, 400));
    CHECK(age.Step(run, false, 400 + kPictures));
    run.start = 2;
    CHECK_FALSE(age.Step(run, false, 500));
    CHECK(age.Step(run, false, 500 + kPictures));
}

TEST_CASE("Uprising VR play: whose picture each eye gets", "[uprising_vr][play]") {
    using enum Common::FrameWay::Way;
    using Play::LeavesOut, Play::LeftForBoth;
    for (const bool right_eye_new : {false, true}) {
        for (const auto way : {None, AngelsAim}) {
            CHECK_FALSE(LeavesOut(way, true));
        }
        CHECK_FALSE(LeavesOut(AngelsAim, false));
        CHECK_FALSE(LeavesOut(None, false));
        CHECK_FALSE(LeftForBoth(None, true, right_eye_new)); // Azahar VR's never
        for (const auto way : {BigScreen, Window}) {
            CHECK(LeavesOut(way, false));
            CHECK_FALSE(LeavesOut(way, true));
        }
        CHECK(LeftForBoth(BigScreen, false, right_eye_new));
        CHECK_FALSE(LeftForBoth(Window, false, right_eye_new)); // it shows one anyway
        for (const auto way : {AngelsAim, BigScreen, Window}) {
            CHECK(LeftForBoth(way, true, right_eye_new) == !right_eye_new);
        }
    }
}

TEST_CASE("Uprising VR play: one eye's picture without 3D", "[uprising_vr][play]") {
    for (const bool usa : {false, true}) {
        const Code code = Play::OneEyeCode(usa);
        const uint32_t site = code.branches[0].address, own = 0xE0800201;
        std::map<uint32_t, uint32_t> words;
        for (const auto& w : code.stubs) {
            CHECK(w.address + 4 <= GamePatch::kViewWords);
            CHECK(words.emplace(w.address, w.value).second);
        }
        words[site] = code.branches[0].ours;
        // The few instructions it is made of; where it goes, with r4 and r5 after it.
        struct End {
            uint32_t pc = 0, r4 = 0, r5 = 0;
            bool turned = false; ///< the game's function runs
        };
        const auto run = [&](uint32_t eye, uint32_t lr, uint32_t r4) {
            std::array<uint32_t, 16> r{};
            r[1] = eye, r[4] = r4, r[5] = 0x55, r[14] = lr;
            uint32_t pc = site;
            bool equal = false;
            for (int i = 0; i < 200; ++i) {
                if (!words.contains(pc)) {
                    return End{pc, r[4], r[5], false};
                }
                const uint32_t w = words.at(pc), rn = w >> 16 & 15, rd = w >> 12 & 15;
                const uint32_t imm = std::rotr(w & 0xFF, static_cast<int>(w >> 7 & 30));
                const uint32_t cond = w >> 28;
                if (w == own) {
                    const uint32_t b = words.at(pc + 4);
                    CHECK(pc + 12 + static_cast<uint32_t>(static_cast<int32_t>(b << 8) >> 6) ==
                          site + 4);
                    return End{site + 4, r[4], r[5], true};
                }
                pc += 4;
                if ((cond == 0 && !equal) || (cond == 1 && equal)) {
                    continue;
                }
                if ((w >> 24 & 15) == 0xA) {
                    pc += 4 + static_cast<uint32_t>(static_cast<int32_t>(w << 8) >> 6);
                } else if ((w >> 20 & 0xFF) == 0x35) {
                    equal = r[rn] == imm;
                } else if ((w >> 20 & 0xFF) == 0x15) {
                    equal = r[rn] == r[w & 15];
                } else if ((w >> 20 & 0xFF) == 0x31) {
                    equal = (r[rn] & imm) == 0;
                } else if ((w >> 20 & 0xFF) == 0x28) {
                    r[rd] = pc + 4 + imm; // adr
                } else if ((w >> 20 & 0xFF) == 0x3A) {
                    r[rd] = imm;
                } else if ((w >> 20 & 0xFF) == 0x3C) {
                    r[rd] = r[rn] & ~imm;
                } else if ((w >> 20 & 0xFF) == 0x49) { // ldr, then the address goes on
                    r[rd] = words.at(r[rn]);
                    r[rn] += w & 0xFFF;
                } else if ((w >> 20 & 0xFF) == 0x51) {
                    r[rd] = words.at(r[rn] - (w & 0xFFF));
                } else if ((w & 0x0FFFFFF0) == 0x012FFF10) {
                    pc = r[w & 15];
                } else {
                    FAIL("a word the test doesn't know");
                }
            }
            FAIL("it never ends");
            return End{};
        };
        for (const auto& eye : Play::RightEyesOf(usa)) {
            CHECK(run(0, eye.from, 1).turned); // the left eye, and the bottom screen
            CHECK(run(1, eye.from, 1).turned);
            const End end = run(2, eye.from, 1);
            CHECK_FALSE(end.turned);
            CHECK(end.pc == eye.to);
            CHECK(end.r4 == (eye.second ? 2 : 1));
            CHECK(end.r5 == (eye.second ? 0x100 : 0x55));
            CHECK(run(2, eye.from, 0).turned == eye.second); // a loop's first turn is the game's
        }
        CHECK(run(2, 0x123456, 1).turned); // a part that isn't in the list
    }
}

TEST_CASE("Uprising VR play: Dodge in the window", "[uprising_vr][play]") {
    namespace FrameWay = Common::FrameWay;
    namespace NB = Settings::NativeButton;
    auto& shared = FrameXr::Input::KiuDodge::g_shared;
    struct Back {
        uint32_t setting = Settings::values.vr_kiu_dodge.GetValue();
        ~Back() {
            Settings::values.vr_kiu_dodge = setting;
            Common::FrameWay::Publish({});
            Common::FrameWay::g_now.way = Common::FrameWay::Way::None;
        }
    } back;
    const auto presses = [&](auto&& what) {
        const uint32_t before = shared.presses;
        what();
        return shared.presses - before;
    };
    const auto pad = [&](bool b, bool l3, float x) {
        Input::FrameDesktopPads::State state;
        state.buttons[NB::B] = b;
        state.stick_click = l3;
        state.analogs[Settings::NativeAnalog::CirclePad] = {x, 0.0f};
        Play::DodgeOnPads(state);
        return state.buttons[NB::B];
    };
    FrameWay::g_now.way = FrameWay::Way::Window;
    FrameWay::Publish({.battle = true, .play = true});
    Settings::values.vr_kiu_dodge = FrameXr::Input::KiuDodge::kStickClick;
    CHECK(presses([&] { pad(true, true, 1.0f); }) == 1);
    CHECK(shared.way_x == 1.0f);
    CHECK(pad(true, true, 1.0f)); // B is the game's
    pad(false, false, 0.0f);
    CHECK(presses([&] { pad(false, true, 0.0f); }) == 0);
    Settings::values.vr_kiu_dodge = FrameXr::Input::KiuDodge::kB;
    pad(false, false, 0.0f);
    CHECK(presses([&] { CHECK(!pad(true, false, 0.0f)); }) == 1);
    pad(false, false, 0.0f);
    CHECK(presses([] { Play::DodgeOnKey(); }) == 1);
    FrameWay::Publish({.battle = true, .page = FrameWay::kPause, .play = true});
    CHECK(presses([&] {
              CHECK(pad(true, false, 0.0f));
              Play::DodgeOnKey();
          }) == 0);
    CHECK(shared.way_x == -1.0f);
    pad(false, false, 0.0f);
    FrameWay::Publish({.battle = true, .play = true});
    FrameWay::g_now.way = FrameWay::Way::AngelsAim; // the headset's controllers have it
    CHECK(presses([&] {
              CHECK(pad(true, false, 1.0f));
              Play::DodgeOnKey();
          }) == 0);

    auto keys = Aim::DefaultKeys();
    const int dodge = Aim::DodgeKey(keys);
    CHECK(dodge == 29);
    keys.buttons[NB::X] = static_cast<int8_t>(dodge);
    CHECK(Aim::DodgeKey(keys) == 0);
}

TEST_CASE("Uprising VR play: walking on the keyboard", "[uprising_vr][play]") {
    namespace In = FrameXr::Input;
    struct Back {
        ~Back() {
            In::g_key_walk.scale = In::kKeyModifierScale;
            In::g_key_walk.unless_held = false;
        }
    } back;
    const auto map = Aim::DefaultKeys();
    const auto lean = [&](bool shift) {
        Aim::KeysHeld keys{};
        keys[In::Key::W] = true;
        keys[In::Key::LeftShift] = shift;
        return Aim::Press(keys, map, {}, Aim::DefaultMouse(), true).circle.y;
    };
    CHECK(lean(false) == 1.0f); // Azahar's
    CHECK(lean(true) == 0.5f);
    In::g_key_walk.scale = 0.7f;
    CHECK(lean(false) == 1.0f);
    CHECK(lean(true) == 0.7f);
    In::g_key_walk.unless_held = true;
    CHECK(lean(false) == 0.7f);
    CHECK(lean(true) == 1.0f);
}

TEST_CASE("Uprising VR play: each way's values, and the game's to start with",
          "[uprising_vr][play]") {
    const Ways::Values before = Ways::Current();
    for (const auto way : Ways::kWays) {
        Ways::Apply(Ways::Defaults(way));
        CHECK(Play::g_camera_distance == 100);
        CHECK(Play::g_look_further == 0);
        CHECK(Play::g_walk_speed == 50);
        CHECK(!Play::g_walk_by_default);
        CHECK(Play::g_flick_to_dash);
    }
    Ways::Apply({{"camera_distance", "130"},
                 {"look_further", "90"},
                 {"walk_speed", "7"},
                 {"walk_by_default", "1"},
                 {"flick_to_dash", "0"}});
    CHECK(Play::g_camera_distance == 130);
    CHECK(Play::g_look_further == 30); // the most
    CHECK(Play::g_walk_speed == 30);
    CHECK(Play::g_walk_by_default);
    CHECK(!Play::g_flick_to_dash);
    Ways::Apply(before);
}

TEST_CASE("Big Screen: the aiming hand's beam aims in a played battle alone", "[play]") {
    namespace FrameWay = Common::FrameWay;
    const auto now = FrameWay::g_now.way.load();
    const auto points = [](FrameWay::Way way, const FrameWay::Picture& picture) {
        FrameWay::g_now.way.store(way);
        FrameWay::Publish(picture);
        return FrameWay::PointsOnScreen();
    };
    constexpr auto kBig = FrameWay::Way::BigScreen;
    const FrameWay::Picture plays{.battle = true, .parts = true, .play = true};
    CHECK_FALSE(points(kBig, plays));
    FrameWay::Picture room = plays;
    room.room = true;
    CHECK_FALSE(points(kBig, room));
    // The title, the files, Continue, the pause, its display away, its question, between two parts.
    for (const int page :
         {0, 2, 51, FrameWay::kPause, FrameWay::kPauseAway, 102, FrameWay::kLoading}) {
        FrameWay::Picture over = plays;
        over.page = page;
        CHECK(points(kBig, over));
        over.battle = over.play = false;
        CHECK(points(kBig, over));
    }
    CHECK(points(kBig, {}));                               // between two menus
    CHECK(points(kBig, {.battle = true, .parts = true}));  // a film of the battle's
    CHECK_FALSE(points(FrameWay::Way::AngelsAim, {}));     // it asks its own way
    CHECK_FALSE(points(FrameWay::Way::None, {.page = 2})); // Azahar VR
    points(now, {});
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/input/key_names.h"
#include "uprising_vr/one_screen/aim/aimer.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/one_screen/aim/reticle.h"
#include "uprising_vr/one_screen/aim/values.h"

using namespace UprisingVr::Aim;
using Catch::Approx;
using FrameXr::Input::MouseInput;
namespace Key = FrameXr::Input::Key;

namespace {

const float kHalf = std::tan(std::numbers::pi_v<float> / 8.0f) * 5.0f / 3.0f;

Step At(Where where, float dt = 0.01f) {
    Step s;
    s.where = where;
    s.dt = dt;
    s.half_width = kHalf;
    return s;
}

} // namespace

TEST_CASE("The aim's file", "[aim]") {
    Values values;
    values.land_mouse = 1;
    values.stick_air = 2.5f;
    values.gyro_invert_y = values.stick_invert_x = 1;
    values.gyro = 2;
    values.gyro_button = 6;
    Values read;
    Read(Write(values), read);
    CHECK(read == values);
    Read("stick_air=99,gyro=0,nothing=3,mouse_land=x\r\nstick_dead_zone=0.3", read);
    CHECK(read.stick_air == 3.0f);
    CHECK(read.gyro == 0);
    CHECK(read.mouse_land == 1.0f);
    CHECK(read.stick_dead_zone == Approx(0.3f));
    const Values start;
    for (const Row& row : Rows()) {
        const float v = row.whole ? static_cast<float>(start.*row.whole) : start.*row.number;
        CHECK((v >= row.min && v <= row.max));
        CHECK((row.whole == nullptr) != (row.number == nullptr));
    }
}

TEST_CASE("The stick's dead zone and curve", "[aim]") {
    CHECK(StickCurve({}, 0.15f) == Vec2{});
    CHECK(StickCurve({1.0f, 0.0f}, 0.15f).x == Approx(1.0f));
    CHECK(StickCurve({0.5f, 0.0f}, 0.15f).x == Approx(0.25f));
    CHECK(StickCurve({0.0f, 1.0f}, 0.15f).y == Approx(-1.0f)); // up is up the picture
    // Half the hub's way is 0.575 of the stick's; past a dead zone of 0.5, 0.15 of the rest.
    CHECK(StickCurve({0.5f, 0.0f}, 0.5f).x == Approx(0.0225f));
    CHECK(StickCurve({0.3f, 0.0f}, 0.5f).x == 0.0f);
}

TEST_CASE("In the air the reticle is where the mouse points, in any shape", "[aim]") {
    Aimer aimer;
    for (const float wide : {1.0f, 1.06f, 1.4f, 2.1f}) {
        Step step = At(Where::Air);
        step.wide = wide;
        step.pointer = Vec2{0.8f, 0.3f};
        const Out out = aimer.Update(step, {});
        CHECK(out.aims);
        CHECK(out.at == Vec2{0.8f, 0.3f});
        CHECK(out.turn == Vec2{});
        step.pointer.reset(); // it stays
        CHECK(aimer.Update(step, {}).at == Vec2{0.8f, 0.3f});
    }
}

TEST_CASE("In the air the stick and the gyro are speeds, the same angle in a wide picture",
          "[aim]") {
    const float degree = 200.0f / kHalf * std::numbers::pi_v<float> / 180.0f; // in pixels
    for (const float wide : {1.0f, 2.0f}) {
        Aimer aimer;
        Step step = At(Where::Air);
        step.wide = wide;
        step.stick = {1.0f, 0.0f};
        CHECK(aimer.Update(step, {}).at.x ==
              Approx(0.5f + kStickAir * 0.01f * degree / wide / 400.0f));
        step.stick = {};
        step.gyro = {0.0f, 50.0f};
        CHECK(aimer.Update(step, {}).at.y == Approx(0.5f + 0.5f * degree / 240.0f));
    }
    Aimer aimer;
    Step step = At(Where::Air, 0.1f);
    step.reticle = {0.9f, 0.2f}; // it starts where the game has it
    CHECK(aimer.Update(step, {}).at == Vec2{0.9f, 0.2f});
    step.stick = {1.0f, 0.0f};
    for (int i = 0; i < 20; ++i) {
        aimer.Update(step, {});
    }
    CHECK(aimer.Update(step, {}).at.x == 1.0f); // and ends at the edge
    Values values;
    values.stick_invert_y = 1;
    step.stick = {0.0f, 1.0f};
    const float before = aimer.Update(At(Where::Air), values).at.y;
    CHECK(aimer.Update(step, values).at.y > before);
    values.gyro = 0;
    step.stick = {};
    step.gyro = {-50.0f, 0.0f};
    CHECK(aimer.Update(step, values).at.x == 1.0f);
}

TEST_CASE("The gyro while its button is held, and left and right swapped", "[aim]") {
    Aimer aimer;
    Step step = At(Where::Land);
    step.gyro = {40.0f, 0.0f};
    Values values;
    const float turned = aimer.Update(step, values).turn.x;
    CHECK(turned > 0.0f);
    values.gyro_invert_x = 1;
    CHECK(aimer.Update(step, values).turn.x == Approx(-turned));
    values.gyro_invert_x = 0;
    values.gyro = 2;
    CHECK(aimer.Update(step, values).turn.x == 0.0f);
    step.gyro_held = true;
    CHECK(aimer.Update(step, values).turn.x == Approx(turned));
    values.gyro = 0;
    CHECK(aimer.Update(step, values).turn.x == 0.0f);
    step.gyro = {};
    step.stick = {1.0f, 0.0f};
    step.look = {10.0f, 0.0f};
    const float both = aimer.Update(step, values).turn.x;
    values.stick_invert_x = values.mouse_invert_x = 1;
    CHECK(aimer.Update(step, values).turn.x == Approx(-both));
}

TEST_CASE("On land the camera turns and the reticle stays in the middle", "[aim]") {
    Aimer aimer;
    Step step = At(Where::Land);
    step.reticle = {0.7f, 0.6f};
    step.look = {30.0f, -20.0f};
    step.wide = 2.0f; // an angle is one in any shape
    Out out = aimer.Update(step, {});
    CHECK(out.at == Vec2{0.5f, kLandMiddleY});
    CHECK(out.turn.x == Approx(3.0f));
    CHECK(out.turn.y == Approx(-2.0f));
    Values values;
    values.mouse_land = 2.0f;
    values.mouse_invert_y = 1;
    out = aimer.Update(step, values);
    CHECK(out.turn.x == Approx(6.0f));
    CHECK(out.turn.y == Approx(4.0f));
    step.look = {};
    step.stick = {-1.0f, 1.0f};
    out = aimer.Update(step, {});
    CHECK(out.turn.x < 0.0f);
    CHECK(out.turn.y < 0.0f);
    CHECK(std::hypot(out.turn.x, out.turn.y / kLandPitch) ==
          Approx(kStickLand * 0.01f)); // no faster aslant
    // On the big screen it stays where the beam left it until the stick is used.
    Aimer other;
    step.stick = {};
    step.to_middle = false;
    CHECK(other.Update(step, {}).at == Vec2{0.7f, 0.6f});
    step.stick = {1.0f, 0.0f};
    CHECK(other.Update(step, {}).at == Vec2{0.5f, kLandMiddleY});
}

TEST_CASE("At the camera's limit the reticle goes on, and comes back first", "[aim]") {
    Aimer aimer;
    const float pixels = 200.0f / kHalf * std::numbers::pi_v<float> / 180.0f;
    Step step = At(Where::Land);
    step.refused = -2.0f; // up
    Out out = aimer.Update(step, {});
    CHECK(out.at.y == Approx(kLandMiddleY - 2.0f * pixels / 240.0f));
    step.refused = 0.0f;
    step.look = {0.0f, -10.0f};
    out = aimer.Update(step, {});
    CHECK(out.at.y == Approx(kLandMiddleY - 3.0f * pixels / 240.0f));
    CHECK(out.turn.y == 0.0f);
    step.look = {0.0f, 50.0f}; // 3 degrees back to the middle, 2 for the camera
    out = aimer.Update(step, {});
    CHECK(out.at.y == Approx(kLandMiddleY));
    CHECK(out.turn.y == Approx(2.0f));
    step.refused = -90.0f;
    step.look = {};
    CHECK(aimer.Update(step, {}).at.y == Approx(14.0f / 240.0f));
}

TEST_CASE("The free reticle on land turns the camera at the edges", "[aim]") {
    Aimer aimer;
    Values values;
    values.land_mouse = 1;
    Step step = At(Where::Land);
    step.pointer = Vec2{0.6f, 0.5f};
    CHECK(aimer.Update(step, values).turn == Vec2{});
    step.pointer = Vec2{1.0f, 0.5f};
    Out out = aimer.Update(step, values);
    CHECK(out.at == Vec2{1.0f, 0.5f});
    CHECK(out.turn.x == Approx(kEdgeTurn * 0.01f));
    step.pointer.reset(); // it turns on
    CHECK(aimer.Update(step, values).turn.x == Approx(kEdgeTurn * 0.01f));
    step.pointer = Vec2{0.05f, 0.0f};
    out = aimer.Update(step, values);
    CHECK(out.turn.x == Approx(-kEdgeTurn * 0.005f));
    CHECK(out.turn.y == Approx(-kEdgeTurn * 0.4f * 0.01f));
    // On Big Screen no mouse moves it away from the edge the beam left it at.
    step = At(Where::Land);
    step.reticle = {0.99f, 0.5f};
    step.free_reticle = false;
    Aimer screen;
    CHECK(screen.Update(step, values).at == Vec2{0.5f, kLandMiddleY});
    CHECK(screen.Update(step, values).turn == Vec2{});
}

TEST_CASE("Nothing aims outside a battle", "[aim]") {
    Aimer aimer;
    Step step = At(Where::Air);
    step.pointer = Vec2{0.9f, 0.9f};
    aimer.Update(step, {});
    CHECK_FALSE(aimer.Update(At(Where::Nowhere), {}).aims);
    CHECK(aimer.Update(At(Where::Air), {}).at == Vec2{0.5f, 0.5f});
}

TEST_CASE("The gyro's rest", "[aim]") {
    GyroRest gyro;
    GyroRest::Reading out{};
    for (int i = 0; i < 90; ++i) {
        const float wobble = i % 2 ? 0.5f : -0.5f;
        out = gyro.Update({2.0f + wobble, -1.0f, 0.25f}, 0.01f);
    }
    CHECK(gyro.rest()[0] == Approx(2.0f).margin(0.1));
    CHECK(out[1] == Approx(0.0f).margin(1e-3));
    for (int i = 0; i < 200; ++i) { // turning isn't resting
        out = gyro.Update({30.0f, 0.0f, 0.0f}, 0.01f);
    }
    CHECK(out[0] == Approx(28.0f).margin(0.1));
    gyro.Calibrate(); // asked for, any reading is
    for (int i = 0; i < 110 && gyro.calibrating(); ++i) {
        CHECK(gyro.Update({8.0f, 0.0f, 0.0f}, 0.01f)[0] == 0.0f);
    }
    CHECK_FALSE(gyro.calibrating());
    CHECK(gyro.Update({9.0f, 0.0f, 0.0f}, 0.01f)[0] == Approx(1.0f));
}

TEST_CASE("Keys and mouse buttons press the 3DS's", "[aim]") {
    const auto keys = DefaultKeys(), mouse = DefaultMouse();
    KeysHeld k{};
    MouseHeld m{};
    CHECK(Press(k, keys, m, mouse, true) == Pressed{});
    m[int(MouseInput::LeftClick)] = true;
    CHECK(Press(k, keys, m, mouse, true).buttons == 1u << 9); // L fires
    m = {};
    m[int(MouseInput::WheelDown)] = true;
    CHECK(Press(k, keys, m, mouse, true).buttons == 1u << 4); // the next power
    m = {};
    m[int(MouseInput::WheelDown)] = true;
    CHECK(Press(k, keys, m, mouse, false, List::Down).buttons == 1u << 7); // a menu's next row
    CHECK(Press(k, keys, m, mouse, false, List::Across).buttons == 1u << 4);
    m = {};
    m[int(MouseInput::WheelUp)] = true;
    CHECK(Press(k, keys, m, mouse, false, List::Down).buttons == 1u << 6);
    m = {};
    m[int(MouseInput::MiddleClick)] = true;
    CHECK(Press(k, keys, m, mouse, true).buttons == 1u << 7); // uses it
    m = {};
    k[Key::W] = true;
    CHECK(Press(k, keys, m, mouse, true).circle == Vec2{0.0f, 1.0f});
    k[Key::LeftShift] = true;
    CHECK(Press(k, keys, m, mouse, true).circle.y == Approx(0.5f));
    k = {};
    k[Key::Esc] = true;
    CHECK(Press(k, keys, m, mouse, true).buttons == 1u << 3);
    CHECK(Press(k, keys, m, mouse, false).buttons == 1u << 1);
    CHECK(Uses(keys, Key::Esc));
    CHECK(Uses(keys, Key::W));
    CHECK_FALSE(Uses(keys, 59)); // F1
    CHECK_FALSE(Uses(keys, 0));
    auto off = keys;
    off.enabled = false;
    CHECK(Press(k, off, m, mouse, true) == Pressed{});
    CHECK_FALSE(Uses(off, Key::W));
}

TEST_CASE("What is held is told to the game again after a state's load", "[aim]") {
    auto game = std::make_shared<int>(1);
    const Pressed none, up{.circle = {0.0f, 1.0f}};
    Told told;
    CHECK_FALSE(told.Due(none, game)); // a new game has nothing pressed
    CHECK(told.Due(up, game));
    CHECK_FALSE(told.Due(up, game));
    game = std::make_shared<int>(1); // the one from the state
    CHECK(told.Due(up, game));
    CHECK_FALSE(told.Due(up, game));
    CHECK(told.Due(none, game));
    game = std::make_shared<int>(1);
    CHECK_FALSE(told.Due(none, game));
}

TEST_CASE("The player's own mapping stays", "[aim]") {
    CHECK(KeysFrom(FrameXr::Input::DefaultKeyboardMapping()) == DefaultKeys());
    CHECK(MouseFrom(FrameXr::Input::DefaultMouseMapping()) == DefaultMouse());
    auto own = FrameXr::Input::DefaultKeyboardMapping();
    own.buttons[Settings::NativeButton::A] = Key::O;
    CHECK(KeysFrom(own) == own);
}

TEST_CASE("When the mouse is the game's", "[aim]") {
    Capture c;
    const Capture::Now battle{.window = true, .focus = true, .battle = true, .running = true};
    CHECK_FALSE(c.Update({.window = true, .focus = true, .running = true}));
    CHECK(c.Update(battle));
    auto now = battle;
    now.paused = true;
    CHECK_FALSE(c.Update(now));
    CHECK(c.Update(battle));
    now = battle;
    now.focus = false;
    CHECK_FALSE(c.Update(now));
    now = battle;
    now.running = false; // our own menu holds the game
    CHECK_FALSE(c.Update(now));
    now = battle;
    now.window = false; // in VR
    CHECK_FALSE(c.Update(now));
    CHECK(c.Update(battle));
    c.LetGo(); // Esc
    CHECK_FALSE(c.Update(battle));
    now = battle;
    now.paused = true;
    CHECK_FALSE(c.Update(now));
    CHECK(c.Update(battle)); // the pause is over
    c.LetGo();               // Esc where there is no pause
    CHECK_FALSE(c.Update(battle));
    c.Click();
    CHECK(c.Update(battle));
}

TEST_CASE("The captured mouse's movement goes on past the window's edge", "[aim]") {
    const Vec2 middle{500.0f, 300.0f}, size{1000.0f, 600.0f};
    LookMouse mouse;
    mouse.Start({700.0f, 300.0f});
    auto moved = mouse.Move({760.0f, 300.0f}, middle, size);
    CHECK(moved.by.x == 60.0f);
    CHECK(moved.warp);
    moved = mouse.Move({765.0f, 300.0f}, middle, size); // still on its way
    CHECK(moved.by.x == 5.0f);
    CHECK_FALSE(moved.warp);
    moved = mouse.Move({502.0f, 300.0f}, middle, size); // back, and 2 more
    CHECK(moved.by.x == 2.0f);
    CHECK_FALSE(moved.warp);
    // A desktop that doesn't move the pointer: the plain movement.
    LookMouse still;
    still.Start(middle);
    CHECK(still.Move({800.0f, 300.0f}, middle, size).by.x == 300.0f);
    CHECK(still.Move({850.0f, 300.0f}, middle, size).by.x == 50.0f);
    CHECK(still.Move({820.0f, 300.0f}, middle, size).by.x == -30.0f);
}

TEST_CASE("A mod in memory keeps the writer out", "[aim]") {
    const Gate all{.known_build = true, .way_aims = true, .direct_aim = true};
    CHECK(MayAim(all));
    for (const auto change :
         {+[](Gate& g) { g.mod_in_memory = true; }, +[](Gate& g) { g.known_build = false; },
          +[](Gate& g) { g.way_aims = false; }, +[](Gate& g) { g.direct_aim = false; }}) {
        Gate gate = all;
        change(gate);
        CHECK_FALSE(MayAim(gate));
    }
}

TEST_CASE("The reticle stays while a beam aims", "[aim]") {
    struct Memory final : FrameXr::Input::KiuTurn::Reader {
        std::map<uint32_t, uint32_t> words;
        bool Read32(uint32_t addr, uint32_t& value) const override {
            const auto it = words.find(addr);
            value = it != words.end() ? it->second : 0;
            return it != words.end();
        }
        bool Read8(uint32_t, uint8_t&) const override {
            return false;
        }
    } memory;
    constexpr uint32_t kAim = 0x1000, kRing = 0x2000, kTimes = 0x3000;
    const uint32_t stays = std::bit_cast<uint32_t>(2.7f), fades = std::bit_cast<uint32_t>(1.2f);
    memory.words = {{kAim + 0x84, 0x41},       {kAim + kAimRing, kRing}, {kAim + kAimTimes, kTimes},
                    {kTimes, stays},           {kTimes + 4, fades},      {kRing, kAim},
                    {kRing + kRingFlags, 0x0B}}; // fading
    const auto shown = KeepReticle(memory, kAim);
    REQUIRE(shown);
    CHECK(shown->ring == kRing);
    CHECK(shown->flags == 0x09);
    CHECK(shown->stays == stays);
    CHECK(shown->fades == fades);
    memory.words[kRing + kRingFlags] = 0x08; // hidden, or never touched in this battle
    CHECK(KeepReticle(memory, kAim)->flags == 0x09);

    CHECK_FALSE(KeepReticle(memory, 0));
    SECTION("the game hides it") {
        memory.words[kAim + 0x84] = 0x51;
    }
    SECTION("another object is there") {
        memory.words[kRing] = 0x4000;
    }
    SECTION("no seconds") {
        memory.words[kTimes] = 0xFFFFFFFF;
    }
    SECTION("not mapped") {
        memory.words.erase(kTimes + 4);
    }
    CHECK_FALSE(KeepReticle(memory, kAim));
}

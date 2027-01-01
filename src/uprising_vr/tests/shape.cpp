// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <optional>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_ui.h"
#include "uprising_vr/one_screen/shape/hud_place.h"
#include "uprising_vr/one_screen/shape/picture_shape.h"
#include "uprising_vr/one_screen/shape/view_angle.h"

using Catch::Approx;
using namespace UprisingVr;
using VideoCore::KiuHud::As;
using VideoCore::KiuHud::Vertex;

namespace {

/// A quad by the game's pixels, 0..400 to the right and 0..240 down.
void Add(std::vector<Vertex>& out, float left, float right, float top, float bottom) {
    const auto at = [](float x, float y) {
        return Vertex{1.0f - y / 120.0f, 1.0f - x / 200.0f, 0.0f, 1.0f};
    };
    for (const Vertex& v : {at(left, top), at(right, top), at(left, bottom), at(right, top),
                            at(right, bottom), at(left, bottom)}) {
        out.push_back(v);
    }
}
std::vector<Vertex> Quad(float left, float right, float top, float bottom) {
    std::vector<Vertex> out;
    Add(out, left, right, top, bottom);
    return out;
}
float Left(const std::vector<Vertex>& v, std::size_t from = 0) {
    return (1.0f - v[from].y) * 200.0f;
}
float Right(const std::vector<Vertex>& v, std::size_t from = 0) {
    return (1.0f - v[from + 1].y) * 200.0f;
}

} // namespace

TEST_CASE("The battle's shape in a window", "[shape]") {
    CHECK(Shape::ForWindow(1280, 720) == Approx(16.0f / 9.0f));
    CHECK(Shape::ForWindow(3440, 1440) == Approx(3440.0f / 1440.0f));
    CHECK(Shape::ForWindow(3840, 1080) == Approx(32.0f / 9.0f));
    CHECK(Shape::ForWindow(5000, 1000) == Shape::kWidest);
    CHECK(Shape::ForWindow(1024, 768) == Approx(4.0f / 3.0f));
    CHECK(Shape::ForWindow(1920, 1200) == Approx(1.6f));
    CHECK(Shape::ForWindow(600, 800) == Shape::kTallest); // bars
    CHECK(Shape::ForWindow(799, 480) == Shape::kGame);
    CHECK(Shape::ForWindow(801, 480) == Shape::kGame);
    CHECK(Shape::ForWindow(0, 480) == Shape::kGame);
    CHECK(Shape::ForWindow(800, 0) == Shape::kGame);
}

TEST_CASE("The battle's shape on the big screen", "[shape]") {
    CHECK(Shape::ForRow(0) == Shape::kGame);
    CHECK(Shape::ForRow(1) == Approx(16.0f / 9.0f));
    CHECK(Shape::ForRow(2) == Approx(21.0f / 9.0f));
    CHECK(Shape::ForRow(6) == Approx(16.0f / 9.0f));
    CHECK(Shape::ForRow(7) == Approx(32.0f / 9.0f));
    CHECK(Shape::ForRow(3) == Approx(4.0f / 3.0f));
    CHECK(Shape::ForRow(4) == Approx(1.5f));
    CHECK(Shape::ForRow(5) == Approx(1.6f));
    CHECK(Shape::ForRow(99) == Shape::kGame);
}

TEST_CASE("A battle's layout", "[shape]") {
    const auto shape_of = [](const Common::Rectangle<u32>& r) {
        return static_cast<float>(r.GetWidth()) / static_cast<float>(r.GetHeight());
    };
    for (const auto& [w, h] : {std::pair{1280u, 720u},
                               {1720u, 720u},
                               {2560u, 720u},
                               {1024u, 768u},
                               {400u, 1000u},
                               {1u, 1u}}) {
        const float shape = Shape::ForWindow(w, h);
        for (const bool swap : {false, true}) {
            const auto l = Shape::Battle(w, h, shape, swap);
            CHECK(l.width == w);
            CHECK(l.height == h);
            CHECK((l.top_screen_enabled && l.bottom_screen_enabled));
            for (const auto& r : {l.top_screen, l.bottom_screen}) {
                CHECK(r.left < r.right);
                CHECK(r.top < r.bottom);
                CHECK(r.right <= w);
                CHECK(r.bottom <= h);
            }
            if (w > 300) {
                CHECK(shape_of(l.top_screen) == Approx(shape).epsilon(0.02));
                CHECK(shape_of(l.bottom_screen) == Approx(4.0f / 3.0f).epsilon(0.02));
            }
        }
    }
    const auto full = Shape::Battle(1720, 720, Shape::ForWindow(1720, 720), false);
    CHECK(full.top_screen.GetWidth() == 1720);
    CHECK(full.top_screen.GetHeight() == 720);
    CHECK(full.bottom_screen.bottom > 700); // beside the subtitles
    const auto narrow = Shape::Battle(1280, 720, Shape::ForWindow(1280, 720), false);
    CHECK(narrow.bottom_screen.bottom == 576); // above them
    CHECK(narrow.bottom_screen.right > 1260);
    const auto bars = Shape::Battle(1720, 720, Shape::kGame, false); // a film
    CHECK(bars.top_screen.GetWidth() == 1200);
    CHECK(bars.top_screen.left == 260);
    const auto tall = Shape::Battle(1024, 768, Shape::kGame, false);
    CHECK(tall.top_screen.GetWidth() == 1024);
    CHECK(tall.top_screen.top == 77);
}

TEST_CASE("The HUD in a wide picture", "[shape]") {
    const float k = 1.4f;
    SECTION("at the left edge, the right edge, in the middle") {
        auto left = Quad(4, 104, 20, 40);
        REQUIRE(Shape::PlaceWide(left.data(), left.size(), As::Piece, k));
        CHECK(Left(left) == Approx(4 / k));
        CHECK(Right(left) == Approx(104 / k));
        auto right = Quad(300, 396, 100, 120);
        REQUIRE(Shape::PlaceWide(right.data(), right.size(), As::Piece, k));
        CHECK(Right(right) == Approx(400 - 4 / k));
        CHECK(Left(right) == Approx(400 - 100 / k));
        auto middle = Quad(150, 210, 100, 120);
        REQUIRE(Shape::PlaceWide(middle.data(), middle.size(), As::Piece, k));
        CHECK(0.5f * (Left(middle) + Right(middle)) == Approx(180.0f));
        CHECK(Right(middle) - Left(middle) == Approx(60 / k));
        // Up and down as it was.
        CHECK(middle[0].x == Approx(1.0f - 100.0f / 120.0f));
    }
    SECTION("the health bar's parts stay together") {
        auto wing = Quad(4, 40, 10, 40), fill = Quad(56, 130, 18, 24);
        Shape::PlaceWide(wing.data(), wing.size(), As::Piece, k);
        Shape::PlaceWide(fill.data(), fill.size(), As::Piece, k);
        CHECK(Left(fill) - Right(wing) == Approx(16 / k));
    }
    SECTION("over all of the picture: as it is") {
        auto fade = Quad(0, 400, 0, 240);
        const auto before = fade;
        CHECK_FALSE(Shape::PlaceWide(fade.data(), fade.size(), As::Piece, k));
        CHECK(fade[1].y == before[1].y);
        auto band = Quad(0, 400, 100, 130);
        CHECK_FALSE(Shape::PlaceWide(band.data(), band.size(), As::Piece, k));
    }
    SECTION("marks spread over the picture: each by itself") {
        std::vector<Vertex> marks;
        Add(marks, 180, 220, 0, 10);
        Add(marks, 385, 408, 60, 180);
        Add(marks, 100, 120, 100, 120);
        REQUIRE(Shape::PlaceWide(marks.data(), marks.size(), As::Piece, k));
        CHECK(0.5f * (Left(marks, 0) + Right(marks, 0)) == Approx(200.0f));
        CHECK(Right(marks, 6) == Approx(400 + 8 / k));
        CHECK(0.5f * (Left(marks, 12) + Right(marks, 12)) == Approx(110.0f));
    }
    SECTION("the training's counters: each half stays together") {
        std::vector<Vertex> v;
        for (const auto& [l, r] : {std::pair{0.0f, 80.0f},
                                   {80.0f, 100.0f},
                                   {75.0f, 92.0f},
                                   {240.0f, 275.0f},
                                   {330.0f, 400.0f}}) {
            Add(v, l, r, 205, 240);
        }
        REQUIRE(Shape::PlaceWide(v.data(), v.size(), As::Piece, k));
        CHECK(Left(v, 0) == Approx(0.0f).margin(1e-3));
        CHECK(Left(v, 6) == Approx(Right(v, 0)));
        CHECK(Left(v, 12) == Approx(75 / k));
        CHECK(Left(v, 18) == Approx(400 - 160 / k));
        CHECK(Right(v, 24) == Approx(400.0f));
    }
    SECTION("the subtitles, the reticle, the battery") {
        auto words = Quad(60, 360, 200, 230);
        REQUIRE(Shape::PlaceWide(words.data(), words.size(), As::Subtitle, k));
        CHECK(Left(words) == Approx(200 - 140 / k));
        auto reticle = Quad(2, 34, 100, 132); // near the edge, but where the shot goes
        REQUIRE(Shape::PlaceWide(reticle.data(), reticle.size(), As::Reticle, k));
        CHECK(0.5f * (Left(reticle) + Right(reticle)) == Approx(18.0f));
        auto battery = Quad(340, 396, 0, 20);
        REQUIRE(Shape::PlaceWide(battery.data(), battery.size(), As::WithScore, k));
        CHECK(Right(battery) == Approx(400 - 4 / k));
    }
    SECTION("the practice arena's rules and the time left") {
        auto& rules = VideoCore::KiuHud::g_wide.rules;
        std::vector<Vertex> v;
        Add(v, 0, 400, 0, 46);  // the band
        Add(v, 60, 170, 4, 20); // a box, its end and the next one's sign
        Add(v, 170, 176, 4, 20);
        Add(v, 190, 210, 4, 20);
        Add(v, 2, 20, 2, 12); // the console's marks
        Add(v, 380, 398, 2, 12);
        Add(v, 10, 26, 189, 207); // the clock and its number
        Add(v, 60, 74, 189, 207);
        auto apart = v;
        rules = true;
        REQUIRE(Shape::PlaceWide(v.data(), v.size(), As::Piece, k));
        CHECK(Right(v, 0) == Approx(400.0f));
        CHECK(Left(v, 6) == Approx(200 - 140 / k));
        CHECK(Left(v, 12) == Approx(Right(v, 6)));
        CHECK(Left(v, 18) - Right(v, 12) == Approx(14 / k));
        CHECK(Left(v, 24) == Approx(2 / k));
        CHECK(Right(v, 30) == Approx(400 - 2 / k));
        CHECK(Left(v, 36) == Approx(10 / k));
        CHECK(Right(v, 42) == Approx(74 / k));
        auto signs = Quad(10, 26, 189, 207); // the clock's is one draw with the battery
        Add(signs, 385, 398, 2, 12);
        REQUIRE(Shape::PlaceWide(signs.data(), signs.size(), As::WithScore, k));
        CHECK(Left(signs, 0) == Approx(10 / k));
        CHECK(Right(signs, 6) == Approx(400 - 2 / k));
        rules = false;
        REQUIRE(Shape::PlaceWide(apart.data(), apart.size(), As::Piece, k));
        CHECK(Left(apart, 12) > Right(apart, 6) + 1.0f);
    }
    SECTION("not flat, or no numbers: left") {
        auto world = Quad(100, 120, 100, 120);
        world[3].w = 40.0f;
        CHECK_FALSE(Shape::PlaceWide(world.data(), world.size(), As::Piece, k));
        auto odd = Quad(100, 120, 100, 120);
        odd[2].y = std::nanf("");
        CHECK_FALSE(Shape::PlaceWide(odd.data(), odd.size(), As::Piece, k));
        auto fine = Quad(100, 120, 100, 120);
        CHECK_FALSE(Shape::PlaceWide(fine.data(), fine.size(), As::Not, k));
        CHECK_FALSE(Shape::PlaceWide(fine.data(), fine.size(), As::Piece, 0.0f));
        CHECK_FALSE(Shape::PlaceWide(fine.data(), 0, As::Piece, k));
    }
}

TEST_CASE("The reticle in the world is round wherever it is", "[shape]") {
    // A ring one across, facing the camera, `yaw` and `pitch` off the middle, 10 away.
    constexpr float up = 0.62f, across = 0.62f * 2.3333f;
    const auto ring = [](float yaw, float pitch) {
        std::vector<Vertex> v;
        const float sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch),
                    cp = std::cos(pitch);
        for (int i = 0; i < 24; ++i) {
            const float s = std::cos(0.2618f * i), t = std::sin(0.2618f * i);
            const float x = 10 * sy * cp + s * cy - t * sy * sp, y = 10 * sp + t * cp,
                        z = 10 * cy * cp - s * sy - t * cy * sp;
            v.push_back({y / up, -x / across, 0.0f, z});
        }
        return v;
    };
    const auto shape = [](const std::vector<Vertex>& v) { // the longest and the least diameter
        float most = 0.0f, least = 1e9f;
        for (std::size_t i = 0; i < 12; ++i) {
            const Vertex &a = v[i], &b = v[i + 12];
            const float d =
                std::hypot((a.x / a.w - b.x / b.w) * up, (a.y / a.w - b.y / b.w) * across);
            most = std::max(most, d);
            least = std::min(least, d);
        }
        return most / least;
    };
    for (const auto& [yaw, pitch] : {std::pair{0.8f, 0.0f}, {0.7f, 0.3f}, {-0.6f, -0.4f}}) {
        auto v = ring(yaw, pitch);
        CHECK(shape(v) > 1.2f);
        Shape::g_camera.up = up;
        Shape::g_camera.across = across;
        for (const float k : {1.0f, 1.4f, 0.8f}) {
            auto placed = v;
            CHECK(Shape::PlaceWide(placed.data(), placed.size(), As::Reticle, k));
            CHECK(shape(placed) < 1.03f);
            float x = 0, y = 0, x0 = 0, y0 = 0;
            for (std::size_t i = 0; i < v.size(); ++i) {
                x += placed[i].x / placed[i].w / 24, y += placed[i].y / placed[i].w / 24;
                x0 += v[i].x / v[i].w / 24, y0 += v[i].y / v[i].w / 24;
            }
            CHECK(x == Approx(x0).margin(4e-3)); // where it points, to half a pixel of the game's
            CHECK(y == Approx(y0).margin(4e-3));
        }
        Shape::g_camera.up = 0.0f; // the game's own picture
        CHECK_FALSE(Shape::PlaceWide(v.data(), v.size(), As::Reticle, 1.0f));
    }
    auto bar = Quad(4, 40, 10, 40);
    CHECK_FALSE(Shape::PlaceWide(bar.data(), bar.size(), As::Piece, 1.0f));
}

TEST_CASE("The battle's 2D in a picture less wide than the game's", "[shape]") {
    constexpr float k = 0.8f; // 400 x 300
    const auto top = [](const std::vector<Vertex>& v) { return (1.0f - v[0].x) * 120.0f; };
    const auto foot = [](const std::vector<Vertex>& v) { return (1.0f - v[2].x) * 120.0f; };
    const auto placed = [](std::vector<Vertex> v, As as) {
        CHECK(Shape::PlaceWide(v.data(), v.size(), as, k));
        return v;
    };
    const auto bar = placed(Quad(4, 40, 10, 40), As::Piece);
    CHECK(top(bar) == Approx(8.0f)); // of 240, 10 of 300
    CHECK(foot(bar) == Approx(32.0f));
    CHECK(Left(bar) == Approx(4.0f));
    CHECK(Right(bar) == Approx(40.0f));
    const auto words = placed(Quad(60, 360, 200, 230), As::Subtitle);
    CHECK(foot(words) == Approx(240 - 10 * k));
    CHECK(top(words) == Approx(240 - 40 * k));
    const auto counter = placed(Quad(0, 80, 205, 240), As::Piece);
    CHECK(foot(counter) == Approx(240.0f));
    const auto reticle = placed(Quad(180, 212, 100, 132), As::Reticle);
    CHECK(0.5f * (top(reticle) + foot(reticle)) == Approx(116.0f));
    CHECK(foot(reticle) - top(reticle) == Approx(32 * k));
    auto fade = Quad(0, 400, 0, 240);
    CHECK_FALSE(Shape::PlaceWide(fade.data(), fade.size(), As::Piece, k));
}

namespace {

/// Runs the few instructions the view's words are made of.
struct Arm {
    std::map<uint32_t, uint32_t> memory;
    std::array<uint32_t, 16> r{};
    float s0 = 0, s1 = 0;
    bool equal = false;
    float Number(uint32_t at) {
        return std::bit_cast<float>(memory[at]);
    }
    /// From `pc` until it leaves the words; where to.
    std::optional<uint32_t> Run(uint32_t pc) {
        for (int i = 0; i < 40; ++i) {
            if (pc < UprisingVr::GamePatch::kViewWords || pc >= UprisingVr::GamePatch::kWordsEnd) {
                return pc;
            }
            const uint32_t w = memory[pc];
            const uint32_t n = w >> 16 & 15, d = w >> 12 & 15, offset = w & 0xFFF;
            if ((w & 0x0E000000) == 0x0A000000) {
                const bool goes = w >> 28 == 14 || (w >> 28 == 1 && !equal);
                pc = goes ? pc + 8 + (static_cast<int32_t>(w << 8) >> 6) : pc + 4;
                continue;
            }
            if ((w & 0xFFF00000) == 0xE5900000) {
                r[d] = memory[(n == 15 ? pc + 8 : r[n]) + offset];
            } else if ((w & 0xFFF00000) == 0xE5800000) {
                memory[r[n] + offset] = r[d];
            } else if (w == 0xE15C0000) {
                equal = r[12] == r[0];
            } else if (w == 0xE151000C) {
                equal = r[1] == r[12];
            } else if (w == 0xEDDC0A00) {
                s1 = Number(r[12]);
            } else if (w == 0xEE600A20) {
                s1 = s0 * s1;
            } else if (w == 0xEE10CA90) {
                r[12] = std::bit_cast<uint32_t>(s1);
            } else if (w == 0x012FFF1E) {
                if (equal) {
                    return 0;
                }
            } else if (w == 0xE3C1105C) {
                r[1] &= ~0x5Cu;
            } else if (w == 0xEEF40A40) {
                equal = s1 == s0;
            } else {
                return std::nullopt;
            }
            pc += 4;
        }
        return std::nullopt;
    }
};

} // namespace

TEST_CASE("The battle's angle", "[shape]") {
    CHECK(Shape::AngleTimes(1.0f, 1.0f) == 1.0f);
    CHECK(Shape::AngleTimes(1.0f, 2.0f) == 1.0f); // a wide picture shows more at its sides
    const float half = 0.39269908f;
    // 4:3 shows as much across as 5:3.
    CHECK(std::tan(half * Shape::AngleTimes(1.0f, 0.8f)) * 0.8f == Approx(std::tan(half)));
    for (const float zoom : {0.25f, 0.5f, 1.2f}) {
        CHECK(std::tan(half * zoom * Shape::AngleTimes(1.0f, 0.8f)) * 0.8f ==
              Approx(std::tan(half * zoom)).epsilon(0.03));
    }
    CHECK(Shape::AngleTimes(1.5f, 1.0f) > Shape::AngleTimes(1.2f, 1.0f));
    CHECK(Shape::AngleTimes(9.0f, 1.0f) == Shape::AngleTimes(1.5f, 1.0f));

    for (const bool usa : {false, true}) {
        const auto code = Shape::AngleCode(usa);
        REQUIRE(code.branches.size() == 1);
        const uint32_t site = usa ? 0x45DFB8 : 0x45E050, node = 0xE14B88;
        CHECK(code.branches[0].address == site);
        CHECK(code.stubs.back().address < GamePatch::kWordsEnd - 4);
        Arm arm;
        for (const auto& w : code.stubs) {
            CHECK((w.address > Shape::kAngleNumber));
            arm.memory[w.address] = w.value;
        }
        arm.memory[Shape::kAngleNumber] = std::bit_cast<uint32_t>(1.25f);
        const uint32_t start = code.stubs.front().address;
        // Another camera's: the setter goes on as if nothing was.
        arm.r[0] = 0x08001000;
        arm.s0 = arm.s1 = 0.5f;
        CHECK(arm.Run(start) == site + 4);
        CHECK(arm.equal);
        // The scene's: made wider, then its own last two instructions.
        arm.r[0] = node;
        arm.s0 = 0.8f;
        arm.memory[node + 0x3C] = std::bit_cast<uint32_t>(0.8f);
        arm.memory[node + 0x6C] = 0xFF;
        CHECK(arm.Run(start) == site + 24);
        CHECK(arm.Number(node + 0x3C) == Approx(1.0f));
        CHECK(arm.r[1] == 0xA3);
        CHECK(arm.s0 == 0.8f);
        CHECK(arm.Run(start) == 0u); // the same again: nothing to do
    }
}

TEST_CASE("A change of the game's code", "[shape]") {
    using namespace UprisingVr::GamePatch;
    struct Memory final : Words {
        std::map<uint32_t, uint32_t> words;
        int code = 0;
        uint32_t Read(uint32_t at) const override {
            const auto it = words.find(at);
            return it != words.end() ? it->second : 0;
        }
        void Write(uint32_t at, uint32_t value, bool is_code) override {
            words[at] = value;
            code += is_code;
        }
    } memory;
    const auto code = Shape::AngleCode(false);
    const auto& branch = code.branches[0];
    memory.words[branch.address] = branch.game;
    Switch change{&Shape::AngleCode};
    Run run{.process = 1, .start = 1};
    CHECK_FALSE(change.Set(memory, run, false));
    CHECK(memory.code == 0);
    CHECK(change.Set(memory, run, true));
    CHECK(memory.Read(branch.address) == branch.ours);
    const int written = memory.code;
    CHECK(change.Set(memory, run, true));
    CHECK(memory.code == written);
    change.TakeOut(memory); // a save state
    CHECK(memory.Read(branch.address) == branch.game);
    CHECK(change.Set(memory, run, true));
    CHECK(memory.Read(branch.address) == branch.ours);
    memory.words[branch.address] = branch.game; // a loaded state
    run.loads = 1;
    CHECK(change.Set(memory, run, true));
    CHECK(memory.Read(branch.address) == branch.ours);
    CHECK_FALSE(change.Set(memory, run, false));
    CHECK(memory.Read(branch.address) == branch.game);
    memory.words[branch.address] = 0xE320F000; // a code mod's
    run.start = 2;
    CHECK_FALSE(change.Set(memory, run, true));
    CHECK(memory.Read(branch.address) == 0xE320F000);
}

TEST_CASE("How deep the game's kinds of pictures are", "[shape]") {
    using Common::FrameWay::Picture;
    namespace Ui = FrameXr::Kiu::Ui;
    CHECK(Shape::FarApart({.battle = true}) == Shape::kFarBattle);
    CHECK(Shape::FarApart({.battle = true, .page = Common::FrameWay::kPause}) == Shape::kFarBattle);
    CHECK(Shape::FarApart({.page = Ui::kMenuHub}) == Shape::kFarHub);
    CHECK(Shape::FarApart({.page = 14}) == Shape::kFarMenu);
    CHECK(Shape::FarApart({.page = Ui::kMenuTitle, .film = true}) == Shape::kFarBattle);
    CHECK(Shape::FarApart({}) == Shape::kFarBattle); // not known: the most
}

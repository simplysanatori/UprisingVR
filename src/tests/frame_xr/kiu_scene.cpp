// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <map>
#include <string>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_scene.h"

using Catch::Approx;
using namespace FrameXr::Kiu;
namespace KM = VideoCore::KiuMenu;

namespace {

/// The game's memory as the hooks read it: a word not set is not mapped.
struct Memory {
    std::map<uint32_t, uint32_t> words;
    bool Read32(uint32_t addr, uint32_t& value) const {
        const auto it = words.find(addr);
        if (it == words.end()) {
            return false;
        }
        value = it->second;
        return true;
    }
    void To(uint32_t at, uint32_t to) { // a file's pointer
        words[at] = to - at;
    }
    void Text(uint32_t at, const std::string& s) {
        for (std::size_t i = 0; i <= s.size(); ++i) {
            const uint32_t a = at + static_cast<uint32_t>(i);
            words[a & ~3u] |= static_cast<uint32_t>(i < s.size() ? s[i] : 0) << (8 * (a & 3));
        }
    }
};

constexpr uint32_t kSceneAt = 0x14100000, kLayersAt = 0x14101000;

/// A model of one mesh in layer `layer`, everything of it from `at` on.
void Add(Memory& m, uint32_t layer, uint32_t at, const std::string& name, const std::string& node,
         uint32_t vertices) {
    const uint32_t list = at, slots = at + 0x40, model = at + 0x100, file = at + 0x400;
    m.words[kLayersAt + layer * Scene::kLayerSize + 4] = list;
    m.words[list + 0x18] = slots;
    m.words[list + 0x1C] = slots + 4;
    m.words[slots] = model;
    m.words[model + 8] = file;
    m.words[file + 4] = Scene::kCmdl;
    m.To(file + 0xC, file + 0x200);
    m.Text(file + 0x200, name);
    m.words[file + 0xB4] = 1;
    m.To(file + 0xB8, file + 0x240);
    m.To(file + 0x240, file + 0x280); // the mesh
    m.words[file + 0x280 + 0x18] = 0;
    m.words[file + 0x280 + 0x24] = 1; // shown, node 0
    m.words[file + 0xC4] = 1;
    m.To(file + 0xC8, file + 0x2C0);
    m.To(file + 0x2C0, file + 0x300); // the shape
    m.To(file + 0x33C, file + 0x340);
    m.To(file + 0x340, file + 0x380); // its vertices
    m.words[file + 0x380 + 0x1C] = vertices;
    m.To(file + 0xD0, file + 0x3C0);
    m.words[file + 0x3C0 + 8] = 1;
    m.To(file + 0x3C0 + 0x24, file + 0x3F0);
    m.Text(file + 0x3F0, node);
}

Memory Menu() {
    Memory m;
    m.words = {{Scene::kScene, kSceneAt},
               {kSceneAt + Scene::kName, Scene::kNameA},
               {kSceneAt + Scene::kName + 4, Scene::kNameB},
               {kSceneAt + Scene::kLayers, kLayersAt}};
    Add(m, 0xC, 0x14110000, "Bag", "heart", 0x14ABCDEF & ~3u);
    Add(m, 0xF, 0x14120000, "Button", "base", 0x1F090000);
    return m;
}

} // namespace

TEST_CASE("Kid Icarus menus: the scene's models by name, screen and vertices", "[frame_xr][kiu]") {
    const Memory m = Menu();
    Scene::Watch watch;
    REQUIRE(watch.Update(m));
    const Scene::Models want{{true, "Bag", {{0x20ABCDEC, "heart"}}},
                             {false, "Button", {{0x18090000, "base"}}}};
    CHECK(watch.Now() == want);
    CHECK_FALSE(watch.Update(m)); // read once

    Memory unnamed = m; // a node without a name: its number
    unnamed.words[0x14120400 + 0xD0] = 0;
    Scene::Watch other;
    REQUIRE(other.Update(unnamed));
    CHECK(other.Now()[1].meshes == std::vector<Scene::Mesh>{{0x18090000, "@0"}});

    Memory loading = m; // its vertices aren't there yet
    loading.words[0x14120400 + 0x380 + 0x1C] = 0;
    CHECK(watch.Update(loading));
    CHECK(watch.Now()[1].meshes.empty());
    CHECK(watch.Update(m));
}

TEST_CASE("Kid Icarus menus: no scene, or something else there, is no model", "[frame_xr][kiu]") {
    CHECK(Scene::List(Memory{}).empty());
    Memory m = Menu();
    m.words[kSceneAt + Scene::kName] = 0;
    CHECK(Scene::List(m).empty());
    m = Menu();
    m.words[0x14120000 + 0x1C] = 0xFFFFFFFF; // a list without an end
    CHECK(Scene::List(m).size() == 1);
    m = Menu();
    m.words[0x14120400 + 4] = 0x12345678; // not a model's file
    CHECK(Scene::List(m).size() == 1);
}

TEST_CASE("Kid Icarus menus: what the game has outlined in the hub", "[frame_xr][kiu]") {
    constexpr uint32_t kTasks = 0xF2F5FC, kOther = 0x14001000, kHome = 0x14002000;
    constexpr uint32_t kObject = 0x14003000;
    Memory m;
    m.words = {{kTasks + 4, kOther + 0x34}, // another task first, nothing in it
               {kOther + 0x34, kOther + 0x28},
               {kOther + 0x38, kHome + 0x34},
               {kOther + 0x54, kOther + 0x50},
               {kHome + 0x34, kHome + 0x28},
               {kHome + 0x38, kTasks},
               {kHome + 0x54, 0x14004004}, // another object first
               {0x14004004, 0x14004000},
               {0x14004000, 0xCF0000},
               {0x14004008, kObject + 4},
               {kObject + 4, kObject},
               {kObject + 8, kHome + 0x50},
               {kObject, 0xCFC470},
               {kObject + 0x5C, 0x79BCE02D},
               {kObject + 0x150, 0},
               {kObject + 0x144, 0}};
    CHECK(Scene::Outlined(m, 3) == 0x79BCE02D);
    CHECK(Scene::Outlined(m, 4) == 0); // not that menu's
    m.words[kObject] = 0xCFC3D0;       // USA
    CHECK(Scene::Outlined(m, 3) == 0x79BCE02D);
    m.words[kObject + 0x150] = 1; // on its way to another
    CHECK(Scene::Outlined(m, 3) == 0);
    m.words[kObject + 0x150] = 0;
    m.words[kObject + 0x144] = 1; // the guide's
    CHECK(Scene::Outlined(m, 3) == 0);
    m.words[kObject] = 0xCEE238; // the page after a fall counts its lines
    m.words[kObject + 0x630] = 0x1403B601;
    m.words[kObject + 0x24C] = 8;
    CHECK(Scene::Outlined(m, 51) == 2);
    m.words[kObject + 0x24C] = 7; // they aren't up yet
    CHECK(Scene::Outlined(m, 51) == 0);
    m.words[kObject] = 0xCEC358; // Gear, as it comes in
    m.words[kObject + 0x2E4] = 0xA754BFE8;
    m.words[kObject + 0x374] = 0x40F7BE50;
    m.words[kObject + 0x384] = 0;
    CHECK(Scene::Outlined(m, 14) == 0);
    m.words[kObject + 0x384] = 1;
    m.words[kObject + 0x374] = 0x40F7BE58;
    CHECK(Scene::Outlined(m, 14) == 0);
    m.words[kObject + 0x374] = 0x40F7BE50;
    CHECK(Scene::Outlined(m, 14) == 0xA754BFE8);
    m.words[kObject] = 0;
    CHECK(Scene::Outlined(m, 3) == 0);
    m.words[kObject + 8] = 0x14004004; // round and round
    m.words[kHome + 0x38] = kOther + 0x34;
    CHECK(Scene::Outlined(m, 3) == 0);
}

TEST_CASE("Kid Icarus menus: the row marked behind a pause's Options", "[frame_xr][kiu]") {
    constexpr uint32_t kUi = 0x1414C6C0, kOne = 0x3F800000;
    Memory m;
    CHECK(Scene::PauseRow(m) == 0);
    m.words = {{0xEE31D8, kUi},
               {kUi + 0x2AB8, 1},
               {kUi + 0x2AB4, 0},
               {kUi + 0x2B28, 0},
               {kUi + 0x2B34, 0}};
    CHECK(Scene::PauseRow(m) == 0); // Retreat: the list isn't there
    m.words[kUi + 0x2B34] = 0x3F000000;
    CHECK(Scene::PauseRow(m) == 0); // it comes
    m.words[kUi + 0x2B34] = kOne;
    CHECK(Scene::PauseRow(m) == 2); // Control Configuration
    m.words[kUi + 0x2AB8] = 0;
    CHECK(Scene::PauseRow(m) == 1); // the way back
    m.words[kUi + 0x2AB8] = 0xFFFFFFFF;
    CHECK(Scene::PauseRow(m) == 0);
    m.words[kUi + 0x2AB8] = 4;
    CHECK(Scene::PauseRow(m) == 5);
    m.words[kUi + 0x2AB4] = 7; // Volume comes
    CHECK(Scene::PauseRow(m) == 0);
    m.words[kUi + 0x2AB4] = 0;
    m.words[kUi + 0x2B28] = 7; // and goes
    CHECK(Scene::PauseRow(m) == 0);
    // In a room the list has a number of its own.
    m.words[kUi + 0x2AB8] = 3; // Display
    m.words[kUi + 0x2AB4] = m.words[kUi + 0x2B28] = 2;
    CHECK(Scene::PauseRow(m) == 0);
    CHECK(Scene::PauseRow(m, Scene::kRoomPauseList) == 4);
    m.words[kUi + 0x2AB4] = 6; // Reticle/Camera comes
    CHECK(Scene::PauseRow(m, Scene::kRoomPauseList) == 0);
}

TEST_CASE("Kid Icarus menus: a vertex goes where its part is put", "[frame_xr][kiu]") {
    const KM::Place place{0.5f, {100, 40}};
    for (const float w : {1.0f, 40.0f}) { // flat, and in perspective
        const KM::Clip c{0.5f * w, -0.25f * w, w};
        const KM::Point from = KM::PixelOf(c, KM::kBottomWide);
        CHECK(from.x == Approx(200)); // a quarter right of the middle
        CHECK(from.y == Approx(60));
        const KM::Point to =
            KM::PixelOf(KM::Put(c, place, KM::kBottomWide, 1.4f), KM::kTopWide * 1.4f);
        CHECK(to.x == Approx(200));
        CHECK(to.y == Approx(70));
        CHECK(place.From(to).x == Approx(from.x).margin(1e-3));
        CHECK(place.From(to).y == Approx(from.y).margin(1e-3));
    }
}

TEST_CASE("Kid Icarus menus: a triangle is cut to a box, its corners round", "[frame_xr][kiu]") {
    const auto at = [](KM::Point p) { return p; };
    const auto mix = [](KM::Point a, KM::Point b, float t) {
        return KM::Point{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    };
    const auto area = [&](const KM::Box& box, float round) {
        const auto outline = KM::Outline(box, round);
        const KM::Point quad[6]{{0, 0}, {100, 0}, {0, 50}, {100, 0}, {100, 50}, {0, 50}};
        float sum = 0;
        for (int i = 0; i < 6; i += 3) {
            const auto t = KM::Cut(&quad[i], outline, at, mix);
            for (std::size_t k = 0; k + 3 <= t.size(); k += 3) {
                sum += 0.5f * std::abs((t[k + 1].x - t[k].x) * (t[k + 2].y - t[k].y) -
                                       (t[k + 2].x - t[k].x) * (t[k + 1].y - t[k].y));
                for (std::size_t v = k; v < k + 3; ++v) {
                    CHECK(t[v].x >= box.x0 - 0.01f);
                    CHECK(t[v].y <= box.y1 + 0.01f);
                }
            }
        }
        return sum;
    };
    CHECK(area({10, 10, 90, 40}, 0) == Approx(80 * 30));
    CHECK(area({-5, -5, 200, 200}, 0) == Approx(100 * 50)); // all of it is in
    CHECK(area({200, 0, 300, 50}, 0) == 0.0f);
    CHECK(area({10, 10, 90, 40}, 8) == Approx(80 * 30 - 0.8584f * 64).epsilon(0.002));
}

TEST_CASE("Kid Icarus menus: a point is on the part drawn last there", "[frame_xr][kiu]") {
    KM::Table t;
    t.parts = {{{}, true, true, 1}, {{}, true, true, 2}, {{}, false, false}};
    const std::vector<KM::Shape> shapes{{0, {{0, 0}, {100, 0}, {0, 100}}},
                                        {1, {{0, 100}, {20, 0}, {0, 0}}}, // the other way round
                                        {2, {{0, 0}, {100, 0}, {0, 100}}}};
    KM::Point p{2, 10};
    CHECK(KM::PartAt(t, shapes, p) == 1); // not the last: that isn't to be touched
    CHECK(p == KM::Point{2, 10});
    p = {60, 10};
    CHECK(KM::PartAt(t, shapes, p) == 0);
    p = {80, 80}; // in its box, in none of its triangles: to the nearest one
    CHECK(KM::PartAt(t, shapes, p) == 0);
    CHECK(KM::Inside(shapes[0], p));
    p = {120, 80};
    CHECK(KM::PartAt(t, shapes, p) == KM::kLeave);
}

TEST_CASE("Kid Icarus menus: a draw's part by its vertices", "[frame_xr][kiu]") {
    KM::Side side;
    side.meshes = {{0x300, 1}, {0x100, KM::kDrop}, {0x200, 0}};
    side.Sort();
    CHECK(side.PartOf(0x100) == KM::kDrop);
    CHECK(side.PartOf(0x200) == 0);
    CHECK(side.PartOf(0x300) == 1);
    CHECK(side.Knows(0x300));
    CHECK_FALSE(side.Knows(0x280));
    CHECK(side.PartOf(0x280) == KM::kLeave);
}

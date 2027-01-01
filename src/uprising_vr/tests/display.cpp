// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "common/settings.h"
#include "core/frontend/window_view.h"
#include "uprising_vr/display/rows.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/display/webcam_list.h"
#include "uprising_vr/one_screen/menus/pages.h"
#include "uprising_vr/one_screen/shape/picture_shape.h"
#include "uprising_vr/one_screen/ways/way_values.h"

using Catch::Approx;
using Layout::EyesShown;
using Layout::WindowView;
using namespace UprisingVr;

namespace {

/// Puts back what the tests change.
struct Restored {
    Ways::Values before = Ways::Current();
    ~Restored() {
        Ways::Apply(before);
        Display::SetCalls({});
    }
};

const FrameXr::Menu::AppRow& RowOf(const std::vector<FrameXr::Menu::AppRow>& rows,
                                   const std::string& label) {
    for (const auto& row : rows) {
        if (row.label == label) {
            return row;
        }
    }
    FAIL("no row " << label);
    return rows.front();
}

} // namespace

TEST_CASE("A turned picture's corners in the window", "[display]") {
    // The picture's top left, and a point a quarter across its top.
    const auto at = [](u8 turns, float u, float v) {
        return Layout::PlaceOf({.turns = turns}, 0).At(u, v);
    };
    CHECK(at(0, 0.0f, 0.0f) == std::pair{0.0f, 0.0f});
    CHECK(at(1, 0.0f, 0.0f) == std::pair{1.0f, 0.0f}); // clockwise: its top is at the right
    CHECK(at(2, 0.0f, 0.0f) == std::pair{1.0f, 1.0f});
    CHECK(at(3, 0.0f, 0.0f) == std::pair{0.0f, 1.0f});
    CHECK(at(1, 0.25f, 0.0f) == std::pair{1.0f, 0.25f});
    CHECK(at(3, 0.25f, 0.0f) == std::pair{0.0f, 0.75f});
    CHECK(Layout::PictureSize({.turns = 1}, 1600, 900) == std::pair{900u, 1600u});
    CHECK(Layout::PictureSize({.turns = 2}, 1600, 900) == std::pair{1600u, 900u});
}

TEST_CASE("Each eye's picture in the window", "[display]") {
    CHECK(Layout::PictureSize({.eyes = EyesShown::Beside}, 1600, 900) == std::pair{800u, 900u});
    CHECK(Layout::PictureSize({.eyes = EyesShown::BesideHalf}, 1600, 900) ==
          std::pair{1600u, 900u});
    CHECK(Layout::PictureSize({.eyes = EyesShown::Above}, 1600, 900) == std::pair{1600u, 450u});
    CHECK(Layout::PictureSize({.eyes = EyesShown::Beside, .turns = 1}, 1600, 900) ==
          std::pair{900u, 800u});
    CHECK(Layout::PlaceOf({.eyes = EyesShown::Beside}, 1).At(0.0f, 0.0f) == std::pair{0.5f, 0.0f});
    CHECK(Layout::PlaceOf({.eyes = EyesShown::Above}, 1).At(1.0f, 1.0f) == std::pair{1.0f, 1.0f});
    CHECK(Layout::PlaceOf({.eyes = EyesShown::RedCyan}, 0).At(1.0f, 1.0f) == std::pair{1.0f, 1.0f});
    CHECK(Layout::EyeOf({.eyes = EyesShown::Rows}, 0) == 0);
    CHECK(Layout::EyeOf({.eyes = EyesShown::Rows, .swap_eyes = true}, 0) == 1);
    CHECK(Layout::EyeOf({.swap_eyes = true}, 0) == 0); // one eye has none to swap
}

TEST_CASE("The mouse finds the picture's point in every view", "[display]") {
    for (int eyes = 0; eyes < static_cast<int>(EyesShown::Count); ++eyes) {
        for (u8 turns = 0; turns < 4; ++turns) {
            const WindowView view{.eyes = static_cast<EyesShown>(eyes), .turns = turns};
            const auto [w, h] = Layout::PictureSize(view, 1600, 900);
            for (int place = 0; place < view.Places(); ++place) {
                INFO("eyes " << eyes << ", turns " << int(turns) << ", place " << place);
                const auto at = Layout::PlaceOf(view, place).At(0.2f, 0.7f);
                const auto back =
                    Layout::InPicture(view, at.first * 1600.0f, at.second * 900.0f, 1600, 900);
                CHECK(back.first == Approx(0.2f * w).margin(0.01));
                CHECK(back.second == Approx(0.7f * h).margin(0.01));
            }
        }
    }
}

TEST_CASE("Integer Scaling in our own layouts", "[display]") {
    const Restored restored;
    Settings::values.use_integer_scaling.SetValue(true);
    const auto battle = Shape::Battle(1920, 1080, 16.0f / 9.0f, false);
    CHECK(battle.top_screen.GetHeight() == 960);
    CHECK(battle.top_screen.GetWidth() == 1707);
    CHECK(battle.top_screen.top == 60);
    CHECK(battle.bottom_screen.GetHeight() == 240); // 324 without
    CHECK(battle.bottom_screen.GetWidth() == 320);
    const auto small = Shape::Battle(380, 228, Shape::kGame, false);
    CHECK(small.top_screen.GetHeight() == 228); // not even once: as large as fits
    const auto both = Menus::BothScreens(1920, 1080);
    CHECK(both.top_screen.GetHeight() == 480);
    CHECK(both.top_screen.GetWidth() == 800);
    CHECK(both.bottom_screen.GetWidth() == 640);
    Settings::values.use_integer_scaling.SetValue(false);
    CHECK(Shape::Battle(1920, 1080, 16.0f / 9.0f, false).top_screen.GetHeight() == 1080);
}

TEST_CASE("The arrangements of both screens", "[display]") {
    using Display::Arrange;
    using Display::Screens;
    CHECK_FALSE(Arrange(Screens::Corner, 1600, 900, false));
    for (const Screens s : {Screens::Large, Screens::Beside, Screens::Stacked, Screens::Hybrid}) {
        const auto l = Arrange(s, 1600, 900, false);
        INFO("layout " << static_cast<int>(s));
        REQUIRE(l);
        CHECK((l->top_screen_enabled && l->bottom_screen_enabled && l->is_rotated));
        CHECK(l->additional_screen_enabled == (s == Screens::Hybrid));
        CHECK(l->top_screen.right <= 1600);
        CHECK(l->bottom_screen.bottom <= 900);
    }
    CHECK(Arrange(Screens::Beside, 1600, 900, false)->top_screen.GetHeight() ==
          Arrange(Screens::Beside, 1600, 900, false)->bottom_screen.GetHeight());
    const auto stacked = Arrange(Screens::Stacked, 1600, 900, false);
    CHECK(stacked->bottom_screen.top >= stacked->top_screen.bottom);
    const auto one = Arrange(Screens::BottomOnly, 1600, 900, false);
    CHECK_FALSE(one->top_screen_enabled);
    CHECK(one->bottom_screen_enabled);
    const auto apart = Arrange(Screens::SeparateWindows, 1600, 900, false);
    CHECK(apart->top_screen_enabled);
    CHECK_FALSE(apart->bottom_screen_enabled);
}

TEST_CASE("Separate Windows only where there can be two, and once there are", "[display]") {
    using namespace Display;
    CHECK(OneWindowOnly("gamescope", nullptr));      // Game Mode
    CHECK(OneWindowOnly("Hyprland", "gamescope-0")); // gamescope in a desktop
    CHECK_FALSE(OneWindowOnly("KDE", nullptr));
    CHECK_FALSE(OneWindowOnly(nullptr, ""));
    constexpr auto kApart = static_cast<uint32_t>(Screens::SeparateWindows);
    CHECK(Possible(kApart, false) == Screens::SeparateWindows);
    CHECK(Possible(kApart, true) == Screens::Corner);
    CHECK(Possible(static_cast<uint32_t>(Screens::BottomOnly), true) == Screens::BottomOnly);
    CHECK(Possible(99, false) == Screens::Corner);
    CHECK(InGamesWindow(Screens::SeparateWindows, false) == Screens::Corner);
    CHECK(InGamesWindow(Screens::SeparateWindows, true) == Screens::SeparateWindows);
    CHECK(InGamesWindow(Screens::Stacked, false) == Screens::Stacked);
}

TEST_CASE("A new player's window is 16:9 wherever there is room", "[display]") {
    using Size = std::pair<int, int>;
    const auto first = [](int w, int h) { return Layout::FirstWindow(w, h, 960, 720); };
    CHECK(first(3840, 2160) == Size{2560, 1440});
    CHECK(first(1920, 1080) == Size{1280, 720});
    CHECK(first(1920, 1040) == Size{1280, 720}); // under a taskbar
    CHECK(first(1536, 864) == Size{1280, 720});  // a 1080p screen at 125 %
    CHECK(first(1366, 768) == Size{1280, 720});
    CHECK(first(1280, 720) == Size{1280, 720}); // at 150 %
    CHECK(first(1280, 680) == Size{1208, 680});
    CHECK(first(1080, 1920) == Size{1080, 720}); // on its side: as wide as there is
    CHECK(first(800, 600) == Size{800, 600});
}

TEST_CASE("The webcams there are", "[display]") {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "uprising-vr-test-webcams";
    fs::remove_all(root);
    const auto put = [](const fs::path& file, const std::string& text) {
        fs::create_directories(file.parent_path());
        std::ofstream(file) << text;
    };
    const auto device = [&](int i, const std::string& name, int index, const char* can) {
        const fs::path at = root / "sys" / ("video" + std::to_string(i));
        put(at / "name", name + "\n");
        put(at / "index", std::to_string(index) + "\n");
        put(at / "dev", "81:" + std::to_string(i) + "\n");
        if (can) {
            put(root / "udev" / ("c81:" + std::to_string(i)),
                std::string("I:1\nE:ID_V4L_CAPABILITIES=") + can + "\n");
        }
    };
    const auto now = [&] {
        return Display::WebcamsIn((root / "sys").string(), (root / "udev").string());
    };
    CHECK(now().empty());
    device(0, "Loopback", 0, ":video_output:");
    device(2, "Cam", 0, ":capture:");
    device(3, "Cam", 1, ":");
    device(10, "Cam", 0, ":capture:");
    device(4, "Other", 0, nullptr); // udev says nothing
    device(5, "Other", 1, nullptr);
    CHECK(now() == std::vector<Display::WebcamAt>{{"Cam", 2}, {"Other", 4}, {"Cam 2", 10}});
    fs::remove_all(root);
}

TEST_CASE("Flat's rows and their values", "[display]") {
    const Restored restored;
    Ways::Apply(Ways::Defaults(Ways::Way::Window));
    static int changed;
    changed = 0;
    Display::SetCalls({.changed = [] { ++changed; }});
    auto rows = Display::Rows3d();
    CHECK(std::string{rows[1].label} == "3D Depth"); // under the heading, first in Graphics
    // Both screens have a 3D Depth, the big one with a 3D switch over it.
    CHECK(std::string{rows[2].label} == "3D");
    CHECK(std::string{rows[3].label} == "3D Depth");
    const std::set<std::string> big_too{"Stereoscopic 3D", "Picture"};
    const std::vector<FrameXr::Menu::AppRow> big(rows.begin() + 2, rows.begin() + 4);
    rows.erase(rows.begin() + 2, rows.begin() + 4);
    for (const auto& row : big) {
        FrameXr::Menu::MenuModel m;
        for (const auto way : {Ways::Way::AngelsAim, Ways::Way::BigScreen, Ways::Way::Window}) {
            m.core.way = way;
            CHECK(row.shown(m) == (way == Ways::Way::BigScreen));
        }
    }
    for (const auto& row : Display::Rows()) {
        rows.push_back(row);
    }
    static const std::vector<std::string> webcams{"One", "Two"};
    const auto calls = [](Display::Camera (*camera)()) {
        Display::SetCalls({.changed = [] { ++changed; },
                           .camera = camera,
                           .webcams = []() -> const auto& { return webcams; }});
    };

    // Only in Flat, but for the game's camera, each with a place of its own.
    std::set<FrameXr::Menu::Id> ids;
    for (const auto& row : rows) {
        INFO(row.label);
        ids.insert(row.id);
        FrameXr::Menu::MenuModel m;
        m.kiu_battle_screens = 1;
        const bool webcam = std::string{row.label} == "Webcam";
        calls(webcam ? [] { return Display::Camera::Webcam; }
                     : [] { return Display::Camera::Picture; });
        m.core.way = Ways::Way::Window;
        CHECK(row.shown(m));
        m.core.way = Ways::Way::AngelsAim;
        CHECK_FALSE(row.shown(m));
        m.core.way = Ways::Way::BigScreen;
        CHECK(row.shown(m) == (row.section == FrameXr::Menu::SettingsSection::General ||
                               big_too.contains(row.label)));
    }
    CHECK(ids.size() == rows.size());
    Display::SetCalls({.changed = [] { ++changed; }});

    // As it was without them.
    CHECK(RowOf(rows, "V-Sync").get() == 1);
    CHECK(RowOf(rows, "Integer Scaling").get() == 0);
    CHECK(RowOf(rows, "Camera").get() == 0);
    CHECK(RowOf(rows, "Picture Filter").get() == 0);
    CHECK(Display::ViewNow(Settings::values.factor_3d.GetValue()).Plain());

    // 3D Depth turns it on and off, the rest waits for that.
    const auto& depth = RowOf(rows, "3D Depth");
    const auto& eyes = RowOf(rows, "Stereoscopic 3D Mode");
    const auto& swap = RowOf(rows, "Swap Eyes");
    const auto view = [] { return Display::ViewNow(Settings::values.factor_3d.GetValue()); };
    CHECK(depth.why_not == nullptr);
    CHECK(depth.text(0.0f) == "Off");
    CHECK_FALSE(eyes.why_not().empty());
    CHECK_FALSE(swap.why_not().empty());
    depth.set(30);
    CHECK(eyes.why_not().empty());
    CHECK(swap.why_not().empty());
    CHECK(view().eyes == EyesShown::Beside);
    const std::vector<EyesShown> order{EyesShown::Beside,  EyesShown::BesideHalf,
                                       EyesShown::Above,   EyesShown::AboveHalf,
                                       EyesShown::RedCyan, EyesShown::Rows};
    REQUIRE(eyes.options.size() == order.size());
    for (std::size_t i = order.size(); i-- > 0;) {
        eyes.set(static_cast<int>(i));
        CHECK(eyes.get() == static_cast<int>(i));
        CHECK(view().eyes == order[i]);
    }
    depth.set(0);
    CHECK(view().Plain());
    depth.set(30);
    CHECK(view().eyes == EyesShown::Beside);

    // The filter is Azahar's setting and one of ours.
    const auto& filter = RowOf(rows, "Picture Filter");
    for (const int i : {2, 1, 0}) {
        filter.set(i);
        CHECK(filter.get() == i);
        CHECK(Settings::values.filter_mode.GetValue() == (i != 2));
        CHECK(view().sharp == (i == 1));
    }

    calls([] { return Display::Camera::Webcam; });
    const auto& webcam = RowOf(rows, "Webcam");
    CHECK(webcam.get() == 0);
    webcam.set(1);
    CHECK(webcam.get() == 1);
    CHECK(Display::Webcam() == "Two");

    RowOf(rows, "Rotation").set(3);
    CHECK(view().turns == 3);
    CHECK(changed == 13);

    // Kept as the way's own, and gone in another.
    const auto kept = Ways::Current();
    CHECK(kept.at("flat_3d") == "1");
    CHECK(kept.at("flat_turns") == "3");
    Ways::Apply(Ways::Defaults(Ways::Way::BigScreen));
    CHECK(view().turns == 0);
    CHECK(Display::Webcam().empty());
    Ways::Apply(kept);
    CHECK(view().eyes == EyesShown::Beside);
    CHECK(Ways::Current().at("flat_webcam") == "Two");
    // No such thing.
    for (const char* eyes_kept : {"99", "0"}) {
        Ways::Apply({{"flat_3d", eyes_kept}, {"flat_turns", "7"}, {"flat_screens", "-1"}});
    }
    CHECK(Ways::Current() == kept);
}

TEST_CASE("Big Screen's 3D goes off and comes back as deep as it was", "[display]") {
    const Restored restored;
    Ways::Apply(Ways::Defaults(Ways::Way::BigScreen));
    Display::SetCalls({});
    const auto rows = Display::Rows3d();
    const auto& on = rows[2];
    const auto& depth = rows[3];
    const auto now = [] { return Settings::values.factor_3d.GetValue(); };
    CHECK(on.get() == 1);
    CHECK(depth.why_not().empty());
    depth.set(70);
    CHECK(now() == 70);
    on.set(1);
    CHECK(now() == 70);

    on.set(0);
    CHECK(now() == 0); // Off is 3D Depth at 0 and nothing else
    CHECK(on.get() == 0);
    CHECK(depth.get() == 70); // still says what comes back
    CHECK_FALSE(depth.why_not().empty());
    CHECK_FALSE(Display::Needs3dOn().empty());
    depth.set(30); // greyed: nothing
    CHECK(now() == 0);
    CHECK(depth.get() == 70);

    // Kept with the way, off as well.
    const auto kept = Ways::Current();
    Ways::Apply(Ways::Defaults(Ways::Way::AngelsAim));
    CHECK(now() == 100);
    Ways::Apply(kept);
    CHECK(on.get() == 0);
    on.set(1);
    CHECK(now() == 70);
    CHECK(Display::Needs3dOn().empty());
    depth.set(0); // its own switch does that
    CHECK(now() == Display::kDepthLeast);

    // One from before the switch: 0 without a kept value.
    auto before = kept;
    before.erase("depth_3d_kept");
    Ways::Apply(Ways::Defaults(Ways::Way::BigScreen));
    Ways::Apply(before);
    on.set(1);
    CHECK(now() == Display::kDepthStart);
}

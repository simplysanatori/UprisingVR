// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <utility>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "common/settings.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/ways/ways.h"

using namespace UprisingVr::Ways;
namespace FrameWay = Common::FrameWay;

namespace {

/// The settings in the table as they were, whatever the test did.
struct KeepSettings {
    Values before = Current();
    ~KeepSettings() {
        Apply(before);
    }
};

struct TempFile {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "uprising-vr-ways-test";
    TempFile() {
        std::filesystem::remove_all(dir);
    }
    ~TempFile() {
        std::filesystem::remove_all(dir);
    }
    std::string Path() const {
        return (dir / "config" / "ways.ini").string();
    }
};

} // namespace

TEST_CASE("Which way it is", "[ways]") {
    CHECK(WayOf({.vr = false, .immersive_mode = 0}) == Way::Window);
    CHECK(WayOf({.vr = false, .immersive_mode = 4}) == Way::Window);
    CHECK(WayOf({.vr = true, .immersive_mode = 4}) == Way::AngelsAim);
    CHECK(WayOf({.vr = true, .immersive_mode = 0}) == Way::BigScreen);
    CHECK(WayOf({.vr = true, .immersive_mode = 3}) == Way::None);
    CHECK(PolicyOf(Way::BigScreen).aims);
    CHECK(PolicyOf(Way::BigScreen).turns);
    CHECK(PolicyOf(Way::Window).aims);
    CHECK(PolicyOf(Way::Window).turns);
    CHECK_FALSE(PolicyOf(Way::AngelsAim).aims); // first person has its own
    for (const Way way : kWays) {
        CHECK(FromName(Name(way)) == way);
    }
    CHECK(FromName("Other") == Way::None);
}

TEST_CASE("Angel's Aim rests in a room's battle", "[ways]") {
    using Do = Rest::Do;
    Rest rest;
    CHECK(rest.Update(false, Way::AngelsAim) == Do::Nothing); // a chapter
    CHECK(rest.Update(true, Way::AngelsAim) == Do::Begin);
    CHECK(rest.Update(true, Way::BigScreen) == Do::Nothing);
    CHECK(rest.Update(true, Way::Window) == Do::Nothing); // the headset is off for a while
    CHECK(rest.Update(true, Way::BigScreen) == Do::Nothing);
    CHECK(rest.Update(false, Way::BigScreen) == Do::End); // the result
    CHECK(rest.Update(false, Way::AngelsAim) == Do::Nothing);
    // Picked there again it still rests; the big screen picked there stays.
    CHECK(rest.Update(true, Way::AngelsAim) == Do::Begin);
    CHECK(rest.Update(true, Way::AngelsAim) == Do::Begin);
    CHECK(rest.Drop());
    CHECK(rest.Update(false, Way::BigScreen) == Do::Nothing);
    CHECK_FALSE(rest.Drop());
    // Who plays on the big screen or in the window has nothing that rests.
    CHECK(rest.Update(true, Way::Window) == Do::Nothing);
    CHECK(rest.Update(false, Way::Window) == Do::Nothing);
}

TEST_CASE("The ways' file", "[ways]") {
    Store store;
    store.last = Way::BigScreen;
    store.ways[Way::AngelsAim] = {{"factor_3d", "100"}, {"vr_gyro_sensitivity", "1.25"}};
    store.ways[Way::BigScreen] = {{"factor_3d", "35"}};
    CHECK(Read(Write(store)) == store);
    CHECK_FALSE(Read(""));
    CHECK_FALSE(Read("last=Window\nfactor_3d=1\n"));
    const auto odd = Read("last=Window\r\n[Elsewhere]\nfactor_3d=9\n[Window]\n# note\nrubbish\n"
                          " factor_3d = 7 \r\n");
    REQUIRE(odd);
    CHECK(odd->last == Way::Window);
    CHECK(odd->ways.size() == 1);
    CHECK(odd->ways.at(Way::Window).at("factor_3d") == "7");
}

TEST_CASE("Power Menu has the Powers switch's Off", "[ways]") {
    const auto read = Read("last=Window\n[AngelsAim]\npowers=1\n[BigScreen]\npowers=1\n"
                           "[Window]\npowers=0\nspecial_attack=1\n");
    REQUIRE(read);
    CHECK(read->ways.at(Way::Window) == Values{{"power_menu", "0"}, {"special_attack", "1"}});
    CHECK(read->ways.at(Way::BigScreen) == Values{{"power_menu", "1"}});
    // Its own value counts once it has one.
    CHECK(Read("[Window]\npower_menu=3\npowers=0\n")->ways.at(Way::Window) ==
          Values{{"power_menu", "3"}});

    KeepSettings keep;
    TempFile file;
    std::filesystem::create_directories(file.dir / "config");
    std::ofstream(file.Path()) << Write(*read);
    auto& v = Settings::values;
    v.vr_kiu_power_menu.SetValue(4); // Angel's Aim's stays what it is
    Keeper k;
    k.Open(file.Path());
    namespace Hud = UprisingVr::Hud;
    CHECK(k.Update(Way::Window, 1) == Change::Start);
    CHECK(Hud::g_power_menu.load() == 0);
    CHECK(k.Update(Way::BigScreen, 1) == Change::Way);
    CHECK(Hud::g_power_menu.load() == 1);
    CHECK(Hud::g_power_opacity.load() == 100);
    Hud::g_power_menu.store(3);
    Hud::g_power_across.store(-25);
    CHECK(k.Update(Way::Window, 1) == Change::Way);
    CHECK(Hud::g_power_menu.load() == 0);
    CHECK(Hud::g_power_across.load() == 0);
    CHECK(k.Update(Way::BigScreen, 1) == Change::Way);
    CHECK(Hud::g_power_menu.load() == 3);
    CHECK(Hud::g_power_across.load() == -25);
    CHECK(v.vr_kiu_power_menu.GetValue() == 4);
    CHECK(
        Apply({{"power_menu", "4"}, {"power_menu_across", "101"}, {"power_menu_opacity", "10"}}) ==
        0);
    Apply(Defaults(Way::Window));
}

TEST_CASE("Values that can't be taken are left out", "[ways]") {
    KeepSettings keep;
    auto& v = Settings::values;
    v.factor_3d.SetValue(40);
    v.vr_gyro_sensitivity.SetValue(1.5f);
    CHECK(Apply({{"factor_3d", "much"}, {"vr_gyro_sensitivity", "nan"}, {"none_such", "1"}}) == 0);
    CHECK(v.factor_3d.GetValue() == 40);
    CHECK(v.vr_gyro_sensitivity.GetValue() == 1.5f);
    CHECK(Apply({{"factor_3d", "60"}, {"vr_gyro_sensitivity", "1.5"}}) == 1);
    CHECK(v.factor_3d.GetValue() == 60);
}

TEST_CASE("Each way keeps its values", "[ways]") {
    KeepSettings keep;
    TempFile file;
    auto& v = Settings::values;
    Apply(Defaults(Way::AngelsAim));
    v.factor_3d.SetValue(80); // the player's own from before there were ways
    v.vr_kiu_reticle_size.SetValue(45);
    {
        Keeper k;
        k.Open(file.Path());
        // The first start is in the window: what is set is Angel's Aim's.
        CHECK(k.Update(Way::Window, 1) == Change::Start);
        CHECK(k.Now() == Way::Window);
        CHECK(v.vr_kiu_reticle_size.GetValue() == 100);
        CHECK(k.Copy().ways.at(Way::AngelsAim).at("factor_3d") == "80");
        CHECK(k.Update(Way::Window, 1) == Change::None);

        v.vr_kiu_reticle_size.SetValue(120);
        CHECK(k.Update(Way::AngelsAim, 1) == Change::Way);
        CHECK(v.factor_3d.GetValue() == 80);
        CHECK(v.vr_kiu_reticle_size.GetValue() == 45);
        // A mode of VR that isn't a way: nothing changes hands.
        CHECK(k.Update(Way::None, 1) == Change::None);
        CHECK(v.factor_3d.GetValue() == 80);

        CHECK(k.Update(Way::BigScreen, 1) == Change::Way);
        CHECK(v.factor_3d.GetValue() == 50);
        v.factor_3d.SetValue(65); // in the menu, the game paused
        k.Capture(1);
    }
    // The next start: the settings are read from the app's own file, whoever's they were.
    Apply(Defaults(Way::AngelsAim));
    Keeper k;
    k.Open(file.Path());
    CHECK(k.Update(Way::BigScreen, 1) == Change::Start);
    CHECK(v.factor_3d.GetValue() == 65);
    CHECK(k.Update(Way::Window, 1) == Change::Way);
    CHECK(v.vr_kiu_reticle_size.GetValue() == 120);
    CHECK(k.Update(Way::AngelsAim, 1) == Change::Way);
    CHECK(v.vr_kiu_reticle_size.GetValue() == 45);
}

TEST_CASE("Each way keeps where the HUD's parts are", "[ways][places]") {
    namespace Hud = UprisingVr::Hud;
    KeepSettings keep;
    TempFile file;
    Apply(Defaults(Way::Window));
    auto& across = Hud::PlaceOf(Hud::Placed::Hearts).across;
    auto& height = Hud::PlaceOf(Hud::Placed::Subtitles).height;
    {
        Keeper k;
        k.Open(file.Path());
        CHECK(k.Update(Way::Window, 1) == Change::Start);
        CHECK((across.load() == 0 && height.load() == 0));
        across.store(-35);
        height.store(20);
        CHECK(k.Update(Way::AngelsAim, 1) == Change::Way);
        CHECK((across.load() == 0 && height.load() == 0));
        across.store(12);
        k.Capture(1);
    }
    across.store(0);
    height.store(0);
    Keeper k;
    k.Open(file.Path());
    CHECK(k.Update(Way::AngelsAim, 1) == Change::Start);
    CHECK((across.load() == 12 && height.load() == 0));
    CHECK(k.Update(Way::Window, 1) == Change::Way);
    CHECK((across.load() == -35 && height.load() == 20));
    CHECK(k.Update(Way::BigScreen, 1) == Change::Way);
    CHECK((across.load() == 0 && height.load() == 0));
}

TEST_CASE("Started again, a way doesn't get the values of the app's own file", "[ways]") {
    KeepSettings keep;
    auto& v = Settings::values;
    for (const auto& [saved, played] :
         {std::pair{Way::AngelsAim, Way::Window}, std::pair{Way::Window, Way::AngelsAim},
          std::pair{Way::BigScreen, Way::AngelsAim}}) {
        INFO(Name(saved) << " in the file, " << Name(played) << " played");
        TempFile file;
        Keeper k;
        k.Open(file.Path());
        CHECK(k.Update(saved, 1) == Change::Start);
        v.vr_kiu_hud_size.SetValue(130); // and the app's own file has it
        const Values in_file = Current();
        CHECK(k.Update(played, 1) == Change::Way);
        v.vr_kiu_hud_size.SetValue(90);
        for (uint32_t run = 2; run < 7; run++) {
            k.Stop(run - 1);
            Apply(in_file); // the start reads it
            k.Capture(run); // while the game loads
            k.Capture(run);
            CHECK(k.Copy().ways.at(played).at("vr_kiu_hud_size") == "90");
            CHECK(k.Update(played, run) == Change::Start);
            CHECK(v.vr_kiu_hud_size.GetValue() == 90);
            CHECK(k.Copy().ways.at(saved).at("vr_kiu_hud_size") == "130");
        }
        CHECK(k.Update(saved, 6) == Change::Way);
        CHECK(v.vr_kiu_hud_size.GetValue() == 130);
        // Another way from the start on.
        Apply(in_file);
        k.Capture(7);
        CHECK(k.Update(played, 7) == Change::Start);
        CHECK(v.vr_kiu_hud_size.GetValue() == 90);
        CHECK(k.Copy().ways.at(saved).at("vr_kiu_hud_size") == "130");
    }
}

TEST_CASE("A change from the menu while the game loads stays", "[ways]") {
    KeepSettings keep;
    TempFile file;
    auto& v = Settings::values;
    Keeper k;
    k.Open(file.Path());
    k.Update(Way::AngelsAim, 1);
    v.vr_kiu_hud_size.SetValue(130);
    const Values in_file = Current();
    k.Update(Way::Window, 1);
    v.vr_kiu_hud_size.SetValue(90);
    v.vr_kiu_hud_opacity.SetValue(80);
    k.Stop(1);
    Apply(in_file);
    k.Capture(2);
    v.vr_kiu_hud_opacity.SetValue(60);
    k.Capture(2);
    CHECK(k.Update(Way::Window, 2) == Change::Start);
    CHECK(v.vr_kiu_hud_opacity.GetValue() == 60);
    CHECK(v.vr_kiu_hud_size.GetValue() == 90);
}

TEST_CASE("A change right before the game stops is kept, one after it isn't a way's", "[ways]") {
    KeepSettings keep;
    auto& v = Settings::values;
    for (const Way way : kWays) {
        INFO(Name(way));
        TempFile file;
        const auto kept = [&file, way] {
            Keeper next;
            next.Open(file.Path());
            return next.Copy().ways.at(way).at("vr_kiu_hud_size");
        };
        Keeper k;
        k.Open(file.Path());
        k.Update(way, 1);
        k.Capture(1);
        v.vr_kiu_hud_size.SetValue(70);
        k.Stop(1);
        CHECK(kept() == "70");
        v.vr_kiu_hud_size.SetValue(180); // the settings of no game
        k.Capture(1);
        CHECK(k.Update(way == Way::Window ? Way::AngelsAim : Way::Window, 1) == Change::None);
        k.Stop(1);
        CHECK(kept() == "70");
        // Stopped before its first VBlank: the file's values aren't the way's.
        k.Capture(2);
        k.Stop(2);
        CHECK(kept() == "70");
        CHECK(k.Update(way, 3) == Change::Start);
        CHECK(v.vr_kiu_hud_size.GetValue() == 70);
    }
}

TEST_CASE("What the shared code hears", "[ways]") {
    CHECK_FALSE(FrameWay::HasWays()); // as in Azahar VR
    CHECK(FrameWay::Shape() == 0.0f);
    CHECK_FALSE(FrameWay::AimsByItself());
    CHECK_FALSE(FrameWay::TurnsByItself());
    FrameWay::g_now.loads = 3;
    CHECK(FrameWay::LoadsSeen() == 0);
    FrameWay::g_now.way = Way::Window;
    CHECK(FrameWay::LoadsSeen() == 3);
    // The internet is refused with ways only, and the page after it is told so, once.
    static int errors = 0, no_internet = 0;
    FrameWay::g_hooks.error = [](bool internet, const std::string&) {
        ++errors;
        no_internet += internet;
    };
    FrameWay::g_now.way = Way::None;
    CHECK_FALSE(FrameWay::RefuseInternet());
    FrameWay::ShowError({});
    CHECK((errors == 1 && no_internet == 0));
    FrameWay::g_now.way = Way::Window;
    CHECK(FrameWay::RefuseInternet());
    FrameWay::ShowError({});
    FrameWay::ShowError({});
    CHECK((errors == 3 && no_internet == 1));
    CHECK(FrameWay::RefuseInternet());
    FrameWay::ShowError("The game's own text.");
    CHECK((errors == 4 && no_internet == 1));
    FrameWay::g_hooks.error = nullptr;
    static int calls = 0;
    static FrameWay::Picture last;
    FrameWay::g_hooks.picture = [](FrameWay::Picture p) {
        ++calls;
        last = p;
    };
    FrameWay::Publish({true, 1.4f});
    FrameWay::Publish({true, 1.4f});
    CHECK(calls == 1);
    CHECK((last.battle && last.wide == 1.4f));
    FrameWay::Publish({});
    CHECK(calls == 2);
    FrameWay::Pick(Way::Window); // none set: nothing
    FrameWay::g_hooks.picture = nullptr;
    FrameWay::g_now.way = Way::None;
    FrameWay::g_now.loads = 0;
}

TEST_CASE("Angel's Aim's menus have one screen", "[ways]") {
    CHECK_FALSE(FrameWay::PageOnOneScreen());
    FrameWay::g_now.way = Way::AngelsAim;
    CHECK_FALSE(FrameWay::PageOnOneScreen()); // a battle
    FrameWay::Picture menu;
    menu.page = 14; // Gear, its parts still to come
    FrameWay::Publish(menu);
    CHECK(FrameWay::PageOnOneScreen());
    CHECK_FALSE(FrameWay::OneScreen()); // the battle keeps its own places
    menu.below = true;                  // nobody has a place for its parts
    FrameWay::Publish(menu);
    CHECK_FALSE(FrameWay::PageOnOneScreen());
    FrameWay::Picture film; // How to Play
    film.film = true;
    FrameWay::Publish(film);
    CHECK(FrameWay::PageOnOneScreen());
    FrameWay::g_now.way = Way::BigScreen; // it asks OneScreen
    CHECK_FALSE(FrameWay::PageOnOneScreen());
    FrameWay::Publish({});
    FrameWay::g_now.way = Way::None;
    static int changed = 0;
    FrameWay::SettingChanged(); // none set: nothing
    FrameWay::g_hooks.changed = [] { ++changed; };
    FrameWay::SettingChanged();
    CHECK(changed == 1);
    FrameWay::g_hooks.changed = nullptr;
}

TEST_CASE("A setting the ways' file doesn't have yet keeps the player's value", "[ways]") {
    KeepSettings keep;
    TempFile file;
    auto& v = Settings::values;
    const auto older = [&file](Way last, std::initializer_list<Way> without) {
        Store store;
        store.last = last;
        for (const Way way : kWays) {
            store.ways[way] = Defaults(way);
        }
        for (const Way way : without) {
            store.ways[way].erase("vr_kiu_talk_portraits_opacity");
        }
        std::filesystem::create_directories(file.dir / "config");
        std::ofstream(file.Path()) << Write(store);
    };
    for (const Way last : {Way::AngelsAim, Way::Window}) {
        INFO("last " << Name(last));
        // Every way had the one value then.
        older(last, {Way::AngelsAim, Way::BigScreen, Way::Window});
        Apply(Defaults(last));
        v.vr_kiu_talk_portraits_opacity.SetValue(70);
        Keeper k;
        k.Open(file.Path());
        CHECK(k.Update(Way::Window, 1) == Change::Start); // it starts in another way
        CHECK(v.vr_kiu_talk_portraits_opacity.GetValue() == 100);
        CHECK(k.Update(Way::AngelsAim, 1) == Change::Way);
        CHECK(v.vr_kiu_talk_portraits_opacity.GetValue() == 70);
        CHECK(v.factor_3d.GetValue() == 100);
    }
    // The value now is the window's own: Angel's Aim starts with its own.
    older(Way::Window, {Way::AngelsAim});
    v.vr_kiu_talk_portraits_opacity.SetValue(85);
    Keeper k;
    k.Open(file.Path());
    CHECK(k.Update(Way::AngelsAim, 1) == Change::Start);
    CHECK(v.vr_kiu_talk_portraits_opacity.GetValue() == 50);
}

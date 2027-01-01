// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Which settings are copied, and what the ways see of a save during play, against the settings' own
// reader and writer (QtConfig). That one reads into the whole program's settings, so it runs in a
// process of its own here.

#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "citra_qt/configuration/config.h"
#include "common/file_util.h"
#include "common/settings.h"
#include "frame_xr/per_game_keys.h"
#include "frame_xr/presets.h"
#include "uprising_vr/data/settings_part.h"
#include "uprising_vr/one_screen/ways/pick.h"
#include "uprising_vr/one_screen/ways/ways.h"
#include "uprising_vr/platform.h"

using namespace UprisingVr;
namespace fs = std::filesystem;

namespace {

struct Folder {
    Folder()
        : dir{(fs::temp_directory_path() / fmt::format("uprising-ini-{}", Platform::ProcessId()))
                  .generic_string() +
              "/"} {
        fs::create_directories(dir + "config/custom");
    }
    ~Folder() {
        fs::remove_all(dir);
    }
    std::string dir;
};

std::string Read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

#ifndef _WIN32
/// `run` in a child with `user` as the user folder; its result.
bool InChild(const std::string& user, const std::function<bool()>& run) {
    const pid_t pid = fork();
    if (pid == 0) {
        FileUtil::SetUserPath(user); // another test may have been first
        FileUtil::UpdateUserPath(FileUtil::UserPath::ConfigDir, user + "config/");
        _exit(run() ? 0 : 1);
    }
    int status = -1;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#else
/// `run` with `user` as the user folder; its result. There's no fork: the folder and the settings
/// the tests change are put back.
bool InChild(const std::string& user, const std::function<bool()>& run) {
    const std::string config = FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir);
    FileUtil::UpdateUserPath(FileUtil::UserPath::ConfigDir, user + "config/");
    const bool ok = run();
    FileUtil::UpdateUserPath(FileUtil::UserPath::ConfigDir, config);
    auto& v = Settings::values;
    v.vr_menu_sounds.SetValue(v.vr_menu_sounds.GetDefault());
    v.vr_wrist_side.SetValue(v.vr_wrist_side.GetDefault());
    v.vr_immersive_mode.SetGlobal(true);
    v.vr_controls_preset_done.SetGlobal(true);
    return ok;
}
#endif

bool HasKey(const std::string& ini, std::string_view key) {
    return ini.find(fmt::format("\n{}=", key)) != ini.npos;
}

} // namespace

TEST_CASE("Copied settings: every one is a setting, and is read back", "[copy]") {
    const Folder f;
    const std::string file = f.dir + "config/qt-config.ini";
    REQUIRE(InChild(f.dir, [] {
        QtConfig config;
        Settings::values.vr_refresh_rate.SetGlobal(true);
        config.Save();
        return true;
    }));
    const std::string all = Read(file);
    REQUIRE_FALSE(all.empty());
    for (const auto keys : {Copy::GlobalKeys(), Copy::PackKeys()}) {
        for (const std::string_view key : keys) {
            INFO(key);
            CHECK(HasKey(all, key));
        }
    }

    const std::string part = Copy::GlobalPart(all, true);
    CHECK(part.find("[Controls]\n") != part.npos);
    CHECK(part.find("[Utility]\n") != part.npos);
    CHECK(Copy::GlobalPart(all, false).find("[Utility]") == std::string::npos);
    // Nothing of these comes along.
    for (const char* no : {"WebService", "token", "Data%20Storage", "Paths", "Multiplayer", "[UI]",
                           "directory", "vr_pd", "vr_ds", "vr_gba", "pokedaisy", "/tmp",
                           "vr_menu_pauses_game"}) { // here the menu pauses, until it's told not to
        INFO(no);
        CHECK(part.find(no) == part.npos);
    }

    // Two of them changed, over other values of ours
    const Folder g;
    std::ofstream(g.dir + "config/qt-config.ini")
        << Copy::MergeIni("[VR]\nvr_kiu_60fps=false\nvr_kiu_60fps\\default=true\nvr_x=1\n",
                          "[VR]\nvr_menu_sounds\\default=false\nvr_menu_sounds=false\n"
                          "vr_wrist_side\\default=false\nvr_wrist_side=1\n");
    CHECK(InChild(g.dir, [] {
        QtConfig config;
        return !Settings::values.vr_menu_sounds.GetValue();
    }));
}

TEST_CASE("Copied settings: the merge", "[copy]") {
    const std::string ours = "[VR]\na\\default=true\na=1\nb=2\n\n[Controls]\nprofiles\\1\\x=old\n"
                             "profiles\\2\\x=older\nprofiles\\size=2\n";
    CHECK(Copy::MergeIni(ours, "[VR]\r\na=5\r\n\r\n[Controls]\r\nprofiles\\1\\x=new\r\n"
                               "profiles\\size=1\r\n[Utility]\r\ncustom_textures=true\r\n") ==
          "[VR]\nb=2\na=5\n\n[Controls]\nprofiles\\1\\x=new\nprofiles\\size=1\n\n[Utility]\n"
          "custom_textures=true\n");
    CHECK(Copy::MergeIni("", ours) == ours);
    CHECK(Copy::MergeIni(ours, "") == ours);
}

TEST_CASE("Copied settings: the game's file", "[copy]") {
    const auto mode = [](const char* value) {
        return Copy::GamePart(fmt::format(
            "[VR]\nvr_immersive_mode\\use_global=false\nvr_immersive_mode={}\nvr_kiu_arm=true\n"
            "vr_custom_shader=/home/x/a.glsl\nvr_custom_shader\\default=false\n"
            "vr_synthetic_3d_mode\\use_global=false\nvr_synthetic_3d_mode=2\nvr_synthetic_3d=true\n"
            "vr_holo_window\\use_global=false\nvr_holo_window=true\n", // 3D Conversion's
            value));
    };
    for (const char* kept : {"4", R"x("@Variant(\0\0\0\x84\0\0\0\0\0\0\0\x4)")x"}) {
        INFO(kept);
        CHECK(mode(kept) == fmt::format("[VR]\nvr_immersive_mode\\use_global=false\n"
                                        "vr_immersive_mode={}\nvr_kiu_arm=true\n",
                                        kept));
    }
    for (const char* dropped : {"0", "1", "3", R"x("@Variant(\0\0\0\x84\0\0\0\0\0\0\0\0)")x",
                                R"x("@Variant(\0\0\0\x84\0\0\0\0\0\0\0\x1)")x", "x"}) {
        INFO(dropped);
        CHECK(mode(dropped) == "[VR]\nvr_kiu_arm=true\n");
    }

    // as the settings write it themselves
    const Folder f;
    REQUIRE(InChild(f.dir, [] {
        QtConfig config("0004000000030200", QtConfig::ConfigType::PerGameConfig);
        Settings::values.vr_immersive_mode.SetGlobal(false);
        Settings::values.vr_immersive_mode = 4u;
        // What of the game's Angel's Aim defaults it already got: without it they're set again
        Settings::values.vr_controls_preset_done.SetGlobal(false);
        Settings::values.vr_controls_preset_done = 7u;
        config.Save();
        return true;
    }));
    const std::string written = Read(f.dir + "config/custom/0004000000030200.ini");
    INFO(written);
    CHECK(HasKey("\n" + Copy::GamePart(written), "vr_immersive_mode"));
    CHECK(HasKey("\n" + Copy::GamePart(written), "vr_controls_preset_done"));
}

TEST_CASE("Copied settings: the screens' places", "[copy]") {
    const std::string theirs = "# comment\n0004000000030200 1 2 3\n0004000000054000 9\n";
    CHECK(Copy::LinesOf(theirs, 0x0004000000030200) == "0004000000030200 1 2 3\n");
    CHECK(Copy::LinesOf(theirs, 0x0004000000030100).empty());
    CHECK(Copy::MergeLines("# mine\n0004000000030200 7\n0004000000030100 8\n",
                           "0004000000030200 1 2 3\n") ==
          "# mine\n0004000000030100 8\n0004000000030200 1 2 3\n");
    CHECK(Copy::MergeLines("", "0004000000030200 1\n") == "0004000000030200 1\n");
}

// The way is looked at on the game's VBlanks, a save of the game's own settings runs on another
// thread: every moment of it is one a VBlank can come at.
TEST_CASE("A save during play doesn't change the way or its values", "[ways]") {
    static Ways::Keeper* keeper;
    static int looks;
    static bool other;
    const auto save = [](const std::string& dir, QtConfig::Reads reads) {
        const std::string game = "0004000000030200";
        {
            QtConfig config(game, QtConfig::ConfigType::PerGameConfig);
        }
        // A first start: Angel's Aim's values are set, and not in the file yet.
        auto& v = Settings::values;
        v.vr_immersive_mode.SetGlobal(false);
        v.vr_immersive_mode.SetValue(4);
        v.factor_3d.SetGlobal(false);
        v.factor_3d.SetValue(100);
        v.vr_light_gun_turn_zone.SetGlobal(false);
        v.vr_light_gun_turn_zone.SetValue(30);
        Ways::Keeper k;
        k.Open(dir + "config/ways.ini");
        k.Update(Ways::WayOf({.vr = true, .immersive_mode = 4}), 1);
        keeper = &k;
        looks = 0;
        other = false;
        const Ways::Values values = Ways::Current();
        QtConfig::s_at_setting = [](const std::string&) {
            ++looks;
            other |=
                keeper->Update(
                    Ways::WayOf({.vr = true,
                                 .immersive_mode = Settings::values.vr_immersive_mode.GetValue()}),
                    1) != Ways::Change::None;
        };
        {
            QtConfig config(game, QtConfig::ConfigType::PerGameConfig, reads);
        }
        QtConfig::s_at_setting = nullptr;
        k.Capture(1);
        return looks > 200 && !other && Ways::Current() == values &&
               k.Copy().ways.at(Ways::Way::AngelsAim) == values && k.Copy().ways.size() == 1;
    };
    const Folder f;
    CHECK(InChild(f.dir, [&] { return save(f.dir, QtConfig::Reads::WhileRunning); }));
    fs::remove_all(f.dir + "config/custom");
    fs::remove(f.dir + "config/ways.ini");
    CHECK_FALSE(InChild(f.dir, [&] { return save(f.dir, QtConfig::Reads::Everything); }));
}

TEST_CASE("VR comes back in the way that was picked last", "[ways]") {
    constexpr uint64_t kTitle = 0x0004000000030200;
    const std::string game = "0004000000030200";
    // As a start does it (citra_qt.cpp BootGame), then VR shows.
    const auto start = [&game] {
        Settings::RestoreGlobalState(false);
        {
            QtConfig config(game, QtConfig::ConfigType::PerGameConfig);
        }
        FrameXr::ApplyPresetSettings(*FrameXr::FindImmersivePreset(kTitle));
        return Ways::WayOf(
            {.vr = true, .immersive_mode = Settings::values.vr_immersive_mode.GetValue()});
    };
    using Ways::Way;
    const auto pick = [](Way way) {
        if (Ways::SetPick(way)) {
            Ways::SavePick(kTitle);
        }
    };
    const Folder f;
    CHECK(InChild(f.dir, [&] {
        bool ok = start() == Way::AngelsAim; // the first one
        for (const Way way : {Way::BigScreen, Way::AngelsAim, Way::BigScreen}) {
            pick(way);
            ok &= start() == way;
            pick(Way::Window); // it isn't VR's
            ok &= start() == way;
        }
        return ok;
    }));
    // Azahar VR's settings, copied: with Immersive Mode off there, still Angel's Aim.
    for (const char* mode : {"0", "3", "4"}) {
        INFO(mode);
        const std::string part = Copy::GamePart(
            fmt::format("[VR]\nvr_immersive_mode\\use_global=false\nvr_immersive_mode={}\n", mode));
        std::ofstream(f.dir + "config/custom/" + game + ".ini", std::ios::binary) << part;
        CHECK(InChild(f.dir, [&] { return start() == Way::AngelsAim; }));
    }
}

TEST_CASE("Each way's settings stay as they are in a save during play", "[ways]") {
    CHECK(FrameXr::PerGame::IsMenuKey("vr_immersive_mode"));
    for (const auto& [key, value] : Ways::Current()) {
        if (key == "camera_distance" || key == "look_further" || key.starts_with("walk_") ||
            key == "flick_to_dash") {
            continue; // play/values.h's
        }
        INFO(key);
        // These are no settings, or Azahar's own for every game, which no game's file keeps.
        const bool no_setting =
            key == "both_screens" || key == "active_powers" || key == "field_of_view" ||
            key == "portrait_size" || key == "health_bar" || key == "score" || key == "view_hint" ||
            key == "autosave_icon" || key == "wifi_icon" || key == "battery_icon" ||
            key.starts_with("power_menu") || key.starts_with("place_") ||
            key == "button_pictures" || key == "special_attack" ||
            key == "match" || key == "depth_3d_kept" || key.starts_with("flat_") ||
            key == "use_vsync" || key == "use_integer_scaling" || key == "filter_mode";
        CHECK((no_setting || FrameXr::PerGame::IsMenuKey(key)));
    }
}

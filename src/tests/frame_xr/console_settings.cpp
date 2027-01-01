// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Each console group's own Internal Resolution, Texture Filter, Layer Depth and Invert Depth
// (settings.h Graphics): one group's value never moves another's, saved and read back by the real
// QtConfig, Global and Per-Game; the 3DS's keys are as they were. And a game's file read while the
// game runs: the in-game menu's settings stay as they are the whole time (per_game_keys.h).

#include <array>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <QFile>
#include <QSettings>
#include <QString>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>
#include "citra_qt/configuration/config.h"
#include "common/alt_core_types.h"
#include "common/file_util.h"
#include "common/settings.h"
#include "frame_xr/controls_presets.h"
#include "frame_xr/per_game_keys.h"

namespace {

using Common::AltCore::CoreKind;
using Settings::ConsoleGroup;
using Settings::TextureFilter;

constexpr std::array<ConsoleGroup, 3> kGroups{ConsoleGroup::N3DS, ConsoleGroup::DS,
                                              ConsoleGroup::GBA};

/// Every group's settings, as plain values (the 3DS has no Layer Depth: its two stay as they are).
struct Group {
    u32 resolution{};
    TextureFilter filter{};
    u32 depth{};
    bool invert{};
    u32 depth_on{};
    bool depth_by_slot{};
    u32 layout{};
    u32 gap{};
    bool hide{};
    u32 curve{};
    bool operator==(const Group&) const = default;
};
using Snapshot = std::array<Group, 3>;

Snapshot Take() {
    Snapshot s;
    for (std::size_t i = 0; i < kGroups.size(); i++) {
        const auto g = Settings::Graphics(kGroups[i]);
        s[i] = {g.resolution_factor.GetValue(),  g.texture_filter.GetValue(),
                g.layer_depth.GetValue(),        g.invert_depth.GetValue(),
                g.depth_on.GetValue(),           g.depth_by_slot.GetValue(),
                g.screen_layout.GetValue(),      g.screen_gap.GetValue(),
                g.hide_bottom_screen.GetValue(), g.screen_curve.GetValue()};
    }
    return s;
}

/// Every group's own value, not the default, not another group's.
void SetOwn(ConsoleGroup group, bool per_game, u32 n) {
    const auto g = Settings::Graphics(group);
    const auto set = [per_game](auto& setting, auto value) {
        if (per_game) {
            setting.SetGlobal(false);
        }
        setting.SetValue(value);
    };
    set(g.resolution_factor, 5 + n);
    set(g.texture_filter, n == 0 ? TextureFilter::xBRZ : TextureFilter::MMPX);
    set(g.screen_layout, 1u);
    set(g.screen_gap, 3 + n);
    set(g.hide_bottom_screen, true);
    if (group != ConsoleGroup::N3DS) {
        set(g.layer_depth, 1 + n);
        set(g.invert_depth, true);
    }
    if (group == ConsoleGroup::DS) {
        set(g.depth_on, 1 + n % 2);
        set(g.depth_by_slot, n % 2 != 0);
    }
    set(g.screen_curve, 30 + 15 * n);
}

/// Every group back to its defaults, global.
void Reset() {
    Settings::SetActiveConsole(ConsoleGroup::N3DS);
    for (const ConsoleGroup group : kGroups) {
        const auto g = Settings::Graphics(group);
        const auto reset = [](auto& setting) {
            setting.SetGlobal(true);
            setting.SetValue(setting.GetDefault());
        };
        reset(g.resolution_factor);
        reset(g.texture_filter);
        reset(g.layer_depth);
        reset(g.invert_depth);
        reset(g.depth_on);
        reset(g.depth_by_slot);
        reset(g.screen_layout);
        reset(g.screen_gap);
        reset(g.hide_bottom_screen);
        reset(g.screen_curve);
    }
}

QString Text(const std::string& path) {
    QFile f(QString::fromStdString(path));
    REQUIRE(f.open(QIODevice::ReadOnly));
    return QString::fromUtf8(f.readAll());
}

/// The line `key=...` of a file, "" when it has none.
QString Line(const QString& text, const QString& key) {
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        if (line.startsWith(key + QLatin1Char('='))) {
            return line.trimmed();
        }
    }
    return {};
}

} // namespace

TEST_CASE("Console settings: the groups are told apart", "[frame_xr][consolesettings]") {
    CHECK(Common::AltCore::GroupOf(CoreKind::N3DS) == ConsoleGroup::N3DS);
    CHECK(Common::AltCore::GroupOf(CoreKind::NDS) == ConsoleGroup::DS);
    CHECK(Common::AltCore::GroupOf(CoreKind::DSi) == ConsoleGroup::DS);
    CHECK(Common::AltCore::GroupOf(CoreKind::GBA) == ConsoleGroup::GBA);
    CHECK(Common::AltCore::GroupOf(CoreKind::GB) == ConsoleGroup::GBA); // Game Boy Color too
    // The 3DS's are the settings it always had
    CHECK(&Settings::Graphics(ConsoleGroup::N3DS).resolution_factor ==
          &Settings::values.resolution_factor);
    CHECK(&Settings::Graphics(ConsoleGroup::N3DS).texture_filter ==
          &Settings::values.texture_filter);
    // and no two groups have one in common
    for (const ConsoleGroup a : kGroups) {
        for (const ConsoleGroup b : kGroups) {
            if (a == b) {
                continue;
            }
            CHECK(&Settings::Graphics(a).resolution_factor !=
                  &Settings::Graphics(b).resolution_factor);
            CHECK(&Settings::Graphics(a).texture_filter != &Settings::Graphics(b).texture_filter);
            CHECK(&Settings::Graphics(a).layer_depth != &Settings::Graphics(b).layer_depth);
            CHECK(&Settings::Graphics(a).invert_depth != &Settings::Graphics(b).invert_depth);
        }
    }
    Settings::SetActiveConsole(ConsoleGroup::GBA);
    CHECK(&Settings::RunningGraphics().resolution_factor ==
          &Settings::values.gba_resolution_factor);
    Settings::SetActiveConsole(ConsoleGroup::N3DS);
    CHECK(&Settings::RunningGraphics().resolution_factor == &Settings::values.resolution_factor);
}

TEST_CASE("Console settings: one group's value does not move another's, through QtConfig",
          "[frame_xr][consolesettings]") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FileUtil::SetUserPath(dir.path().toStdString() + "/");
    for (const ConsoleGroup changed : kGroups) {
        INFO("changed group " << static_cast<int>(changed));
        QFile::remove(QString::fromStdString(FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) +
                                             "/qt-config.ini"));
        Reset();
        const Snapshot before = Take();
        {
            QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig); // reads the file
            SetOwn(changed, false, 1);
            global.Save();
        }
        const Snapshot set = Take();
        // Read back by a fresh QtConfig after everything went elsewhere
        Reset();
        { QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig); }
        CHECK(Take() == set);
        // only the changed group differs from what it was
        for (const ConsoleGroup other : kGroups) {
            if (other != changed) {
                const std::size_t i = static_cast<std::size_t>(other);
                CHECK(set[i] == before[i]);
            }
        }
        const Group& mine = set[static_cast<std::size_t>(changed)];
        CHECK(mine.resolution == 6);
        CHECK(mine.filter == TextureFilter::MMPX);
        CHECK(mine.layout == 1);
        CHECK(mine.gap == 4);
        CHECK(mine.hide);
        CHECK(mine.curve == 45);
        if (changed != ConsoleGroup::N3DS) {
            CHECK(mine.depth == 2);
            CHECK(mine.invert);
        }
    }
}

TEST_CASE("Console settings: a game's own value is its group's alone, through QtConfig",
          "[frame_xr][consolesettings]") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FileUtil::SetUserPath(dir.path().toStdString() + "/");
    const std::string game = "0004000000099999";
    const QString game_file = QString::fromStdString(
        FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "/custom/" + game + ".ini");
    for (const ConsoleGroup changed : kGroups) {
        INFO("changed group " << static_cast<int>(changed));
        Reset();
        { QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig); }
        const Snapshot global_values = Take();
        {
            QtConfig per_game(game, QtConfig::ConfigType::PerGameConfig);
            SetOwn(changed, true, 0);
            per_game.Save();
        }
        // the game's file is read again by a fresh run
        Reset();
        { QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig); }
        { QtConfig per_game(game, QtConfig::ConfigType::PerGameConfig); }
        for (const ConsoleGroup group : kGroups) {
            const auto g = Settings::Graphics(group);
            const bool mine = group == changed;
            INFO("group " << static_cast<int>(group));
            CHECK(g.resolution_factor.UsingGlobal() == !mine);
            CHECK(g.texture_filter.UsingGlobal() == !mine);
            CHECK(g.screen_layout.UsingGlobal() == !mine);
            CHECK(g.screen_gap.UsingGlobal() == !mine);
            CHECK(g.hide_bottom_screen.UsingGlobal() == !mine);
            if (group != ConsoleGroup::N3DS) {
                CHECK(g.layer_depth.UsingGlobal() == !mine);
                CHECK(g.invert_depth.UsingGlobal() == !mine);
            }
            if (group == ConsoleGroup::DS) {
                CHECK(g.depth_on.UsingGlobal() == !mine);
                CHECK(g.depth_by_slot.UsingGlobal() == !mine);
            }
            CHECK(g.screen_curve.UsingGlobal() == !mine);
        }
        const Snapshot read = Take();
        const Group& mine = read[static_cast<std::size_t>(changed)];
        CHECK(mine.resolution == 5);
        CHECK(mine.filter == TextureFilter::xBRZ);
        CHECK(mine.layout == 1);
        CHECK(mine.gap == 3);
        CHECK(mine.hide);
        for (const ConsoleGroup other : kGroups) {
            if (other != changed) {
                const std::size_t i = static_cast<std::size_t>(other);
                CHECK(read[i] == global_values[i]);
            }
        }
        CHECK(mine.curve == 30);
        // the next group's loop starts without this game's file
        QFile::remove(game_file);
    }
}

TEST_CASE("Console settings: the 3DS's keys and values are as they were",
          "[frame_xr][consolesettings]") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FileUtil::SetUserPath(dir.path().toStdString() + "/");
    const QString config = QString::fromStdString(
        FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "/qt-config.ini");
    // 3DS values, and nothing else changed
    Reset();
    {
        QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig);
        SetOwn(ConsoleGroup::N3DS, false, 2);
        global.Save();
    }
    const QString text = Text(config.toStdString());
    const std::array<const char*, 7> keys{"resolution_factor", "texture_filter", "vr_screen_layout",
                                          "vr_screen_gap",     "vr_hide_bottom_screen",
                                          "vr_screen_curve",   "layer_depth"};
    std::array<QString, 7> lines;
    for (std::size_t i = 0; i < keys.size(); i++) {
        lines[i] = Line(text, QString::fromLatin1(keys[i]));
        CHECK(!lines[i].isEmpty());
    }
    // Every other group moves: the 3DS's lines are the same bytes
    {
        QtConfig global("qt-config", QtConfig::ConfigType::GlobalConfig);
        SetOwn(ConsoleGroup::DS, false, 0);
        SetOwn(ConsoleGroup::GBA, false, 1);
        Settings::values.layer_depth.SetValue(0); // the key that was already there stays out
        global.Save();
    }
    const QString text2 = Text(config.toStdString());
    for (std::size_t i = 0; i < 6; i++) {
        CHECK(Line(text2, QString::fromLatin1(keys[i])) == lines[i]);
    }
    {
        QSettings now(config, QSettings::IniFormat);
        const auto value_of = [&now](const QString& key) {
            for (const QString& name : now.allKeys()) {
                if (name.endsWith(QLatin1Char('/') + key)) {
                    return now.value(name).toInt();
                }
            }
            return -1;
        };
        CHECK(value_of(QStringLiteral("gba_resolution_factor")) == 6);
        CHECK(value_of(QStringLiteral("ds_resolution_factor")) == 5);
    }
    // An older build reads the same file for its own keys: it finds the 3DS's, the rest is no key
    // of its.
    {
        QSettings old(config, QSettings::IniFormat);
        old.beginGroup(QStringLiteral("Renderer"));
        CHECK(old.value(QStringLiteral("resolution_factor")).toInt() == 7);
    }
    // A new build reads an older file (no key of the groups): the 3DS's value stays, the others
    // start at their defaults
    {
        const QString path = QString::fromStdString(
            FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "/old-style.ini");
        {
            QSettings old(path, QSettings::IniFormat);
            old.beginGroup(QStringLiteral("Renderer"));
            old.setValue(QStringLiteral("resolution_factor"), 3);
            old.setValue(QStringLiteral("resolution_factor/default"), false);
            old.endGroup();
            old.beginGroup(QStringLiteral("VR"));
            old.setValue(QStringLiteral("vr_screen_layout"), 1);
            old.setValue(QStringLiteral("vr_screen_layout/default"), false);
            old.endGroup();
        }
        Reset();
        { QtConfig read("old-style", QtConfig::ConfigType::GlobalConfig); }
        const Snapshot s = Take();
        CHECK(s[0].resolution == 3);
        CHECK(s[0].layout == 1);
        CHECK(s[1].resolution == Settings::kDsResolutionDefault);
        CHECK(s[2].resolution == Settings::kGbaResolutionDefault);
        CHECK(s[1].layout == 0);
        CHECK(s[2].layout == 0);
    }
}

namespace {

using MenuValues = std::vector<std::pair<std::string, std::string>>;

/// Every setting the in-game menu writes to a game's file: its own value, or that it has none.
MenuValues TakeMenu() {
    MenuValues all;
    FrameXr::PerGame::ForEachMenuKey([&all](auto& s) {
        const auto& v = s.GetValue(false);
        std::string text;
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(v)>, std::string>) {
            text = v;
        } else {
            text = std::to_string(static_cast<double>(v));
        }
        all.emplace_back(s.GetLabel(), s.UsingGlobal() ? "global" : text);
    });
    return all;
}

/// The running game's own values, none of them in its file: as in a first start, where a preset
/// has set them. Gyro Aim follows the global value, its mirror says the game had its own.
void SetRunning() {
    FrameXr::PerGame::ForEachMenuKey([](auto& s) {
        using T = std::remove_cvref_t<decltype(s.GetValue())>;
        s.SetGlobal(false);
        if constexpr (std::is_same_v<T, std::string>) {
            s.SetValue("1,2");
        } else if constexpr (std::is_same_v<T, bool>) {
            s.SetValue(!s.GetValue(true));
        } else if constexpr (std::is_enum_v<T>) {
            s.SetValue(static_cast<T>(1));
        } else {
            s.SetValue(static_cast<T>(s.GetValue(true) + 1));
        }
    });
    auto& v = Settings::values;
    v.vr_immersive_mode.SetValue(4);
    v.vr_gyro_aim.SetValue(1);
    FrameXr::MirrorGyroAim();
    v.vr_gyro_aim.SetGlobal(true);
}

MenuValues g_running;
int g_settings = 0, g_other = 0;

} // namespace

TEST_CASE("Per-Game: a running game's file is read around the menu's settings, through QtConfig",
          "[frame_xr][consolesettings]") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FileUtil::SetUserPath(dir.path().toStdString() + "/");
    const std::string game = "0004000000099998";
    const std::string file =
        FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "/custom/" + game + ".ini";
    const auto read = [&](QtConfig::Reads reads) {
        // The file has none of them, one that isn't the menu's, and keys of older builds.
        REQUIRE(FileUtil::CreateFullPath(file));
        FileUtil::WriteStringToFile(
            true, file,
            "[Renderer]\nframe_limit\\use_global=false\nframe_limit=70\n\n[VR]\n"
            "vr_immersive_mode\\use_global=true\n"
            "vr_immersive_squeeze\\use_global=false\nvr_immersive_squeeze=2\n"
            "vr_wrist_screen_along\\use_global=false\nvr_wrist_screen_along=-10\n");
        SetRunning();
        g_running = TakeMenu();
        g_settings = g_other = 0;
        QtConfig::s_at_setting = [](const std::string&) {
            g_settings++;
            g_other += TakeMenu() != g_running;
        };
        { QtConfig config(game, QtConfig::ConfigType::PerGameConfig, reads); }
        QtConfig::s_at_setting = nullptr;
    };
    read(QtConfig::Reads::WhileRunning);
    CHECK(g_settings > 200);
    CHECK(g_other == 0);
    // The save then notes the aim's values in vr_controls_preset_done (MirrorGyroAim), only there.
    const MenuValues saved = TakeMenu();
    REQUIRE(saved.size() == g_running.size());
    for (std::size_t i = 0; i < saved.size(); i++) {
        INFO(saved[i].first << ": " << g_running[i].second << " became " << saved[i].second);
        CHECK((saved[i] == g_running[i] || saved[i].first == "vr_controls_preset_done"));
    }
    CHECK(Settings::values.frame_limit.GetValue() == 70); // the rest as always
    // and the file has them now
    FrameXr::PerGame::ForEachMenuKey([](auto& s) { s.SetGlobal(true); });
    { QtConfig config(game, QtConfig::ConfigType::PerGameConfig); }
    CHECK(Settings::values.vr_immersive_mode.GetValue() == 4);
    CHECK_FALSE(Settings::values.vr_immersive_scale_x.UsingGlobal());

    // At a start the file decides, whatever the last game had.
    read(QtConfig::Reads::Everything);
    CHECK(g_other > 0);
    CHECK(Settings::values.vr_immersive_mode.UsingGlobal());
    CHECK(Settings::values.vr_immersive_scale_x.GetValue() == -20);

    Settings::values.frame_limit.SetGlobal(true);
    FrameXr::PerGame::ForEachMenuKey([](auto& s) { s.SetGlobal(true); });
}

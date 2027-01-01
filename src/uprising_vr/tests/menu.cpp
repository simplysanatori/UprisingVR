// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "common/settings.h"
#include "frame_xr/input/default_bindings.h"
#include "frame_xr/input/gamepads.h"
#include "frame_xr/input/input_bridge.h"
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/core_rows.h"
#include "frame_xr/refresh_rate.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/label_check.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/menu/reticle.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "video_core/kiu_effects.h"

using namespace FrameXr::Menu;
using Common::FrameWay::Way;
namespace Mine = UprisingVr::Menu;

namespace {

/// The app's menu and look, and Azahar VR's again after the test.
struct Registered {
    Registered() {
        UprisingVr::Look::Register();
        Mine::Register();
    }
    ~Registered() {
        SetLook({});
        SetAppMenu({});
        SetGraphicsRowsBehindPages(true);
    }
};

MenuModel ModelFor(Way way) {
    MenuModel m;
    m.game_title = "Kid Icarus: Uprising";
    m.core.way = way;
    m.scope = 1;
    m.immersive_mode = way == Way::AngelsAim ? 4 : 0;
    m.screen_shape = way == Way::BigScreen ? 1 : 6;
    m.mods.angels_aim.shown = true;
    m.mods.angels_aim.mapped = true;
    m.mods.cheats.cheats = {{"One", CheatSource::Developer, true, ""},
                            {"Two", CheatSource::Sharkive, false, "for v1.0, this game is v1.1"},
                            {"Three", CheatSource::Sharkive, false, "", "Battle"},
                            {"Four", CheatSource::Sharkive, true, "", "Battle"}};
    return m;
}

CoreCaps CoreFor(Way way) {
    return ModelFor(way).core;
}

struct Opened {
    std::string name;
    MenuView view;
};
std::vector<Opened> PagesOf(const MenuModel& m) {
    std::vector<Opened> out;
    const auto add = [&out](std::string name) -> MenuView& {
        out.push_back({std::move(name), {}});
        return out.back().view;
    };
    for (int t = 0; t < static_cast<int>(Tab::Count); t++) {
        if (TabShown(static_cast<Tab>(t), m)) {
            add("tab " + std::to_string(t)).tab = static_cast<Tab>(t);
        }
    }
    for (int i = 0; i < static_cast<int>(SettingsSection::Count); i++) {
        if (SectionShown(static_cast<SettingsSection>(i), m)) {
            MenuView& v = add("settings " + std::to_string(i));
            v.tab = Tab::Settings;
            v.section = static_cast<SettingsSection>(i);
        }
    }
    for (const ModsSegment s : {ModsSegment::Cheats, ModsSegment::Mods, ModsSegment::Textures}) {
        MenuView& v = add("mods " + std::to_string(static_cast<int>(s)));
        v.tab = Tab::Mods;
        v.mods_segment = s;
    }
    AimPageOpen(add("aim"), -1);
    for (const AimGroup g : AimFrontGroups(m)) {
        if (!AimGroupAlone(m, g)) {
            AimPageOpen(add("aim " + std::to_string(static_cast<int>(g))), static_cast<int>(g));
        }
    }
    return out;
}

/// A sheet with a ring's and a diamond's quarter where the game has them.
std::vector<uint8_t> Sheet() {
    std::vector<uint8_t> out(Mine::kSheetBytes, 0);
    const auto put = [&out](int x, int y, int light, int alpha) {
        y = 63 - y;
        int in = 0;
        for (int bit = 0; bit < 3; bit++) {
            in |= (x >> bit & 1) << (bit * 2) | (y >> bit & 1) << (bit * 2 + 1);
        }
        out[static_cast<std::size_t>((y / 8 * 8 + x / 8) * 64 + in)] =
            static_cast<uint8_t>(light << 4 | alpha);
    };
    for (int y = 0; y < 20; y++) {
        for (int x = 0; x < 20; x++) {
            const int from = (19 - x) * (19 - x) + (19 - y) * (19 - y);
            if (from >= 14 * 14 && from <= 17 * 17) {
                put(44 + x, 28 + y, 15, 15);
            }
        }
    }
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if ((15 - x) + (15 - y) <= 6) {
                put(48 + x, 48 + y, 15, 15);
            }
        }
    }
    return out;
}

} // namespace

TEST_CASE("Menu: a row of another way isn't there", "[menu]") {
    const auto shown = [](Id id) {
        std::string ways;
        for (const auto& [way, letter] :
             {std::pair{Way::AngelsAim, 'a'}, {Way::BigScreen, 's'}, {Way::Window, 'w'}}) {
            if (Mine::RowShown(id, CoreFor(way))) {
                ways += letter;
            }
        }
        return ways;
    };
    CHECK(shown(Id::SwitchToFlat).empty());
    CHECK(shown(Id::ImmersiveMode).empty());
    CHECK(shown(Id::ScreenShape) == "s");
    CHECK(shown(Id::KiuSnapTurn) == "as");
    CHECK(shown(Id::KeepOnScreen) == "s");
    CHECK(shown(Id::WeaponInHand) == "as");
    CHECK(shown(Id::MuzzleFlash) == "as");
    CHECK(shown(Id::Recoil) == "as");
    CHECK(shown(Id::RecoilCharged) == "as");
    CHECK(shown(Id::RecoilRapid) == "as");
    CHECK(shown(Id::CalibrateAim).empty());
    CHECK(shown(Id::KiuReticleSize) == "asw");
    CHECK(shown(Id::KiuHudSize) == "asw");
    CHECK(shown(Id::KiuHudOpacity) == "asw");
    CHECK(shown(Id::HudDepth) == "s");
    CHECK(shown(Id::Synthetic3d).empty()); // the game has 3D of its own
    CHECK(shown(Id::HoloWindow).empty());
    CHECK(shown(Id::KiuBattleScreens) == "sw");
    CHECK(shown(Id::KiuBottomHudHearts) == "asw");
    CHECK(shown(Id::KiuTalkPortraitsOpacity) == "asw");
    CHECK(shown(Id::FoveatedRendering) == "as");
    CHECK(shown(Id::InternalResolution) == "asw");
}

TEST_CASE("Menu: on Big Screen the right stick can aim in place of the beam", "[menu]") {
    const Registered registered;
    const auto rows = [](const MenuModel& m) {
        std::vector<Id> all;
        for (int g = 0; g < static_cast<int>(AimGroup::Count); ++g) {
            const auto page = AimPageRows(m, static_cast<AimGroup>(g));
            all.insert(all.end(), page.rows.begin(), page.rows.end());
            all.insert(all.end(), page.more.begin(), page.more.end());
        }
        return all;
    };
    const auto has = [](const std::vector<Id>& ids, Id id) {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    };
    const auto& mine = CurrentAppMenu().rows;
    const auto row = std::find_if(mine.begin(), mine.end(), [](const auto& r) {
        return std::string_view{r.label} == "Aim With";
    });
    REQUIRE(row != mine.end());
    MenuModel m;
    for (const Way way : {Way::AngelsAim, Way::Window, Way::BigScreen}) {
        m = ModelFor(way);
        m.gyro_aim = 2;
        CHECK(has(rows(m), row->id) == (way == Way::BigScreen));
    }
    row->set(1);
    FillAppRows(m);
    CHECK(has(rows(m), row->id));
    CHECK_FALSE(has(rows(m), Id::LaserSight)); // the beam's
    CHECK_FALSE(has(rows(m), Id::TurnZone));
    CHECK(has(rows(m), Id::GripFreesAim));
    row->set(0);
    FillAppRows(m);
    CHECK(has(rows(m), Id::LaserSight));
    CHECK(has(rows(m), Id::TurnSpeed));
}

TEST_CASE("Menu: Projectiles and Laser Sight are Big Screen's", "[menu]") {
    const Registered registered;
    const auto count = [](const MenuModel& m, AimGroup group, Id id) {
        const auto page = AimPageRows(m, group);
        return std::count(page.rows.begin(), page.rows.end(), id) +
               std::count(page.more.begin(), page.more.end(), id);
    };
    const auto shots = [&](const MenuModel& m) {
        int n = 0;
        for (const Id id : {Id::Projectiles, Id::ProjectileOpacity, Id::ProjectileSize,
                            Id::ProjectileSpeed}) {
            n += static_cast<int>(count(m, AimGroup::Weapon, id));
        }
        return n;
    };
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        m.gyro_aim = 2;
        for (const int view : {0, 1, 2}) { // first person, and Pit from outside
            m.kiu_view = view;
            CHECK(shots(m) == (way == Way::BigScreen ? 4 : 0));
        }
        CHECK(count(m, AimGroup::Aiming, Id::LaserSight) == (way == Way::BigScreen ? 1 : 0));
        CHECK(count(m, AimGroup::Weapon, Id::Recoil) == (way == Way::Window ? 0 : 1));
        m.weapon_in_hand = false;
        CHECK(shots(m) == 0);
        m.weapon_in_hand = true;
        m.gyro_aim = 0;
        CHECK(shots(m) == 0);
    }
}

TEST_CASE("Menu: Weapon in Hand and Muzzle Flash have their rows in both ways in VR", "[menu]") {
    const Registered registered;
    for (const Way way : {Way::AngelsAim, Way::BigScreen}) {
        MenuModel m = ModelFor(way);
        m.gyro_aim = 2;
        m.weapon_in_hand = m.muzzle_flash = true;
        const auto front = [&m](Id id) {
            const auto page = AimPageRows(m, AimGroup::Weapon);
            return std::count(page.rows.begin(), page.rows.end(), id) == 1;
        };
        const auto page = AimPageRows(m, AimGroup::Weapon);
        CHECK(page.rows.size() + 1 <= static_cast<std::size_t>(kAimPageMost));
        for (const Id id : {Id::WeaponOpacity, Id::WeaponSize, Id::WeaponScale,
                            Id::MuzzleFlashSize}) {
            CHECK(std::count(page.more.begin(), page.more.end(), id) == 1);
        }
        CHECK(front(Id::WeaponInHand));
        CHECK(front(Id::MuzzleFlash));
        m.weapon_in_hand = false; // turned off in one way it is off in the other: back on here
        CHECK(front(Id::WeaponInHand));
        CHECK_FALSE(front(Id::MuzzleFlash));
    }
}

TEST_CASE("Menu: Horizontal Turn Speed isn't there while Turning goes in steps", "[menu]") {
    const Registered registered;
    for (const Way way : {Way::AngelsAim, Way::BigScreen}) {
        MenuModel m = ModelFor(way);
        m.gyro_aim = 2;
        const auto there = [&m](AimGroup group, Id id) {
            const auto page = AimPageRows(m, group);
            return std::count(page.rows.begin(), page.rows.end(), id) +
                   std::count(page.more.begin(), page.more.end(), id);
        };
        for (const int snap : {0, 45}) {
            m.kiu_snap_turn = SnapTurnIndexOf(snap);
            CHECK(there(AimGroup::View, Id::KiuSnapTurn) == 1);
            CHECK(there(AimGroup::Aiming, Id::TurnSpeed) == (snap == 0 ? 1 : 0));
        }
    }
}

TEST_CASE("Menu: what only a C-Stick mod does is there with one", "[menu]") {
    static bool mod;
    Mine::SetAimCalls({.mod_in_memory = [] { return mod; }});
    const Registered registered;
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    const auto there = [](const MenuModel& m, Id id) {
        const auto page = AimPageRows(m, AimGroup::Aiming);
        return std::count(page.rows.begin(), page.rows.end(), id) +
                   std::count(page.more.begin(), page.more.end(), id) ==
               1;
    };
    const auto whole = OptionsFor(Id::GyroAim).size();
    for (const bool with : {false, true}) {
        mod = with;
        for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
            now = way;
            const bool aims = with && way == Way::BigScreen; // Angel's Aim leaves the mod out
            CHECK(OptionsFor(Id::GyroAim).size() == (aims ? 3 : 2));
            if (way == Way::Window) {
                continue; // its edges are the mouse's
            }
            MenuModel m = ModelFor(way);
            m.gyro_aim = 2;
            for (const Id id : {Id::TurnZone, Id::TurnZoneFrom, Id::TurnSpeedVertical}) {
                CHECK(there(m, id) == aims);
            }
            const auto view = AimPageRows(m, AimGroup::View);
            CHECK(std::count(view.rows.begin(), view.rows.end(), Id::KiuSnapTurn) ==
                  (aims ? 0 : 1)); // the game turns with a mod
            CHECK((ExplainFor(Id::KeepOnScreen).find("camera turns") != std::string::npos) == aims);
            CHECK(there(m, Id::TurnSpeed));
            CHECK(ExplainFor(Id::TurnSpeed).find("right stick") ==
                  (aims ? std::string::npos : std::size_t{13}));
        }
    }
    CHECK(whole == 2);
    now = before;
    Mine::SetAimCalls({});
}

TEST_CASE("Menu: the plates", "[menu]") {
    const Registered registered;
    const auto labels = [](Way way) {
        std::string out;
        for (const Plate& p : RailPlates(ModelFor(way))) {
            out += p.segment == ModsSegment::AngelsAim ? 'A'
                   : p.segment == ModsSegment::Cheats  ? 'C'
                                                       : static_cast<char>('0' + static_cast<int>(p.tab));
        }
        return out;
    };
    const auto digit = [](Tab tab) { return static_cast<char>('0' + static_cast<int>(tab)); };
    const std::string all = labels(Way::AngelsAim);
    CHECK(all.size() == 8);
    CHECK(all.find('C') + 1 == all.find(digit(Tab::Mods)));
    CHECK(all.back() == digit(Tab::Settings));
    CHECK(all.find(digit(Tab::Games)) == std::string::npos);
    CHECK(all.find(digit(Tab::Homebrew)) == std::string::npos);
    CHECK(labels(Way::BigScreen) == all);
    CHECK(labels(Way::Window).size() == 7);
    CHECK(labels(Way::Window).find(digit(Tab::Position)) == std::string::npos);

    MenuView v;
    for (const Plate& open : RailPlates(ModelFor(Way::AngelsAim))) { // one lit, the one pressed
        OpenPlate(v, open.Index());
        for (const Plate& p : RailPlates(ModelFor(Way::AngelsAim))) {
            CHECK(PlateShows(p, v) == (p.Index() == open.Index()));
        }
    }
    OpenPlate(v, kAimPlateIndex);
    CHECK(OnAimPlate(v));
    OpenPlate(v, static_cast<int>(Tab::Mods)); // Mods itself opens at a segment of its own
    CHECK(v.tab == Tab::Mods);
    CHECK(v.mods_segment == ModsSegment::Mods);
    CHECK_FALSE(SegmentPlateOn(v));

    OpenPlate(v, kSegmentPlateIndex + static_cast<int>(ModsSegment::Cheats));
    CHECK(v.tab == Tab::Mods);
    CHECK(v.mods_segment == ModsSegment::Cheats);
    CHECK(SegmentPlateOn(v));
    CHECK_FALSE(OnAimPlate(v));
    OpenPlate(v, static_cast<int>(Tab::Mods));
    v.mods_segment = ModsSegment::Textures; // chosen there: it stays
    OpenPlate(v, static_cast<int>(Tab::Stats));
    OpenPlate(v, static_cast<int>(Tab::Mods));
    CHECK(v.mods_segment == ModsSegment::Textures);
}

TEST_CASE("Menu: the Cheats page has its buttons in every state", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    MenuView v;
    OpenPlate(v, kSegmentPlateIndex + static_cast<int>(ModsSegment::Cheats));
    const auto ids = [&](const MenuModel& m) {
        std::map<Id, int> out;
        kit.Begin(canvas);
        menu.Draw(kit, m, v);
        for (float y = 1.0f; y < kPanelH; y += 8.0f) {
            for (float x = 1.0f; x < kPanelW; x += 8.0f) {
                out[menu.HitTest(x, y).id]++;
            }
        }
        return out;
    };
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        for (const bool list : {false, true}) {
            for (const DownloadState state : {DownloadState::Idle, DownloadState::Downloading,
                                              DownloadState::Done, DownloadState::Failed}) {
                MenuModel m = ModelFor(way);
                if (!list) {
                    m.mods.cheats.cheats.clear();
                }
                m.mods.cheats.download = state;
                const bool busy = state == DownloadState::Downloading;
                auto hit = ids(m);
                INFO("list " << list << ", state " << static_cast<int>(state));
                CHECK((hit[Id::DownloadCheats] > 0) == !busy);
                CHECK((hit[Id::InstallCheatFile] > 0) == !busy);
                CHECK((hit[Id::AddCheat] > 0) == (list || !busy));
                CHECK((hit[Id::Cheat] > 0) == list);
                CHECK((hit[Id::CheatGroup] > 0) == list);
                CHECK((hit[Id::CheatsOtherVersion] > 0) == list);
                CHECK(hit[Id::CheatsWindow] == 0);
                CHECK(hit[Id::ModsSegment] == 0);
            }
        }
    }
}

TEST_CASE("Menu: Delete Cheats has every cheat but the app's own", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    MenuModel m = ModelFor(Way::BigScreen);
    auto& cheats = m.mods.cheats.cheats;
    cheats.insert(cheats.begin(), {.name = "Own", .source = CheatSource::BuiltIn});
    cheats.push_back({.name = "Mine", .category = "Your Cheats", .unavailable = true});
    MenuView v;
    OpenPlate(v, kSegmentPlateIndex + static_cast<int>(ModsSegment::Cheats));
    v.cheats_other_open = true;
    /// What a press can be on, with the index.
    const auto targets = [&] {
        std::set<std::pair<Id, int>> out;
        for (const bool end : {false, true}) { // of the list
            float& scroll = v.scroll[static_cast<std::size_t>(Tab::Mods)];
            scroll = end ? menu.Layout().max_scroll : 0.0f;
            kit.Begin(canvas);
            menu.Draw(kit, m, v);
            for (float y = 1.0f; y < kPanelH; y += 4.0f) {
                for (float x = 1.0f; x < kPanelW; x += 4.0f) {
                    const Target t = menu.HitTest(x, y);
                    out.emplace(t.id, t.index);
                }
            }
        }
        return out;
    };
    auto on = targets();
    CHECK(on.contains({Id::DeleteCheats, -1}));
    CHECK(on.contains({Id::Cheat, 0}));
    CHECK_FALSE(on.contains({Id::DeleteCheat, 1}));

    v.cheats_delete = true;
    REQUIRE(CheatsDeletePage(m, v));
    on = targets();
    CHECK(ModsPageNameOf(kit, m, v).text == "Delete Cheats");
    CHECK(on.contains({Id::SlotsBack, -1}));
    for (int i = 0; i < static_cast<int>(cheats.size()); i++) {
        INFO(cheats[static_cast<std::size_t>(i)].name);
        CHECK(on.contains({Id::DeleteCheat, i}) == (i != 0)); // greyed and other versions' too
        CHECK_FALSE(on.contains({Id::Cheat, i}));             // nothing to switch here
    }
    for (const Id id : {Id::DeleteCheats, Id::DownloadCheats, Id::AddCheat, Id::InstallCheatFile}) {
        CHECK_FALSE(on.contains({id, -1}));
    }

    v.confirm = {Id::DeleteCheat, 5, "Mine"};
    auto d = CompatConfirmDialog(m, v);
    CHECK(d.kind == ModsDialogKind::DeleteCheat);
    CHECK(d.mod == "Mine");
    CHECK(d.other == "You'd need its code to add it again.");
    on = targets();
    CHECK(on.contains({Id::DialogConfirm, -1}));
    CHECK(menu.Layout().chosen == Target{Id::DialogCancel}); // a moved focus starts there
    v.confirm = {Id::DeleteCheat, 4, "Four"};
    CHECK(CompatConfirmDialog(m, v).other == "You can download it again.");
    v.confirm = {Id::DeleteCheat, 4, "Three"}; // the list changed under it
    CHECK(CompatConfirmDialog(m, v).kind == ModsDialogKind::None);
    v.confirm = {Id::DeleteCheat, 0, "Own"};
    CHECK(CompatConfirmDialog(m, v).kind == ModsDialogKind::None);

    v.confirm = {};
    cheats.resize(1); // nothing left to delete
    CHECK_FALSE(CheatsDeletePage(m, v));
    on = targets();
    CHECK_FALSE(on.contains({Id::DeleteCheats, -1}));
    CHECK(on.contains({Id::AddCheat, -1}));
}

TEST_CASE("Menu: the pages inside Mods have their name and Back in the heading", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    const auto check = [&](const MenuModel& m, const MenuView& v, const std::string& name, Id back,
                           Id button) {
        INFO(name);
        CHECK(ModsPageNameOf(kit, m, v).text == name);
        kit.Begin(canvas);
        menu.Draw(kit, m, v);
        CHECK(menu.HitTest(220.0f, 40.0f).id == back);
        CHECK(menu.HitTest(790.0f, 40.0f).id == button);
        CHECK(menu.HitTest(300.0f, 108.0f).id != Id::ModsSegment);
    };
    MenuModel m = ModelFor(Way::AngelsAim);
    MenuView v;
    OpenPlate(v, static_cast<int>(Tab::Mods));
    CHECK(ModsPageNameOf(kit, m, v).text.empty());
    v.mods_page = ModsPage::Install;
    check(m, v, "Install Mods", Id::ModsBack, Id::InstallFromZip);
    v.mods_segment = ModsSegment::Textures;
    v.textures_page = TexturesPage::Download;
    check(m, v, "Download Packs", Id::TexturesBack, Id::InstallFromZip);
    v.textures_page = TexturesPage::Parts;
    m.mods.textures.parts.title = "A Pack";
    m.mods.textures.parts.all_buttons = true;
    check(m, v, "A Pack", Id::PartsBack, Id::PartsAllOff);
    m.mods.zip.open = m.mods.zip.browse = true;
    m.mods.zip.target = ZipTarget::Cheats;
    OpenPlate(v, kSegmentPlateIndex + static_cast<int>(ModsSegment::Cheats));
    check(m, v, "Install from File", Id::ZipBack, Id::None);
    m.mods.zip.working = true; // nothing to go back to then
    check(m, v, "Install from File", Id::None, Id::None);
}

TEST_CASE("Menu: Settings has no Immersive section, and what acts of it is elsewhere", "[menu]") {
    const Registered registered;
    const auto has = [](const std::vector<Id>& rows, Id id) {
        return std::find(rows.begin(), rows.end(), id) != rows.end();
    };
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        m.motion_clarity_immersive = m.motion_clarity_normal = true;
        INFO("way " << static_cast<int>(way));
        CHECK_FALSE(SectionShown(SettingsSection::Immersive, m));
        const auto graphics = RowIds(Tab::Settings, m, SettingsSection::Graphics);
        const bool aim = way == Way::AngelsAim, screen = way == Way::BigScreen;
        CHECK(has(graphics, Id::ScreenAsPanel) == aim);
        CHECK(has(graphics, Id::MotionClarity) == aim);
        CHECK(has(graphics, Id::MatchBottom) == aim);
        CHECK(has(graphics, Id::MotionClarityNormal) == screen);
        CHECK(has(graphics, Id::MatchBottomNormal) == screen);
        CHECK(has(AimPageRows(m, AimGroup::View).more, Id::CameraPullback) == aim);
        for (const int hud : {0, 1}) { // On Screen, In View
            m.kiu_hud = hud;
            const auto more = AimPageRows(m, AimGroup::Hud).more;
            CHECK(has(more, Id::HudSpacingX) == (aim && hud == 0));
            CHECK(has(more, Id::HudSpacingY) == (aim && hud == 0));
        }
        CHECK(AimPageUnplaced(m).empty());
    }
}

TEST_CASE("Menu: no row speaks of Azahar VR's modes or window", "[menu]") {
    const Registered registered;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        m.kiu_hud = 0;
        m.motion_clarity_immersive = m.motion_clarity_normal = true;
        std::vector<Id> ids;
        const auto add = [&ids](const std::vector<Id>& more) {
            ids.insert(ids.end(), more.begin(), more.end());
        };
        add(RowIds(Tab::Position, m, SettingsSection::General));
        add(RowIds(Tab::Settings, m, SettingsSection::General));
        add(RowIds(Tab::Settings, m, SettingsSection::Graphics));
        for (int g = 0; g < static_cast<int>(AimGroup::Count); g++) {
            const AimPage page = AimPageRows(m, static_cast<AimGroup>(g));
            add(page.rows);
            add(page.more);
        }
        std::erase(ids, Id::AboutApp); // the program's name, set by the program
        for (const Id id : ids) {
            const std::string text = LabelFor(id) + " | " + ExplainFor(id);
            INFO(text);
            for (const char* word : {"Immersive", "Full (6DoF)", "Full mode", "Wide mode", "Azahar"}) {
                CHECK(text.find(word) == std::string::npos);
            }
        }
    }
    unsigned rates = 0;
    for (std::size_t i = 0; i < FrameXr::RefreshRate::kHz.size(); i++) {
        rates |= 1u << i;
    }
    CHECK(RefreshRateOptions(rates).front() == "Default");
}

TEST_CASE("Menu: Aiming's words and Gyro Sensitivity by way", "[menu]") {
    const Registered registered;
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        now.store(way);
        MenuModel m = ModelFor(way);
        m.gyro_aim = 2;
        const bool window = way == Way::Window;
        CHECK(UprisingVr::Menu::RowShown(Id::GyroSensitivity, m.core) == !window);
        CHECK(UprisingVr::Menu::RowShown(Id::GyroAim, m.core));
        CHECK((ExplainFor(Id::GyroAim).find("mouse") != std::string::npos) == window);
        CHECK(AimGroupValue(m, AimGroup::Aiming) == "Direct Aim");
    }
    now.store(before);
}

TEST_CASE("Menu: a cheats download says how far it is, a failure what to do", "[menu]") {
    CheatsModel m;
    CHECK(DownloadPercent(m) == 0);
    m.done = 1;
    m.total = 2;
    CHECK(DownloadPercent(m) == 50);
    m.done = 5;
    CHECK(DownloadPercent(m) == 100);
    for (const auto why : {CheatsFailure::Other, CheatsFailure::NoConnection, CheatsFailure::TooMany}) {
        CHECK(FailureText(why).back() == '.');
    }
    // Whole, with a list and without.
    const Registered registered;
    TabMenu menu;
    Kit kit(1.0f);
    frame_xr::ui::Canvas cv;
    cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    for (const bool list : {false, true}) {
        for (const auto why :
             {CheatsFailure::Other, CheatsFailure::NoConnection, CheatsFailure::TooMany}) {
            MenuModel model = ModelFor(Way::AngelsAim);
            if (!list) {
                model.mods.cheats.cheats.clear();
            }
            model.mods.cheats.download = DownloadState::Failed;
            model.mods.cheats.failure = why;
            MenuView v;
            v.tab = Tab::Mods;
            v.mods_segment = ModsSegment::Cheats;
            std::vector<DrawnText> texts;
            kit.Begin(cv);
            kit.RecordText(&texts);
            menu.Draw(kit, model, v);
            kit.RecordText(nullptr);
            CHECK(std::any_of(texts.begin(), texts.end(),
                              [&](const DrawnText& t) { return t.text == FailureText(why); }));
        }
    }
}

TEST_CASE("Menu: an Angel's Aim page another way doesn't have shows its front", "[menu]") {
    const Registered registered;
    const MenuModel aim = ModelFor(Way::AngelsAim), window = ModelFor(Way::Window);
    const std::vector<AimGroup> have = AimFrontGroups(aim), left = AimFrontGroups(window);
    CHECK(left.size() < have.size());
    for (const AimGroup g : have) {
        MenuView v;
        AimPageOpen(v, static_cast<int>(g));
        INFO("group " << static_cast<int>(g));
        CHECK(AimPageShown(aim, v).group == static_cast<int>(g));
        const bool there = std::find(left.begin(), left.end(), g) != left.end();
        CHECK(AimPageShown(window, v).group == (there ? static_cast<int>(g) : -1));
        // The front view has a lone row itself; there is nothing to open.
        AimPageOpen(v, -1);
        CHECK(AimPagePress(window, v, static_cast<int>(g)) == (there && !AimGroupAlone(window, g)));
        CHECK(AimPageRows(aim, g).more.size() != 1); // no page for one row
    }
}

TEST_CASE("Menu: a battle's rows outside Angel's Aim", "[menu]") {
    const Registered registered;
    VideoCore::KiuEffects::g_live.wanted.store(true); // as the app starts
    for (const Way way : {Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        m.kiu_hud = 0; // Angel's Aim's own choice
        const auto rows = [&m](AimGroup g) {
            const AimPage page = AimPageRows(m, g);
            std::vector<Id> out = page.rows;
            out.insert(out.end(), page.more.begin(), page.more.end());
            return out;
        };
        std::vector<Id> hud = rows(AimGroup::Hud);
        REQUIRE(hud.size() == 18);
        CHECK(hud[0] == Id::KiuHudSize);
        CHECK(hud[1] == Id::KiuHudOpacity);
        const auto labels = [](const std::vector<Id>& ids, std::size_t from) {
            std::string out;
            for (std::size_t i = from; i < ids.size(); ++i) {
                out += LabelFor(ids[i]) + "|";
            }
            return out;
        };
        CHECK(labels(hud, 2) == "Health Bar|Score|View Hint|Active Powers|Autosave Icon|Wi-Fi Icon|"
                                "Battery Icon|Health Bar Left/Right|Health Bar Height|"
                                "Score Left/Right|Score Height|Subtitle Left/Right|"
                                "Subtitle Height|Active Powers Left/Right|Active Powers Height|"
                                "HUD Places|");
        for (const AimGroup g : {AimGroup::Hud, AimGroup::BottomScreen}) {
            const AimPage page = AimPageRows(m, g);
            CHECK(page.rows.size() + (page.more.empty() ? 0 : 1) <=
                  static_cast<std::size_t>(kAimPageMost));
        }
        const std::vector<Id> below = rows(AimGroup::BottomScreen);
        REQUIRE(below.size() == 19);
        CHECK(std::vector(below.begin(), below.begin() + 4) ==
              std::vector{Id::KiuBattleScreens, Id::KiuBottomHudHearts, Id::KiuBottomHudItems,
                          Id::KiuBottomHudPopup});
        CHECK(labels(below, 4) == "Power Menu|Special Attack|Character Portraits|"
                                  "Character Portraits Opacity|Power Menu Left/Right|"
                                  "Power Menu Height|Power Menu Opacity|"
                                  "Character Portraits Size|Match|"
                                  "Hearts and Intensity Left/Right|Hearts and Intensity Height|"
                                  "Held Item Left/Right|Held Item Height|"
                                  "Character Portraits Left/Right|Character Portraits Height|");
        namespace Hud = UprisingVr::Hud;
        Hud::g_power_menu.store(0); // Off: nothing to place
        CHECK(rows(AimGroup::BottomScreen).size() == 16);
        Hud::g_power_menu.store(1);
        m.kiu_bottom_hud_items = false; // it has them all
        CHECK(rows(AimGroup::BottomScreen).size() == 12);
        m.kiu_bottom_hud_items = true;
        m.kiu_battle_screens = 1; // the bottom screen has its parts itself
        MenuView v;               // chosen on the page: it stays open
        AimPageOpen(v, static_cast<int>(AimGroup::BottomScreen));
        CHECK(AimPageShown(m, v).group == static_cast<int>(AimGroup::BottomScreen));
        CHECK(rows(AimGroup::Hud).empty());
        std::vector<Id> both = rows(AimGroup::BottomScreen);
        if (way == Way::Window) {
            REQUIRE(both.size() == 2);
            CHECK(std::string(LabelFor(both.back())) == "Screen Layout");
            both.pop_back();
        }
        CHECK(both == std::vector{Id::KiuBattleScreens});
    }
}

TEST_CASE("Menu: where the HUD's parts are, and back", "[menu][places]") {
    const Registered registered;
    namespace Hud = UprisingVr::Hud;
    namespace FrameWay = Common::FrameWay;
    VideoCore::KiuEffects::g_live.wanted.store(true);
    const auto& rows = CurrentAppMenu().rows;
    const int first = static_cast<int>(Id::AppRow) + 96;
    const auto button = std::find_if(rows.begin(), rows.end(), [](const AppRow& r) {
        return std::string_view{r.label} == "HUD Places";
    });
    REQUIRE(button != rows.end());
    REQUIRE(button->also);
    const Way was = FrameWay::g_now.way.load();
    for (const Way way : {Way::BigScreen, Way::Window, Way::AngelsAim}) {
        FrameWay::g_now.way.store(way);
        const MenuModel m = ModelFor(way);
        const bool aim = way == Way::AngelsAim;
        int shown = 0;
        for (const AppRow& row : rows) {
            if (static_cast<int>(row.id) < first || row.kind != AppRow::Kind::Slider) {
                continue;
            }
            INFO(row.label << " " << static_cast<int>(row.id) - first);
            CHECK((row.more && row.last));
            if (!row.shown(m)) {
                continue;
            }
            shown++;
            const float most = aim ? 40.0f : 100.0f;
            CHECK((row.range.min == -most && row.range.max == most));
            CHECK(row.text(-7.0f) == (aim ? "-7\u00B0" : "-7%"));
            CHECK(row.get() == 0);
            for (const int to : {-1000, 1000, 5}) {
                row.set(to);
                CHECK(row.get() == std::clamp(to, -static_cast<int>(most), static_cast<int>(most)));
            }
        }
        // Angel's Aim: what Azahar VR has no row for.
        CHECK(shown == (aim ? 7 : 14));
        CHECK(button->shown(m));
        if (aim) { // side by side, like Azahar VR's own pairs
            MenuModel page = m;
            FillAppRows(page);
            const auto more = AimPageRows(page, AimGroup::Hud).more;
            const auto at = std::find(more.begin(), more.end(), Id::KiuSubtitleHeight);
            REQUIRE((at != more.begin() && at != more.end()));
            CHECK(std::string{LabelFor(at[-1])} == "Subtitle Left/Right");
            CHECK(std::count(more.begin(), more.end(), at[-1]) == 1);
        }
        Hud::g_power_across.store(12);
        auto& v = Settings::values;
        v.vr_kiu_bar_height.SetValue(9);
        v.vr_kiu_hud_linked.SetValue(false);
        const auto also = button->also();
        CHECK(also == (aim ? std::vector<std::pair<Id, int>>{{Id::KiuBarHeight,
                                                              v.vr_kiu_bar_height.GetDefault()}}
                           : std::vector<std::pair<Id, int>>{}));
        button->set(1);
        for (const Hud::PlaceSet& place : Hud::g_places) {
            CHECK((place.across.load() == 0 && place.height.load() == 0));
        }
        CHECK(Hud::g_power_across.load() == (aim ? 12 : 0));
        Hud::g_power_across.store(0);
        CHECK_FALSE(v.vr_kiu_hud_linked.GetValue()); // no place
        v.vr_kiu_hud_linked.SetValue(v.vr_kiu_hud_linked.GetDefault());
        v.vr_kiu_bar_height.SetValue(v.vr_kiu_bar_height.GetDefault());
    }
    FrameWay::g_now.way.store(was);
}

TEST_CASE("Menu: the aiming's own pages", "[menu]") {
    const Registered registered;
    const auto labels = [](const MenuModel& m, AimGroup g) {
        std::vector<std::string> out;
        for (const Id id : AimPageRows(m, g).rows) {
            out.push_back(LabelFor(id));
        }
        return out;
    };
    using Strings = std::vector<std::string>;
    using G = AimGroup;

    MenuModel m = ModelFor(Way::Window);
    m.gyro_aim = 2;
    FillAppRows(m);
    CHECK(AimPagesOf(m, G::Aiming) == std::vector{G::Mouse, G::RightStick, G::Gyro});
    CHECK(labels(m, G::Mouse) ==
          Strings{"On Land", "Speed on Land", "Invert Horizontal", "Invert Vertical"});
    CHECK(labels(m, G::RightStick) == Strings{"Speed in the Air", "Speed on Land", "Dead Zone",
                                              "Invert Horizontal", "Invert Vertical"});
    CHECK(labels(m, G::Gyro) == Strings{"Gyro", "Speed in the Air", "Speed on Land",
                                        "Invert Horizontal", "Invert Vertical", "Calibrate Gyro"});
    MenuModel held = m;
    held.app_rows[7] = 2; // Gyro: While Held
    CHECK(labels(held, G::Gyro)[1] == "Gyro Button");
    CHECK(AimPageRows(m, G::Aiming).more.empty()); // the turning at the edges is Free Reticle's
    const AppRow& land = CurrentAppMenu().rows.front();
    land.set(1);
    FillAppRows(m);
    CHECK(AimGroupValue(m, G::Mouse) == "Free Reticle");
    CHECK(AimPageRows(m, G::Mouse).rows ==
          std::vector{land.id, Id::TurnZone, Id::TurnSpeed, Id::TurnSpeedVertical});
    land.set(0);
    FillAppRows(m);

    // There and back.
    MenuView v;
    AimPageOpen(v, static_cast<int>(G::Aiming));
    CHECK(AimPagePress(m, v, static_cast<int>(G::Gyro)));
    CHECK(AimPageShown(m, v).group == static_cast<int>(G::Gyro));
    CHECK(AimPageBack(m, v));
    CHECK(AimPageShown(m, v).group == static_cast<int>(G::Aiming));
    CHECK(AimPageBack(m, v));
    CHECK(AimPageShown(m, v).group == -1);
    CHECK_FALSE(AimPagePress(m, v, static_cast<int>(G::Gyro))); // not from the front view

    m.core.way = Way::BigScreen;
    CHECK(AimPagesOf(m, G::Aiming) == std::vector{G::RightStick, G::Gyro});
    m.gyro_aim = 1; // then this part of the app stays out
    CHECK(AimPagesOf(m, G::Aiming).empty());
    m = ModelFor(Way::AngelsAim);
    m.gyro_aim = 2;
    CHECK(AimPagesOf(m, G::Aiming).empty());

    // A slider's ends are the value's.
    int checked = 0;
    for (const AppRow& row : CurrentAppMenu().rows) {
        if (row.kind != AppRow::Kind::Slider || row.section != SettingsSection::Count ||
            row.group == G::BottomScreen || // the characters' size
            static_cast<int>(row.id) >= static_cast<int>(Id::AppRow) + 80) { // play_rows.cpp's
            continue;
        }
        const int was = row.get();
        for (const float end : {row.range.min, row.range.max}) {
            row.set(static_cast<int>(end));
            CHECK(row.get() == static_cast<int>(end));
        }
        const auto known = UprisingVr::Aim::Rows();
        CHECK(std::any_of(known.begin(), known.end(), [&](const auto& r) {
            return r.number && std::lround(r.min * 100.0f) == std::lround(row.range.min) &&
                   std::lround(r.max * 100.0f) == std::lround(row.range.max);
        }));
        row.set(was);
        checked++;
    }
    CHECK(checked == 6);
}

TEST_CASE("Menu: Frame Rate is the window's, greyed where the display has no more", "[menu]") {
    const Registered registered;
    const auto& rows = CurrentAppMenu().rows;
    const auto row = std::find_if(rows.begin(), rows.end(), [](const AppRow& r) {
        return std::string_view{r.label} == "Frame Rate";
    });
    REQUIRE(row != rows.end());
    CHECK(row->section == SettingsSection::Graphics);
    CHECK((row->shown(ModelFor(Way::Window)) && !row->shown(ModelFor(Way::BigScreen)) &&
           !row->shown(ModelFor(Way::AngelsAim))));
    CHECK(row->get() == 0);

    MenuModel m = ModelFor(Way::Window);
    FillAppRows(m);
    CHECK(m.locked[static_cast<std::size_t>(row->id)] == Lock::None);
    UprisingVr::Menu::SetAppCalls({.no_display_rate = [] { return std::string{"No."}; }});
    FillAppRows(m);
    CHECK(m.locked[static_cast<std::size_t>(row->id)] == Lock::AppSays);
    UprisingVr::Menu::SetAppCalls({});
}

TEST_CASE("Menu: the window's own keys are what nobody changed", "[menu]") {
    using namespace FrameXr::Input;
    namespace Aim = UprisingVr::Aim;
    const GamepadMapping standard = DefaultMouseMapping(), own = Aim::DefaultMouse();
    GamepadMapping saved = standard;
    saved.mode = 1; // a row of the mouse's, no binding
    saved.enabled = false;
    const GamepadMapping shown = SwapBindings(saved, standard, own);
    CHECK(shown.buttons == own.buttons);
    CHECK(shown.touch == own.touch);
    CHECK(shown.mode == 1);
    CHECK_FALSE(shown.enabled);
    CHECK(SwapBindings(shown, own, standard) == saved);
    GamepadMapping changed = own;
    changed.buttons[Settings::NativeButton::A] = 0;
    CHECK(SwapBindings(changed, own, standard) == changed); // kept as the player made it
}

TEST_CASE("Menu: Aspect Ratio's values", "[menu]") {
    const Registered registered;
    const auto names = ShapeOptions();
    REQUIRE(names.size() == 6);
    CHECK(names.back() == kUltrawideShape);
    CHECK(ShapeValueAt(ShapeIndexOf(7)) == 7);
    CHECK(ShapeIndexOf(4) == -1); // 3:2 isn't offered
    // The window's own row has the same.
    const auto& rows = CurrentAppMenu().rows;
    const auto window = std::find_if(rows.begin(), rows.end(), [](const AppRow& row) {
        return std::string_view{row.label} == "Aspect Ratio";
    });
    REQUIRE(window != rows.end());
    CHECK(window->options == names);
}

TEST_CASE("Menu: every page has its clicks inside, none cut by another", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        const MenuModel m = ModelFor(way);
        for (const Opened& page : PagesOf(m)) {
            INFO("way " << static_cast<int>(way) << ", " << page.name);
            kit.Begin(canvas);
            menu.Draw(kit, m, page.view);
            const auto& hits = menu.Hits();
            CHECK(hits.size() > 6);
            for (std::size_t i = 0; i < hits.size(); i++) {
                const Rect& a = hits[i].r;
                const bool inside =
                    a.x0 >= 0.0f && a.y0 >= 0.0f && a.x1 <= kPanelW && a.y1 <= kPanelH;
                INFO("id " << static_cast<int>(hits[i].t.id) << " index " << hits[i].t.index);
                CHECK(inside);
                for (std::size_t j = i + 1; j < hits.size(); j++) {
                    const Rect& b = hits[j].r;
                    const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
                    const float h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
                    const auto in = [w, h](const Rect& r) {
                        return w >= r.W() - 0.5f && h >= r.H() - 0.5f;
                    };
                    INFO("and id " << static_cast<int>(hits[j].t.id) << " index "
                                   << hits[j].t.index);
                    const bool cut = w > 8.0f && h > 8.0f && !in(a) && !in(b);
                    CHECK_FALSE(cut);
                }
            }
        }
    }
}

namespace {

/// A control as the look drew it.
struct Shown {
    std::string part;
    Rect r;
    Rect clip;
    bool with_value = false;
};
std::vector<Shown> shown;
Parts mine;

void Note(const Kit& kit, const char* part, const Rect& r, State state, bool with_value = false) {
    if (state != State::Disabled) {
        shown.push_back({part, r, kit.Clipped(), with_value});
    }
}

/// The app's look, noting where its controls are drawn.
Look Noting() {
    Look look = CurrentLook();
    mine = look.parts;
    look.parts.button = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon,
                           const std::string& label, State st, Type t) {
        Note(k, "button", r, st);
        mine.button(k, r, b, icon, label, st, t);
    };
    look.parts.segmented = [](Kit& k, const Rect& r, const std::vector<std::string>& options,
                              int selected, int hover, int pressed, bool disabled) {
        const std::vector<float> e = mine.segment_edges(k, r, options);
        for (std::size_t i = 0; i < options.size(); i++) {
            Note(k, "choice", {e[i] + 3.0f, r.y0, e[i + 1] - 3.0f, r.y1},
                 disabled ? State::Disabled : State::Rest);
        }
        mine.segmented(k, r, options, selected, hover, pressed, disabled);
    };
    look.parts.toggle = [](Kit& k, const Rect& r, bool on, State st) {
        Note(k, "switch", {r.x1 - std::max(r.W(), 104.0f), r.y0, r.x1, r.y1}, st);
        mine.toggle(k, r, on, st);
    };
    look.parts.slider = [](Kit& k, const Rect& r, float t, const std::string& value, State st,
                           int stops, bool with_value) {
        Note(k, "slider", r, st, with_value);
        mine.slider(k, r, t, value, st, stops, with_value);
    };
    look.parts.menu_button = [](Kit& k, const Rect& r, const std::string& value, bool open,
                                State st, bool recommended) {
        Note(k, "menu button", r, st);
        mine.menu_button(k, r, value, open, st, recommended);
    };
    look.parts.menu = [](Kit& k, const Rect& box, const std::vector<std::string>& options,
                         int selected, int hover, int recommended) {
        shown.clear(); // it covers the page and takes every click
        for (std::size_t i = 0; i < options.size(); i++) {
            Note(k, "menu item", Kit::MenuItem(box, i), State::Rest);
        }
        mine.menu(k, box, options, selected, hover, recommended);
    };
    return look;
}

} // namespace

TEST_CASE("Menu: both ends of every control are clicked where the look draws them", "[menu]") {
    const Registered registered;
    SetLook(Noting());
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    std::map<std::string, int> count;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        m.autosave = true;
        m.quick_load_available = true;
        std::vector<Opened> pages = PagesOf(m);
        Opened open{"open menu", {}};
        open.view.tab = Tab::Settings;
        open.view.section = SettingsSection::Graphics;
        open.view.open_menu = Id::InternalResolution;
        pages.push_back(open);
        for (Opened& page : pages) {
            float& scroll = page.view.scroll[static_cast<std::size_t>(page.view.tab)];
            scroll = 0.0f;
            if (page.view.open_menu != Id::None) { // opened where its row is in view
                MenuView closed = page.view;
                closed.open_menu = Id::None;
                const auto row_on_view = [&] {
                    kit.Begin(canvas);
                    menu.Draw(kit, m, closed);
                    for (float y = 0.0f; y < kPanelH; y += 4.0f) {
                        if (menu.HitTest(700.0f, y).id == page.view.open_menu) {
                            return true;
                        }
                    }
                    return false;
                };
                float& at = closed.scroll[static_cast<std::size_t>(closed.tab)];
                while (!row_on_view() && at < menu.MaxScroll()) {
                    at += 48.0f;
                }
                scroll = at;
            }
            for (;; scroll += 48.0f) {
                shown.clear();
                kit.Begin(canvas);
                menu.Draw(kit, m, page.view);
                for (const Shown& c : shown) {
                    if (!c.clip.Contains(c.r.x0 + 1.0f, c.r.y0 + 1.0f) ||
                        !c.clip.Contains(c.r.x1 - 1.0f, c.r.y1 - 1.0f)) {
                        continue; // cut by the list's end
                    }
                    INFO("way " << static_cast<int>(way) << ", " << page.name << " at " << scroll
                                << ": " << c.part << " from " << c.r.x0 << "," << c.r.y0 << " to "
                                << c.r.x1 << "," << c.r.y1);
                    const Target left = menu.HitTest(c.r.x0 + 1.0f, c.r.Cy());
                    const Target right = menu.HitTest(c.r.x1 - 1.0f, c.r.Cy());
                    CHECK(left.id != Id::None);
                    CHECK(left == right);
                    count[c.part]++;
                    if (c.part == "slider") {
                        const SliderEnds e = mine.slider_ends(kit, c.r, c.with_value);
                        const float from = e.x0 + e.inset, to = e.x1 - e.inset; // the knob's middle
                        CHECK(menu.SliderAt(left.id, from) <= 0.01f);
                        CHECK(menu.SliderAt(left.id, from + 6.0f) > 0.0f);
                        CHECK(menu.SliderAt(left.id, to) >= 0.99f);
                        CHECK(menu.SliderAt(left.id, to - 6.0f) < 1.0f);
                    }
                }
                if (scroll >= menu.MaxScroll() || page.view.open_menu != Id::None) {
                    break;
                }
            }
        }
    }
    CHECK(count["button"] > 0);
    CHECK(count["choice"] > 50);
    CHECK(count["switch"] > 20);
    CHECK(count["slider"] > 50);
    CHECK(count["menu button"] > 5);
    CHECK(count["menu item"] > 5);
}

TEST_CASE("Menu: the game's reticle out of its texture", "[menu]") {
    CHECK_FALSE(Mine::ReticleFrom({}));
    CHECK_FALSE(Mine::ReticleFrom(std::vector<uint8_t>(Mine::kSheetBytes, 0)));    // not loaded yet
    CHECK_FALSE(Mine::ReticleFrom(std::vector<uint8_t>(Mine::kSheetBytes, 0xFF))); // another one
    const auto r = Mine::ReticleFrom(Sheet());
    REQUIRE(r);
    REQUIRE(r->w == 40);
    REQUIRE(r->h == 40);
    const auto at = [&r](int x, int y) {
        return &r->rgba[static_cast<std::size_t>((y * 40 + x) * 4)];
    };
    CHECK(at(0, 0)[3] == 0);
    CHECK(at(20, 20)[3] == 255);
    CHECK(at(20, 20)[0] == 255); // red
    CHECK(at(20, 20)[1] < 40);
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < 40; x++) {
            if (!std::equal(at(x, y), at(x, y) + 4, at(39 - x, y)) ||
                !std::equal(at(x, y), at(x, y) + 4, at(x, 39 - y))) {
                FAIL("not the same on both sides at " << x << ", " << y);
            }
        }
    }
}

namespace {

using FrameXr::Vis::CtrlPart;
namespace NB = Settings::NativeButton;

/// "Fire|In the Air: Special Attack" of the label at a part.
std::string LabelAt(const MenuModel& m, int hand, CtrlPart part) {
    const auto d = Mine::ControllersDiagram(m);
    const auto* label = FrameXr::Vis::FindDiagramLabel(d.pages[0], hand, part);
    std::string out;
    if (label) {
        for (const auto& l : label->lines) {
            out += (out.empty() ? "" : "|") + (l.key.empty() ? "" : l.key + ": ") + l.action;
        }
    }
    return out;
}
std::string RowOf(const std::vector<FrameXr::Vis::HelpRow>& rows, const std::string& control) {
    for (const auto& r : rows) {
        if (r.control == control) {
            return r.action;
        }
    }
    return "none";
}
std::string PadOf(const std::vector<Mine::PadLabel>& labels, const std::string& key) {
    for (const auto& l : labels) {
        if (l.key == key) {
            return l.action;
        }
    }
    return "none";
}

FrameXr::Vis::HelpBindings g_bindings;
/// The player's own mapping while it lives.
struct Mapped {
    explicit Mapped(const Mine::ControlsCalls& calls) {
        Mine::SetControlsCalls(calls);
    }
    ~Mapped() {
        Mine::SetControlsCalls({});
    }
};

} // namespace

TEST_CASE("Controls: the controllers say what a button does in the game", "[menu]") {
    MenuModel m = ModelFor(Way::AngelsAim);
    m.gyro_aim = 2;
    m.motion_controls = 1;
    m.trigger_layout = 1; // Fire and Power
    CHECK(LabelAt(m, 1, CtrlPart::Trigger) == "Fire");
    CHECK(LabelAt(m, 0, CtrlPart::Trigger) == "Use Power|In the Air: Special Attack");
    CHECK(LabelAt(m, 0, CtrlPart::Bumper) == "Previous Power");
    CHECK(LabelAt(m, 1, CtrlPart::Bumper) == "Next Power");
    CHECK(LabelAt(m, 0, CtrlPart::Stick) == "Move|Flick: Dash");
    CHECK(LabelAt(m, 1, CtrlPart::Stick) == "Turn");
    CHECK(LabelAt(m, 1, CtrlPart::Menu) == "Pause|Hold: This Menu");
    CHECK(LabelAt(m, 0, CtrlPart::View) == "Pause");
    CHECK(LabelAt(m, 0, CtrlPart::Dpad) ==
          "Left: Previous Power|Right: Next Power|Down: Use Power|Up: Fire|"
          "In the Air: Special Attack");
    CHECK(LabelAt(m, 1, CtrlPart::A) == "A: Back|B: Confirm|X: Fire (Air)|Y: Change View");
    CHECK(LabelAt(m, 1, CtrlPart::Grip) == "Free the Aim");
    CHECK(LabelAt(m, 0, CtrlPart::Grip).empty());

    m.motion_controls = 2; // the left hand aims
    CHECK(LabelAt(m, 0, CtrlPart::Trigger) == "Fire");
    CHECK(LabelAt(m, 1, CtrlPart::Trigger) == "Use Power|In the Air: Special Attack");
    CHECK(LabelAt(m, 0, CtrlPart::Bumper) == "Previous Power");
    CHECK(LabelAt(m, 0, CtrlPart::Grip) == "Free the Aim");

    m.trigger_layout = 0; // Original: either trigger fires
    CHECK(LabelAt(m, 0, CtrlPart::Trigger) == "Fire");
    CHECK(LabelAt(m, 1, CtrlPart::Trigger) == "Fire");
    CHECK(LabelAt(m, 0, CtrlPart::Bumper) == "Fire");
    CHECK(LabelAt(m, 1, CtrlPart::Bumper).empty()); // R does nothing

    m.gyro_aim = 0;
    m.trigger_layout = 1; // not while Aiming is off
    CHECK(LabelAt(m, 0, CtrlPart::Trigger) == "Touch Bottom Screen");
    CHECK(LabelAt(m, 1, CtrlPart::Trigger) == "Fire|Touch Bottom Screen");
    CHECK(LabelAt(m, 0, CtrlPart::Bumper) == "Fire");

    m.face_buttons = 1; // By Label
    m.kiu_dodge = 2;
    CHECK(LabelAt(m, 1, CtrlPart::B) ==
          "A: Confirm|B: Back, Dodge|X: Change View|Y: Fire (Air)");

    MenuModel screen = ModelFor(Way::BigScreen);
    screen.gyro_aim = 2;
    CHECK(LabelAt(screen, 1, CtrlPart::Stick) == "Turn");
    CHECK(LabelAt(screen, 0, CtrlPart::Grip) == "Move a Screen");
    screen.trigger_layout = 1;
    CHECK(LabelAt(screen, 0, CtrlPart::Trigger) == "Use Power|In the Air: Special Attack");
    CHECK(LabelAt(screen, 0, CtrlPart::Bumper) == "Previous Power"); // they rest in the air
    CHECK(LabelAt(screen, 1, CtrlPart::Bumper) == "Next Power");
    screen.gyro_aim = 0;
    CHECK(LabelAt(screen, 1, CtrlPart::Stick) == "Aim|On Land: Turn");
}

TEST_CASE("Controls: the controllers' bumpers rest in the air on Big Screen", "[menu]") {
    // The shared bridge with what keys.cpp gives it. Angel's Aim has its own word for the air.
    using namespace FrameXr::Input;
    constexpr uint64_t kMs = 1'000'000;
    static std::optional<PadTriggers> triggers;
    struct Restore {
        PadTriggersFn before = g_pad_triggers.load();
        ~Restore() {
            g_pad_triggers = before;
        }
    } restore;
    g_pad_triggers = nullptr;
    InputBridge bridge;
    PanelGeometry panels;
    GyroAimFrame aim{.mode = GyroAimMode::LightGun, .kiu_fire_and_power = true};
    InputFrame frame;
    const auto left_bumper = [&] {
        frame.hand[0].bumper = true;
        frame.time_ns += 11 * kMs;
        const ControlState out =
            bridge.Process(frame, panels, nullptr, nullptr, nullptr, &aim).controls;
        frame.hand[0].bumper = false;
        frame.time_ns += 200 * kMs;
        bridge.Process(frame, panels, nullptr, nullptr, nullptr, &aim);
        return std::pair{out.Get(Control::DpadLeft), out.Get(Control::BumperL)};
    };
    using Presses = std::pair<bool, bool>; // the previous power, L
    CHECK(left_bumper() == Presses{true, false}); // Azahar VR: nothing set
    triggers = PadTriggers{.fire_and_power = true};
    g_pad_triggers = +[] { return triggers; };
    CHECK(left_bumper() == Presses{true, false});
    triggers->air = true;
    CHECK(left_bumper() == Presses{false, false});
    aim.kiu_fire_and_power = false; // Original
    CHECK(left_bumper() == Presses{false, true});
    aim.kiu_fire_and_power = true;
    triggers = std::nullopt; // Angel's Aim: only its own word counts
    CHECK(left_bumper() == Presses{true, false});
    aim.kiu_air = true;
    CHECK(left_bumper() == Presses{false, false});
    bridge.Release();
}

TEST_CASE("Controls: Aim With and Flick to Dash change what a stick is said to do", "[menu]") {
    const Registered registered;
    const auto set = [](std::string_view label, int value) {
        const auto& rows = CurrentAppMenu().rows;
        const auto row =
            std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return label == r.label; });
        REQUIRE(row != rows.end());
        row->set(value);
    };
    for (const Way way : {Way::BigScreen, Way::AngelsAim}) {
        const bool screen = way == Way::BigScreen;
        MenuModel m = ModelFor(way);
        m.gyro_aim = 2;
        FillAppRows(m);
        CHECK(LabelAt(m, 1, CtrlPart::Stick) == "Turn");
        CHECK(LabelAt(m, 0, CtrlPart::Stick) == "Move|Flick: Dash");
        CHECK(RowOf(Mine::ShortcutRows(m), "Flick Left Stick") == "Dash");
        set("Aim With", 1);
        set("Flick to Dash", 0);
        FillAppRows(m);
        CHECK(LabelAt(m, 1, CtrlPart::Stick) == (screen ? "Aim|On Land: Turn" : "Turn"));
        CHECK(LabelAt(m, 0, CtrlPart::Stick) == (screen ? "Move" : "Move|Flick: Dash"));
        CHECK(RowOf(Mine::ShortcutRows(m), "Flick Left Stick") == (screen ? "none" : "Dash"));
        set("Aim With", 0);
        set("Flick to Dash", 1);
    }
}

TEST_CASE("Menu: Dodge names Left Ctrl only where that key dodges", "[menu]") {
    const Registered registered;
    static FrameXr::Input::GamepadMapping keys;
    keys = UprisingVr::Aim::DefaultKeys();
    const Mapped mapped({.keys = [] { return keys; }});
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    const auto named = [&now](Way way) {
        now.store(way);
        return ExplainFor(Id::KiuDodge).find("Left Ctrl") != std::string::npos;
    };
    CHECK(named(Way::Window));
    CHECK_FALSE(named(Way::BigScreen));
    CHECK_FALSE(named(Way::AngelsAim));
    keys.buttons[NB::A] = 29; // the player's own
    CHECK_FALSE(named(Way::Window));
    now.store(before);
}

TEST_CASE("Menu: Fast Forward's tooltip names buttons that turn it on", "[menu]") {
    const Registered registered;
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        now = way;
        CHECK((ExplainFor(Id::FastForwardSpeed).find("Right Trigger") != std::string::npos) ==
              (way != Way::Window));
    }
    {
        const Mapped mapped({.pad = [](Mine::PadNow&) { return true; }}); // in the window too
        CHECK(ExplainFor(Id::FastForwardSpeed).find("Right Trigger") != std::string::npos);
    }
    now = before;
}

TEST_CASE("Menu: Hide Secondary Screen's tooltip says when it acts", "[menu]") {
    const Registered registered;
    CHECK(ExplainFor(Id::HideBottomScreen).find("loaded state") != std::string::npos);
}

TEST_CASE("Controls: the picture follows the player's own mapping", "[menu]") {
    using FrameXr::Input::Control;
    MenuModel m = ModelFor(Way::AngelsAim);
    m.gyro_aim = 2;
    m.trigger_layout = 1;
    g_bindings = FrameXr::Vis::DefaultHelpBindings();
    const Mapped mapped({.bindings = [] { return g_bindings; }});
    const auto to = [](Control c) {
        return "engine:frame_xr,button:" + std::to_string(static_cast<int>(c));
    };
    g_bindings.buttons[NB::L] = to(Control::BumperR);
    g_bindings.buttons[NB::R] = to(Control::BumperL);
    g_bindings.buttons[NB::Start] = to(Control::View);
    CHECK(LabelAt(m, 1, CtrlPart::Trigger).empty()); // the layout's fire is R now
    m.trigger_layout = 0;
    CHECK(LabelAt(m, 1, CtrlPart::Bumper) == "Fire");
    CHECK(LabelAt(m, 0, CtrlPart::View) == "Pause");
    CHECK(LabelAt(m, 1, CtrlPart::Menu) == "Hold: This Menu");
    CHECK(RowOf(Mine::ShortcutRows(m), "Hold Menu (1 s)") == "This Menu");
    std::swap(g_bindings.analogs[0], g_bindings.analogs[1]);
    CHECK(LabelAt(m, 1, CtrlPart::Stick) == "Move|Flick: Dash");
    CHECK(RowOf(Mine::ShortcutRows(m), "Flick Right Stick") == "Dash");
}

TEST_CASE("Controls: shortcuts are the way's and the controllers' own", "[menu]") {
    MenuModel m = ModelFor(Way::AngelsAim);
    m.gyro_aim = 2;
    m.trigger_layout = 1;
    m.kiu_dodge = 1;
    auto rows = Mine::ShortcutRows(m);
    CHECK(RowOf(rows, "R3") == "Switch Camera");
    CHECK(RowOf(rows, "L3 while Moving") == "Dodge");
    CHECK(RowOf(rows, "D-Pad Up, A, B") == "Fire");
    CHECK(RowOf(rows, "Grip on a Screen") == "none");
    CHECK(RowOf(rows, "View + Right Bumper") == "Quick Save");
    CHECK(RowOf(rows, "Hold L3 (1 s)") == "none"); // the layouts change nothing in this way
    m.kiu_stick_click = 1;
    CHECK(RowOf(Mine::ShortcutRows(m), "R3") == "Swap Screens");
    MenuModel screen = ModelFor(Way::BigScreen);
    screen.kiu_dodge = 1;
    rows = Mine::ShortcutRows(screen);
    CHECK(RowOf(rows, "L3 while Moving") == "Dodge");
    for (const char* action : {"Vehicle Ability", "Leave Vehicle"}) {
        CHECK(std::any_of(rows.begin(), rows.end(),
                          [action](const auto& r) { return r.action == action; }));
    }
    CHECK(RowOf(rows, "Stick Up or Down") == "Nearer or Farther");
    // One Screen: a battle has no second screen to hide or lay out.
    const auto after = [&](const char* first, const char* then) {
        const auto at = [&](const char* s) {
            return std::find_if(rows.begin(), rows.end(),
                                [s](const auto& r) { return r.control == s; });
        };
        return at(first) < at(then) && at(then) != rows.end();
    };
    CHECK(after("Outside a Battle", "L3"));
    CHECK(after("Outside a Battle", "Hold L3 (1 s)"));
    screen.kiu_battle_screens = 1;
    rows = Mine::ShortcutRows(screen);
    CHECK(RowOf(rows, "Outside a Battle") == "none");
    CHECK(after("L3", "Any Time"));
    CHECK(RowOf(rows, "Hold L3 (1 s)") == "Next Screen Layout");
    for (const auto scheme :
         {FrameXr::Input::ControllerScheme::Touch, FrameXr::Input::ControllerScheme::Index,
          FrameXr::Input::ControllerScheme::Focus3}) {
        m.controls_scheme = static_cast<uint8_t>(scheme);
        const auto all = Mine::ShortcutRows(m, true);
        CHECK(RowOf(all, "Right Trigger") == "Fire");
        CHECK(RowOf(all, "Right Grip") == "Next Power");
        CHECK(RowOf(all, "Left Stick") == "Move");
        for (const auto& r : Mine::ShortcutRows(m)) {
            CHECK(r.control.find("Bumper") == std::string::npos);
            CHECK(r.control.find("View") == std::string::npos);
        }
    }
}

TEST_CASE("Controls: the window has the gamepad, the keyboard and the mouse", "[menu]") {
    const MenuModel m = ModelFor(Way::Window);
    CHECK_FALSE(Mine::RowShown(Id::ShowControllers, m.core)); // nor on the page
    {
        const Registered registered;
        TabMenu menu;
        Kit kit(1.0f);
        MenuView v;
        v.tab = Tab::Controls;
        frame_xr::ui::Canvas cv;
        cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
        std::vector<DrawnText> texts;
        kit.Begin(cv);
        kit.RecordText(&texts);
        menu.Draw(kit, m, v);
        kit.RecordText(nullptr);
        for (const auto& t : texts) {
            for (const Id id : {Id::FaceButtons, Id::ShowControllers, Id::ControllersInFront}) {
                CHECK(t.text != LabelFor(id));
            }
        }
    }
    const auto pad = Mine::PadLabels(m);
    CHECK(PadOf(pad, "Right Trigger") == "Fire"); // Fire and Power, as in Angel's Aim
    CHECK(PadOf(pad, "Left Trigger") == "Use Power");
    CHECK(PadOf(pad, "Left Bumper") == "Previous Power");
    CHECK(PadOf(pad, "Right Bumper") == "Next Power");
    for (const auto& l : pad) { // the bumpers rest in the air
        const bool power = l.key == "Left Trigger" || l.key == "D-Pad Left" ||
                           l.key == "D-Pad Right" || l.key == "D-Pad Down";
        CHECK(l.special == power);
    }
    {
        MenuModel original = m;
        original.trigger_layout = 0;
        const auto old = Mine::PadLabels(original);
        CHECK(PadOf(old, "Left Bumper") == "Fire");
        CHECK(PadOf(old, "Left Trigger") == "none"); // ZL does nothing
        CHECK(PadOf(old, "D-Pad Left") == "Previous Power");
    }
    CHECK(PadOf(pad, "Left Stick") == "Move");
    CHECK(PadOf(pad, "Right Stick") == "Aim");
    CHECK(PadOf(pad, "Start") == "Pause");
    CHECK(PadOf(pad, "R3") == "none"); // on one screen it does nothing
    {
        const Mapped mapped({.swaps = [] { return true; }});
        CHECK(PadOf(Mine::PadLabels(m), "R3") == "Swap Screens");
    }
    CHECK(Mine::PadForwardLine() == "Back + Right Trigger: Fast Forward");
    CHECK(PadOf(pad, "A") == "Back"); // by position
    CHECK(PadOf(pad, "D-Pad Up") == "Fire"); // and Y only in the air
    CHECK(PadOf(pad, "X") == "Fire (Air)");
    CHECK(PadOf(pad, "D-Pad Down") == "Use Power");
    {
        MenuModel dodge = m;
        dodge.kiu_dodge = 2;
        CHECK(PadOf(Mine::PadLabels(dodge), "A") == "Back, Dodge");
        dodge.kiu_dodge = 1;
        const auto labels = Mine::PadLabels(dodge);
        CHECK(std::any_of(labels.begin(), labels.end(), [](const auto& l) {
            return l.input == FrameXr::Input::PadInput::LeftStick && !l.stick &&
                   l.action == "Dodge";
        }));
    }
    const auto line = [](const std::string& action) {
        for (const auto& r : Mine::KeyRows()) {
            if (r.action == action) {
                std::string out;
                for (const auto& k : r.keys) {
                    out += k + " ";
                }
                out += "/";
                for (const auto& k : r.mouse) {
                    out += " " + k;
                }
                return out;
            }
        }
        return std::string("none");
    };
    CHECK(line("Move") == "W A S D /");
    CHECK(line("Fire") == "Space / Left Click");
    CHECK(line("Use Power") == "E / Middle Click");
    CHECK(line("Dodge") == "Left Ctrl /");
    CHECK(line("Vehicle Ability") == "Q R / Wheel");
    CHECK(line("Leave Vehicle") == "E / Middle Click");
    CHECK(line("Change View") == "V / Right Click");
    CHECK(line("Pause") == "P Tab /");
    CHECK(line("Special Attack (Air)") == "E Q R / Middle Click Wheel");
    CHECK(line("Back") == "Backspace /");
    CHECK(line("This Menu") == "Esc /");
    {
        const Mapped mapped({.pad =
                                 [](Mine::PadNow& p) {
                                     p.type = FrameXr::Input::PadType::PS5;
                                     p.mapping = FrameXr::Input::EmptyMapping();
                                     p.mapping.buttons[NB::L] = static_cast<int8_t>(
                                         FrameXr::Input::PadInput::RightTrigger);
                                     return true;
                                 },
                             .keys =
                                 [] {
                                     auto k = UprisingVr::Aim::DefaultKeys();
                                     k.buttons[NB::L] = 1; // Esc
                                     return k;
                                 }});
        CHECK(PadOf(Mine::PadLabels(m), "R2") == "Fire");
        const auto few = Mine::PadLabels(m);
        REQUIRE(few.size() == 2); // Options has our menu whatever is mapped
        CHECK(few[1].key == "Options");
        CHECK(few[1].held == "This Menu");
        CHECK(Mine::PadForwardLine() == "Create + R2: Fast Forward");
        CHECK(line("Fire") == "Esc / Left Click");
        CHECK(line("Pause") == "P Tab /");
    }
}

TEST_CASE("Controls: no words of the app's own pages overlap or leave the page",
          "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        for (int page = way == Way::Window ? 0 : 1; page < 2; page++) {
            for (const uint8_t scheme : {0, 1, 2, 3}) {
                MenuModel m = ModelFor(way);
                m.controls_page = page;
                m.controls_scheme = scheme;
                m.gyro_aim = 2;
                m.trigger_layout = 1;
                m.kiu_dodge = 1;
                Mine::ControlsCalls calls;
                calls.swaps = scheme % 2 == 1 ? +[] { return true; } : nullptr;
                const Mapped mapped(calls);
                MenuView v;
                v.tab = Tab::Controls;
                frame_xr::ui::Canvas cv;
                cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
                for (float at = 0.0f;; at += 200.0f) {
                    v.scroll[static_cast<std::size_t>(Tab::Controls)] = at;
                    std::vector<DrawnText> texts;
                    kit.Begin(cv);
                    kit.RecordText(&texts);
                    menu.Draw(kit, m, v);
                    kit.RecordText(nullptr);
                    for (std::size_t i = 0; i < texts.size(); i++) {
                        const Rect& a = texts[i].box;
                        if (a.x0 < 200.0f) { // the plates' names, with their rims
                            continue;
                        }
                        INFO(static_cast<int>(way) << " page " << page << " scheme " << +scheme
                                                   << ": " << texts[i].text);
                        CHECK(a.x1 <= kPanelW - 24.0f);
                        for (std::size_t j = 0; j < i; j++) {
                            const Rect& b = texts[j].box;
                            INFO(texts[j].text);
                            CHECK_FALSE((std::min(a.x1, b.x1) - std::max(a.x0, b.x0) > 0.5f &&
                                         std::min(a.y1, b.y1) - std::max(a.y0, b.y0) > 0.5f &&
                                         a.y0 > 180.0f && b.y0 > 180.0f && a.y1 < 480.0f &&
                                         b.y1 < 480.0f && b.x0 >= 200.0f));
                        }
                    }
                    if (at >= menu.MaxScroll()) {
                        break;
                    }
                }
            }
        }
    }
}

TEST_CASE("Menu: no row's words meet its buttons or leave the row", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas canvas;
    canvas.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    int measured = 0;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        std::vector<std::pair<std::string, MenuModel>> models;
        models.emplace_back("plain", ModelFor(way));
        MenuModel m = ModelFor(way); // with every row there can be
        m.quick_load_available = true;
        m.autosave = true;
        m.bottom_screen_reticle = 3;
        m.two_touchpads = true;
        m.touchpad_side = 2;
        m.gyro_aim = 2;
        m.kiu_bottom_screen = way == Way::AngelsAim ? 2 : 0;
        m.refresh_rates = 0xF;
        m.frame_gen_row = true;
        m.cpu_narrowed = true;
        m.gaze_available = true;
        m.foveated_rendering = 1;
        m.controller_type_row = true;
        m.pc_scheme = true;
        m.mods.angels_aim.recommended = true;
        m.mods.angels_aim.textures_pack = true;
        FillAppRows(m);
        models.emplace_back("everything", m);
        m.gyro_aim = 1;
        m.kiu_bottom_screen = 1;
        m.kiu_battle_screens = 1;
        m.kiu_hud_linked = 0;
        m.kiu_portraits_linked = 0;
        m.touchpad_side = 0;
        m.bottom_screen_reticle = 1;
        models.emplace_back("the other choices", m);
        for (const auto& [name, model] : models) {
            std::vector<Opened> pages = PagesOf(model);
            const auto add = [&pages](std::string page) -> MenuView& {
                pages.push_back({std::move(page), {}});
                return pages.back().view;
            };
            for (const Page p : {Page::SaveSlots, Page::LoadSlots}) {
                add("slots " + std::to_string(static_cast<int>(p))).page = p;
            }
            for (int i = 0; i < static_cast<int>(ControlsSection::Count); i++) {
                if (ControlsSectionShown(static_cast<ControlsSection>(i), model.core)) {
                    MenuView& v = add("controls " + std::to_string(i));
                    v.tab = Tab::Controls;
                    v.controls_section = static_cast<ControlsSection>(i);
                }
            }
            for (const AimGroup g : AimFrontGroups(model)) {
                for (const AimGroup page : AimPagesOf(model, g)) {
                    AimPageOpen(add("aim page " + std::to_string(static_cast<int>(page))),
                                static_cast<int>(page));
                }
                if (!AimPageRows(model, g).more.empty()) {
                    MenuView& v = add("aim more " + std::to_string(static_cast<int>(g)));
                    AimPageOpen(v, static_cast<int>(g));
                    v.aim_more = true;
                }
            }
            for (Opened& page : pages) {
                float& at = page.view.scroll[static_cast<std::size_t>(page.view.tab)];
                for (at = 0.0f;; at += 40.0f) {
                    Mine::LabelCheck check(kit);
                    kit.Begin(canvas);
                    menu.Draw(kit, model, page.view);
                    INFO("way " << static_cast<int>(way) << ", " << name << ", " << page.name
                                << " at " << at);
                    for (const std::string& fault : check.Faults(true)) {
                        FAIL_CHECK(fault);
                    }
                    measured += check.Measured();
                    if (at >= menu.MaxScroll()) {
                        break;
                    }
                }
            }
        }
    }
    CHECK(measured > 1000);
}

TEST_CASE("Menu: a stat's name keeps clear of its value", "[menu]") {
    const Registered registered;
    Kit kit(1.0f);
    TabMenu menu;
    for (const char* peak : {"9.80 ms", "116.45 ms", "999.99 ms"}) {
        MenuModel m = ModelFor(Way::Window);
        m.stats = {{{"App FPS", "60"}, {"Frame Time", "116.45 ms"}, {"Peak Frame Time", peak}},
                   {{"Resolution", "10x (Dynamic)"}, {"Frame Gen FPS", "120 (bypass)"}}};
        MenuView v;
        v.tab = Tab::Stats;
        frame_xr::ui::Canvas cv;
        cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
        std::vector<DrawnText> texts;
        kit.Begin(cv);
        kit.RecordText(&texts);
        menu.Draw(kit, m, v);
        kit.RecordText(nullptr);
        const auto box = [&](const std::string& text) {
            const auto at = std::ranges::find(texts, text, &DrawnText::text);
            REQUIRE(at != texts.end());
            return at->box;
        };
        CHECK(box("Peak Frame Time").x1 + 12.0f <= box(peak).x0);
        CHECK(box(peak).x1 + 20.0f <= box("Frame Gen FPS").x0);
        CHECK(box("Frame Gen FPS").x1 + 2.0f <= box("120 (bypass)").x0); // the longest there is
        CHECK(box("120 (bypass)").x1 <= kPanelW - 24.0f);
    }
}

TEST_CASE("Menu: the second way is called Big Screen", "[menu]") {
    const Registered registered;
    TabMenu menu;
    Kit kit(1.0f);
    frame_xr::ui::Canvas cv;
    cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    MenuView v;
    v.hover = {Id::PlayWay, 1};
    v.tooltip = Id::PlayWay;
    v.tooltip_index = 1;
    std::vector<DrawnText> texts;
    kit.Begin(cv);
    kit.RecordText(&texts);
    menu.Draw(kit, ModelFor(Way::BigScreen), v);
    kit.RecordText(nullptr);
    const auto drawn = [&texts](const std::string& s) {
        return std::any_of(texts.begin(), texts.end(),
                           [&s](const DrawnText& t) { return t.text == s; });
    };
    CHECK(drawn("Big Screen"));
    CHECK(drawn("The whole game on one big floating screen in front of you."));
    for (const std::string& line : CurrentAppMenu().about) {
        CHECK(line.find("giant") == std::string::npos);
    }
}

TEST_CASE("Menu: every tooltip is whole, in two lines at most", "[menu]") {
    const Registered registered;
    static bool room;
    Mine::SetAppCalls({.in_room = [] { return room; }});
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas cv;
    cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    std::vector<DrawnText> texts;
    std::set<std::string> seen;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        now = way;
        const MenuModel m = ModelFor(way);
        kit.Begin(cv);
        menu.Draw(kit, m, {}); // the strip is there from now on
        const auto whole = [&](const std::string& tip) {
            if (tip.empty() || !seen.insert(tip).second) {
                return;
            }
            INFO(static_cast<int>(way) << ": " << tip);
            texts.clear();
            kit.RecordText(&texts);
            kit.Tooltip(kPanelW * 0.5f, 100.0f, tip, true);
            kit.RecordText(nullptr);
            CHECK(texts.size() >= 1);
            CHECK(texts.size() <= 2);
            std::string all;
            for (const DrawnText& t : texts) {
                CHECK(t.box.x0 >= 40.0f); // window/host.cpp SquareStrip has 34 at each side
                CHECK(t.box.x1 <= kPanelW - 40.0f);
                CHECK(t.box.y0 >= kPanelH - 58.0f);
                CHECK(t.box.y1 <= kPanelH - 4.0f);
                all += (all.empty() ? "" : " ") + t.text;
            }
            CHECK(all == tip);
        };
        for (const bool in_room : {false, true}) {
            room = in_room;
            for (int i = 1; i < kIdCount; i++) {
                const Id id = static_cast<Id>(i);
                const AppRow* const own = AppRowOf(id);
                if (own ? own->shown && !own->shown(m) : !RowApplies(id, m.core)) {
                    continue;
                }
                whole(ExplainFor(id, m.core));
                if (const char* const page = AimPageTip(id); page && !AppTipOf(id)) {
                    whole(page);
                }
                if (own && own->why_not) {
                    whole(own->why_not());
                }
                if (!own) {
                    whole(CurrentAppMenu().why_not(id, m));
                }
                for (int o = 0; !own && HasOptionTips(id) && o < 8; o++) {
                    whole(ExplainOption(id, o));
                }
            }
        }
    }
    CHECK(seen.size() > 100);
    CHECK(seen.count("Save states are off in a room: the others' games can't go back with yours."));
    now = before;
    Mine::SetAppCalls({});
}

TEST_CASE("Menu: Secondary Screen Size is greyed while the screens are joined", "[menu]") {
    const Registered registered;
    MenuModel m = ModelFor(Way::BigScreen);
    const auto greyed = [&m] {
        return !CurrentAppMenu().why_not(Id::SecondaryScreenSize, m).empty();
    };
    m.screen_gap = 0;
    CHECK(greyed());
    m.second_free = true; // moved by itself: it has a size of its own
    CHECK_FALSE(greyed());
    m.second_free = false;
    m.screen_gap = 1;
    CHECK_FALSE(greyed());
}

TEST_CASE("Menu: in a room the states' buttons are greyed and say why", "[menu]") {
    const Registered registered;
    static bool room;
    room = false;
    Mine::SetAppCalls({.in_room = [] { return room; }});
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas cv;
    cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    MenuModel m = ModelFor(Way::Window);
    m.quick_load_available = true;
    const auto index = [&](Id id) {
        kit.Begin(cv);
        menu.Draw(kit, m, {});
        for (const auto& hit : menu.Layout().hits) {
            if (hit.t.id == id) {
                return hit.t.index;
            }
        }
        return -100;
    };
    for (const Id id : {Id::QuickSave, Id::QuickLoad, Id::SaveState, Id::LoadState}) {
        room = false;
        CHECK(index(id) == -1);
        CHECK(ExplainFor(id).empty());
        room = true;
        CHECK(index(id) == kLabelIndex); // a tooltip, nothing to press
        CHECK(ExplainFor(id).starts_with("Save states are off in a room"));
        CHECK(index(Id::Restart) == -1);
    }
    room = false;
    CHECK(ExplainFor(Id::Autosave).starts_with("Saves on its own"));
    room = true;
    CHECK(ExplainFor(Id::Autosave).starts_with("Rests in a room"));
    Mine::SetAppCalls({});
}

TEST_CASE("Menu: Aiming has our words in the window, on its page too", "[menu]") {
    const Registered registered;
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    Kit kit(1.0f);
    TabMenu menu;
    frame_xr::ui::Canvas cv;
    cv.Init(static_cast<int>(kPanelW), static_cast<int>(kPanelH));
    const auto grip = [&](Way way) {
        now = way;
        MenuView v;
        AimPageOpen(v, static_cast<int>(AimGroup::Aiming));
        v.tooltip = Id::GyroAim;
        std::vector<DrawnText> texts;
        kit.Begin(cv);
        kit.RecordText(&texts);
        menu.Draw(kit, ModelFor(way), v);
        kit.RecordText(nullptr);
        return std::any_of(texts.begin(), texts.end(),
                           [](const DrawnText& t) { return t.text == kAimTipAiming; });
    };
    CHECK_FALSE(grip(Way::Window));
    CHECK(grip(Way::AngelsAim));
    now = before;
}

TEST_CASE("Menu: Multiplayer opens in every way of playing", "[menu]") {
    const Registered registered;
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        MenuModel m = ModelFor(way);
        FillAppRows(m);
        std::vector<Id> found;
        for (const Id id : RowIds(Tab::Settings, m, SettingsSection::General)) {
            if (LabelFor(id) == "Multiplayer") {
                found.push_back(id);
            }
        }
        REQUIRE(found.size() == 1);
        CHECK(AppRowValue(m, found.front()) == 0); // 1: no press
    }
}

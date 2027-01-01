// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Draws Uprising VR's menu with the real menu code into PNG files, for looking at it without a
// headset: every tab, section and list of every way to play, scrolled to its end.
//
//   uprising_vr_menu_dump OUT_DIR [--models DIR] [--reticle SHEET] [--px-per-dp N] [--only PREFIX]
//   uprising_vr_menu_dump --keyboard OUT_DIR       the game's keyboard in this look
//   uprising_vr_menu_dump --azahar OUT_DIR [...]   Azahar VR's own set (menu_dump.cpp) in this look
//   uprising_vr_menu_dump --time ROUNDS            redraws of Settings, milliseconds
//
// SHEET: the reticle's texture as it lies in the running game's memory (reticle.h).

#define main AzaharMenuDump
#include "frame_xr/menu/menu_dump.cpp"
#undef main

int AzaharKeyboardDump(int argc, char** argv); // keyboard_dump.cpp

#include <chrono>
#include <fstream>
#include <iterator>
#include "frame_xr/menu/bands.h"
#include "uprising_vr/identity.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/label_check.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/menu/reticle.h"
#include "uprising_vr/window/room_words.h"

namespace {

using Common::FrameWay::Way;

MenuModel UprisingSample(Way way) {
    MenuModel m = SampleModel();
    m.game_title = "Kid Icarus: Uprising";
    m.core.way = way;
    m.scope = 1;
    m.immersive_mode = way == Way::AngelsAim ? 4 : 0;
    m.screen_shape = way == Way::BigScreen ? 1 : 6;
    m.quick_load_available = true;
    m.gyro_aim = 2;
    m.kiu_bottom_screen = way == Way::AngelsAim ? 2 : 0;
    m.kiu_reticle_size = way == Way::AngelsAim ? 30 : 100;
    m.kiu_marker_size = 60;
    m.internal_resolution = way == Way::Window ? 0 : 4;
    m.autosave = true;
    m.autosaves = {{}};
    m.autosaves[0].ago = "3 Minutes Ago";
    m.autosaves[0].time = "2026-12-23 14:02";
    m.refresh_rates = 0xF;
    m.frame_gen_row = true;
    m.cpu_narrowed = true;
    m.gaze_available = true;
    m.foveated_rendering = 1;
    m.mods.angels_aim.shown = true;
    m.mods.angels_aim.mapped = true;
    m.mods.angels_aim.recommended = true;
    m.mods.angels_aim.textures_pack = true;
    m.mods.cheats = SampleCheats();
    m.mods.mods = SampleModsOot3d();
    m.mods.textures = SampleTextures();
    FillAppRows(m);
    return m;
}

struct Shots {
    std::string out, only;
    float px_per_dp;
    Kit& kit;
    TabMenu& menu;
    int count = 0;
    bool ok = true;
    MenuModel now{}; ///< the page's that is drawn

    void One(const std::string& name, const MenuModel& m, const MenuView& v) {
        if (!only.empty() && name.rfind(only, 0) != 0) {
            return;
        }
        frame_xr::ui::Canvas cv;
        cv.Init(static_cast<int>(kPanelW * px_per_dp + 0.5f),
                static_cast<int>(kPanelH * px_per_dp + 0.5f));
        kit.Begin(cv);
        now = m;
        {
            UprisingVr::Menu::LabelCheck check(kit);
            menu.Draw(kit, m, v);
            if (v.open_menu == Id::None && v.confirm.id == Id::None) { // nothing lies over it
                for (const std::string& fault : check.Faults()) {
                    std::fprintf(stderr, "%s: %s\n", name.c_str(), fault.c_str());
                    ok = false;
                }
            }
        }
        ok &= WritePng(out + "/" + name + ".png", cv, true);
        count++;
    }
    /// The page as it opens, then step by step to its end.
    void Page(const std::string& name, const MenuModel& m, MenuView v) {
        float& at = v.scroll[static_cast<std::size_t>(v.tab)];
        at = 0.0f;
        One(name, m, v);
        frame_xr::ui::Canvas cv;
        cv.Init(8, 8);
        Kit probe(1.0f);
        probe.Begin(cv);
        now = m;
        menu.Draw(probe, m, v);
        const float end = menu.MaxScroll();
        for (int i = 1; at < end; i++) {
            at = std::min(end, at + 330.0f);
            One(name + "-" + std::to_string(i), m, v);
        }
    }
};

const char* NameOfWay(Way way) {
    return way == Way::AngelsAim ? "aim" : way == Way::BigScreen ? "screen" : "flat";
}

/// The app's own, my own and downloaded ones, as cheats/app.cpp gives them.
std::vector<CheatItem> AllKinds() {
    const auto own = [](const char* name, bool on) {
        return CheatItem{.name = name, .source = CheatSource::BuiltIn, .enabled = on};
    };
    const auto of = [](CheatSource source, std::string name, bool on, std::string note = {}) {
        return CheatItem{.name = std::move(name),
                         .source = source,
                         .enabled = on,
                         .version_note = std::move(note),
                         .category = source == CheatSource::User ? "Your Cheats" : "Downloaded"};
    };
    using S = CheatSource;
    std::vector<CheatItem> all{own("Infinite Health", true),
                               own("Stronger Attacks", false),
                               own("Endless Stamina", false),
                               own("Endless Special Attacks", false),
                               own("Endless Powers", true),
                               own("999,999 Hearts", false),
                               of(S::User, "My Weapon Test", true),
                               of(S::User, "Every Idol in the Treasure Hunt and Every Weapon at Its "
                                           "Highest Value Right from the Start", false),
                               of(S::Sharkive, "999k Hearts", true),
                               of(S::Sharkive, "Offering hearts reset palutena, viridi", false),
                               of(S::Sharkive, "HP (Air Battle)", false),
                               of(S::Sharkive, "1st Power Remaining Time 30min", false),
                               of(S::Sharkive, "Special Attack x2 (Air Battle)", false),
                               of(S::Sharkive, "1st Power Uses x15", false,
                                  "for v1.1, this game is v1.0")};
    all[10].unavailable = true;
    all[10].tooltip = "Writes to the wrong place on land, use Infinite Health instead.";
    return all;
}

/// Delete Cheats, the list before it and the question after it.
void DeletePages(Shots& s, MenuModel m) {
    MenuView v;
    v.tab = Tab::Mods;
    v.mods_segment = ModsSegment::Cheats;
    m.mods.cheats = {};
    m.mods.cheats.cheats = AllKinds();
    s.Page("cheats-kinds", m, v);
    v.hover = {Id::DeleteCheats};
    s.One("cheats-kinds-hover", m, v);
    v.hover = {};
    v.cheats_delete = true;
    s.Page("cheats-delete", m, v);
    v.hover = {Id::DeleteCheat, 7};
    s.One("cheats-delete-hover", m, v);
    v.hover = {};
    for (const int i : {6, 7, 10}) {
        v.confirm = {Id::DeleteCheat, i, m.mods.cheats.cheats[static_cast<std::size_t>(i)].name};
        s.One("cheats-delete-ask-" + std::to_string(i), m, v);
    }
    v.hover = {Id::DialogConfirm};
    s.One("cheats-delete-ask-hover", m, v);
}

/// The Cheats page in every state.
void CheatPages(Shots& s, const MenuModel& base) {
    DeletePages(s, base);
    MenuView v;
    v.tab = Tab::Mods;
    v.mods_segment = ModsSegment::Cheats;
    MenuModel m = base;
    CheatsModel& c = m.mods.cheats;
    const CheatsModel list = c;
    c = {};
    s.One("cheats-none", m, v);
    v.hover = {Id::DownloadCheats};
    s.One("cheats-none-hover", m, v);
    v.hover = {};
    c.download = DownloadState::Done;
    s.One("cheats-none-found", m, v);
    c.download = DownloadState::Downloading;
    c.done = 42;
    c.total = 100;
    s.One("cheats-downloading", m, v);
    c.download = DownloadState::Failed;
    c.failure = CheatsFailure::NoConnection;
    s.One("cheats-failed", m, v);
    c = list;
    v.hover = {Id::Cheat, 7};
    v.scroll[static_cast<std::size_t>(Tab::Mods)] = 96.0f;
    s.One("cheats-name-hover", m, v);
    v.scroll[static_cast<std::size_t>(Tab::Mods)] = 0.0f;
    v.hover = {Id::Cheat, 3};
    s.One("cheats-list-hover", m, v);
    v.hover = {};
    c.download = DownloadState::Downloading;
    c.done = 42;
    c.total = 100;
    s.One("cheats-list-downloading", m, v);
    c.download = DownloadState::Failed;
    c.failure = CheatsFailure::Other;
    s.One("cheats-list-failed", m, v);
    c = list;
    c.status.clear();
    v.cheats_other_open = true;
    s.Page("cheats-other-open", m, v);
    v.confirm = {Id::Cheat, 2, c.cheats[2].name};
    v.hover = {Id::DialogConfirm};
    s.One("cheats-confirm", m, v);
    v = {};
    v.tab = Tab::Mods;
    v.mods_segment = ModsSegment::Cheats;
    c.cheats.clear();
    for (const int groups : {3, 6}) {
        c.cheats.clear();
        const char* names[]{"Battle", "Hearts", "Weapons", "Powers", "Treasure Hunt", "Idols"};
        for (int g = 0; g < groups; g++) {
            for (int i = 0; i < 4; i++) {
                c.cheats.push_back({std::string(names[g]) + " Cheat " + std::to_string(i + 1),
                                    CheatSource::Sharkive, i == 1, ""});
                c.cheats.back().category = names[g];
            }
        }
        c.cheats[2].recommended = true;
        c.cheats[3].unavailable = true;
        s.Page("cheats-groups-" + std::to_string(groups), m, v);
        v.hover = {Id::CheatGroup, 1};
        s.One("cheats-groups-" + std::to_string(groups) + "-hover", m, v);
        v.hover = {};
    }
    c.cheats.clear();
    for (int i = 0; i < 40; i++) {
        c.cheats.push_back({"Cheat Number " + std::to_string(i + 1), CheatSource::Sharkive, false, ""});
    }
    s.Page("cheats-long", m, v);
    m.mods.zip.open = m.mods.zip.browse = true;
    m.mods.zip.target = ZipTarget::Cheats;
    m.mods.zip.folder = "/home/me/Downloads";
    m.mods.zip.folder_text = "~/Downloads";
    m.mods.zip.chips = {{"Downloads", m.mods.zip.folder}, {"Documents", "/home/me/Documents"},
                        {"Home", "/home/me"}};
    m.mods.zip.entries = {{"Cheats", true, ""}, {"0004000000030200.txt", false, "4 KB"},
                          {"A Friend's Codes for Kid Icarus Uprising, Europe and America.zip",
                           false, "12 KB"}};
    s.One("cheats-file", m, v);
}

/// Multiplayer's page as it can be. No address in it is anybody's.
void RoomPages(Shots& s, const std::string& at, const MenuModel& model) {
    using Seen = UprisingVr::Menu::RoomsSeen;
    using UprisingVr::Menu::RoomsPart;
    namespace Rooms = UprisingVr::Rooms;
    namespace Words = UprisingVr::Window::RoomWords;
    MenuModel m = model;
    MenuView v;
    v.tab = Tab::Settings;
    v.page = Page::App;
    const auto one = [&](const char* name, const Seen& seen) {
        m.app_page = std::make_shared<const Seen>(seen);
        s.One(at + "rooms-" + name, m, v);
    };
    const Seen out{.name = "Pit1"};
    one("no-name", {});
    v.hover = {CurrentAppMenu().row_page.row, static_cast<int>(RoomsPart::Create)};
    v.tooltip = v.hover.id;
    v.tooltip_index = v.hover.index;
    one("out", out);
    v.hover = {};
    v.tooltip = Id::None;
    for (int i = 1; i <= static_cast<int>(Rooms::Fault::Lost); i++) {
        Seen failed = out;
        failed.says = Words::Why(static_cast<Rooms::Fault>(i));
        one(("failed-" + std::to_string(i)).c_str(), failed);
    }
    one("busy", {.at = Seen::At::Busy, .name = "Pit1", .says = "Joining the room..."});
    const std::vector<std::string> names{"Pit1",       "Palutena-1", "Dark Pit 2",
                                         "Magnus-007", "Viridi.X-Y", "Hades_1234"};
    Seen in{.at = Seen::At::In, .name = "Pit1", .says = "Kid Icarus, 1 of 6 Players",
            .players = "Pit1", .mine = true};
    Rooms::PortAnswer port{Rooms::PortState::Asking, {0xCB007107, 24872}, 0xC0A80114, 24872};
    for (const char* name : {"asking", "code", "refused", "no-router", "shared"}) {
        in.code = Words::Code(port);
        in.reach = Words::UnderCode(port);
        one(name, in);
        port.state = static_cast<Rooms::PortState>(static_cast<int>(port.state) + 1);
        in.says = "Kid Icarus, 6 of 6 Players";
        in.players = Words::Names(names);
    }
    port = {Rooms::PortState::Open, {0xCB007107, 5000}, 0xC0A80114, 5000, true};
    in.code = Words::Code(port);
    in.reach = Words::UnderCode(port);
    one("code-long", in);
    in.asks = true;
    one("leave-mine", in);
    in.mine = false;
    in.code.clear();
    one("leave", in);
    in.asks = false;
    in.reach.clear();
    one("guest", in);
}

void AllPages(Shots& s, Way way, const std::shared_ptr<const AutosavePicture>& reticle) {
    const std::string at = std::string(NameOfWay(way)) + "-";
    MenuModel m = UprisingSample(way);
    MenuView v;
    s.One(at + "main", m, v);
    v.hover = {Id::PlayWay, static_cast<int>(way) - 1};
    v.tooltip = Id::PlayWay;
    v.tooltip_index = v.hover.index;
    s.One(at + "main-hover", m, v);
    v = {};
    v.page = Page::SaveSlots;
    s.One(at + "save", m, v);
    v.page = Page::LoadSlots;
    s.One(at + "load", m, v);

    v = {};
    AimPageOpen(v, -1);
    s.One(at + "aim", m, v);
    for (const AimGroup g : AimFrontGroups(m)) {
        const std::string name = at + "aim-" + std::to_string(static_cast<int>(g));
        AimPageOpen(v, static_cast<int>(g));
        s.Page(name, m, v);
        if (!AimPageRows(m, g).more.empty()) {
            v.aim_more = true;
            s.Page(name + "-more", m, v);
        }
        for (const AimGroup page : AimPagesOf(m, g)) {
            AimPageOpen(v, static_cast<int>(page));
            s.Page(at + "aim-" + std::to_string(static_cast<int>(page)), m, v);
        }
    }
    if (way == Way::Window) {
        MenuModel free = m;
        free.app_rows[0] = 1;
        AimPageOpen(v, static_cast<int>(AimGroup::Mouse));
        s.One(at + "aim-mouse-free-reticle", free, v);
    }
    if (way != Way::AngelsAim) {
        MenuModel both = m;
        both.kiu_battle_screens = 1;
        AimPageOpen(v, static_cast<int>(AimGroup::BottomScreen));
        s.One(at + "aim-both-screens", both, v);
        AimPageOpen(v, -1);
        s.One(at + "aim-both-screens-front", both, v);
    }
    v = {};
    AimPageOpen(v, static_cast<int>(AimGroup::Aiming));
    v.hover = {Id::KiuReticleSize};
    v.tooltip = Id::KiuReticleSize;
    s.One(at + "reticle-rest", m, v);
    m.reticle = reticle;
    v.pressed = v.hover;
    v.tooltip = Id::None;
    v.dragging = Id::KiuReticleSize;
    for (const int pct : {30, 40, 90, 150}) {
        v.drag_t = static_cast<float>(pct - 30) / 120.0f;
        s.One(at + "reticle-" + std::to_string(pct), m, v);
    }
    v = {};
    for (const auto& [tab, name] : {std::pair{Tab::Position, "position"}, {Tab::Stats, "stats"}}) {
        if (TabShown(tab, m)) {
            v.tab = tab;
            s.Page(at + name, m, v);
        }
    }
    v.tab = Tab::Controls;
    for (int i = 0; i < static_cast<int>(ControlsSection::Count); i++) {
        v.controls_section = static_cast<ControlsSection>(i);
        if (ControlsSectionShown(v.controls_section, m.core)) {
            s.Page(at + "controls-" + std::to_string(i), m, v);
            if (i == static_cast<int>(ControlsSection::Pointing)) {
                MenuModel click = m;
                click.touchpad_touch = 1;
                s.One(at + "controls-click", click, v);
                click.bottom_screen_reticle = 3; // every row there is
                click.two_touchpads = true;
                click.touchpad_side = 2;
                s.Page(at + "controls-reticle", click, v);
            }
            if (i == static_cast<int>(ControlsSection::Buttons)) {
                MenuModel n = m;
                n.controls_page = 1;
                s.Page(at + "controls-page2", n, v);
                if (way == Way::Window) {
                    continue;
                }
                n = m;
                n.trigger_layout = 1 - m.trigger_layout;
                s.One(at + "controls-layout", n, v);
                n.trigger_layout = 1;
                n.motion_controls = 2;
                s.One(at + "controls-left", n, v);
                n.gyro_aim = 0;
                s.One(at + "controls-off", n, v);
                n = m; // controllers with no drawing here
                n.controls_scheme = static_cast<uint8_t>(Input::ControllerScheme::Touch);
                n.controls_text_rows = {1, 1};
                s.Page(at + "controls-touch", n, v);
            }
        }
    }
    v.tab = Tab::Settings;
    for (int i = 0; i < static_cast<int>(SettingsSection::Count); i++) {
        v.section = static_cast<SettingsSection>(i);
        if (SectionShown(v.section, m)) {
            s.Page(at + "settings-" + std::to_string(i), m, v);
        }
    }
    v.section = SettingsSection::Graphics;
    v.open_menu = Id::InternalResolution;
    v.hover = {Id::InternalResolution, 2};
    s.One(at + "settings-menu", m, v);
    v = {};
    if (way != Way::Window) {
        RoomPages(s, at, m);
    }
    if (way == Way::BigScreen) {
        v.tab = Tab::Position;
        v.open_menu = Id::ScreenShape;
        for (int i = 0; i < 12; i++) { // where the row is on view
            v.scroll[static_cast<std::size_t>(Tab::Position)] = 66.0f * static_cast<float>(i);
            s.One(at + "shape-" + std::to_string(i), m, v);
        }
        v = {};
    }
    v.tab = Tab::Mods;
    for (const ModsSegment seg : {ModsSegment::Cheats, ModsSegment::Mods, ModsSegment::Textures}) {
        v.mods_segment = seg;
        s.Page(at + "mods-" + std::to_string(static_cast<int>(seg)), m, v);
    }
    if (way == Way::AngelsAim) {
        CheatPages(s, m);
    }
    v = {};
    m.locked[static_cast<std::size_t>(Id::PlayWay)] = Lock::NoHeadset;
    v.hover = {Id::PlayWay, 0};
    v.tooltip = Id::PlayWay;
    v.tooltip_index = 0;
    if (way == Way::Window) {
        s.One(at + "main-no-headset", m, v);
    }
}

} // namespace

int main(int argc, char** argv) {
    std::vector<char*> args(argv, argv + argc);
    const bool azahar = argc > 2 && std::string(argv[1]) == "--azahar";
    Common::FrameApp::Set(UprisingVr::Identity());
    const bool material = argc > 2 && std::string(argv[1]) == "--time-material";
    if (!material) {
        UprisingVr::Look::Register();
        UprisingVr::Menu::Register();
    }
    if (azahar) {
        args.erase(args.begin() + 1);
        return AzaharMenuDump(static_cast<int>(args.size()), args.data());
    }
    if (argc > 2 && std::string(argv[1]) == "--keyboard") {
        args.erase(args.begin() + 1);
        return AzaharKeyboardDump(static_cast<int>(args.size()), args.data());
    }
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s OUT_DIR [--models DIR] [--reticle SHEET]\n", argv[0]);
        return 2;
    }
    const std::string out = argv[1];
    std::string models, only;
    std::shared_ptr<const AutosavePicture> reticle;
    float px_per_dp = 2.0f;
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--models") {
            models = argv[i + 1];
        } else if (a == "--only") {
            only = argv[i + 1];
        } else if (a == "--px-per-dp") {
            px_per_dp = static_cast<float>(std::atof(argv[i + 1]));
        } else if (a == "--reticle") {
            std::ifstream f(argv[i + 1], std::ios::binary);
            const std::vector<char> b{std::istreambuf_iterator<char>(f), {}};
            reticle = UprisingVr::Menu::ReticleFrom(
                {reinterpret_cast<const uint8_t*>(b.data()), b.size()});
            std::printf("reticle: %s\n", reticle ? "read" : "not one");
        }
    }
    Kit kit(px_per_dp);
    TabMenu menu;
    if (out == "--time" || material) {
        const int rounds = std::atoi(argv[2]);
        BandPainter bands(px_per_dp, static_cast<int>(kPanelW * px_per_dp + 0.5f),
                          static_cast<int>(kPanelH * px_per_dp + 0.5f), BandsFor(px_per_dp), {});
        std::printf("%d threads\n", BandsFor(px_per_dp));
        const MenuModel m = UprisingSample(Way::AngelsAim);
        for (const Tab tab : {Tab::Main, Tab::Position, Tab::Settings, Tab::Mods}) {
            MenuView v;
            v.tab = tab;
            std::vector<double> ms;
            for (int i = 0; i < rounds; i++) {
                const auto from = std::chrono::steady_clock::now();
                bands.Draw(m, v);
                ms.push_back(std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - from)
                                 .count());
            }
            std::sort(ms.begin(), ms.end());
            std::printf("tab %d: median %.2f ms\n", static_cast<int>(tab), ms[ms.size() / 2]);
        }
        return 0;
    }
    std::filesystem::create_directories(out);
    Vis::MenuDiagramArt art;
    if (!models.empty()) {
        Vis::ModelFile left, right;
        std::string why;
        if (Vis::LoadModelFile(models + "/frame_controller_left.model", left, why) &&
            Vis::LoadModelFile(models + "/frame_controller_right.model", right, why)) {
            art = Vis::MakeMenuDiagramArt(left, right, px_per_dp * 0.6f);
        } else {
            std::fprintf(stderr, "models: %s\n", why.c_str());
        }
    }
    Shots shots{out, only, px_per_dp, kit, menu};
    menu.SetDiagram([&](Kit& k, const Rect& area, int) {
        const Vis::HelpDiagram diagram = UprisingVr::Menu::ControllersDiagram(shots.now);
        Vis::DrawMenuDiagram(k, area, diagram, Vis::DiagramPageId::Game, art);
        const auto faults =
            Vis::CheckMenuDiagram(k, area, diagram, Vis::DiagramPageId::Game, art);
        if (faults.Total() != 0) {
            std::fprintf(stderr, "the controllers' labels: %s\n", faults.detail.c_str());
            shots.ok = false;
        }
    });
    for (const Way way : {Way::AngelsAim, Way::BigScreen, Way::Window}) {
        AllPages(shots, way, reticle);
    }
    std::printf("%d pages\n", shots.count);
    return shots.ok ? 0 : 1;
}

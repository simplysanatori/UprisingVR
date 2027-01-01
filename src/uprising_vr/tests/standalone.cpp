// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What is different on a standalone headset (standalone.h), with made-up folders. The activities'
// part is in Java and only runs there.

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "common/folder_link.h"
#include "core/custom_tex/layers.h"
#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/display/rows.h"
#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/read_number.h"
#include "uprising_vr/standalone.h"
#include "uprising_vr/window/room_words.h"

using namespace UprisingVr;
using Common::FrameWay::Way;
namespace fs = std::filesystem;
namespace FM = FrameXr::Menu;

namespace {

constexpr const char* kEur = "0004000000030200";

std::string Read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void Write(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

struct Headset {
    Headset() {
        static int count = 0;
        dir = (fs::temp_directory_path() /
               fmt::format("uprising-headset-{}-{}", Platform::ProcessId(), count++))
                  .generic_string();
        fs::create_directories(dir);
        Standalone::g_on = true;
    }
    ~Headset() {
        Standalone::g_on = Common::FrameProduct::kQuest;
        fs::remove_all(dir);
    }
    std::string dir; ///< the shared storage, with no slash at its end
};

bool Says(const StartFlow::View& view, const std::string& what) {
    return std::ranges::any_of(
        view.lines, [&](const std::string& line) { return line.find(what) != line.npos; });
}

} // namespace

TEST_CASE("Headset: the folders", "[standalone]") {
    const Headset h;
    const GamePlaces places = Standalone::Places(h.dir + "/UprisingVR/", h.dir);
    CHECK(places.saved == h.dir + "/UprisingVR/config/game-path.txt");
    CHECK(places.own.sdmc == h.dir + "/UprisingVR/sdmc/");
    CHECK(places.folder == h.dir + "/UprisingVR/roms");
    CHECK(places.told == "the folder UprisingVR/roms on your headset");
    REQUIRE(places.azahar.size() == 2);
    CHECK(places.azahar[0].games == h.dir + "/AzaharVR/roms");
    CHECK(places.azahar[1].games == h.dir + "/Android/data/org.azaharvr.quest/files/roms");
    // The app's own folder, without file access
    CHECK(Standalone::Places(h.dir + "/Android/data/app/files/", h.dir).told ==
          "the folder Android/data/app/files/roms on your headset");

    Write(h.dir + "/AzaharVR/config/qt-config.ini",
          "[Data%20Storage]\nuse_custom_storage=true\nsdmc_directory=/elsewhere/sd/\n");
    const auto azahar = Standalone::AzaharVrs(h.dir);
    REQUIRE(azahar.size() == 2);
    CHECK(azahar[0].data == h.dir + "/AzaharVR/");
    CHECK(azahar[0].sdmc == "/elsewhere/sd/");
    CHECK(azahar[1].sdmc == azahar[1].data + "sdmc/");
    CHECK(azahar[0].packs == h.dir + "/Android/data/org.azaharvr.quest/files/");
}

TEST_CASE("Headset: numbers are read as everywhere", "[standalone]") {
    for (const char* text : {"0", "1.5", "-0.25", ".5", "1e-3", "1e99", "", "+1", " 1", "1 ", "1,5",
                             "0x10", "nan", "inf", "-", "1.5f", "1.2.3"}) {
        INFO(text);
        float here = 7.0f, there = 7.0f;
        CHECK(ReadNumber(text, here) == ReadFloatWithC(text, there));
        CHECK(here == there);
    }
}

TEST_CASE("Headset: the first page's words", "[standalone][start]") {
    const Headset h;
    const std::string user = h.dir + "/UprisingVR/";
    StartFlow::Setup setup{
        .user = user, .places = Standalone::Places(user, h.dir), .azahar = {}, .conditions = {}};
    const auto view = StartFlow{setup}.Show();
    CHECK(view.page == StartFlow::Page::NoGame);
    CHECK(Says(view, "Put it in the folder UprisingVR/roms on your headset and look again"));
    CHECK_FALSE(Says(view, "home folder"));

    setup.no_file_access = true;
    const auto locked = StartFlow{setup}.Show();
    CHECK(locked.page == StartFlow::Page::NoGame);
    CHECK(locked.title == "File Access Is Off");
    CHECK(Says(locked, "headset's settings"));
}

TEST_CASE("Headset: no page speaks of Flat", "[standalone][menu]") {
    const Headset h;
    Look::Register();
    Menu::Register();
    for (const std::string& line : FM::CurrentAppMenu().about) {
        CHECK(line.find("flat") == std::string::npos);
    }
    auto& now = Common::FrameWay::g_now.way;
    const Way before = now.load();
    int rows = 0;
    for (const Way way : {Way::AngelsAim, Way::BigScreen}) {
        now = way;
        FM::MenuModel m;
        m.game_title = "Kid Icarus: Uprising";
        m.core.way = way;
        m.scope = 1;
        m.mods.angels_aim.shown = m.mods.angels_aim.mapped = true;
        for (int i = 1; i < FM::kIdCount; i++) {
            const FM::Id id = static_cast<FM::Id>(i);
            const FM::AppRow* const own = FM::AppRowOf(id);
            if (own && own->shown && !own->shown(m)) {
                continue;
            }
            if (!own && !FM::RowApplies(id, m.core)) {
                continue;
            }
            std::string text = FM::LabelFor(id) + " | " + FM::ExplainFor(id, m.core);
            if (const char* const page = FM::AimPageTip(id)) {
                text += std::string{" | "} + page;
            }
            text += " | " + (!own           ? FM::CurrentAppMenu().why_not(id, m)
                             : own->why_not ? own->why_not()
                                            : std::string{});
            for (int o = 0; !own && FM::HasOptionTips(id) && o < 8; o++) {
                text += " | " + FM::ExplainOption(id, o);
            }
            rows++;
            INFO(text);
            CHECK(text.find("Flat") == std::string::npos);
            CHECK(text.find("Camera Picture") == std::string::npos);
            CHECK(text.find("Webcam") == std::string::npos);
        }
        for (const auto& row : Menu::ShortcutRows(m)) {
            INFO(row.control << " | " << row.action);
            CHECK(row.action.find("Flat") == std::string::npos);
        }

        // The ways at the top of Main: two, and the second one ends where the third did.
        FM::TabMenu menu;
        FM::Kit kit(1.0f);
        frame_xr::ui::Canvas cv;
        cv.Init(static_cast<int>(FM::kPanelW), static_cast<int>(FM::kPanelH));
        std::vector<FM::DrawnText> texts;
        kit.Begin(cv);
        kit.RecordText(&texts);
        menu.Draw(kit, m, {});
        kit.RecordText(nullptr);
        const auto drawn = [&texts](const std::string& s) {
            return std::ranges::any_of(texts, [&s](const auto& t) { return t.text == s; });
        };
        CHECK(drawn("Big Screen"));
        CHECK_FALSE(drawn("Flat"));
    }
    now = before;
    CHECK(rows > 100);
    FM::SetLook({});
    FM::SetAppMenu({});
    FM::SetGraphicsRowsBehindPages(true);

    CHECK(Window::RoomWords::Why(Rooms::Fault::Password).find("Flat") == std::string::npos);
}

#ifndef _WIN32
TEST_CASE("Headset: the copy, with the packs and the links elsewhere", "[standalone][copy]") {
    const Headset h;
    const std::string user = h.dir + "/UprisingVR/", own = h.dir + "/own/",
                      links = h.dir + "/inside/textures/", theirs = h.dir + "/AzaharVR/";
    const auto set = [](const char* name, const std::string& value) {
        value.empty() ? unsetenv(name) : setenv(name, value.c_str(), 1);
    };
    set("AZAHARVR_PACK_DIR", own);
    set("AZAHARVR_TEXTURE_LINKS", h.dir + "/inside/textures");
    fs::create_directories(user);
    fs::create_directories(own);
    fs::create_directories(links);
    Write(theirs + "load/texture-packs/" + kEur + "/HD/tex1_a.png", "picture");
    Write(theirs + "sdmc/Nintendo 3DS/" + std::string(32, '0') + "/" + std::string(32, '0') +
              "/title/00040000/00030200/data/00000001/save.bin",
          "save");
    Write(theirs + "screen-placement.txt", std::string(kEur) + " 1 2\n");
    // Downloaded: in the app's own folder, with the list of what's on
    const std::string downloads = h.dir + "/Android/data/org.azaharvr.quest/files/";
    Write(downloads + "texture-packs/" + kEur + "/More/tex1_b.png", "another");
    Write(downloads + "texture-packs/" + kEur + "/" + CustomTex::Layers::kStateFile,
          R"({"version":1,"entries":[{"pack":"More","key":"k"}]})");
    // Ours: one with the name of one of theirs, and one that's on
    Write(own + "texture-packs/" + kEur + "/HD/tex1_a.png", "my picture");
    Write(own + "texture-packs/" + kEur + "/Old/tex1_c.png", "mine");
    std::error_code ec;
    Common::FS::CreateFolderLink(own + "texture-packs/" + kEur + "/Old", links + kEur, ec);
    REQUIRE_FALSE(ec);

    Copy::Progress progress;
    REQUIRE(Copy::Make(Copy::Find(Standalone::AzaharVrs(h.dir)), user, progress, {}) ==
            Copy::Result::Done);
    const std::string packs = own + "texture-packs/" + kEur + "/";
    const auto nothing_left = [&] {
        for (const std::string& base : {user, own, h.dir + "/inside/"}) {
            INFO(base);
            CHECK_FALSE(fs::exists(base + ".azahar-copy"));
        }
    };
    SECTION("made") {
        REQUIRE(Copy::Finish(user) == Copy::Finished::Copied);
        CHECK(Read(packs + "HD/tex1_a.png") == "my picture"); // a pack that's there stays
        CHECK(Read(packs + "More/tex1_b.png") == "another");
        CHECK(Read(packs + "Old/tex1_c.png") == "mine");
        CHECK_FALSE(fs::exists(user + "load/texture-packs"));
        CHECK(Read(links + kEur + "/tex1_b.png") == "another");
        // The link that was there is in the backup beside it.
        bool kept = false;
        for (const auto& entry : fs::recursive_directory_iterator(h.dir + "/inside/backups")) {
            kept |= entry.is_symlink() && fs::read_symlink(entry.path()) == packs + "Old";
        }
        CHECK(kept);
        CHECK(Copy::ReadAnswer(user) == Copy::Answer::Copied);
        nothing_left();
    }
    SECTION("taken back") {
        // Stopped at the last of it: a folder is where the file has to be.
        fs::create_directories(user + "screen-placement.txt");
        REQUIRE(Copy::Finish(user) == Copy::Finished::Failed);
        CHECK(Read(links + kEur + "/tex1_b.png") == "another"); // the packs have gone in place
        REQUIRE(Copy::Undo(user) == Copy::Finished::Nothing);
        CHECK(Read(packs + "HD/tex1_a.png") == "my picture");
        CHECK_FALSE(fs::exists(packs + "More"));
        CHECK(Read(links + kEur + "/tex1_c.png") == "mine");
        CHECK_FALSE(fs::exists(user + "sdmc/Nintendo 3DS/" + std::string(32, '0') + "/" +
                               std::string(32, '0') + "/title/00040000/00030200/data"));
        nothing_left();
    }
    CHECK(Read(theirs + "load/texture-packs/" + kEur + "/HD/tex1_a.png") == "picture");

    set("AZAHARVR_PACK_DIR", "");
    set("AZAHARVR_TEXTURE_LINKS", "");
}
#endif

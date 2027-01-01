// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The steps of the first start, with made-up folders. The copy itself: copy.cpp.

#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/platform.h"

using namespace UprisingVr;
using Action = StartFlow::Action;
using Page = StartFlow::Page;
namespace fs = std::filesystem;

namespace {

void Write(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

struct Folder {
    Folder() {
        static int count = 0;
        dir = (fs::temp_directory_path() /
               fmt::format("uprising-flow-{}-{}", Platform::ProcessId(), count++))
                  .generic_string() +
              "/";
        fs::create_directories(dir);
    }
    ~Folder() {
        fs::remove_all(dir);
    }
    void Save() const {
        Write(dir + fmt::format("azahar/sdmc/Nintendo 3DS/{0}/{0}/title/00040000/00030100/data/"
                                "00000001/save.bin",
                                std::string(32, '0')),
              "save");
    }
    StartFlow::Setup Setup(Copy::Conditions conditions = {}) const {
        GamePlaces places;
        places.saved = dir + "ours/config/game-path.txt";
        places.folder = dir + "games/";
        return {.user = dir + "ours/",
                .places = places,
                .azahar = {{dir + "azahar/", dir + "azahar/config/", dir + "azahar/sdmc/"}},
                .conditions = std::move(conditions)};
    }
    std::string dir;
};

void Wait(StartFlow& flow) {
    for (int i = 0; i < 500 && !flow.Poll(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

bool Says(const StartFlow::View& view, const std::string& what) {
    for (const std::string& line : view.lines) {
        if (line.find(what) != line.npos) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("First start: the copy, then the game", "[start]") {
    const Folder f;
    f.Save();
    StartFlow flow{f.Setup()};
    REQUIRE(flow.Needed());
    StartFlow::View view = flow.Show();
    CHECK(view.page == Page::Offer);
    CHECK(Says(view, "American"));
    CHECK_FALSE(Says(view, "Texture"));
    REQUIRE(view.buttons.size() == 2);
    flow.Press(Action::Copy);
    CHECK(flow.Show().percent >= 0);
    CHECK(flow.Show().title.starts_with("Copying · "));
    Wait(flow);
    CHECK(flow.Show().page == Page::NoGame);
    CHECK(fs::exists(f.dir + "ours/.azahar-copy/plan.txt"));
    CHECK(fs::is_directory(f.dir + "games"));
    REQUIRE(Copy::Finish(f.dir + "ours/") == Copy::Finished::Copied);
    CHECK(StartFlow{f.Setup()}.Show().page == Page::NoGame); // asked once

    REQUIRE(Copy::AskAtNextStart(f.dir + "ours/"));
    StartFlow again{f.Setup()};
    CHECK(again.Show().page == Page::Offer);
    CHECK(Says(again.Show(), "backup"));
}

TEST_CASE("First start: fresh, and a copy that can't be made", "[start]") {
    const Folder f;
    f.Save();
    StartFlow flow{f.Setup({.open = [](const Copy::AzaharVr&) { return true; }})};
    flow.Press(Action::Copy);
    Wait(flow);
    CHECK(flow.Show().page == Page::NotCopied);
    CHECK(Says(flow.Show(), "open"));
    flow.Press(Action::TryAgain);
    CHECK(flow.Show().page == Page::Copying);
    Wait(flow);
    flow.Press(Action::StartFresh);
    CHECK(flow.Show().page == Page::NoGame);
    CHECK(Copy::ReadAnswer(f.dir + "ours/") == Copy::Answer::Fresh);
    CHECK(StartFlow{f.Setup()}.Show().page == Page::NoGame);
}

TEST_CASE("Start: a copy that isn't finished", "[start]") {
    const Folder f;
    f.Save();
    const std::string user = f.dir + "ours/";
    {
        StartFlow flow{f.Setup()};
        flow.Press(Action::Copy);
        Wait(flow);
    }
    // Whatever was asked for, before anything else
    StartFlow::Setup setup = f.Setup();
    setup.asked = f.dir + "gone.3ds";
    StartFlow flow{setup};
    REQUIRE(flow.Needed());
    CHECK(flow.Show().page == Page::HalfCopied);
    CHECK(flow.Show().title == "The Copy Isn't Finished");
    REQUIRE(flow.Show().buttons.size() == 3);
    flow.Press(Action::TryAgain);
    CHECK(flow.Finished());
    CHECK_FALSE(flow.TakeBack());

    StartFlow fresh{setup};
    fresh.Press(Action::StartFresh);
    CHECK(fresh.Finished());
    CHECK(fresh.TakeBack());
    StartFlow quit{setup};
    quit.Press(Action::Quit);
    CHECK_FALSE(quit.Finished());
    CHECK_FALSE(quit.TakeBack());

    REQUIRE(Copy::Undo(user) == Copy::Finished::Nothing);
    CHECK(StartFlow{f.Setup()}.Show().page == Page::NoGame); // no offer again
}

TEST_CASE("First start: no game", "[start]") {
    const Folder f;
    StartFlow flow{f.Setup()};
    REQUIRE(flow.Show().page == Page::NoGame);
    CHECK(Says(flow.Show(), "Games/UprisingVR"));
    Write(f.dir + "games/Some Game.3ds", std::string(0x4000, 'x'));
    flow.Press(Action::LookAgain);
    CHECK(flow.Show().page == Page::NoGame);
    CHECK(Says(flow.Show(), "Some Game.3ds"));
    flow.ChooseGame(f.dir + "games/Not There.3ds");
    CHECK(flow.Show().page == Page::NoGame);
    CHECK_FALSE(flow.Finished());
    flow.Press(Action::Quit);
    CHECK(flow.Quit());
    CHECK_FALSE(flow.Finished());
}

TEST_CASE("Start: why the app can't start at all, on the same page", "[start]") {
    StartFlow flow{{.problem = "The Save Folder Can't Be Made", .problem_line = "/nowhere/user"}};
    REQUIRE(flow.Needed());
    CHECK(flow.Show().page == Page::Problem);
    CHECK(flow.Show().title == "The Save Folder Can't Be Made");
    CHECK(Says(flow.Show(), "/nowhere/user"));
    REQUIRE(flow.Show().buttons.size() == 1);
    flow.Press(flow.Show().buttons.front().action);
    CHECK_FALSE(flow.Needed());
    CHECK(flow.Quit());
}

TEST_CASE("Start: the game that was asked for can't be played", "[start]") {
    const Folder f;
    f.Save(); // nothing is asked about a copy here
    Write(f.dir + "Some Game.3ds", std::string(0x4000, 'x'));
    Write(f.dir + "Installer.cia", std::string(0x4000, 'x'));
    StartFlow::Setup setup = f.Setup();
    setup.asked = f.dir + "Some Game.3ds";
    StartFlow flow{setup};
    REQUIRE(flow.Needed());
    CHECK(flow.Show().page == Page::NoGame);
    CHECK(flow.Show().title == "This Isn't Kid Icarus: Uprising");
    CHECK(Says(flow.Show(), "Some Game.3ds"));
    CHECK(Says(flow.Show(), "Games/UprisingVR"));
    flow.Press(Action::LookAgain); // still the same
    CHECK(flow.Show().page == Page::NoGame);
    CHECK(Says(flow.Show(), "Some Game.3ds"));
    flow.ChooseGame(f.dir + "Installer.cia");
    CHECK(flow.Show().title == "A .cia File Can't Be Played");
    CHECK(Says(flow.Show(), "Installer.cia"));

    setup.asked = f.dir + "gone.3ds";
    CHECK(StartFlow{setup}.Show().title == "Your Game Isn't Where It Was");
    setup.asked.clear();
    setup.azahar.clear();
    CHECK(StartFlow{setup}.Show().title == "Choose Your Game");
}

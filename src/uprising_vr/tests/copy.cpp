// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The copy from Azahar VR, with made-up folders in the temporary one.

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <fmt/format.h>

#ifndef _WIN32
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "common/folder_link.h"
#include "core/custom_tex/download.h"
#include "core/custom_tex/layers.h"
#include "core/custom_tex/optimize.h"
#include "core/savestate.h"
#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/platform.h"

using namespace UprisingVr;
namespace fs = std::filesystem;

namespace {

constexpr const char* kEur = "0004000000030200";
const std::string kSd = fmt::format("Nintendo 3DS/{0}/{0}/", std::string(32, '0'));
const std::string kSave = "sdmc/" + kSd + "title/00040000/00030200/data";
const std::string kExtra = "sdmc/" + kSd + "extdata/00000000/00000302";

std::string Read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void Write(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

/// Two names for one file (a hard link).
bool SameFile(const std::string& a, const std::string& b) {
    std::error_code ec;
    return fs::equivalent(a, b, ec);
}

/// Everything under a folder: a file's text and time, a link's goal.
std::map<std::string, std::string> Snapshot(const std::string& dir) {
    std::map<std::string, std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(dir)) {
        const std::string path = entry.path().generic_string();
        if (Common::FS::IsLink(entry.symlink_status())) {
            out[path] = "-> " + fs::read_symlink(entry.path()).generic_string();
        } else if (entry.is_regular_file()) {
            out[path] = fmt::format("{} {}", entry.last_write_time().time_since_epoch().count(),
                                    Read(path));
        } else {
            out[path] = "folder";
        }
    }
    return out;
}

/// A copy of a folder, links as links. fs::copy can't: not a junction, not one to nothing.
void CopyTree(const fs::path& from, const fs::path& to) {
    fs::create_directories(to);
    for (const auto& entry : fs::directory_iterator(from)) {
        const fs::path place = to / entry.path().filename();
        if (Common::FS::IsLink(entry.symlink_status())) {
            std::error_code ec;
            Common::FS::CreateFolderLink(fs::read_symlink(entry.path()), place, ec);
            REQUIRE_FALSE(ec);
        } else if (entry.is_directory()) {
            CopyTree(entry.path(), place);
        } else {
            fs::copy_file(entry.path(), place);
            fs::last_write_time(place, entry.last_write_time()); // what was played since counts
        }
    }
}

struct Folder {
    Folder() {
        static int count = 0;
        dir = (fs::temp_directory_path() /
               fmt::format("uprising-copy-{}-{}", Platform::ProcessId(), count++))
                  .generic_string() +
              "/";
        azahar = {dir + "azahar/", dir + "azahar/config/", dir + "azahar/sdmc/"};
        user = dir + "ours/";
        fs::create_directories(azahar.data);
        fs::create_directories(user);
    }
    ~Folder() {
        fs::remove_all(dir);
    }

    void Fill() const {
        const std::string& a = azahar.data;
        Write(a + kSave + "/00000001/save.bin", "their save");
        Write(a + kSave + "/00000001.metadata", "m");
        Write(a + kExtra + "/user/icon", "extra");
        Write(a + "config/qt-config.ini",
              "[VR]\nvr_menu_sounds=false\nvr_menu_sounds\\default=false\nvr_pokedaisy=1\n\n"
              "[WebService]\nnetwork_token=secret\n");
        Write(a + "config/custom/" + kEur + ".ini", "[VR]\nvr_kiu_arm=true\n");
        Write(a + "config/custom/" + kEur + ".aim", "aim");
        Write(a + "config/custom/" + kEur + ".dpad", "1");
        Write(a + "config/custom/0004000000054000.ini", "[VR]\nother=1\n");
        Write(a + "screen-placement.txt", std::string(kEur) + " 1 2\n0004000000054000 3\n");
        Write(a + "states/" + kEur + ".01.cst", std::string(4096, 'x'));
        Write(a + "cheats/" + kEur + ".txt", "cheat");
        Write(a + "load/mods/" + kEur + "/romfs/a.bin", "mod");
        Write(a + "load/mod-library/" + kEur + "/some-mod/manifest.json", "{}");
        const std::string packs = a + "load/texture-packs/" + kEur + "/";
        Write(packs + "HD/tex1_a.png", "picture");
        Write(packs + "HD/pack.json", "{}");
        Write(packs + "HD/some-mod/tex1_b.png", "mod's picture");
        Write(packs + ".HD.staged/tex1_a.png", "half an update");
        Write(dir + "elsewhere/HD/tex1_c.png", "another picture");
        // A pack's own notes as the app writes them: where it's from, and an optimized copy's
        // original
        CustomTex::Download::WriteMarker(packs + "HD", "made-up", "example.org", "");
        Write(packs + "HD-astc4x4/tex1_a.ktx", "optimized");
        Write(packs + "HD-astc4x4/" + CustomTex::Optimize::kMarker, R"({"source":"../HD"})");
        fs::create_directories(a + "load/textures");
        std::error_code linked; // as Azahar VR makes it: a junction on Windows
        Common::FS::CreateFolderLink(packs + "HD", a + "load/textures/" + kEur, linked);
        REQUIRE_FALSE(linked);
        Write(packs + CustomTex::Layers::kStateFile,
              fmt::format(R"({{"version":1,"entries":[{{"pack":"HD","key":""}},)"
                          R"({{"pack":"{}elsewhere/HD","key":"k"}}]}})",
                          dir));
    }

    Copy::Result Make(Copy::Conditions conditions = {}) {
        progress.cancel = false;
        return Copy::Make(Copy::Find({azahar}), user, progress, conditions);
    }

    std::string dir;
    std::string user;
    Copy::AzaharVr azahar;
    Copy::Progress progress;
};

std::string Backup(const std::string& user) {
    std::string name;
    if (fs::exists(user + "backups")) {
        for (const auto& entry : fs::directory_iterator(user + "backups")) {
            name = std::max(name, entry.path().generic_string() + "/");
        }
    }
    return name;
}

} // namespace

TEST_CASE("Copy: what is found", "[copy]") {
    const Folder f;
    CHECK_FALSE(Copy::Find({f.azahar}).Any());
    CHECK_FALSE(Copy::Find({{f.dir + "no/", f.dir + "no/", f.dir + "no/"}}).Any());
    // Settings for every game, and another game's, are no reason to ask.
    Write(f.azahar.config + "qt-config.ini", "[VR]\nvr_menu_sounds=false\n");
    Write(f.azahar.config + "custom/0004000000054000.ini", "[VR]\na=1\n");
    CHECK_FALSE(Copy::Find({f.azahar}).Any());

    f.Fill();
    const auto before = Snapshot(f.azahar.data);
    const Copy::Found found = Copy::Find({f.azahar});
    CHECK(found.Titles(Copy::Kind::Save) == std::vector<u64>{0x0004000000030200});
    CHECK(found.Has(Copy::Kind::Settings));
    CHECK(found.Has(Copy::Kind::Mods));
    CHECK(found.Has(Copy::Kind::Textures));
    CHECK(found.Bytes(Copy::Kind::Save) == 16);
    CHECK_FALSE(found.Has(Copy::Kind::States)); // another version's, or none at all
    CHECK(Snapshot(f.azahar.data) == before);

    // The one played last, of two
    const Folder g;
    Write(g.azahar.data + kSave + "/00000001/save.bin", "newer");
    fs::last_write_time(g.azahar.data + kSave + "/00000001/save.bin",
                        fs::file_time_type::clock::now() + std::chrono::hours(1));
    CHECK(Copy::Find({f.azahar, g.azahar}).azahar.data == g.azahar.data);
    CHECK(Copy::Find({g.azahar, f.azahar}).azahar.data == g.azahar.data);
}

TEST_CASE("Copy: into an empty folder", "[copy]") {
    Folder f;
    f.Fill();
    const auto before = Snapshot(f.azahar.data);
    const bool cheap = GENERATE(true, false);
    INFO(cheap);
    REQUIRE(f.Make({.cheap = cheap}) == Copy::Result::Done);
    CHECK(f.progress.Percent() == 100);
    CHECK_FALSE(fs::exists(f.user + kSave)); // not before Finish
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Copied);

    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "their save");
    CHECK(Read(f.user + kExtra + "/user/icon") == "extra");
    const std::string ini = Read(f.user + "config/qt-config.ini");
    CHECK(ini == "[VR]\nvr_menu_sounds=false\nvr_menu_sounds\\default=false\n");
    CHECK(Read(f.user + "config/custom/" + kEur + ".ini") == "[VR]\nvr_kiu_arm=true\n");
    CHECK(Read(f.user + "config/custom/" + kEur + ".dpad") == "1");
    CHECK_FALSE(fs::exists(f.user + "config/custom/" + kEur + ".aim")); // no Check Aim here
    CHECK_FALSE(fs::exists(f.user + "config/custom/0004000000054000.ini"));
    CHECK(Read(f.user + "screen-placement.txt") == std::string(kEur) + " 1 2\n");
    CHECK_FALSE(fs::exists(f.user + "states"));
    CHECK(Read(f.user + "cheats/" + kEur + ".txt") == "cheat");
    CHECK(Read(f.user + "load/mods/" + kEur + "/romfs/a.bin") == "mod");

    // The packs: both, the one that's on by our own link, no half update
    const std::string packs = f.user + "load/texture-packs/" + kEur + "/";
    CHECK(Read(packs + "HD/tex1_a.png") == "picture");
    CHECK(Read(packs + "HD (2)/tex1_c.png") == "another picture");
    CHECK_FALSE(fs::exists(packs + ".HD.staged"));
    CHECK(fs::canonical(f.user + "load/textures/" + kEur) == fs::canonical(packs + "HD"));
    const auto layers = CustomTex::Layers::ReadSaved(f.user + "load/", 0x0004000000030200);
    REQUIRE(layers);
    REQUIRE(layers->entries.size() == 2);
    CHECK(layers->entries[0].pack == fs::canonical(packs + "HD").generic_string());
    CHECK(layers->entries[1].pack == fs::canonical(packs + "HD (2)").generic_string());
    CHECK(layers->entries[1].key == "k");

    CHECK(fs::path(CustomTex::Optimize::SourceOf(packs + "HD-astc4x4").value_or("")) ==
          fs::path(packs + "HD"));
    CHECK(CustomTex::Download::MarkerId(packs + "HD") == "made-up");
    // No file or link of ours names a folder of Azahar VR's.
    for (const auto& [path, text] : Snapshot(f.user)) {
        INFO(path);
        CHECK(text.find(f.dir + "azahar") == std::string::npos);
        CHECK(text.find("elsewhere") == std::string::npos);
    }

    // What is written in place is never the same file as Azahar VR's.
    const std::string theirs = f.azahar.data + "load/texture-packs/" + kEur + "/HD/";
    CHECK_FALSE(SameFile(packs + "HD/pack.json", theirs + "pack.json"));
    CHECK_FALSE(SameFile(packs + "HD/some-mod/tex1_b.png", theirs + "some-mod/tex1_b.png"));
    CHECK_FALSE(SameFile(f.user + kSave + "/00000001/save.bin",
                         f.azahar.data + kSave + "/00000001/save.bin"));
    // Its pictures are, where the disk can't clone (run it once with TMPDIR on such a one).
#ifdef _WIN32
    const bool clones = false; // no clones are made there; NTFS has hard links
#else
    const std::string clone =
        fmt::format("cp --reflink=always '{}tex1_a.png' '{}probe' 2>/dev/null", theirs, f.dir);
    const bool clones = std::system(clone.c_str()) == 0;
#endif
    if (!clones) {
        CHECK(SameFile(packs + "HD/tex1_a.png", theirs + "tex1_a.png") == cheap);
    }
    CHECK((fs::last_write_time(packs + "HD/tex1_a.png") == // times aren't printable everywhere
           fs::last_write_time(theirs + "tex1_a.png")));

    CHECK(Snapshot(f.azahar.data) == before);
    CHECK_FALSE(fs::exists(f.user + ".azahar-copy"));
    CHECK(Backup(f.user).empty());
    CHECK(Copy::ReadAnswer(f.user) == Copy::Answer::Copied);
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing);

    // Azahar VR can go: nothing leans on its folder.
    fs::remove_all(f.azahar.data);
    fs::remove_all(f.dir + "elsewhere");
    CHECK(Read(f.user + "load/textures/" + kEur + "/tex1_a.png") == "picture");
}

TEST_CASE("Copy: save states, only the ones this build made", "[copy]") {
    Folder f;
    f.Fill();
    const auto state = [&](const std::string& name, const std::array<u8, 256>& header) {
        Write(f.azahar.data + "states/" + name,
              std::string(header.begin(), header.end()) + " in " + f.azahar.sdmc);
    };
    const u64 title = 0x0004000000030200;
    const auto ours = Core::CurrentStateHeader(title, 1794000000);
    state(std::string(kEur) + ".02.cst", ours);
    state(std::string(kEur) + ".03.cst",
          Core::MakeStateHeader(title, std::string(40, 'a'), "1.0.0", "AZF 1.0.0", 1794000000));
    state(std::string(kEur) + ".04.cst", Core::CurrentStateHeader(title + 1, 1794000000));
    const Copy::Found found = Copy::Find({f.azahar});
    CHECK(found.Titles(Copy::Kind::States) == std::vector<u64>{title});
    CHECK(found.states_left == 1);
    REQUIRE(f.Make() == Copy::Result::Done);
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Copied);
    // As it is, Azahar VR's folder in it too: loading makes the paths ours (common/state_paths.h).
    CHECK(Read(f.user + "states/" + kEur + ".02.cst") ==
          Read(f.azahar.data + "states/" + kEur + ".02.cst"));
    CHECK(std::distance(fs::directory_iterator(f.user + "states"), {}) == 1);
}

TEST_CASE("Copy: the shaders Azahar VR has seen", "[copy]") {
    Folder f;
    const std::string vulkan = "shaders/vulkan/", store = vulkan + "transferable/" + kEur;
    for (const std::string& name :
         {store + "_vs.vkch", store + "_pl.vkch", vulkan + "transferable/0004000000054000_vs.vkch",
          vulkan + "pipeline/" + kEur + "-1.bin", vulkan + "pipeline/" + kEur + "-loading.flag"}) {
        Write(f.azahar.data + name, "theirs");
    }
    CHECK_FALSE(Copy::Find({f.azahar}).Any()); // no reason to ask
    f.Fill();
    CHECK_FALSE(Copy::Find({f.azahar}).Has(Copy::Kind::Shaders)); // an older Azahar VR's
    const std::string marker = vulkan + "azaharvr-cache-epoch-1";
    Write(f.azahar.data + marker, "");
    const bool ours = GENERATE(false, true);
    if (ours) {
        Write(f.user + store + "_pl.vkch", "ours");
    }
    REQUIRE(f.Make() == Copy::Result::Done);
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Copied);
    CHECK(Read(f.user + store + "_vs.vkch") == "theirs");
    CHECK(Read(f.user + store + "_pl.vkch") == (ours ? "ours" : "theirs"));
    CHECK(fs::exists(f.user + marker));
    CHECK_FALSE(fs::exists(f.user + store + "_fs.vkch"));
    CHECK_FALSE(fs::exists(f.user + vulkan + "pipeline"));
    CHECK_FALSE(fs::exists(f.user + vulkan + "transferable/0004000000054000_vs.vkch"));
}

TEST_CASE("Copy: over what's there, again and again", "[copy]") {
    Folder f;
    f.Fill();
    Write(f.user + kSave + "/00000001/save.bin", "my save");
    Write(f.user + "config/qt-config.ini", "[VR]\nmine=1\n");
    Write(f.user + "config/ways.ini", "ways");
    Write(f.user + "load/texture-packs/" + kEur + "/HD/tex1_a.png", "my picture");
    Write(f.user + "states/mine.cst", "state");

    REQUIRE(f.Make() == Copy::Result::Done);
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Copied);
    const std::string backup = Backup(f.user);
    REQUIRE_FALSE(backup.empty());
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "their save");
    CHECK(Read(backup + kSave + "/00000001/save.bin") == "my save");
    CHECK(Read(backup + "config/qt-config.ini") == "[VR]\nmine=1\n");
    CHECK(Read(f.user + "config/qt-config.ini").find("mine=1\nvr_menu_sounds") !=
          std::string::npos);
    CHECK(Read(backup + "config/ways.ini") == "ways");
    CHECK_FALSE(fs::exists(f.user + "config/ways.ini"));
    CHECK(Read(f.user + "load/texture-packs/" + kEur + "/HD/tex1_a.png") == "my picture");
    CHECK(Read(f.user + "states/mine.cst") == "state");

    Write(f.user + kSave + "/00000001/save.bin", "played on");
    REQUIRE(Copy::AskAtNextStart(f.user));
    CHECK(Copy::Asks(Copy::ReadAnswer(f.user)));
    REQUIRE(f.Make() == Copy::Result::Done);
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Copied);
    bool kept = false;
    for (const auto& entry : fs::directory_iterator(f.user + "backups")) {
        for (const auto& file : fs::recursive_directory_iterator(entry.path())) {
            kept |= file.is_regular_file() && Read(file.path().string()) == "played on";
        }
    }
    CHECK(kept);
}

TEST_CASE("Copy: cut off at any point", "[copy]") {
    // While it's made: no plan, so it goes.
    Folder f;
    f.Fill();
    Write(f.user + ".azahar-copy/000/half", "x");
    Write(f.user + kSave + "/00000001/save.bin", "my save");
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing);
    CHECK_FALSE(fs::exists(f.user + ".azahar-copy"));
    Write(f.user + ".azahar-copy/plan.txt", "uprising-vr copy 1\nbackup\tx\nreplace\t000\ta\n");
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing); // a plan with no end
    Write(f.user + ".azahar-copy/plan.txt",
          "uprising-vr copy 1\nbackup\tx\nreplace\t000\t../a\nend\n");
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing); // nor one that leads out
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "my save");

    // While it goes in place: the process is stopped after every step in turn, by a folder that
    // can't be written. Every state on the way must end the same.
    REQUIRE(f.Make() == Copy::Result::Done);
    const std::string half = f.dir + "half/";
    const auto step = [&](const auto& change) {
        fs::remove_all(half);
        CopyTree(f.user, half);
        change();
        REQUIRE(Copy::Finish(half) == Copy::Finished::Copied);
        CHECK(Read(half + kSave + "/00000001/save.bin") == "their save");
        CHECK(Read(Backup(half) + kSave + "/00000001/save.bin") == "my save");
        CHECK(Read(half + "config/qt-config.ini").find("vr_menu_sounds=false") !=
              std::string::npos);
        CHECK_FALSE(fs::exists(half + ".azahar-copy"));
    };
    std::string backup;
    {
        const std::string plan = Read(f.user + ".azahar-copy/plan.txt");
        const auto at = plan.find("backup\t") + 7;
        backup = plan.substr(at, plan.find('\n', at) - at);
    }
    step([] {});
    step([&] { // ours is away, theirs not there yet
        const std::string to = half + "backups/" + backup + "/" + kSave;
        fs::create_directories(fs::path(to).parent_path());
        fs::rename(half + kSave, to);
    });
    step([&] { // the first line whole
        const std::string to = half + "backups/" + backup + "/" + kSave;
        fs::create_directories(fs::path(to).parent_path());
        fs::rename(half + kSave, to);
        fs::rename(half + ".azahar-copy/000", half + kSave);
    });

    // A place that can't be written: ours is back, and the next start goes on.
    fs::remove_all(half);
    CopyTree(f.user, half);
    Write(half + "cheats", "a file where a folder has to go");
    CHECK(Copy::Finish(half) == Copy::Finished::Failed);
    CHECK(fs::exists(half + ".azahar-copy/plan.txt"));
    fs::remove(half + "cheats");
    CHECK(Copy::Finish(half) == Copy::Finished::Copied);
    CHECK(Read(half + "cheats/" + kEur + ".txt") == "cheat");
}

TEST_CASE("Copy: taken back when it can't be finished", "[copy]") {
    const bool played_before = GENERATE(true, false);
    // Every place in turn is one that can't be written: a file where a folder has to go, or a
    // folder where a file has to.
    const std::string at = GENERATE(as<std::string>{}, "cheats", "config/custom",
                                    "load/mod-library", "load/textures", "screen-placement.txt");
    INFO(played_before << " " << at);
    Folder f;
    f.Fill();
    fs::create_directories(f.user + "config");
    if (played_before) {
        Write(f.user + kSave + "/00000001/save.bin", "my save");
        Write(f.user + "config/qt-config.ini", "[VR]\nmine=1\n");
        Write(f.user + "load/texture-packs/" + kEur + "/HD/tex1_a.png", "my picture");
        Write(f.user + "load/mods/" + kEur + "/mine.bin", "my mod");
    }
    const auto before = Snapshot(f.user);
    REQUIRE(f.Make() == Copy::Result::Done);
    CHECK(Copy::Unfinished(f.user));
    if (at.ends_with(".txt")) {
        fs::create_directories(f.user + at);
    } else {
        Write(f.user + at, "in the way");
    }
    CHECK(Copy::Finish(f.user) == Copy::Finished::Failed);
    CHECK(Copy::Finish(f.user) == Copy::Finished::Failed);
    CHECK(Copy::Unfinished(f.user));
    CHECK(Copy::Undo(f.user) == Copy::Finished::Nothing); // with it still in the way
    CHECK_FALSE(Copy::Unfinished(f.user));
    CHECK(Copy::ReadAnswer(f.user) == Copy::Answer::Fresh);
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing);
    fs::remove(f.user + at);
    fs::remove(f.user + "config/azahar-copy.txt");
    // Without the times: a file that was merged into is back from its backup. The empty folders on
    // the way may stay.
    const auto files = [](const std::map<std::string, std::string>& all) {
        std::map<std::string, std::string> out;
        for (const auto& [path, what] : all) {
            if (what != "folder") {
                out[path] = what.substr(what.find(' '));
            }
        }
        return out;
    };
    CHECK(files(Snapshot(f.user)) == files(before));
}

TEST_CASE("Copy: taking back, cut off or held up, goes on", "[copy]") {
    Folder f;
    f.Fill();
    Write(f.user + kSave + "/00000001/save.bin", "my save");
    Write(f.user + "config/qt-config.ini", "[VR]\nmine=1\n");
    REQUIRE(f.Make() == Copy::Result::Done);
    fs::create_directories(f.user + "screen-placement.txt");
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Failed);
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "their save");
    // The backup can't be put back now: still no game, and the next start goes back, not on.
    const std::string backup = Backup(f.user);
    fs::rename(backup + "config/qt-config.ini", f.dir + "aside");
    fs::rename(f.user + "config", f.dir + "config-aside");
    Write(f.user + "config", "in the way");
    fs::create_directories(backup + "config");
    fs::rename(f.dir + "aside", backup + "config/qt-config.ini");
    CHECK(Copy::Undo(f.user) == Copy::Finished::Failed);
    CHECK(Copy::Unfinished(f.user));
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "my save");
    fs::remove(f.user + "screen-placement.txt"); // it could go on now
    CHECK(Copy::Finish(f.user) == Copy::Finished::Failed);
    fs::remove(f.user + "config");
    fs::rename(f.dir + "config-aside", f.user + "config");
    CHECK(Copy::Finish(f.user) == Copy::Finished::Nothing);
    CHECK_FALSE(Copy::Unfinished(f.user));
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "my save");
    CHECK(Read(f.user + "config/qt-config.ini") == "[VR]\nmine=1\n");
    CHECK_FALSE(fs::exists(f.user + "load/mods/" + kEur));
    CHECK(Copy::ReadAnswer(f.user) == Copy::Answer::Fresh);
}

TEST_CASE("Copy: nothing goes over what was played since", "[copy]") {
    Folder f;
    f.Fill();
    Write(f.user + kSave + "/00000001/save.bin", "my save");
    Write(f.user + kExtra + "/user/icon", "my extra");
    REQUIRE(f.Make() == Copy::Result::Done);
    // After the plan, a game that ran on: its extra data stays with it.
    Write(f.user + kSave + "/00000001/save.bin", "played since");
    fs::last_write_time(f.user + kSave + "/00000001/save.bin",
                        fs::last_write_time(f.user + ".azahar-copy/plan.txt") +
                            std::chrono::seconds(5));
    const bool back = GENERATE(true, false);
    INFO(back);
    Write(f.user + "cheats", "in the way");
    REQUIRE(Copy::Finish(f.user) == Copy::Finished::Failed);
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "played since");
    fs::remove(f.user + "cheats");
    REQUIRE((back ? Copy::Undo(f.user) : Copy::Finish(f.user)) ==
            (back ? Copy::Finished::Nothing : Copy::Finished::Copied));
    CHECK(Read(f.user + kSave + "/00000001/save.bin") == "played since");
    CHECK(Read(f.user + kExtra + "/user/icon") == "my extra");
    CHECK(fs::exists(f.user + "cheats/" + kEur + ".txt") == !back);
}

#ifndef _WIN32
TEST_CASE("Copy: a folder without write permission", "[copy]") {
    if (geteuid() == 0) {
        SKIP("root may write anywhere");
    }
    Folder f;
    f.Fill();
    Write(f.user + "load/mods/" + kEur + "/mine.bin", "my mod");
    REQUIRE(f.Make() == Copy::Result::Done);
    fs::permissions(f.user + "load/mods", fs::perms::owner_read | fs::perms::owner_exec);
    CHECK(Copy::Finish(f.user) == Copy::Finished::Failed);
    CHECK(Copy::Undo(f.user) == Copy::Finished::Nothing);
    CHECK(Read(f.user + "load/mods/" + kEur + "/mine.bin") == "my mod");
    CHECK_FALSE(fs::exists(f.user + kSave));
    fs::permissions(f.user + "load/mods", fs::perms::owner_all);
}
#endif

TEST_CASE("Copy: refused", "[copy]") {
    Folder f;
    f.Fill();
    Write(f.user + "config/qt-config.ini", "[VR]\nmine=1\n");
    const auto before = Snapshot(f.user);
    CHECK(f.Make({.free_space = [](const std::string&) { return 1000; }}) == Copy::Result::NoSpace);
    CHECK(f.progress.needed > 1000);
    CHECK(f.Make({.open = [](const Copy::AzaharVr&) { return true; }}) ==
          Copy::Result::AzaharIsOpen);
    int asked = 0; // started during the copy
    CHECK(f.Make({.open = [&](const Copy::AzaharVr&) { return ++asked == 2; }}) ==
          Copy::Result::AzaharIsOpen);
    // the save is written while it's copied
    const auto writes = [&](const std::string&) -> u64 {
        Write(f.azahar.data + kSave + "/00000001/save.bin", "their longer save");
        return ~0ull;
    };
    CHECK(f.Make({.free_space = writes}) == Copy::Result::Changed);
    const auto cancels = [&](const std::string&) -> u64 {
        f.progress.cancel = true;
        return ~0ull;
    };
    CHECK(f.Make({.free_space = cancels}) == Copy::Result::Cancelled);
    CHECK(Snapshot(f.user) == before);
}

#ifndef _WIN32
TEST_CASE("Copy: Azahar VR runs", "[copy]") {
    const Folder f;
    CHECK_FALSE(Copy::IsOpen(f.azahar));
    const std::string marker = f.azahar.data + "crash-reports/running";
    Write(marker, fmt::format("version=1\npid={}\n", getpid()));
    CHECK_FALSE(Copy::IsOpen(f.azahar)); // another program has the number now
    const pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_NAME, "azahar");
        Write(marker, fmt::format("version=1\npid={}\n", getpid()));
        pause();
        _exit(0);
    }
    bool open = false;
    for (int i = 0; i < 200 && !(open = Copy::IsOpen(f.azahar)); ++i) {
        usleep(10000);
    }
    CHECK(open);
    kill(pid, SIGKILL);
    waitpid(pid, nullptr, 0);
    CHECK_FALSE(Copy::IsOpen(f.azahar));
}
#else
TEST_CASE("Copy: Azahar VR runs", "[copy]") {
    const Folder f;
    CHECK_FALSE(Copy::IsOpen(f.azahar));
    // A marker left by a crash, with no azahar.exe there.
    Write(f.azahar.data + "crash-reports/running", "version=1\npid=0\n");
    CHECK_FALSE(Copy::IsOpen(f.azahar));
}
#endif

TEST_CASE("Copy: the answer", "[copy]") {
    const Folder f;
    CHECK(Copy::ReadAnswer(f.user) == Copy::Answer::None);
    for (const auto answer : {Copy::Answer::Copied, Copy::Answer::Fresh, Copy::Answer::Again}) {
        REQUIRE(Copy::WriteAnswer(f.user, answer));
        CHECK(Copy::ReadAnswer(f.user) == answer);
    }
    CHECK_FALSE(Copy::Asks(Copy::Answer::Copied));
    CHECK_FALSE(Copy::Asks(Copy::Answer::Fresh));
}

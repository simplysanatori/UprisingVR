// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game finder, with made-up files (headers written here, no game data). The two tests with
// real games take their paths from UPRISING_TEST_EUR and UPRISING_TEST_USA and skip without.

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "common/file_util.h"
#include "common/folder_link.h"
#include "core/file_sys/cia_container.h"
#include "core/file_sys/ncch_container.h"
#include "core/file_sys/title_metadata.h"
#include "frame_xr/input/kiu_turn.h"
#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/launcher/azahar_config.h"
#include "uprising_vr/launcher/game_finder.h"
#include "uprising_vr/launcher/own_start.h"
#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/platform.h"

#ifdef _WIN32
#include <windows.h>

#include <shlobj.h> // after windows.h
#include "common/string_util.h"
#endif

using namespace UprisingVr;
namespace fs = std::filesystem;
namespace Kiu = FrameXr::Input::KiuTurn;

namespace {

constexpr u64 kEur = 0x0004000000030200;
constexpr u64 kUsa = 0x0004000000030100;
constexpr u64 kJapan = 0x0004000000030000;
constexpr u64 kOther = 0x0004000000054000;

#ifdef _WIN32
bool MakeShortcut(const std::string& file, std::string target) {
    std::replace(target.begin(), target.end(), '/', '\\');
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* link = nullptr;
    IPersistFile* out = nullptr;
    const bool made =
        SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void**>(&link))) &&
        SUCCEEDED(link->SetPath(Common::UTF8ToUTF16W(target).c_str())) &&
        SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&out))) &&
        SUCCEEDED(out->Save(Common::UTF8ToUTF16W(file).c_str(), TRUE));
    if (out) {
        out->Release();
    }
    if (link) {
        link->Release();
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return made;
}
#endif

/// A folder of its own for a test, also as the user folder: the check looks there for mods.
struct TestFolder { // not "Folder": the Windows shell has one of its own
    TestFolder() {
        static int count = 0;
        // canonical: Windows may have its short name here (RUNNER~1), a shortcut gives the long one
        dir = (fs::canonical(fs::temp_directory_path()) /
               fmt::format("uprising-finder-{}-{}", Platform::ProcessId(), count++))
                  .generic_string() +
              "/";
        fs::create_directories(dir);
        static const std::string user = [this] {
            const std::string path = dir + "user/";
            FileUtil::SetUserPath(path);
            return path;
        }();
    }
    ~TestFolder() {
        fs::remove_all(dir);
    }
    std::string dir;
};

/// Zeros, with the words the app looks for in one build's code.
std::vector<u8> Code(const Kiu::Build& build) {
    std::vector<u8> code(0x704200 - 0x100000);
    for (const auto& w : build.code_check) {
        std::memcpy(code.data() + (w.addr - 0x100000), &w.word, 4);
    }
    return code;
}

void Write(const std::string& path, const std::vector<u8>& data) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(data.data()),
               static_cast<std::streamsize>(data.size()));
}
void Write(const std::string& path, const std::string& text) {
    Write(path, std::vector<u8>(text.begin(), text.end()));
}

/// A .cxi: a header, an empty extended header and the code, stored as it is.
std::vector<u8> Cxi(u64 title, const std::vector<u8>& code, bool encrypted = false) {
    constexpr u32 kUnit = 0x200;
    constexpr u32 kExeFs = 0x200 + sizeof(ExHeader_Header);
    NCCH_Header header{};
    header.magic = FileUtil::MakeMagic('N', 'C', 'C', 'H');
    header.program_id = title;
    header.no_crypto.Assign(encrypted ? 0 : 1);
    header.extended_header_size = 0x400;
    header.exefs_offset = kExeFs / kUnit;
    header.exefs_size = static_cast<u32>((sizeof(ExeFs_Header) + code.size()) / kUnit + 1);
    ExeFs_Header exefs{};
    std::strcpy(exefs.section[0].name, ".code");
    exefs.section[0].size = static_cast<u32>(code.size());
    std::vector<u8> file(kExeFs + header.exefs_size * kUnit);
    std::memcpy(file.data(), &header, sizeof(header));
    std::memcpy(file.data() + kExeFs, &exefs, sizeof(exefs));
    std::memcpy(file.data() + kExeFs + sizeof(exefs), code.data(), code.size());
    return file;
}

/// A .3ds / .cci: the same with a card's header before it.
std::vector<u8> Cci(const std::vector<u8>& cxi) {
    NCSD_Header header{};
    header.magic = FileUtil::MakeMagic('N', 'C', 'S', 'D');
    header.partitions[0].offset = 1;
    header.partitions[0].size = static_cast<u32>(cxi.size() / 0x200);
    std::vector<u8> file(0x200 + cxi.size());
    std::memcpy(file.data(), &header, sizeof(header));
    std::memcpy(file.data() + 0x200, cxi.data(), cxi.size());
    return file;
}

/// An installed title under an SD card folder; returns its .app.
std::string Install(const std::string& sdmc, u64 title, const std::vector<u8>& cxi) {
    const std::string content =
        fmt::format("{0}Nintendo 3DS/{1}/{1}/title/{2:08x}/{3:08x}/content/", sdmc,
                    std::string(32, '0'), static_cast<u32>(title >> 32), static_cast<u32>(title));
    // the title's metadata: a signature's type, its room, the body and one content
    using Tmd = FileSys::TitleMetadata;
    constexpr std::size_t kBody = 0x140;
    Tmd::Body body{};
    body.title_id = title;
    body.content_count = 1;
    body.contentinfo[0].command_count = 1;
    Tmd::ContentChunk chunk{};
    chunk.id = 0x1A;
    chunk.size = cxi.size();
    std::vector<u8> tmd(kBody + sizeof(body) + sizeof(chunk));
    const u8 kRsa2048Sha256[4]{0, 1, 0, 4};
    std::memcpy(tmd.data(), kRsa2048Sha256, 4);
    std::memcpy(tmd.data() + kBody, &body, sizeof(body));
    std::memcpy(tmd.data() + kBody + sizeof(body), &chunk, sizeof(chunk));
    Write(content + "00000000.tmd", tmd);
    Write(content + "0000001a.app", cxi);
    return content + "0000001a.app";
}

GamePlaces Places(const TestFolder& f) {
    return {f.dir + "own/config/game-path.txt",
            {f.dir + "own/config/qt-config.ini", f.dir + "own/sdmc/"},
            {{f.dir + "azahar/config/qt-config.ini", f.dir + "azahar/sdmc/"}}};
}

/// Every file under a folder with its size and time, to see that nothing was written.
std::map<std::string, std::pair<std::uintmax_t, fs::file_time_type>> Listing(
    const std::string& dir) {
    std::map<std::string, std::pair<std::uintmax_t, fs::file_time_type>> out;
    for (const auto& e : fs::recursive_directory_iterator(dir)) {
        out[e.path().string()] = {e.is_regular_file() ? e.file_size() : 0, e.last_write_time()};
    }
    return out;
}

} // namespace

TEST_CASE("Game check: the code decides the version", "[launcher]") {
    CHECK(CheckCode(kEur, Code(Kiu::kBuildEur)).Usable());
    CHECK(CheckCode(kUsa, Code(Kiu::kBuildUsaRev1)).Usable());
    CHECK(std::string(CheckCode(kUsa, Code(Kiu::kBuildUsaRev1)).build) == "USA Rev 1");
    CHECK(CheckCode(kUsa, Code(Kiu::kBuildEur)).check == GameCheck::FirstUsa);
    CHECK(CheckCode(kUsa, {}).check == GameCheck::FirstUsa);
    CHECK(CheckCode(kEur, Code(Kiu::kBuildUsaRev1)).check == GameCheck::OtherVersion);
    CHECK(CheckCode(kJapan, Code(Kiu::kBuildEur)).check == GameCheck::OtherVersion);
    CHECK(CheckCode(kOther, Code(Kiu::kBuildEur)).check == GameCheck::OtherGame);
    // one word off, and code that ends inside a word
    auto code = Code(Kiu::kBuildEur);
    code[0x703D4C - 0x100000] ^= 1;
    CHECK_FALSE(CheckCode(kEur, code).Usable());
    code = Code(Kiu::kBuildEur);
    code.resize(0x704184 - 0x100000 + 2);
    CHECK_FALSE(CheckCode(kEur, code).Usable());
}

TEST_CASE("Game check: files", "[launcher]") {
    const TestFolder f;
    const auto check = [&](const std::string& name, const std::vector<u8>& data) {
        Write(f.dir + name, data);
        return CheckGame(f.dir + name);
    };
    const auto eur = Cxi(kEur, Code(Kiu::kBuildEur));
    CHECK(check("eur.cxi", eur).Usable());
    CHECK(check("eur.3ds", Cci(eur)).Usable());
    CHECK(check("eur.cci", Cci(eur)).title == kEur);
    CHECK(check("usa.cci", Cci(Cxi(kUsa, Code(Kiu::kBuildUsaRev1)))).Usable());
    CHECK(check("usa0.cci", Cci(Cxi(kUsa, Code(Kiu::kBuildEur)))).check == GameCheck::FirstUsa);
    CHECK(check("jp.cci", Cci(Cxi(kJapan, {}))).check == GameCheck::OtherVersion);
    CHECK(check("other.cci", Cci(Cxi(kOther, Code(Kiu::kBuildEur)))).check == GameCheck::OtherGame);

    // Encrypted: the header says so, the rest is noise either way
    CHECK(check("locked.3ds", Cci(Cxi(kEur, Code(Kiu::kBuildEur), true))).check ==
          GameCheck::Encrypted);
    CHECK(check("locked.cxi", Cxi(kUsa, {}, true)).check == GameCheck::Encrypted);
    CHECK(check("locked-other.3ds", Cci(Cxi(kOther, {}, true))).check == GameCheck::OtherGame);

    // A copy cut short: the title is there, the code isn't
    auto half = eur;
    half.resize(half.size() / 2);
    CHECK(check("half.cxi", half).check == GameCheck::Damaged);

    CHECK(CheckGame(f.dir + "nothing.3ds").check == GameCheck::Missing);
    CHECK(CheckGame(f.dir).check == GameCheck::Missing); // a folder
    CHECK(CheckGame("").check == GameCheck::Missing);
    CHECK(check("text.3ds", std::vector<u8>(5000, 'a')).check == GameCheck::OtherGame);
    CHECK(check("empty.3ds", {}).check == GameCheck::OtherGame);
    CHECK(check("game.cia", std::vector<u8>(0x4000, 'a')).check == GameCheck::NeedsInstall);
}

TEST_CASE("Start: a game that can be played, but the choice can't be kept", "[launcher][start]") {
    const TestFolder f;
    const std::string chosen = f.dir + "elsewhere/My Game.cxi";
    Write(chosen, Cxi(kEur, Code(Kiu::kBuildEur)));
    Write(f.dir + "ours/config", std::string("a file, where the folder should be"));
    GamePlaces places;
    places.saved = f.dir + "ours/config/game-path.txt";
    places.folder = f.dir + "games/";
    StartFlow flow{{.user = f.dir + "ours/", .places = places}};
    REQUIRE(flow.Show().page == StartFlow::Page::NoGame);
    flow.ChooseGame(chosen);
    const auto view = flow.Show();
    CHECK(view.page == StartFlow::Page::NoGame);
    CHECK(view.title == "Your Choice Can't Be Saved");
    REQUIRE(view.lines.size() == 2);
    CHECK(view.lines[0] == "My Game.cxi");
    CHECK(view.lines[1].find("Games/UprisingVR") != std::string::npos);
    CHECK(view.buttons.size() == 3);
    // Both ways out
    fs::remove(f.dir + "ours/config");
    flow.ChooseGame(chosen);
    CHECK(flow.Finished());
}

TEST_CASE("Game check: every result but Usable has a message", "[launcher]") {
    for (const GameCheck check :
         {GameCheck::Missing, GameCheck::OtherGame, GameCheck::OtherVersion, GameCheck::FirstUsa,
          GameCheck::Encrypted, GameCheck::NeedsInstall, GameCheck::Damaged}) {
        CHECK_FALSE(std::string(MessageFor(check)).empty());
    }
    CHECK(std::string(MessageFor(GameCheck::Usable)).empty());
}

TEST_CASE("Azahar's settings: game folders and the SD card", "[launcher]") {
    const auto c = ParseAzaharConfig(
        "[Data%20Storage]\nsdmc_directory=/old/sdmc/\nsdmc_directory\\default=false\n"
        "use_custom_storage=false\nuse_custom_storage\\default=true\n\n"
        "[UI]\nPaths\\gamedirs\\1\\deep_scan=false\nPaths\\gamedirs\\1\\path=INSTALLED\n"
        "Paths\\gamedirs\\2\\path=SYSTEM\n"
        "Paths\\gamedirs\\10\\path=/last\n"
        "Paths\\gamedirs\\3\\deep_scan=true\nPaths\\gamedirs\\3\\deep_scan\\default=false\n"
        "Paths\\gamedirs\\3\\path=/roms/3ds\n"
        "Paths\\gamedirs\\4\\deep_scan=false\r\nPaths\\gamedirs\\4\\path=\"/a, b/\\x30ab\\xe9\"\r\n"
        "Paths\\gamedirs\\size=10\n[Other]\nPaths\\gamedirs\\5\\path=/no\n");
    REQUIRE(c.game_dirs.size() == 3);
    CHECK(c.game_dirs[0].path == "/roms/3ds");
    CHECK(c.game_dirs[0].deep);
    CHECK(c.game_dirs[1].path == "/a, b/\xE3\x82\xAB\xC3\xA9");
    CHECK_FALSE(c.game_dirs[1].deep);
    CHECK(c.game_dirs[2].path == "/last");
    CHECK(c.sdmc.empty());
    CHECK(ParseAzaharConfig("[Data%20Storage]\nsdmc_directory=/sd\nuse_custom_storage=true").sdmc ==
          "/sd/");
    CHECK(IniValue(R"("a\"b\\c")") == "a\"b\\c");
    CHECK(IniValue(R"(\xd83d\xde00)") == "\xF0\x9F\x98\x80");
    CHECK(IniValue("@@x") == "@x");
    CHECK(ParseAzaharConfig("").game_dirs.empty());
}

#ifndef _WIN32
TEST_CASE("Azahar VR's folders move with the XDG folders", "[launcher]") {
    const TestFolder f;
    std::map<std::string, std::string> before;
    for (const char* name : {"XDG_DATA_HOME", "XDG_CONFIG_HOME"}) {
        const char* was = std::getenv(name);
        before[name] = was ? was : "";
        setenv(name, (f.dir + name).c_str(), 1);
    }
    std::vector<std::string> paths;
    for (const GamePlaces::Emulator& e : DefaultPlaces().azahar) {
        paths.insert(paths.end(), {e.config, e.sdmc});
    }
    for (const Copy::AzaharVr& a : Copy::DefaultAzaharVr()) {
        paths.insert(paths.end(), {a.data, a.config, a.sdmc});
    }
    for (const auto& [name, was] : before) {
        was.empty() ? unsetenv(name.c_str()) : setenv(name.c_str(), was.c_str(), 1);
    }
    CHECK(paths.size() == 10);
    for (const std::string& path : paths) {
        INFO(path);
        CHECK(path.starts_with(f.dir));
    }
}
#else
TEST_CASE("Azahar VR's folders are in AppData", "[launcher]") {
    const std::string data = Platform::DataFolder() + "/AzaharVR/";
    REQUIRE(Platform::IsAbsolute(data));
    std::vector<std::string> paths;
    for (const GamePlaces::Emulator& e : DefaultPlaces().azahar) {
        paths.push_back(e.config);
    }
    for (const Copy::AzaharVr& a : Copy::DefaultAzaharVr()) {
        paths.insert(paths.end(), {a.data, a.config});
    }
    CHECK(paths.size() == 3);
    for (const std::string& path : paths) {
        INFO(path);
        CHECK(path.starts_with(data));
    }
}
#endif

TEST_CASE("A portable Azahar VR is known by what lies beside it", "[launcher]") {
    const TestFolder f;
    const std::string vr = f.dir + "Unzipped here \u00e9/";
    const std::string plain = f.dir + "plain/";
    const std::string empty = f.dir + "never started/";
    Write(vr + "azahar.exe", "x");
    Write(vr + "openxr_loader.dll", "x");
    Write(vr + "user/config/qt-config.ini", "");
    Write(plain + "azahar.exe", "x");
    Write(plain + "user/config/qt-config.ini", "");
    Write(empty + "azahar.exe", "x");
    Write(empty + "openxr_loader.dll", "x");

    CHECK(Platform::PortableUserFolders({vr + "azahar.exe", plain + "azahar.exe",
                                         empty + "azahar.exe", vr + "Azahar.EXE", vr + "azahar.exe",
                                         vr + "other.exe", f.dir + "gone/azahar.exe"}) ==
          std::vector<std::string>{vr + "user/"});
#ifdef _WIN32
    // A shortcut, as Azahar VR's Create Shortcut makes one
    const std::string links = f.dir + "links/";
    fs::create_directories(links + "sub");
    REQUIRE(MakeShortcut(links + "sub/Game.lnk", vr + "azahar.exe"));
    CHECK(Platform::PortableUserFolders(Platform::ShortcutTargets(links)) ==
          std::vector<std::string>{vr + "user/"});
    fs::create_directories(links + "sub/deeper/still");
    REQUIRE(MakeShortcut(links + "sub/deeper/still/Far.lnk", vr + "azahar.exe"));
    CHECK(Platform::ShortcutTargets(links).size() == 1);
#endif
}

TEST_CASE("Windows start: the settings and the way of last time", "[launcher]") {
    const TestFolder f;
    const std::string user = f.dir + "data/user/";
    const std::string data = f.dir + "data";
    UprisingVr::WriteFirstSettings(user);
    const std::string ini = user + "config/qt-config.ini";
    const auto read = [&] {
        std::ifstream in(ini, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), {}};
    };
    CHECK(read().find("\ncustom_textures=true\n") != std::string::npos);
    Write(ini, "[Utility]\nmine=1\n");
    UprisingVr::WriteFirstSettings(user);
    CHECK(read() == "[Utility]\nmine=1\n");

    CHECK(UprisingVr::LastMode(data) == "vr");
    Write(data + "/mode", "flat\n");
    CHECK(UprisingVr::LastMode(data) == "flat");
    Write(data + "/flat-running", "12\n");
    CHECK(UprisingVr::LastMode(data) == "vr");
    CHECK_FALSE(fs::exists(data + "/flat-running"));
    CHECK(UprisingVr::LastMode(data) == "flat"); // once
}

TEST_CASE("Keys: Windows' scan codes are the kernel's", "[launcher]") {
    CHECK(Platform::KeyFromX11(9) == 1);           // Esc
    CHECK(Platform::KeyFromWindows(0x01) == 1);    // Esc
    CHECK(Platform::KeyFromWindows(0x11) == 17);   // W
    CHECK(Platform::KeyFromWindows(0x39) == 57);   // Space
    CHECK(Platform::KeyFromWindows(0x57) == 87);   // F11
    CHECK(Platform::KeyFromWindows(0x148) == 103); // Up
    CHECK(Platform::KeyFromWindows(0x150) == 108); // Down
    CHECK(Platform::KeyFromWindows(0x14B) == 105); // Left
    CHECK(Platform::KeyFromWindows(0x14D) == 106); // Right
    CHECK(Platform::KeyFromWindows(0x138) == 100); // right Alt
    CHECK(Platform::KeyFromWindows(0) == 0);
    CHECK(Platform::KeyFromWindows(0x1FF) == 0);
}

TEST_CASE("Game finder: the order", "[launcher]") {
    const TestFolder f;
    const auto eur = Cxi(kEur, Code(Kiu::kBuildEur));
    GamePlaces places = Places(f);

    // nothing anywhere
    FoundGame found = FindGame("", places);
    CHECK(found.path.empty());
    CHECK(found.message == kNoGameMessage);

    // from the last place to the first: each new one goes before those already there
    const std::string azahar_app = Install(f.dir + "azahar/sdmc/", kEur, eur);
    found = FindGame("", places);
    CHECK(found.path == azahar_app);
    CHECK(found.source == GameSource::AzaharInstalled);

    const std::string rom = f.dir + "roms/sub/Kid Icarus.cci";
    Write(rom, Cci(eur));
    Write(f.dir + "roms/Another.cci", Cci(Cxi(kOther, {})));
    const auto config = [&](bool deep) {
        Write(f.dir + "azahar/config/qt-config.ini",
              fmt::format("[UI]\nPaths\\gamedirs\\1\\path=INSTALLED\nPaths\\gamedirs\\2\\path={}\n"
                          "Paths\\gamedirs\\2\\deep_scan={}\nPaths\\gamedirs\\size=2\n",
                          f.dir + "roms", deep));
    };
    config(false); // not in the subfolders
    CHECK(FindGame("", places).path == azahar_app);
    config(true);
    std::error_code linked;
    Common::FS::CreateFolderLink(f.dir + "roms", f.dir + "roms/sub/around", linked); // no way out
    REQUIRE_FALSE(linked);
    const auto before = Listing(f.dir + "azahar");
    found = FindGame("", places);
    CHECK(found.path == rom);
    CHECK(found.source == GameSource::AzaharFolder);
    CHECK(Listing(f.dir + "azahar") == before); // only read

    const std::string own_app = Install(places.own.sdmc, kUsa, Cxi(kUsa, Code(Kiu::kBuildUsaRev1)));
    found = FindGame("", places);
    CHECK(found.path == own_app);
    CHECK(found.source == GameSource::Installed);

    const std::string last = f.dir + "last time.cxi";
    Write(last, eur);
    REQUIRE(WriteSavedPath(places.saved, last));
    CHECK(ReadSavedPath(places.saved) == last);
    found = FindGame("", places);
    CHECK(found.path == last);
    CHECK(found.source == GameSource::Saved);

    const std::string asked = f.dir + "asked.3ds";
    Write(asked, Cci(eur));
    found = FindGame(asked, places);
    CHECK(found.path == asked);
    CHECK(found.source == GameSource::CommandLine);

    // the last one is gone: the next place, no message
    fs::remove(last);
    CHECK(FindGame("", places).path == own_app);
}

TEST_CASE("Game finder: what it says when there's no game", "[launcher]") {
    const TestFolder f;
    const GamePlaces places = Places(f);
    const auto eur = Cxi(kEur, Code(Kiu::kBuildEur));

    // a path that was asked for is the only one tried
    Install(places.own.sdmc, kEur, eur);
    CHECK(FindGame(f.dir + "nothing.3ds", places).message == MessageFor(GameCheck::Missing));
    Write(f.dir + "other.3ds", Cci(Cxi(kOther, {})));
    CHECK(FindGame(f.dir + "other.3ds", places).message == MessageFor(GameCheck::OtherGame));
    CHECK(FindGame(f.dir + "other.3ds", places).path.empty());
    fs::remove_all(places.own.sdmc);

    // the last game is gone, and there's no other
    REQUIRE(WriteSavedPath(places.saved, f.dir + "gone.3ds"));
    CHECK(FindGame("", places).message == MessageFor(GameCheck::Missing));

    // a Kid Icarus that can't be played says why; other games in the folder don't
    Write(f.dir + "azahar/config/qt-config.ini",
          fmt::format("[UI]\nPaths\\gamedirs\\1\\path={}roms\n", f.dir));
    Write(f.dir + "roms/a other.3ds", Cci(Cxi(kOther, {})));
    CHECK(FindGame("", places).message == MessageFor(GameCheck::Missing));
    Write(f.dir + "roms/b locked.3ds", Cci(Cxi(kEur, {}, true)));
    CHECK(FindGame("", places).message == MessageFor(GameCheck::Encrypted));
    Write(f.dir + "roms/c good.3ds", Cci(eur));
    CHECK(FindGame("", places).path == f.dir + "roms/c good.3ds");
}

TEST_CASE("Game finder: the real games", "[launcher][games]") {
    const TestFolder f;
    const char* eur = std::getenv("UPRISING_TEST_EUR");
    const char* usa = std::getenv("UPRISING_TEST_USA");
    if (!eur && !usa) {
        SKIP("UPRISING_TEST_EUR and UPRISING_TEST_USA aren't set");
    }
    if (eur) {
        const CheckedGame game = CheckGame(eur);
        CHECK(game.Usable());
        CHECK(game.title == kEur);
        CHECK(std::string(game.build) == "European game");
    }
    if (usa) {
        const CheckedGame game = CheckGame(usa);
        CHECK(game.Usable());
        CHECK(game.title == kUsa);
        CHECK(std::string(game.build) == "USA Rev 1");
    }
}

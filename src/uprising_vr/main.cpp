// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Uprising VR: Kid Icarus: Uprising in VR, from Azahar VR's libraries (as citra_meta/main.cpp, with
// a folder and names of its own).
//   uprising-vr [--flat] [GAME]    without GAME: launcher/game_finder.h's places
//   uprising-vr --settings ...     Settings has a link to Azahar's settings window
//   uprising-vr --version
//   uprising-vr --second-start    the launch script, before it changes anything: status 3 when a
//   copy
//       is open, which is then in front or the player has been told; 0 when none is
//   uprising-vr --start-page --vr|--flat [GAME]    the first start's page, or the one that says
//       what is wrong with GAME, started by the app itself
//   uprising-vr --shader-page --vr|--flat GAME    builds the game's shaders before it's played, or
//       asks whether to, started by the app itself
//   uprising-vr --frame-...    the helper modes (citra_qt/frame_tools.h); the app starts itself so
// Saves, settings and the log are in $XDG_DATA_HOME/UprisingVR/user, on Windows in
// %APPDATA%\UprisingVR\user, or in a folder `user` beside the program, on a standalone headset in
// UprisingVR on its shared storage.

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "citra_qt/citra_qt.h"
#include "citra_qt/frame_tools.h"
#include "common/cpu_affinity.h"
#include "common/detached_tasks.h"
#include "common/file_util.h"
#include "common/frame_test_switches.h"
#include "common/logging/backend.h"
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "common/scope_exit.h"
#include "core/frame_input_profile.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/kiu_first_person.h"
#include "uprising_vr/cheats/app.h"
#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/display/app.h"
#include "uprising_vr/identity.h"
#include "uprising_vr/instance_lock.h"
#include "uprising_vr/launcher/game_finder.h"
#include "uprising_vr/launcher/own_start.h"
#include "uprising_vr/launcher/page_process.h"
#include "uprising_vr/launcher/problem_page.h"
#include "uprising_vr/launcher/raise.h"
#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/launcher/start_page.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/ways/app.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/play/app.h"
#include "uprising_vr/refresh/app.h"
#include "uprising_vr/rooms/router.h"
#include "uprising_vr/shaders/prepare.h"
#include "uprising_vr/standalone.h"
#include "uprising_vr/window/general.h"
#include "uprising_vr/window/host.h"
#ifdef __ANDROID__
#include "uprising_vr/android/app.h"
#endif

#include "video_core/renderer_vulkan/vk_prepare.h"
#include "video_core/shader/generator/used_program.h"

#if CITRA_HAS_SSE42
#include "common/x64/cpu_detect.h"
#endif

#ifndef _WIN32
#include <sys/file.h>
#include <unistd.h>
#else
#include <stdlib.h>
#include "common/string_util.h"

extern "C" {
// As citra_meta: a laptop with two graphics chips takes the fast one.
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {

enum ExitCode { kOk = 0, kCantRun = 1, kUsage = 2, kAlreadyRuns = 3, kNoGame = 4 };

/// Everything the app writes goes under one folder of its own (see the top of this file). Has to
/// come before anything asks for a folder: the ones under it are filled in only once.
bool UseOwnUserFolder() {
    namespace Platform = UprisingVr::Platform;
    std::string dir = Platform::DataFolder() + "/" + UprisingVr::kDataFolder + "/user/";
    if (UprisingVr::Standalone::g_on) { // the activity's folder
        dir = Platform::HomeFolder() + "/";
    }
    // As Azahar VR on Windows: a `user` folder beside the program is used instead.
    const std::string program = Platform::ProgramFolder();
    if (!program.empty() && FileUtil::IsDirectory(program + "/user")) {
        dir = program + "/user/";
    }
    std::error_code ec; // first: CreateFullPath walks a share's path (a redirected AppData) wrong
    std::filesystem::create_directories(dir, ec);
    FileUtil::SetUserPath(dir);
    // When the folder can't be made, SetUserPath falls back to Azahar VR's.
    return FileUtil::GetUserPath(FileUtil::UserPath::UserDir) == dir && FileUtil::IsDirectory(dir);
}

std::string UserFolder() {
    return FileUtil::GetUserPath(FileUtil::UserPath::UserDir);
}

UprisingVr::StartFlow::Setup FlowSetup(const std::string& asked = {}) {
    return {.user = UserFolder(),
            .places = UprisingVr::DefaultPlaces(),
            .azahar = UprisingVr::Copy::DefaultAzaharVr(),
            .asked = asked,
            .no_file_access = UprisingVr::Standalone::NoFileAccess()};
}

#ifdef _WIN32
/// What the Linux launcher script does: the first start's settings, the way used last, and the two
/// names by which the app then keeps that up to date.
void StartAsTheScriptDoes(std::string& mode, bool mode_given) {
    const std::string user = UserFolder();
    const std::string data = user.substr(0, user.size() - std::string_view{"/user/"}.size());
    UprisingVr::WriteFirstSettings(user);
    const std::string last = UprisingVr::LastMode(data);
    if (!mode_given) {
        mode = "--" + last;
    }
    _wputenv_s(L"AZAHARFRAME_MODE", Common::UTF8ToUTF16W(mode.substr(2)).c_str());
    _wputenv_s(L"AZAHARFRAME_HOME", Common::UTF8ToUTF16W(data).c_str());
}
#endif

/// The launch script keeps a lock of its own from its first look until the app has its lock, so
/// that two starts at once can't both find nothing open. The open descriptor is named in
/// UPRISINGVR_START_GATE and unlocked here.
void OpenStartGate() {
#ifndef _WIN32
    if (const char* gate = std::getenv("UPRISINGVR_START_GATE")) {
        const int fd = std::atoi(gate);
        if (fd > 2) {
            flock(fd, LOCK_UN);
            close(fd);
        }
        unsetenv("UPRISINGVR_START_GATE");
    }
#endif
}

/// Another copy is open: the script's gate opens, and the player hears of it when the open one
/// couldn't come forward.
int AlreadyOpen(UprisingVr::SecondStart found, int& argc, char** argv) {
    OpenStartGate();
    std::cerr << "Uprising VR is already open." << std::endl;
    if (found == UprisingVr::SecondStart::Behind) {
        UprisingVr::ShowProblem(argc, argv, "Uprising VR Is Already Open",
                                "Switch to its window, or close it and start again.");
    }
    return kAlreadyRuns;
}

/// The page of the first start, or of a game that can't be played, in this process. The app doesn't
/// go on to the game from here: that needs the copied settings, which are read once, when the
/// window is made.
int StartPage(char* program, char* mode, const std::string& asked) {
    UprisingVr::StartFlow flow{FlowSetup(asked)};
    if (flow.Needed()) {
        char* args[]{program, mode, nullptr};
        UprisingVr::ShowStartPage(flow);
        LaunchQtFrontend(2, args);
    }
    return flow.TakeBack()   ? UprisingVr::kPageTakeBack
           : flow.Finished() ? kOk
                             : UprisingVr::kPageQuit;
}

/// The page that builds the game's shaders, in this process.
int ShaderPage(char* program, char* mode, const std::string& game) {
    const UprisingVr::CheckedGame checked = UprisingVr::CheckGame(game);
    if (!checked.Usable()) {
        return kOk;
    }
    UprisingVr::Shaders::Preparing shaders{game, checked.title, UserFolder(),
                                           std::string_view{mode} == "--vr"};
    UprisingVr::StartFlow flow{shaders};
    char* args[]{program, mode, nullptr};
    UprisingVr::ShowStartPage(flow);
    LaunchQtFrontend(2, args);
    const int code = flow.Finished() ? kOk : UprisingVr::kPageQuit;
    if (FrameXr::LoopLeftBehind()) { // its thread would crash in what goes away below
        flow.WindowCloses();
        Common::Log::Stop();
#ifdef __ANDROID__
        UprisingVr::Android::LeavePage(code);
#else
        std::_Exit(code);
#endif
    }
    return code;
}

/// A copy from Azahar VR goes in place, before anything has read a setting or the save. When it
/// can't, a page asks whether to try again or take back what was copied: no game runs on half of
/// each. False: the app has to end (the page was closed, or couldn't be shown).
bool FinishCopy(int& argc, char** argv, const std::string& mode) {
    namespace Copy = UprisingVr::Copy;
    Copy::Finished finished = Copy::Finish(UserFolder());
    while (finished == Copy::Finished::Failed) {
        std::cerr << "Error: the copy from Azahar VR isn't all in place" << std::endl;
        const int page = UprisingVr::RunPageProcess(argv[0], mode, UserFolder());
        if (page != kOk && page != UprisingVr::kPageTakeBack) {
            if (page != UprisingVr::kPageQuit) { // it crashed
                UprisingVr::ShowProblem(argc, argv, "The Copy Isn't Finished",
                                        "Some of Azahar VR's files couldn't be put in place. See "
                                        "that the drive has room, then start again.");
            }
            return false;
        }
        finished = page == kOk ? Copy::Finish(UserFolder()) : Copy::Undo(UserFolder());
    }
    if (finished == Copy::Finished::Copied) {
        std::cout << "the copy from Azahar VR is in place" << std::endl;
        if constexpr (!Common::FrameProduct::kPc && !Common::FrameProduct::kQuest) {
            // The launcher picked the controls' profile for this mode before they were copied.
            FrameInputProfile::RunCli(
                {FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "qt-config.ini",
                 mode.substr(2)});
        }
    }
    return true;
}

/// The message on the terminal and in the log, which the shared code hasn't started yet. A player
/// hears of it from the page (launcher/start_page.h); this is what's left when the page didn't run
/// through, and on Windows, without a terminal, it's a message box then.
int NoGame(const UprisingVr::FoundGame& found) {
    std::cerr << found.message << std::endl;
    Common::Log::Initialize();
    Common::Log::Start();
    if (found.path.empty() && found.game.check != UprisingVr::GameCheck::Missing) {
        LOG_ERROR(Frontend, "no game to start: {} ({}, title {:016X})", found.message,
                  UprisingVr::SourceName(found.source), found.game.title);
    } else {
        LOG_ERROR(Frontend, "no game to start: {}", found.message);
    }
    Common::Log::Stop();
    UprisingVr::Platform::ShowError(found.message);
    return kNoGame;
}

} // namespace

#ifdef __ANDROID__
int UprisingVr::RunApp(int argc, char* argv[]) {
#else
int main(int argc, char* argv[]) {
    // For tests on a computer: a standalone headset's folders, pages and menu.
    if (const char* on = std::getenv("UPRISINGVR_STANDALONE"); on && std::string_view{on} == "1") {
        UprisingVr::Standalone::g_on = true;
    }
#endif
    // The installer's dry run asks the helper modes below what they would do: not even a folder.
    const bool dry_run = argc > 1 && std::string_view{argv[argc - 1]} == "--dry-run";
    if (!dry_run && !UseOwnUserFolder()) {
        std::cerr << "Error: can't make the folder " << UprisingVr::kDataFolder
                  << "/user for saves and settings" << std::endl;
        // Not for the helper modes: the app starts those itself and nobody reads their window.
        if (!(argc > 1 && std::string_view{argv[1]}.starts_with("--frame-"))) {
            UprisingVr::ShowProblem(argc, argv, "The Save Folder Can't Be Made",
                                    UprisingVr::Platform::DataFolder() + "/" +
                                        UprisingVr::kDataFolder +
                                        "/user is for saves and settings. See that the drive has "
                                        "room and the folder may be written to.");
        }
        return kCantRun;
    }
    auto identity = UprisingVr::Identity();
    // No window on a standalone headset: nothing leads to Flat there (citra_qt.cpp).
    identity.plays_in_window = !UprisingVr::Standalone::g_on;
    Common::FrameApp::Set(identity);               // before the switches: they have its folder
    Common::FrameTestSwitches::Load();             // before any thread reads a switch
    Common::CpuAffinity::WidenAtStart();           // before any thread is made
    Common::DetachedTasks detached_tasks;
    SCOPE_EXIT({ detached_tasks.WaitForAllTasks(); });

#if CITRA_HAS_SSE42
    if (!Common::GetCPUCaps().sse4_2) {
        std::cerr << "Error: this program needs a CPU with SSE4.2" << std::endl;
        UprisingVr::Platform::ShowError("Error: this program needs a CPU with SSE4.2");
        return kCantRun;
    }
#endif

    if (const auto code = FrameTools::Run(argc, argv)) {
        return *code;
    }
    if (dry_run) {
        return kOk;
    }

    // The game's shaders have the same names whatever was played before, as in the app's lists.
    Pica::Shader::Generator::g_names_by_use = true;
    // For comparing: 0 as the driver would have it, 1 with any driver that can.
    const auto apart = Common::FrameTestSwitches::Value("UPRISINGVR_SHADERS_APART");
    Vulkan::g_shaders_apart = apart == "0"   ? Vulkan::ShadersApart::Never
                              : apart == "1" ? Vulkan::ShadersApart::WhereItCan
                                             : Vulkan::ShadersApart::OnTurnip;

    if (argc == 4 && std::string_view{argv[1]} == UprisingVr::kShaderPage) {
#ifndef __ANDROID__
        UprisingVr::ServeRaise(UserFolder());
#endif
        return ShaderPage(argv[0], argv[2], argv[3]);
    }
    if ((argc == 3 || argc == 4) && std::string_view{argv[1]} == UprisingVr::kStartPage) {
#ifndef __ANDROID__
        UprisingVr::ServeRaise(UserFolder()); // this process has the window for now
#endif
        return StartPage(argv[0], argv[2],
                         argc == 4 ? argv[3] : ""); // the copy that started it holds the lock
    }

    std::vector<char*> args(argv, argv + argc);
    std::string mode = "--vr";
    bool mode_given = false; // a restart by the app itself passes --vr
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--vr" || arg == "--flat") {
            mode_given = true;
            mode = arg;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << UprisingVr::Identity().name << " " << Common::g_build_fullname
                      << std::endl;
            return kOk;
        }
        if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: uprising-vr [--flat] [GAME]" << std::endl;
            return kOk;
        }
    }

#ifdef __ANDROID__
    // Android starts an app once: a second start comes to the activity that runs.
    UprisingVr::WriteFirstSettings(UserFolder());
#else
    // Not for the helper modes above: the running app starts those itself.
    UprisingVr::InstanceLock lock;
    const UprisingVr::SecondStart start = UprisingVr::TakeOrRaise(lock, UserFolder(), argc, argv);
    if (start == UprisingVr::SecondStart::Front || start == UprisingVr::SecondStart::Behind) {
        return AlreadyOpen(start, argc, argv);
    }
    if (argc == 2 && std::string_view{argv[1]} == "--second-start") {
        return kOk; // the lock is let go again, the script goes on to the real start
    }
    if (start == UprisingVr::SecondStart::NoLock) {
        std::cerr << "Warning: can't tell whether another copy is open" << std::endl;
    }
    OpenStartGate();
    UprisingVr::ServeRaise(UserFolder()); // answers once a window's event loop runs
#endif

#ifdef _WIN32
    StartAsTheScriptDoes(mode, mode_given);
#endif
    if (!FinishCopy(argc, argv, mode)) {
        return kCantRun;
    }

    // The game is the last argument, as LaunchQtFrontend reads it.
    const std::string asked = argc > 1 && argv[argc - 1][0] != '-' ? argv[argc - 1] : "";
    if (asked.empty() && UprisingVr::StartFlow{FlowSetup()}.Needed()) {
        if (UprisingVr::RunPageProcess(argv[0], mode, UserFolder()) == UprisingVr::kPageQuit) {
            return kOk;
        }
        // After a crash too: the game starts, the page comes again.
        if (!FinishCopy(argc, argv, mode)) {
            return kCantRun;
        }
    }
    const UprisingVr::GamePlaces places = UprisingVr::DefaultPlaces();
    UprisingVr::FoundGame found = UprisingVr::FindGame(asked, places);
    if (found.path.empty()) {
        if (asked.empty()) {
            return NoGame(found); // the page above has said it already
        }
        std::cerr << found.message << std::endl;
        const int page = UprisingVr::RunPageProcess(argv[0], mode, UserFolder(), asked);
        if (page == UprisingVr::kPageQuit) {
            return kNoGame;
        }
        // The one the player chose is the saved one. After a crash: as if nothing was chosen.
        found = page == kOk ? UprisingVr::FindGame("", places) : std::move(found);
        if (found.path.empty()) {
            return NoGame(found);
        }
    }
    std::cout << "game: " << found.path << " (" << found.game.build << ", "
              << UprisingVr::SourceName(found.source) << ")" << std::endl;
    if (found.source != UprisingVr::GameSource::Saved &&
        !UprisingVr::WriteSavedPath(places.saved, found.path)) {
        std::cerr << "Warning: can't save where the game is" << std::endl;
    }

    const auto shaders = [&] {
        return UprisingVr::Shaders::StateNow(found.game.title, UserFolder(), mode == "--vr");
    };
    auto state = shaders();
    if (state == UprisingVr::Shaders::State::Needed) {
        if (UprisingVr::RunPageProcess(argv[0], mode, UserFolder(), found.path,
                                       UprisingVr::kShaderPage) == UprisingVr::kPageQuit) {
            return kOk; // after a crash the game starts
        }
        state = shaders();
    }
    Vulkan::g_built_at_start = UprisingVr::Shaders::BuiltAtStart(state);

    if (argc > 1 && argv[argc - 1][0] != '-') {
        args.pop_back();
    }
    const bool settings_window =
        std::erase_if(args, [](const char* arg) { return arg == std::string_view{"--settings"}; });
    if (!mode_given) {
        args.insert(args.begin() + 1, mode.data());
    }
    args.push_back(found.path.data());
    int count = static_cast<int>(args.size());
    args.push_back(nullptr);
    // Not for the helper modes either: the crash window keeps Material's look.
    UprisingVr::Look::Register();
    UprisingVr::Menu::ShowKeys();
    UprisingVr::Menu::SetAimCalls({.get = &UprisingVr::Aim::Get,
                                   .set = &UprisingVr::Aim::Set,
                                   .calibrate = &UprisingVr::Aim::CalibrateGyro,
                                   .calibrating = &UprisingVr::Aim::CalibratingGyro,
                                   .mod_in_memory = &FrameXr::Kiu::FirstPerson::CStickModLoaded});
    UprisingVr::Window::ServeRows(settings_window);
    UprisingVr::Menu::Register();
    UprisingVr::Display::Install();
    UprisingVr::Ways::Install();
    UprisingVr::Aim::Install();
    UprisingVr::Play::Install();
    UprisingVr::Cheats::Install();
    UprisingVr::Refresh::Install();
    UprisingVr::Window::Install();
    const int code = LaunchQtFrontend(count, args.data());
    UprisingVr::Rooms::CloseRoomPort(3000);
    UprisingVr::Window::Uninstall();
    UprisingVr::Refresh::Uninstall();
    UprisingVr::Cheats::Uninstall();
    UprisingVr::Play::Uninstall();
    UprisingVr::Aim::Uninstall();
    UprisingVr::Ways::Uninstall();
    return code;
}

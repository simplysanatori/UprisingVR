// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The app's names, that it neither updates nor sends anything, and its lock.

#include <chrono>
#include <csignal>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "common/frame_test_switches.h"
#include "core/frame_crash_report.h"
#include "core/frame_crash_send.h"
#include "core/savestate.h"
#include "uprising_vr/identity.h"
#include "uprising_vr/instance_lock.h"
#include "uprising_vr/platform.h"

using UprisingVr::InstanceLock;
using namespace std::chrono_literals;

TEST_CASE("Uprising VR: its own identity", "[uprising]") {
    const auto i = UprisingVr::Identity();
    for (const char* text : {i.name, i.long_name, i.short_name, i.id, i.process, i.desktop_comment,
                             i.qt_organization, i.qt_domain, i.qt_application, i.switch_folder,
                             i.data_folder, i.reports_folder, i.project_url, i.update_repo}) {
        INFO(text);
        CHECK(std::string(text).find("zahar") == std::string::npos);
    }
    CHECK(std::string(i.process).size() <= 15); // all of a name /proc/PID/comm keeps
    CHECK(std::string(i.update_repo) == "simplysanatori/UprisingVR");
    CHECK_FALSE(i.self_update);
    CHECK_FALSE(i.send_reports);
    CHECK(i.close_with_game);
    CHECK(i.plays_in_window);
    CHECK(i.one_game);
    CHECK(i.mends_font);
    CHECK_FALSE(Common::FrameApp::Identity{}.mends_font);

    Common::FrameApp::Set(i);
    CHECK_FALSE(Core::CrashReport::CanSend());
    CHECK(Core::CrashReport::ReleaseName().starts_with("uprising-vr@"));
    // Windows builds have no sentry-native, so there it says that first.
    for (const std::string& error :
         {Core::CrashReport::Send({}, "http://key@127.0.0.1:9/1", "/nonexistent").error,
          Core::CrashReport::SendFeedback({}, "http://key@127.0.0.1:9/1", "/nonexistent").error}) {
        CHECK((error == "Sending Is Off" || error == "Sending Isn't Built In"));
    }
    CHECK(std::filesystem::path(Common::FrameTestSwitches::Path())
              .generic_string()
              .ends_with("/UprisingVR/test-switches.txt"));
    Common::FrameApp::Set({});
}

TEST_CASE("Uprising VR: the texts of save states name this app", "[uprising]") {
    Common::FrameApp::Set(UprisingVr::Identity());
    CHECK(Core::SaveStatesAboutBody().find("the version of Uprising VR that made them") !=
          std::string::npos);
    CHECK(Core::SaveStateMismatchBody("1.2.0").starts_with("It was made with Uprising VR 1.2.0."));
    CHECK(Core::SaveStateMismatchBody("").starts_with(
        "It was made with another version of Uprising VR."));
    for (const std::string& text :
         {Core::SaveStateMismatchTitle("1.2.0", "1.3.0"), Core::SaveStateFromText("1.2.0"),
          Core::SaveStateFromText(""), Core::SaveFailedBody(Core::SaveFailure::NoSpace)}) {
        INFO(text);
        CHECK(text.find("zahar") == std::string::npos);
    }
    Common::FrameApp::Set({});
}

TEST_CASE("Uprising VR: one copy per user folder", "[uprising]") {
    const std::string dir = (std::filesystem::temp_directory_path() /
                             ("uprising-lock-" + std::to_string(UprisingVr::Platform::ProcessId())))
                                .generic_string();
    std::filesystem::create_directories(dir);
    const std::string path = dir + "/lock";
    {
        InstanceLock first;
        REQUIRE(first.Take(path, 0ms) == InstanceLock::Result::Taken);
        InstanceLock second;
        CHECK(second.Take(path, 0ms) == InstanceLock::Result::Busy);
        CHECK(second.Take(path, 120ms) == InstanceLock::Result::Busy);
        InstanceLock other_folder;
        CHECK(other_folder.Take(dir + "/other", 0ms) == InstanceLock::Result::Taken);
        CHECK(InstanceLock{}.Take(dir + "/no/such/folder", 0ms) == InstanceLock::Result::None);
    }
    {
        // a copy that starts itself again: the old one lets go a moment later
        auto old = std::make_unique<InstanceLock>();
        REQUIRE(old->Take(path, 0ms) ==
                InstanceLock::Result::Taken); // the file stayed, not the lock
        std::thread leaves([&] {
            std::this_thread::sleep_for(200ms);
            old.reset();
        });
        InstanceLock next;
        CHECK(next.Take(path, 5s) == InstanceLock::Result::Taken);
        leaves.join();
    }
#ifndef _WIN32
    {
        // killed, with nothing cleaned up: the lock is gone with it
        int ready[2];
        REQUIRE(pipe(ready) == 0);
        const pid_t pid = fork();
        if (pid == 0) {
            InstanceLock held;
            const char ok = held.Take(path, 0ms) == InstanceLock::Result::Taken ? 'y' : 'n';
            (void)!write(ready[1], &ok, 1);
            pause();
            _exit(0);
        }
        char ok = 0;
        REQUIRE(read(ready[0], &ok, 1) == 1);
        CHECK(ok == 'y');
        InstanceLock mine;
        CHECK(mine.Take(path, 0ms) == InstanceLock::Result::Busy);
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        CHECK(mine.Take(path, 0ms) == InstanceLock::Result::Taken);
        close(ready[0]);
        close(ready[1]);
    }
#endif
    std::filesystem::remove_all(dir);
}

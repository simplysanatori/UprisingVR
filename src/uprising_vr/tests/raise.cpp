// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A second start and the open app (launcher/raise.h).

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

#include <QCoreApplication>
#include <catch2/catch_test_macros.hpp>

#include "uprising_vr/instance_lock.h"
#include "uprising_vr/launcher/raise.h"
#include "uprising_vr/platform.h"

namespace {

using UprisingVr::InstanceLock;
using UprisingVr::SecondStart;
using namespace std::chrono_literals;

/// A second start while this thread runs the first one's event loop. `release`: the first one
/// ends after that long.
SecondStart Start(const std::string& user, std::chrono::milliseconds wait,
                  std::unique_ptr<InstanceLock>* first = nullptr,
                  std::chrono::milliseconds release = 0ms) {
    std::atomic_bool done{false};
    SecondStart result{};
    std::thread second{[&] {
        int argc = 0;
        InstanceLock lock;
        result = UprisingVr::TakeOrRaise(lock, user, argc, nullptr, wait);
        done = true;
    }};
    const auto begin = std::chrono::steady_clock::now();
    while (!done) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (first && *first && std::chrono::steady_clock::now() - begin >= release) {
            first->reset();
        }
    }
    second.join();
    return result;
}

std::chrono::milliseconds Since(std::chrono::steady_clock::time_point then) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                 then);
}

} // namespace

TEST_CASE("A second start brings the open window forward, or takes over", "[raise]") {
    int argc = 1;
    char name[] = "uprising_vr_tests";
    char* argv[]{name, nullptr};
    std::unique_ptr<QCoreApplication> app;
    if (QCoreApplication::instance() == nullptr) {
        app = std::make_unique<QCoreApplication>(argc, argv);
    }
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("uprising-raise-" + std::to_string(UprisingVr::Platform::ProcessId()));
    std::filesystem::create_directories(dir);
    const std::string user = dir.generic_string() + "/";
    const std::string lock_file = user + "uprising-vr.lock";

    CHECK(Start(user, 5s) == SecondStart::Ours); // nobody there

    auto first = std::make_unique<InstanceLock>();
    REQUIRE(first->Take(lock_file, 0ms) == InstanceLock::Result::Taken);
    int brought = 0;
    bool front = true, there = true;
    UprisingVr::ServeRaise(user, {.bring = [&](const std::string&) { ++brought; },
                                  .in_front = [&] { return front; },
                                  .there = [&] { return there; }});

    // Asked at once, without waiting for the lock first.
    auto begin = std::chrono::steady_clock::now();
    CHECK(Start(user, 5s) == SecondStart::Front);
    CHECK(brought == 1);
    CHECK(Since(begin) < 2s);
    front = false; // the desktop didn't let it: the second start has to say so
    CHECK(Start(user, 5s) == SecondStart::Behind);
    CHECK(brought == 2);

    // It says it has no window: closing. The lock is waited for and taken over.
    there = false;
    CHECK(Start(user, 5s, &first, 700ms) == SecondStart::Ours);
    CHECK(brought == 2);

    // Nobody answers (starting, or stuck): taken over when it ends, given up on after the wait.
    UprisingVr::StopServingRaise();
    first = std::make_unique<InstanceLock>();
    REQUIRE(first->Take(lock_file, 0ms) == InstanceLock::Result::Taken);
    begin = std::chrono::steady_clock::now();
    CHECK(Start(user, 1s) == SecondStart::Behind);
    CHECK(Since(begin) >= 1s);
    CHECK(Since(begin) < 3s);
    begin = std::chrono::steady_clock::now();
    CHECK(Start(user, 10s, &first, 500ms) == SecondStart::Ours);
    CHECK(Since(begin) < 3s);

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/prepare.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include <fmt/format.h>

#include "citra_qt/configuration/config.h"
#include "common/file_util.h"
#include "common/frame_product.h"
#include "common/frame_test_switches.h"
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "common/settings.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/shaders/game_files.h"
#include "uprising_vr/shaders/shader_list.h"
#include "video_core/renderer_vulkan/vk_prepare.h"

namespace UprisingVr::Shaders {

namespace {

Vulkan::ShaderList ListOf(const std::string& path, u64 title) {
    std::string why;
    auto list = ReadList(ListFor(title), why);
    if (!list) {
        LOG_ERROR(Frontend, "shaders: the list for {:016X}: {}", title, why);
        return {};
    }
    return ForGame(std::move(*list), GameFiles{path});
}

} // namespace

std::string KeyNow(u64 title, const std::string& user, bool vr) {
    const auto list = ListFor(title);
    if (list.empty()) {
        return {};
    }
    std::string settings, game;
    FileUtil::ReadFileToString(true, user + "config/qt-config.ini", settings);
    FileUtil::ReadFileToString(true, fmt::format("{}config/custom/{:016X}.ini", user, title), game);
    return KeyFor({reinterpret_cast<const char*>(list.data()), list.size()}, Vulkan::DriverNames(),
                  fmt::format("{} {} {}", Common::g_build_fullname, Common::g_shader_cache_version,
                              static_cast<int>(Vulkan::g_shaders_apart.load())),
                  settings, game, vr);
}

State StateNow(u64 title, const std::string& user, bool vr) {
    const Prepared prepared = ReadPrepared(user);
    if (prepared.wish == Prepared::Wish::No && (vr ? prepared.vr : prepared.flat).empty()) {
        return State::Off;
    }
    const std::string key = KeyNow(title, user, vr);
    return key.empty()                       ? State::Off
           : Done(user, prepared, key, vr)   ? (prepared.cache.empty() ? State::Off : State::Done)
           : Needed(user, prepared, key, vr) ? State::Needed
                                             : State::Off;
}

u32 BuiltAtStart(State state) {
    // Without the preparing what the player has seen is built, as it always was, but what a driver
    // keeps of a pipeline can be megabytes. 2000 are about the last three or four chapters.
    return state == State::Done ? 0 : 2000;
}

Preparing::Preparing(std::string game_, u64 title_, std::string user_, bool vr_)
    : game{std::move(game_)}, title{title_}, user{std::move(user_)}, vr{vr_},
      key{KeyNow(title, user, vr)},
      gently{!Common::FrameProduct::kPc ||
             Common::FrameTestSwitches::Value("UPRISINGVR_PREPARE_GENTLY") == "1"} {}

Preparing::~Preparing() {
    Stop(false);
    if (thread.joinable()) {
        thread.join();
    }
}

bool Preparing::Asks() const {
    return Shaders::Asks(ReadPrepared(user));
}

void Preparing::Answer(bool yes) {
    Want(user, yes);
}

void Preparing::Start() {
    if (thread.joinable()) {
        return;
    }
    // The game's own values, as its start reads them.
    {
        QtConfig own{fmt::format("{:016X}", title), QtConfig::ConfigType::PerGameConfig};
    }
    watch.emplace();
    thread = std::thread([this] {
        LowestPriority();
        Run();
        finished = true;
    });
}

void Preparing::Stop(bool skipped) {
    skip = skip || skipped;
    progress.stop = true;
}

void Preparing::Rest(double worked) {
    using namespace std::chrono;
    const auto wait = [this](double seconds) {
        const auto end = steady_clock::now() + duration<double>(seconds);
        while (!progress.stop && steady_clock::now() < end) {
            std::this_thread::sleep_for(milliseconds(20));
        }
    };
    while (!progress.stop && watch->Struggles()) {
        wait(Pace::kLook);
    }
    // A tenth of a second's work at a time: most shaders take a few milliseconds. (One thread then,
    // so all of this is only its own.)
    if (!gently || (since_rest += worked) < 0.1) {
        return;
    }
    worked = std::exchange(since_rest, 0.0);
    const auto now = steady_clock::now();
    std::optional<float> degrees;
    const auto look = [&] {
        const auto read = sensor.Sample();
        degrees = read.have_cpu ? std::optional{read.cpu_c} : std::nullopt;
    };
    for (look();; look()) {
        const double seconds = pace.Rest(worked, degrees);
        if (seconds <= 0.0 || progress.stop) {
            break;
        }
        wait(seconds);
        worked = 0.0;
    }
    if (now - said > seconds(30)) {
        said = now;
        LOG_INFO(Frontend, "shaders: {}%, processor {}{}", progress.Percent(),
                 degrees ? fmt::format("at {:.0f} C", *degrees) : "without a sensor",
                 pace.Hot() ? ", resting" : "");
    }
}

void Preparing::Run() {
    Prepared before = ReadPrepared(user);
    before.unfinished = true;
    WritePrepared(user, before); // for the start after a crash

    const auto start = std::chrono::steady_clock::now();
    bool done = false;
    std::string cache;
    if (Settings::values.graphics_api.GetValue() == Settings::GraphicsAPI::Vulkan) {
        Vulkan::ShaderList list = ListOf(game, title);
        // The list's are from one sample a pixel, which VR always has.
        const u8 samples =
            vr ? 1 : Settings::GetAntiAliasingSampleCount(Settings::values.antialiasing.GetValue());
        for (Vulkan::StaticPipelineInfo& info : list.pipelines) {
            info.attachments.sample_count = samples;
        }
        // A PC has the cores: half of its threads, at the lowest priority too.
        const Vulkan::PrepareHow how{
            .key = key,
            .workers = gently ? 1 : std::max(std::thread::hardware_concurrency(), 2u) / 2,
            .begin = LowestPriority,
            .rest = [this](double worked) { Rest(worked); }};
        done = Vulkan::PrepareShaders(title, list, how, progress, cache);
    }
    const bool stopped = progress.stop && !done;
    LOG_INFO(Frontend,
             "shaders: {} at {}% of {} things to build after {:.1f} s, at most {} MB of memory",
             done      ? "all built"
             : stopped ? "stopped"
                       : "couldn't be built",
             progress.Percent(), progress.pipelines.load(),
             std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
             Platform::PeakMemoryMb());

    Prepared after = ReadPrepared(user);
    after.unfinished = stopped && !skip;
    if (done || !stopped) { // when it can't be done, not again at each start either
        (vr ? after.vr : after.flat) = key;
        const bool there = done && cache.starts_with(user) && FileUtil::Exists(cache);
        after.cache = there ? cache.substr(user.size()) : "";
        after.cache_size = there ? FileUtil::GetSize(cache) : 0;
    }
    WritePrepared(user, after);
}

} // namespace UprisingVr::Shaders

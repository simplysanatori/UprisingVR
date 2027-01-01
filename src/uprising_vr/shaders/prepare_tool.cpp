// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// uprising_vr_prepare GAME USER [SECONDS] [WORKERS] [whole] [load|recent]: builds the game's
// shaders into the folder USER, as the app's page does but without a window, a headset or a rest,
// with whatever driver Vulkan finds. It stops after SECONDS (0: never) and can go on from there the
// next time. `whole`: every pipeline as one (Vulkan::g_shaders_apart off). `load`: instead, what
// the game's start does with all of it; the log says how many the driver had and how long it took.
// `recent`: with the 2000 that it takes when nothing is prepared (BuiltAtStart). Prints numbers
// only.

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <fmt/format.h>

#include "common/file_util.h"
#include "common/logging/backend.h"
#include "common/settings.h"
#include "uprising_vr/launcher/game_check.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/shaders/game_files.h"
#include "uprising_vr/shaders/gently.h"
#include "uprising_vr/shaders/shader_list.h"
#include "video_core/renderer_vulkan/vk_prepare.h"
#include "video_core/shader/generator/used_program.h"

int main(int argc, char** argv) {
    using Clock = std::chrono::steady_clock;
    using namespace UprisingVr;
    if (argc < 3) {
        std::cerr << "uprising_vr_prepare GAME USER [SECONDS] [WORKERS] [whole] [load|recent]\n";
        return 2;
    }
    const std::string user = std::filesystem::absolute(argv[2]).generic_string() + "/";
    std::filesystem::create_directories(user);
    FileUtil::SetUserPath(user);
    Common::Log::Initialize();
    Common::Log::Start();
    Pica::Shader::Generator::g_names_by_use = true;
    const auto asked = [&](std::string_view word) {
        return std::find(argv + std::min(argc, 5), argv + argc, word) != argv + argc;
    };
    Vulkan::g_shaders_apart =
        asked("whole") ? Vulkan::ShadersApart::Never : Vulkan::ShadersApart::OnTurnip;
    Settings::values.use_disk_shader_cache = true;

    const Shaders::GameFiles game{argv[1]};
    std::string why;
    auto file = Shaders::ReadList(Shaders::ListFor(game.Title()), why);
    if (!file) {
        std::cerr << "no list: " << why << "\n";
        return 1;
    }
    const Vulkan::ShaderList list = Shaders::ForGame(std::move(*file), game);

    if (asked("load") || asked("recent")) {
        Vulkan::g_built_at_start = asked("recent") ? 2000 : UINT32_MAX - 1;
        const auto start = Clock::now();
        const bool loaded = Vulkan::LoadPrepared(game.Title());
        std::cout << fmt::format(
            "{} in {:.2f} s, at most {} MB of memory\n", loaded ? "loaded" : "not loaded",
            std::chrono::duration<double>(Clock::now() - start).count(), Platform::PeakMemoryMb());
        Common::Log::Stop();
        return loaded ? 0 : 1;
    }

    Vulkan::PrepareProgress progress;
    std::mutex mutex;
    std::vector<double> times;
    const auto start = Clock::now();
    const double most = argc > 3 ? std::atof(argv[3]) : 0.0;
    const auto seconds = [&] {
        return std::chrono::duration<double>(Clock::now() - start).count();
    };
    const Vulkan::PrepareHow how{
        .key = "tool",
        .workers = argc > 4 ? static_cast<u32>(std::max(std::atoi(argv[4]), 1)) : 1,
        .begin = Shaders::LowestPriority,
        .rest = [&](double worked) {
            std::scoped_lock lock{mutex};
            times.push_back(worked);
            if (most > 0.0 && seconds() > most) {
                progress.stop = true;
            }
        }};
    std::string cache;
    const bool done = Vulkan::PrepareShaders(game.Title(), list, how, progress, cache);
    double sum = 0.0;
    for (const double one : times) {
        sum += one;
    }
    std::ranges::sort(times);
    std::cout << fmt::format(
        "{} at {}% of {} things to build after {:.1f} s: {} shaders and pipelines, {:.1f} s of "
        "work, "
        "longest {:.2f} s; the driver's cache {} KB, at most {} MB of memory\n",
        done ? "done" : "stopped", progress.Percent(), progress.pipelines.load(), seconds(),
        times.size(), sum, times.empty() ? 0.0 : times.back(),
        FileUtil::Exists(cache) ? FileUtil::GetSize(cache) / 1024 : 0, Platform::PeakMemoryMb());
    Common::Log::Stop();
    return done || progress.stop ? 0 : 1;
}

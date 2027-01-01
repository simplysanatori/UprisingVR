// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Builds the game's shaders before it's played: puts the vertex programs of the app's list
// (shader_list.h) together from the player's game and has Vulkan::PrepareShaders build the
// pipelines into the same store and driver cache the game starts from. A process of its own does it
// (launcher/page_process.h), with start_flow.h's page over the window.

#pragma once

#include <atomic>
#include <optional>
#include <string>
#include <thread>

#include "frame_xr/vis/thermal_stats.h"
#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/shaders/gently.h"
#include "uprising_vr/shaders/prepared.h"
#include "video_core/renderer_vulkan/vk_shader_list.h"

namespace UprisingVr::Shaders {

/// For this game, on this PC, now; "" when there's no list for it. Makes a Vulkan instance.
std::string KeyNow(u64 title, const std::string& user, bool vr);
enum class State {
    Done,   ///< the driver's cache has them all
    Needed, ///< to ask or to build
    Off,    ///< neither: not wanted, no list, or it can't be built
};
/// The game's start asks this. Quick when the player never wanted it.
State StateNow(u64 title, const std::string& user, bool vr);
/// How many stored pipelines the start is to build (Vulkan::g_built_at_start).
u32 BuiltAtStart(State state);

class Preparing final : public Preparation {
public:
    Preparing(std::string game, u64 title, std::string user, bool vr);
    ~Preparing() override;

    bool Asks() const override;
    void Answer(bool yes) override;
    void Start() override;
    int Percent() const override {
        return progress.Percent();
    }
    bool Finished() const override {
        return finished;
    }
    void Stop(bool skipped) override;
    bool Gone() const override {
        return watch && watch->Gone();
    }

private:
    void Run();
    /// After each shader and pipeline, `worked` seconds long.
    void Rest(double worked);

    const std::string game;
    const u64 title;
    const std::string user;
    const bool vr;
    const std::string key;
    Vulkan::PrepareProgress progress;
    std::atomic_bool finished{false};
    std::atomic_bool skip{false};
    std::optional<HeadsetWatch> watch;
    const bool gently; ///< the headset runs on this processor: one thread, and not when it's hot
    Pace pace;
    double since_rest = 0.0;                      ///< seconds of work
    std::chrono::steady_clock::time_point said{}; ///< in the log
    FrameXr::Vis::ThermalSampler sensor;
    std::thread thread;
};

} // namespace UprisingVr::Shaders

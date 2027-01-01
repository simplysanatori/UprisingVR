// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <utility>
#include "common/logging/log.h"
#include "core/state_mods.h"

namespace Core::StateMods {

namespace {

constexpr std::size_t kSpots = 64;

u64 g_title = 0;
std::vector<Spot> g_spots;
std::atomic<bool> g_left_out{false};

void LeaveOut(const char* what) {
    LOG_INFO(Core, "the save state is without this run's mods ({}), they are back after a restart",
             what);
    g_left_out = true;
}

} // namespace

std::vector<Spot> SpotsOf(std::span<const u8> before, std::span<const u8> after) {
    const std::size_t size = std::min(before.size(), after.size());
    std::size_t count = 0;
    for (std::size_t i = 0; i < size; ++i) {
        count += before[i] != after[i];
    }
    const std::size_t every = std::max<std::size_t>((count + kSpots - 1) / kSpots, 1);
    std::vector<Spot> spots;
    for (std::size_t i = 0, n = 0; i < size; ++i) {
        if (before[i] != after[i] && n++ % every == 0) {
            spots.push_back({i, before[i], after[i]});
        }
    }
    return spots;
}

bool Without(std::span<const u8> code, std::span<const Spot> spots) {
    std::size_t before = 0, after = 0;
    for (const Spot& spot : spots) {
        if (spot.at < code.size()) {
            before += code[spot.at] == spot.before;
            after += code[spot.at] == spot.after;
        }
    }
    return before > after;
}

void NewRun(u64 title_id, std::vector<Spot> spots) {
    g_title = title_id;
    g_spots = std::move(spots);
    g_left_out = false;
}

void LoadStarts() {
    g_left_out = false;
}

void FilesWithoutMods() {
    LeaveOut("game files");
}

void CodeLoaded(u64 title_id, std::span<const u8> code) {
    if (title_id == g_title && Without(code, g_spots)) {
        LeaveOut("code");
    }
}

bool LeftOut() {
    return g_left_out;
}

} // namespace Core::StateMods

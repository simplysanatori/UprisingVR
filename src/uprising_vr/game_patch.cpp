// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <array>
#include <atomic>
#include <memory>
#include "common/frame_emu_poll.h"
#include "common/frame_way.h"
#include "core/core.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "frame_xr/kiu_first_person.h"
#include "uprising_vr/game_patch.h"

namespace UprisingVr::GamePatch {

namespace {

constexpr uint64_t kEurope = 0x0004000000030200, kAmerica = 0x0004000000030100;

class GameWords final : public Words {
public:
    GameWords(Core::System& system, const Kernel::Process& process)
        : system_(system), process_(process) {}
    uint32_t Read(uint32_t address) const override {
        return system_.Memory().Read32(process_, address);
    }
    void Write(uint32_t address, uint32_t value, bool code) override {
        system_.Memory().Write32(process_, address, value);
        if (code) {
            system_.InvalidateCacheRangeAllContexts(address, sizeof(value));
        }
    }

private:
    Core::System& system_;
    const Kernel::Process& process_;
};

std::array<std::atomic<void (*)(Words&)>, 8> g_out{};

void BeforeState() {
    WithGame([](Words& words, const Run&) {
        for (const auto& out : g_out) {
            if (const auto call = out.load(std::memory_order_acquire)) {
                call(words);
            }
        }
    });
}

} // namespace

bool WithGame(const std::function<void(Words& words, const Run& run)>& use) {
    Core::System& system = Core::System::GetInstance();
    if (!system.IsPoweredOn()) {
        return false;
    }
    for (const auto& p : system.Kernel().GetProcessList()) {
        if (!p || !p->codeset ||
            (p->codeset->program_id != kEurope && p->codeset->program_id != kAmerica)) {
            continue;
        }
        GameWords words{system, *p};
        use(words, {.process = p->process_id,
                    .start = FrameXr::Kiu::FirstPerson::RunCount(),
                    .loads = Common::FrameWay::LoadsSeen(),
                    .usa = p->codeset->program_id == kAmerica});
        return true;
    }
    return false;
}

void AddBeforeState(void (*out)(Words& words)) {
    for (auto& slot : g_out) {
        void (*empty)(Words&) = nullptr;
        if (slot.load() == out || slot.compare_exchange_strong(empty, out)) {
            return;
        }
    }
}

void Keep() {
    Common::FrameEmuPoll::SetBeforeSaveState(&BeforeState);
}

} // namespace UprisingVr::GamePatch

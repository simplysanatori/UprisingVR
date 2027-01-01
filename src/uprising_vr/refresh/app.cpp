// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include "common/file_util.h"
#include "common/frame_test_switches.h"
#include "common/frame_way.h"
#include "common/guest_refresh.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "common/stall_telemetry.h"
#include "core/core.h"
#include "core/core_timing.h"
#include "core/file_sys/kiu_60fps.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "frame_xr/kiu_first_person.h"
#include "frame_xr/kiu_scan.h"
#include "network/network.h"
#include "network/room_member.h"
#include "uprising_vr/game_patch.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/refresh/app.h"
#include "uprising_vr/refresh/bench.h"
#include "uprising_vr/refresh/pace.h"
#include "uprising_vr/refresh/patch.h"
#include "video_core/gpu.h"

namespace UprisingVr::Refresh {

namespace {

namespace FrameWay = Common::FrameWay;

/// Test aid, live: 120 or x2: always that many pictures a second, or that many times the
/// console's. display:120: as with the row on and such a display. 60: the console's.
constexpr const char* kSwitch = "AZAHARFRAME_UPRISING_REFRESH";
constexpr const char* kSwitchSlow = "AZAHARFRAME_UPRISING_SLOW";
constexpr int kDisplayMs = 1000;
constexpr uint32_t kConsole = static_cast<uint32_t>(VideoCore::FRAME_TICKS);
/// The game's screens (the same in both games): VBlanks it means a picture to last.
constexpr uint32_t kScreens = 0xD63824, kScreensInterval = 0x54;

std::atomic<void (*)()> g_before{nullptr};
std::atomic<bool> g_on{false}, g_wanted{false};
std::atomic<double> g_display{0.0}; ///< pictures a second, 0: not known yet
std::mutex g_file_mutex;
std::string g_file;

uint32_t TicksFor(double hz) {
    return hz > 0.0 ? static_cast<uint32_t>(std::lround(BASE_CLOCK_RATE_ARM11 / hz)) : 0;
}

constexpr std::chrono::milliseconds kStood{200};

struct Asked {
    uint32_t ticks = 0;  ///< 0: the console's
    bool always = false; ///< whatever the PC can (a test)
};
Asked WhatIsAsked() {
    if (const auto text = Common::FrameTestSwitches::Value(kSwitch); text && !text->empty()) {
        if (text->starts_with("display:")) {
            return {TicksFor(RateFor(std::atof(text->c_str() + 8))), false};
        }
        if (text->front() == 'x') {
            const int n = std::atoi(text->c_str() + 1);
            return {n > 1 ? kConsole / n : 0, true};
        }
        const double hz = std::atof(text->c_str());
        return {hz > 60.0 && hz <= 240.0 ? TicksFor(hz) : 0, true};
    }
    return {g_wanted.load(std::memory_order_relaxed)
                ? TicksFor(RateFor(g_display.load(std::memory_order_relaxed)))
                : 0,
            false};
}

bool InRoom() {
    const auto member = Network::GetRoomMember().lock();
    return member && member->IsConnected();
}

/// The game's memory, for one VBlank.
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

double Ms(uint64_t ticks) {
    return ticks * 1000.0 / BASE_CLOCK_RATE_ARM11;
}

/// The emulation thread's, or it stands still.
Patch g_patch;

/// `ticks` from one VBlank to the next; 0: the console's.
void Set(Words& words, uint32_t ticks) {
    if (g_patch.Set(words, ticks, kConsole)) {
        LOG_INFO(Frontend, "refresh: {:.2f} pictures a second",
                 static_cast<double>(BASE_CLOCK_RATE_ARM11) / (ticks != 0 ? ticks : kConsole));
    }
}

std::shared_ptr<Kernel::Process> Game(Core::System& system) {
    if (system.IsPoweredOn()) {
        for (const auto& p : system.Kernel().GetProcessList()) {
            if (p && p->codeset && FrameXr::Kiu::IsKidIcarus(p->codeset->program_id)) {
                return p;
            }
        }
    }
    return nullptr;
}

/// A state has the game's own code: what loads it may not know ours, there the game would go at
/// half its speed. The next VBlank puts it back.
void BeforeState(Words& words) {
    Set(words, 0);
}

/// Test aid: a PC that is slow, by so many ms for each picture of the game's.
void BeSlow() {
    if (const auto text = Common::FrameTestSwitches::Value(kSwitchSlow)) {
        const auto end = std::chrono::steady_clock::now() +
                         std::chrono::duration<double, std::milli>(std::atof(text->c_str()));
        while (std::chrono::steady_clock::now() < end) {
        }
    }
}

/// The time to the next VBlank, that is planned right after this; 0: the console's.
uint32_t Step(Core::System& system, const Kernel::Process& process) {
    namespace K60 = FileSys::Kiu60;
    static Pace pace;
    static uint32_t asked_ticks = 0;
    static Run run_before;
    static bool may_before = false;
    static std::chrono::steady_clock::time_point at_before;
    static uint64_t built = 0, guest_before = 0;
    Memory::MemorySystem& memory = system.Memory();
    const uint64_t title = process.codeset->program_id;
    const K60::Build* build = K60::BuildFor(title);
    // Only over the game at 60: its updates have to be a VBlank long.
    if (!build || memory.Read32(process, build->words[K60::kLength].address) != K60::kOne) {
        return 0;
    }
    GameWords words{system, process};
    const Run run{.process = process.process_id,
                  .start = FrameXr::Kiu::FirstPerson::RunCount(),
                  .loads = FrameWay::LoadsSeen(),
                  .usa = title != 0x0004000000030200ull};
    const bool other = std::exchange(run_before, run) != run;
    const bool ours = g_patch.Look(words, run);
    if (other && !ours) {
        LOG_WARNING(Frontend, "refresh: 60 only, the code at {:08X} is {:08X}",
                    g_patch.Strange()->address, g_patch.Strange()->value);
    }
    if (!ours) {
        return 0;
    }
    const Asked asked = WhatIsAsked();
    // Where the game means its pictures to last two VBlanks it does it for a reason of its own.
    const uint32_t screens = memory.Read32(process, kScreens);
    const bool every = memory.IsValidVirtualAddress(process, screens + kScreensInterval) &&
                       memory.Read32(process, screens + kScreensInterval) == 1;
    // The stylus's own camera goes by its samples and isn't right at another rate, and a C-Stick
    // mod's code is unknown: only where the app aims, which holds the stylus still.
    const bool may = asked.ticks != 0 && every && Aim::AppAims() &&
                     FrameWay::g_now.way.load(std::memory_order_relaxed) == FrameWay::Way::Window &&
                     (asked.always || (Settings::GetFrameLimit() == 100 && !InRoom()));
    if (std::exchange(asked_ticks, asked.ticks) != asked.ticks) {
        pace = {};
    }
    // It stood still, for our menu say: what comes right after takes longer.
    const auto now = std::chrono::steady_clock::now();
    const bool stood = now - std::exchange(at_before, now) > kStood;
    if (std::exchange(may_before, may) != may || other || stood) {
        pace.Rest();
    }
    const auto& stalls = Common::StallTelemetry::Get();
    const uint64_t building = stalls.shader_builds_queued.load(std::memory_order_relaxed);
    const auto& cpu = *system.CoreTiming().GetTimer(0);
    const uint64_t guest = cpu.GetTicks() - cpu.GetTotalIdleTicks();
    uint32_t ticks = 0;
    if (may) {
        const Pace::VBlank v{
            .emulated_ms = system.frame_limiter.LastIntervalEmulated().count() / 1000.0,
            .work_ms = system.frame_limiter.LastIntervalWork().count() / 1000.0,
            .guest_ms = Ms(guest - guest_before),
            .building = building != built ||
                        building > stalls.shader_builds_done.load(std::memory_order_relaxed),
            // At 60 the game's own code runs, it counts none.
            .updates = pace.IsFast() ? g_patch.Updates(words) : 1,
        };
        const bool was = pace.IsFast(), fast = pace.Next(v, Ms(asked.ticks));
        if (was && !fast) {
            LOG_INFO(Frontend, "refresh: too much for now, {:.0f} ms and {:.1f} updates behind",
                     pace.OwedMs(), pace.Missed());
        }
        ticks = fast || asked.always ? asked.ticks : 0;
    }
    built = building;
    guest_before = guest;
    Set(words, ticks);
    if (ticks != 0) {
        if (Common::GuestRefresh::Sixtieth()) {
            // For the times that go by VBlanks (Kind::Elapsed).
            constexpr uint32_t at = kCave + 4 * kSixtieths;
            words.Write(at, words.Read(at) + 1, false);
        }
    }
    return ticks;
}

// Emulation thread.
void OnVBlank() {
    if (const auto before = g_before.load(std::memory_order_acquire)) {
        before();
    }
    uint32_t ticks = 0;
    Core::System& system = Core::System::GetInstance();
    if (const auto game = Game(system)) {
        ticks = Step(system, *game);
        Bench(system, *game);
        BeSlow();
    }
    Common::GuestRefresh::g_ticks.store(ticks, std::memory_order_relaxed);
}

// GUI thread.
void LookAtDisplay() {
    for (const QWindow* window : QGuiApplication::topLevelWindows()) {
        if (window->isVisible() && window->type() == Qt::Window && window->screen()) {
            g_display.store(window->screen()->refreshRate(), std::memory_order_relaxed);
            return;
        }
    }
}

void OnQtStart() {
    if (!g_on.load() || !qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        return; // a helper mode
    }
    auto* timer = new QTimer(QCoreApplication::instance());
    QObject::connect(timer, &QTimer::timeout, &LookAtDisplay);
    timer->start(kDisplayMs);
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void Install() {
    {
        const std::lock_guard lock{g_file_mutex};
        g_file = FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "frame_rate.ini";
        std::string text;
        g_wanted = FileUtil::Exists(g_file) &&
                   FileUtil::ReadFileToString(true, g_file, text) != 0 &&
                   text.starts_with("frame_rate=display");
    }
    g_on = true;
    GamePatch::AddBeforeState(&BeforeState);
    g_before.store(FrameWay::g_hooks.vblank.exchange(&OnVBlank));
}

void Uninstall() {
    FrameWay::g_hooks.vblank.store(g_before.exchange(nullptr));
    Common::GuestRefresh::g_ticks.store(0, std::memory_order_relaxed);
}

bool Wanted() {
    return g_wanted.load(std::memory_order_relaxed);
}

void Want(bool display) {
    if (g_wanted.exchange(display) == display) {
        return;
    }
    const std::lock_guard lock{g_file_mutex};
    const std::string text = display ? "frame_rate=display\n" : "frame_rate=60\n";
    if (!g_file.empty() && FileUtil::WriteStringToFile(true, g_file, text) != text.size()) {
        LOG_ERROR(Frontend, "refresh: can't write {}", g_file);
    }
}

std::string WhyNot() {
    if (Aim::ModAims()) {
        return "A C-Stick mod needs 60 pictures a second.";
    }
    const double display = g_display.load(std::memory_order_relaxed);
    return RateFor(display) == 0.0 ? "This display shows 60 pictures a second." : "";
}

} // namespace UprisingVr::Refresh

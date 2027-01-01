// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <QCoreApplication>
#include <QTimer>
#include "citra_qt/frame_cheats.h"
#include "common/file_util.h"
#include "common/frame_test_switches.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "core/cheats/cheat_base.h"
#include "core/cheats/cheats.h"
#include "core/cheats/online.h"
#include "core/core.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "frame_xr/input/kiu_hooks.h"
#include "frame_xr/input/kiu_turn.h"
#include "frame_xr/kiu_first_person.h"
#include "network/network.h"
#include "uprising_vr/cheats/app.h"
#include "uprising_vr/cheats/own_cheats.h"

namespace UprisingVr::Cheats {

namespace {

namespace FrameWay = Common::FrameWay;
namespace KT = FrameXr::Input::KiuTurn;
namespace Menu = FrameXr::Menu;

/// Test aid: the cheats that are on, by key (own_cheats.h) or by a downloaded one's name, with a |
/// between them; the others go off. Each time the switch changes.
constexpr const char* kSwitchOn = "AZAHARFRAME_UPRISING_CHEATS";

struct Kept {
    std::mutex mutex;
    std::string file;
    Store store;
};
Kept g_kept;
std::atomic<uint64_t> g_title{0}; ///< the running game, 0: none
std::atomic<bool> g_known{true};  ///< its code is one the cheats were made for
std::atomic<void (*)()> g_before{nullptr};

Switches SwitchesOf(uint64_t title) {
    std::scoped_lock lock{g_kept.mutex};
    const auto it = g_kept.store.find(title);
    return it == g_kept.store.end() ? Switches{} : it->second;
}

class GameMemory final : public Memory, public KT::Reader {
public:
    GameMemory(::Memory::MemorySystem& memory, const Kernel::Process& process)
        : memory_(memory), process_(process) {}
    bool Read32(uint32_t addr, uint32_t& value) const override {
        if (addr % 4 != 0 || !memory_.IsValidVirtualAddress(process_, addr)) {
            return false;
        }
        value = memory_.Read32(process_, addr);
        return true;
    }
    bool Read8(uint32_t addr, uint8_t& value) const override {
        if (!memory_.IsValidVirtualAddress(process_, addr)) {
            return false;
        }
        value = memory_.Read8(process_, addr);
        return true;
    }
    void Write32(uint32_t addr, uint32_t value) override {
        memory_.Write32(process_, addr, value);
    }

private:
    ::Memory::MemorySystem& memory_;
    const Kernel::Process& process_;
};

/// Emulation thread only.
struct State {
    const Kernel::Process* process = nullptr;
    uint32_t run = 0;
    const Build* build = nullptr;
    Runner runner;
};
State& TheState() {
    static State state;
    return state;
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

/// A multiplayer room is open: no cheat runs, neither ours nor the others.
bool InRoom() {
    const auto member = Network::GetRoomMember().lock();
    return member && member->IsConnected();
}

void Step() {
    Core::System& system = Core::System::GetInstance();
    State& s = TheState();
    const auto process = Game(system);
    if (!process) {
        s = {};
        g_title.store(0, std::memory_order_relaxed);
        return;
    }
    const uint64_t title = process->codeset->program_id;
    GameMemory memory{system.Memory(), *process};
    const uint32_t run = FrameXr::Kiu::FirstPerson::RunCount();
    if (process.get() != s.process || run != s.run) {
        s = {.process = process.get(), .run = run};
        const KT::Build* build = KT::MatchBuild(title, memory);
        s.build = build == &KT::kBuildEur       ? &kBuildEur
                  : build == &KT::kBuildUsaRev1 ? &kBuildUsaRev1
                                                : nullptr;
        g_known.store(s.build != nullptr, std::memory_order_relaxed);
        g_title.store(title, std::memory_order_relaxed);
        if (!s.build) {
            LOG_WARNING(Frontend, "cheats: the game's code isn't known, the app's own are off");
        }
    }
    if (s.build) {
        s.runner.Step(memory, *s.build, SwitchesOf(title), InRoom());
    }
}

void OnVBlank() {
    if (const auto before = g_before.load(std::memory_order_acquire)) {
        before();
    }
    Step();
}

void Save() { // with the lock
    const std::string text = Write(g_kept.store);
    if (!FileUtil::CreateFullPath(g_kept.file) ||
        FileUtil::WriteStringToFile(true, g_kept.file, text) != text.size()) {
        LOG_ERROR(Frontend, "cheats: can't write {}", g_kept.file);
    }
}

// The menu's list, GUI thread.

/// Which of the game's cheats (ListCheats' places) write to the wrong place on land.
std::vector<bool> Wrong() {
    std::vector<bool> wrong;
    for (const auto& cheat : Core::System::GetInstance().CheatEngine().GetCheats()) {
        wrong.push_back(WrongOnLand(cheat->GetCode()));
    }
    return wrong;
}

std::vector<Menu::CheatItem> List(uint64_t title, std::vector<Menu::CheatItem>& others) {
    for (Menu::CheatItem& item : others) {
        if (item.category.empty()) {
            item.category = item.source == Menu::CheatSource::User ? "Your Cheats" : "Downloaded";
        }
    }
    std::vector<Menu::CheatItem> items;
    if (!KT::IsMappedTitle(title)) {
        return items;
    }
    const auto wrong = Wrong();
    for (std::size_t i = 0; i < std::min(wrong.size(), others.size()); i++) {
        if (wrong[i]) {
            others[i].unavailable = true;
            others[i].tooltip = kWrong;
        }
    }
    const bool known =
        g_title.load(std::memory_order_relaxed) != title || g_known.load(std::memory_order_relaxed);
    const Switches on = SwitchesOf(title);
    for (std::size_t i = 0; i < kCheatCount; i++) {
        Menu::CheatItem item{.name = kTexts[i].name, .source = Menu::CheatSource::BuiltIn};
        item.enabled = known && on[i];
        item.unavailable = !known;
        item.tooltip = known ? kTexts[i].tooltip : kUnavailable;
        items.push_back(std::move(item));
    }
    return items;
}

void SetOn(uint64_t title, int index, bool on) {
    if (index < 0 || index >= static_cast<int>(kCheatCount)) {
        return;
    }
    const auto at = static_cast<std::size_t>(index);
    std::scoped_lock lock{g_kept.mutex};
    if (std::exchange(g_kept.store[title][at], on) != on) {
        Save();
        LOG_INFO(Frontend, "cheats: {} {}", kTexts[at].name, on ? "on" : "off");
    }
}

constexpr FrameCheats::App kApp{&List, &SetOn};

/// One of those, on in a cheat file brought here or in Azahar's window: off.
void PutOut(uint64_t title) {
    auto& engine = Core::System::GetInstance().CheatEngine();
    const auto cheats = ::Cheats::Online::ListCheats(engine, title);
    const auto wrong = Wrong();
    for (std::size_t i = 0; i < std::min(wrong.size(), cheats.size()); i++) {
        if (wrong[i] && cheats[i].enabled) {
            ::Cheats::Online::SetCheatEnabled(engine, title, i, false);
            LOG_WARNING(Frontend, "cheats: {} writes to the wrong place on land, off",
                        cheats[i].name);
        }
    }
}

void OnTimer() {
    static std::string seen;
    const uint64_t title = g_title.load(std::memory_order_relaxed);
    if (title != 0) {
        PutOut(title);
    }
    const auto asked = Common::FrameTestSwitches::Value(kSwitchOn);
    if (title == 0 || !asked || *asked == seen) {
        return;
    }
    seen = *asked;
    const std::string names = "|" + seen + "|";
    const auto wanted = [&](const std::string& name) {
        return names.find("|" + name + "|") != std::string::npos;
    };
    for (std::size_t i = 0; i < kCheatCount; i++) {
        SetOn(title, static_cast<int>(i), wanted(kTexts[i].key));
    }
    auto& engine = Core::System::GetInstance().CheatEngine();
    const auto cheats = ::Cheats::Online::ListCheats(engine, title);
    for (std::size_t i = 0; i < cheats.size(); i++) {
        if (cheats[i].enabled != wanted(cheats[i].name)) {
            ::Cheats::Online::SetCheatEnabled(engine, title, i, !cheats[i].enabled);
            LOG_INFO(Frontend, "cheats: {} {}", cheats[i].name, cheats[i].enabled ? "off" : "on");
        }
    }
}

std::atomic<bool> g_on{false};

void OnQtStart() {
    if (g_on.load()) { // not in a helper mode
        auto* timer = new QTimer(QCoreApplication::instance());
        QObject::connect(timer, &QTimer::timeout, &OnTimer);
        timer->start(250);
    }
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

void Install() {
    g_on = true;
    {
        std::scoped_lock lock{g_kept.mutex};
        g_kept.file = FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "cheats.ini";
        std::string text;
        if (FileUtil::Exists(g_kept.file) &&
            FileUtil::ReadFileToString(true, g_kept.file, text) != 0) {
            g_kept.store = Read(text);
        }
    }
    FrameCheats::SetApp(&kApp);
    ::Cheats::CheatEngine::SetRest(&InRoom);
    g_before.store(FrameWay::g_hooks.vblank.exchange(&OnVBlank));
}

void Uninstall() {
    FrameWay::g_hooks.vblank.store(g_before.exchange(nullptr));
    ::Cheats::CheatEngine::SetRest(nullptr);
    FrameCheats::SetApp(nullptr);
}

} // namespace UprisingVr::Cheats

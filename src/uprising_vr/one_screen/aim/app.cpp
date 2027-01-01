// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>
#include <QCoreApplication>
#include <fmt/format.h>
#include "common/file_util.h"
#include "common/frame_test_switches.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/core_timing.h"
#include "core/frontend/input.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/input/devices.h"
#include "frame_xr/input/input_bridge.h"
#include "frame_xr/input/kiu_hooks.h"
#include "frame_xr/input/kiu_turn.h"
#include "frame_xr/kiu_first_person.h"
#include "frame_xr/kiu_probe.h"
#include "frame_xr/kiu_scan.h"
#include "frame_xr/kiu_ui.h"
#include "input_common/main.h"
#include "uprising_vr/one_screen/aim/app.h"
#include "uprising_vr/one_screen/aim/reticle.h"
#include "uprising_vr/one_screen/aim/shared.h"
#include "uprising_vr/one_screen/hud/app.h"
#include "uprising_vr/one_screen/shape/picture_shape.h"

namespace UprisingVr::Aim {

namespace {

namespace FrameWay = Common::FrameWay;
namespace Kiu = FrameXr::Kiu;
namespace KT = FrameXr::Input::KiuTurn;
namespace KH = FrameXr::Input::KiuHooks;
using FrameWay::Way;

/// Test aids: values as in aim.ini, divided by commas; =1: what happens, four lines a second.
constexpr const char* kSwitchValues = "AZAHARFRAME_UPRISING_AIM";
constexpr const char* kSwitchTrace = "AZAHARFRAME_UPRISING_AIM_TRACE";
/// What the menu will do, each time it changes: calibrate, or save (kSwitchValues, into aim.ini).
constexpr const char* kSwitchDo = "AZAHARFRAME_UPRISING_AIM_DO";
constexpr int64_t kStaleNs = 200'000'000;

std::atomic<bool> g_on{false};
std::atomic<void (*)()> g_before{nullptr}; ///< the ways' own VBlank
std::atomic<bool> g_calibrate{false}, g_calibrating{false};

struct Kept {
    std::mutex mutex;
    std::string file;
    Values values;
} g_kept;

/// From the bridge (its thread): the right stick, and whether a beam aims.
struct Bridge {
    std::mutex mutex;
    Vec2 stick;
    Vec2 turned;       ///< the controller that aims, degrees right and down, until taken
    uint32_t held = 0; ///< of kGyroButtons, on the controllers
    bool beam = false;
    int64_t at_ns = 0;
    int64_t taken_ns = 0; ///< `turned` was
} g_bridge;
/// The stylus rests while the big screen's battle is aimed without a beam (HoldStylus).
std::atomic<bool> g_rests{false};
std::atomic<bool> g_takes_window{false}, g_takes_screen{false}, g_air{false};
std::atomic<bool> g_aims{false}, g_mod{false};

class Reader final : public KT::Reader {
public:
    Reader(Memory::MemorySystem& memory, const Kernel::Process& process)
        : memory_(memory), process_(process) {}
    bool Read32(uint32_t addr, uint32_t& value) const override {
        if ((addr & 3u) != 0 || !memory_.IsValidVirtualAddress(process_, addr) ||
            !memory_.IsValidVirtualAddress(process_, addr + 3)) {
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

private:
    Memory::MemorySystem& memory_;
    const Kernel::Process& process_;
};

bool Held(const InputCommon::SDLPadState& state, int button) {
    static_assert(kLeftTrigger == InputCommon::SDLPadState::kButtons);
    const int input =
        kGyroButtons[std::clamp<std::size_t>(button, 0, kGyroButtons.size() - 1)].input;
    return input < kLeftTrigger ? state.buttons[input]
                                : state.axes[input - kLeftTrigger + 4] > 0.5f;
}

/// The gamepads' gyros: the pad last used, else the first one.
class Gyros {
public:
    /// Degrees a second, right and down, its rest out. `button`: of kGyroButtons.
    Vec2 Read(float dt, int button) {
        const uint64_t generation = InputCommon::GetSDLPadGeneration();
        if (generation != generation_) {
            generation_ = generation;
            Find();
        }
        InputCommon::GetSDLPadStates(states_);
        for (const auto& state : states_) {
            bool used = false;
            for (const bool b : state.buttons) {
                used |= b;
            }
            for (const float a : state.axes) {
                used |= std::fabs(a) > 0.3f;
            }
            if (used && state.id != used_) {
                used_ = state.id;
                rest_.Reset();
            }
        }
        const Pad* pad = pads_.empty() ? nullptr : &pads_.front();
        for (const Pad& p : pads_) {
            if (p.id == used_) {
                pad = &p;
            }
        }
        held_ = false;
        for (const auto& state : states_) {
            held_ |= pad && state.id == pad->id && Held(state, button);
        }
        if (g_calibrate.exchange(false)) {
            rest_.Calibrate();
        }
        if (!pad || !pad->motion) {
            return {};
        }
        // input_common's axes: x down, y to the left (sdl_impl.cpp turns SDL's round).
        const auto [accel, gyro] = pad->motion->GetStatus();
        const auto out = rest_.Update({gyro.x, gyro.y, gyro.z}, dt);
        g_calibrating.store(rest_.calibrating(), std::memory_order_relaxed);
        return {-out[1], out[0]};
    }

    /// The button was down at the last Read, on the same gamepad.
    bool held() const {
        return held_;
    }

private:
    struct Pad {
        int id = -1;
        std::unique_ptr<Input::MotionDevice> motion;
    };
    void Find() {
        pads_.clear();
        std::vector<InputCommon::SDLPadInfo> infos;
        InputCommon::GetSDLPadInfos(infos);
        for (std::size_t i = 0; i < infos.size(); ++i) {
            int port = 0; // among those with the same GUID
            for (std::size_t j = 0; j < i; ++j) {
                port += infos[j].guid == infos[i].guid ? 1 : 0;
            }
            pads_.push_back({infos[i].id, Input::CreateDevice<Input::MotionDevice>(fmt::format(
                                              "engine:sdl,guid:{},port:{}", infos[i].guid, port))});
        }
        rest_.Reset();
    }

    uint64_t generation_ = ~uint64_t{0};
    std::vector<Pad> pads_;
    std::vector<InputCommon::SDLPadState> states_;
    int used_ = -1;
    bool held_ = false;
    GyroRest rest_;
};

/// Emulation thread only.
struct State {
    const Kernel::Process* process = nullptr;
    uint32_t run = 0, loads = 0;
    const KT::Build* build = nullptr; ///< null: a game's code that isn't mapped
    bool ui = false;                  ///< the pause can be read
    bool mod = false;                 ///< a C-Stick mod's code is in memory
    bool on = false;                  ///< a way this part aims in
    Kiu::Ui::Steady paused;
    int64_t ticks = 0;
    Aimer aimer;
    Gyros gyros;
    KT::Ledger yaw, pitch;
    int refusals = 0;     ///< one after another: one alone can be a write that came between
    float refused = 0.0f; ///< for the next step
    bool writes = false;
    int64_t trace_ns = 0;
};

State& TheState() {
    static State state;
    return state;
}

std::shared_ptr<Kernel::Process> Game(Core::System& system) {
    for (const auto& candidate : system.Kernel().GetProcessList()) {
        if (candidate && candidate->codeset && Kiu::IsKidIcarus(candidate->codeset->program_id)) {
            return candidate;
        }
    }
    return nullptr;
}

bool ModInMemory(Memory::MemorySystem& memory, const Kernel::Process& process) {
    const auto& data = process.codeset->DataSegment();
    if (data.size == 0 || data.size > 64u * 1024u * 1024u ||
        !memory.IsValidVirtualAddress(process, data.addr) ||
        !memory.IsValidVirtualAddress(process, data.addr + data.size - 1)) {
        return false;
    }
    std::vector<uint8_t> bytes(data.size);
    memory.ReadBlock(process, data.addr, bytes.data(), bytes.size());
    return Kiu::ScanForMod(bytes.data(), bytes.size(), data.addr).found;
}

/// The right stick as the hub gives it: the bridge's while it runs, else the hub's own look (a
/// start without OpenXR has no bridge).
Vec2 RightStick(int64_t now) {
    {
        std::scoped_lock lock{g_bridge.mutex};
        if (g_bridge.at_ns != 0 && now - g_bridge.at_ns < kStaleNs) {
            return g_bridge.stick;
        }
    }
    if (FrameXr::IsStarted()) {
        return {};
    }
    const auto stick =
        FrameXr::Input::Devices::Hub().DesktopPads().analogs[Settings::NativeAnalog::CStick];
    return {stick.x, stick.y};
}

/// The controllers' own turning and buttons, where the player aims with it (Values::screen_stick).
void AddControllers(int64_t now, float dt, int button, Vec2& gyro, bool& held) {
    std::scoped_lock lock{g_bridge.mutex};
    const Vec2 turned = std::exchange(g_bridge.turned, Vec2{});
    g_bridge.taken_ns = now;
    if (g_bridge.at_ns != 0 && now - g_bridge.at_ns < kStaleNs && dt > 0.0f) {
        gyro.x += turned.x / dt;
        gyro.y += turned.y / dt;
        held |= (g_bridge.held >> button & 1u) != 0;
    }
}

bool BeamAims(int64_t now) {
    std::scoped_lock lock{g_bridge.mutex};
    return g_bridge.at_ns != 0 && now - g_bridge.at_ns < kStaleNs && g_bridge.beam;
}

/// The pitch as the ledger's yaw: the same input beside it, cleared by the same update.
KT::Camera PitchOf(KT::Camera c) {
    c.yaw = c.pitch;
    c.yaw_in_bits = c.pitch_in_bits;
    return c;
}

void Stop(State& s) {
    s.aimer.Reset();
    s.yaw.Reset();
    s.pitch.Reset();
    s.refusals = 0;
    s.refused = 0.0f;
    if (std::exchange(s.writes, false) &&
        FrameWay::g_now.way.load(std::memory_order_relaxed) == Way::Window) {
        Kiu::Stop(); // in VR the bridge says what the aim is
    }
}

void Run() {
    Core::System& system = Core::System::GetInstance();
    if (!system.IsPoweredOn()) {
        return;
    }
    State& s = TheState();
    Shared& shared = TheShared();
    const int64_t now = NowNs();
    const Way way = FrameWay::g_now.way.load(std::memory_order_relaxed);
    if (way != Way::Window && way != Way::BigScreen) {
        // Angel's Aim aims and turns by itself (first person), nobody asks for any of this.
        if (std::exchange(s.on, false)) {
            Stop(s);
            s.ticks = 0;
            g_air.store(false, std::memory_order_relaxed);
            g_takes_window.store(false, std::memory_order_relaxed);
            g_takes_screen.store(false, std::memory_order_relaxed);
            g_rests.store(false, std::memory_order_relaxed);
            FrameWay::g_now.no_beam.store(false, std::memory_order_relaxed);
            std::scoped_lock lock{shared.mutex};
            shared.seen = {};
            shared.pointer.reset();
            shared.look = {};
        }
        return;
    }
    s.on = true;
    const auto process = Game(system);
    Memory::MemorySystem& memory = system.Memory();
    if (process.get() != s.process || s.run != Kiu::FirstPerson::RunCount() ||
        s.loads != FrameWay::LoadsSeen()) {
        s.process = process.get();
        s.run = Kiu::FirstPerson::RunCount();
        s.loads = FrameWay::LoadsSeen();
        s.build = nullptr;
        s.ui = s.mod = false;
        s.paused = {};
        if (process) {
            const Reader reader(memory, *process);
            s.build = KT::MatchBuild(process->codeset->program_id, reader);
            s.ui = s.build && Kiu::Ui::CodeMatches(reader, s.build == &KT::kBuildUsaRev1);
            s.mod = Kiu::FirstPerson::CStickModLoaded() || ModInMemory(memory, *process);
            if (s.mod) {
                LOG_INFO(Frontend, "aim: a C-Stick mod's code is in memory: it aims, not this app");
            }
        }
    }
    Seen seen{.at_ns = now, .window = way == Way::Window};
    seen.battle = FrameWay::OnView().battle;
    seen.aims =
        MayAim({.known_build = s.build != nullptr,
                .mod_in_memory = s.mod,
                .way_aims = FrameWay::AimsByItself(),
                .direct_aim = Settings::values.vr_gyro_aim.GetValue() ==
                              static_cast<uint32_t>(FrameXr::Input::GyroAimMode::LightGun)});
    g_aims.store(seen.aims, std::memory_order_relaxed);
    g_mod.store(s.mod, std::memory_order_relaxed);
    KT::Camera camera;
    if (s.build) {
        const Reader reader(memory, *process);
        camera = KT::FindCamera(reader, *s.build, true);
        if (s.ui) {
            seen.paused = s.paused.Update(Kiu::Ui::Read(reader, s.build == &KT::kBuildUsaRev1
                                                                    ? Kiu::Ui::kMenuUsaRev1
                                                                    : Kiu::Ui::kMenuEur)
                                              .paused);
        }
    }
    g_air.store(seen.battle && camera.guard == KT::Guard::Air, std::memory_order_relaxed);
    if (seen.battle && seen.aims) {
        seen.where = camera.land                      ? Where::Land
                     : camera.guard == KT::Guard::Air ? Where::Air
                                                      : Where::Nowhere;
    }
    const bool playing = seen.where != Where::Nowhere && !seen.paused;
    g_takes_window.store(playing && way == Way::Window, std::memory_order_relaxed);
    g_takes_screen.store(playing && way == Way::BigScreen, std::memory_order_relaxed);

    Step step;
    {
        std::scoped_lock lock{shared.mutex};
        shared.seen = seen;
        step.pointer = std::exchange(shared.pointer, std::nullopt);
        step.look = std::exchange(shared.look, Vec2{});
    }
    const int64_t ticks = static_cast<int64_t>(system.CoreTiming().GetTicks());
    step.dt = s.ticks != 0 && ticks > s.ticks
                  ? static_cast<float>(ticks - s.ticks) / static_cast<float>(BASE_CLOCK_RATE_ARM11)
                  : 0.0f;
    s.ticks = ticks;
    const Values values = ValuesNow();
    Vec2 gyro = s.gyros.Read(step.dt, values.gyro_button); // its rest is found in a menu too
    const bool by_stick = way == Way::BigScreen && values.screen_stick != 0;
    // In a pause too: as it closed the reticle would be where the beam pressed Resume.
    FrameWay::g_now.no_beam.store(by_stick, std::memory_order_relaxed);
    bool gyro_held = s.gyros.held();
    if (by_stick) {
        AddControllers(now, step.dt, values.gyro_button, gyro, gyro_held);
    }
    const bool here = way == Way::Window || (way == Way::BigScreen && !BeamAims(now));
    const bool menu = FrameWay::g_menu_open.load(std::memory_order_relaxed); // over the running game
    if (playing && !menu && way == Way::BigScreen) { // in the window the mouse's finger does it
        if (const auto shown = KeepReticle(Reader(memory, *process), camera.aim)) {
            memory.Write32(*process, shown->ring + kRingStays, shown->stays);
            memory.Write32(*process, shown->ring + kRingFades, shown->fades);
            memory.Write32(*process, shown->ring + kRingFlags, shown->flags);
        }
    }
    g_rests.store(playing && here && !menu && by_stick, std::memory_order_relaxed);
    if (!playing || !here || menu) {
        Stop(s);
        return;
    }

    const Reader reader(memory, *process);
    const auto number = [&](uint32_t addr, float fallback) {
        uint32_t bits = 0;
        const float v = reader.Read32(addr, bits) ? std::bit_cast<float>(bits) : fallback;
        return std::isfinite(v) ? v : fallback;
    };
    const float angle = number(KH::kSceneFovY, 0.785f);
    step.where = seen.where;
    step.half_width = std::tan(std::clamp(angle, 0.2f, 2.5f) / 2.0f) * Shape::kGame;
    step.wide = FrameWay::OnView().wide;
    step.reticle = {number(camera.aim + KT::kAimX, 200.0f) / 400.0f,
                    number(camera.aim + KT::kAimY, 120.0f) / 240.0f};
    step.to_middle = way == Way::Window || by_stick;
    step.free_reticle = way == Way::Window; // no mouse would move it on
    step.stick = RightStick(now);
    step.gyro = gyro;
    step.gyro_held = gyro_held;
    step.refused = std::exchange(s.refused, 0.0f);
    const auto& v = Settings::values;
    step.edge = static_cast<float>(v.vr_light_gun_turn_zone.GetValue()) / 100.0f;
    step.edge_speed = v.vr_light_gun_turn_speed.GetValue();
    step.edge_speed_up = v.vr_light_gun_turn_speed_vertical.GetValue();
    const Out out = s.aimer.Update(step, values);

    Kiu::LightGunFrame frame;
    frame.enabled = true;
    frame.target.valid = out.aims;
    frame.target.u = out.at.x;
    frame.target.v = out.at.y;
    Kiu::Publish(frame);
    s.writes = true;

    // A right turn is a falling yaw; a rising pitch looks down.
    const auto turn = s.yaw.Update(camera, -out.turn.x * KT::kDegToRad, KT::kSmoothCapRad);
    if (turn.write) {
        memory.Write32(*process, camera.cam + KT::kCamYawIn, std::bit_cast<uint32_t>(turn.value));
    }
    const auto tilt =
        s.pitch.Update(PitchOf(camera), out.turn.y * KT::kDegToRad, KT::kSmoothCapRad);
    if (tilt.write) {
        memory.Write32(*process, camera.cam + KT::kCamPitchIn, std::bit_cast<uint32_t>(tilt.value));
    }
    if (tilt.verdict == KT::Event::Lost && ++s.refusals >= 2) { // at the game's own limit
        s.refused = s.pitch.owed() / KT::kDegToRad;
        s.pitch.Reset();
    } else if (tilt.verdict == KT::Event::Applied || tilt.verdict == KT::Event::Mixed) {
        s.refusals = 0;
    }

    static std::string done;
    if (const auto what = Common::FrameTestSwitches::Value(kSwitchDo).value_or(""); what != done) {
        done = what;
        if (what == "calibrate") {
            CalibrateGyro();
        } else if (what == "save") {
            Set(ValuesNow());
        }
    }
    if (Common::FrameTestSwitches::Value(kSwitchTrace).value_or("") == "1" &&
        now - s.trace_ns >= 250'000'000) {
        s.trace_ns = now;
        std::scoped_lock lock{shared.mutex};
        LOG_INFO(
            Frontend,
            "aim: {}, mouse {}, reticle {:.1f},{:.1f} asked {:.1f},{:.1f}, stick {:.2f},{:.2f}, "
            "gyro {:.1f},{:.1f}, yaw {:.3f} ({} {:.4f}), pitch {:.3f} ({} {:.4f})",
            seen.where == Where::Land ? "land" : "air", shared.captured ? "in" : "free",
            step.reticle.x * 400.0f, step.reticle.y * 240.0f, out.at.x * 400.0f, out.at.y * 240.0f,
            step.stick.x, step.stick.y, gyro.x, gyro.y, camera.yaw, KT::EventName(turn.event),
            s.yaw.owed(), camera.pitch, KT::EventName(tilt.event), s.pitch.owed());
    }
}

void OnVBlank() {
    if (const auto before = g_before.load(std::memory_order_acquire)) {
        before();
    }
    Run();
}

/// One of kGyroButtons on the headset's controllers; they have no paddles.
bool HeldOn(const FrameXr::Input::InputFrame& frame, int input) {
    switch (input) {
    case 7:
        return frame.hand[0].stick_click;
    case 8:
        return frame.hand[1].stick_click;
    case 9:
        return frame.hand[0].bumper;
    case 10:
        return frame.hand[1].bumper;
    case kLeftTrigger:
        return frame.hand[0].trigger > 0.5f;
    case kRightTrigger:
        return frame.hand[1].trigger > 0.5f;
    default:
        return false;
    }
}

/// The bridge, each frame of its own: true, the right stick and the aim are this part's.
bool TakeStick(FrameXr::Input::Vec2f stick, bool beam, const FrameXr::Input::InputFrame& frame,
               bool clutch) {
    namespace XI = FrameXr::Input;
    static XI::GyroAimTracker tracker;
    static int64_t last_ns = 0;
    const float seconds = std::clamp(
        static_cast<float>(frame.time_ns - std::exchange(last_ns, frame.time_ns)) * 1e-9f, 0.0f,
        0.1f);
    XI::GyroAimTracker::Out turn;
    uint32_t held = 0;
    if (FrameWay::g_now.no_beam.load(std::memory_order_relaxed)) {
        const uint32_t source = XI::GyroAimSource(Settings::values.vr_motion_controls.GetValue());
        const XI::HandInput& hand = frame.hand[static_cast<std::size_t>(
            XI::HandIndex(source == 2 ? XI::Hand::Left : XI::Hand::Right))];
        turn = tracker.Update(hand, frame.time_ns, 1.0f, clutch);
        for (std::size_t i = 0; i < kGyroButtons.size(); ++i) {
            held |= HeldOn(frame, kGyroButtons[i].input) ? 1u << i : 0u;
        }
    } else {
        tracker.Reset();
    }
    {
        std::scoped_lock lock{g_bridge.mutex};
        g_bridge.stick = {stick.x, stick.y};
        const int64_t now = NowNs();
        if (now - g_bridge.taken_ns > kStaleNs) { // the game stands still, the hand not
            g_bridge.turned = {};
        }
        g_bridge.turned.x += turn.right_dps * seconds;
        g_bridge.turned.y += turn.down_dps * seconds;
        g_bridge.held = held;
        g_bridge.beam = beam;
        g_bridge.at_ns = now;
    }
    return g_takes_window.load(std::memory_order_relaxed) ||
           (!beam && g_takes_screen.load(std::memory_order_relaxed));
}

void OnQtStart() {
    if (g_on.load()) { // not in a helper mode
        StartWindow();
    }
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(OnQtStart)

Shared& TheShared() {
    static Shared shared;
    return shared;
}

int64_t NowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

Values ValuesNow() {
    Values values = Get();
    if (const auto text = Common::FrameTestSwitches::Value(kSwitchValues)) {
        Read(*text, values);
    }
    return values;
}

void Install() {
    g_on = true;
    {
        std::scoped_lock lock{g_kept.mutex};
        g_kept.file = FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) + "aim.ini";
        std::string text;
        if (FileUtil::Exists(g_kept.file) &&
            FileUtil::ReadFileToString(true, g_kept.file, text) != 0) {
            Read(text, g_kept.values);
        }
    }
    FrameXr::Input::g_take_stick.store(&TakeStick);
    g_before.store(FrameWay::g_hooks.vblank.exchange(&OnVBlank));
}

void Uninstall() {
    FrameWay::g_hooks.vblank.store(g_before.exchange(nullptr));
    FrameXr::Input::g_take_stick.store(nullptr);
}

Values Get() {
    std::scoped_lock lock{g_kept.mutex};
    return g_kept.values;
}

void Set(const Values& values) {
    std::scoped_lock lock{g_kept.mutex};
    if (values == g_kept.values) {
        return;
    }
    g_kept.values = values;
    const std::string text = Write(values);
    if (!FileUtil::CreateFullPath(g_kept.file) ||
        FileUtil::WriteStringToFile(true, g_kept.file, text) != text.size()) {
        LOG_ERROR(Frontend, "aim: can't write {}", g_kept.file);
    }
}

void HoldStylus(float& x, float& y, bool& pressed) {
    // After a touch the game first has to see it lifted, or it is one that moved here.
    constexpr int64_t kLifted = 120'000'000;
    static int64_t touched_ns = 0;
    if (!g_rests.load(std::memory_order_relaxed)) {
        return;
    }
    const int64_t now = NowNs();
    if (pressed || Hud::Tapping()) {
        touched_ns = now;
        return;
    }
    if (now - touched_ns >= kLifted) {
        x = y = 0.5f;
        pressed = true;
    }
}

bool AppAims() {
    return g_aims.load(std::memory_order_relaxed);
}

bool ModAims() {
    return g_mod.load(std::memory_order_relaxed);
}

bool InTheAir() {
    return g_air.load(std::memory_order_relaxed);
}

bool MouseAims() {
    std::scoped_lock lock{TheShared().mutex};
    return TheShared().captured;
}

void CalibrateGyro() {
    g_calibrate = true;
}

bool CalibratingGyro() {
    return g_calibrate.load() || g_calibrating.load();
}

} // namespace UprisingVr::Aim

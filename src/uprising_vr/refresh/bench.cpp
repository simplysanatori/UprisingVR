// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "common/frame_test_switches.h"
#include "common/frame_way.h"
#include "common/logging/log.h"
#include "core/core.h"
#include "core/core_timing.h"
#include "core/frontend/framebuffer_layout.h"
#include "core/hle/kernel/process.h"
#include "core/hle/service/hid/hid.h"
#include "core/memory.h"
#include "core/perf_stats.h"
#include "uprising_vr/refresh/bench.h"
#include "video_core/gpu.h"
#include "video_core/renderer_base.h"

namespace UprisingVr::Refresh {

namespace {

constexpr const char* kSwitch = "AZAHARFRAME_UPRISING_BENCH";

struct Watch {
    std::string name;
    std::vector<uint32_t> chain;
    char type;
};
struct Input {
    double at;
    Service::HID::Module::InputOverride input;
};
struct Bits {
    uint32_t at, mask;
};
struct Refill {
    std::vector<uint32_t> chain;
    float low, value;
};
struct Dump {
    double at;
    std::string file;
};
/// Emulation thread only.
struct Plan {
    std::vector<Watch> watches;
    std::vector<Input> inputs;
    std::vector<Dump> dumps;
    std::vector<Bits> bits;
    std::vector<Refill> refills;
    double load_at = -1.0;
    uint32_t load_slot = 0;
    double end = 0.0, film_every = 0.0, film_next = 0.0;
    std::FILE* film = nullptr;
    std::FILE* out = nullptr;
    std::size_t input = 0, dump = 0;
    uint32_t loads = 0;
    bool read = false, running = false, done = false;
    int64_t start = 0;
    uint64_t idle = 0;
    std::chrono::steady_clock::time_point host;
};
Plan g;

void ReadPlan(const std::string& file) {
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string what;
        s >> what;
        if (what == "out") {
            std::string name;
            s >> name;
            g.out = std::fopen(name.c_str(), "wb");
        } else if (what == "watch") {
            Watch w;
            std::string chain, part;
            s >> w.name >> chain >> w.type;
            std::istringstream parts(chain);
            while (std::getline(parts, part, '>')) {
                w.chain.push_back(static_cast<uint32_t>(std::stoul(part, nullptr, 16)));
            }
            g.watches.push_back(std::move(w));
        } else if (what == "in") {
            Input i{};
            int cx = 0, cy = 0, tx = -1, ty = -1;
            s >> i.at >> std::hex >> i.input.buttons >> std::dec >> cx >> cy;
            i.input.circle_pad_set = true;
            i.input.circle_pad_x = static_cast<s16>(cx);
            i.input.circle_pad_y = static_cast<s16>(cy);
            if (s >> tx >> ty) {
                i.input.touch_pressed = true;
                i.input.touch_x = static_cast<u16>(tx);
                i.input.touch_y = static_cast<u16>(ty);
            }
            g.inputs.push_back(i);
        } else if (what == "dump") {
            Dump d;
            s >> d.at >> d.file;
            g.dumps.push_back(d);
        } else if (what == "film") {
            std::string name;
            s >> g.film_every >> name;
            g.film = std::fopen(name.c_str(), "wb");
        } else if (what == "load") {
            s >> g.load_at >> g.load_slot;
        } else if (what == "bits") {
            Bits b{};
            s >> std::hex >> b.at >> b.mask;
            g.bits.push_back(b);
        } else if (what == "refill") {
            Refill f{};
            std::string chain, part;
            s >> chain >> f.low >> f.value;
            std::istringstream parts(chain);
            while (std::getline(parts, part, '>')) {
                f.chain.push_back(static_cast<uint32_t>(std::stoul(part, nullptr, 16)));
            }
            g.refills.push_back(std::move(f));
        } else if (what == "end") {
            s >> g.end;
        }
    }
}

/// The time, then both screens at half their size, grey: 200 x 240 bytes.
void Film(Core::System& system, double t) {
    auto& renderer = system.GPU().Renderer();
    if (renderer.IsScreenshotPending()) {
        return; // the one before isn't drawn yet
    }
    const auto layout = Layout::FrameLayoutFromResolutionScale(1, false);
    auto pixels = std::make_shared<std::vector<u8>>(std::size_t{layout.width} * layout.height * 4);
    renderer.RequestScreenshot(
        pixels->data(),
        [pixels, layout, t](bool invert_y) {
            if (!g.film) {
                return;
            }
            std::vector<u8> grey;
            for (u32 y = 0; y + 1 < layout.height; y += 2) {
                const u32 from = invert_y ? layout.height - 1 - y : y;
                for (u32 x = 0; x + 1 < layout.width; x += 2) {
                    const u8* p = pixels->data() + (std::size_t{from} * layout.width + x) * 4;
                    grey.push_back(static_cast<u8>((p[0] + 2 * p[1] + p[2]) / 4));
                }
            }
            const uint32_t size[2] = {layout.width / 2, layout.height / 2};
            std::fwrite(&t, sizeof(t), 1, g.film);
            std::fwrite(size, sizeof(size), 1, g.film);
            std::fwrite(grey.data(), 1, grey.size(), g.film);
        },
        layout);
}

} // namespace

void Bench(Core::System& system, const Kernel::Process& process) {
    if (!g.read) {
        g.read = true;
        if (const auto file = Common::FrameTestSwitches::Value(kSwitch)) {
            ReadPlan(*file);
        }
        g.done = !g.out;
    }
    if (g.done) {
        return;
    }
    Memory::MemorySystem& memory = system.Memory();
    if (g.load_at >= 0.0) {
        const auto now = std::chrono::steady_clock::now();
        if (g.host == std::chrono::steady_clock::time_point{}) {
            g.host = now;
        }
        if (std::chrono::duration<double>(now - g.host).count() >= g.load_at &&
            system.TakesRequest()) {
            g.load_at = -1.0;
            const bool sent = system.SendSignal(Core::System::Signal::LoadAnyway, g.load_slot);
            LOG_INFO(Frontend, "refresh bench: load slot {}: {}", g.load_slot, sent);
        }
    }
    for (const Bits& b : g.bits) {
        if (memory.IsValidVirtualAddress(process, b.at)) {
            const uint32_t was = memory.Read32(process, b.at), is = was | b.mask;
            if (is != was) {
                memory.WriteBlock(process, b.at, &is, sizeof(is));
            }
        }
    }
    for (const Refill& f : g.refills) {
        uint32_t at = 0;
        bool ok = true;
        for (std::size_t i = 0; i < f.chain.size() && ok; ++i) {
            at = (i ? memory.Read32(process, at) : 0) + f.chain[i];
            ok = memory.IsValidVirtualAddress(process, at);
        }
        if (ok) {
            const float v = std::bit_cast<float>(memory.Read32(process, at));
            if (v > 0.0f && v < f.low) {
                memory.WriteBlock(process, at, &f.value, sizeof(f.value));
            }
        }
    }
    Core::Timing& timing = system.CoreTiming();
    const int64_t ticks = timing.GetGlobalTicks();
    if (!g.running) {
        if (Common::FrameWay::LoadsSeen() == 0) {
            return;
        }
        g.running = true;
        g.start = ticks;
        g.host = std::chrono::steady_clock::now();
        g.idle = timing.GetTimer(0)->GetTotalIdleTicks();
        std::fprintf(g.out, "t\tticks\twork_us\tidle");
        for (const Watch& w : g.watches) {
            std::fprintf(g.out, "\t%s", w.name.c_str());
        }
        std::fprintf(g.out, "\n");
    }
    const double t = static_cast<double>(ticks - g.start) / BASE_CLOCK_RATE_ARM11;
    const uint64_t idle = timing.GetTimer(0)->GetTotalIdleTicks();
    std::fprintf(g.out, "%.6f\t%lld\t%lld\t%llu", t, static_cast<long long>(ticks - g.start),
                 static_cast<long long>(system.frame_limiter.LastIntervalWork().count()),
                 static_cast<unsigned long long>(idle - g.idle));
    g.idle = idle;
    for (const Watch& w : g.watches) {
        uint32_t at = 0;
        bool ok = true;
        for (std::size_t i = 0; i < w.chain.size() && ok; ++i) {
            if (i != 0) {
                at = memory.Read32(process, at);
            }
            at += w.chain[i];
            ok = memory.IsValidVirtualAddress(process, at);
        }
        if (!ok) {
            std::fprintf(g.out, "\t-");
        } else if (w.type == 'f') {
            std::fprintf(g.out, "\t%.9g", std::bit_cast<float>(memory.Read32(process, at)));
        } else if (w.type == 'b') {
            std::fprintf(g.out, "\t%u", memory.Read8(process, at));
        } else if (w.type == 'h') {
            std::fprintf(g.out, "\t%x", memory.Read32(process, at));
        } else {
            std::fprintf(g.out, "\t%u", memory.Read32(process, at));
        }
    }
    std::fprintf(g.out, "\n");
    // A hair early, so that both rates act at the same VBlank.
    while (g.input < g.inputs.size() && t >= g.inputs[g.input].at - 0.0005) {
        if (const auto hid = Service::HID::GetModule(system)) {
            hid->SetInputOverride(g.inputs[g.input].input);
        }
        ++g.input;
    }
    while (g.dump < g.dumps.size() && t >= g.dumps[g.dump].at - 0.0005) {
        if (std::FILE* f = std::fopen(g.dumps[g.dump].file.c_str(), "wb")) {
            std::vector<uint8_t> page(0x1000);
            for (uint64_t a = 0x00100000; a < 0x40000000; a += page.size()) {
                const auto at = static_cast<uint32_t>(a);
                if (memory.IsValidVirtualAddress(process, at)) {
                    memory.ReadBlock(process, at, page.data(), page.size());
                    std::fwrite(&at, 4, 1, f);
                    std::fwrite(page.data(), 1, page.size(), f);
                }
            }
            std::fclose(f);
        }
        ++g.dump;
    }
    if (g.film && t >= g.film_next - 0.0005) {
        g.film_next += g.film_every;
        Film(system, t);
    }
    if (t >= g.end) {
        LOG_INFO(Frontend, "refresh bench: done, {:.3f} s of the game in {:.3f} s", t,
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - g.host).count());
        g.done = true;
        g.running = false;
        std::fclose(g.out);
        if (g.film) {
            std::fflush(g.film);
        }
    }
}

} // namespace UprisingVr::Refresh

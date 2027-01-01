// Copyright Azahar for Frame contributors
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

// AzaharFrame savemem: RasterizerCache::ClearAll, which every save state calls (System::serialize,
// gpu->ClearAll(true)), must free the surfaces it drops. It used to clear only the page table, so
// each save left the game's whole working set of textures and render targets behind, alive (with
// their GPU images) until the cache was destroyed, and the game made them all again: on the Frame
// the memory grew by hundreds of MB with every quick save. The cache is driven here with a fake
// runtime whose surfaces count themselves.

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>
#include "common/scope_exit.h"
#include "common/settings.h"
#include "common/vector_math.h"
#include "core/core.h"
#include "core/frontend/emu_window.h"
#include "core/frontend/image_interface.h"
#include "core/memory.h"
#include "tests/video_core/custom_tex_access.h"
#include "video_core/custom_textures/custom_tex_manager.h"
#include "video_core/custom_textures/material.h"
#include "video_core/pica/regs_internal.h"
#include "video_core/rasterizer_cache/framebuffer_base.h"
#include "video_core/rasterizer_cache/rasterizer_cache.h"
#include "video_core/rasterizer_cache/sampler_params.h"
#include "video_core/rasterizer_cache/surface_base.h"
#include "video_core/rasterizer_cache/utils.h"
#include "video_core/renderer_base.h"

namespace {

using namespace VideoCore;

struct FakeRuntime;

/// A surface that counts how many exist (its "GPU image").
struct FakeSurface : SurfaceBase {
    static inline int live = 0;
    FakeSurface(FakeRuntime&, const SurfaceParams& params, const SurfaceFlagBits& flags = {})
        : SurfaceBase(params, flags) {
        live++;
    }
    FakeSurface(FakeRuntime&, const SurfaceBase& surface, const Material* mat)
        : SurfaceBase(surface) {
        custom_format = mat->format;
        material = mat;
        live++;
    }
    FakeSurface(FakeSurface&& other) noexcept : SurfaceBase(std::move(other)) {
        live++;
    }
    FakeSurface& operator=(FakeSurface&&) noexcept = default;
    FakeSurface(const FakeSurface&) = delete;
    FakeSurface& operator=(const FakeSurface&) = delete;
    ~FakeSurface() {
        live--;
    }
    u32 GetWidth() const noexcept {
        return width;
    }
    u32 GetHeight() const noexcept {
        return height;
    }
    u32 GetResScale() const noexcept {
        return res_scale;
    }
    void Upload(const BufferTextureCopy&, const StagingData&) {}
    static inline std::vector<u8> custom_pixels; ///< the last upload's
    void UploadCustom(const Material* mat, u32) {
        custom_pixels = mat->textures[0]->data;
    }
    void Download(const BufferTextureCopy&, const StagingData&) {}
    void ScaleUp(u32 new_scale, u8 = 1) {
        res_scale = new_scale;
    }
    u32 GetInternalBytesPerPixel() const {
        return 4;
    }
};

struct FakeSampler {
    FakeSampler(FakeRuntime&, const SamplerParams&) {}
};

struct FakeFramebuffer : FramebufferParams {
    FakeFramebuffer(FakeRuntime&, const FramebufferParams& params, FakeSurface*, FakeSurface*)
        : FramebufferParams(params) {}
    u32 Scale() const {
        return 1;
    }
};

struct FakeRuntime {
    u64 tick = 1;
    std::vector<u8> staging = std::vector<u8>(1 << 20);
    u64 GetResourceTick() {
        return tick;
    }
    u64 GetResourceRecycleTick() {
        return GetResourceFreeTick();
    }
    u64 GetResourceFreeTick() {
        return tick + 1; // every submission done: whatever was sentenced may go
    }
    void Finish() {}
    StagingData FindStaging(u32 size, bool) {
        return StagingData{.size = size,
                           .offset = 0,
                           .mapped = std::span<u8>{staging.data(), std::min<std::size_t>(
                                                                       size, staging.size())}};
    }
    bool Reinterpret(FakeSurface&, FakeSurface&, const TextureCopy&) {
        return true;
    }
    bool ClearTexture(FakeSurface&, const TextureClear&) {
        return true;
    }
    bool CopyTextures(FakeSurface&, FakeSurface&, std::span<const TextureCopy>) {
        return true;
    }
    bool CopyTextures(FakeSurface&, FakeSurface&, const TextureCopy&) {
        return true;
    }
    bool BlitTextures(FakeSurface&, FakeSurface&, const TextureBlit&) {
        return true;
    }
    void GenerateMipmaps(FakeSurface&) {}
    bool NeedsConversion(const FakeSurface&) const {
        return false;
    }
    bool SupportsCustomFormat(CustomPixelFormat) const {
        return true;
    }
};

struct FakeDebugScope {
    template <typename... T>
    FakeDebugScope(FakeRuntime&, Common::Vec4f, fmt::format_string<T...>, T...) {}
    FakeDebugScope(FakeRuntime&, Common::Vec4f, std::string_view) {}
};

struct FakeTraits {
    using Runtime = FakeRuntime;
    using Surface = FakeSurface;
    using Sampler = FakeSampler;
    using Framebuffer = FakeFramebuffer;
    using DebugScope = FakeDebugScope;
};

class FakeWindow final : public Frontend::EmuWindow {
public:
    void PollEvents() override {}
};

class FakeRenderer final : public RendererBase {
public:
    FakeRenderer(Core::System& system, Frontend::EmuWindow& window)
        : RendererBase(system, window, nullptr) {}
    RasterizerInterface* Rasterizer() override {
        return nullptr;
    }
    void SwapBuffers() override {}
    void TryPresent(int, bool) override {}
    void NextFrame() {
        current_frame++;
    }
};

/// A 128x128 RGBA8 render target at `addr` (a tiled colour buffer, as a game's).
SurfaceParams Target(PAddr addr) {
    SurfaceParams p{};
    p.addr = addr;
    p.width = 128;
    p.height = 128;
    p.stride = 128;
    p.is_tiled = true;
    p.texture_type = TextureType::Texture2D;
    p.pixel_format = PixelFormat::RGBA8;
    p.type = SurfaceType::Color;
    p.res_scale = 1;
    p.UpdateParams();
    return p;
}

} // namespace

TEST_CASE("Rasterizer cache: a save's ClearAll frees what it drops", "[video_core][savemem]") {
    Core::System& system = Core::System::GetInstance();
    Memory::MemorySystem memory{system};
    if (!system.GetImageInterface()) {
        system.RegisterImageInterface(std::make_shared<Frontend::ImageInterface>());
    }
    CustomTexManager custom_tex_manager{system};
    FakeRuntime runtime;
    Pica::RegsInternal regs{};
    FakeWindow window;
    FakeRenderer renderer{system, window};
    RasterizerCache<FakeTraits> cache{memory, custom_tex_manager, runtime, regs, renderer};

    const int null_surfaces = FakeSurface::live; // the cache's own null handles
    constexpr int kWorkingSet = 40;              // a game's textures and render targets
    const auto frame = [&] {
        for (int i = 0; i < kWorkingSet; i++) {
            const SurfaceId id = cache.GetSurface(Target(Memory::FCRAM_PADDR + i * 0x10000),
                                                  ScaleMatch::Ignore, false);
            REQUIRE(id);
        }
        runtime.tick++;
        renderer.NextFrame();
        cache.TickFrame();
    };

    frame();
    REQUIRE(FakeSurface::live == null_surfaces + kWorkingSet);
    frame(); // the same surfaces again: found, none made
    REQUIRE(FakeSurface::live == null_surfaces + kWorkingSet);

    // Ten saves in a row, the game playing a few frames between them
    for (int save = 0; save < 10; save++) {
        cache.ClearAll(true);
        for (int f = 0; f < 3; f++) {
            frame();
        }
        INFO("save " << save);
        // Before the fix: kWorkingSet more after each save, never freed
        CHECK(FakeSurface::live == null_surfaces + kWorkingSet);
    }

    // A save with nothing played after it: the dropped surfaces go once the few frames are over
    // that the cache keeps them for (RECYCLE_FRAMES, 9, since Azahar 2127.1.1)
    cache.ClearAll(true);
    for (int f = 0; f < 10; f++) {
        runtime.tick++;
        renderer.NextFrame();
        cache.TickFrame();
    }
    CHECK(FakeSurface::live == null_surfaces);
}

// AzaharFrame savemem: a state load's crash (Kid Icarus, Turnip in vkUpdateDescriptorSets): a
// disabled cube texture unit was bound with GetSampler(NULL_SURFACE_CUBE_ID), sampler 1, which a
// fresh cache (right after the load) does not have: the "handle" came from past the array. The
// renderer now asks for NULL_SAMPLER_ID, and an id that names no sampler gets the null sampler.
TEST_CASE("Rasterizer cache: a sampler id that names no sampler gets the null sampler",
          "[video_core][savemem]") {
    Core::System& system = Core::System::GetInstance();
    Memory::MemorySystem memory{system};
    if (!system.GetImageInterface()) {
        system.RegisterImageInterface(std::make_shared<Frontend::ImageInterface>());
    }
    CustomTexManager custom_tex_manager{system};
    FakeRuntime runtime;
    Pica::RegsInternal regs{};
    FakeWindow window;
    FakeRenderer renderer{system, window};
    RasterizerCache<FakeTraits> cache{memory, custom_tex_manager, runtime, regs, renderer};

    FakeSampler& null_sampler = cache.GetSampler(NULL_SAMPLER_ID);
    // A fresh cache has the null sampler only
    CHECK(&cache.GetSampler(SamplerId{1}) == &null_sampler);
    CHECK(&cache.GetSampler(NULL_SURFACE_CUBE_ID) == &null_sampler);
    CHECK(&cache.GetSampler(SamplerId{4096}) == &null_sampler);
    CHECK(&cache.GetSampler(SamplerId{}) == &null_sampler); // an invalid id too
}

// AzaharVR: custom_textures/painted.h. A painter that makes every picture twice as large and paints
// its first pixel (from the top) with `colour`.
namespace {
int made_ready = 0;
u8 colour = 0;
u32 painted_sheet = 0;
const Painted::Painter kPainter{
    .wants = [](const Painted::Texture& t) { return t.addr == painted_sheet; },
    .knows = [](const Painted::Texture&, const Painted::Picture&) { return true; },
    .ready =
        [](const Painted::Texture&, Painted::Picture& p) {
            made_ready++;
            Painted::Picture large{p.width * 2, p.height * 2, {}};
            large.rgba.resize(std::size_t{4} * large.width * large.height);
            for (u32 y = 0; y < large.height; y++) {
                for (u32 x = 0; x < large.width; x++) {
                    std::copy_n(p.rgba.begin() + (y / 2 * p.width + x / 2) * 4, 4,
                                large.rgba.begin() + (y * large.width + x) * 4);
                }
            }
            p = std::move(large);
        },
    .paint =
        [](const Painted::Texture&, const Painted::Picture&, Painted::Picture& p) {
            std::fill_n(p.rgba.begin(), 4, colour);
            return true;
        },
};
} // namespace

TEST_CASE("Rasterizer cache: a painted texture, painted again, partly new, with the pack switched",
          "[video_core][painted]") {
    Core::System& system = Core::System::GetInstance();
    Memory::MemorySystem memory{system};
    if (!system.GetImageInterface()) {
        system.RegisterImageInterface(std::make_shared<Frontend::ImageInterface>());
    }
    const bool packs_before = Settings::values.custom_textures.GetValue();
    Settings::values.custom_textures = true; // no pack is there
    SCOPE_EXIT({
        Settings::values.custom_textures = packs_before;
        Painted::g_painter = nullptr;
    });
    CustomTexManager custom_tex_manager{system};
    FakeRuntime runtime;
    Pica::RegsInternal regs{};
    FakeWindow window;
    FakeRenderer renderer{system, window};
    RasterizerCache<FakeTraits> cache{memory, custom_tex_manager, runtime, regs, renderer};

    const SurfaceParams sheet = Target(Memory::FCRAM_PADDR);
    painted_sheet = sheet.addr;
    u8* const bytes = memory.GetPhysicalPointer(sheet.addr);
    std::fill_n(bytes, sheet.size, u8{0x11});
    made_ready = 0;
    colour = 0xA0;
    Painted::g_painter = &kPainter;
    const auto show = [&] {
        FakeSurface::custom_pixels.clear();
        cache.TickFrame();
        const SurfaceId id = cache.GetSurface(sheet, ScaleMatch::Ignore, true);
        REQUIRE(id);
        return cache.GetSurface(id).IsCustom();
    };
    // Rows are uploaded from the bottom: the first from the top is the last.
    const auto pixel = [](u32 x, u32 y) {
        return FakeSurface::custom_pixels.at(((255 - y) * std::size_t{256} + x) * 4);
    };

    REQUIRE(show());
    REQUIRE(FakeSurface::custom_pixels.size() == 256 * 256 * 4);
    CHECK(pixel(0, 0) == 0xA0);
    CHECK(pixel(1, 0) == 0x11);
    CHECK(made_ready == 1);

    // Other buttons: painted again, the large picture isn't made again
    colour = 0xB0;
    Painted::g_again++;
    REQUIRE(show());
    CHECK(pixel(0, 0) == 0xB0);
    CHECK(made_ready == 1);

    // The last tile alone is new (the bottom right one): it shows, and the painted one stays
    std::fill_n(bytes + sheet.size - 256, 256, u8{0x22});
    cache.InvalidateRegion(sheet.addr + sheet.size - 256, 256);
    REQUIRE(show());
    CHECK(pixel(0, 0) == 0xB0);
    CHECK(pixel(255, 255) == 0x22);
    CHECK(pixel(0, 255) == 0x11);
    CHECK(made_ready == 2);

    // The packs are switched off: what was painted may have been the pack's, so it's made again
    Settings::values.custom_textures = false;
    REQUIRE(show());
    CHECK(pixel(0, 0) == 0xB0);
    CHECK(made_ready == 3);

    // No painter: the game's own
    Painted::g_painter = nullptr;
    CHECK_FALSE(show());
    CHECK(FakeSurface::custom_pixels.empty());
}

// AzaharVR: a pack's file is read and painted on by a worker (Painter::later).
namespace {

/// Holds the worker inside `paint` until it's opened.
struct Gate {
    std::promise<void> open;
    std::shared_future<void> opened{open.get_future()};
};
std::shared_ptr<Gate> gate;
std::atomic<int> being_painted{0};

const Painted::Painter kLaterPainter{
    .wants = kPainter.wants,
    .knows = kPainter.knows,
    .ready = [](const Painted::Texture&, Painted::Picture&) {},
    .paint = kPainter.paint,
    .later = [](const Painted::Texture&,
                const Painted::Picture& game) -> std::function<bool(Painted::Picture&)> {
        REQUIRE(game.rgba.size() == 128 * 128 * 4);
        return [with = colour, held = gate](Painted::Picture& p) {
            being_painted++;
            held->opened.wait();
            std::fill_n(p.rgba.begin(), 4, with);
            return true;
        };
    },
};

/// A 128x128 texture of 0x11 in the game, 256x256 of 0x55 in the pack's PNG.
struct PackedSheet {
    Core::System& system = Core::System::GetInstance();
    Memory::MemorySystem memory{system};
    const bool packs_before = Settings::values.custom_textures.GetValue();
    const std::string file =
        (std::filesystem::temp_directory_path() / "azaharvr-painted-later.png").string();
    std::unique_ptr<CustomTexture> texture;
    std::unique_ptr<CustomTexManager> manager;
    FakeRuntime runtime;
    Pica::RegsInternal regs{};
    FakeWindow window;
    std::unique_ptr<FakeRenderer> renderer;
    std::unique_ptr<RasterizerCache<FakeTraits>> cache;
    const SurfaceParams sheet = Target(Memory::FCRAM_PADDR);

    PackedSheet() {
        if (!system.GetImageInterface()) {
            system.RegisterImageInterface(std::make_shared<Frontend::ImageInterface>());
        }
        Frontend::ImageInterface& images = *system.GetImageInterface();
        const std::vector<u8> pixels(256 * 256 * 4, 0x55);
        REQUIRE(images.EncodePNG(file, 256, 256, pixels));
        u8* const bytes = memory.GetPhysicalPointer(sheet.addr);
        std::fill_n(bytes, sheet.size, u8{0x11});
        painted_sheet = sheet.addr;

        Settings::values.custom_textures = true;
        manager = std::make_unique<CustomTexManager>(system);
        CustomTexManagerTestAccess::Setup(*manager, true, true);
        texture = std::make_unique<CustomTexture>(images);
        texture->path = file;
        texture->file_format = CustomFileFormat::PNG;
        texture->type = MapType::Color;
        const u64 hash = CustomTexManager::NewHash({bytes, sheet.size});
        texture->hashes = {hash};
        CustomTexManagerTestAccess::Add(*manager, hash).AddMapTexture(texture.get());
        manager->QueueWork([] {}); // the threads are there, as after a pack was found
        renderer = std::make_unique<FakeRenderer>(system, window);
        cache = std::make_unique<RasterizerCache<FakeTraits>>(memory, *manager, runtime, regs,
                                                              *renderer);
        gate = std::make_shared<Gate>();
        being_painted = 0;
        colour = 0xA0;
        Painted::g_painter = &kLaterPainter;
        FakeSurface::custom_pixels.clear();
    }
    ~PackedSheet() {
        Painted::g_painter = nullptr;
        cache.reset();
        manager.reset();
        gate.reset();
        Settings::values.custom_textures = packs_before;
        std::filesystem::remove(file);
    }

    /// A frame of the game's with the sheet in it. The first pixel from the top of what was
    /// uploaded last; 0: the game's own shows.
    int Frame() {
        cache->TickFrame();
        const SurfaceId id = cache->GetSurface(sheet, ScaleMatch::Ignore, true);
        REQUIRE(id);
        const auto& pixels = FakeSurface::custom_pixels;
        if (!cache->GetSurface(id).IsCustom() || pixels.empty()) {
            return 0;
        }
        const std::size_t width = pixels.size() == 256 * 256 * 4 ? 256 : 128;
        return pixels.at((width - 1) * width * 4);
    }
    /// Frames until `done`, ten seconds at most.
    template <typename Func>
    bool Until(Func&& done) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!done()) {
            if (std::chrono::steady_clock::now() > end) {
                return false;
            }
            std::this_thread::yield();
        }
        return true;
    }
};

} // namespace

TEST_CASE("Rasterizer cache: a pack's sheet is painted on by a worker", "[video_core][painted]") {
    PackedSheet s;
    // Until it's painted: what shows without a painter, the pack's picture as soon as it's there.
    CHECK(s.Frame() == 0);
    REQUIRE(s.Until([&] { return being_painted == 1; }));
    REQUIRE(s.Until([&] { return s.Frame() == 0x55; }));
    CHECK(s.Frame() == 0x55);
    CHECK(being_painted == 1); // asked once, however often it's loaded
    s.cache->ClearAll(true);   // a state is loaded meanwhile
    REQUIRE(s.Until([&] { return s.Frame() == 0x55; }));
    CHECK(being_painted == 1);

    gate->open.set_value();
    REQUIRE(s.Until([&] { return s.Frame() == 0xA0; }));
    CHECK(FakeSurface::custom_pixels.size() == 256 * 256 * 4);
    CHECK(FakeSurface::custom_pixels.front() == 0x55);

    // Other buttons now: at once, the file isn't read again.
    colour = 0xB0;
    Painted::g_again++;
    CHECK(s.Frame() == 0xB0);
    CHECK(being_painted == 1);
}

TEST_CASE("Rasterizer cache: what a worker painted too late isn't shown", "[video_core][painted]") {
    PackedSheet s;
    s.Frame();
    REQUIRE(s.Until([&] { return being_painted == 1; }));
    const auto first = gate;

    SECTION("other buttons") {
        colour = 0xB0;
        Painted::g_again++;
        s.cache->TickFrame(); // no frame yet, so nothing new is asked for
        first->open.set_value();
        REQUIRE(s.Until([&] { return !s.manager->Loading(); }));
        gate = std::make_shared<Gate>();
        REQUIRE(s.Until([&] {
            const int shown = s.Frame();
            CHECK(shown != 0xA0);
            return being_painted == 2 && shown == 0x55;
        }));
        for (int i = 0; i < 5; i++) {
            CHECK(s.Frame() == 0x55);
        }
        gate->open.set_value();
        REQUIRE(s.Until([&] {
            const int shown = s.Frame();
            CHECK(shown != 0xA0);
            return shown == 0xB0;
        }));
        CHECK(being_painted == 2);
    }
    SECTION("no painter any more") {
        Painted::g_painter = nullptr;
        s.cache->TickFrame();
        first->open.set_value();
        REQUIRE(s.Until([&] { return !s.manager->Loading(); }));
        REQUIRE(s.Until([&] { return s.Frame() == 0x55; }));
        for (int i = 0; i < 5; i++) {
            CHECK(s.Frame() == 0x55);
        }
    }
    SECTION("the pack is switched off") {
        first->open.set_value();
        Settings::values.custom_textures = false;
        colour = 0xB0;
        REQUIRE(s.Until([&] { return s.Frame() == 0xB0; }));
        // The game's own picture, painted on here
        CHECK(FakeSurface::custom_pixels.size() == 128 * 128 * 4);
        CHECK(FakeSurface::custom_pixels.front() == 0x11);
    }
    SECTION("the game is closed") {
        s.cache.reset(); // as Core::System::Shutdown does it: the renderer first
        first->open.set_value();
        s.manager.reset();
    }
    SECTION("the game is closed, and the worker is done first") {
        first->open.set_value();
        REQUIRE(s.Until([&] { return !s.manager->Loading(); }));
        s.cache.reset();
        s.manager.reset();
    }
}

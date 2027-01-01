// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game's shaders before it's played: when, the page, and the lists. Building them needs a GPU
// (shaders/prepare.h).

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <unordered_set>

#include <catch2/catch_test_macros.hpp>
#include <fmt/format.h>

#include "uprising_vr/launcher/start_flow.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/shaders/game_files.h"
#include "uprising_vr/shaders/gently.h"
#include "uprising_vr/shaders/prepared.h"
#include "uprising_vr/shaders/shader_list.h"
#include "video_core/renderer_vulkan/vk_cache_pieces.h"
#include "video_core/renderer_vulkan/vk_shader_reads.h"

using namespace UprisingVr;
using namespace UprisingVr::Shaders;
using Action = StartFlow::Action;
using Page = StartFlow::Page;
using Wish = Prepared::Wish;

namespace {

constexpr u64 kTitles[]{0x0004000000030200, 0x0004000000030100};

struct User {
    User() {
        dir = (std::filesystem::temp_directory_path() /
               fmt::format("uprising-shaders-{}", Platform::ProcessId()))
                  .generic_string() +
              "/";
    }
    ~User() {
        std::filesystem::remove_all(dir);
    }
    std::string dir;
};

struct Fake final : Preparation {
    bool Asks() const override {
        return asks;
    }
    void Answer(bool yes) override {
        answer = yes;
    }
    void Start() override {
        ++starts;
    }
    int Percent() const override {
        return percent;
    }
    bool Finished() const override {
        return finished || (stopped && ++looks > 2);
    }
    void Stop(bool by_skip) override {
        stopped = true;
        skipped = by_skip;
    }
    bool Gone() const override {
        return gone;
    }
    bool asks = true, finished = false, stopped = false, skipped = false, gone = false;
    std::optional<bool> answer;
    int starts = 0, percent = 0;
    mutable int looks = 0;
};

ListFile Made() {
    ListFile list{.title = 5, .files = {".code", "a/b.bin"}};
    list.programs.push_back({.code_hash = 1,
                             .swizzles_hash = 2,
                             .code_len = 9,
                             .swizzles_len = 3,
                             .pieces = {{.offset = 77, .count = 9},
                                        {.file = 1, .swizzles = 1, .stride = 8, .count = 3}}});
    Pica::Shader::Generator::PicaVSConfig vertex;
    vertex.state.program_hash = 1;
    vertex.state.swizzle_hash = 2;
    list.shaders.vertex = {vertex};
    std::array<u8, sizeof(Pica::Shader::FSConfig)> raw{};
    for (u8 i = 0; i < 3; ++i) {
        raw[0] = i;
        list.shaders.fragment.push_back(std::bit_cast<Pica::Shader::FSConfig>(raw));
    }
    for (const auto& config : list.shaders.fragment) {
        Vulkan::StaticPipelineInfo info{};
        info.shader_ids = {vertex.Hash(), config.Hash(), 0};
        list.shaders.pipelines.push_back(info);
        info.shader_ids[0] = 0;
        list.shaders.pipelines.push_back(info);
    }
    return list;
}

template <typename T>
std::string Bytes(const std::vector<T>& all) {
    return {reinterpret_cast<const char*>(all.data()), all.size() * sizeof(T)};
}

} // namespace

TEST_CASE("Shaders: asked once, built once for what's the same", "[shaders]") {
    const User user;
    Prepared state = ReadPrepared(user.dir);
    REQUIRE(state.wish == Wish::Unasked);
    REQUIRE(!Wanted(user.dir));
    REQUIRE(Needed(user.dir, state, "key", true)); // the page asks

    Want(user.dir, true);
    REQUIRE(Wanted(user.dir));
    state = ReadPrepared(user.dir);
    state.vr = "key";
    REQUIRE(WritePrepared(user.dir, state));
    state = ReadPrepared(user.dir);
    REQUIRE(state.wish == Wish::Yes);
    REQUIRE(!Needed(user.dir, state, "key", true));
    REQUIRE(Needed(user.dir, state, "key", false)); // in the window
    REQUIRE(Needed(user.dir, state, "another", true));

    REQUIRE(!Asks(state));
    state.unfinished = true; // it crashed
    WritePrepared(user.dir, state);
    state = ReadPrepared(user.dir);
    REQUIRE(Needed(user.dir, state, "another", true));
    REQUIRE(Asks(state)); // not by itself
    REQUIRE(!Needed(user.dir, state, "key", true));

    Want(user.dir, false);
    state = ReadPrepared(user.dir);
    REQUIRE(state.wish == Wish::No);
    REQUIRE(state.vr == "key");
    REQUIRE(!Needed(user.dir, state, "a third", true));
    Want(user.dir, true); // once more, by the player
    state = ReadPrepared(user.dir);
    REQUIRE(Needed(user.dir, state, "another", true));
    REQUIRE(!Asks(state));

    // As the first builds left it, with SteamVR gone in the middle.
    std::ofstream(user.dir + "config/prepare-shaders.txt") << "wanted=yes\nvr=\nflat=\n";
    REQUIRE(Asks(ReadPrepared(user.dir)));
    std::ofstream(user.dir + "config/prepare-shaders.txt") << "wanted=no\nvr=\nflat=\n";
    REQUIRE(!Asks(ReadPrepared(user.dir)));
}

TEST_CASE("Shaders: rests while the processor is hot", "[shaders]") {
    // Asks again until it may work; the seconds that took. `cools`: degrees a second.
    const auto rest = [](Pace& pace, double worked, float from, float cools) {
        double sum = 0.0;
        for (double wait; sum < 1000.0;) {
            wait = pace.Rest(worked, from - cools * static_cast<float>(sum));
            if (wait <= 0.0) {
                break;
            }
            worked = 0.0;
            sum += wait;
        }
        return sum;
    };
    Pace pace;
    REQUIRE(rest(pace, 1.0, 60.0f, 0.0f) == 0.25); // a fifth of the time even then
    REQUIRE(rest(pace, 1.0, 79.0f, 0.0f) == 0.25);
    REQUIRE(!pace.Hot());
    const double cooling = rest(pace, 1.0, 81.0f, 2.0f); // to 70
    REQUIRE(cooling >= 5.5);
    REQUIRE(cooling < 6.5);
    REQUIRE(!pace.Hot());

    // It stays warm: a pipeline now and then. Too hot: none.
    REQUIRE(rest(pace, 1.0, 81.0f, 0.0f) == Pace::kTrickle);
    REQUIRE(pace.Hot());
    REQUIRE(rest(pace, 1.0, 75.0f, 0.0f) == Pace::kTrickle);
    REQUIRE(rest(pace, 1.0, 89.0f, 0.0f) >= 1000.0);
    REQUIRE(rest(pace, 1.0, 69.0f, 0.0f) == 0.25);

    // No sensor: half of the time.
    REQUIRE(pace.Rest(0.4, std::nullopt) == 0.4);
    REQUIRE(pace.Rest(0.0, std::nullopt) == 0.0);
}

TEST_CASE("Shaders: rests while the headset's pictures are late", "[shaders]") {
    using namespace std::chrono_literals;
    HeadsetWatch::Seen seen;
    HeadsetWatch::Clock::time_point now{1h};
    REQUIRE(!seen.Struggles(now)); // no headset
    seen.Runs(true);
    REQUIRE(!seen.Struggles(now)); // no picture yet
    for (int i = 0; i < 100; ++i) {
        seen.Frame(now += 9ms);
        REQUIRE(!seen.Struggles(now));
    }
    REQUIRE(!seen.Struggles(now + 90ms));
    REQUIRE(seen.Struggles(now + 110ms)); // the next one doesn't come
    seen.Frame(now += 110ms);
    REQUIRE(seen.Struggles(now)); // it settles first
    for (int i = 0; i < 600; ++i) {
        seen.Frame(now += 9ms);
    }
    REQUIRE(!seen.Struggles(now));
    seen.Runs(false); // taken off
    REQUIRE(!seen.Struggles(now + 1h));
    seen.Runs(true);
    seen.Frame(now += 1h);
    REQUIRE(!seen.Struggles(now));
}

TEST_CASE("Shaders: built again when the driver's cache is gone", "[shaders]") {
    const User user;
    std::filesystem::create_directories(user.dir);
    const std::string cache = "driver = 1.bin";
    const auto write = [&](std::size_t size) {
        std::ofstream(user.dir + cache, std::ios::binary) << std::string(size, 'c');
    };
    Prepared state;
    state.wish = Wish::Yes;
    state.vr = "key";
    state.cache = cache;
    state.cache_size = 1000;
    REQUIRE(WritePrepared(user.dir, state));
    state = ReadPrepared(user.dir);
    REQUIRE(state.cache == cache);
    REQUIRE(state.cache_size == 1000);

    REQUIRE(!Done(user.dir, state, "key", true)); // no file
    REQUIRE(Needed(user.dir, state, "key", true));
    write(100); // begun anew by the driver
    REQUIRE(Needed(user.dir, state, "key", true));
    for (const std::size_t size : {990, 1000, 5000}) {
        write(size);
        REQUIRE(Done(user.dir, state, "key", true));
        REQUIRE(!Needed(user.dir, state, "key", true));
    }
    REQUIRE(!Done(user.dir, state, "another driver", true));
    REQUIRE(!Done(user.dir, state, "key", false));
    state.wish = Wish::No;
    REQUIRE(Done(user.dir, state, "key", true)); // still there
}

TEST_CASE("Shaders: what's built so far, in pieces", "[shaders]") {
    namespace Pieces = Vulkan::CachePieces;
    const User user;
    const std::string folder = user.dir + "pieces/key";
    REQUIRE(Pieces::List(folder).empty());
    const Pieces::Piece first{.built = {1, 2, 3}, .cache = std::vector<u8>(3'000'001, 7)};
    const Pieces::Piece second{.built = {4}, .cache = {9, 8}};
    REQUIRE(Pieces::Write(folder, first));
    REQUIRE(Pieces::Write(folder, second));
    const auto all = Pieces::List(folder);
    REQUIRE(all.size() == 2);
    const auto read = Pieces::Read(all[0]);
    REQUIRE(read);
    REQUIRE(read->built == first.built);
    REQUIRE(read->cache == first.cache);
    REQUIRE(Pieces::Read(all[1])->cache == second.cache);

    // Cut short or changed, as a crash or a full drive can leave it.
    std::fstream(all[0], std::ios::in | std::ios::out | std::ios::binary).seekp(2'000'000).put(1);
    REQUIRE(!Pieces::Read(all[0]));
    for (const std::uintmax_t size : {57, 40, 31, 8, 0}) {
        std::filesystem::resize_file(all[1], size);
        REQUIRE(!Pieces::Read(all[1]));
    }
    REQUIRE(!Pieces::Read(folder + "/none"));
    std::ofstream(folder + "/1.piece.tmp") << "a write that a kill ended";
    REQUIRE(Pieces::List(folder).size() == 2);
}

TEST_CASE("Shaders: what the key is made of", "[shaders]") {
    const std::string settings = "[Renderer]\r\nspirv_shader_gen=true\r\n"
                                 "spirv_shader_gen\\default=true\r\n";
    const auto key_of = [](const std::string& global, const std::string& game = "") {
        return KeyFor("list", "gpu", "1.0", global, game, true);
    };
    const std::string key = key_of(settings);
    REQUIRE(key.size() == 32);
    REQUIRE(key == key_of("")); // a first start has no file yet
    REQUIRE(key == key_of(settings + "volume=3\nvolume\\default=false\n"));
    for (const auto& other :
         {KeyFor("other", "gpu", "1.0", settings, "", true),
          KeyFor("list", "new", "1.0", settings, "", true),
          KeyFor("list", "gpu", "1.1", settings, "", true),
          KeyFor("list", "gpu", "1.0", settings, "", false),
          key_of("spirv_shader_gen=false\r\nspirv_shader_gen\\default=false\r\n")}) {
        REQUIRE(other != key);
    }

    // The precision, as the app writes it, by hand, and for the game alone.
    const std::string name = "shaders_fast_precision";
    const std::string precise = key_of(name + "=false\n" + name + "\\default=false\n");
    REQUIRE(precise != key);
    REQUIRE(precise == key_of(name + "=false\n"));
    REQUIRE(precise == key_of("", name + "\\use_global=false\n" + name + "=false\n"));
    REQUIRE(precise == key_of(name + "=false\n", name + "\\use_global=true\n"));
    REQUIRE(key == key_of(name + "=true\n" + name + "\\default=false\n"));
    REQUIRE(key == key_of(name + "=false\n" + name + "\\default=true\n")); // as it's read
    REQUIRE(key == key_of("", name + "=false\n"));
    REQUIRE(key == key_of(name + "=false\n", name + "=true\n" + name + "\\use_global=false\n"));
}

TEST_CASE("Shaders: the page", "[shaders][start]") {
    Fake fake;
    SECTION("asks, builds, and is through") {
        StartFlow flow{fake};
        REQUIRE(flow.Show().page == Page::ShaderOffer);
        REQUIRE(flow.Show().percent == -1);
        REQUIRE(flow.Show().buttons.size() == 2);
        REQUIRE(!flow.Poll());
        REQUIRE(fake.starts == 0);
        flow.Press(Action::Prepare);
        REQUIRE(fake.answer == true);
        REQUIRE(flow.Works());
        REQUIRE(flow.Show().title == "Preparing Shaders · 0%");
        REQUIRE(!flow.Poll());
        REQUIRE(!flow.Poll());
        REQUIRE(fake.starts == 1);
        fake.percent = 42;
        REQUIRE(flow.Show().title == "Preparing Shaders · 42%");
        REQUIRE(flow.Show().percent == 42);
        fake.finished = true;
        REQUIRE(flow.Poll());
        REQUIRE(flow.Finished());
    }
    SECTION("not now") {
        StartFlow flow{fake};
        flow.Press(Action::NotNow);
        REQUIRE(fake.answer == false);
        REQUIRE(fake.starts == 0);
        REQUIRE(flow.Finished());
    }
    SECTION("Skip goes on to the game once it has stopped") {
        fake.asks = false;
        StartFlow flow{fake};
        REQUIRE(flow.Show().page == Page::Preparing);
        flow.Poll();
        REQUIRE(fake.starts == 1);
        flow.Press(Action::Skip);
        REQUIRE(fake.stopped);
        REQUIRE(fake.skipped);
        REQUIRE(flow.Show().buttons.empty());
        while (!flow.Poll()) {
        }
        REQUIRE(flow.Finished());
        REQUIRE(!fake.answer);
    }
    SECTION("a closed window ends the app, not before the work has stopped") {
        fake.asks = false;
        StartFlow flow{fake};
        flow.Poll();
        flow.WindowCloses();
        REQUIRE(fake.stopped);
        REQUIRE(!fake.skipped);
        REQUIRE(fake.Finished());
        REQUIRE(!flow.Finished());
    }
    SECTION("SteamVR quits: the app ends, once the work has stopped") {
        fake.asks = false;
        StartFlow flow{fake};
        flow.Poll();
        fake.gone = true;
        while (!flow.Poll()) {
        }
        REQUIRE(fake.stopped);
        REQUIRE(!fake.skipped);
        REQUIRE(!flow.Works());
        REQUIRE(flow.Quit());
        REQUIRE(!flow.Finished());
    }
}

TEST_CASE("Shader list: written and read", "[shaders]") {
    const ListFile list = Made();
    const auto bytes = WriteList(list);
    std::string why;
    const auto read = ReadList(bytes, why);
    REQUIRE(read);
    REQUIRE(why.empty());
    REQUIRE(read->title == list.title);
    REQUIRE(read->files == list.files);
    REQUIRE(read->programs.size() == 1);
    REQUIRE(Bytes(read->programs[0].pieces) == Bytes(list.programs[0].pieces));
    REQUIRE(Bytes(read->shaders.vertex) == Bytes(list.shaders.vertex));
    REQUIRE(Bytes(read->shaders.fragment) == Bytes(list.shaders.fragment));
    REQUIRE(Bytes(read->shaders.pipelines) == Bytes(list.shaders.pipelines));

    auto other = bytes;
    other[8] ^= 1; // the first config's struct
    REQUIRE(!ReadList(other, why));
    REQUIRE(!why.empty());
    for (std::size_t size = 0; size < bytes.size(); ++size) {
        REQUIRE(!ReadList(std::span{bytes}.first(size), why));
    }

    // Without the game: no program, and nothing that needs one.
    const auto shaders = ForGame(*read, GameFiles{"no such file"});
    REQUIRE(shaders.programs.empty());
    REQUIRE(shaders.vertex.empty());
    REQUIRE(shaders.fragment.size() == 3);
    REQUIRE(shaders.pipelines.size() == 3);
}

TEST_CASE("the inputs a fragment shader reads", "[shaders]") {
    // By the numbers of the SPIR-V specification.
    enum Id : u32 { Void = 1, Float, FnType, FloatFn, InPtr, OutPtr, One, Main, Helper, Pure };
    enum : u32 { Vec4 = 11, Vec4Ptr, A, B, C, D, Out, L0, L1, L2, L3, Alpha, R0, R1, Sum };
    enum : u32 { B0 = Sum + 1, B1, B2, Bound };
    std::vector<u32> code{0x07230203, 0x00010300, 0, Bound, 0};
    const auto op = [&code](u32 number, std::initializer_list<u32> operands) {
        code.push_back((static_cast<u32>(operands.size()) + 1) << 16 | number);
        code.insert(code.end(), operands);
    };
    op(17, {1});                                       // OpCapability Shader
    op(15, {4, Main, 0x6e69616d, 0, A, B, C, D, Out}); // OpEntryPoint Fragment "main"
    for (const auto [id, location] : {std::pair{A, 1u}, {B, 2u}, {C, 3u}, {D, 7u}, {Out, 0u}}) {
        op(71, {id, 30, location}); // OpDecorate Location
    }
    op(19, {Void});
    op(22, {Float, 32});
    op(23, {Vec4, Float, 4});
    op(33, {FnType, Void});
    op(33, {FloatFn, Float});
    op(32, {InPtr, 1, Float});
    op(32, {Vec4Ptr, 1, Vec4});
    op(32, {OutPtr, 3, Float});
    op(43, {Float, One, 0x3f800000});
    op(59, {Vec4Ptr, A, 1});
    for (const u32 id : {B, C, D}) {
        op(59, {InPtr, id, 1}); // OpVariable Input
    }
    op(59, {OutPtr, Out, 3});
    for (const auto [function, input, label, load] :
         {std::array<u32, 4>{Helper, B, B1, L1}, {Pure, C, B2, L2}}) {
        op(54, {Float, function, 0, FloatFn});
        op(248, {label});
        op(61, {Float, load, input});
        op(254, {load}); // OpReturnValue
        op(56, {});
    }
    op(54, {Void, Main, 0, FnType});
    op(248, {B0});
    op(61, {Vec4, L0, A});
    op(81, {Float, Alpha, L0, 3}); // OpCompositeExtract
    op(61, {Float, L3, D});        // loaded for nothing
    op(57, {Float, R0, Helper});
    op(57, {Float, R1, Pure});        // called for nothing
    op(129, {Float, Sum, Alpha, R0}); // OpFAdd
    op(62, {Out, Sum});
    op(253, {});
    op(56, {});
    std::array<u8, 32> read{};
    read[1] = 0b1000;
    read[2] = 0xFF;
    CHECK(Vulkan::ComponentsRead(code) == read);

    // In doubt all of them.
    read.fill(0xFF);
    CHECK(Vulkan::ComponentsRead({}) == read);
    CHECK(Vulkan::ComponentsRead(std::span{code}.first(code.size() - 3)) == read);
    code[0] = 0;
    CHECK(Vulkan::ComponentsRead(code) == read);
}

TEST_CASE("Shader list: the app's fit this program", "[shaders]") {
    REQUIRE(ListFor(1).empty());
    for (const u64 title : kTitles) {
        std::string why;
        const auto list = ReadList(ListFor(title), why);
        INFO(fmt::format("{:016X} {}", title, why));
        REQUIRE(list); // else make them again (shaders/list_tool.cpp)
        REQUIRE(list->title == title);
        REQUIRE(!list->shaders.pipelines.empty());
        std::unordered_set<u64> vertex{0}, fragment, geometry{0};
        for (const auto& config : list->shaders.vertex) {
            REQUIRE(vertex.insert(config.Hash()).second);
        }
        for (const auto& config : list->shaders.fragment) {
            REQUIRE(fragment.insert(config.Hash()).second);
            auto used = config;
            used.LeaveOutUnused();
            REQUIRE(used == config);
        }
        for (const auto& config : list->shaders.geometry) {
            REQUIRE(geometry.insert(config.Hash()).second);
        }
        bool all = true;
        for (const auto& info : list->shaders.pipelines) {
            all = all && vertex.contains(info.shader_ids[0]) &&
                  fragment.contains(info.shader_ids[1]) && geometry.contains(info.shader_ids[2]) &&
                  info.attachments.sample_count == 1;
        }
        REQUIRE(all);
        // UPRISING_TEST_EUR, UPRISING_TEST_USA: the player's games, as launcher.cpp's.
        const char* game =
            std::getenv(title == kTitles[0] ? "UPRISING_TEST_EUR" : "UPRISING_TEST_USA");
        if (game) {
            const auto shaders = ForGame(*list, GameFiles{game});
            REQUIRE(shaders.programs.size() == list->programs.size());
            REQUIRE(shaders.pipelines.size() == list->shaders.pipelines.size());
        }
    }
}

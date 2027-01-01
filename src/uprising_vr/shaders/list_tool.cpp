// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// uprising_vr_shader_list GAME OUT STORE...: makes a list (shader_list.h) for a game from the
// stores of apps that have played (user/shaders/vulkan/transferable, vk_shader_disk_cache.h's
// files). What was seen in the European game is for the American one too and the other way round:
// the vertex programs are the same, only at other places in the files. Prints numbers only, never
// what's in the game. A program that isn't all in the game's files ends it with status 1 and
// nothing is written.

#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <fmt/format.h>

#include "common/file_util.h"
#include "common/zstd_compression.h"
#include "uprising_vr/shaders/game_files.h"
#include "uprising_vr/shaders/shader_list.h"

namespace {

using namespace UprisingVr::Shaders;
using Pica::Shader::FSConfig;
using Pica::Shader::Generator::PicaFixedGSConfig;
using Pica::Shader::Generator::PicaVSConfig;
using Pica::Shader::Generator::UsedProgram;
using Pica::Shader::Generator::VertexProgram;
using Vulkan::StaticPipelineInfo;

// ShaderDiskCache's entries.
enum Type : u16 { kVsConfig = 1, kVsProgram = 2, kFsConfig = 4, kGsConfig = 6, kPipeline = 8 };
struct EntryHeader {
    u8 version;
    u8 flags; ///< 1: zstd
    u16 type;
    u32 size; ///< with this and the footer
    u64 id;
};
constexpr std::size_t kFooter = 16;
struct ProgramEntry {
    u64 version;
    u32 code_len, swizzles_len;
    Pica::ProgramCode code;
    Pica::SwizzleData swizzles;
};

struct Entry {
    u16 type;
    u64 id;
    std::vector<u8> data;

    /// What comes after `skip` bytes.
    template <typename T>
    std::optional<T> As(std::size_t skip) const {
        if (data.size() != skip + sizeof(T)) {
            return std::nullopt;
        }
        std::array<u8, sizeof(T)> raw;
        std::memcpy(raw.data(), data.data() + skip, sizeof(T));
        return std::bit_cast<T>(raw);
    }
};

std::vector<Entry> ReadStore(const std::string& path) {
    std::string raw;
    FileUtil::ReadFileToString(false, path, raw);
    std::vector<Entry> entries;
    for (std::size_t at = 0; at + sizeof(EntryHeader) + kFooter <= raw.size();) {
        EntryHeader header;
        std::memcpy(&header, raw.data() + at, sizeof(header));
        if (header.version != 0x42 || header.size < sizeof(header) + kFooter ||
            header.size > raw.size() - at) {
            std::cerr << path << ": cut short at " << at << "\n";
            break;
        }
        const u8* data = reinterpret_cast<const u8*>(raw.data()) + at + sizeof(header);
        std::vector<u8> bytes(data, data + header.size - sizeof(header) - kFooter);
        if ((header.flags & 1) != 0) {
            bytes = Common::Compression::DecompressDataZSTD(bytes);
        }
        entries.push_back({header.type, header.id, std::move(bytes)});
        at += header.size;
    }
    return entries;
}

/// The words of a program between its first and its last, a zero where anything may be.
struct Wanted {
    std::vector<u32> words;
    u16 first = 0;
    bool swizzles = false;
    ListedProgram* program = nullptr;
    bool found = false;
};

template <typename Words>
void Want(std::vector<Wanted>& all, const Words& words, u32 length, bool swizzles,
          ListedProgram* program) {
    const auto begin = words.begin(), end = words.begin() + length;
    const auto first = std::find_if(begin, end, [](u32 word) { return word != 0; });
    if (first != end) {
        all.push_back({{first, end}, static_cast<u16>(first - begin), swizzles, program});
    }
}

bool IsAt(const Wanted& wanted, const std::vector<u8>& bytes, std::size_t at, u8 stride) {
    if (at + (wanted.words.size() - 1) * stride + sizeof(u32) > bytes.size()) {
        return false;
    }
    for (std::size_t i = 0; i < wanted.words.size(); ++i) {
        u32 word;
        std::memcpy(&word, bytes.data() + at + i * stride, sizeof(word));
        if (wanted.words[i] != 0 && word != wanted.words[i]) {
            return false;
        }
    }
    return true;
}

/// The first place in the game where all of it is, its words next to each other or every other one
/// (in a .shbin a swizzle pattern has a word of its own after it).
void Find(std::vector<Wanted>& all, const GameFiles& game, ListFile& list) {
    for (const std::string& name : game.Names()) {
        const auto left = std::count_if(all.begin(), all.end(),
                                        [](const Wanted& wanted) { return !wanted.found; });
        if (left == 0) {
            return;
        }
        const auto bytes = game.Read(name, 0, game.Size(name).value_or(0));
        if (!bytes) {
            continue;
        }
        for (std::size_t at = 0; at + sizeof(u32) <= bytes->size(); at += sizeof(u32)) {
            u32 word;
            std::memcpy(&word, bytes->data() + at, sizeof(word));
            for (Wanted& wanted : all) {
                if (wanted.found || word != wanted.words.front()) {
                    continue;
                }
                const u8 stride = IsAt(wanted, *bytes, at, 4)   ? 4
                                  : IsAt(wanted, *bytes, at, 8) ? 8
                                                                : 0;
                if (stride == 0) {
                    continue;
                }
                wanted.found = true;
                auto file = std::find(list.files.begin(), list.files.end(), name);
                if (file == list.files.end()) {
                    file = list.files.insert(file, name);
                }
                for (std::size_t i = 0; i < wanted.words.size();) { // without the zeros
                    if (wanted.words[i] == 0) {
                        ++i;
                        continue;
                    }
                    const std::size_t from = i;
                    while (i < wanted.words.size() && wanted.words[i] != 0) {
                        ++i;
                    }
                    wanted.program->pieces.push_back(
                        {.file = static_cast<u16>(file - list.files.begin()),
                         .swizzles = wanted.swizzles,
                         .stride = stride,
                         .offset = static_cast<u32>(at + from * stride),
                         .first = static_cast<u16>(wanted.first + from),
                         .count = static_cast<u16>(i - from)});
                }
            }
        }
    }
}

/// What the stores have, each config and pipeline once.
struct Seen {
    std::map<std::pair<u64, u64>, VertexProgram> programs;
    std::unordered_set<u64> vertex, fragment, geometry{0}, pipelines;
    int configs = 0, entries = 0, left_out = 0;

    void Add(const std::string& folder, u64 title, Vulkan::ShaderList& shaders);
};

void Seen::Add(const std::string& folder, u64 title, Vulkan::ShaderList& shaders) {
    const auto store = [&](const char* kind) {
        return ReadStore(fmt::format("{}/{:016X}_{}.vkch", folder, title, kind));
    };
    // The vertex programs alone (used_program.h), however often other ones were in between.
    std::unordered_map<u64, ProgramEntry> stored;
    std::unordered_map<u64, u64> names{{0, 0}}; // of a config in the store: in the list
    const auto vs = store("vs");
    for (const Entry& entry : vs) {
        if (entry.type == kVsProgram) {
            if (const auto program = entry.As<ProgramEntry>(0)) {
                stored.emplace(entry.id, *program);
            }
        }
    }
    for (const Entry& entry : vs) {
        const auto config = entry.type == kVsConfig ? entry.As<PicaVSConfig>(24) : std::nullopt;
        if (!config) {
            continue;
        }
        ++configs;
        u64 program_id;
        std::memcpy(&program_id, entry.data.data() + 8, sizeof(program_id));
        const auto program = stored.find(program_id);
        if (program == stored.end() || config->Hash() != entry.id) {
            ++left_out;
            continue;
        }
        const VertexProgram used =
            UsedProgram(program->second.code, program->second.swizzles, config->state.main_offset);
        PicaVSConfig named = *config;
        named.state.program_hash = used.CodeHash();
        named.state.swizzle_hash = used.SwizzlesHash();
        programs.emplace(std::pair{named.state.program_hash, named.state.swizzle_hash}, used);
        names.emplace(entry.id, named.Hash());
        if (vertex.insert(named.Hash()).second) {
            shaders.vertex.push_back(named);
        }
    }
    for (const Entry& entry : store("fs")) {
        auto config = entry.type == kFsConfig ? entry.As<FSConfig>(8) : std::nullopt;
        if (config && config->Hash() == entry.id) {
            config->LeaveOutUnused();
            names.emplace(entry.id, config->Hash());
            if (fragment.insert(config->Hash()).second) {
                shaders.fragment.push_back(*config);
            }
        }
    }
    for (const Entry& entry : store("gs")) {
        const auto config = entry.type == kGsConfig ? entry.As<PicaFixedGSConfig>(8) : std::nullopt;
        if (config && config->Hash() == entry.id && geometry.insert(entry.id).second) {
            shaders.geometry.push_back(*config);
        }
    }
    for (const Entry& entry : store("pl")) {
        auto info = entry.type == kPipeline ? entry.As<StaticPipelineInfo>(8) : std::nullopt;
        if (!info) {
            continue;
        }
        ++entries;
        const auto name = names.find(info->shader_ids[0]);
        const auto fragment_name = names.find(info->shader_ids[1]);
        if (name == names.end() || fragment_name == names.end() ||
            !geometry.contains(info->shader_ids[2])) {
            ++left_out;
            continue;
        }
        info->shader_ids[0] = name->second;
        info->shader_ids[1] = fragment_name->second;
        info->attachments.sample_count = 1; // the app puts its own in
        if (pipelines.insert(Common::ComputeStructHash64(*info)).second) {
            shaders.pipelines.push_back(*info);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "uprising_vr_shader_list GAME OUT STORE...\n";
        return 2;
    }
    const GameFiles game{argv[1]};
    if (game.Title() == 0 || game.Names().empty()) {
        std::cerr << "can't read the game\n";
        return 1;
    }
    ListFile list{.title = game.Title()};
    Seen seen;
    for (int i = 3; i < argc; ++i) {
        for (const u64 title : {0x0004000000030200, 0x0004000000030100}) {
            seen.Add(argv[i], title, list.shaders);
        }
    }
    const auto& programs = seen.programs;

    list.programs.reserve(programs.size());
    std::vector<Wanted> wanted;
    for (const auto& [hashes, program] : programs) {
        ListedProgram& listed = list.programs.emplace_back();
        listed.code_hash = hashes.first;
        listed.swizzles_hash = hashes.second;
        listed.code_len = static_cast<u16>(program.code_len);
        listed.swizzles_len = static_cast<u16>(program.swizzles_len);
        Want(wanted, program.code, program.code_len, false, &listed);
        Want(wanted, program.swizzles, program.swizzles_len, true, &listed);
    }
    Find(wanted, game, list);

    std::cout << fmt::format("{:016X}: {} vertex configs from {}, {} fragment, {} geometry, {} "
                             "pipelines from {}, {} left out\n",
                             list.title, list.shaders.vertex.size(), seen.configs,
                             list.shaders.fragment.size(), list.shaders.geometry.size(),
                             list.shaders.pipelines.size(), seen.entries, seen.left_out);
    // What a driver compiles again: some (Turnip) name a shader by all the stages it's used with.
    std::set<std::array<u64, 3>> together;
    std::set<u64> alone;
    for (const auto& info : list.shaders.pipelines) {
        together.insert(info.shader_ids);
        alone.insert(info.shader_ids[1]);
    }
    std::cout << fmt::format("{} fragment shaders used, {} with the stages before them\n",
                             alone.size(), together.size());
    for (const Wanted& one : wanted) {
        std::cout << fmt::format("program {:016X}: {} {} from {}, {}\n", one.program->code_hash,
                                 one.words.size(), one.swizzles ? "patterns" : "instructions",
                                 one.first, one.found ? "found" : "NOT IN THE GAME");
    }
    const auto bytes = WriteList(list);
    std::string why;
    const auto again = ReadList(bytes, why);
    if (!again || ForGame(*again, game).programs.size() != list.programs.size()) {
        std::cerr << "not written: a program doesn't come out of the game whole " << why << "\n";
        return 1;
    }
    FileUtil::IOFile out{argv[2], "wb"};
    if (out.WriteBytes(bytes.data(), bytes.size()) != bytes.size()) {
        std::cerr << "can't write " << argv[2] << "\n";
        return 1;
    }
    std::cout << bytes.size() << " bytes, " << list.programs.size() << " vertex programs in "
              << list.files.size() << " files of the game\n";
    return 0;
}

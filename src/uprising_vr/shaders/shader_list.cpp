// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/shader_list.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

#include "common/logging/log.h"
#include "common/zstd_compression.h"
#include "uprising_vr/shaders/game_files.h"

namespace UprisingVr::Shaders {

namespace {

using Pica::Shader::FSConfig;
using Pica::Shader::Generator::PicaFixedGSConfig;
using Pica::Shader::Generator::PicaGSConfigState;
using Pica::Shader::Generator::PicaVSConfig;
using Pica::Shader::Generator::PicaVSConfigState;
using Pica::Shader::Generator::VertexProgram;
using Vulkan::StaticPipelineInfo;

constexpr u32 kMagic = 0x4C535655; ///< "UVSL"
constexpr u32 kVersion = 1;
constexpr std::size_t kLargest = 64 * 1024 * 1024;

constexpr std::array<u64, 4> StructHashes() {
    return {PicaVSConfigState::StructHash(), FSConfig::StructHash(),
            PicaGSConfigState::StructHash(), StaticPipelineInfo::StructHash()};
}

struct Writer {
    std::vector<u8> bytes;

    template <typename T>
    void Put(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        const u8* at = reinterpret_cast<const u8*>(&value);
        bytes.insert(bytes.end(), at, at + sizeof(T));
    }
    /// The first bytes of all, then the second ones: a tenth of the size once packed.
    template <typename T>
    void PutAll(const std::vector<T>& all) {
        static_assert(std::is_trivially_copyable_v<T>);
        Put(static_cast<u32>(all.size()));
        const u8* at = reinterpret_cast<const u8*>(all.data());
        for (std::size_t byte = 0; byte < sizeof(T); ++byte) {
            for (std::size_t i = 0; i < all.size(); ++i) {
                bytes.push_back(at[i * sizeof(T) + byte]);
            }
        }
    }
};

struct Reader {
    std::span<const u8> bytes;
    bool good = true;

    template <typename T>
    T Take() {
        std::array<u8, sizeof(T)> raw{};
        if (bytes.size() < sizeof(T)) {
            good = false;
        } else {
            std::memcpy(raw.data(), bytes.data(), sizeof(T));
            bytes = bytes.subspan(sizeof(T));
        }
        return std::bit_cast<T>(raw);
    }
    template <typename T>
    std::vector<T> TakeAll() {
        std::vector<T> all;
        const u32 count = Take<u32>();
        if (!good || count > bytes.size() / sizeof(T)) {
            good = false;
            return all;
        }
        all.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            std::array<u8, sizeof(T)> raw;
            for (std::size_t byte = 0; byte < sizeof(T); ++byte) {
                raw[byte] = bytes[byte * count + i];
            }
            all.push_back(std::bit_cast<T>(raw));
        }
        bytes = bytes.subspan(count * sizeof(T));
        return all;
    }
};

/// In the file a pipeline's shaders are their numbers in the list, from 1; 0 is none.
template <typename Config>
std::unordered_map<u64, u64> Numbers(const std::vector<Config>& configs) {
    std::unordered_map<u64, u64> numbers{{0, 0}};
    for (std::size_t i = 0; i < configs.size(); ++i) {
        numbers.emplace(configs[i].Hash(), i + 1);
    }
    return numbers;
}

template <typename Config>
std::vector<u64> Hashes(const std::vector<Config>& configs) {
    std::vector<u64> hashes{0};
    for (const Config& config : configs) {
        hashes.push_back(config.Hash());
    }
    return hashes;
}

bool PutIn(VertexProgram& program, const ListFile& list, const Piece& piece,
           const GameFiles& game) {
    const std::size_t end = std::size_t{piece.first} + piece.count;
    if (piece.file >= list.files.size() || piece.count == 0 || piece.stride < sizeof(u32) ||
        end > program.code.size()) {
        return false;
    }
    const auto bytes = game.Read(list.files[piece.file], piece.offset,
                                 u64{piece.stride} * (piece.count - 1u) + sizeof(u32));
    if (!bytes) {
        return false;
    }
    auto& words = piece.swizzles ? program.swizzles : program.code;
    for (std::size_t i = 0; i < piece.count; ++i) {
        std::memcpy(&words[piece.first + i], bytes->data() + i * piece.stride, sizeof(u32));
    }
    return true;
}

} // namespace

std::vector<u8> WriteList(const ListFile& list) {
    Writer body;
    body.Put(list.title);
    body.Put(static_cast<u32>(list.files.size()));
    for (const std::string& name : list.files) {
        body.Put(static_cast<u32>(name.size()));
        body.bytes.insert(body.bytes.end(), name.begin(), name.end());
    }
    body.Put(static_cast<u32>(list.programs.size()));
    for (const ListedProgram& program : list.programs) {
        body.Put(program.code_hash);
        body.Put(program.swizzles_hash);
        body.Put(program.code_len);
        body.Put(program.swizzles_len);
        body.PutAll(program.pieces);
    }
    const Vulkan::ShaderList& shaders = list.shaders;
    body.PutAll(shaders.vertex);
    body.PutAll(shaders.fragment);
    body.PutAll(shaders.geometry);
    const std::array numbers{Numbers(shaders.vertex), Numbers(shaders.fragment),
                             Numbers(shaders.geometry)};
    std::vector<StaticPipelineInfo> pipelines = shaders.pipelines;
    for (StaticPipelineInfo& info : pipelines) {
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            info.shader_ids[i] = numbers[i].at(info.shader_ids[i]);
        }
    }
    body.PutAll(pipelines);

    Writer file;
    file.Put(kMagic);
    file.Put(kVersion);
    file.Put(StructHashes());
    const auto packed = Common::Compression::CompressDataZSTD(body.bytes, 19);
    file.bytes.insert(file.bytes.end(), packed.begin(), packed.end());
    return std::move(file.bytes);
}

std::optional<ListFile> ReadList(std::span<const u8> bytes, std::string& why) {
    Reader file{bytes};
    if (file.Take<u32>() != kMagic || file.Take<u32>() != kVersion) {
        why = "not a list of this version";
        return std::nullopt;
    }
    if (file.Take<std::array<u64, 4>>() != StructHashes() || !file.good) {
        why = "made for other configs than this program's";
        return std::nullopt;
    }
    why = "damaged";
    if (Common::Compression::GetDecompressedSize(file.bytes) > kLargest) {
        return std::nullopt;
    }
    const std::vector<u8> unpacked = Common::Compression::DecompressDataZSTD(file.bytes);
    Reader body{unpacked};
    ListFile list;
    list.title = body.Take<u64>();
    for (u32 left = body.Take<u32>(); left > 0 && body.good; --left) {
        const u32 size = body.Take<u32>();
        if (size > body.bytes.size()) {
            return std::nullopt;
        }
        list.files.emplace_back(reinterpret_cast<const char*>(body.bytes.data()), size);
        body.bytes = body.bytes.subspan(size);
    }
    for (u32 left = body.Take<u32>(); left > 0 && body.good; --left) {
        ListedProgram program;
        program.code_hash = body.Take<u64>();
        program.swizzles_hash = body.Take<u64>();
        program.code_len = body.Take<u16>();
        program.swizzles_len = body.Take<u16>();
        program.pieces = body.TakeAll<Piece>();
        list.programs.push_back(std::move(program));
    }
    list.shaders.vertex = body.TakeAll<PicaVSConfig>();
    list.shaders.fragment = body.TakeAll<FSConfig>();
    list.shaders.geometry = body.TakeAll<PicaFixedGSConfig>();
    list.shaders.pipelines = body.TakeAll<StaticPipelineInfo>();
    if (!body.good || !body.bytes.empty()) {
        return std::nullopt;
    }
    const std::array hashes{Hashes(list.shaders.vertex), Hashes(list.shaders.fragment),
                            Hashes(list.shaders.geometry)};
    for (StaticPipelineInfo& info : list.shaders.pipelines) {
        for (std::size_t i = 0; i < hashes.size(); ++i) {
            if (info.shader_ids[i] >= hashes[i].size()) {
                return std::nullopt;
            }
            info.shader_ids[i] = hashes[i][info.shader_ids[i]];
        }
    }
    why.clear();
    return list;
}

Vulkan::ShaderList ForGame(ListFile list, const GameFiles& game) {
    Vulkan::ShaderList shaders = std::move(list.shaders);
    for (const ListedProgram& listed : list.programs) {
        VertexProgram program;
        program.code_len = listed.code_len;
        program.swizzles_len = listed.swizzles_len;
        const bool whole =
            listed.code_len <= program.code.size() &&
            listed.swizzles_len <= program.swizzles.size() &&
            std::all_of(listed.pieces.begin(), listed.pieces.end(),
                        [&](const Piece& piece) { return PutIn(program, list, piece, game); });
        if (whole && program.CodeHash() == listed.code_hash &&
            program.SwizzlesHash() == listed.swizzles_hash) {
            shaders.programs.push_back(program);
        } else {
            LOG_WARNING(Frontend, "shaders: vertex program {:016X} isn't in this game",
                        listed.code_hash);
        }
    }
    std::erase_if(shaders.vertex, [&shaders](const PicaVSConfig& config) {
        return std::none_of(shaders.programs.begin(), shaders.programs.end(),
                            [&config](const VertexProgram& program) {
                                return program.CodeHash() == config.state.program_hash &&
                                       program.SwizzlesHash() == config.state.swizzle_hash;
                            });
    });
    const auto kept = Hashes(shaders.vertex);
    const std::unordered_set<u64> vertex(kept.begin(), kept.end());
    std::erase_if(shaders.pipelines, [&vertex](const StaticPipelineInfo& info) {
        return !vertex.contains(info.shader_ids[0]);
    });
    return shaders;
}

} // namespace UprisingVr::Shaders

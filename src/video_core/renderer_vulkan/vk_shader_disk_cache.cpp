// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <algorithm>
#include <chrono>
#include <thread>

#include "common/common_paths.h"
#include "common/file_util.h"
#include "common/scm_rev.h"
#include "common/settings.h"
#include "common/stall_telemetry.h" // AzaharFrame stall
#include "common/static_lru_cache.h"
#include "common/thread.h"
#include "common/zstd_compression.h"
#include "video_core/renderer_vulkan/vk_cache_pieces.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_pipeline_cache.h"
#include "video_core/renderer_vulkan/vk_prepare.h"
#include "video_core/renderer_vulkan/vk_shader_disk_cache.h"
#include "video_core/renderer_vulkan/vk_shader_reads.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"
#include "video_core/shader/generator/glsl_fs_shader_gen.h"
#include "video_core/shader/generator/glsl_shader_gen.h"
#include "video_core/shader/generator/shader_gen.h"
#include "video_core/shader/generator/spv_fs_shader_gen.h"

#define MALFORMED_DISK_CACHE                                                                       \
    do {                                                                                           \
        LOG_ERROR(Render_Vulkan, "Malformed disk shader cache");                                   \
        cleanup_on_error();                                                                        \
        return false;                                                                              \
    } while (0)

// Enable to debug when new cache objects are created.
// #define ENABLE_LOG_NEW_OBJECT

#ifdef ENABLE_LOG_NEW_OBJECT
#define LOG_NEW_OBJECT LOG_DEBUG
#else
#define LOG_NEW_OBJECT(...) ((void)0)
#endif

namespace Vulkan {

using namespace Pica::Shader::Generator;
using namespace Pica::Shader;

/// AzaharVR: for Shader::reads, only where a pipeline asks.
static u32 ReadsOf(const Instance& instance, std::span<const u32> spirv) {
    if (!instance.IsPipelineLibraryUsed()) {
        return ~0u;
    }
    constexpr u8 kRgb = 0b0111, kAlpha = 0b1000;
    const auto components = ComponentsRead(spirv);
    u32 reads = (components[ATTRIBUTE_COLOR] & kRgb) != 0 ? 1u << ATTRIBUTE_COLOR : 0;
    reads |= (components[ATTRIBUTE_COLOR] & kAlpha) != 0 ? kAlphaRead : 0;
    for (u32 input = ATTRIBUTE_TEXCOORD0; input <= ATTRIBUTE_LIGHT_Z; ++input) {
        reads |= components[input] != 0 ? 1u << input : 0;
    }
    return reads;
}

static VideoCore::DiskResourceLoadCallback MakeThrottledCallback(
    VideoCore::DiskResourceLoadCallback original) {

    if (!original)
        return nullptr;

    auto last_call = std::chrono::steady_clock::now() - std::chrono::milliseconds(10);

    return [original, last_call](VideoCore::LoadCallbackStage stage, std::size_t current,
                                 std::size_t total, const std::string& name) mutable {
        const auto now = std::chrono::steady_clock::now();
        if (now - last_call >= std::chrono::milliseconds(10)) {
            last_call = now;
            original(stage, current, total, name);
        }
    };
}

void ShaderDiskCache::Init(const std::atomic_bool& stop_loading,
                           const VideoCore::DiskResourceLoadCallback& callback) {

    if (!Settings::values.use_disk_shader_cache)
        return;

    auto new_callback = MakeThrottledCallback(callback);

    if (!stop_loading && !InitVSCache(stop_loading, new_callback)) {
        RecreateCache(vs_cache, CacheFileType::VS_CACHE);
    }
    if (!stop_loading && !InitFSCache(stop_loading, new_callback)) {
        RecreateCache(fs_cache, CacheFileType::FS_CACHE);
    }
    if (!stop_loading && !InitGSCache(stop_loading, new_callback)) {
        RecreateCache(gs_cache, CacheFileType::GS_CACHE);
    }
    if (!stop_loading && !InitPLCache(stop_loading, new_callback)) {
        RecreateCache(pl_cache, CacheFileType::PL_CACHE);
    }
}

std::optional<std::pair<u64, Shader* const>> ShaderDiskCache::UseProgrammableVertexShader(
    const Pica::RegsInternal& regs, Pica::ShaderSetup& setup, const VertexLayout& layout) {

    PicaVSConfig config{regs, setup};

    // Transfer vertex attributes to the VS config
    config.state.used_input_vertex_attributes = layout.attribute_count;
    for (u32 i = 0; i < layout.attribute_count; i++) {
        auto& dst = config.state.input_vertex_attributes[i];
        const auto& src = layout.attributes[i];

        dst.location = src.location;
        dst.type = static_cast<u8>(src.type.Value());
        dst.size = src.size;
    }

    auto config_hash = config.Hash();
    std::unique_ptr<Pica::ShaderSetup> used;
    if (g_names_by_use.load(std::memory_order_relaxed)) { // AzaharVR
        const auto [name, new_name] = used_names.try_emplace(config_hash);
        if (new_name) {
            NameByUsedProgram(config, setup, used);
            name->second = config.Hash();
        }
        config_hash = name->second;
    }

    if (const auto it = programmable_vertex_map.find(config_hash);
        it != programmable_vertex_map.end()) {
        return std::make_pair(config_hash, it->second);
    }

    bool new_program = false;
    Shader* const shader = VertexShaderFor(used ? *used : setup, config, config_hash, new_program);
    if (!shader) {
        return {};
    }
    if (new_program) {
        parent.shader_workers.QueueWork([shader] { shader->RunWork(); });
    }
    return std::make_pair(config_hash, shader);
}

Shader* ShaderDiskCache::VertexShaderFor(const Pica::ShaderSetup& setup, const PicaVSConfig& config,
                                         u64 config_hash, bool& is_new) {
    is_new = false;
    const auto [iter_config, new_config] = programmable_vertex_map.try_emplace(config_hash);
    if (new_config) {

        LOG_NEW_OBJECT(Render_Vulkan, "New VS config {:016X}", config_hash);

        ExtraVSConfig extra_config = parent.CalcExtraConfig(config);

        auto program =
            Common::HashableString(GLSL::GenerateVertexShader(setup, config, extra_config));

        if (program.empty()) {
            LOG_ERROR(Render_Vulkan, "Failed to retrieve programmable vertex shader");
            programmable_vertex_map.erase(config_hash);
            return nullptr;
        }

        const u64 spirv_id = program.Hash();

        auto [iter_prog, new_program] =
            programmable_vertex_cache.try_emplace(spirv_id, parent.instance);
        auto& shader = iter_prog->second;

        if (new_program) {
            LOG_NEW_OBJECT(Render_Vulkan, "New VS SPIRV {:016X}", spirv_id);

            shader.program = std::move(program);
            const vk::Device device = parent.instance.GetDevice();
            Common::NoteShaderBuildQueued(); // AzaharFrame stall
            shader.SetWork([device, &shader, this, spirv_id] {
                auto spirv = CompileGLSL(shader.program, vk::ShaderStageFlagBits::eVertex);
                AppendVSSPIRV(vs_cache, spirv, spirv_id);
                shader.program.clear();
                shader.module = CompileSPV(spirv, device);
                shader.MarkDone();
                Common::NoteShaderBuildDone();
            });
            is_new = true;
        }

        AppendVSConfigProgram(vs_cache, config, setup, config_hash, spirv_id);

        iter_config->second = &shader;
    }
    return iter_config->second;
}

std::optional<std::pair<u64, Shader* const>> ShaderDiskCache::UseFragmentShader(
    const Pica::RegsInternal& regs, const Pica::Shader::UserConfig& user,
    const Pica::Shader::FragmentSavings& savings) {

    FSConfig fs_config{regs};
    fs_config.framebuffer.depth_from_viewport.Assign(savings.depth_from_viewport);
    if (savings.skip_black_lights) {
        fs_config.lighting.NoteBlack(regs.lighting);
    }
    if (savings.color_unused) {
        fs_config.KeepDepthOnly();
    }
    if (g_names_by_use.load(std::memory_order_relaxed)) { // AzaharVR
        fs_config.LeaveOutUnused();
    }
    const auto fs_config_hash = fs_config.Hash();
    bool new_shader = false;
    Shader& shader = FragmentShaderFor(fs_config, user, fs_config_hash, new_shader, fs_cache);
    if (new_shader) {
        parent.shader_workers.QueueWork([&shader] { shader.RunWork(); });
    }
    return std::make_pair(fs_config_hash, &shader);
}

Shader& ShaderDiskCache::FragmentShaderFor(const FSConfig& fs_config, const UserConfig& user,
                                           u64 fs_config_hash, bool& is_new, CacheFile& file) {
    const auto [it, new_shader] = fragment_shaders.try_emplace(fs_config_hash, parent.instance);
    auto& shader = it->second;
    is_new = new_shader;

    if (new_shader) {
        LOG_NEW_OBJECT(Render_Vulkan, "New FS config {:016X}", fs_config_hash);

        Common::NoteShaderBuildQueued(); // AzaharFrame stall
        shader.SetWork([fs_config, user, this, &shader, fs_config_hash, &file]() {
            std::vector<u32> spirv;
            const bool use_spirv = parent.profile.vk_use_spirv_generator;
            if (use_spirv && !fs_config.UsesSpirvIncompatibleConfig()) {
                spirv = SPIRV::GenerateFragmentShader(fs_config, parent.profile);
                shader.module = CompileSPV(spirv, parent.instance.GetDevice());
            } else {
                const std::string code =
                    GLSL::GenerateFragmentShader(fs_config, user, parent.profile);
                spirv = CompileGLSL(code, vk::ShaderStageFlagBits::eFragment);
                shader.module = CompileSPV(spirv, parent.instance.GetDevice());
            }
            shader.reads = ReadsOf(parent.instance, spirv);
            shader.MarkDone();
            Common::NoteShaderBuildDone();

            if (user.IsCacheable()) {
                // Only cache to disk if the user config is cacheable
                AppendFSSPIRV(file, spirv, fs_config_hash);
                FSConfigEntry entry{.version = FSConfigEntry::EXPECTED_VERSION,
                                    .fs_config = fs_config};
                AppendFSConfig(file, entry, fs_config_hash);
            }
        });
    }
    return shader;
}

std::optional<std::pair<u64, Shader* const>> ShaderDiskCache::UseFixedGeometryShader(
    const Pica::RegsInternal& regs) {

    const PicaFixedGSConfig gs_config{regs};
    const auto gs_config_hash = gs_config.Hash();
    bool new_shader = false;
    Shader* const shader = GeometryShaderFor(gs_config, gs_config_hash, new_shader);
    if (new_shader) {
        parent.shader_workers.QueueWork([shader] { shader->RunWork(); });
    }
    return std::make_pair(gs_config_hash, shader);
}

Shader* ShaderDiskCache::GeometryShaderFor(const PicaFixedGSConfig& gs_config, u64 gs_config_hash,
                                           bool& is_new) {
    is_new = false;
    if (!parent.instance.UseGeometryShaders() ||
        parent.instance.IsFragmentShaderBarycentricSupported()) {
        // Even if we don't support geometry shaders, we still need to cache them
        // so that the shader cache is transferable. There is no need to cache
        // or build the SPIRV.

        if (known_geometry_shaders.emplace(gs_config_hash).second) {
            GSConfigEntry entry{
                .version = GSConfigEntry::EXPECTED_VERSION,
                .gs_config = gs_config,
            };
            AppendGSConfig(gs_cache, entry, gs_config_hash);
        }

        return nullptr;
    } else {
        auto [it, new_shader] = fixed_geometry_shaders.try_emplace(gs_config_hash, parent.instance);
        auto& shader = it->second;
        is_new = new_shader;

        if (new_shader) {
            LOG_NEW_OBJECT(Render_Vulkan, "New GS config {:016X}", gs_config_hash);

            Common::NoteShaderBuildQueued(); // AzaharFrame stall
            shader.SetWork([gs_config, this, &shader, gs_config_hash]() {
                ExtraFixedGSConfig extra;
                extra.use_clip_planes = parent.profile.has_clip_planes;
                extra.separable_shader = true;

                const auto code = GLSL::GenerateFixedGeometryShader(gs_config, extra);
                const auto spirv = CompileGLSL(code, vk::ShaderStageFlagBits::eGeometry);
                shader.module = CompileSPV(spirv, parent.instance.GetDevice());
                shader.MarkDone();
                Common::NoteShaderBuildDone();

                AppendGSSPIRV(gs_cache, spirv, gs_config_hash);
                GSConfigEntry entry{
                    .version = GSConfigEntry::EXPECTED_VERSION,
                    .gs_config = gs_config,
                };
                AppendGSConfig(gs_cache, entry, gs_config_hash);
            });
        }

        return &shader;
    }
}

GraphicsPipeline* ShaderDiskCache::GetPipeline(const PipelineInfo& info) {

    u64 hash = info.Hash();
    u64 optimized_hash = info.state.OptimizedHash(parent.instance);

    if (info.density) { // AzaharVR foveation: another pass, so another pipeline (the same entry
                        // of the disk cache)
        optimized_hash = Common::HashCombine(optimized_hash, 0x64656E73ull);
    }

    auto [it, new_pipeline] = graphics_pipelines.try_emplace(optimized_hash);
    if (new_pipeline) {
        if (!parent.instance.UseGeometryShaders() ||
            parent.instance.IsFragmentShaderBarycentricSupported()) {
            // If we don't need geometry shaders disable
            // them before building the pipeline. It's done here
            // so that the shader ID could be hashed and saved with
            // the pipeline info so that it is transferable.
            parent.UseTrivialGeometryShader();
        }
        it.value() = std::make_unique<GraphicsPipeline>(
            parent.instance, parent.renderpass_cache, info, *parent.driver_pipeline_cache,
            *parent.pipeline_layout, parent.current_shaders, &parent.pipeline_workers,
            stored_pipelines.contains(optimized_hash) ? &parent.stored_builds : nullptr);
    }

    if (known_graphic_pipelines.emplace(hash).second) {
        LOG_NEW_OBJECT(Render_Vulkan, "New Pipeline {:016X}", hash);

        PLConfigEntry entry{
            .version = PLConfigEntry::EXPECTED_VERSION,
            .pl_info = info.state,
        };

        AppendPLConfig(pl_cache, entry, hash);
    }

    return it.value().get();
}

GraphicsPipeline* ShaderDiskCache::FindPipeline(const PipelineInfo& info) const {
    u64 optimized_hash = info.state.OptimizedHash(parent.instance);
    if (info.density) { // as GetPipeline
        optimized_hash = Common::HashCombine(optimized_hash, 0x64656E73ull);
    }
    const auto it = graphics_pipelines.find(optimized_hash);
    return it == graphics_pipelines.end() ? nullptr : it->second.get();
}

void ShaderDiskCache::WaitLoadCachedPipelines() {
    for (GraphicsPipeline* const pipeline : loaded_cached_pipelines) {
        pipeline->WaitDone();
    }
    loaded_cached_pipelines.clear();
}

ShaderDiskCache::SourceFileCacheVersionHash ShaderDiskCache::GetSourceFileCacheVersionHash() {
    SourceFileCacheVersionHash hash{};
    const std::size_t length = std::min(std::strlen(Common::g_shader_cache_version), hash.size());
    std::memcpy(hash.data(), Common::g_shader_cache_version, length);
    return hash;
}

ShaderDiskCache::CacheEntry ShaderDiskCache::CacheFile::ReadFirst() {
    return ReadAt(0);
}

ShaderDiskCache::CacheEntry ShaderDiskCache::CacheFile::ReadNext(const CacheEntry& previous) {
    if (!previous.valid)
        return CacheEntry();

    return ReadAt(previous.position + previous.header.entry_size);
}

std::pair<size_t, ShaderDiskCache::CacheEntry::CacheEntryHeader>
ShaderDiskCache::CacheFile::ReadNextHeader(
    const ShaderDiskCache::CacheEntry::CacheEntryHeader& previous, size_t previous_position) {

    size_t new_pos = previous_position + previous.entry_size;

    return {new_pos, ReadAtHeader(new_pos)};
}

ShaderDiskCache::CacheEntry::CacheEntryHeader ShaderDiskCache::CacheFile::ReadAtHeader(
    size_t position) {

    CacheEntry::CacheEntryHeader header;

    if (!ReadFromFileCached(&header, position, sizeof(header))) {
        return CacheEntry::CacheEntryHeader();
    }

    return header;
}

ShaderDiskCache::CacheEntry ShaderDiskCache::CacheFile::ReadAt(size_t position) {
    CacheEntry res{};
    res.position = position;

    constexpr u32 headers_size =
        sizeof(CacheEntry::CacheEntryHeader) + sizeof(CacheEntry::CacheEntryFooter);

    res.header = ReadAtHeader(position);

    if (res.header.Valid()) {

        // We have everything validated, read the data.
        u32 payload_size = res.header.entry_size - headers_size;
        std::vector<u8> payload(payload_size);

        if (ReadFromFileCached(payload.data(), (position + sizeof(CacheEntry::CacheEntryHeader)),
                               payload_size)) {
            // Decompress data if needed
            if (res.header.zstd_compressed) {
                if (Common::Compression::GetDecompressedSize(payload) <
                    CacheEntry::MAX_ENTRY_SIZE) {
                    res.data = Common::Compression::DecompressDataZSTD(payload);
                    res.valid = true;
                }
            } else {
                res.data = std::move(payload);
                res.valid = true;
            }
        }
    }
    return res;
}

size_t ShaderDiskCache::CacheFile::GetTotalEntries() {
    if (!file.IsGood()) {
        next_entry_id = SIZE_MAX;
        file_size = 0;
        return next_entry_id;
    }

    if (next_entry_id != SIZE_MAX) {
        return next_entry_id;
    }

    file_size = file.GetSize();
    if (file_size == 0) {
        next_entry_id = 0;
        return next_entry_id;
    }

    CacheEntry::CacheEntryFooter footer{};

    if (file.ReadAtArray(&footer, 1, file_size - sizeof(footer)) == sizeof(footer) &&
        footer.version == CacheEntry::CacheEntryFooter::ENTRY_VERSION) {
        next_entry_id = footer.entry_id + 1;
    } else {
        file_size = 0;
        return SIZE_MAX;
    }

    return next_entry_id;
}

void ShaderDiskCache::CacheFile::Append(CacheEntryType type, u64 id, std::span<const u8> data,
                                        bool compress) {
    if (curr_mode != CacheOpMode::APPEND) {
        return;
    }

    std::vector<u8> copy_data(data.begin(), data.end());

    append_worker.QueueWork([this, type, id, compress, data = std::move(copy_data)]() {
        if (next_entry_id == SIZE_MAX || !file.IsGood()) {
            return;
        }

        std::span<const u8> data_final;
        std::vector<u8> data_compress;

        CacheEntry::CacheEntryHeader header{};
        CacheEntry::CacheEntryFooter footer{};

        constexpr u32 headers_size =
            sizeof(CacheEntry::CacheEntryHeader) + sizeof(CacheEntry::CacheEntryFooter);

        if (compress) {
            data_compress = Common::Compression::CompressDataZSTDDefault(data);
            data_final = data_compress;
            header.zstd_compressed.Assign(true);
        } else {
            data_final = data;
        }
        header.entry_version = CacheEntry::CacheEntryHeader::ENTRY_VERSION;
        footer.version.Assign(CacheEntry::CacheEntryFooter::ENTRY_VERSION);
        header.entry_size = footer.entry_size = data_final.size() + headers_size;
        footer.entry_id.Assign(next_entry_id++);

        header.type = type;
        header.id = id;

        std::vector<u8> out_data(data_final.size() + headers_size);
        memcpy(out_data.data(), &header, sizeof(header));
        memcpy(out_data.data() + sizeof(header), data_final.data(), data_final.size());
        memcpy(out_data.data() + sizeof(header) + data_final.size(), &footer, sizeof(footer));

        file.WriteBytes(out_data.data(), out_data.size());
        if (file.IsGood()) {
            file.Flush();
        }
    });
}

bool ShaderDiskCache::CacheFile::SwitchMode(CacheOpMode mode) {
    if (curr_mode == mode) {
        return true;
    }
    if (curr_mode == CacheOpMode::APPEND) {
        append_worker.WaitForRequests();
    }

    switch (mode) {
    case CacheOpMode::READ: {
        next_entry_id = SIZE_MAX; // Force reading entries again
        cached_file_data_start = 0;
        cached_file_data.clear();
        file = FileUtil::IOFile(filepath, "rb");
        bool is_open = file.IsGood();
        if (is_open) {
            GetTotalEntries();
        }
        curr_mode = mode;
        return is_open;
    }
    case CacheOpMode::APPEND: {
        if (!SwitchMode(CacheOpMode::READ)) {
            curr_mode = mode;
            return false;
        }
        file.Close();
        cached_file_data_start = 0;
        cached_file_data.clear();
        curr_mode = mode;
        if (next_entry_id == SIZE_MAX) {
            // Cannot append if getting total items fails
            return false;
        }

        file = FileUtil::IOFile(filepath, "ab");
        return file.IsGood();
    }
    case CacheOpMode::DELETE: {
        next_entry_id = SIZE_MAX;
        cached_file_data_start = 0;
        cached_file_data.clear();
        file.Close();
        curr_mode = mode;
        return FileUtil::Delete(filepath);
    }
    case CacheOpMode::RECREATE: {
        if (!SwitchMode(CacheOpMode::DELETE)) {
            return false;
        }
        if (!FileUtil::CreateEmptyFile(filepath)) {
            return false;
        }
        return SwitchMode(CacheOpMode::APPEND);
    }
    default:
        UNREACHABLE();
    }
    return false;
}

bool ShaderDiskCache::CacheFile::ReadFromFileCached(void* dst, size_t position, size_t size) {
    if (!dst || position + size > file_size) {
        return false;
    }

    size_t offset = position - cached_file_data_start;
    if (position < cached_file_data_start || offset > cached_file_data.size() ||
        size > cached_file_data.size() - offset) {
        if (size > CacheEntry::MAX_ENTRY_SIZE) {
            return false;
        }

        size_t to_read = std::min<size_t>(CacheEntry::MAX_ENTRY_SIZE, file_size - position);

        cached_file_data_start = position;
        cached_file_data.resize(to_read);

        if (file.ReadAtBytes(cached_file_data.data(), to_read, position) != to_read) {
            return false;
        }

        offset = 0;
    }

    std::memcpy(dst, cached_file_data.data() + offset, size);
    return true;
}

std::string ShaderDiskCache::GetVSFile(u64 title_id, bool is_temp) const {
    return parent.GetTransferableDir() + DIR_SEP + fmt::format("{:016X}_vs", title_id) +
           (is_temp ? "_temp" : "") + ".vkch";
}

std::string ShaderDiskCache::GetFSFile(u64 title_id, bool is_temp) const {
    return parent.GetTransferableDir() + DIR_SEP + fmt::format("{:016X}_fs", title_id) +
           (is_temp ? "_temp" : "") + ".vkch";
}

std::string ShaderDiskCache::GetGSFile(u64 title_id, bool is_temp) const {
    return parent.GetTransferableDir() + DIR_SEP + fmt::format("{:016X}_gs", title_id) +
           (is_temp ? "_temp" : "") + ".vkch";
}

std::string ShaderDiskCache::GetPLFile(u64 title_id, bool is_temp) const {
    return parent.GetTransferableDir() + DIR_SEP + fmt::format("{:016X}_pl", title_id) +
           (is_temp ? "_temp" : "") + ".vkch";
}

bool ShaderDiskCache::RecreateCache(CacheFile& file, CacheFileType type) {
    file.SwitchMode(CacheFile::CacheOpMode::RECREATE);

    std::array<char, 0x20> build_name{};
    size_t name_len = std::strlen(Common::g_build_fullname);
    memcpy(build_name.data(), Common::g_build_fullname, std::min(name_len, build_name.size()));

    auto get_hash = [](CacheFileType type) {
        switch (type) {
        case CacheFileType::VS_CACHE:
            return PicaVSConfigState::StructHash();
        case CacheFileType::FS_CACHE:
            return FSConfig::StructHash();
        case CacheFileType::GS_CACHE:
            return PicaGSConfigState::StructHash();
        case CacheFileType::PL_CACHE:
            return StaticPipelineInfo::StructHash();
        default:
            UNREACHABLE();
            return u64{};
        };
    };

    FileInfoEntry entry{
        .cache_magic = FileInfoEntry::CACHE_FILE_MAGIC,
        .file_version = FileInfoEntry::CACHE_FILE_VERSION,
        .config_struct_hash = get_hash(type),
        .file_type = type,
        .source_hash = GetSourceFileCacheVersionHash(),
        .build_name = build_name,
        .profile = parent.profile,
    };

    file.Append(CacheEntryType::FILE_INFO, 0, entry, false);
    return true;
}

bool ShaderDiskCache::InitVSCache(const std::atomic_bool& stop_loading,
                                  const VideoCore::DiskResourceLoadCallback& callback) {
    std::vector<size_t> pending_configs;
    std::unordered_map<u64, size_t> pending_programs;
    std::unique_ptr<Pica::ShaderSetup> shader_setup;
    std::unique_ptr<CacheFile> regenerate_file;

    auto cleanup_on_error = [&]() {
        programmable_vertex_cache.clear();
        programmable_vertex_map.clear();
        known_vertex_programs.clear();
        if (regenerate_file) {
            regenerate_file->SwitchMode(CacheFile::CacheOpMode::DELETE);
        }
    };

    LOG_INFO(Render_Vulkan, "Loading VS disk shader cache for title {:016X}", title_id);

    vs_cache.SetFilePath(GetVSFile(title_id, false));

    if (!vs_cache.SwitchMode(CacheFile::CacheOpMode::READ)) {
        LOG_INFO(Render_Vulkan, "Missing VS disk shader cache for title {:016X}", title_id);
        cleanup_on_error();
        return false;
    }

    u32 tot_entries = vs_cache.GetTotalEntries();
    auto curr = vs_cache.ReadFirst();
    if (!curr.Valid() || curr.Type() != CacheEntryType::FILE_INFO) {
        MALFORMED_DISK_CACHE;
    }

    const FileInfoEntry* file_info = curr.Payload<FileInfoEntry>();
    if (!file_info || file_info->cache_magic != FileInfoEntry::CACHE_FILE_MAGIC ||
        file_info->file_version != FileInfoEntry::CACHE_FILE_VERSION ||
        file_info->file_type != CacheFileType::VS_CACHE) {
        MALFORMED_DISK_CACHE;
    }

    if (file_info->config_struct_hash != PicaVSConfigState::StructHash()) {
        LOG_ERROR(Render_Vulkan,
                  "Cache was created for a different PicaVSConfigState, resetting...");
        cleanup_on_error();
        return false;
    }

    if (file_info->source_hash != GetSourceFileCacheVersionHash()) {
        LOG_INFO(Render_Vulkan, "Cache contains old vertex program, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetVSFile(title_id, true));
    }

    if (file_info->profile != parent.profile && !regenerate_file) {
        LOG_INFO(Render_Vulkan,
                 "Cache has driver and user settings mismatch, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetVSFile(title_id, true));
    }

    if (regenerate_file) {
        RecreateCache(*regenerate_file, CacheFileType::VS_CACHE);
    }

    CacheEntry::CacheEntryHeader curr_header = curr.Header();
    size_t curr_offset = curr.Position();

    size_t current_callback_index = 0;
    size_t tot_callback_index = tot_entries - 1;

    // Scan the entire file first, while keeping track of configs and programs.
    // SPIRV can be compiled directly and will be linked to the proper config entries
    // later.
    for (int i = 1; i < tot_entries; i++) {

        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        std::tie(curr_offset, curr_header) = vs_cache.ReadNextHeader(curr_header, curr_offset);

        if (!curr_header.Valid()) {
            MALFORMED_DISK_CACHE;
        }

        LOG_DEBUG(Render_Vulkan, "Processing ID: {:016X} (type {})", curr_header.Id(),
                  curr_header.Type());

        if (curr_header.Type() == CacheEntryType::VS_CONFIG) {
            pending_configs.push_back(curr_offset);
        } else if (curr_header.Type() == CacheEntryType::VS_PROGRAM) {
            pending_programs.try_emplace(curr_header.Id(), curr_offset);

            // We won't use this entry sequentially again, so report progress.
            if (callback) {
                callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                         tot_callback_index, "Vertex Shader");
            }
        } else if (curr_header.Type() == CacheEntryType::VS_SPIRV) {

            // Only use SPIRV entries if we are not regenerating the cache, as the driver or
            // user settings do not match, which could lead to different SPIRV.
            // These will be re-created from the cached config and programs later.
            if (!regenerate_file) {
                LOG_DEBUG(Render_Vulkan, "    processing SPIRV.");

                curr = vs_cache.ReadAt(curr_offset);
                if (!curr.Valid() || curr.Type() != CacheEntryType::VS_SPIRV) {
                    MALFORMED_DISK_CACHE;
                }

                const u8* spirv_data = curr.Data().data();
                const size_t spirv_size = curr.Data().size();

                auto [iter_prog, new_program] =
                    programmable_vertex_cache.try_emplace(curr.Id(), parent.instance);
                if (new_program) {
                    LOG_DEBUG(Render_Vulkan, "    compiling SPIRV.");

                    const auto spirv = std::span<const u32>(
                        reinterpret_cast<const u32*>(spirv_data), spirv_size / sizeof(u32));

                    iter_prog->second.module = CompileSPV(spirv, parent.instance.GetDevice());
                    iter_prog->second.MarkDone();

                    if (!iter_prog->second.module) {
                        // Compilation failed for some reason, remove from cache to let it
                        // be re-generated at runtime or during config and program processing.
                        LOG_ERROR(Render_Vulkan, "Unexpected program compilation failure");
                        programmable_vertex_cache.erase(iter_prog);
                    }
                }
            }

            if (callback) {
                callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                         tot_callback_index, "Vertex Shader");
            }
        } else {
            MALFORMED_DISK_CACHE;
        }
    }

    // Once we have all the shader instances created from SPIRV, we can link them to the VS configs.
    LOG_DEBUG(Render_Vulkan, "Linking with config entries.");

    // Mmultiple config entries may point to the same program entry. We could load all program
    // entries to memory to prevent having to read them from disk on every config entry, but program
    // entries are pretty big (around 50KB each). A LRU cache is a middle point between disk access
    // and memory usage.
    std::unique_ptr<Common::StaticLRUCache<u64, VSProgramEntry, 10>> program_lru =
        std::make_unique<Common::StaticLRUCache<u64, VSProgramEntry, 10>>();

    std::vector<std::pair<u64, Shader*>> named; // AzaharVR: after all that are in the store

    for (auto& offset : pending_configs) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        if (callback) {
            callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                     tot_callback_index, "Vertex Shader");
        }

        curr = vs_cache.ReadAt(offset);
        const VSConfigEntry* entry;

        if (!curr.Valid() || curr.Type() != CacheEntryType::VS_CONFIG ||
            !(entry = curr.Payload<VSConfigEntry>()) ||
            entry->version != VSConfigEntry::EXPECTED_VERSION) {
            MALFORMED_DISK_CACHE;
        }

        if (curr.Id() != entry->vs_config.Hash()) {
            LOG_ERROR(Render_Vulkan, "Unexpected PicaVSConfig hash mismatch");
            continue;
        }

        LOG_DEBUG(Render_Vulkan, "Linking {:016X}.", curr.Id());

        auto [iter_config, new_config] = programmable_vertex_map.try_emplace(curr.Id());
        if (new_config) {
            // New config entry, usually always taken unless there is duplicate entries on the cache
            // for some reason.

            // We cannot trust the SPIRV entry ID anymore if we are regenerating.
            auto shader_it = regenerate_file
                                 ? programmable_vertex_cache.end()
                                 : programmable_vertex_cache.find(entry->spirv_entry_id);
            if (shader_it != programmable_vertex_cache.end()) {
                // The config entry uses a SPIRV entry that was already compiled (this is the usual
                // path when the cache doesn't need to be re-generated).

                LOG_DEBUG(Render_Vulkan, "    linked with existing SPIRV {:016X}.",
                          entry->spirv_entry_id);

                iter_config->second = &shader_it->second;
                known_vertex_programs.emplace(entry->program_entry_id).second;
            } else {
                // Cached SPIRV not found, need to recompile.

                // Search program entry in a LRU first, to prevent having to read from the cache
                // file on each separate config entry.
                auto [found, program_lru_entry] = program_lru->request(entry->program_entry_id);
                if (!found) {
                    LOG_DEBUG(Render_Vulkan, "    reading program {:016X}.",
                              entry->program_entry_id);

                    // Program not on the LRU, need to read it from cache file
                    auto program_it = pending_programs.find(entry->program_entry_id);
                    if (program_it == pending_programs.end()) {
                        // Program code not in disk cache, should never happen.
                        LOG_ERROR(Render_Vulkan, "Missing program code for config entry");
                        programmable_vertex_map.erase(iter_config);
                        continue;
                    }

                    auto program_cache_entry = vs_cache.ReadAt(program_it->second);
                    const VSProgramEntry* program_entry;

                    if (!program_cache_entry.Valid() ||
                        program_cache_entry.Type() != CacheEntryType::VS_PROGRAM ||
                        !(program_entry = program_cache_entry.Payload<VSProgramEntry>()) ||
                        program_entry->version != VSProgramEntry::EXPECTED_VERSION) {
                        MALFORMED_DISK_CACHE;
                    }

                    program_lru_entry = *program_entry;

                    bool new_program =
                        known_vertex_programs.emplace(entry->program_entry_id).second;

                    if (new_program && regenerate_file) {
                        // When regenerating, only append if it's a new program entry not seen
                        // before.
                        AppendVSProgram(*regenerate_file, program_lru_entry,
                                        entry->program_entry_id);
                    }
                }

                // Recompile SPIRV from config and program now.
                LOG_DEBUG(Render_Vulkan, "    using program {:016X}.", entry->program_entry_id);

                shader_setup = std::make_unique<Pica::ShaderSetup>();
                shader_setup->UpdateProgramCode(program_lru_entry.program_code,
                                                program_lru_entry.program_len);
                shader_setup->UpdateSwizzleData(program_lru_entry.swizzle_code,
                                                program_lru_entry.swizzle_len);
                shader_setup->DoProgramCodeFixup();

                if (entry->vs_config.state.program_hash != shader_setup->GetProgramCodeHash() ||
                    entry->vs_config.state.swizzle_hash != shader_setup->GetSwizzleDataHash()) {
                    LOG_ERROR(Render_Vulkan, "Unexpected ShaderSetup hash mismatch");
                    programmable_vertex_map.erase(iter_config);
                    continue;
                }

                ExtraVSConfig extra_config = parent.CalcExtraConfig(entry->vs_config);

                auto program_glsl = Common::HashableString(
                    GLSL::GenerateVertexShader(*shader_setup, entry->vs_config, extra_config));
                if (program_glsl.empty()) {
                    LOG_ERROR(Render_Vulkan, "Failed to retrieve programmable vertex shader");
                    programmable_vertex_map.erase(iter_config);
                    continue;
                }

                const u64 spirv_id = program_glsl.Hash();

                auto [iter_prog, new_spirv] =
                    programmable_vertex_cache.try_emplace(spirv_id, parent.instance);

                LOG_DEBUG(Render_Vulkan, "    processing SPIRV.");

                if (new_spirv) {
                    LOG_DEBUG(Render_Vulkan, "    compiling SPIRV.");

                    auto spirv = CompileGLSL(program_glsl, vk::ShaderStageFlagBits::eVertex);

                    iter_prog->second.module = CompileSPV(spirv, parent.instance.GetDevice());
                    iter_prog->second.MarkDone();

                    if (regenerate_file) {
                        // If we are regenerating, save the new spirv to disk.
                        AppendVSSPIRV(*regenerate_file, spirv, spirv_id);
                    }
                }

                if (regenerate_file) {
                    // If we are regenerating, save the config entry to the cache. We need to make a
                    // copy first because it's possible the SPIRV id has changed and we need to
                    // adjust it.
                    std::unique_ptr<VSConfigEntry> entry_copy =
                        std::make_unique<VSConfigEntry>(*entry);
                    entry_copy->spirv_entry_id = spirv_id;
                    AppendVSConfig(*regenerate_file, *entry_copy, curr.Id());
                }

                // Asign the SPIRV shader to the config
                iter_config->second = &iter_prog->second;

                LOG_DEBUG(Render_Vulkan, "    linked with SPIRV {:016X}.", entry->spirv_entry_id);
            }
            NameStored(*entry, iter_config->second, pending_programs, named);
        }
    }
    programmable_vertex_map.insert(named.begin(), named.end());

    if (regenerate_file) {
        // If we are regenerating, replace the old file with the new one.
        vs_cache.SwitchMode(CacheFile::CacheOpMode::DELETE);
        regenerate_file.reset();
        FileUtil::Rename(GetVSFile(title_id, true), GetVSFile(title_id, false));
    }

    // Switch to append mode to receive new entries.
    return vs_cache.SwitchMode(CacheFile::CacheOpMode::APPEND);
}

bool ShaderDiskCache::InitFSCache(const std::atomic_bool& stop_loading,
                                  const VideoCore::DiskResourceLoadCallback& callback) {
    std::vector<std::pair<u64, size_t>> pending_configs;
    std::unique_ptr<CacheFile> regenerate_file;

    auto cleanup_on_error = [&]() {
        fragment_shaders.clear();
        if (regenerate_file) {
            regenerate_file->SwitchMode(CacheFile::CacheOpMode::DELETE);
        }
    };

    LOG_INFO(Render_Vulkan, "Loading FS disk shader cache for title {:016X}", title_id);

    fs_cache.SetFilePath(GetFSFile(title_id, false));

    if (!fs_cache.SwitchMode(CacheFile::CacheOpMode::READ)) {
        LOG_INFO(Render_Vulkan, "Missing FS disk shader cache for title {:016X}", title_id);
        cleanup_on_error();
        return false;
    }

    u32 tot_entries = fs_cache.GetTotalEntries();
    auto curr = fs_cache.ReadFirst();
    if (!curr.Valid() || curr.Type() != CacheEntryType::FILE_INFO) {
        MALFORMED_DISK_CACHE;
    }

    const FileInfoEntry* file_info = curr.Payload<FileInfoEntry>();
    if (!file_info || file_info->cache_magic != FileInfoEntry::CACHE_FILE_MAGIC ||
        file_info->file_version != FileInfoEntry::CACHE_FILE_VERSION ||
        file_info->file_type != CacheFileType::FS_CACHE) {
        MALFORMED_DISK_CACHE;
    }

    if (file_info->config_struct_hash != FSConfig::StructHash()) {
        LOG_ERROR(Render_Vulkan, "Cache was created for a different FSConfig, resetting...");
        cleanup_on_error();
        return false;
    }

    if (file_info->source_hash != GetSourceFileCacheVersionHash()) {
        LOG_INFO(Render_Vulkan, "Cache contains old fragment program, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetFSFile(title_id, true));
    }

    if (file_info->profile != parent.profile && !regenerate_file) {
        LOG_INFO(Render_Vulkan,
                 "Cache has driver and user settings mismatch, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetFSFile(title_id, true));
    }

    if (regenerate_file) {
        RecreateCache(*regenerate_file, CacheFileType::FS_CACHE);
    }

    CacheEntry::CacheEntryHeader curr_header = curr.Header();
    size_t curr_offset = curr.Position();

    size_t current_callback_index = 0;
    size_t tot_callback_index = tot_entries - 1;

    // Scan the entire file first, while keeping track of configs.
    // SPIRV can be compiled directly, if a config has a missing
    // SPIRV entry it can be regenerated later.
    for (int i = 1; i < tot_entries; i++) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        std::tie(curr_offset, curr_header) = fs_cache.ReadNextHeader(curr_header, curr_offset);

        if (!curr_header.Valid()) {
            MALFORMED_DISK_CACHE;
        }

        LOG_DEBUG(Render_Vulkan, "Processing ID: {:016X} (type {})", curr_header.Id(),
                  curr_header.Type());

        if (curr_header.Type() == CacheEntryType::FS_CONFIG) {
            pending_configs.push_back({curr_header.Id(), curr_offset});
        } else if (curr_header.Type() == CacheEntryType::FS_SPIRV) {

            // Only use SPIRV entries if we are not regenerating the cache, as the driver or
            // user settings do not match, which could lead to different SPIRV.
            // These will be regenerated from the cached config later.
            if (!regenerate_file) {
                LOG_DEBUG(Render_Vulkan, "    processing SPIRV.");

                curr = fs_cache.ReadAt(curr_offset);
                if (!curr.Valid() || curr.Type() != CacheEntryType::FS_SPIRV) {
                    MALFORMED_DISK_CACHE;
                }

                const u8* spirv_data = curr.Data().data();
                const size_t spirv_size = curr.Data().size();

                auto [iter_spirv, new_program] =
                    fragment_shaders.try_emplace(curr.Id(), parent.instance);
                if (new_program) {
                    LOG_DEBUG(Render_Vulkan, "    compiling SPIRV.");

                    const auto spirv = std::span<const u32>(
                        reinterpret_cast<const u32*>(spirv_data), spirv_size / sizeof(u32));

                    iter_spirv->second.module = CompileSPV(spirv, parent.instance.GetDevice());
                    iter_spirv->second.reads = ReadsOf(parent.instance, spirv);
                    iter_spirv->second.MarkDone();

                    if (!iter_spirv->second.module) {
                        // Compilation failed for some reason, remove from cache to let it
                        // be regenerated at runtime or during config processing.
                        LOG_ERROR(Render_Vulkan, "Unexpected program compilation failure");
                        fragment_shaders.erase(iter_spirv);
                    }
                }
            }

            if (callback) {
                callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                         tot_callback_index, "Fragment Shader");
            }
        } else {
            MALFORMED_DISK_CACHE;
        }
    }

    // Once we have all the shader instances created from SPIRV, we can link them to the FS configs.
    LOG_DEBUG(Render_Vulkan, "Linking with config entries.");

    for (auto& offset : pending_configs) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        if (callback) {
            callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                     tot_callback_index, "Fragment Shader");
        }

        LOG_DEBUG(Render_Vulkan, "Linking {:016X}.", offset.first);

        if (NameStored(fs_cache.ReadAt(offset.second), regenerate_file.get())) { // AzaharVR
            continue;
        }

        if (fragment_shaders.find(offset.first) != fragment_shaders.end()) {
            // SPIRV of config was already compiled, no need to regenerate
            // it from the cache. This can only happen if we are not regenerating
            // the cache.
            LOG_DEBUG(Render_Vulkan, "    linked with existing SPIRV.");
            continue;
        }

        // Cached SPIRV not found, need to recompile. Should only happen if
        // we are regenerating the cache.

        curr = fs_cache.ReadAt(offset.second);
        const FSConfigEntry* entry;

        if (!curr.Valid() || curr.Type() != CacheEntryType::FS_CONFIG ||
            !(entry = curr.Payload<FSConfigEntry>()) ||
            entry->version != FSConfigEntry::EXPECTED_VERSION) {
            MALFORMED_DISK_CACHE;
        }

        const auto fs_config_hash = entry->fs_config.Hash();
        if (curr.Id() != fs_config_hash) {
            LOG_ERROR(Render_Vulkan, "Unexpected FSConfig hash mismatch");
            continue;
        }

        const auto [it, new_shader] = fragment_shaders.try_emplace(fs_config_hash, parent.instance);
        auto& shader = it->second;

        std::vector<u32> spirv;
        if (parent.profile.vk_use_spirv_generator &&
            !entry->fs_config.UsesSpirvIncompatibleConfig()) {
            // Use SPIRV generator directly

            spirv = SPIRV::GenerateFragmentShader(entry->fs_config, parent.profile);
            shader.module = CompileSPV(spirv, parent.instance.GetDevice());
        } else {
            // Use GLSL generator then convert to SPIRV

            UserConfig user{};
            const std::string code_glsl =
                GLSL::GenerateFragmentShader(entry->fs_config, user, parent.profile);

            if (code_glsl.empty()) {
                LOG_ERROR(Render_Vulkan, "Failed to retrieve programmable vertex shader");
                fragment_shaders.erase(it);
                continue;
            }

            spirv = CompileGLSL(code_glsl, vk::ShaderStageFlagBits::eFragment);
            shader.module = CompileSPV(spirv, parent.instance.GetDevice());
        }
        shader.reads = ReadsOf(parent.instance, spirv);
        shader.MarkDone();

        if (regenerate_file) {
            // Append the config and SPIRV to the new file.
            AppendFSSPIRV(*regenerate_file, spirv, fs_config_hash);
            AppendFSConfig(*regenerate_file, *entry, fs_config_hash);
        }

        LOG_DEBUG(Render_Vulkan, "    linked with new SPIRV.");
    }

    if (regenerate_file) {
        // If we are regenerating, replace the old file with the new one.
        fs_cache.SwitchMode(CacheFile::CacheOpMode::DELETE);
        regenerate_file.reset();
        FileUtil::Rename(GetFSFile(title_id, true), GetFSFile(title_id, false));
    }

    // Switch to append mode to receive new entries.
    return fs_cache.SwitchMode(CacheFile::CacheOpMode::APPEND);
}

bool ShaderDiskCache::InitGSCache(const std::atomic_bool& stop_loading,
                                  const VideoCore::DiskResourceLoadCallback& callback) {
    std::vector<std::pair<u64, size_t>> pending_configs;
    std::unique_ptr<CacheFile> regenerate_file;

    auto cleanup_on_error = [&]() {
        fixed_geometry_shaders.clear();
        if (regenerate_file) {
            regenerate_file->SwitchMode(CacheFile::CacheOpMode::DELETE);
        }
    };

    LOG_INFO(Render_Vulkan, "Loading GS disk shader cache for title {:016X}", title_id);

    gs_cache.SetFilePath(GetGSFile(title_id, false));

    if (!gs_cache.SwitchMode(CacheFile::CacheOpMode::READ)) {
        LOG_INFO(Render_Vulkan, "Missing GS disk shader cache for title {:016X}", title_id);
        cleanup_on_error();
        return false;
    }

    u32 tot_entries = gs_cache.GetTotalEntries();
    auto curr = gs_cache.ReadFirst();
    if (!curr.Valid() || curr.Type() != CacheEntryType::FILE_INFO) {
        MALFORMED_DISK_CACHE;
    }

    const FileInfoEntry* file_info = curr.Payload<FileInfoEntry>();
    if (!file_info || file_info->cache_magic != FileInfoEntry::CACHE_FILE_MAGIC ||
        file_info->file_version != FileInfoEntry::CACHE_FILE_VERSION ||
        file_info->file_type != CacheFileType::GS_CACHE) {
        MALFORMED_DISK_CACHE;
    }

    if (file_info->config_struct_hash != PicaGSConfigState::StructHash()) {
        LOG_ERROR(Render_Vulkan,
                  "Cache was created for a different PicaGSConfigState, resetting...");
        cleanup_on_error();
        return false;
    }

    // There is no need to load geometry shaders if we don't support them.
    // We can just load the known IDs and skip SPIRV and cache regeneration.
    const auto geo_shaders_needed = parent.instance.UseGeometryShaders() &&
                                    !parent.instance.IsFragmentShaderBarycentricSupported();

    if (geo_shaders_needed && file_info->source_hash != GetSourceFileCacheVersionHash()) {
        LOG_INFO(Render_Vulkan, "Cache contains old fragment program, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetGSFile(title_id, true));
    }

    if (geo_shaders_needed && file_info->profile != parent.profile && !regenerate_file) {
        LOG_INFO(Render_Vulkan,
                 "Cache has driver and user settings mismatch, cache needs regeneration.");
        regenerate_file = std::make_unique<CacheFile>(GetGSFile(title_id, true));
    }

    if (regenerate_file) {
        RecreateCache(*regenerate_file, CacheFileType::GS_CACHE);
    }

    CacheEntry::CacheEntryHeader curr_header = curr.Header();
    size_t curr_offset = curr.Position();

    size_t current_callback_index = 0;
    size_t tot_callback_index = tot_entries - 1;

    // Scan the entire file first, while keeping track of configs.
    // SPIRV can be compiled directly, if a config has a missing
    // SPIRV entry it can be regenerated later.
    for (int i = 1; i < tot_entries; i++) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        std::tie(curr_offset, curr_header) = gs_cache.ReadNextHeader(curr_header, curr_offset);

        if (!curr_header.Valid()) {
            MALFORMED_DISK_CACHE;
        }

        LOG_DEBUG(Render_Vulkan, "Processing ID: {:016X} (type {})", curr_header.Id(),
                  curr_header.Type());

        if (curr_header.Type() == CacheEntryType::GS_CONFIG) {
            if (geo_shaders_needed) {
                pending_configs.push_back({curr_header.Id(), curr_offset});
            } else {
                known_geometry_shaders.emplace(curr_header.Id());

                if (callback) {
                    callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                             tot_callback_index, "Geometry Shader");
                }
            }
        } else if (curr_header.Type() == CacheEntryType::GS_SPIRV) {

            // Only use SPIRV entries if we are not regenerating the cache, as the driver or
            // user settings do not match, which could lead to different SPIRV.
            // These will be regenerated from the cached config later.
            // Also, only use SPIRV entries if we support geometry shaders on this device.
            if (geo_shaders_needed && !regenerate_file) {
                LOG_DEBUG(Render_Vulkan, "    processing SPIRV.");

                curr = gs_cache.ReadAt(curr_offset);
                if (!curr.Valid() || curr.Type() != CacheEntryType::GS_SPIRV) {
                    MALFORMED_DISK_CACHE;
                }

                const u8* spirv_data = curr.Data().data();
                const size_t spirv_size = curr.Data().size();

                auto [iter_spirv, new_program] =
                    fixed_geometry_shaders.try_emplace(curr.Id(), parent.instance);
                if (new_program) {
                    LOG_DEBUG(Render_Vulkan, "    compiling SPIRV.");

                    const auto spirv = std::span<const u32>(
                        reinterpret_cast<const u32*>(spirv_data), spirv_size / sizeof(u32));

                    iter_spirv->second.module = CompileSPV(spirv, parent.instance.GetDevice());
                    iter_spirv->second.MarkDone();

                    if (!iter_spirv->second.module) {
                        // Compilation failed for some reason, remove from cache to let it
                        // be regenerated at runtime or during config processing.
                        LOG_ERROR(Render_Vulkan, "Unexpected program compilation failure");
                        fixed_geometry_shaders.erase(iter_spirv);
                    }
                }
            }

            if (callback) {
                callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                         tot_callback_index, "Geometry Shader");
            }
        } else {
            MALFORMED_DISK_CACHE;
        }
    }

    // Once we have all the shader instances created from SPIRV, we can link them to the FS configs.
    LOG_DEBUG(Render_Vulkan, "Linking with config entries.");

    for (auto& offset : pending_configs) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        if (callback) {
            callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                     tot_callback_index, "Geometry Shader");
        }

        LOG_DEBUG(Render_Vulkan, "Linking {:016X}.", offset.first);

        if (fixed_geometry_shaders.find(offset.first) != fixed_geometry_shaders.end()) {
            // SPIRV of config was already compiled, no need to regenerate
            // it from the cache. This can only happen if we are not regenerating
            // the cache.
            LOG_DEBUG(Render_Vulkan, "    linked with existing SPIRV.");
            continue;
        }

        // Cached SPIRV not found, need to recompile. Should only happen if
        // we are regenerating the cache.

        curr = gs_cache.ReadAt(offset.second);
        const GSConfigEntry* entry;

        if (!curr.Valid() || curr.Type() != CacheEntryType::GS_CONFIG ||
            !(entry = curr.Payload<GSConfigEntry>()) ||
            entry->version != GSConfigEntry::EXPECTED_VERSION) {
            MALFORMED_DISK_CACHE;
        }

        const auto gs_config_hash = entry->gs_config.Hash();
        if (curr.Id() != gs_config_hash) {
            LOG_ERROR(Render_Vulkan, "Unexpected PicaGSConfigState hash mismatch");
            continue;
        }

        const auto [it, new_shader] =
            fixed_geometry_shaders.try_emplace(gs_config_hash, parent.instance);
        auto& shader = it->second;

        std::vector<u32> spirv;
        ExtraFixedGSConfig extra;
        extra.use_clip_planes = parent.profile.has_clip_planes;
        extra.separable_shader = true;

        const auto code_glsl = GLSL::GenerateFixedGeometryShader(entry->gs_config, extra);

        if (code_glsl.empty()) {
            LOG_ERROR(Render_Vulkan, "Failed to retrieve fixed geometry shader");
            fixed_geometry_shaders.erase(it);
            continue;
        }

        spirv = CompileGLSL(code_glsl, vk::ShaderStageFlagBits::eGeometry);
        shader.module = CompileSPV(spirv, parent.instance.GetDevice());
        shader.MarkDone();

        if (regenerate_file) {
            // Append the config and SPIRV to the new file.
            AppendGSSPIRV(*regenerate_file, spirv, gs_config_hash);
            AppendGSConfig(*regenerate_file, *entry, gs_config_hash);
        }

        LOG_DEBUG(Render_Vulkan, "    linked with new SPIRV.");
    }

    if (regenerate_file) {
        // If we are regenerating, replace the old file with the new one.
        gs_cache.SwitchMode(CacheFile::CacheOpMode::DELETE);
        regenerate_file.reset();
        FileUtil::Rename(GetGSFile(title_id, true), GetGSFile(title_id, false));
    }

    // Switch to append mode to receive new entries.
    return gs_cache.SwitchMode(CacheFile::CacheOpMode::APPEND);
}

bool ShaderDiskCache::InitPLCache(const std::atomic_bool& stop_loading,
                                  const VideoCore::DiskResourceLoadCallback& callback) {

    auto cleanup_on_error = [&]() {
        graphics_pipelines.clear();
        loaded_cached_pipelines.clear();
    };

    LOG_INFO(Render_Vulkan, "Loading PL disk shader cache for title {:016X}", title_id);

    pl_cache.SetFilePath(GetPLFile(title_id, false));

    if (!pl_cache.SwitchMode(CacheFile::CacheOpMode::READ)) {
        LOG_INFO(Render_Vulkan, "Missing PL disk shader cache for title {:016X}", title_id);
        cleanup_on_error();
        return false;
    }

    u32 tot_entries = pl_cache.GetTotalEntries();
    auto curr = pl_cache.ReadFirst();
    if (!curr.Valid() || curr.Type() != CacheEntryType::FILE_INFO) {
        MALFORMED_DISK_CACHE;
    }

    const FileInfoEntry* file_info = curr.Payload<FileInfoEntry>();
    if (!file_info || file_info->cache_magic != FileInfoEntry::CACHE_FILE_MAGIC ||
        file_info->file_version != FileInfoEntry::CACHE_FILE_VERSION ||
        file_info->file_type != CacheFileType::PL_CACHE) {
        MALFORMED_DISK_CACHE;
    }

    if (file_info->config_struct_hash != StaticPipelineInfo::StructHash()) {
        LOG_ERROR(Render_Vulkan,
                  "Cache was created for a different StaticPipelineInfo, resetting...");
        cleanup_on_error();
        return false;
    }

    size_t current_callback_index = 0;
    size_t tot_callback_index = tot_entries - 1;

    std::vector<StaticPipelineInfo> newest; // AzaharVR: with g_built_at_start, last the newest

    // There is only one entry type in the pipeline info cache,
    // no need to keep track of anything.
    for (int i = 1; i < tot_entries; i++) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }

        curr = pl_cache.ReadNext(curr);

        if (!curr.Valid()) {
            MALFORMED_DISK_CACHE;
        }

        LOG_DEBUG(Render_Vulkan, "Processing ID: {:016X} (type {})", curr.Id(), curr.Type());

        if (curr.Type() == CacheEntryType::PL_CONFIG) {

            const PLConfigEntry* entry;

            if (!(entry = curr.Payload<PLConfigEntry>()) ||
                entry->version != PLConfigEntry::EXPECTED_VERSION) {
                MALFORMED_DISK_CACHE;
            }

            if (callback) {
                callback(VideoCore::LoadCallbackStage::Build, current_callback_index++,
                         tot_callback_index, "Pipeline");
            }

            known_graphic_pipelines.emplace(curr.Id());
            StaticPipelineInfo pl_info = entry->pl_info;
            NameStored(pl_info); // AzaharVR
            if (only_read) {
                only_read->push_back(pl_info);
                continue;
            }
            if (g_built_at_start != UINT32_MAX) { // AzaharVR
                stored_pipelines.insert(pl_info.OptimizedHash(parent.instance));
                newest.push_back(pl_info);
                continue;
            }
            auto pl_hash_opt = pl_info.OptimizedHash(parent.instance);

            if (graphics_pipelines.find(pl_hash_opt) != graphics_pipelines.end()) {
                // Multiple entries can have the same optimized hash. Skip if that's the case.
                LOG_DEBUG(Render_Vulkan, "    skipping.", curr.Id());
                continue;
            }

            // Fetch all the shaders used in the pipeline,
            // if any is missing we cannot build it.
            std::array<Shader*, MAX_SHADER_STAGES> shaders;
            if (!FindShaders(pl_info, curr.Id(), shaders)) {
                continue;
            }

            // Build the pipeline using the cached pipeline info.
            // The dynamic state can be left default initialized.
            PipelineInfo info{};
            info.state = pl_info;

            auto [it_pl, _] = graphics_pipelines.try_emplace(pl_hash_opt);
            it_pl.value() = std::make_unique<GraphicsPipeline>(
                parent.instance, parent.renderpass_cache, info, *parent.driver_pipeline_cache,
                *parent.pipeline_layout, shaders, &parent.pipeline_workers);

            // The cached shaders are compiled above, so a pipeline that is not built yet was queued
            if (!it_pl.value()->TryBuild(false)) {
                loaded_cached_pipelines.push_back(it_pl.value().get());
                cached_in_background++; // AzaharFrame flash3
            } else {
                cached_from_driver++; // AzaharFrame flash3
            }

            LOG_DEBUG(Render_Vulkan, "    built.");

        } else {
            MALFORMED_DISK_CACHE;
        }
    }

    // AzaharVR: the newest ones up to the limit, the rest when they're drawn (GetPipeline)
    struct Chosen {
        u64 hash;
        const StaticPipelineInfo* info;
        std::array<Shader*, MAX_SHADER_STAGES> shaders;
        bool new_part; ///< a vertex part that none before it has
    };
    std::vector<Chosen> chosen;
    std::unordered_set<u64> chosen_hashes, vertex_parts;
    for (auto it = newest.rbegin(); it != newest.rend() && chosen.size() < g_built_at_start; ++it) {
        Chosen one{.hash = it->OptimizedHash(parent.instance), .info = &*it};
        if (!graphics_pipelines.contains(one.hash) && !chosen_hashes.contains(one.hash) &&
            FindShaders(*it, one.hash, one.shaders)) {
            chosen_hashes.insert(one.hash);
            one.new_part = vertex_parts.insert(GraphicsPipeline::VertexPart(one.shaders)).second;
            chosen.push_back(one);
        }
    }
    if (parent.instance.IsPipelineLibraryUsed()) { // each on a thread, before others wait for it
        std::stable_partition(chosen.begin(), chosen.end(),
                              [](const Chosen& one) { return one.new_part; });
    }
    for (const Chosen& one : chosen) {
        if (stop_loading) {
            cleanup_on_error();
            return true;
        }
        PipelineInfo info{};
        info.state = *one.info;
        auto& pipeline = graphics_pipelines.try_emplace(one.hash).first.value();
        pipeline = std::make_unique<GraphicsPipeline>(
            parent.instance, parent.renderpass_cache, info, *parent.driver_pipeline_cache,
            *parent.pipeline_layout, one.shaders, &parent.pipeline_workers);
        if (!pipeline->TryBuild(false)) {
            loaded_cached_pipelines.push_back(pipeline.get());
            cached_in_background++;
        } else {
            cached_from_driver++;
        }
    }
    if (g_built_at_start != UINT32_MAX) {
        LOG_INFO(Render_Vulkan, "{} different pipelines stored, {} left for when they're drawn",
                 stored_pipelines.size(), stored_pipelines.size() - graphics_pipelines.size());
    }

    // AzaharFrame flash3: how the start got the cached pipelines.
    LOG_INFO(Render_Vulkan,
             "PL disk shader cache for title {:016X}: {} pipelines from the driver pipeline cache "
             "at once, {} in the background",
             title_id, cached_from_driver, cached_in_background);

    // Switch to append mode to receive new entries.
    return pl_cache.SwitchMode(CacheFile::CacheOpMode::APPEND);
}

bool ShaderDiskCache::FindShaders(const StaticPipelineInfo& info, u64 id,
                                  std::array<Shader*, MAX_SHADER_STAGES>& shaders) {
    LOG_DEBUG(Render_Vulkan, "    uses VS: {:016X}, FS: {:016X}, GS: {:016X}",
              info.shader_ids[ProgramType::VS], info.shader_ids[ProgramType::FS],
              info.shader_ids[ProgramType::GS]);

    if (info.shader_ids[ProgramType::VS]) {
        auto it_vs = programmable_vertex_map.find(info.shader_ids[ProgramType::VS]);
        if (it_vs == programmable_vertex_map.end()) {
            LOG_ERROR(Render_Vulkan, "Missing vertex shader {:016X} for pipeline {:016X}",
                      info.shader_ids[ProgramType::VS], id);
            return false;
        }
        shaders[ProgramType::VS] = it_vs->second;
    } else {
        shaders[ProgramType::VS] = &parent.trivial_vertex_shader;
    }

    auto it_fs = fragment_shaders.find(info.shader_ids[ProgramType::FS]);
    if (it_fs == fragment_shaders.end()) {
        LOG_ERROR(Render_Vulkan, "Missing fragment shader {:016X} for pipeline {:016X}",
                  info.shader_ids[ProgramType::FS], id);
        return false;
    }
    shaders[ProgramType::FS] = &it_fs->second;

    if (parent.instance.UseGeometryShaders() &&
        !parent.instance.IsFragmentShaderBarycentricSupported() &&
        info.shader_ids[ProgramType::GS]) {
        auto it_gs = fixed_geometry_shaders.find(info.shader_ids[ProgramType::GS]);
        if (it_gs == fixed_geometry_shaders.end()) {
            LOG_ERROR(Render_Vulkan, "Missing geometry shader {:016X} for pipeline {:016X}",
                      info.shader_ids[ProgramType::GS], id);
            return false;
        }
        shaders[ProgramType::GS] = &it_gs->second;
    } else {
        shaders[ProgramType::GS] = nullptr;
    }
    return true;
}

namespace {

/// `config` as if only `program` was in the memory.
PicaVSConfig Renamed(const PicaVSConfig& config, u64 code_hash, u64 swizzles_hash) {
    PicaVSConfig named = config;
    named.state.program_hash = code_hash;
    named.state.swizzle_hash = swizzles_hash;
    return named;
}

std::unique_ptr<Pica::ShaderSetup> SetupOf(const VertexProgram& program) {
    auto setup = std::make_unique<Pica::ShaderSetup>();
    setup->UpdateProgramCode(program.code, program.code_len);
    setup->UpdateSwizzleData(program.swizzles, program.swizzles_len);
    setup->DoProgramCodeFixup();
    return setup;
}

} // namespace

void ShaderDiskCache::NameByUsedProgram(PicaVSConfig& config, const Pica::ShaderSetup& setup,
                                        std::unique_ptr<Pica::ShaderSetup>& used) const {
    auto alone = SetupOf(
        UsedProgram(setup.GetProgramCode(), setup.GetSwizzleData(), config.state.main_offset));
    const PicaVSConfig named =
        Renamed(config, alone->GetProgramCodeHash(), alone->GetSwizzleDataHash());
    const ExtraVSConfig extra = parent.CalcExtraConfig(config);
    const std::string shader = GLSL::GenerateVertexShader(setup, config, extra);
    if (shader.empty() || shader != GLSL::GenerateVertexShader(*alone, named, extra)) {
        LOG_ERROR(Render_Vulkan, "vertex program {:016X} isn't the same alone", config.Hash());
        return;
    }
    config = named;
    used = std::move(alone);
}

void ShaderDiskCache::NameStored(const VSConfigEntry& entry, Shader* shader,
                                 const std::unordered_map<u64, size_t>& programs,
                                 std::vector<std::pair<u64, Shader*>>& named) {
    const auto program_at = programs.find(entry.program_entry_id);
    if (!g_names_by_use.load(std::memory_order_relaxed) || program_at == programs.end()) {
        return;
    }
    const auto cached = vs_cache.ReadAt(program_at->second);
    const VSProgramEntry* const program = cached.Payload<VSProgramEntry>();
    if (!cached.Valid() || !program) {
        return;
    }
    const VertexProgram alone = UsedProgram(program->program_code, program->swizzle_code,
                                            entry.vs_config.state.main_offset);
    const u64 id = Renamed(entry.vs_config, alone.CodeHash(), alone.SwizzlesHash()).Hash();
    used_names.emplace(entry.vs_config.Hash(), id);
    named.emplace_back(id, shader);
}

bool ShaderDiskCache::NameStored(const CacheEntry& cached, CacheFile* regenerate_file) {
    const FSConfigEntry* const entry = g_names_by_use.load(std::memory_order_relaxed) &&
                                               cached.Valid() &&
                                               cached.Type() == CacheEntryType::FS_CONFIG
                                           ? cached.Payload<FSConfigEntry>()
                                           : nullptr;
    if (!entry || entry->version != FSConfigEntry::EXPECTED_VERSION) {
        return false; // as without this
    }
    FSConfig used = entry->fs_config;
    used.LeaveOutUnused();
    const u64 id = used.Hash();
    if (id == cached.Id()) {
        return false;
    }
    used_names.emplace(cached.Id(), id);
    if (regenerate_file) { // the stored pipelines still have this name
        AppendFSConfig(*regenerate_file, *entry, cached.Id());
    }
    auto stored = fragment_shaders.extract(cached.Id());
    if (fragment_shaders.contains(id)) {
        return true;
    }
    if (stored) {
        stored.key() = id;
        fragment_shaders.insert(std::move(stored));
        return true;
    }
    bool is_new = false;
    CacheFile& file = regenerate_file ? *regenerate_file : fs_cache;
    FragmentShaderFor(used, UserConfig{}, id, is_new, file).RunWork();
    return true;
}

void ShaderDiskCache::NameStored(StaticPipelineInfo& info) const {
    for (const u32 type : {ProgramType::VS, ProgramType::FS}) {
        if (const auto it = used_names.find(info.shader_ids[type]); it != used_names.end()) {
            info.shader_ids[type] = it->second;
        }
    }
}

namespace {

/// What one thread builds, in pieces that a crash or a kill leaves (vk_cache_pieces.h).
struct PieceMaker {
    vk::Device device;
    std::string folder;
    std::atomic_bool& failed; ///< the drive is full
    vk::UniquePipelineCache cache{};
    std::vector<u64> built{};
    std::chrono::steady_clock::time_point begun{};

    vk::PipelineCache Cache() {
        if (!cache) {
            cache = device.createPipelineCacheUnique({});
            begun = std::chrono::steady_clock::now();
        }
        return *cache;
    }
    void Built(u64 name) {
        // What's lost is a minute's work at most, and a piece is written in one go.
        constexpr std::size_t kSize = 4 * 1024 * 1024;
        constexpr std::chrono::seconds kTime{60};
        built.push_back(name);
        std::size_t size = 0;
        if (device.getPipelineCacheData(*cache, &size, nullptr) == vk::Result::eSuccess &&
            (size >= kSize || std::chrono::steady_clock::now() - begun >= kTime)) {
            Write();
        }
    }
    void Write() {
        if (built.empty()) {
            return;
        }
        if (!CachePieces::Write(folder, {.built = std::move(built),
                                         .cache = device.getPipelineCacheData(*cache)})) {
            LOG_ERROR(Render_Vulkan, "Unable to write a prepared piece");
            failed = true;
        }
        built.clear();
        cache.reset();
    }
};

} // namespace

bool ShaderDiskCache::Prepare(const ShaderList& list, const PrepareHow& how,
                              const std::string& pieces, PrepareProgress& progress) {
    // A pipeline takes a lot longer than a shader, which only becomes SPIR-V here.
    constexpr u32 kPipelineShare = 10;
    using Clock = std::chrono::steady_clock;

    // On how.workers threads: `one` for each number below `count`, with a state of the thread's own
    // that `end` gets last.
    const auto all = [&](std::size_t count, u32 share, const auto& one, const auto& end) {
        std::atomic<std::size_t> next{0};
        std::atomic_bool failed{false};
        std::vector<std::jthread> threads;
        for (u32 i = 0; i < std::max(how.workers, 1u); ++i) {
            threads.emplace_back([&] {
                Common::SetCurrentThreadName("Preparing");
                if (how.begin) {
                    how.begin();
                }
                PieceMaker mine{
                    .device = parent.instance.GetDevice(), .folder = pieces, .failed = failed};
                for (std::size_t n; !progress.stop && !failed && (n = next++) < count;) {
                    const auto start = Clock::now();
                    one(n, mine);
                    progress.done += share;
                    if (how.rest) {
                        how.rest(std::chrono::duration<double>(Clock::now() - start).count());
                    }
                }
                end(mine);
            });
        }
        threads.clear(); // joins
        return !progress.stop && !failed;
    };

    std::vector<StaticPipelineInfo> pipelines;
    only_read = &pipelines;
    Init(progress.stop, {});
    only_read = nullptr;
    if (progress.stop) {
        return false;
    }
    const std::size_t stored = pipelines.size();
    pipelines.insert(pipelines.end(), list.pipelines.begin(), list.pipelines.end());

    std::vector<Shader*> shaders; // to make
    bool is_new = false;
    for (const auto& config : list.vertex) {
        const auto program = std::find_if(
            list.programs.begin(), list.programs.end(), [&config](const VertexProgram& one) {
                return one.CodeHash() == config.state.program_hash &&
                       one.SwizzlesHash() == config.state.swizzle_hash;
            });
        if (program != list.programs.end()) {
            Shader* const shader =
                VertexShaderFor(*SetupOf(*program), config, config.Hash(), is_new);
            if (shader && is_new) { // few, and their configs are in the store already
                shader->RunWork();
            }
        }
    }
    for (const auto& config : list.fragment) {
        Shader& shader = FragmentShaderFor(config, UserConfig{}, config.Hash(), is_new, fs_cache);
        if (is_new) {
            shaders.push_back(&shader);
        }
    }
    for (const auto& config : list.geometry) {
        Shader* const shader = GeometryShaderFor(config, config.Hash(), is_new);
        if (is_new) {
            shaders.push_back(shader);
        }
    }

    // Each once: with extended dynamic state many are the same pipeline. Or only each shader, when
    // that's all there is to compile.
    using Part = GraphicsPipeline::Part;
    struct Work {
        std::size_t pipeline;
        Part part;
        u64 name;
        bool done = false;
    };
    // How many there are is known once the shaders are there. Until then about this many.
    const auto expect = [&](std::size_t count) {
        progress.pipelines = static_cast<u32>(count);
        progress.total = static_cast<u32>(shaders.size() + count * kPipelineShare);
    };
    expect(parent.instance.IsPipelineLibraryUsed() ? list.fragment.size() + list.vertex.size()
                                                   : pipelines.size());

    if (!all(
            shaders.size(), 1, [&](std::size_t n, PieceMaker&) { shaders[n]->RunWork(); },
            [](PieceMaker&) {})) {
        return false;
    }

    std::unordered_map<const Shader*, u64> programs; // many configs have the same one
    for (const auto& [id, shader] : programmable_vertex_cache) {
        programs.emplace(&shader, id);
    }
    std::vector<Work> work;
    std::unordered_map<u64, std::size_t> named;
    std::vector<std::array<std::size_t, 2>> work_of(pipelines.size());
    const auto add = [&](std::size_t pipeline, Part part, u64 name) {
        const auto [it, is_new_one] = named.try_emplace(name, work.size());
        if (is_new_one) {
            work.push_back({pipeline, part, name});
        }
        return it->second;
    };
    for (std::size_t i = 0; i < pipelines.size(); ++i) {
        const StaticPipelineInfo& info = pipelines[i];
        if (!parent.instance.IsPipelineLibraryUsed()) {
            work_of[i].fill(add(i, Part::Whole, info.OptimizedHash(parent.instance)));
            continue;
        }
        // Its program, and what this one's fragment shader reads of it (Shader::reads).
        std::array<Shader*, MAX_SHADER_STAGES> stages{};
        const bool found = FindShaders(info, 0, stages);
        const auto program = found ? programs.find(stages[ProgramType::VS]) : programs.end();
        const u64 vertex =
            program != programs.end() ? program->second : info.shader_ids[ProgramType::VS];
        const u32 reads = found ? stages[ProgramType::FS]->reads : ~0u;
        const auto name = [](Part part, u64 one, u64 other) {
            return Common::HashCombine(static_cast<u64>(part), Common::HashCombine(one, other));
        };
        const auto& ids = info.shader_ids;
        work_of[i] = {
            add(i, Part::Vertices,
                name(Part::Vertices, vertex,
                     Common::HashCombine(stages[ProgramType::GS] ? ids[ProgramType::GS] : 0,
                                         reads))),
            add(i, Part::Fragments,
                name(Part::Fragments, ids[ProgramType::FS], info.attachments.sample_count))};
    }
    expect(work.size());

    std::unordered_set<u64> there; // built by a run before this one
    for (const std::string& path : CachePieces::List(pieces)) {
        if (const auto piece = CachePieces::Read(path)) {
            there.insert(piece->built.begin(), piece->built.end());
        } else {
            FileUtil::Delete(path);
        }
    }
    const auto build = [&](std::size_t n, PieceMaker& mine) {
        Work& one = work[n];
        const StaticPipelineInfo& state = pipelines[one.pipeline];
        if (there.contains(one.name)) {
            one.done = true;
            return;
        }
        PipelineInfo info{};
        info.state = state;
        std::array<Shader*, MAX_SHADER_STAGES> stages;
        if (FindShaders(state, info.Hash(), stages)) {
            GraphicsPipeline pipeline{parent.instance, parent.renderpass_cache, info,
                                      mine.Cache(),    *parent.pipeline_layout, stages,
                                      nullptr};
            pipeline.Build(false, one.part);
            one.done = true;
            mine.Built(one.name);
        }
    };
    const bool done =
        all(work.size(), kPipelineShare, build, [](PieceMaker& mine) { mine.Write(); });
    const auto hash_of = [](const StaticPipelineInfo& state) {
        PipelineInfo info{};
        info.state = state;
        return info.Hash();
    };
    // Only what's there: a start builds some of the stored ones, and it has to be quick.
    for (std::size_t i = stored; i < pipelines.size(); ++i) {
        if (work[work_of[i][0]].done && work[work_of[i][1]].done) {
            AppendPLConfig(pl_cache,
                           {.version = PLConfigEntry::EXPECTED_VERSION, .pl_info = pipelines[i]},
                           hash_of(pipelines[i]));
        }
    }
    return done;
}

void ShaderDiskCache::AppendVSConfigProgram(CacheFile& file,
                                            const Pica::Shader::Generator::PicaVSConfig& config,
                                            const Pica::ShaderSetup& setup, u64 config_id,
                                            u64 spirv_id) {

    VSConfigEntry entry;
    entry.version = VSConfigEntry::EXPECTED_VERSION;
    entry.vs_config = config;
    entry.spirv_entry_id = spirv_id;
    entry.program_entry_id =
        Common::HashCombine(config.state.program_hash, config.state.swizzle_hash);

    bool new_entry = known_vertex_programs.emplace(entry.program_entry_id).second;
    if (new_entry) {
        std::unique_ptr<VSProgramEntry> prog_entry = std::make_unique<VSProgramEntry>();
        prog_entry->version = VSProgramEntry::EXPECTED_VERSION;
        prog_entry->program_len = setup.GetBiggestProgramSize();
        prog_entry->program_code = setup.GetProgramCode();
        prog_entry->swizzle_len = setup.GetBiggestSwizzleSize();
        prog_entry->swizzle_code = setup.GetSwizzleData();

        AppendVSProgram(file, *prog_entry, entry.program_entry_id);
    }

    AppendVSConfig(file, entry, config_id);
}

void ShaderDiskCache::AppendVSProgram(CacheFile& file, const VSProgramEntry& entry,
                                      u64 program_id) {
    file.Append(CacheEntryType::VS_PROGRAM, program_id, entry, true);
}

void ShaderDiskCache::AppendVSConfig(CacheFile& file, const VSConfigEntry& entry, u64 config_id) {
    file.Append(CacheEntryType::VS_CONFIG, config_id, entry, true);
}

void ShaderDiskCache::AppendVSSPIRV(CacheFile& file, std::span<const u32> program, u64 program_id) {
    file.Append(CacheEntryType::VS_SPIRV, program_id,
                {reinterpret_cast<const u8*>(program.data()), program.size() * sizeof(u32)}, true);
}

void ShaderDiskCache::AppendFSConfig(CacheFile& file, const FSConfigEntry& entry, u64 config_id) {
    file.Append(CacheEntryType::FS_CONFIG, config_id, entry, true);
}

void ShaderDiskCache::AppendFSSPIRV(CacheFile& file, std::span<const u32> program, u64 program_id) {
    file.Append(CacheEntryType::FS_SPIRV, program_id,
                {reinterpret_cast<const u8*>(program.data()), program.size() * sizeof(u32)}, true);
}

void ShaderDiskCache::AppendGSConfig(CacheFile& file, const GSConfigEntry& entry, u64 config_id) {
    file.Append(CacheEntryType::GS_CONFIG, config_id, entry, true);
}

void ShaderDiskCache::AppendGSSPIRV(CacheFile& file, std::span<const u32> program, u64 program_id) {
    file.Append(CacheEntryType::GS_SPIRV, program_id,
                {reinterpret_cast<const u8*>(program.data()), program.size() * sizeof(u32)}, true);
}

void ShaderDiskCache::AppendPLConfig(CacheFile& file, const PLConfigEntry& entry, u64 config_id) {
    file.Append(CacheEntryType::PL_CONFIG, config_id, entry, true);
}

} // namespace Vulkan

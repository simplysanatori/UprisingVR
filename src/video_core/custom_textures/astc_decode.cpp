// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <memory>
#include <utility>
#include <vector>
#include <astcenc.h>
#include "video_core/custom_textures/astc_decode.h"

namespace VideoCore {

namespace {

/// The ASTC block of a custom format (0 x 0: not ASTC)
std::pair<unsigned, unsigned> AstcBlock(CustomPixelFormat format) {
    switch (format) {
    case CustomPixelFormat::ASTC4:
        return {4, 4};
    case CustomPixelFormat::ASTC6:
        return {6, 6};
    case CustomPixelFormat::ASTC8:
        return {8, 6};
    default:
        return {0, 0};
    }
}

/// A decompress-only context for one block size, one for each loading thread
astcenc_context* AstcContext(unsigned bx, unsigned by) {
    struct Entry {
        unsigned bx = 0, by = 0;
        astcenc_context* context = nullptr;
        Entry() = default;
        Entry(const Entry&) = delete;
        Entry& operator=(const Entry&) = delete;
        ~Entry() {
            if (context != nullptr) {
                astcenc_context_free(context);
            }
        }
    };
    thread_local std::vector<std::unique_ptr<Entry>> cache;
    for (const auto& e : cache) {
        if (e->bx == bx && e->by == by) {
            return e->context;
        }
    }
    astcenc_config config{};
    if (astcenc_config_init(ASTCENC_PRF_LDR, bx, by, 1, ASTCENC_PRE_FASTEST,
                            ASTCENC_FLG_DECOMPRESS_ONLY, &config) != ASTCENC_SUCCESS) {
        return nullptr;
    }
    astcenc_context* context = nullptr;
    if (astcenc_context_alloc(&config, 1, &context, nullptr) != ASTCENC_SUCCESS) {
        return nullptr;
    }
    auto entry = std::make_unique<Entry>(); // made in place: a copy's destructor would free it
    entry->bx = bx;
    entry->by = by;
    entry->context = context;
    cache.push_back(std::move(entry));
    return context;
}

} // namespace

bool IsAstc(CustomPixelFormat format) {
    return AstcBlock(format).first != 0;
}

const char* DecodeAstcImage(CustomPixelFormat format, u32 width, u32 height,
                            std::span<const u8> blocks, std::span<u8> rgba) {
    const auto [bx, by] = AstcBlock(format);
    if (bx == 0 || rgba.size() != std::size_t{width} * height * 4) {
        return "not an ASTC picture";
    }
    astcenc_context* const context = AstcContext(bx, by);
    if (context == nullptr) {
        return "no ASTC decoder";
    }
    constexpr astcenc_swizzle kSwizzle{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    void* slices[1] = {rgba.data()};
    astcenc_image image{width, height, 1, ASTCENC_TYPE_U8, slices};
    const astcenc_error e =
        astcenc_decompress_image(context, blocks.data(), blocks.size(), &image, &kSwizzle, 0);
    astcenc_decompress_reset(context);
    return e == ASTCENC_SUCCESS ? nullptr : astcenc_get_error_string(e);
}

} // namespace VideoCore

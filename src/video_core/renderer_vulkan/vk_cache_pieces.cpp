// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "video_core/renderer_vulkan/vk_cache_pieces.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <thread>

#include <fmt/format.h>

#include "common/file_util.h"
#include "common/hash.h"

namespace Vulkan::CachePieces {

namespace {

constexpr u64 kMagic = 0x3145434549504355; // "UCPIECE1"
constexpr const char* kExtension = ".piece";

struct Header {
    u64 magic = kMagic;
    u64 hash = 0; ///< of everything after the header
    u64 built = 0;
    u64 size = 0;
};

} // namespace

std::vector<std::string> List(const std::string& folder) {
    std::vector<std::string> found;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (entry.path().extension() == kExtension) {
            found.push_back(entry.path().generic_string());
        }
    }
    std::ranges::sort(found);
    return found;
}

bool Write(const std::string& folder, const Piece& piece) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::size_t names = piece.built.size() * sizeof(u64);
    std::vector<u8> bytes(sizeof(Header) + names + piece.cache.size());
    std::memcpy(bytes.data() + sizeof(Header), piece.built.data(), names);
    std::memcpy(bytes.data() + sizeof(Header) + names, piece.cache.data(), piece.cache.size());
    const Header header{
        .hash = Common::ComputeHash64(bytes.data() + sizeof(Header), bytes.size() - sizeof(Header)),
        .built = piece.built.size(),
        .size = piece.cache.size()};
    std::memcpy(bytes.data(), &header, sizeof(Header));
    // Named by what's in it: the same one again replaces itself.
    const std::string path = fmt::format("{}/{:020}-{:016x}{}", folder,
                                         std::chrono::system_clock::now().time_since_epoch() /
                                             std::chrono::microseconds(1),
                                         header.hash, kExtension);
    return WriteSlowly(path, bytes, std::atomic_bool{true});
}

std::optional<Piece> Read(const std::string& path) {
    FileUtil::IOFile file{path, "rb"};
    Header header;
    if (!file.IsOpen() || file.GetSize() < sizeof(Header) ||
        file.ReadBytes(&header, sizeof(Header)) != sizeof(Header) || header.magic != kMagic) {
        return std::nullopt;
    }
    const u64 rest = file.GetSize() - sizeof(Header);
    if (header.built > rest / sizeof(u64) || header.size != rest - header.built * sizeof(u64)) {
        return std::nullopt;
    }
    std::vector<u8> bytes(rest);
    if (file.ReadBytes(bytes.data(), rest) != rest ||
        Common::ComputeHash64(bytes.data(), rest) != header.hash) {
        return std::nullopt;
    }
    Piece piece;
    piece.built.resize(header.built);
    std::memcpy(piece.built.data(), bytes.data(), header.built * sizeof(u64));
    bytes.erase(bytes.begin(), bytes.begin() + header.built * sizeof(u64));
    piece.cache = std::move(bytes);
    return piece;
}

bool WriteSlowly(const std::string& path, std::span<const u8> data, const std::atomic_bool& hurry) {
    constexpr std::size_t kPart = 1024 * 1024;
    const std::string temp = path + ".tmp";
    bool written = false;
    {
        FileUtil::IOFile file{temp, "wb"};
        written = file.IsOpen();
        for (std::size_t at = 0; written && at < data.size(); at += kPart) {
            const auto part = data.subspan(at, std::min(kPart, data.size() - at));
            written = file.WriteBytes(part.data(), part.size()) == part.size();
            if (!hurry) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
        written = written && file.Flush();
    }
    if (!written || !FileUtil::Rename(temp, path)) {
        FileUtil::Delete(temp);
        return false;
    }
    return true;
}

} // namespace Vulkan::CachePieces

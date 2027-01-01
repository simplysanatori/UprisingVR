// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/game_files.h"

#include <algorithm>
#include <cstring>

#include "common/string_util.h"
#include "core/file_sys/ncch_container.h"
#include "core/file_sys/romfs_reader.h"
#include "core/loader/loader.h"

namespace UprisingVr::Shaders {

namespace {

constexpr u32 kNone = 0xFFFFFFFF;

/// The start of the RomFS (core/hle/romfs.cpp): where its tables are.
struct Header {
    u32 length;
    u32 dir_hashes, dir_hashes_length;
    u32 dirs, dirs_length;
    u32 file_hashes, file_hashes_length;
    u32 files, files_length;
    u32 data;
};
struct Dir {
    u32 parent, next, first_child, first_file, same_hash, name_length;
};
struct File {
    u32 parent, next;
    u64 offset, size;
    u32 same_hash, name_length;
};

template <typename T>
bool Take(const std::vector<u8>& table, u64 at, T& entry, std::string& name) {
    if (at + sizeof(T) > table.size()) {
        return false;
    }
    std::memcpy(&entry, table.data() + at, sizeof(T));
    if (entry.name_length > table.size() - at - sizeof(T)) {
        return false;
    }
    std::u16string wide(entry.name_length / sizeof(char16_t), u'\0');
    std::memcpy(wide.data(), table.data() + at + sizeof(T), wide.size() * sizeof(char16_t));
    name = Common::UTF16ToUTF8(wide);
    return true;
}

} // namespace

GameFiles::GameFiles(const std::string& path) {
    FileSys::NCCHContainer ncch{path};
    if (ncch.LoadHeader() != Loader::ResultStatus::Success) {
        return;
    }
    title = ncch.ncch_header.program_id;
    if (ncch.LoadSectionExeFS(".code", code) == Loader::ResultStatus::Success) {
        names.emplace_back(kCode);
    }
    // The game's own, not what mods put over it.
    if (ncch.ReadRomFS(romfs, false) == Loader::ResultStatus::Success && romfs) {
        List();
    }
}

GameFiles::~GameFiles() = default;

void GameFiles::List() {
    Header header{};
    if (romfs->ReadFile(0, sizeof(header), reinterpret_cast<u8*>(&header)) != sizeof(header) ||
        std::max({header.dirs_length, header.files_length}) > 64 * 1024 * 1024) {
        return;
    }
    std::vector<u8> dirs(header.dirs_length), files(header.files_length);
    if (romfs->ReadFile(header.dirs, dirs.size(), dirs.data()) != dirs.size() ||
        romfs->ReadFile(header.files, files.size(), files.data()) != files.size()) {
        return;
    }
    std::vector<std::pair<u32, std::string>> open{{0, ""}}; // folders and their paths
    std::vector<std::pair<u64, std::string>> laid_out;
    // Each entry once, whatever a damaged table says.
    for (std::size_t folders = 0; !open.empty() && folders < dirs.size() / sizeof(Dir); ++folders) {
        const auto [at, path] = open.back();
        open.pop_back();
        Dir dir{};
        std::string name;
        if (!Take(dirs, at, dir, name)) {
            continue;
        }
        const std::string here = name.empty() ? path : path + name + "/";
        for (u32 next = dir.first_file; next != kNone && laid_out.size() < files.size();) {
            File file{};
            if (!Take(files, next, file, name)) {
                break;
            }
            places[here + name] = {header.data + file.offset, file.size};
            laid_out.emplace_back(file.offset, here + name);
            next = file.next;
        }
        if (dir.next != kNone && at != 0) {
            open.emplace_back(dir.next, path);
        }
        if (dir.first_child != kNone) {
            open.emplace_back(dir.first_child, here);
        }
    }
    std::sort(laid_out.begin(), laid_out.end());
    for (auto& [offset, name] : laid_out) {
        names.push_back(std::move(name));
    }
}

std::optional<u64> GameFiles::Size(const std::string& name) const {
    if (name == kCode) {
        return code.empty() ? std::nullopt : std::optional<u64>{code.size()};
    }
    const auto place = places.find(name);
    return place == places.end() ? std::nullopt : std::optional{place->second.size};
}

std::optional<std::vector<u8>> GameFiles::Read(const std::string& name, u64 offset,
                                               u64 size) const {
    const auto whole = Size(name);
    if (!whole || size > *whole || offset > *whole - size) {
        return std::nullopt;
    }
    if (name == kCode) {
        return std::vector<u8>(code.begin() + static_cast<std::ptrdiff_t>(offset),
                               code.begin() + static_cast<std::ptrdiff_t>(offset + size));
    }
    std::vector<u8> bytes(size);
    if (romfs->ReadFile(places.at(name).offset + offset, size, bytes.data()) != size) {
        return std::nullopt;
    }
    return bytes;
}

} // namespace UprisingVr::Shaders

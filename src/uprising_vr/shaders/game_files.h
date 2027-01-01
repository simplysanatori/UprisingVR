// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The files in the player's game, for putting its shaders together (shader_list.h). Only reads.

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/common_types.h"

namespace FileSys {
class RomFSReader;
}

namespace UprisingVr::Shaders {

/// The game's unpacked code; any other name is a file in its RomFS ("a/b.bin").
inline constexpr const char* kCode = ".code";

class GameFiles {
public:
    explicit GameFiles(const std::string& path);
    ~GameFiles();

    /// 0 when it can't be read.
    u64 Title() const {
        return title;
    }
    /// The code first, then the RomFS as it's laid out.
    const std::vector<std::string>& Names() const {
        return names;
    }
    std::optional<u64> Size(const std::string& name) const;
    /// Nothing when the file isn't there or is shorter.
    std::optional<std::vector<u8>> Read(const std::string& name, u64 offset, u64 size) const;

private:
    struct Place {
        u64 offset = 0;
        u64 size = 0;
    };
    void List(); ///< what's in the RomFS

    u64 title = 0;
    std::vector<u8> code;
    std::shared_ptr<FileSys::RomFSReader> romfs;
    std::vector<std::string> names;
    std::map<std::string, Place> places;
};

} // namespace UprisingVr::Shaders

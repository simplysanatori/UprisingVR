// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A list of the shaders and pipelines a game uses, for building them before it's played. Nothing of
// the game is in it: of its vertex programs only where in its files the words are, and a checksum.
// ForGame puts them together from the player's own game. The lists are lists/*.shaders, made with
// list_tool.cpp from the store of an app that has played.

#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "common/common_types.h"
#include "video_core/renderer_vulkan/vk_shader_list.h"

namespace UprisingVr::Shaders {

class GameFiles;

/// Words that are next to each other in a program, and where they are in the game.
struct Piece {
    u16 file = 0;    ///< which of ListFile::files
    u8 swizzles = 0; ///< for the swizzle patterns, not the code
    u8 stride = 4;   ///< bytes from one word to the next
    u32 offset = 0;  ///< in the file
    u16 first = 0;   ///< of the program's words
    u16 count = 0;
};

struct ListedProgram {
    u64 code_hash = 0; ///< as VertexProgram's: what the pieces have to make
    u64 swizzles_hash = 0;
    u16 code_len = 0;
    u16 swizzles_len = 0;
    std::vector<Piece> pieces;
};

struct ListFile {
    u64 title = 0;
    std::vector<std::string> files; ///< names as GameFiles'
    std::vector<ListedProgram> programs;
    Vulkan::ShaderList shaders; ///< without its programs
};

std::vector<u8> WriteList(const ListFile& list);
/// Nothing, with the reason in `why`, when it isn't a list or was made for other config structs.
std::optional<ListFile> ReadList(std::span<const u8> bytes, std::string& why);

/// With the programs from `game`. One that doesn't come out as in the list is left out, with what
/// needs it, and gets a line in the log.
Vulkan::ShaderList ForGame(ListFile list, const GameFiles& game);

/// The app's list for a title; empty: none.
std::span<const u8> ListFor(u64 title);

} // namespace UprisingVr::Shaders

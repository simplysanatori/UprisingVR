// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A game loads its vertex programs over one another into the same memory, so what the memory holds
// besides the program in use depends on what ran before. The shader caches name a program by all of
// it: the same shader has another name in every order of play. This is the program alone.

#pragma once

#include <atomic>

#include "common/common_types.h"
#include "video_core/pica/shader_setup.h"

namespace Pica::Shader::Generator {

struct VertexProgram {
    ProgramCode code{};
    SwizzleData swizzles{};
    u32 code_len = 0;     ///< words
    u32 swizzles_len = 0; ///< words

    /// As ShaderSetup's of the same words.
    u64 CodeHash() const;
    u64 SwizzlesHash() const;
};

/// The instructions that can run from `main_offset` on and the swizzle patterns they use, at their
/// places and with zeros in between. Its shader is the same as the whole memory's.
VertexProgram UsedProgram(const ProgramCode& code, const SwizzleData& swizzles, u32 main_offset);

/// Set before the first cache is loaded: the disk cache names shaders by what they use, vertex
/// programs by UsedProgram and fragment shaders by FSConfig::LeaveOutUnused. A store from before
/// that is read as if it had those names. Off in Azahar VR.
inline std::atomic_bool g_names_by_use{false};

} // namespace Pica::Shader::Generator

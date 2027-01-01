// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bitset>
#include <vector>

#include <nihstro/shader_bytecode.h>

#include "common/hash.h"
#include "video_core/shader/generator/used_program.h"

namespace Pica::Shader::Generator {

using nihstro::Instruction;
using nihstro::OpCode;

u64 VertexProgram::CodeHash() const {
    return Common::ComputeHash64(code.data(), code_len * sizeof(u32));
}

u64 VertexProgram::SwizzlesHash() const {
    return Common::ComputeHash64(swizzles.data(), swizzles_len * sizeof(u32));
}

VertexProgram UsedProgram(const ProgramCode& code, const SwizzleData& swizzles, u32 main_offset) {
    std::bitset<MAX_PROGRAM_CODE_LENGTH> used;
    std::bitset<MAX_SWIZZLE_DATA_LENGTH> patterns;
    std::vector<u32> starts{main_offset};
    while (!starts.empty()) {
        u32 at = starts.back();
        starts.pop_back();
        for (; at < code.size() && !used[at]; ++at) {
            used.set(at);
            const Instruction instr{code[at]};
            const u32 target = instr.flow_control.dest_offset;
            const auto opcode = instr.opcode.Value();
            if (opcode == OpCode::Id::END) {
                break;
            }
            switch (opcode) {
            case OpCode::Id::CALL: // to its end and on: more than runs, never less
            case OpCode::Id::CALLC:
            case OpCode::Id::CALLU:
            case OpCode::Id::JMPC:
            case OpCode::Id::JMPU:
                starts.push_back(target);
                continue;
            case OpCode::Id::IFU:
            case OpCode::Id::IFC:
                starts.push_back(target);
                starts.push_back(target + instr.flow_control.num_instructions);
                continue;
            case OpCode::Id::LOOP:
                starts.push_back(target + 1);
                continue;
            default:
                break;
            }
            switch (instr.opcode.Value().GetInfo().type) {
            case OpCode::Type::Arithmetic:
                patterns.set(instr.common.operand_desc_id);
                break;
            case OpCode::Type::MultiplyAdd:
                patterns.set(instr.mad.operand_desc_id);
                break;
            default:
                break;
            }
        }
    }

    VertexProgram program;
    for (u32 i = 0; i < used.size(); ++i) {
        if (used[i]) {
            program.code[i] = code[i];
            program.code_len = i + 1;
        }
    }
    for (u32 i = 0; i < patterns.size(); ++i) {
        if (patterns[i]) {
            program.swizzles[i] = swizzles[i];
            program.swizzles_len = i + 1;
        }
    }
    return program;
}

} // namespace Pica::Shader::Generator

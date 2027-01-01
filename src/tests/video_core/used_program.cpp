// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_set>

#include <catch2/catch_test_macros.hpp>
#include <nihstro/inline_assembly.h>

#include "video_core/pica/regs_internal.h"
#include "video_core/pica/shader_setup.h"
#include "video_core/shader/generator/glsl_fs_shader_gen.h"
#include "video_core/shader/generator/glsl_shader_gen.h"
#include "video_core/shader/generator/pica_fs_config.h"
#include "video_core/shader/generator/profile.h"
#include "video_core/shader/generator/shader_gen.h"
#include "video_core/shader/generator/spv_fs_shader_gen.h"
#include "video_core/shader/generator/used_program.h"

using namespace Pica::Shader::Generator;
using DestRegister = nihstro::DestRegister;
using InlineAsm = nihstro::InlineAsm;
using OpCode = nihstro::OpCode;
using SourceRegister = nihstro::SourceRegister;

namespace {

const auto kInput = SourceRegister::MakeInput(0);
const auto kTemporary = SourceRegister::MakeTemporary(0);
const auto kWritten = DestRegister::MakeTemporary(0);
const auto kOutput = DestRegister::MakeOutput(0);

struct Memory {
    Pica::ProgramCode code{};
    Pica::SwizzleData swizzles{};

    Memory(std::initializer_list<InlineAsm> program) {
        const auto binary = InlineAsm::CompileToRawBinary(program);
        std::transform(binary.program.begin(), binary.program.end(), code.begin(),
                       [](const auto& word) { return word.hex; });
        std::transform(binary.swizzle_table.begin(), binary.swizzle_table.end(), swizzles.begin(),
                       [](const auto& word) { return word.hex; });
    }
    std::string Shader(u32 main_offset) const {
        Pica::ShaderSetup setup;
        setup.UpdateProgramCode(code);
        setup.UpdateSwizzleData(swizzles);
        PicaVSConfig config;
        config.state.main_offset = main_offset;
        config.state.num_outputs = 1;
        return GLSL::GenerateVertexShader(setup, config, {});
    }
};

Memory Sample() {
    return Memory{
        // clang-format off
        {OpCode::Id::MOV, kWritten, "xyzw", kInput, "wzyx", SourceRegister{}, "",
         nihstro::InlineAsm::RelativeAddress::A1},
        {OpCode::Id::ADD, kOutput, "xy", kTemporary, "xxxx", kInput, "yyyy"},
        {OpCode::Id::END},
        // clang-format on
    };
}

} // namespace

TEST_CASE("UsedProgram leaves out what other programs left in the memory",
          "[video_core][shader][used_program]") {
    const Memory memory = Sample();
    const VertexProgram alone = UsedProgram(memory.code, memory.swizzles, 0);
    REQUIRE(alone.code_len == 3);
    REQUIRE(alone.swizzles_len == 2);

    Memory after = memory; // another one was there first
    for (u32 i = alone.code_len; i < 900; ++i) {
        after.code[i] = 0x4C000000 + i;
    }
    for (u32 i = alone.swizzles_len; i < 100; ++i) {
        after.swizzles[i] = 0x1234 + i;
    }
    const VertexProgram again = UsedProgram(after.code, after.swizzles, 0);
    REQUIRE(again.code == alone.code);
    REQUIRE(again.swizzles == alone.swizzles);
    REQUIRE(again.CodeHash() == alone.CodeHash());
    REQUIRE(again.SwizzlesHash() == alone.SwizzlesHash());

    // The names are the ones ShaderSetup gives the same words.
    Pica::ShaderSetup setup;
    setup.UpdateProgramCode(again.code, again.code_len);
    setup.UpdateSwizzleData(again.swizzles, again.swizzles_len);
    REQUIRE(setup.GetProgramCodeHash() == again.CodeHash());
    REQUIRE(setup.GetSwizzleDataHash() == again.SwizzlesHash());

    // And the shader is the one of the whole memory.
    const std::string whole = after.Shader(0);
    REQUIRE(!whole.empty());
    after.code = again.code;
    after.swizzles = again.swizzles;
    REQUIRE(after.Shader(0) == whole);
}

TEST_CASE("UsedProgram follows jumps, calls, branches and loops",
          "[video_core][shader][used_program]") {
    const auto flow = [](OpCode::Id opcode, u32 target, u32 count) {
        nihstro::Instruction instruction{};
        instruction.opcode = opcode;
        instruction.flow_control.dest_offset = target;
        instruction.flow_control.num_instructions = count;
        return instruction.hex;
    };
    nihstro::Instruction nop{}, end{}, move{};
    nop.opcode = OpCode::Id::NOP;
    end.opcode = OpCode::Id::END;
    move.opcode = OpCode::Id::MOV;

    const auto used = [&](u32 first, u32 word) {
        Pica::ProgramCode code;
        code.fill(nop.hex);
        code[first] = word;
        code[first + 1] = end.hex;
        for (u32 at = 100; at < 120; ++at) { // different ones, to see which are taken
            nihstro::Instruction one = move;
            one.common.operand_desc_id = at;
            code[at] = one.hex;
        }
        code[120] = end.hex;
        Pica::SwizzleData swizzles;
        swizzles.fill(7);
        const VertexProgram program = UsedProgram(code, swizzles, first);
        REQUIRE(program.code[first] == word);
        for (u32 at = 0; at < first; ++at) {
            REQUIRE(program.code[at] == 0);
        }
        u32 taken = 0;
        while (taken < 130 && program.swizzles[taken] == 0) {
            ++taken;
        }
        return std::pair{taken, program.code_len};
    };
    REQUIRE(used(5, nop.hex) == std::pair<u32, u32>{130, 7});
    REQUIRE(used(5, flow(OpCode::Id::CALL, 100, 3)) == std::pair<u32, u32>{100, 121});
    REQUIRE(used(5, flow(OpCode::Id::CALLU, 101, 3)) == std::pair<u32, u32>{101, 121});
    REQUIRE(used(5, flow(OpCode::Id::JMPC, 102, 0)) == std::pair<u32, u32>{102, 121});
    REQUIRE(used(5, flow(OpCode::Id::IFU, 103, 2)) == std::pair<u32, u32>{103, 121});
    REQUIRE(used(5, flow(OpCode::Id::LOOP, 104, 0)) == std::pair<u32, u32>{105, 121});
    // No end in it: what's there up to the memory's.
    REQUIRE(used(4000, nop.hex).second == 4002);
}

TEST_CASE("Fragment shaders: what a shader doesn't use isn't in its name", "[video_core][shader]") {
    using Blend = Pica::FramebufferRegs::BlendEquation;
    using Factor = Pica::FramebufferRegs::BlendFactor;
    using Texturing = Pica::TexturingRegs;
    using Wrap = Texturing::TextureConfig::WrapMode;

    // On a GPU with none of the features each value would be emulated, on the other none.
    Pica::Shader::Profile nothing{}, everything{};
    nothing.is_vulkan = everything.is_vulkan = true;
    everything.has_logic_op = everything.has_blend_minmax_factor = 1;
    everything.has_custom_border_color = 1;

    // The memory of a game that has drawn all kinds of things.
    const auto regs = [](bool blend, Blend equation, Factor factor, Wrap wrap, bool orthographic,
                         Texturing::TextureConfig::TextureType type) {
        auto regs = std::make_unique<Pica::RegsInternal>();
        auto& merger = regs->framebuffer.output_merger;
        merger.alphablend_enable.Assign(blend);
        merger.logic_op.Assign(Pica::FramebufferRegs::LogicOp::Xor);
        merger.alpha_blending.blend_equation_rgb.Assign(equation);
        merger.alpha_blending.factor_source_rgb.Assign(factor);
        regs->texturing.main_config.texture0_enable.Assign(1);
        regs->texturing.texture0.wrap_s.Assign(wrap);
        regs->texturing.texture0.type.Assign(type);
        regs->texturing.shadow.orthographic.Assign(orthographic);
        return regs;
    };
    std::unordered_set<u64> names, shaders;
    int configs = 0;
    for (const bool blend : {false, true}) {
        for (const Blend equation : {Blend::Add, Blend::Subtract, Blend::Max}) {
            for (const Factor factor : {Factor::One, Factor::SourceAlpha}) {
                for (const Wrap wrap : {Wrap::ClampToEdge, Wrap::ClampToBorder, Wrap::Repeat}) {
                    for (const bool orthographic : {false, true}) {
                        for (const auto type : {Texturing::TextureConfig::Texture2D,
                                                Texturing::TextureConfig::Shadow2D}) {
                            const Pica::Shader::FSConfig config{
                                *regs(blend, equation, factor, wrap, orthographic, type)};
                            Pica::Shader::FSConfig used = config;
                            used.LeaveOutUnused();
                            std::string all;
                            for (const auto& profile : {nothing, everything}) {
                                const auto code = GLSL::GenerateFragmentShader(config, {}, profile);
                                REQUIRE(code == GLSL::GenerateFragmentShader(used, {}, profile));
                                REQUIRE(config.UsesSpirvIncompatibleConfig() ==
                                        used.UsesSpirvIncompatibleConfig());
                                if (!config.UsesSpirvIncompatibleConfig()) {
                                    REQUIRE(SPIRV::GenerateFragmentShader(config, profile) ==
                                            SPIRV::GenerateFragmentShader(used, profile));
                                }
                                all += code;
                            }
                            ++configs;
                            names.insert(used.Hash());
                            shaders.insert(std::hash<std::string>{}(all));
                            Pica::Shader::FSConfig again = used;
                            again.LeaveOutUnused();
                            REQUIRE(again == used);
                        }
                    }
                }
            }
        }
    }
    REQUIRE(configs == 144);
    REQUIRE(names.size() >= shaders.size()); // never one name for two shaders
    REQUIRE(names.size() == 24);
}

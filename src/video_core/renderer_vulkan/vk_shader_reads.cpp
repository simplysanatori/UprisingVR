// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "video_core/renderer_vulkan/vk_shader_reads.h"

#include <utility>
#include <vector>

#define SPV_ENABLE_UTILITY_CODE
#include <spirv/unified1/spirv.hpp>

namespace Vulkan {

namespace {

using Words = std::span<const u32>;

/// Says something about an id, and isn't a use of it.
bool IsAnnotation(spv::Op op) {
    switch (op) {
    case spv::OpSourceContinued:
    case spv::OpSource:
    case spv::OpSourceExtension:
    case spv::OpName:
    case spv::OpMemberName:
    case spv::OpLine:
    case spv::OpNoLine:
    case spv::OpExtension:
    case spv::OpMemoryModel:
    case spv::OpExecutionMode:
    case spv::OpExecutionModeId:
    case spv::OpCapability:
    case spv::OpDecorate:
    case spv::OpDecorateId:
    case spv::OpMemberDecorate:
    case spv::OpModuleProcessed:
        return true;
    default:
        return false;
    }
}

/// Has no result, and does nothing but lead through its function.
bool IsControlFlow(spv::Op op) {
    switch (op) {
    case spv::OpFunctionEnd:
    case spv::OpLoopMerge:
    case spv::OpSelectionMerge:
    case spv::OpBranch:
    case spv::OpBranchConditional:
    case spv::OpSwitch:
    case spv::OpReturn:
    case spv::OpReturnValue:
    case spv::OpUnreachable:
        return true;
    default:
        return false;
    }
}

/// Each component of the result comes from the same one of every operand.
bool IsByComponent(spv::Op op) {
    switch (op) {
    case spv::OpCopyObject:
    case spv::OpConvertFToU:
    case spv::OpConvertFToS:
    case spv::OpConvertSToF:
    case spv::OpConvertUToF:
    case spv::OpFConvert:
    case spv::OpFNegate:
    case spv::OpFAdd:
    case spv::OpFSub:
    case spv::OpFMul:
    case spv::OpFDiv:
        return true;
    default:
        return false;
    }
}

/// The same for GLSL.std.450's: those that a result's component doesn't need the others for.
bool IsByComponent(u32 glsl_std_450) {
    constexpr u32 kRound = 1, kFract = 10, kFMin = 37, kSmoothStep = 49, kFma = 50;
    return (glsl_std_450 >= kRound && glsl_std_450 <= kFract) ||
           (glsl_std_450 >= kFMin && glsl_std_450 <= kSmoothStep) || glsl_std_450 == kFma;
}

} // namespace

std::array<u8, 32> ComponentsRead(Words spirv) {
    constexpr std::size_t kHeader = 5;
    constexpr u32 kMostIds = 1 << 20, kNone = ~0u;
    constexpr u8 kEvery = 0xFF;
    std::array<u8, 32> read;
    read.fill(kEvery);
    if (spirv.size() <= kHeader || spirv[0] != spv::MagicNumber || spirv[3] > kMostIds) {
        return read;
    }
    const u32 bound = spirv[3];

    struct Effect {
        u32 function;
        u32 at; ///< an instruction that does something, or that leads through its function
        u32 next;
    };
    struct Call {
        u32 function; ///< that calls
        u32 at;
        u32 callee;
    };
    std::vector<u32> made_at(bound, 0), location(bound, kNone), last_effect(bound, kNone);
    std::vector<bool> with_effect(bound, false), is_input(bound, false), is_vector(bound, false);
    std::vector<Effect> effects;
    std::vector<Call> calls;
    u32 function = 0, entry = 0, glsl = 0; // 0 isn't an id
    const auto has_effect = [&](u32 of, u32 at) {
        effects.push_back({of, at, last_effect[of]});
        last_effect[of] = static_cast<u32>(effects.size() - 1);
    };

    for (std::size_t at = kHeader; at < spirv.size();) {
        const u32 count = spirv[at] >> spv::WordCountShift;
        const auto op = static_cast<spv::Op>(spirv[at] & spv::OpCodeMask);
        if (count == 0 || count > spirv.size() - at) {
            return read;
        }
        const Words operands = spirv.subspan(at + 1, count - 1);
        const u32 here = static_cast<u32>(at);
        at += count;

        if (op == spv::OpDecorate && operands.size() == 3 &&
            operands[1] == spv::DecorationLocation && operands[0] < bound) {
            location[operands[0]] = operands[2];
        }
        if (op == spv::OpEntryPoint) {
            if (entry != 0 || operands.size() < 2 || operands[1] >= bound) {
                return read;
            }
            entry = operands[1];
            continue;
        }
        if (IsAnnotation(op)) {
            continue;
        }

        bool has_result = false, has_type = false;
        spv::HasResultAndType(op, &has_result, &has_type);
        if (!has_result) {
            has_effect(function, here);
            with_effect[function] = with_effect[function] || !IsControlFlow(op);
            continue;
        }
        const std::size_t result_at = has_type ? 1 : 0;
        if (operands.size() <= result_at || operands[result_at] >= bound) {
            return read;
        }
        const u32 result = operands[result_at];
        if (op == spv::OpFunction) {
            function = result;
            continue;
        }
        if (op == spv::OpExtInstImport) {
            glsl = result; // the generators use no other
            continue;
        }
        made_at[result] = here;
        is_vector[result] = op == spv::OpTypeVector;
        if (op == spv::OpVariable && operands.size() > 2) {
            is_input[result] = operands[2] == spv::StorageClassInput;
        } else if (op == spv::OpFunctionCall && operands.size() > 2 && operands[2] < bound) {
            calls.push_back({function, here, operands[2]});
            with_effect[function] = true; // perhaps
        } else if (op >= spv::OpAtomicLoad && op <= spv::OpAtomicXor) {
            has_effect(function, here);
            with_effect[function] = true;
        }
    }
    if (entry == 0) {
        return read;
    }
    for (const Call& call : calls) {
        if (with_effect[call.callee]) {
            has_effect(call.function, call.at);
        }
    }

    // From what has an effect back to what it's made from, and which components of that.
    std::array<u8, 32> found{};
    std::vector<u8> needed(bound, 0);
    std::vector<std::pair<u32, u8>> left;
    const auto need = [&](u32 id, u8 components) {
        if (id < bound && (components & ~needed[id]) != 0) { // else it's a number, or known
            needed[id] |= components;
            left.emplace_back(id, needed[id]);
        }
    };
    const auto need_all = [&](Words ids) {
        for (const u32 id : ids) {
            need(id, kEvery);
        }
    };
    need(entry, kEvery);
    while (!left.empty()) {
        const auto [id, components] = left.back();
        left.pop_back();
        for (u32 i = last_effect[id]; i != kNone; i = effects[i].next) {
            const u32 at = effects[i].at;
            need_all(spirv.subspan(at + 1, (spirv[at] >> spv::WordCountShift) - 1));
        }
        if (is_input[id]) {
            // Without a location it's a built-in, which no vertex shader writes for it.
            if (location[id] != kNone) {
                if (location[id] >= found.size()) {
                    return read;
                }
                found[location[id]] |= components;
            }
            continue;
        }
        const u32 at = made_at[id];
        if (at == 0) {
            continue;
        }
        const auto op = static_cast<spv::Op>(spirv[at] & spv::OpCodeMask);
        const Words all = spirv.subspan(at + 1, (spirv[at] >> spv::WordCountShift) - 1);
        if (op >= spv::OpTypeVoid && op <= spv::OpSpecConstantOp) {
            continue; // types and constants: nothing is read there
        }
        if (all.size() < 3) {
            need_all(all);
            continue;
        }
        const Words from = all.subspan(2); // after the type and the result
        const bool vector = all[0] < bound && is_vector[all[0]];
        if (op == spv::OpLoad) {
            need(from[0], components);
        } else if (op == spv::OpVariable) {
            need_all(from.subspan(1)); // what it starts with
        } else if (op == spv::OpCompositeExtract && from.size() == 2) {
            need(from[0], from[1] < 8 ? static_cast<u8>(1u << from[1]) : kEvery);
        } else if (op == spv::OpCompositeExtract) {
            need(from[0], kEvery);
        } else if (op == spv::OpCompositeInsert && from.size() >= 2) {
            need_all(from.first(2));
        } else if (op == spv::OpVectorShuffle && from.size() > 2 && from[0] < bound) {
            // Numbers from the first's size on are the second's.
            const u32 size = [&] {
                const u32 made = made_at[from[0]];
                const u32 type = made != 0 ? spirv[made + 1] : 0;
                const u32 type_at = type < bound && is_vector[type] ? made_at[type] : 0;
                return type_at != 0 ? spirv[type_at + 3] : 0;
            }();
            for (std::size_t i = 0; i < from.size() - 2; ++i) {
                if (i < 8 && (components >> i & 1) == 0) {
                    continue;
                }
                const u32 which = from[i + 2];
                if (size == 0 || size > 8) {
                    need_all(from.first(2));
                } else if (which < size) {
                    need(from[0], static_cast<u8>(1u << which));
                } else if (which - size < 8) {
                    need(from[1], static_cast<u8>(1u << (which - size)));
                }
            }
        } else if (op == spv::OpCompositeConstruct && vector &&
                   from.size() == spirv[made_at[all[0]] + 3]) { // from scalars
            for (std::size_t i = 0; i < from.size(); ++i) {
                if ((components >> i & 1) != 0) {
                    need(from[i], kEvery);
                }
            }
        } else if (op == spv::OpExtInst && from.size() > 2) {
            const bool same = vector && from[0] == glsl && IsByComponent(from[1]);
            for (const u32 used : from.subspan(2)) {
                need(used, same ? components : kEvery);
            }
        } else if (op == spv::OpVectorTimesScalar && from.size() == 2) {
            need(from[0], components);
            need(from[1], kEvery);
        } else if (vector && IsByComponent(op)) {
            for (const u32 used : from) {
                need(used, components);
            }
        } else {
            need_all(from);
        }
    }
    return found;
}

} // namespace Vulkan

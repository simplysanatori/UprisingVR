// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Test aid: the running game's numbers at every VBlank and its input, both by the emulated clock
// from a save state's load on, so a run at one rate can be laid over a run at another.
// AZAHARFRAME_UPRISING_BENCH=a file of lines (times in emulated seconds after the load):
//   out FILE                                 the table, a line a VBlank
//   watch NAME CHAIN f|u|h|b                 CHAIN: hex, '>' reads a pointer: E14504>8>94
//   in T BUTTONS(hex) CX CY [TX TY]          held from then on
//   dump T FILE                              the game's memory
//   film SECONDS FILE                        the picture that often: time, w, h, grey bytes
//   load SECONDS SLOT                        Load Anyway, that long after the game's first VBlank
//   bits ADDRESS MASK                        hex, kept set from the start
//   refill CHAIN LOW VALUE                   a float over 0 and under LOW becomes VALUE
//   end T

#pragma once

#include <cstdint>

namespace Core {
class System;
}
namespace Kernel {
class Process;
}

namespace UprisingVr::Refresh {

void Bench(Core::System& system, const Kernel::Process& process); ///< at a VBlank

} // namespace UprisingVr::Refresh

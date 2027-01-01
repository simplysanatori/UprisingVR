// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The part of reticle.h that reads the game (the rest has no emulator in it).

#include "common/logging/log.h"
#include "core/core.h"
#include "core/memory.h"
#include "frame_xr/input/kiu_hooks.h"
#include "uprising_vr/menu/reticle.h"

namespace UprisingVr::Menu {

namespace Detail {
void Keep(Reticle reticle);
}

void LookForReticle() {
    static bool found = false;
    static unsigned vblanks = 0;
    if (found || ++vblanks % 30 != 0) {
        return;
    }
    const uint8_t* sheet = Core::System::GetInstance().Memory().GetPhysicalPointer(
        FrameXr::Input::KiuHooks::kReticleTexture);
    if (!sheet) {
        return;
    }
    if (Reticle reticle = ReticleFrom({sheet, kSheetBytes})) {
        LOG_INFO(Frontend, "menu: the game's reticle read after {} VBlanks", vblanks);
        Detail::Keep(std::move(reticle));
        found = true;
    }
}

} // namespace UprisingVr::Menu

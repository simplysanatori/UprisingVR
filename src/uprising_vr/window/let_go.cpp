// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "core/frontend/emu_window.h"
#include "input_common/keyboard.h"
#include "input_common/main.h"
#include "input_common/motion_emu.h"
#include "uprising_vr/window/let_go.h"

namespace UprisingVr::Window {

void LetGoOfGame(Frontend::EmuWindow& window) {
    window.TouchReleased();
    if (auto* motion = InputCommon::GetMotionEmu()) {
        motion->EndTilt();
        motion->EndLook();
    }
    if (auto* keyboard = InputCommon::GetKeyboard()) {
        keyboard->ReleaseAllKeys();
    }
}

} // namespace UprisingVr::Window

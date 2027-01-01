// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include <string>

namespace UprisingVr {

/// Why the app can't start, on the first start's page in a window of its own: nothing of the shared
/// code runs and no folder is needed. When Qt can't open a window, Windows gets a message box.
/// Linux without a display gets nothing, so the caller prints it too. Returns when the player
/// closes it.
void ShowProblem(int& argc, char** argv, const std::string& title, const std::string& line);

} // namespace UprisingVr

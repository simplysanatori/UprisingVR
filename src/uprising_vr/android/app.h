// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The app on a standalone headset (Android). The library is loaded by an activity
// (android/uprising/java), which runs the program on a thread of its own.
//
// The pages before the game (launcher/page_process.h) are an activity too, in a process of its own
// (android:process=":page") with the same library: the game's process starts it, waits for its exit
// code and until the process is gone. So a page's memory, its settings and its headset session are
// gone before the game's own begin, as with a program started again. When the page crashes, Android
// itself gives the game's activity the word.

#pragma once

#include <string>

namespace UprisingVr {

/// The program from its command line on (main.cpp); `main` elsewhere.
int RunApp(int argc, char* argv[]);

namespace Android {

/// Blocking, on the program's thread: the page's exit code, -1 when it crashed or couldn't start.
int RunPage(const char* page, const std::string& game);

/// In a page's process, in place of std::_Exit: Android would take an exit for a crash.
[[noreturn]] void LeavePage(int code);

} // namespace Android
} // namespace UprisingVr

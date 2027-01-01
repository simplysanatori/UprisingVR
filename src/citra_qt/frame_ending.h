// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: the app's end while a question is open. A dialog's exec() is an event loop inside
// whatever opened it (a drop, a menu row, the game's thread waiting for a keyboard), and that code
// goes on when the loop ends. Taking the window and the game away inside the loop leaves it to go
// on with nothing there, so the questions are cancelled first and the end comes after them.

#pragma once

#include <functional>

class QObject;

namespace FrameEnding {

/// Runs `then` once no dialog waits for an answer. At once when none does; else what's open is
/// cancelled, one after the other, and `then` runs when the code that asked is through. After
/// `limit_ms` it runs in any case: a dialog that can't be cancelled doesn't keep the app open.
/// Nothing when `context` is gone before. GUI thread.
void WhenNothingAsks(QObject* context, std::function<void()> then, int limit_ms = 2000);

/// The main window has closed for good: nothing may show a window now (a window that shows takes
/// back Qt's own quit). Ends the event loop, with 0, whatever windows are left.
void End();

/// End() was called.
bool Ending();

} // namespace FrameEnding

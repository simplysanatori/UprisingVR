// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The Qt boxes that are left (can't start, no Vulkan, damaged shaders, a report) look like the
// menu's dialogs: its yellowish paper with round corners in a black frame, no title bar, and text
// and gaps as large as the menu's are in the window now.

#pragma once

#include <QObject>

namespace UprisingVr::Window {

/// An event filter for the application, from its start on: a box can come before the event loop.
class DialogFrame final : public QObject {
public:
    /// `scale`: the menu's dp in the window's (logical) pixels.
    DialogFrame(QObject* parent, float (*scale)()) : QObject(parent), scale_(scale) {}

    bool eventFilter(QObject* object, QEvent* event) override;

private:
    float (*scale_)();
};

} // namespace UprisingVr::Window

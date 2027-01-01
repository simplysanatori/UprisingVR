// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#pragma once

#include "common/frame_app.h"

namespace UprisingVr {

/// Under $XDG_DATA_HOME: the app's own folder; saves, settings and the log are in user/ there.
inline constexpr const char* kDataFolder = "UprisingVR";

/// The app's names in the shared code. Releases are looked for in its own repository, never in
/// Azahar VR's, and the app doesn't put one over itself. It has no place for crash reports: nothing
/// is ever sent.
inline Common::FrameApp::Identity Identity() {
    Common::FrameApp::Identity i;
    i.name = "Uprising VR";
    i.long_name = "Uprising VR";
    i.short_name = "Uprising VR";
    i.id = "uprising-vr";
    i.process = "uprising-vr"; // CMakeLists.txt's OUTPUT_NAME
    i.desktop_comment = "Kid Icarus: Uprising in VR";
    i.qt_organization = "Uprising VR";
    i.qt_domain = "";
    i.qt_application = "Uprising VR";
    i.switch_folder = "UprisingVR";
    i.data_folder = kDataFolder;
    i.reports_folder = "Uprising VR Reports";
    i.project_url = "https://github.com/simplysanatori/UprisingVR";
    i.update_repo = "simplysanatori/UprisingVR";
    i.package_name = "uprising-vr";
    i.frame_package_name = "uprising-vr";
    i.self_update = false;
    i.send_reports = false;
    i.close_with_game = true;
    i.plays_in_window = true;
    i.bare_window = true;
    i.icon = ":/uprising/icon.png";
    i.style = ":/uprising/style.qss";
    i.credits = ":/uprising/credits.md";
    // "" on a standalone headset: its own model's name.
    i.device = Common::FrameProduct::kQuest ? "" : Common::FrameProduct::kPc ? "PC" : "Frame";
    i.one_game = true;
    i.mends_font = true; // the power sets' names and Rotate, Treasure Hunt's rules
    return i;
}

} // namespace UprisingVr

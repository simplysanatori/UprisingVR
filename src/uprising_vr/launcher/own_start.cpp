// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/own_start.h"

#include <filesystem>
#include <fstream>

namespace UprisingVr {

void WriteFirstSettings(const std::string& user) {
    const std::string folder = user + "config/";
    const std::string file = folder + "qt-config.ini";
    std::error_code ec;
    if (std::filesystem::exists(file, ec)) {
        return;
    }
    std::filesystem::create_directories(folder, ec);
    std::ofstream(file, std::ios::binary) << "[Utility]\n"
                                             "async_custom_loading=true\n"
                                             "async_custom_loading\\default=true\n"
                                             "custom_textures=true\n"
                                             "custom_textures\\default=false\n"
                                             "preload_textures=false\n"
                                             "preload_textures\\default=true\n";
}

std::string LastMode(const std::string& data) {
    std::string mode;
    std::ifstream(data + "/mode") >> mode;
    if (mode != "flat") {
        mode = "vr";
    }
    std::error_code ec;
    if (std::filesystem::remove(data + "/flat-running", ec) && mode == "flat") {
        mode = "vr"; // the last start in a window crashed: in VR the player sees it
    }
    return mode;
}

} // namespace UprisingVr

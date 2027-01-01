// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/standalone.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string_view>

#include <fmt/format.h>

#include "common/common_paths.h"
#include "common/file_util.h"
#include "uprising_vr/launcher/azahar_config.h"

namespace UprisingVr::Standalone {

namespace {

constexpr const char* kQtConfig = "qt-config.ini";
/// The player's games, as in Azahar VR's folder (AzaharVrActivity.java makes it).
constexpr const char* kGames = "roms";

std::string Variable(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

/// Azahar VR's user folders, with a slash.
std::vector<std::string> AzaharUsers(const std::string& shared) {
    return {shared + "/AzaharVR/", shared + "/Android/data/org.azaharvr.quest/files/"};
}

} // namespace

GamePlaces Places(const std::string& user, const std::string& shared) {
    GamePlaces places;
    places.saved = user + CONFIG_DIR "/game-path.txt";
    places.own = {user + CONFIG_DIR "/" + kQtConfig, user + SDMC_DIR "/"};
    for (const std::string& azahar : AzaharUsers(shared)) {
        places.azahar.push_back({.config = azahar + CONFIG_DIR "/" + kQtConfig,
                                 .sdmc = azahar + SDMC_DIR "/",
                                 .games = azahar + kGames});
    }
    places.folder = user + kGames;
    // Without the shared storage's name, as a computer shows it on the cable.
    const std::string_view folder = places.folder;
    places.told = fmt::format("the folder {} on your headset",
                              !shared.empty() && folder.starts_with(shared + "/")
                                  ? folder.substr(shared.size() + 1)
                                  : folder);
    return places;
}

std::vector<Copy::AzaharVr> AzaharVrs(const std::string& shared) {
    std::vector<Copy::AzaharVr> out;
    for (const std::string& user : AzaharUsers(shared)) {
        const std::string config = user + CONFIG_DIR "/";
        std::ifstream in(config + kQtConfig, std::ios::binary);
        std::string sdmc =
            ParseAzaharConfig(std::string{std::istreambuf_iterator<char>(in), {}}).sdmc;
        if (sdmc.empty()) {
            sdmc = user + SDMC_DIR "/";
        }
        // Its downloaded packs are in its own folder whichever it uses (AZAHARVR_PACK_DIR).
        out.push_back({.data = user,
                       .config = config,
                       .sdmc = std::move(sdmc),
                       .packs = shared + "/Android/data/org.azaharvr.quest/files/"});
    }
    return out;
}

GamePlaces Places() {
    return Places(FileUtil::GetUserPath(FileUtil::UserPath::UserDir), Variable(kSharedVariable));
}

std::vector<Copy::AzaharVr> AzaharVrs() {
    return AzaharVrs(Variable(kSharedVariable));
}

bool NoFileAccess() {
    return Variable(kNoAccessVariable) == "1";
}

} // namespace UprisingVr::Standalone

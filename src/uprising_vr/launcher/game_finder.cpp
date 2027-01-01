// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/game_finder.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string_view>

#include <fmt/format.h>

#include "common/common_paths.h"
#include "common/file_util.h"
#include "common/string_util.h"
#include "core/file_sys/title_metadata.h"
#include "core/hle/service/fs/archive.h"
#include "core/loader/loader.h"
#include "frame_xr/input/kiu_turn.h"
#include "uprising_vr/launcher/azahar_config.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr {

namespace fs = std::filesystem;

namespace {

constexpr const char* kQtConfig = "qt-config.ini"; // citra_qt/configuration/config.cpp

std::string ReadText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool LooksLikeGame(const fs::path& path) {
    static constexpr std::array<std::string_view, 9> kExtensions{
        ".3ds", ".cci", ".cxi", ".app", ".zcci", ".zcxi", ".bcci", ".bcxi", ".cia"};
    const std::string ext = Common::ToLower(path.extension().string());
    return std::find(kExtensions.begin(), kExtensions.end(), ext) != kExtensions.end();
}

/// The files of a game folder by name, so the same copy is taken every time.
std::vector<std::string> GameFiles(const AzaharConfig::GameDir& dir) {
    std::vector<std::string> files;
    std::set<fs::path> seen; // links between folders may go round
    std::vector<fs::path> open{dir.path};
    while (!open.empty()) {
        const fs::path folder = std::move(open.back());
        open.pop_back();
        std::error_code ec;
        if (const fs::path real = fs::canonical(folder, ec); ec || !seen.insert(real).second) {
            continue;
        }
        fs::directory_iterator it{folder, fs::directory_options::skip_permission_denied, ec};
        for (; !ec && it != fs::directory_iterator{}; it.increment(ec)) {
            std::error_code type;
            if (it->is_directory(type)) {
                if (dir.deep) {
                    open.push_back(it->path());
                }
            } else if (LooksLikeGame(it->path())) {
                files.push_back(it->path().generic_string());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

/// The titles the app can play, the European game first.
std::vector<std::string> InstalledGames(const std::string& sdmc) {
    std::vector<std::string> found;
    for (const auto* build : FrameXr::Input::KiuTurn::kBuilds) {
        if (std::string path = InstalledPath(sdmc, build->title); !path.empty()) {
            found.push_back(std::move(path));
        }
    }
    return found;
}

std::string SdmcOf(const GamePlaces::Emulator& emulator, const AzaharConfig& config) {
    return config.sdmc.empty() ? emulator.sdmc : config.sdmc;
}

} // namespace

const char* SourceName(GameSource source) {
    switch (source) {
    case GameSource::CommandLine:
        return "command line";
    case GameSource::Saved:
        return "last time";
    case GameSource::OwnFolder:
        return "the game's folder";
    case GameSource::Installed:
        return "installed";
    case GameSource::AzaharFolder:
        return "Azahar VR's game folders";
    case GameSource::AzaharInstalled:
        return "installed in Azahar VR";
    }
    return "";
}

GamePlaces DefaultPlaces() {
    if (Standalone::g_on) {
        return Standalone::Places();
    }
    GamePlaces places;
    const std::string config = FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir);
    places.saved = config + "game-path.txt";
    places.own = {config + kQtConfig, FileUtil::GetUserPath(FileUtil::UserPath::SDMCDir)};
#ifdef _WIN32
    // Azahar VR's own folder (FileUtil::SetUserPath), then the ones beside portable copies.
    std::vector<std::string> users{Platform::DataFolder() + "/" EMU_DATA_DIR "/"};
    for (std::string& portable : Platform::PortableAzaharVr()) {
        users.push_back(std::move(portable));
    }
    for (const std::string& azahar : users) {
        places.azahar.push_back({azahar + CONFIG_DIR "/" + kQtConfig, azahar + SDMC_DIR "/"});
    }
#else
    // The Steam Frame's (steam-frame/azaharframe.sh), then the one Azahar VR takes by itself
    // (FileUtil::SetUserPath).
    const std::string frame = FrameAzaharUser();
    places.azahar.push_back({frame + CONFIG_DIR "/" + kQtConfig, frame + SDMC_DIR "/"});
    places.azahar.push_back(
        {FileUtil::GetUserDirectory("XDG_CONFIG_HOME") + "/" EMU_DATA_DIR "/" + kQtConfig,
         FileUtil::GetUserDirectory("XDG_DATA_HOME") + "/" EMU_DATA_DIR "/" SDMC_DIR "/"});
#endif
    places.folder = Platform::HomeFolder() + "/" + kGameFolder;
    return places;
}

std::string InstalledPath(const std::string& sdmc, u64 title) {
    if (sdmc.empty()) {
        return {};
    }
    // As Service::AM::GetTitleContentPath, for any SD card folder: the lowest .tmd is the title's
    // own, and its first content is the game.
    const std::string content =
        fmt::format("{}Nintendo 3DS/{}/{}/title/{:08x}/{:08x}/content/", sdmc, SYSTEM_ID, SDCARD_ID,
                    static_cast<u32>(title >> 32), static_cast<u32>(title));
    std::string tmd_file;
    std::error_code ec;
    for (fs::directory_iterator it{content, ec}; !ec && it != fs::directory_iterator{};
         it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->path().extension() == ".tmd" && (tmd_file.empty() || name < tmd_file)) {
            tmd_file = name;
        }
    }
    FileSys::TitleMetadata tmd;
    if (tmd_file.empty() || tmd.Load(content + tmd_file) != Loader::ResultStatus::Success ||
        tmd.GetContentCount() == 0) {
        return {};
    }
    const std::string path = fmt::format("{}{:08x}.app", content, tmd.GetContentIDByIndex(0));
    return FileUtil::Exists(path) ? path : std::string{};
}

std::string ReadSavedPath(const std::string& file) {
    std::string path = ReadText(file);
    while (path.ends_with('\n')) {
        path.pop_back();
    }
    return path;
}

bool WriteSavedPath(const std::string& file, const std::string& path) {
    std::error_code ec;
    fs::create_directories(fs::path(file).parent_path(), ec);
    const std::string temporary = fmt::format("{}.new{}", file, Platform::ProcessId());
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << path << '\n';
        out.flush();
        if (!out) {
            out.close();
            fs::remove(temporary, ec);
            return false;
        }
    }
    fs::rename(temporary, file, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return false;
    }
    return true;
}

FoundGame FindGame(const std::string& asked, const GamePlaces& places) {
    FoundGame found;
    std::optional<FoundGame> wrong; // the first Kid Icarus that can't be played
    const auto usable = [&](const std::string& path, GameSource source) {
        found.source = source;
        found.game = CheckGame(path);
        if (found.game.Usable()) {
            found.path = path;
            return true;
        }
        if (!wrong && (source == GameSource::CommandLine || source == GameSource::OwnFolder ||
                       found.game.IsTheGame())) {
            wrong = found;
            wrong->message = MessageFor(found.game.check);
            wrong->wrong = found.game.check == GameCheck::Missing ? std::string{} : path;
        }
        return false;
    };

    if (!asked.empty()) {
        std::error_code ec;
        const fs::path absolute = fs::absolute(asked, ec); // it's saved for the next start
        return usable(ec ? asked : absolute.generic_string(), GameSource::CommandLine) ? found
                                                                                       : *wrong;
    }
    const std::string saved = ReadSavedPath(places.saved);
    if (!saved.empty() && usable(saved, GameSource::Saved)) {
        return found;
    }
    const bool saved_gone = !saved.empty() && found.game.check == GameCheck::Missing;
    if (!places.folder.empty()) {
        for (const std::string& path : GameFiles({places.folder, false})) {
            if (usable(path, GameSource::OwnFolder)) {
                return found;
            }
        }
    }

    for (const std::string& path :
         InstalledGames(SdmcOf(places.own, ParseAzaharConfig(ReadText(places.own.config))))) {
        if (usable(path, GameSource::Installed)) {
            return found;
        }
    }
    for (const GamePlaces::Emulator& azahar : places.azahar) {
        const AzaharConfig config = ParseAzaharConfig(ReadText(azahar.config));
        for (const AzaharConfig::GameDir& dir : config.game_dirs) {
            for (const std::string& path : GameFiles(dir)) {
                if (usable(path, GameSource::AzaharFolder)) {
                    return found;
                }
            }
        }
        if (!azahar.games.empty()) {
            for (const std::string& path : GameFiles({azahar.games, true})) {
                if (usable(path, GameSource::AzaharFolder)) {
                    return found;
                }
            }
        }
        for (const std::string& path : InstalledGames(SdmcOf(azahar, config))) {
            if (usable(path, GameSource::AzaharInstalled)) {
                return found;
            }
        }
    }
    if (wrong) {
        return *wrong;
    }
    found = {};
    found.message = saved_gone ? MessageFor(GameCheck::Missing) : kNoGameMessage;
    return found;
}

} // namespace UprisingVr

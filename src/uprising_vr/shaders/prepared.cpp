// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/shaders/prepared.h"

#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

#include <fmt/format.h>

#include "common/atomic_file.h"
#include "common/file_util.h"
#include "common/hash.h"
#include "common/settings.h"

namespace UprisingVr::Shaders {

namespace {

constexpr const char* kFile = "config/prepare-shaders.txt";

/// What changes a shader or a pipeline, with the value it has when nobody set it.
const std::array<std::pair<std::string_view, std::string>, 9>& Defaults() {
    static const auto defaults = [] {
        const auto& values = Settings::values;
        const auto text = [](const auto& setting) {
            return std::pair{std::string_view{setting.GetLabel()},
                             fmt::format("{}", setting.GetDefault())};
        };
        const auto number = [](const auto& setting) {
            return std::pair{std::string_view{setting.GetLabel()},
                             fmt::format("{}", static_cast<u32>(setting.GetDefault()))};
        };
        return std::array{number(values.graphics_api),         text(values.physical_device),
                          text(values.spirv_shader_gen),       text(values.disable_spirv_optimizer),
                          text(values.shaders_fast_precision), text(values.shaders_accurate_mul),
                          text(values.use_disk_shader_cache),  number(values.antialiasing),
                          text(values.vr_foveated_rendering)};
    }();
    return defaults;
}

/// "name=value" with `name` up to the first '='.
std::pair<std::string_view, std::string_view> Split(std::string_view line) {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    const std::size_t equals = line.find('=');
    return equals == std::string_view::npos
               ? std::pair{line, std::string_view{}}
               : std::pair{line.substr(0, equals), line.substr(equals + 1)};
}

} // namespace

Prepared ReadPrepared(const std::string& user) {
    Prepared prepared;
    std::ifstream in(user + kFile, std::ios::binary);
    bool said = false;
    for (std::string line; std::getline(in, line);) {
        const auto [name, value] = Split(line);
        if (name == "wanted") {
            prepared.wish = value == "yes"  ? Prepared::Wish::Yes
                            : value == "no" ? Prepared::Wish::No
                                            : Prepared::Wish::Unasked;
        } else if (name == "vr") {
            prepared.vr = value;
        } else if (name == "flat") {
            prepared.flat = value;
        } else if (name == "unfinished") {
            prepared.unfinished = value == "yes";
            said = true;
        } else if (name == "cache") {
            prepared.cache = value;
        } else if (name == "cache_size") {
            std::from_chars(value.data(), value.data() + value.size(), prepared.cache_size);
        }
    }
    // The first builds that had this didn't say how it ended, and it could take SteamVR with it.
    prepared.unfinished = prepared.unfinished || (!said && prepared.wish == Prepared::Wish::Yes);
    return prepared;
}

bool WritePrepared(const std::string& user, const Prepared& prepared) {
    std::error_code ec;
    std::filesystem::create_directories(user + "config", ec);
    std::string text;
    if (prepared.wish != Prepared::Wish::Unasked) {
        text += prepared.wish == Prepared::Wish::Yes ? "wanted=yes\n" : "wanted=no\n";
    }
    text += fmt::format("vr={}\nflat={}\n", prepared.vr, prepared.flat);
    if (!prepared.cache.empty()) {
        text += fmt::format("cache={}\ncache_size={}\n", prepared.cache, prepared.cache_size);
    }
    text += prepared.unfinished ? "unfinished=yes\n" : "unfinished=no\n";
    return Common::WriteFileAtomic(user + kFile, text);
}

bool Wanted(const std::string& user) {
    return ReadPrepared(user).wish == Prepared::Wish::Yes;
}

void Want(const std::string& user, bool wanted) {
    Prepared prepared = ReadPrepared(user);
    prepared.wish = wanted ? Prepared::Wish::Yes : Prepared::Wish::No;
    prepared.unfinished = false; // the player asks for another one
    WritePrepared(user, prepared);
}

std::string KeyFor(std::string_view list, std::string_view drivers, std::string_view app,
                   std::string_view settings, std::string_view game, bool vr) {
    // As QtConfig reads them: a default is a value nobody set, and the game's own count only where
    // they say so.
    const auto lines = [](std::string_view text) {
        std::map<std::string, std::string, std::less<>> found;
        std::istringstream in{std::string{text}};
        for (std::string line; std::getline(in, line);) {
            const auto [name, value] = Split(line);
            found.insert_or_assign(std::string{name}, std::string{value});
        }
        return found;
    };
    const auto global = lines(settings), own = lines(game);
    const auto is = [](const auto& all, std::string_view name, std::string_view what,
                       std::string_view value) {
        const auto it = all.find(fmt::format("{}\\{}", name, what));
        return it != all.end() && it->second == value;
    };
    std::string all = fmt::format("{}\n{}\n{}\n", drivers, app, vr ? "vr" : "flat");
    for (const auto& [name, by_default] : Defaults()) {
        const auto& from = is(own, name, "use_global", "false") ? own : global;
        const auto it = from.find(name);
        if (it != from.end() && it->second != by_default && !is(from, name, "default", "true")) {
            all += fmt::format("{}={}\n", name, it->second);
        }
    }
    return fmt::format("{:016x}{:016x}", Common::ComputeHash64(list.data(), list.size()),
                       Common::ComputeHash64(all.data(), all.size()));
}

bool Done(const std::string& user, const Prepared& prepared, const std::string& key, bool vr) {
    if (key.empty() || key != (vr ? prepared.vr : prepared.flat)) {
        return false;
    }
    const std::string cache = user + prepared.cache;
    return prepared.cache.empty() ||
           (FileUtil::Exists(cache) && FileUtil::GetSize(cache) >= prepared.cache_size / 4 * 3);
}

bool Asks(const Prepared& prepared) {
    return prepared.wish == Prepared::Wish::Unasked || prepared.unfinished;
}

bool Needed(const std::string& user, const Prepared& prepared, const std::string& key, bool vr) {
    return prepared.wish != Prepared::Wish::No && !Done(user, prepared, key, vr);
}

} // namespace UprisingVr::Shaders

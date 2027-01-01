// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/azahar_config.h"

#include <charconv>
#include <map>

#include "common/file_util.h"
#include "common/string_util.h"
#include "uprising_vr/platform.h"

namespace UprisingVr {

namespace {

int HexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

} // namespace

std::string FrameAzaharUser() {
    return Platform::DataFolder() + "/AzaharFrame/user/";
}

std::string IniValue(std::string_view raw) {
    std::string out;
    std::u16string units; // \xNNNN is a UTF-16 unit; two in a row can be one character
    const auto flush = [&] {
        if (!units.empty()) {
            out += Common::UTF16ToUTF8(units);
            units.clear();
        }
    };
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char c = raw[i];
        if (c == '"') { // around the value; one inside is \"
            continue;
        }
        if (c != '\\' || i + 1 == raw.size()) {
            flush();
            out += c;
            continue;
        }
        const char e = raw[++i];
        if (e == 'x') {
            unsigned unit = 0;
            int digits = 0;
            while (digits < 4 && i + 1 < raw.size() && HexDigit(raw[i + 1]) >= 0) {
                unit = unit * 16 + static_cast<unsigned>(HexDigit(raw[++i]));
                digits++;
            }
            units += static_cast<char16_t>(unit);
            continue;
        }
        flush();
        out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
    }
    flush();
    if (out.starts_with("@@")) { // a text that starts with @
        out.erase(0, 1);
    }
    return out;
}

AzaharConfig ParseAzaharConfig(std::string_view text) {
    constexpr std::string_view kDirs = "Paths\\gamedirs\\";
    AzaharConfig config;
    std::map<int, AzaharConfig::GameDir> dirs;
    std::string group, sdmc;
    bool custom_storage = false;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        if (line.starts_with('[')) {
            group = line;
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        std::string_view key = line.substr(0, eq);
        const std::string_view value = line.substr(eq + 1);
        if (group == "[Data%20Storage]") {
            if (key == "use_custom_storage") {
                custom_storage = value == "true";
            } else if (key == "sdmc_directory") {
                sdmc = IniValue(value);
            }
        } else if (group == "[UI]" && key.starts_with(kDirs)) {
            key.remove_prefix(kDirs.size());
            int n = 0;
            const auto [rest, error] = std::from_chars(key.data(), key.data() + key.size(), n);
            if (error != std::errc{}) {
                continue; // size=
            }
            key.remove_prefix(static_cast<std::size_t>(rest - key.data()));
            if (key == "\\path") {
                dirs[n].path = IniValue(value);
            } else if (key == "\\deep_scan") {
                dirs[n].deep = value == "true";
            }
        }
    }
    for (auto& [n, dir] : dirs) {
        if (Platform::IsAbsolute(dir.path)) { // INSTALLED and SYSTEM are no folders
            config.game_dirs.push_back(std::move(dir));
        }
    }
    if (custom_storage && Platform::IsAbsolute(sdmc)) {
        config.sdmc = sdmc.ends_with('/') || sdmc.ends_with('\\') ? sdmc : sdmc + '/';
    }
    return config;
}

} // namespace UprisingVr

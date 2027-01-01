// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "common/state_paths.h"

#include <algorithm>
#include <optional>

#include "common/file_util.h"

namespace Common::StatePaths {

namespace {

bool IsHex(std::string_view text) {
    return std::ranges::all_of(text, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}

/// Whether `path` has a folder with a name of `digits` hex digits at `at`; `at` goes past its
/// slash.
bool SkipId(std::string_view path, std::size_t& at, std::size_t digits) {
    if (path.size() <= at + digits || path[at + digits] != '/' || !IsHex(path.substr(at, digits))) {
        return false;
    }
    at += digits + 1;
    return true;
}

/// Where the last folder `name` ("data/") starts that `rest` agrees with, told where it ends.
template <typename Rest>
std::optional<std::size_t> FindLast(std::string_view path, std::string_view name, Rest rest) {
    for (std::size_t at = path.rfind(name); at != path.npos;
         at = at == 0 ? path.npos : path.rfind(name, at - 1)) {
        const bool folder = at == 0 || path[at - 1] == '/' || path[at - 1] == '\\';
        if (folder && rest(at + name.size())) {
            return at;
        }
    }
    return std::nullopt;
}

std::string Join(const std::string& root, std::string_view rest) {
    return std::string(root).append(rest);
}

} // namespace

Roots OurRoots() {
    using FileUtil::UserPath;
    return {FileUtil::GetUserPath(UserPath::SDMCDir), FileUtil::GetUserPath(UserPath::NANDDir),
            FileUtil::GetUserPath(UserPath::LoadDir)};
}

std::string SaveHere(std::string_view saved, const Roots& roots) {
    constexpr std::size_t kId = 32;
    const auto sd = FindLast(saved, "Nintendo 3DS/", [&](std::size_t at) {
        return SkipId(saved, at, kId) && SkipId(saved, at, kId);
    });
    const auto nand = FindLast(saved, "data/", [&](std::size_t at) {
        return SkipId(saved, at, kId) && (saved.substr(at).starts_with("extdata/") ||
                                          saved.substr(at).starts_with("sysdata/"));
    });
    // The later one: a user folder can itself be inside a folder with such a name.
    if (sd && (!nand || *sd > *nand)) {
        return Join(roots.sdmc, saved.substr(*sd));
    }
    if (nand) {
        return Join(roots.nand, saved.substr(*nand));
    }
    return std::string(saved);
}

std::string NandHere(std::string_view saved, const Roots& roots) {
    return Join(roots.nand, saved.ends_with("/ro/") ? "ro/" : "rw/");
}

std::string ModsHere(std::string_view saved, const Roots& roots) {
    const auto mods =
        FindLast(saved, "mods/", [&](std::size_t at) { return SkipId(saved, at, 16); });
    return mods ? Join(roots.load, saved.substr(*mods)) : std::string(saved);
}

std::string PluginHere(std::string_view saved, std::string_view asked, const Roots& roots) {
    if (asked.size() > 1 && saved.ends_with(asked.substr(1))) {
        return Join(roots.sdmc, asked.substr(1));
    }
    const auto luma = FindLast(saved, "luma/plugins/", [](std::size_t) { return true; });
    return luma ? Join(roots.sdmc, saved.substr(*luma)) : std::string(saved);
}

bool IsOurs(std::string_view path, const Roots& roots) {
    const auto in = [&](const std::string& root) {
        return !root.empty() && path.starts_with(root);
    };
    return in(roots.sdmc) || in(roots.nand);
}

} // namespace Common::StatePaths

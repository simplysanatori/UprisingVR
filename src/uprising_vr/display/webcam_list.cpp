// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include "uprising_vr/display/webcam_list.h"

namespace UprisingVr::Display {

namespace {

std::string LineOf(const std::filesystem::path& file) {
    std::ifstream in(file);
    std::string line;
    std::getline(in, line);
    return line;
}

/// Nothing: udev doesn't say.
std::string Capabilities(const std::string& udev, const std::string& number) {
    std::ifstream in(std::filesystem::path(udev) / ("c" + number));
    constexpr std::string_view kKey = "E:ID_V4L_CAPABILITIES=";
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with(kKey)) {
            return line.substr(kKey.size());
        }
    }
    return {};
}

} // namespace

std::vector<WebcamAt> WebcamsIn(const std::string& sys, const std::string& udev) {
    std::vector<WebcamAt> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(sys, error)) {
        const std::string file = entry.path().filename().string();
        constexpr std::string_view kVideo = "video";
        int device = 0;
        if (!file.starts_with(kVideo) ||
            std::from_chars(file.data() + kVideo.size(), file.data() + file.size(), device).ec !=
                std::errc{}) {
            continue;
        }
        const std::string can = Capabilities(udev, LineOf(entry.path() / "dev"));
        if (can.empty() ? LineOf(entry.path() / "index") != "0"
                        : can.find(":capture:") == can.npos) {
            continue;
        }
        const std::string name = LineOf(entry.path() / "name");
        out.push_back({name.empty() ? file : name, device});
    }
    std::ranges::sort(out, {}, &WebcamAt::device);
    std::map<std::string, int> seen;
    for (WebcamAt& webcam : out) {
        if (const int nth = ++seen[webcam.name]; nth > 1) {
            webcam.name += " " + std::to_string(nth);
        }
    }
    return out;
}

} // namespace UprisingVr::Display

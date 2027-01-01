// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include <fmt/format.h>
#include "uprising_vr/one_screen/aim/values.h"
#include "uprising_vr/read_number.h"

namespace UprisingVr::Aim {

std::span<const Row> Rows() {
    // The speeds' ranges and the dead zone are UprisingHack's (MIT; fearkov, Patrick Mill).
    static constexpr std::array<Row, 16> rows{{
        {"land_mouse", &Values::land_mouse, nullptr, 0, 1},
        {"mouse_land", nullptr, &Values::mouse_land, 0.1f, 5.0f},
        {"stick_air", nullptr, &Values::stick_air, 0.25f, 3.0f},
        {"stick_land", nullptr, &Values::stick_land, 0.25f, 3.0f},
        {"gyro_air", nullptr, &Values::gyro_air, 0.25f, 4.0f},
        {"gyro_land", nullptr, &Values::gyro_land, 0.25f, 4.0f},
        {"stick_dead_zone", nullptr, &Values::stick_dead_zone, 0.15f, 0.5f},
        {"gyro", &Values::gyro, nullptr, 0, 2},
        {"gyro_button", &Values::gyro_button, nullptr, 0, kGyroButtons.size() - 1},
        {"screen_stick", &Values::screen_stick, nullptr, 0, 1},
        {"mouse_invert_x", &Values::mouse_invert_x, nullptr, 0, 1},
        {"stick_invert_x", &Values::stick_invert_x, nullptr, 0, 1},
        {"gyro_invert_x", &Values::gyro_invert_x, nullptr, 0, 1},
        {"mouse_invert_y", &Values::mouse_invert_y, nullptr, 0, 1},
        {"stick_invert_y", &Values::stick_invert_y, nullptr, 0, 1},
        {"gyro_invert_y", &Values::gyro_invert_y, nullptr, 0, 1},
    }};
    return rows;
}

void Read(std::string_view text, Values& values) {
    while (!text.empty()) {
        const auto end = text.find_first_of("\n,");
        std::string_view line = text.substr(0, end);
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.remove_suffix(1);
        }
        const auto eq = line.find('=');
        if (eq == line.npos) {
            continue;
        }
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        float number = 0.0f;
        if (!ReadNumber(value, number)) {
            continue;
        }
        for (const Row& row : Rows()) {
            if (key != row.key) {
                continue;
            }
            number = std::clamp(number, row.min, row.max);
            if (row.whole) {
                values.*row.whole = static_cast<int>(std::lround(number));
            } else {
                values.*row.number = number;
            }
        }
    }
}

std::string Write(const Values& values) {
    std::string out;
    for (const Row& row : Rows()) {
        out += row.whole ? fmt::format("{}={}\n", row.key, values.*row.whole)
                         : fmt::format("{}={}\n", row.key, values.*row.number);
    }
    return out;
}

} // namespace UprisingVr::Aim

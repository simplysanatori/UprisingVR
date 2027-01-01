// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/data/settings_part.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <fmt/format.h>

namespace UprisingVr::Copy {

namespace {

// Sorted, to be read and searched. A test checks each one against the settings themselves.
constexpr auto kGlobalKeys = std::to_array<std::string_view>({
    // the headset, and how the app sits in it
    "vr_background",
    "vr_bfi_set_dynamic_resolution",
    "vr_bfi_set_panel",
    "vr_chroma_key_color",
    "vr_controller_type",
    "vr_controllers_in_front",
    "vr_dynamic_resolution",
    "vr_foveated_rendering",
    "vr_foveation_inner_radius",
    "vr_foveation_middle_radius",
    "vr_foveation_middle_rate",
    "vr_foveation_outer_rate",
    "vr_immersive_offset_x",
    "vr_immersive_offset_y",
    "vr_last_ipd_mm",
    "vr_menu_sounds",
    "vr_motion_clarity_immersive",
    "vr_motion_clarity_match_bottom",
    "vr_motion_clarity_normal",
    "vr_pointer_dot",
    "vr_refresh_rate",
    "vr_show_controllers",
    "vr_show_stats",
    "vr_stats_position",
    "vr_use_all_cpu_cores",
    "vr_wrist_side",
    // the controls ([Controls] has the buttons)
    "vr_bottom_screen_reticle",
    "vr_face_buttons",
    "vr_gyro_aim",
    "vr_gyro_sensitivity",
    "vr_hint_mouse_shown",
    "vr_hint_reticle_shown",
    "vr_motion_controls",
    "vr_pc_face_buttons",
    "vr_reticle_at_edge",
    "vr_reticle_center_until_pressed",
    "vr_reticle_edge_cstick",
    "vr_reticle_speed",
    "vr_reticle_stick_moves",
    "vr_share_buttons",
    "vr_touchpad_side",
    "vr_touchpad_touch",
    "vr_touchpad_touch_left",
    // this game, set for every game
    "vr_angels_aim_intro_shown",
    "vr_kiu_60fps",
    "vr_kiu_arm",
    "vr_kiu_bar_across",
    "vr_kiu_bar_height",
    "vr_kiu_bottom_hud_hearts",
    "vr_kiu_bottom_hud_items",
    "vr_kiu_bottom_hud_popup",
    "vr_kiu_bottom_opacity",
    "vr_kiu_bottom_screen",
    "vr_kiu_bottom_size",
    "vr_kiu_bottom_x",
    "vr_kiu_bottom_y",
    "vr_kiu_cutscenes",
    "vr_kiu_dodge",
    "vr_kiu_game_camera",
    "vr_kiu_hide_off_hand",
    "vr_kiu_hud",
    "vr_kiu_hud_across",
    "vr_kiu_hud_height",
    "vr_kiu_hud_linked",
    "vr_kiu_hud_opacity",
    "vr_kiu_hud_size",
    "vr_kiu_marker_size",
    "vr_kiu_over_shoulder",
    "vr_kiu_pit_opacity",
    "vr_kiu_portraits_across",
    "vr_kiu_portraits_both",
    "vr_kiu_portraits_height",
    "vr_kiu_portraits_linked",
    "vr_kiu_power_menu",
    "vr_kiu_power_menu_across",
    "vr_kiu_power_menu_height",
    "vr_kiu_power_menu_opacity",
    "vr_kiu_reticle_size",
    "vr_kiu_score_across",
    "vr_kiu_score_height",
    "vr_kiu_snap_turn",
    "vr_kiu_stick_click",
    "vr_kiu_subtitle_height",
    "vr_kiu_subtitle_size",
    "vr_kiu_talk_panel",
    "vr_kiu_talk_portraits",
    "vr_kiu_talk_portraits_opacity",
    "vr_kiu_trigger_layout",
    "vr_kiu_wrist_along",
    "vr_kiu_wrist_angle",
    "vr_kiu_wrist_angle_from",
    "vr_kiu_wrist_screen",
    "vr_light_gun_flash",
    "vr_light_gun_grip",
    "vr_light_gun_laser",
    "vr_light_gun_lock",
    "vr_light_gun_muzzle_flash_size",
    "vr_light_gun_projectile",
    "vr_light_gun_projectile_opacity",
    "vr_light_gun_projectile_size",
    "vr_light_gun_projectile_speed",
    "vr_light_gun_recoil",
    "vr_light_gun_recoil_charged",
    "vr_light_gun_recoil_rapid",
    "vr_light_gun_turn_speed",
    "vr_light_gun_turn_speed_vertical",
    "vr_light_gun_turn_zone",
    "vr_light_gun_turn_zone_from",
    "vr_light_gun_weapon",
    "vr_light_gun_weapon_opacity",
    "vr_light_gun_weapon_scale",
    "vr_light_gun_weapon_size",
});

constexpr auto kPackKeys = std::to_array<std::string_view>({
    "async_custom_loading",
    "custom_textures",
    "preload_textures",
});

constexpr std::string_view kControls = "Controls";

struct Section {
    std::string name;
    std::vector<std::pair<std::string, std::string>> values; ///< the key as written, the raw value
};
using Ini = std::vector<Section>;

std::vector<std::string_view> Lines(std::string_view text) {
    std::vector<std::string_view> out;
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        if (!line.empty()) {
            out.push_back(line);
        }
    }
    return out;
}

Section& In(Ini& ini, std::string_view name) {
    const auto it = std::ranges::find(ini, name, &Section::name);
    return it != ini.end() ? *it : ini.emplace_back(Section{std::string{name}, {}});
}

const Section* Find(const Ini& ini, std::string_view name) {
    const auto it = std::ranges::find(ini, name, &Section::name);
    return it != ini.end() ? &*it : nullptr;
}

Ini Parse(std::string_view text) {
    Ini ini;
    Section* now = nullptr;
    for (const std::string_view line : Lines(text)) {
        if (line.front() == '[' && line.back() == ']') {
            now = &In(ini, line.substr(1, line.size() - 2));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == line.npos || line.front() == ';') {
            continue;
        }
        if (now == nullptr) {
            now = &In(ini, "General"); // as QSettings takes them
        }
        now->values.emplace_back(line.substr(0, eq), line.substr(eq + 1));
    }
    return ini;
}

std::string Text(const Ini& ini) {
    std::string out;
    for (const Section& section : ini) {
        if (section.values.empty()) {
            continue;
        }
        out += fmt::format("{}[{}]\n", out.empty() ? "" : "\n", section.name);
        for (const auto& [key, value] : section.values) {
            out += fmt::format("{}={}\n", key, value);
        }
    }
    return out;
}

/// "vr_kiu_hud" of "vr_kiu_hud\use_global".
std::string_view Setting(std::string_view key) {
    return key.substr(0, key.find('\\'));
}

/// A whole number, written plainly or as QSettings writes a 64-bit one:
/// @Variant(\0\0\0\x84\0\0\0\0\0\0\0\x4). Bytes that are letters or digits stand as themselves.
std::optional<u64> Number(std::string_view raw) {
    u64 plain = 0;
    if (const auto [end, error] = std::from_chars(raw.data(), raw.data() + raw.size(), plain);
        error == std::errc{} && end == raw.data() + raw.size()) {
        return plain;
    }
    constexpr std::string_view kStart = "@Variant(";
    if (raw.size() >= 2 && raw.front() == '"' && raw.back() == '"') {
        raw = raw.substr(1, raw.size() - 2);
    }
    if (!raw.starts_with(kStart) || !raw.ends_with(')')) {
        return std::nullopt;
    }
    raw = raw.substr(kStart.size(), raw.size() - kStart.size() - 1);
    std::vector<u8> bytes;
    for (std::size_t i = 0; i < raw.size();) {
        if (raw[i] != '\\' || i + 1 == raw.size()) {
            bytes.push_back(static_cast<u8>(raw[i++]));
        } else if (raw[i + 1] == 'x') {
            unsigned value = 0;
            const char* from = raw.data() + i + 2;
            const auto [end, error] = std::from_chars(from, raw.data() + raw.size(), value, 16);
            if (error != std::errc{}) {
                return std::nullopt;
            }
            bytes.push_back(static_cast<u8>(value));
            i = static_cast<std::size_t>(end - raw.data());
        } else {
            constexpr std::string_view kNames = "abfnrtv0\"\\";
            constexpr std::string_view kBytes{"\a\b\f\n\r\t\v\0\"\\", 10};
            const auto at = kNames.find(raw[i + 1]);
            if (at == kNames.npos) {
                return std::nullopt;
            }
            bytes.push_back(static_cast<u8>(kBytes[at]));
            i += 2;
        }
    }
    if (bytes.size() != 12) { // the type, then the number, both big-endian
        return std::nullopt;
    }
    u64 value = 0;
    for (std::size_t i = 4; i < bytes.size(); ++i) {
        value = value << 8 | bytes[i];
    }
    return value;
}

bool Has(std::span<const std::string_view> keys, std::string_view key) {
    return std::ranges::find(keys, key) != keys.end();
}

/// The title a line of the screens' places starts with; "" for a comment.
std::string_view TitleOf(std::string_view line) {
    const std::string_view title = line.substr(0, line.find(' '));
    return title.size() == 16 && title.find_first_not_of("0123456789abcdefABCDEF") == title.npos
               ? title
               : std::string_view{};
}

} // namespace

std::span<const std::string_view> GlobalKeys() {
    return kGlobalKeys;
}

std::span<const std::string_view> PackKeys() {
    return kPackKeys;
}

std::string GlobalPart(std::string_view ini, bool with_pack) {
    const Ini all = Parse(ini);
    Ini part;
    const auto take = [&](std::string_view name, std::span<const std::string_view> keys) {
        if (const Section* section = Find(all, name)) {
            for (const auto& value : section->values) {
                if (Has(keys, Setting(value.first))) {
                    In(part, name).values.push_back(value);
                }
            }
        }
    };
    if (const Section* controls = Find(all, kControls)) {
        part.push_back(*controls);
    }
    if (with_pack) {
        take("Utility", kPackKeys);
    }
    take("VR", kGlobalKeys);
    return Text(part);
}

std::string GamePart(std::string_view ini) {
    Ini all = Parse(ini);
    for (Section& section : all) {
        if (section.name != "VR") {
            continue;
        }
        // The game has 3D of its own: 3D Conversion has no row here to turn it off again.
        std::set<std::string, std::less<>> drop{"vr_custom_shader", "vr_holo_window",
                                                "vr_synthetic_3d", "vr_synthetic_3d_mode"};
        for (const auto& [key, value] : section.values) {
            if (key == "vr_immersive_mode") {
                if (Number(value) != 4u) {
                    drop.insert(key);
                }
            }
        }
        std::erase_if(section.values,
                      [&](const auto& value) { return drop.contains(Setting(value.first)); });
    }
    return Text(all);
}

std::string MergeIni(std::string_view ours, std::string_view part) {
    Ini out = Parse(ours);
    for (const Section& section : Parse(part)) {
        Section& mine = In(out, section.name);
        if (section.name == kControls) {
            mine = section;
            continue;
        }
        // A value goes with all its lines, so an old "is the default" doesn't stay beside it.
        std::set<std::string, std::less<>> settings;
        for (const auto& value : section.values) {
            settings.insert(std::string{Setting(value.first)});
        }
        std::erase_if(mine.values,
                      [&](const auto& value) { return settings.contains(Setting(value.first)); });
        mine.values.insert(mine.values.end(), section.values.begin(), section.values.end());
    }
    return Text(out);
}

std::string LinesOf(std::string_view text, u64 title) {
    const std::string id = fmt::format("{:016x}", title); // no letters in this game's, so any case
    std::string out;
    for (const std::string_view line : Lines(text)) {
        if (TitleOf(line) == id) {
            out += fmt::format("{}\n", line);
        }
    }
    return out;
}

std::string MergeLines(std::string_view ours, std::string_view lines) {
    std::set<std::string_view> titles;
    for (const std::string_view line : Lines(lines)) {
        titles.insert(TitleOf(line));
    }
    std::string out;
    for (const std::string_view line : Lines(ours)) {
        const std::string_view title = TitleOf(line);
        if (title.empty() || !titles.contains(title)) {
            out += fmt::format("{}\n", line);
        }
    }
    return out += lines;
}

} // namespace UprisingVr::Copy

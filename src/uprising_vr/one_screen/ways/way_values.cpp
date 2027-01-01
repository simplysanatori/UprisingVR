// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <charconv>
#include <type_traits>
#include <vector>
#include <fmt/format.h>
#include "common/frame_way.h"
#include "common/settings.h"
#include "uprising_vr/display/values.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "uprising_vr/one_screen/prompts/app.h"
#include "uprising_vr/one_screen/shape/view_angle.h"
#include "uprising_vr/one_screen/ways/way_values.h"
#include "uprising_vr/play/values.h"
#include "uprising_vr/read_number.h"
#include "video_core/kiu_effects.h"

namespace UprisingVr::Ways {

namespace {

template <typename T>
std::string ToText(const T& v) {
    if constexpr (std::is_same_v<T, bool>) {
        return v ? "1" : "0";
    } else {
        return fmt::format("{}", v);
    }
}

template <typename T>
bool FromText(std::string_view text, T& v) {
    if constexpr (std::is_same_v<T, bool>) {
        v = text == "1";
        return text == "1" || text == "0";
    } else if constexpr (std::is_same_v<T, float>) {
        return ReadNumber(text, v);
    } else {
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), v);
        return error == std::errc{} && end == text.data() + text.size();
    }
}

struct Row {
    std::string key;
    std::string (*get)();
    bool (*set)(std::string_view); ///< true: it changed
    /// Starting values: Angel's Aim, the big screen, the window.
    std::array<std::string, 3> start;
};

template <auto Member, typename T>
Row Make(T aim, T screen, T window) {
    const auto& s = Settings::values.*Member;
    return {std::string{s.GetLabel()},
            [] { return ToText((Settings::values.*Member).GetValue()); },
            [](std::string_view text) {
                auto& setting = Settings::values.*Member;
                std::remove_cvref_t<decltype(setting.GetValue())> v{};
                if (!FromText(text, v) || setting.GetValue() == v) {
                    return false;
                }
                setting.SetValue(v);
                return true;
            },
            {ToText(aim), ToText(screen), ToText(window)}};
}

/// One of play/values.h's.
template <auto& Value, const Play::Range& In>
Row PlayNumber(const char* key) {
    return {key,
            [] { return ToText(Value.load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                uint32_t v{};
                return FromText(text, v) && Value.exchange(In.Fit(v)) != In.Fit(v);
            },
            {ToText(In.game), ToText(In.game), ToText(In.game)}};
}
template <std::atomic<bool>& Value>
Row Flag(const char* key, bool start) {
    return {key,
            [] { return ToText(Value.load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                bool v{};
                return FromText(text, v) && Value.exchange(v) != v;
            },
            {ToText(start), ToText(start), ToText(start)}};
}

/// A part of the HUD, kept as shown or not.
template <Hud::Own Part>
Row PartRow(const char* key) {
    return {key,
            [] { return ToText(!Hud::Hidden(Part)); },
            [](std::string_view text) {
                bool shown{};
                return FromText(text, shown) &&
                       Hud::g_hidden[static_cast<std::size_t>(Part)].exchange(!shown) == shown;
            },
            {"1", "1", "1"}};
}

#define ROW(member, ...) Make<&Settings::Values::member>(__VA_ARGS__)

/// One of display/values.h: from `First` on, which it starts with, and under `Count`.
template <auto& Value, uint32_t Count, uint32_t First = 0>
Row Number(const char* key) {
    return {key,
            [] { return ToText(Value.load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                uint32_t v{};
                return FromText(text, v) && v >= First && v < Count && Value.exchange(v) != v;
            },
            {ToText(First), ToText(First), ToText(First)}};
}

/// From `Least` to `Most`, the same start in each way.
template <auto& Value, auto Least, auto Most>
Row Whole(const char* key, const char* start) {
    return {key,
            [] { return ToText(Value.load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                std::remove_const_t<decltype(Least)> v{};
                return FromText(text, v) && v >= Least && v <= Most && Value.exchange(v) != v;
            },
            {start, start, start}};
}

template <std::atomic<bool>& Value>
Row Switch(const char* key) {
    return {key,
            [] { return ToText(Value.load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                bool v{};
                return FromText(text, v) && Value.exchange(v) != v;
            },
            {"0", "0", "0"}};
}

/// Where the player has a part of the HUD (hud/places.h): percent, in Angel's Aim degrees.
template <Hud::Placed Part, std::atomic<int32_t> Hud::PlaceSet::* Way>
Row PlaceRow(const char* key) {
    return {key,
            [] { return ToText((Hud::PlaceOf(Part).*Way).load(std::memory_order_relaxed)); },
            [](std::string_view text) {
                int32_t v{};
                return FromText(text, v) && v >= -Hud::kPlaceMost && v <= Hud::kPlaceMost &&
                       (Hud::PlaceOf(Part).*Way).exchange(v) != v;
            },
            {"0", "0", "0"}};
}
#define PLACE(part, name)                                                                          \
    PlaceRow<Hud::Placed::part, &Hud::PlaceSet::across>("place_" name "_across"),                  \
        PlaceRow<Hud::Placed::part, &Hud::PlaceSet::height>("place_" name "_height")

constexpr const char* kPowerMenu = "power_menu";

const std::vector<Row>& Rows() {
    static const std::vector<Row> rows{
        // The picture. Aspect Ratio: Automatic is the headset's view in Angel's Aim, the
        // window's shape in the window.
        ROW(factor_3d, 100u, 50u, 0u),
        {"depth_3d_kept",
         [] { return ToText(Display::g_depth_kept.load(std::memory_order_relaxed)); },
         [](std::string_view text) {
             uint32_t v{};
             return FromText(text, v) &&
                    Display::g_depth_kept.exchange(std::clamp(v, Display::kDepthLeast, 100u)) != v;
         },
         {"50", "50", "50"}},
        ROW(vr_top_aspect, 6u, 1u, 6u),
        ROW(resolution_factor, 4u, 4u, 0u), // 0: by the window's size
        // The aim and what turns.
        ROW(vr_gyro_aim, 2u, 2u, 2u),
        ROW(vr_kiu_reticle_size, 30u, 100u, 100u),
        ROW(vr_gyro_sensitivity, 1.0f, 1.0f, 1.0f),
        ROW(vr_reticle_speed, 2.0f, 2.0f, 2.0f),
        ROW(vr_light_gun_turn_speed, 1.0f, 1.0f, 1.0f),
        ROW(vr_light_gun_turn_speed_vertical, 0.4f, 0.4f, 0.4f),
        ROW(vr_light_gun_turn_zone, 10u, 10u, 10u),
        // The HUD: degrees in Angel's Aim; the one screen's parts say what they are there.
        ROW(vr_kiu_hud_size, 100u, 100u, 100u),
        ROW(vr_kiu_hud_opacity, 100u, 100u, 100u),
        ROW(vr_kiu_subtitle_size, 100u, 100u, 100u),
        // The bottom screen's parts in a battle (hud/battle_plan.h).
        ROW(vr_kiu_talk_portraits, true, true, true),
        ROW(vr_kiu_talk_portraits_opacity, 50u, 100u, 100u),
        ROW(vr_kiu_bottom_hud_hearts, true, true, true),
        ROW(vr_kiu_bottom_hud_items, true, true, true),
        ROW(vr_kiu_bottom_hud_popup, true, true, true),
        {"both_screens",
         [] { return ToText(Common::FrameWay::g_both_screens.load(std::memory_order_relaxed)); },
         [](std::string_view text) {
             bool v{};
             return FromText(text, v) && Common::FrameWay::g_both_screens.exchange(v) != v;
         },
         {"0", "0", "0"}},
        ROW(vr_camera_zoom, 100u, 100u, 100u),
        {"field_of_view",
         [] { return ToText(Shape::g_view.load(std::memory_order_relaxed)); },
         [](std::string_view text) {
             uint32_t v{};
             return FromText(text, v) &&
                    Shape::g_view.exchange(std::clamp(v, Shape::kViewLeast, Shape::kViewMost)) != v;
         },
         {"100", "100", "100"}},
        {"portrait_size",
         [] { return ToText(Hud::g_portrait_size.load(std::memory_order_relaxed)); },
         [](std::string_view text) {
             uint32_t v{};
             if (!FromText(text, v)) {
                 return false;
             }
             v = std::clamp(v, Hud::kPortraitLeast, Hud::kPortraitMost);
             return Hud::g_portrait_size.exchange(v) != v;
         },
         {"100", "100", "100"}},
        PartRow<Hud::Own::HealthBar>("health_bar"),
        PartRow<Hud::Own::Score>("score"),
        PartRow<Hud::Own::ViewHint>("view_hint"),
        PartRow<Hud::Own::Autosave>("autosave_icon"),
        PartRow<Hud::Own::WiFi>("wifi_icon"),
        PartRow<Hud::Own::Battery>("battery_icon"),
        PartRow<Hud::Own::SpecialAttack>("special_attack"),
        PartRow<Hud::Own::Match>("match"),
        // Big Screen's and the window's Power Menu; Angel's Aim's is a setting of its own.
        Whole<Hud::g_power_menu, 0u, static_cast<uint32_t>(Hud::PowerMenu::Count) - 1>(kPowerMenu,
                                                                                       "1"),
        Whole<Hud::g_power_across, -Hud::kPowerMost, Hud::kPowerMost>("power_menu_across", "0"),
        Whole<Hud::g_power_height, -Hud::kPowerMost, Hud::kPowerMost>("power_menu_height", "0"),
        Whole<Hud::g_power_opacity, Hud::kPowerSolidLeast, 100u>("power_menu_opacity", "100"),
        PLACE(HealthBar, "health_bar"),
        PLACE(Score, "score"),
        PLACE(Portraits, "portraits"),
        PLACE(Subtitles, "subtitles"),
        PLACE(Hearts, "hearts"),
        PLACE(Held, "held_item"),
        PLACE(Effects, "active_powers"),
        {"active_powers",
         [] {
             return ToText(VideoCore::KiuEffects::g_live.wanted.load(std::memory_order_relaxed));
         },
         [](std::string_view text) {
             bool v{};
             return FromText(text, v) && VideoCore::KiuEffects::g_live.wanted.exchange(v) != v;
         },
         {"1", "1", "1"}},
        Flag<Prompts::g_wanted>("button_pictures", false),
        // Pit and his camera (play/values.h).
        PlayNumber<Play::g_camera_distance, Play::kCameraDistance>("camera_distance"),
        PlayNumber<Play::g_look_further, Play::kLookFurther>("look_further"),
        PlayNumber<Play::g_walk_speed, Play::kWalkSpeed>("walk_speed"),
        Flag<Play::g_walk_by_default>("walk_by_default", false),
        Flag<Play::g_flick_to_dash>("flick_to_dash", true),
        // Flat's window (display/).
        ROW(use_vsync, true, true, true),
        ROW(use_integer_scaling, false, false, false),
        Number<Display::g_screens, static_cast<uint32_t>(Display::Screens::Count)>("flat_screens"),
        Number<Display::g_turns, 4>("flat_turns"),
        Number<Display::g_eyes, static_cast<uint32_t>(Layout::EyesShown::Count),
               static_cast<uint32_t>(Layout::EyesShown::Beside)>("flat_3d"),
        Switch<Display::g_swap_eyes>("flat_swap_eyes"),
        ROW(filter_mode, true, true, true),
        Switch<Display::g_sharp>("flat_sharp"),
        {"flat_webcam", &Display::Webcam, &Display::SetWebcam, {"", "", ""}},
    };
    return rows;
}
#undef ROW
#undef PLACE

std::size_t IndexOf(Way way) {
    return way == Way::BigScreen ? 1 : way == Way::Window ? 2 : 0;
}

std::string_view Trim(std::string_view s) {
    const auto from = s.find_first_not_of(" \t\r");
    return from == s.npos ? std::string_view{}
                          : s.substr(from, s.find_last_not_of(" \t\r") - from + 1);
}

} // namespace

std::string_view Name(Way way) {
    switch (way) {
    case Way::AngelsAim:
        return "AngelsAim";
    case Way::BigScreen:
        return "BigScreen";
    case Way::Window:
        return "Window";
    case Way::None:
        break;
    }
    return "None";
}

Way FromName(std::string_view name) {
    for (const Way way : kWays) {
        if (Name(way) == name) {
            return way;
        }
    }
    return Way::None;
}

Values Current() {
    Values out;
    for (const Row& row : Rows()) {
        out[row.key] = row.get();
    }
    return out;
}

int Apply(const Values& values) {
    int changed = 0;
    for (const Row& row : Rows()) {
        if (const auto it = values.find(row.key); it != values.end()) {
            changed += row.set(it->second) ? 1 : 0;
        }
    }
    return changed;
}

Values Defaults(Way way) {
    Values out;
    for (const Row& row : Rows()) {
        out[row.key] = row.start[IndexOf(way)];
    }
    return out;
}

std::string Write(const Store& store) {
    std::string out = "# The settings each way to play has a value of its own for.\n";
    out += fmt::format("last={}\n", Name(store.last));
    for (const auto& [way, values] : store.ways) {
        out += fmt::format("\n[{}]\n", Name(way));
        for (const auto& [key, value] : values) {
            out += fmt::format("{}={}\n", key, value);
        }
    }
    return out;
}

std::optional<Store> Read(std::string_view text) {
    Store store;
    Way way = Way::None;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const std::string_view line = Trim(text.substr(0, end));
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            way = FromName(line.substr(1, line.size() - 2));
            if (way != Way::None) {
                store.ways.try_emplace(way);
            }
            continue;
        }
        const auto eq = line.find('=');
        if (line.empty() || line.front() == '#' || eq == line.npos) {
            continue;
        }
        const std::string_view key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
        if (way != Way::None) {
            store.ways[way].insert_or_assign(std::string{key}, std::string{value});
        } else if (key == "last" && store.ways.empty()) {
            store.last = FromName(value);
        }
    }
    if (store.ways.empty()) {
        return std::nullopt;
    }
    for (auto& [_, values] : store.ways) { // before Power Menu the powers had a switch
        if (const auto powers = values.extract("powers"); !powers.empty()) {
            values.try_emplace(kPowerMenu, powers.mapped() == "0" ? "0" : "1");
        }
    }
    return store;
}

} // namespace UprisingVr::Ways

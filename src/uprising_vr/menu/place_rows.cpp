// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Where each part of the battle's HUD is (one_screen/hud/places.h), under More of its page: on Big
// Screen and in the window in percent of the picture, in Angel's Aim in degrees and only what
// Azahar VR has no row for. One button puts all of the way's back. Draft words.

#include <algorithm>
#include <cmath>
#include <string>
#include "common/settings.h"
#include "frame_xr/menu/app_menu.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/hud/places.h"
#include "uprising_vr/one_screen/hud/shown_parts.h"
#include "video_core/kiu_effects.h"

namespace UprisingVr::Menu {

using Common::FrameWay::Way;
using FrameXr::Menu::AimGroup;
using FrameXr::Menu::AppRow;
using FrameXr::Menu::Id;
using FrameXr::Menu::MenuModel;
using Hud::Placed;

namespace {

void (*g_changed)() = nullptr; // without: the page dump, the tests

/// After play_rows.cpp's: two for each part (Hud::Placed), the same again for Angel's Aim, the
/// button.
constexpr int kFirst = 96, kButton = kFirst + 4 * static_cast<int>(Hud::kPlaced);
static_assert(static_cast<int>(Id::AppRow) + kButton <= static_cast<int>(Id::AppRowLast));

using Shown = bool (*)(const MenuModel&);

bool OnOneScreen(const MenuModel& m) {
    return m.core.way != Way::AngelsAim && m.kiu_battle_screens == 0;
}
/// Its HUD's rows are there: first person, HUD: In View.
bool InView(const MenuModel& m) {
    return m.core.way == Way::AngelsAim && m.kiu_hud != 0 &&
           FrameXr::Menu::AngelsAimRowsShown(true, m.immersive_mode);
}
/// The bottom screen's parts are there with it Off only.
bool PartsInView(const MenuModel& m) {
    return InView(m) && m.kiu_bottom_screen == 0;
}

void Place(std::atomic<int32_t>& value, int to) {
    if (value.exchange(to) != to && g_changed) {
        g_changed();
    }
}

template <Placed Part, std::atomic<int32_t> Hud::PlaceSet::* Way, bool Degrees>
AppRow Row(AimGroup group, const char* label, const char* tip, Shown shown) {
    static constexpr int most = Degrees ? Hud::kPlaceMostDeg : Hud::kPlaceMost;
    constexpr int at = kFirst + 2 * static_cast<int>(Part) +
                       (Way == &Hud::PlaceSet::height ? 1 : 0) +
                       (Degrees ? 2 * static_cast<int>(Hud::kPlaced) : 0);
    return {
        .id = static_cast<Id>(static_cast<int>(Id::AppRow) + at),
        .group = group,
        .kind = AppRow::Kind::Slider,
        .label = label,
        .tip = tip,
        .shown = shown,
        .get = [] { return static_cast<int>((Hud::PlaceOf(Part).*Way).load()); },
        .set = [](int value) { Place(Hud::PlaceOf(Part).*Way, std::clamp(value, -most, most)); },
        .range = {-static_cast<float>(most), static_cast<float>(most), 1.0f},
        .text =
            [](float value) {
                return std::to_string(std::lround(value)) + (Degrees ? "\u00B0" : "%");
            },
        .last = true,
        .more = true};
}
template <Placed Part, bool Degrees = false>
AppRow Across(AimGroup group, const char* label, const char* tip, Shown shown,
              Id before = Id::None) {
    AppRow row = Row<Part, &Hud::PlaceSet::across, Degrees>(group, label, tip, shown);
    row.before = before;
    return row;
}
template <Placed Part, bool Degrees = false>
AppRow Height(AimGroup group, const char* label, const char* tip, Shown shown) {
    return Row<Part, &Hud::PlaceSet::height, Degrees>(group, label, tip, shown);
}

void PutBack() {
    bool any = false;
    const auto back = [&any](std::atomic<int32_t>& value) { any |= value.exchange(0) != 0; };
    for (Hud::PlaceSet& place : Hud::g_places) {
        back(place.across);
        back(place.height);
    }
    if (Common::FrameWay::OnScreen()) { // Angel's Aim's Power Menu is a setting of its own
        back(Hud::g_power_across);
        back(Hud::g_power_height);
    }
    if (any && g_changed) {
        g_changed();
    }
}

} // namespace

void SetPlacesChanged(void (*changed)()) {
    g_changed = changed;
}

std::vector<std::pair<Id, int>> UsualPlaces() {
    if (Common::FrameWay::OnScreen()) {
        return {};
    }
    std::vector<std::pair<Id, int>> out;
    const auto row = [&out](Id id, const auto& setting) { // only what was moved is written
        if (setting.GetValue() != setting.GetDefault()) {
            out.emplace_back(id, static_cast<int>(setting.GetDefault()));
        }
    };
    const auto& v = Settings::values;
    row(Id::KiuHudAcross, v.vr_kiu_hud_across);
    row(Id::KiuHudHeight, v.vr_kiu_hud_height);
    row(Id::KiuBarAcross, v.vr_kiu_bar_across);
    row(Id::KiuBarHeight, v.vr_kiu_bar_height);
    row(Id::KiuScoreAcross, v.vr_kiu_score_across);
    row(Id::KiuScoreHeight, v.vr_kiu_score_height);
    row(Id::KiuSubtitleHeight, v.vr_kiu_subtitle_height);
    row(Id::KiuPowerMenuAcross, v.vr_kiu_power_menu_across);
    row(Id::KiuPowerMenuHeight, v.vr_kiu_power_menu_height);
    row(Id::KiuPortraitsAcross, v.vr_kiu_portraits_across);
    row(Id::KiuPortraitsHeight, v.vr_kiu_portraits_height);
    return out;
}

std::vector<AppRow> PlaceRows() {
    using namespace FrameXr::Menu;
    using G = AimGroup;
    constexpr Shown bar = [](const MenuModel& m) {
        return OnOneScreen(m) && !Hud::Hidden(Hud::Own::HealthBar);
    };
    constexpr Shown score = [](const MenuModel& m) {
        return OnOneScreen(m) && !Hud::Hidden(Hud::Own::Score);
    };
    constexpr Shown effects = [](const MenuModel& m) {
        return OnOneScreen(m) && VideoCore::KiuEffects::g_live.wanted.load();
    };
    constexpr Shown hearts = [](const MenuModel& m) {
        return OnOneScreen(m) && m.kiu_bottom_hud_hearts;
    };
    constexpr Shown items = [](const MenuModel& m) {
        return OnOneScreen(m) && m.kiu_bottom_hud_items;
    };
    constexpr Shown talk = [](const MenuModel& m) {
        return OnOneScreen(m) && m.kiu_talk_portraits;
    };
    constexpr Shown effects_aim = [](const MenuModel& m) {
        return InView(m) && VideoCore::KiuEffects::g_live.wanted.load();
    };
    constexpr Shown hearts_aim = [](const MenuModel& m) {
        return PartsInView(m) && m.kiu_bottom_hud_hearts;
    };
    constexpr Shown items_aim = [](const MenuModel& m) {
        return PartsInView(m) && m.kiu_bottom_hud_items;
    };
    constexpr const char *kEffectsAcross = "Active Powers Left/Right",
                         *kEffectsHeight = "Active Powers Height",
                         *kHeartsAcross = "Hearts and Intensity Left/Right",
                         *kHeartsHeight = "Hearts and Intensity Height",
                         *kHeldAcross = "Held Item Left/Right", *kHeldHeight = "Held Item Height",
                         *kSubtitleAcross = "Subtitle Left/Right";
    return {
        Across<Placed::HealthBar>(G::Hud, kKiuBarAcrossRow,
                                  "How far left or right the health bar is. 0% is its usual place.",
                                  bar),
        Height<Placed::HealthBar>(G::Hud, kKiuBarHeightRow,
                                  "How high the health bar is. 0% is its usual place.", bar),
        Across<Placed::Score>(G::Hud, kKiuScoreAcrossRow,
                              "How far left or right the score is. 0% is its usual place.", score),
        Height<Placed::Score>(G::Hud, kKiuScoreHeightRow,
                              "How high the score is. 0% is its usual place.", score),
        Across<Placed::Subtitles>(
            G::Hud, kSubtitleAcross,
            "How far left or right the subtitles are. 0% is their usual place.", &OnOneScreen),
        Height<Placed::Subtitles>(G::Hud, kKiuSubtitleHeightRow,
                                  "How high the subtitles are. 0% is their usual place.",
                                  &OnOneScreen),
        Across<Placed::Effects>(
            G::Hud, kEffectsAcross,
            "How far left or right the active powers are. 0% is their usual place.", effects),
        Height<Placed::Effects>(G::Hud, kEffectsHeight,
                                "How high the active powers are. 0% is their usual place.",
                                effects),
        Across<Placed::Hearts>(
            G::BottomScreen, kHeartsAcross,
            "How far left or right hearts and Intensity are. 0% is their usual place.", hearts),
        Height<Placed::Hearts>(G::BottomScreen, kHeartsHeight,
                               "How high hearts and Intensity are. 0% is their usual place.",
                               hearts),
        Across<Placed::Held>(G::BottomScreen, kHeldAcross,
                             "How far left or right the held item is. 0% is its usual place.",
                             items),
        Height<Placed::Held>(G::BottomScreen, kHeldHeight,
                             "How high the held item is. 0% is its usual place.", items),
        Across<Placed::Portraits>(
            G::BottomScreen, kKiuPortraitsAcrossRow,
            "How far left or right the characters are. 0% is their usual place.", talk),
        Height<Placed::Portraits>(G::BottomScreen, kKiuPortraitsHeightRow,
                                  "How high the characters are. 0% is their usual place.", talk),
        // Angel's Aim's.
        Across<Placed::Subtitles, true>(
            G::Hud, kSubtitleAcross,
            "How far left or right the subtitles are. 0\u00B0 is straight ahead.", &InView,
            Id::KiuSubtitleHeight),
        Across<Placed::Effects, true>(
            G::Hud, kEffectsAcross,
            "How far left or right the active powers are. 0\u00B0 is their usual place.",
            effects_aim),
        Height<Placed::Effects, true>(
            G::Hud, kEffectsHeight, "How high the active powers are. 0\u00B0 is their usual place.",
            effects_aim),
        Across<Placed::Hearts, true>(
            G::BottomScreen, kHeartsAcross,
            "How far left or right hearts and Intensity are. 0\u00B0 is their usual place.",
            hearts_aim),
        Height<Placed::Hearts, true>(
            G::BottomScreen, kHeartsHeight,
            "How high hearts and Intensity are. 0\u00B0 is their usual place.", hearts_aim),
        Across<Placed::Held, true>(
            G::BottomScreen, kHeldAcross,
            "How far left or right the held item is. 0\u00B0 is its usual place.", items_aim),
        Height<Placed::Held, true>(G::BottomScreen, kHeldHeight,
                                   "How high the held item is. 0\u00B0 is its usual place.",
                                   items_aim),
        {.id = static_cast<Id>(static_cast<int>(Id::AppRow) + kButton),
         .group = G::Hud,
         .kind = AppRow::Kind::Button,
         .label = "HUD Places",
         .tip = "Puts every Left/Right and Height of the HUD back to its usual place.",
         .shown = [](const MenuModel& m) { return OnOneScreen(m) || InView(m); },
         .set = [](int) { PutBack(); },
         .options = {"Reset", "Reset"},
         .last = true,
         .more = true,
         .also = &UsualPlaces},
    };
}

} // namespace UprisingVr::Menu

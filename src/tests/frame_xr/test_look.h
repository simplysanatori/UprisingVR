// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A second look for the menu (frame_xr/menu/look.h), for tests only: nothing in it is Material's,
// so whatever still is shows.

#pragma once

#include <algorithm>
#include <string>
#include <vector>
#include "frame_xr/menu/look.h"
#include "frame_xr/menu/md3.h"

namespace TestLook {

/// No colour of Material's, and no two alike.
inline FrameXr::Menu::Palette Colours() {
    return {
        .primary = 0xC02010,
        .on_primary = 0xFFF0E0,
        .primary_container = 0xE8A090,
        .on_primary_container = 0x401008,
        .secondary = 0x806020,
        .secondary_container = 0xE0C070,
        .on_secondary_container = 0x302008,
        .surface = 0xF0E4C8,
        .surface_container_low = 0xE6D8B8,
        .surface_container = 0xD8C8A0,
        .surface_container_high = 0xCCBA90,
        .surface_container_highest = 0xC0AC80,
        .on_surface = 0x281C10,
        .on_surface_variant = 0x584830,
        .outline = 0x907850,
        .outline_variant = 0xB09868,
        .inverse_surface = 0x382818,
        .inverse_on_surface = 0xF8ECD0,
        .inverse_primary = 0xF0B060,
        .error = 0xA00060,
        .error_container = 0xF0A0C8,
        .on_error_container = 0x500030,
    };
}

/// No size of Material's either.
inline FrameXr::Menu::Sizes Measures() {
    return {
        .panel_radius = 10.0f,
        .rail_w = 92.0f,
        .rail_item_h = 62.0f,
        .rail_item_small_h = 58.0f,
        .rail_top = 6.0f,
        .pane_margin = 8.0f,
        .pane_radius = 6.0f,
        .pad = 40.0f, // the full-width buttons end beside the scrollbar's hit area
        .pad_y = 28.0f,
        .heading_h = 40.0f,
        .strip_h = 46.0f,
        .row_h = 80.0f,
        .front_row_h = 60.0f,
        .row_out = 20.0f,
        .control_h = 52.0f,
        .control_w = 330.0f,
        .one_column = true,
        .label_gap = 16.0f,
        .stat_row_h = 38.0f,
        .switch_w = 78.0f,
        .menu_item_h = 54.0f,
        .menu_pad = 14.0f,
    };
}

/// Plain shapes, each its own way: choices are blocks with a gap between them, a slider's track
/// stops short of its rectangle at both ends, a row has a ground.
inline FrameXr::Menu::Parts Shapes() {
    using namespace FrameXr::Menu;
    Parts p;
    p.panel = [](Kit& k, const Rect& r) { k.Fill(r, 10.0f, Tok::kSurfaceContainer); };
    p.pane = [](Kit& k, const Rect& r) { k.Fill(r, 6.0f, Tok::kSurface); };
    p.heading = [](Kit& k, const Rect& r, const std::string& text, bool, State) {
        k.TextIn(Face::Heading, r.x0 + 18.0f, r.Cy() + 8.0f, 24.0f, Tok::kPrimary, text);
    };
    p.row = [](Kit& k, const Rect& r, float, State st, bool) {
        const bool lit = st == State::Hover || st == State::Pressed;
        k.Fill(r, 4.0f, lit ? Tok::kPrimaryContainer : Tok::kSurfaceContainerLow);
    };
    p.rail_item = [](Kit& k, const Rect& r, char32_t, const std::string& label, bool active, State) {
        k.Fill({r.x0 + 6.0f, r.y0 + 3.0f, r.x1 - 6.0f, r.y1 - 3.0f}, 4.0f,
               active ? Tok::kPrimary : Tok::kSurfaceContainerHighest);
        k.TextMid(r.Cx(), r.Cy(), Type::RailLabel, active ? Tok::kOnPrimary : Tok::kOnSurface, label, 1);
    };
    p.button = [](Kit& k, const Rect& r, ButtonStyle, char32_t, const std::string& label, State, Type t) {
        k.Fill(r, 4.0f, Tok::kSecondaryContainer);
        k.TextMid(r.Cx(), r.Cy(), t, Tok::kOnSecondaryContainer, label, 1);
    };
    p.tile = [](Kit& k, const Rect& r, ButtonStyle, char32_t, const std::string& label, State) {
        k.Fill(r, 4.0f, Tok::kSecondaryContainer);
        k.TextMid(r.Cx(), r.Cy(), Type::Label, Tok::kOnSecondaryContainer, label, 1);
    };
    p.segmented_width = [](const Kit& k, const std::vector<std::string>& options, float max_width) {
        float w = 0.0f;
        for (const auto& o : options) {
            w += k.TextWidth(Type::Label, o) + 40.0f;
        }
        return std::min(w, max_width);
    };
    p.segment_edges = [](const Kit& k, const Rect& r, const std::vector<std::string>& options) {
        std::vector<float> w, edges{r.x0};
        float sum = 0.0f;
        for (const auto& o : options) {
            w.push_back(k.TextWidth(Type::Label, o) + 40.0f);
            sum += w.back();
        }
        for (const float own : w) {
            edges.push_back(edges.back() + own * r.W() / sum);
        }
        return edges;
    };
    p.segmented = [](Kit& k, const Rect& r, const std::vector<std::string>& options, int selected, int, int,
                     bool) {
        const auto e = k.SegmentEdges(r, options);
        for (std::size_t i = 0; i < options.size(); i++) {
            const bool on = static_cast<int>(i) == selected;
            const Rect block{e[i] + 3.0f, r.y0, e[i + 1] - 3.0f, r.y1};
            k.Fill(block, 4.0f, on ? Tok::kPrimary : Tok::kSurfaceContainerHigh);
            k.TextMid(block.Cx(), r.Cy(), Type::Label, on ? Tok::kOnPrimary : Tok::kOnSurface,
                      k.Fit(Type::Label, options[i], block.W()), 1);
        }
    };
    p.toggle = [](Kit& k, const Rect& r, bool on, State) {
        const Rect track{r.x1 - Dim::kSwitchW, r.Cy() - 14.0f, r.x1, r.Cy() + 14.0f};
        k.Fill(track, 4.0f, on ? Tok::kPrimary : Tok::kOutline);
    };
    p.slider_ends = [](const Kit&, const Rect& r, bool with_value) {
        return SliderEnds{r.x0 + 14.0f, r.x1 - (with_value ? 96.0f : 10.0f), 7.0f};
    };
    p.slider = [](Kit& k, const Rect& r, float t, const std::string& value, State, int, bool with_value) {
        const auto [x0, x1, inset] = k.SliderTrack(r, with_value);
        const float x = x0 + inset + std::clamp(t, 0.0f, 1.0f) * (x1 - x0 - inset * 2.0f);
        k.Fill({x0, r.Cy() - 4.0f, x1, r.Cy() + 4.0f}, 2.0f, Tok::kOutline);
        k.Fill({x - 7.0f, r.Cy() - 22.0f, x + 7.0f, r.Cy() + 22.0f}, 2.0f, Tok::kPrimary);
        if (with_value) {
            k.TextMid(r.x1, r.Cy(), Type::Value, Tok::kOnSurface, value, 2);
        }
    };
    p.menu_button = [](Kit& k, const Rect& r, const std::string& value, bool, State, bool) {
        k.Fill(r, 4.0f, Tok::kSecondaryContainer);
        k.TextMid(r.x0 + 12.0f, r.Cy(), Type::Label, Tok::kOnSecondaryContainer,
                  k.Fit(Type::Label, value, r.W() - 24.0f));
    };
    p.menu = [](Kit& k, const Rect& box, const std::vector<std::string>& options, int, int, int) {
        k.Fill(box, 4.0f, Tok::kSurfaceContainerHigh);
        for (std::size_t i = 0; i < options.size(); i++) {
            const Rect item = Kit::MenuItem(box, i);
            k.TextMid(item.x0 + 12.0f, item.Cy(), Type::Label, Tok::kOnSurface, options[i]);
        }
    };
    p.tooltip = [](Kit& k, const Rect& box, const std::vector<std::string>& lines) {
        k.Fill(box, 0.0f, Tok::kInverseSurface);
        float cy = box.Cy() - 9.0f * static_cast<float>(lines.size() - 1);
        for (const auto& l : lines) {
            k.TextMid(box.x0 + 18.0f, cy, Type::Tooltip, Tok::kInverseOnSurface, l);
            cy += 18.0f;
        }
    };
    return p;
}

inline FrameXr::Menu::Look Make() {
    FrameXr::Menu::Look look;
    look.palette = Colours();
    look.sizes = Measures();
    look.parts = Shapes();
    return look;
}

/// The test look until the end of the scope, then what was there.
class Use {
public:
    explicit Use(const FrameXr::Menu::Look& look) : before(FrameXr::Menu::CurrentLook()) {
        FrameXr::Menu::SetLook(look);
    }
    ~Use() {
        FrameXr::Menu::SetLook(before);
    }
    Use(const Use&) = delete;
    Use& operator=(const Use&) = delete;

private:
    FrameXr::Menu::Look before;
};

} // namespace TestLook

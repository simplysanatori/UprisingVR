// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame cheatstab: the Mods tab's shell (mods_tab.h): the segmented button, then the segment.

#include <algorithm>

#include "frame_xr/menu/app_menu.h"
#include "frame_xr/menu/mods_tab.h"

#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Menu {

std::vector<ModsSegment> ModsSegmentsShown(const ModsTabModel& m) {
    std::vector<ModsSegment> out{ModsSegment::Cheats, ModsSegment::Mods, ModsSegment::Textures};
    if (m.ctgp7.shown) {
        out.push_back(ModsSegment::Ctgp7);
    }
    if (m.angels_aim.shown) {
        out.push_back(ModsSegment::AngelsAim);
    }
    if (m.pokedaisy.shown) {
        out.push_back(ModsSegment::PokeDaisy);
    }
    return out;
}

ModsSegment ShownSegment(const ModsTabModel& m, ModsSegment chosen) {
    const auto shown = ModsSegmentsShown(m);
    return std::find(shown.begin(), shown.end(), chosen) != shown.end() ? chosen
                                                                       : ModsSegment::Cheats;
}

void TabMenu::DrawMods(Kit& kit, const MenuModel& model, const MenuView& view, const Rect& pane) {
    const bool other_console = !Is3ds(model.core);
    // A DS game PokeDaisy knows: its segment after Cheats and Mods.
    const bool other_pokedaisy = other_console && model.mods.pokedaisy.shown;
    if (other_console && !model.core.has_mods && !other_pokedaisy) {
        if (model.core.has_alt_cheats) {
            DrawCheats(kit, model, view, pane);
        }
        return;
    }
    using Dim::kPad;
    using Dim::kPadY;
    constexpr float kGap = 12.0f;
    const float kSegH = Dim::kControlH;
    const Rect c{pane.x0 + kPad, pane.y0 + kPadY, pane.x1 - kPad, pane.y1 - kPadY};
    // AzaharFrame ctgp7: CTGP-7 as a fourth segment while Mario Kart 7 is open. AzaharFrame
    // kiufix: Angel's Aim the same while Kid Icarus: Uprising is; a target's index is the
    // segment's own value (ModsSegment), so a hidden one before it moves nothing.
    if (OnAimPlate(view)) { // AzaharVR: a page of the rail
        DrawAngelsAim(kit, model, view, {pane.x0, c.y0, pane.x1, pane.y1});
        return;
    }
    if (SegmentPlateOn(view) && view.mods_segment == ModsSegment::Cheats) {
        DrawCheats(kit, model, view, {pane.x0, c.y0, pane.x1, pane.y1});
        return;
    }
    // A page inside a segment whose name the heading has: without the choices over it.
    const bool inside = Dim::kHeadingH > 0.0f && !ModsPageNameOf(kit, model, view).text.empty();
    std::vector<ModsSegment> segments = ModsSegmentsShown(model.mods);
    std::vector<std::string> opts = ModsSegmentLabels(model.mods.ctgp7.shown);
    if (model.mods.angels_aim.shown) {
        opts.emplace_back(kAngelsAimSegment);
    }
    if (model.mods.pokedaisy.shown) {
        opts.emplace_back(kPokeDaisySegment);
    }
    if (other_console) { // Cheats and Mods, as they come first, and PokeDaisy
        segments.resize(model.core.has_mods ? 2 : 1);
        opts.resize(segments.size());
        if (other_pokedaisy) {
            segments.push_back(ModsSegment::PokeDaisy);
            opts.emplace_back(kPokeDaisySegment);
        }
    }
    for (std::size_t i = segments.size(); i-- > 0;) {
        if (HasPlate(segments[i])) {
            segments.erase(segments.begin() + static_cast<std::ptrdiff_t>(i));
            opts.erase(opts.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    const auto place = [&](int value) {
        for (std::size_t i = 0; i < segments.size(); i++) {
            if (static_cast<int>(segments[i]) == value) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    const float x0 = Wide(c).x0;
    const Rect seg{x0, c.y0, Dim::kOneColumn ? Wide(c).x1 : x0 + kit.SegmentedWidth(opts),
                   c.y0 + kSegH};
    const int hover = view.hover.id == Id::ModsSegment ? place(view.hover.index) : -1;
    const int pressed = view.pressed.id == Id::ModsSegment ? place(view.pressed.index) : -1;
    ModsSegment segment = ShownSegment(model.mods, view.mods_segment);
    if (other_console && std::find(segments.begin(), segments.end(), segment) == segments.end()) {
        segment = ModsSegment::Cheats;
    }
    const int selected = place(static_cast<int>(segment));
    if (!inside) {
        kit.Segmented(seg, opts, selected, hover, pressed);
    }
    const auto e = kit.SegmentEdges(seg, opts);
    for (int i = 0; !inside && i < static_cast<int>(opts.size()); i++) {
        AddHit({e[static_cast<std::size_t>(i)], seg.y0, e[static_cast<std::size_t>(i + 1)], seg.y1},
               {Id::ModsSegment, static_cast<int>(segments[static_cast<std::size_t>(i)])}, pane);
    }
    // The segment's area: the pane's width (its own padding), under the segmented button.
    const Rect area{pane.x0, inside ? c.y0 : seg.y1 + kGap, pane.x1, pane.y1};
    switch (segment) {
    case ModsSegment::Cheats:
        DrawCheats(kit, model, view, area);
        break;
    case ModsSegment::Mods:
        DrawModsList(kit, model, view, area);
        break;
    case ModsSegment::Textures:
        DrawTextures(kit, model, view, area);
        break;
    case ModsSegment::Ctgp7: // AzaharFrame ctgp7
        DrawCtgp7(kit, model, view, area);
        break;
    case ModsSegment::AngelsAim: // AzaharFrame kiufix
        DrawAngelsAim(kit, model, view, area);
        break;
    case ModsSegment::PokeDaisy:
        DrawPokeDaisy(kit, model, view, area);
        break;
    }
}

} // namespace FrameXr::Menu

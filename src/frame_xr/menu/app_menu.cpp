// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/app_menu.h"

namespace FrameXr::Menu {

namespace {
AppMenu g_app_menu;
} // namespace

const AppMenu& CurrentAppMenu() {
    return g_app_menu;
}

const AppWords* AppWordsOf(Id id) {
    const auto& words = CurrentAppMenu().words;
    const auto it = std::find_if(words.begin(), words.end(),
                                 [id](const AppWords& w) { return w.id == id; });
    return it == words.end() ? nullptr : &*it;
}

const char* AppTipOf(Id id) {
    const AppWords* const own = AppWordsOf(id);
    const char* const now = own && own->tip_now ? own->tip_now() : nullptr;
    return now || !own ? now : own->tip;
}

const AppRow* AppRowOf(Id id) {
    if (id < Id::AppRow || id > Id::AppRowLast) {
        return nullptr;
    }
    const auto& rows = g_app_menu.rows;
    const auto it = std::find_if(rows.begin(), rows.end(), [id](const auto& r) { return r.id == id; });
    return it == rows.end() ? nullptr : &*it;
}

int AppRowValue(const MenuModel& model, Id id) {
    return model.app_rows[static_cast<std::size_t>(id) - static_cast<std::size_t>(Id::AppRow)];
}

void FillAppRows(MenuModel& model) {
    for (const AppRow& row : g_app_menu.rows) {
        model.app_rows[static_cast<std::size_t>(row.id) - static_cast<std::size_t>(Id::AppRow)] =
            row.get ? row.get() : 0;
        if (row.why_not && !row.why_not().empty()) {
            model.locked[static_cast<std::size_t>(row.id)] = Lock::AppSays;
        }
    }
}

bool AppPageShows(const MenuModel& model, const MenuView& view) {
    const auto& page = g_app_menu.row_page;
    if (view.tab != Tab::Settings || view.page != Page::App || !page.draw) {
        return false;
    }
    const AppRow* row = AppRowOf(page.row);
    return row && (!row->shown || row->shown(model));
}

void SetAppMenu(AppMenu menu) {
    g_app_menu = std::move(menu);
}

State AppPage::StateOf(Target t, bool enabled) const {
    return menu.StateOf(view, t, enabled);
}

void AppPage::Hit(const Rect& r, Target t) {
    menu.AddHit(r, t, pane);
}

void AppPage::Tip(Target t, const Rect& at, const std::string& text, Lock lock) {
    menu.anchors.push_back(
        {t.id, at.x0, at.y0, lock, t.index, at.Cx(), lock == Lock::None ? text : std::string{}});
}

namespace {
const Plate* PlateOf(ModsSegment segment) {
    const auto& plates = g_app_menu.plates;
    const auto it = std::find_if(plates.begin(), plates.end(),
                                 [segment](const Plate& p) { return p.segment == segment; });
    return it == plates.end() ? nullptr : &*it;
}
} // namespace

bool HasPlate(ModsSegment segment) {
    return PlateOf(segment) != nullptr;
}

const Plate* SegmentPlateOn(const MenuView& view) {
    return view.tab == Tab::Mods ? PlateOf(view.mods_segment) : nullptr;
}

bool HasAimPlate() {
    return HasPlate(ModsSegment::AngelsAim);
}

bool OnAimPlate(const MenuView& view) {
    const Plate* plate = SegmentPlateOn(view);
    return plate && plate->segment == ModsSegment::AngelsAim;
}

bool PlateShows(const Plate& plate, const MenuView& view) {
    const Plate* page = SegmentPlateOn(view);
    return page ? page->segment == plate.segment : !plate.segment && plate.tab == view.tab;
}

std::vector<Plate> RailPlates(const MenuModel& model) {
    std::vector<Plate> out;
    if (g_app_menu.plates.empty()) {
        for (const Tab tab : RailTabs(model)) {
            out.push_back({tab});
        }
        return out;
    }
    for (const Plate& p : g_app_menu.plates) {
        // The aim's from the first drawing on: what's in it is looked up only then.
        if (p.segment == ModsSegment::AngelsAim || TabShown(p.tab, model)) {
            out.push_back(p);
        }
    }
    return out;
}

void OpenPlate(MenuView& view, int index) {
    if (index == kAimPlateIndex) {
        AimPageOpen(view, -1);
        return;
    }
    const bool segment = index >= kSegmentPlateIndex;
    const Tab tab = segment ? Tab::Mods : static_cast<Tab>(index);
    ModsSegment to = view.mods_segment;
    if (segment) {
        to = static_cast<ModsSegment>(index - kSegmentPlateIndex);
    } else if (tab == Tab::Mods && HasPlate(to)) { // the first of those left in the Mods tab
        to = HasPlate(ModsSegment::Cheats) ? ModsSegment::Mods : ModsSegment::Cheats;
    }
    if (to != view.mods_segment) {
        view.mods_segment = to;
        view.scroll[static_cast<std::size_t>(Tab::Mods)] = 0.0f;
    }
    view.tab = tab;
    view.page = Page::Tabs;
}

std::vector<std::string> ShapeOptions() {
    const auto& names = OptionsFor(Id::ScreenShape);
    std::vector<std::string> out;
    for (const int value : g_app_menu.shapes) {
        const auto at = static_cast<std::size_t>(value);
        out.push_back(at < names.size() ? names[at] : std::string{kUltrawideShape});
    }
    return out;
}

int ShapeIndexOf(int value) {
    const auto& shapes = g_app_menu.shapes;
    const auto it = std::find(shapes.begin(), shapes.end(), value);
    return it == shapes.end() ? -1 : static_cast<int>(it - shapes.begin());
}

int ShapeValueAt(int index) {
    const auto& shapes = g_app_menu.shapes;
    return shapes[static_cast<std::size_t>(
        std::clamp(index, 0, static_cast<int>(shapes.size()) - 1))];
}

} // namespace FrameXr::Menu

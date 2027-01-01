// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What a program that isn't Azahar VR changes in the in-game menu besides its look (look.h): which
// tabs and rows there are, its own Main page, one set of settings. Azahar VR never sets it, and
// every member's default is Azahar VR's menu.

#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/core_rows.h"
#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Vis {
struct HelpDiagram;
}

namespace FrameXr::Menu {

/// A page of the Mods tab as a tab of its own (Plate::segment): Id::TabButton's index is this and
/// the segment's value. It stays the Mods tab's segment inside, so everything that opens it goes on
/// as it did.
inline constexpr int kSegmentPlateIndex = 100;
inline constexpr int kAimPlateIndex = kSegmentPlateIndex + static_cast<int>(ModsSegment::AngelsAim);

/// One entry of the rail.
struct Plate {
    Tab tab = Tab::Main;
    std::optional<ModsSegment> segment{}; ///< this page of the Mods tab, not among its choices then
    const char* label = nullptr;          ///< null: the tab's own; a segment's needs one
    char32_t icon = 0;                    ///< 0: the tab's own

    int Index() const { ///< Id::TabButton's
        return segment ? kSegmentPlateIndex + static_cast<int>(*segment) : static_cast<int>(tab);
    }
};

/// Draws and clicks for a page of the app's own (AppMenu::main).
class AppPage {
public:
    AppPage(TabMenu& menu_, Kit& kit_, const MenuModel& model_, const MenuView& view_,
            const Rect& pane_)
        : kit{kit_}, model{model_}, view{view_}, pane{pane_}, menu{menu_} {}

    State StateOf(Target t, bool enabled = true) const;
    void Hit(const Rect& r, Target t);
    /// The tooltip of `t` (index under 0: of every index), over `at` or in the look's strip. With
    /// a lock its reason instead.
    void Tip(Target t, const Rect& at, const std::string& text, Lock lock = Lock::None);

    Kit& kit;
    const MenuModel& model;
    const MenuView& view;
    const Rect pane;

private:
    TabMenu& menu;
};

/// A row of the program's own on an Angel's Aim page, or first in a Settings section: no setting
/// of Azahar VR's, the program keeps its value.
struct AppRow {
    /// Menu: a Choice as a drop-down. Header: a group's name over the rows after it, in Settings;
    /// gone when none of them is there.
    enum class Kind { Switch, Choice, Slider, Button, Menu, Header };
    Id id = Id::None; ///< from Id::AppRow on
    AimGroup group = AimGroup::Aiming;
    Kind kind = Kind::Switch;
    const char* label = "";
    const char* tip = "";
    bool (*shown)(const MenuModel& model) = nullptr; ///< null: always
    int (*get)() = nullptr;      ///< a Button's: 1 while it's at it; null: 0 (a Header)
    void (*set)(int) = nullptr;  ///< any value of the row's; a Button's: 1 when pressed
    std::vector<std::string> options{}; ///< a Choice's; a Button's text, and while it's at it
    SliderRange range{};
    std::string (*text)(float value) = nullptr; ///< a Slider's
    bool last = false; ///< after Azahar VR's rows on its page, not before them
    bool more = false; ///< with `last`: on its page's More
    SettingsSection section = SettingsSection::Count; ///< not Count: there, and `group` isn't used
    std::string (*why_not)() = nullptr; ///< in Settings: not empty: greyed, with this as its tooltip
    /// A Menu's options when they change while the program runs (what is plugged in), in place of
    /// `options`. Any thread asks; what it gave stays as it is and is never freed.
    const std::vector<std::string>& (*options_now)() = nullptr;
    /// A Button's: rows of Azahar VR's that get these values with it, as if each was set.
    std::vector<std::pair<Id, int>> (*also)() = nullptr;
    /// This row of Azahar VR's is the next one, where its page has it; else as `last` says.
    Id before = Id::None;
};

/// What a row of Azahar VR's says in this program; null: as there.
struct AppWords {
    Id id = Id::None;
    const char* label = nullptr;
    const char* tip = nullptr;
    const char* off = nullptr; ///< Refresh Rate's first choice
    std::vector<const char*> option_tips{}; ///< by the shown order
    const char* (*tip_now)() = nullptr;     ///< asked before `tip`; null: that one
    /// Fewer choices than the row has, its first ones; null: all.
    const std::vector<std::string>* (*options_now)() = nullptr;
};

/// What a program that knows its game says on the Controls tab's Buttons: what a button does there
/// in place of the 3DS button it is. Each null: as in Azahar VR. The drawing thread calls them.
struct AppControls {
    /// The two pages' names.
    std::array<std::string, 2> (*pages)(const MenuModel& model) = nullptr;
    /// How high a page is, `width` dp wide; 0: the controllers' picture, as high as ever. Lower
    /// than that it is the same picture with less under it.
    float (*height)(const Kit& kit, const MenuModel& model, int page, float width) = nullptr;
    /// Draws a page, false: it is the controllers' picture.
    bool (*draw)(Kit& kit, const MenuModel& model, int page, const Rect& area) = nullptr;
    /// What stands at the controllers' picture (its first page).
    Vis::HelpDiagram (*diagram)(const MenuModel& model) = nullptr;
    /// Which device (Input::Devices' id) Edit Controls starts on; "": the headset's controllers.
    std::string (*edit)(const MenuModel& model) = nullptr;
    /// Whether Edit Controls has the headset's controllers now. Null: always.
    bool (*headset)() = nullptr;
};

struct AppMenu {
    /// The rail in order; empty: Azahar VR's tabs.
    std::vector<Plate> plates;
    /// Whether the app has this row or tab now (the way to play is in core.way); asked before the
    /// console's own rules. Null: all.
    bool (*row)(Id id, const CoreCaps& core) = nullptr;
    bool (*tab)(Tab tab, const CoreCaps& core) = nullptr;
    /// Not empty: this row of Azahar VR's is greyed, with this as its tooltip. Null: none.
    std::string (*why_not)(Id id, const MenuModel& model) = nullptr;
    std::vector<AppRow> rows;
    /// Another page for a row of Azahar VR's than `own`; AimGroup::Count: it isn't there.
    AimGroup (*aim_group)(Id id, AimGroup own, const MenuModel& model) = nullptr;
    /// The Main tab's page in place of Azahar VR's.
    void (*main)(AppPage& page) = nullptr;
    /// The game's own reticle once it could be read (MenuModel::reticle), any thread.
    std::shared_ptr<const AutosavePicture> (*reticle)() = nullptr;
    /// No Global and Per-Game: what is changed is the game's (the only one's).
    bool one_scope = false;
    /// Mods & Pack's Required part: the C-Stick mod for playing on the screens.
    bool required_mod = true;
    /// In one column: the Cheats page has Delete, a page where a press on a cheat asks and deletes
    /// it. Not the program's own (CheatSource::BuiltIn).
    bool delete_cheats = false;
    /// The page's About, a paragraph each; empty: Azahar VR's.
    std::vector<std::string> about;
    /// Aspect Ratio's choices: values of vr_top_aspect.
    std::vector<int> shapes{0, 1, 2, 3, 4, 5, 6};
    /// Rows of Settings' Immersive section that are under More of an Angel's Aim page instead. With
    /// any the section isn't there: its Primary Screen as Panel and Black Frame Insertion are the
    /// last of Graphics, the rest is gone.
    std::vector<std::pair<AimGroup, Id>> camera_rows{};
    /// Its own words for a row of Azahar VR's.
    std::vector<AppWords> words{};
    AppControls controls{};
    /// About as a page of Settings in place of the window: draws it `scroll` dp down in `list` and
    /// returns how high all of it is. Null: Id::AboutApp opens Azahar VR's window.
    float (*about_page)(Kit& kit, const Rect& list, float scroll) = nullptr;
    /// A page of the program's own in Settings, behind one of its rows (a Button). Null: none.
    struct RowPage {
        Id row = Id::None; ///< its targets have this id too, and an index each
        /// What it shows, another pointer when that has changed. The menu's thread.
        std::shared_ptr<const void> (*now)() = nullptr;
        void (*draw)(AppPage& page, const void* now) = nullptr;
        void (*press)(int index) = nullptr;
        void (*opened)() = nullptr;
    } row_page{};
};

const AppMenu& CurrentAppMenu();
/// The program's words for a row, or null.
const AppWords* AppWordsOf(Id id);
/// Its tooltip there now (tip_now, tip), null: the row's own.
const char* AppTipOf(Id id);
/// The program's own row, or null.
const AppRow* AppRowOf(Id id);
int AppRowValue(const MenuModel& model, Id id);
/// AppMenu::row_page is open, and its row is there now.
bool AppPageShows(const MenuModel& model, const MenuView& view);
/// The rows' values now, into the model.
void FillAppRows(MenuModel& model);
/// Once, before the menu's thread.
void SetAppMenu(AppMenu menu);

/// Whether a page of the Mods tab has its own place in the rail.
bool HasPlate(ModsSegment segment);
/// The plate of the page that shows, when it is one of those; else null.
const Plate* SegmentPlateOn(const MenuView& view);
bool HasAimPlate();
bool OnAimPlate(const MenuView& view);
/// Whether this plate's page is the one that shows.
bool PlateShows(const Plate& plate, const MenuView& view);
/// The rail as it shows now.
std::vector<Plate> RailPlates(const MenuModel& model);
/// Id::TabButton pressed.
void OpenPlate(MenuView& view, int index);

/// Aspect Ratio's row: its choices' names, and which one a value of vr_top_aspect is (-1: none).
std::vector<std::string> ShapeOptions();
int ShapeIndexOf(int value);
int ShapeValueAt(int index);

} // namespace FrameXr::Menu

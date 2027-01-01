// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharVR: how the in-game menu looks, apart from what is on it. One Look, Material 3 (md3.h)
// unless a program built from this tree registers its own with SetLook before the menu starts.
// Rows, wording, clicks and settings are the same with every look.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace FrameXr::Menu {

class Kit; // md3.h, as the rest of these
struct Rect;
enum class ButtonStyle;
enum class State;
enum class CardKind;
enum class Type;

/// The faces a look can bring.
enum class Face { Regular, Medium, Heading };

/// The colours behind Tok (md3.h), 0xRRGGBB. The defaults: Material 3's dark scheme
/// (steam-frame/dev/make-md3-fonts.py notes how they were made: material-color-utilities,
/// SchemeTonalSpot, 2021 spec, dark, seed #9CC9FF).
struct Palette {
    uint32_t primary = 0xA0CAFD;
    uint32_t on_primary = 0x003258;
    uint32_t primary_container = 0x194975;
    uint32_t on_primary_container = 0xD1E4FF;
    uint32_t secondary = 0xBBC7DB;
    uint32_t secondary_container = 0x3B4858;
    uint32_t on_secondary_container = 0xD6E3F7;
    uint32_t surface = 0x111418;
    uint32_t surface_container_low = 0x191C20;
    uint32_t surface_container = 0x1D2024;
    uint32_t surface_container_high = 0x272A2F;
    uint32_t surface_container_highest = 0x32353A;
    uint32_t on_surface = 0xE1E2E8;
    uint32_t on_surface_variant = 0xC3C7CF;
    uint32_t outline = 0x8D9199;
    uint32_t outline_variant = 0x42474E;
    uint32_t inverse_surface = 0xE1E2E8;
    uint32_t inverse_on_surface = 0x2E3135;
    uint32_t inverse_primary = 0x35618E; ///< AzaharFrame remap: snackbar actions (primary tone 40)
    uint32_t error = 0xFFB4AB;
    uint32_t error_container = 0x93000A;
    uint32_t on_error_container = 0xFFDAD6;
};

/// Sizes in dp that a look may have its own of: the drawing and the clicks both read these (Dim,
/// md3.h). The panel itself stays 840 x 560 (tab_menu.h).
struct Sizes {
    float panel_radius = 32.0f;
    float rail_w = 104.0f; ///< the rail on the left, the pane (the tab's content) to its right
    float rail_item_h = 72.0f; // AzaharFrame ui3: 80 until the seventh tab (Homebrew)
    float rail_item_small_h = 64.0f; ///< AzaharVR: with more tabs than fit at rail_item_h
    float rail_top = -1.0f; ///< where the first tab starts; under 0: the tabs are in the middle
    float pane_margin = 12.0f;
    float pane_radius = 24.0f;
    float pad = 24.0f;   ///< inside the pane's sides; at least 24, the scrollbar takes clicks there
    float pad_y = 24.0f; ///< inside its top and bottom
    float heading_h = 0.0f; ///< at the pane's top, for Parts::heading
    float strip_h = 0.0f;   ///< at the pane's bottom: with one, tooltips show in it, not at the row
    float row_h = 72.0f;    ///< a settings row; the lists scroll in steps of one
    float front_row_h = 49.0f; ///< a row of the Angel's Aim page's front view
    float bar_gap = 8.0f;      ///< from a page's top buttons to its list (Mods, Cheats)
    float row_out = 12.0f;     ///< how far a row's ground reaches past its label and its control
    float control_h = 48.0f; ///< segmented buttons, menu buttons, the rows' buttons
    float control_w = 420.0f; ///< the most a slider or a menu button takes of its row
    /// Every control of a list starts where the widest label lets it, control_w wide at most: one
    /// column. Otherwise choices and switches are as wide as they need.
    bool one_column = false;
    float label_gap = 24.0f; ///< between a row's label and its control
    float stat_row_h = 44.0f;
    float switch_w = 52.0f;
    float chip_h = 32.0f;      ///< Verified, Experimental after a name
    /// Verified has Recommended's badge after a name too: one mark, no chip beside it.
    bool one_mark = false;
    float menu_item_h = 48.0f; ///< an open menu's items
    float menu_pad = 8.0f;     ///< over and under them
    float diagram_text =
        1.0f; ///< the controller picture's labels, for a face wider than Material's
};

/// The type styles behind Type (md3.h): the size in dp and the face.
struct TypeStyle {
    float size;
    Face face;
};
struct Types {
    TypeStyle rail_label{14.0f, Face::Medium};
    TypeStyle label{16.0f, Face::Medium};
    TypeStyle body{18.0f, Face::Regular};
    TypeStyle value{18.0f, Face::Medium};
    TypeStyle title{20.0f, Face::Medium};
    TypeStyle headline{26.0f, Face::Heading};
    TypeStyle tooltip{14.0f, Face::Regular};
    TypeStyle typed{26.0f, Face::Heading}; ///< a face that has small letters
};

/// The toasts and labels over the game (hud.cpp).
struct Toasts {
    uint32_t ground = 0x1C1C22;
    uint32_t text = 0xF0F0F5;
    uint32_t icon = 0xC3C7CF;
    uint32_t mark = 0xA0CAFD;  ///< a progress ring
    uint32_t track = 0x3B4858; ///< what is left of the ring
};

/// Where a slider's value 0 and 1 are: the track's ends, and how far inside them the middle of the
/// handle stops.
struct SliderEnds {
    float x0 = 0.0f, x1 = 0.0f;
    float inset = 2.0f;
};

/// Font files, base64 as md3_fonts.h has them. None: Google Sans Flex, which also draws the letters
/// a look's face lacks.
struct Faces {
    const char* regular = nullptr;
    const char* medium = nullptr;  ///< labels, values
    const char* heading = nullptr; ///< Type::Headline and Kit::TextIn(Face::Heading, ...)
};

/// A look's own drawing of the kit's parts, called with what Kit's function of that name got. None:
/// Material's, which a part may also call (Kit's M3... functions) to draw over it. A part draws
/// inside its rectangle: that is where clicks land.
struct Parts {
    void (*panel)(Kit&, const Rect&) = nullptr; ///< the whole menu's ground
    void (*pane)(Kit&, const Rect&) = nullptr;  ///< the open tab's ground
    /// Over the open tab, in Sizes::heading_h: its name, or an inner page's with Back before it
    /// (Kit::HeadingBack is where that is clicked).
    void (*heading)(Kit&, const Rect&, const std::string& text, bool back, State) = nullptr;
    /// Under a row's label and control. `whole`: a click anywhere on it is the row's (a switch).
    void (*row)(Kit&, const Rect&, float radius, State, bool whole) = nullptr;
    void (*card)(Kit&, const Rect&, CardKind, float opacity, State) = nullptr;
    void (*rail_item)(Kit&, const Rect&, char32_t icon, const std::string& label, bool active,
                      State) = nullptr;
    void (*button)(Kit&, const Rect&, ButtonStyle, char32_t icon, const std::string& label, State,
                   Type) = nullptr;
    void (*tile)(Kit&, const Rect&, ButtonStyle, char32_t icon, const std::string& label,
                 State) = nullptr;
    /// The three go together: how wide the choices are, their edges (clicks use them), the drawing.
    float (*segmented_width)(const Kit&, const std::vector<std::string>& options,
                             float max_width) = nullptr;
    std::vector<float> (*segment_edges)(const Kit&, const Rect&,
                                        const std::vector<std::string>& options) = nullptr;
    void (*segmented)(Kit&, const Rect&, const std::vector<std::string>& options, int selected,
                      int hover, int pressed, bool disabled) = nullptr;
    void (*toggle)(Kit&, const Rect&, bool on, State) = nullptr; ///< Kit::Switch
    /// The two go together: where the track ends (clicks use it), the drawing.
    SliderEnds (*slider_ends)(const Kit&, const Rect&, bool with_value) = nullptr;
    void (*slider)(Kit&, const Rect&, float t, const std::string& value, State, int stops,
                   bool with_value) = nullptr;
    void (*menu_button)(Kit&, const Rect&, const std::string& value, bool open, State,
                        bool recommended) = nullptr;
    void (*menu)(Kit&, const Rect& box, const std::vector<std::string>& options, int selected,
                 int hover, int recommended) = nullptr;
    /// Over a scrolling list's own area: `above` and `below`, there is more that way.
    void (*list_ends)(Kit&, const Rect& list, bool above, bool below) = nullptr;
    /// `box` fits the lines at the row, or is the strip (Sizes::strip_h).
    void (*tooltip)(Kit&, const Rect& box, const std::vector<std::string>& lines) = nullptr;
};

struct Look {
    Palette palette;
    Sizes sizes;
    Types types;
    Toasts toasts;
    Faces faces;
    Parts parts;
};

namespace LookDetail {
extern Look live; ///< read through CurrentLook, Tok and Dim (md3.h), written by SetLook alone
}

/// Registers a look: once, before anything draws (the menu's thread, the toasts), as nothing
/// locks it.
void SetLook(const Look& look);
inline const Look& CurrentLook() {
    return LookDetail::live;
}

} // namespace FrameXr::Menu

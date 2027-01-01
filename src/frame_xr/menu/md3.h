// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame tabmenu: Material 3 for the in-VR menu, drawn by the project's CPU canvas
// (frame_xr/ui). A dark Material 3 colour scheme (tonal spot, from the port's accent #9CC9FF),
// Google Sans Flex text and Material Symbols Rounded icons (both embedded, md3_fonts.h), and the
// components the menu uses: navigation rail items, filled and tonal buttons, segmented buttons,
// switches, sliders, menu buttons and menus, list rows, plain tooltips, each with Material's
// state layers (hover 8 %, pressed 10 %, disabled 38 %).
//
// Everything is laid out in dp; the kit turns dp into canvas pixels (px_per_dp). On the panel,
// 1 dp is 1.25 mm at the menu's 1.2 m (about 1 mm at 1 m, 0.06 degrees).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "frame_xr/menu/look.h"
#include "frame_xr/ui/ui_canvas.h"
#include "frame_xr/ui/ui_ttf.h"

namespace FrameXr::Menu {

using frame_xr::ui::Canvas;
using frame_xr::ui::Color;

/// Material 3's colour roles, 0xRRGGBB, as the look in use has them (look.h).
namespace Tok {
inline constexpr const uint32_t& kPrimary = LookDetail::live.palette.primary;
inline constexpr const uint32_t& kOnPrimary = LookDetail::live.palette.on_primary;
inline constexpr const uint32_t& kPrimaryContainer = LookDetail::live.palette.primary_container;
inline constexpr const uint32_t& kOnPrimaryContainer = LookDetail::live.palette.on_primary_container;
inline constexpr const uint32_t& kSecondary = LookDetail::live.palette.secondary;
inline constexpr const uint32_t& kSecondaryContainer = LookDetail::live.palette.secondary_container;
inline constexpr const uint32_t& kOnSecondaryContainer = LookDetail::live.palette.on_secondary_container;
inline constexpr const uint32_t& kSurface = LookDetail::live.palette.surface;
inline constexpr const uint32_t& kSurfaceContainerLow = LookDetail::live.palette.surface_container_low;
inline constexpr const uint32_t& kSurfaceContainer = LookDetail::live.palette.surface_container;
inline constexpr const uint32_t& kSurfaceContainerHigh = LookDetail::live.palette.surface_container_high;
inline constexpr const uint32_t& kSurfaceContainerHighest = LookDetail::live.palette.surface_container_highest;
inline constexpr const uint32_t& kOnSurface = LookDetail::live.palette.on_surface;
inline constexpr const uint32_t& kOnSurfaceVariant = LookDetail::live.palette.on_surface_variant;
inline constexpr const uint32_t& kOutline = LookDetail::live.palette.outline;
inline constexpr const uint32_t& kOutlineVariant = LookDetail::live.palette.outline_variant;
inline constexpr const uint32_t& kInverseSurface = LookDetail::live.palette.inverse_surface;
inline constexpr const uint32_t& kInverseOnSurface = LookDetail::live.palette.inverse_on_surface;
inline constexpr const uint32_t& kInversePrimary = LookDetail::live.palette.inverse_primary;
inline constexpr const uint32_t& kError = LookDetail::live.palette.error;
inline constexpr const uint32_t& kErrorContainer = LookDetail::live.palette.error_container;
inline constexpr const uint32_t& kOnErrorContainer = LookDetail::live.palette.on_error_container;
} // namespace Tok

/// The look's sizes (look.h), dp.
namespace Dim {
inline constexpr const float& kPanelRadius = LookDetail::live.sizes.panel_radius;
inline constexpr const float& kRailW = LookDetail::live.sizes.rail_w;
inline constexpr const float& kRailItemH = LookDetail::live.sizes.rail_item_h;
inline constexpr const float& kRailItemSmallH = LookDetail::live.sizes.rail_item_small_h;
inline constexpr const float& kRailTop = LookDetail::live.sizes.rail_top;
inline constexpr const float& kPaneMargin = LookDetail::live.sizes.pane_margin;
inline constexpr const float& kPaneRadius = LookDetail::live.sizes.pane_radius;
inline constexpr const float& kPad = LookDetail::live.sizes.pad;
inline constexpr const float& kPadY = LookDetail::live.sizes.pad_y;
inline constexpr const float& kHeadingH = LookDetail::live.sizes.heading_h;
inline constexpr const float& kStripH = LookDetail::live.sizes.strip_h;
inline constexpr const float& kRowH = LookDetail::live.sizes.row_h;
inline constexpr const float& kFrontRowH = LookDetail::live.sizes.front_row_h;
inline constexpr const float& kBarGap = LookDetail::live.sizes.bar_gap;
inline constexpr const float& kRowOut = LookDetail::live.sizes.row_out;
inline constexpr const float& kControlW = LookDetail::live.sizes.control_w;
inline constexpr const bool& kOneColumn = LookDetail::live.sizes.one_column;
inline constexpr const float& kControlH = LookDetail::live.sizes.control_h;
inline constexpr const float& kLabelGap = LookDetail::live.sizes.label_gap;
inline constexpr const float& kStatRowH = LookDetail::live.sizes.stat_row_h;
inline constexpr const float& kSwitchW = LookDetail::live.sizes.switch_w;
inline constexpr const float& kChipH = LookDetail::live.sizes.chip_h;
inline constexpr const bool& kOneMark = LookDetail::live.sizes.one_mark;
inline constexpr const float& kDiagramText = LookDetail::live.sizes.diagram_text;
inline constexpr const float& kMenuItemH = LookDetail::live.sizes.menu_item_h;
inline constexpr const float& kMenuPad = LookDetail::live.sizes.menu_pad;
} // namespace Dim

/// Material state layer opacities.
constexpr float kHoverLayer = 0.08f;
constexpr float kPressedLayer = 0.10f;
constexpr float kDisabledContent = 0.38f;
constexpr float kDisabledContainer = 0.12f;

enum class State { Rest, Hover, Pressed, Disabled };

/// The type styles of the menu: Material's type scale, one step larger for the panel's angular
/// size (sizes in dp; Medium = weight 500).
enum class Type {
    RailLabel, ///< Label Large: 14, Medium
    Label,     ///< buttons, segments: 16, Medium
    Body,      ///< list row labels: 18
    Value,     ///< values (stats, sliders): 18, Medium
    Title,     ///< the filled button: 20, Medium
    Headline,  ///< the game's title: 26
    Tooltip,   ///< plain tooltips: 14
    Typed,     ///< the keyboard's letters: 26
};

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float W() const {
        return x1 - x0;
    }
    float H() const {
        return y1 - y0;
    }
    float Cx() const {
        return (x0 + x1) * 0.5f;
    }
    float Cy() const {
        return (y0 + y1) * 0.5f;
    }
    bool Contains(float x, float y) const {
        return x >= x0 && x < x1 && y >= y0 && y < y1;
    }
};

/// `c`, a page's labels and controls, out to where its rows' grounds and buttons end.
inline Rect Wide(const Rect& c) {
    // Material's rows reach 12 past them, its buttons don't. In one column both end together.
    const float out = Dim::kRowOut + (Dim::kOneColumn ? 6.0f : -12.0f);
    return {c.x0 - out, c.y0, c.x1 + out, c.y1};
}

enum class ButtonStyle { Filled, Tonal, Danger, Text };
enum class CardKind { Slot, Autosave, List, Dialog, Snackbar, Keyboard, Key, KeyLit };

/// AzaharFrame menuux: a line of text as drawn (for the overflow tests): its box from the cap
/// height to the baseline, the clip it was drawn in, the text.
struct DrawnText {
    Rect box;
    Rect clip;
    std::string text;
};

class Kit {
public:
    explicit Kit(float px_per_dp);

    float Px() const {
        return s;
    }
    /// The canvas to draw on (dp coordinates from its top left).
    void Begin(Canvas& canvas);
    /// AzaharFrame menuux: every line of text drawn from now on is added to `out` (none: off).
    void RecordText(std::vector<DrawnText>* out) {
        record = out;
    }
    /// Drawing outside `r` is dropped (a scrolled list); ClearClip ends it.
    void Clip(const Rect& r);
    void ClearClip();
    const Rect& Clipped() const {
        return clip;
    }
    /// AzaharVR: the canvas, for a look's own shapes (pixels, Px() a dp; keep to its clip).
    Canvas& Target() {
        return *cv;
    }
    /// AzaharVR: sliders without their knob while something else stands for it.
    void HideKnob(bool hide) {
        knob_hidden = hide;
    }
    bool KnobHidden() const {
        return knob_hidden;
    }
    /// AzaharVR: from now on tooltips are drawn here, not where they are asked for (an empty one:
    /// off).
    void TooltipsIn(const Rect& strip) {
        tip_strip = strip;
    }
    /// AzaharVR: how wide a line in the strip can be.
    float StripTextWidth() const {
        return tip_strip.W() - 48.0f;
    }

    // Primitives (dp).
    void Fill(const Rect& r, float radius, uint32_t rgb, float opacity = 1.0f);
    void FillCorners(const Rect& r, float tl, float tr, float br, float bl, uint32_t rgb,
                     float opacity = 1.0f);
    void Stroke(const Rect& r, float radius, float width, uint32_t rgb, float opacity = 1.0f);
    void Line(float x0, float y0, float x1, float y1, float width, uint32_t rgb,
              float opacity = 1.0f);
    void Dot(float cx, float cy, float radius, uint32_t rgb, float opacity = 1.0f);
    /// Text on a baseline (align 0 left, 1 centre, 2 right); returns its width.
    float Text(float x, float baseline, Type type, uint32_t rgb, const std::string& s,
               int align = 0, float opacity = 1.0f);
    /// Text centred vertically on `cy` (by its capital height).
    float TextMid(float x, float cy, Type type, uint32_t rgb, const std::string& s, int align = 0,
                  float opacity = 1.0f);
    /// Text at any size (dp), for the controller diagram's labels.
    float TextSized(float x, float baseline, float size_dp, bool medium, uint32_t rgb,
                    const std::string& s, int align = 0, float opacity = 1.0f);
    /// AzaharVR: the same in any of the look's faces, for its own parts.
    float TextIn(Face face, float x, float baseline, float size_dp, uint32_t rgb,
                 const std::string& s, int align = 0, float opacity = 1.0f);
    float TextWidthIn(Face face, float size_dp, const std::string& s) const;
    float CapHeightIn(Face face, float size_dp) const;
    float TextWidth(Type type, const std::string& s) const;
    float TextWidthSized(float size_dp, bool medium, const std::string& s) const;
    float CapHeightSized(float size_dp, bool medium) const;
    std::string Fit(Type type, const std::string& s, float width) const;
    /// For TextSized(size_dp, not medium).
    std::string FitSized(float size_dp, const std::string& s, float width) const;
    void Icon(float cx, float cy, float size, char32_t icon, bool filled, uint32_t rgb,
              float opacity = 1.0f);
    /// Straight-alpha RGBA8 pixels drawn into `r`.
    void Image(const uint8_t* rgba, int w, int h, const Rect& r);
    /// AzaharVR: the same at the largest whole number of canvas pixels a pixel that fits, in the
    /// middle of `r`, not smoothed; `radius` (dp) rounds its corners. Returns where it is.
    Rect ImageWhole(const uint8_t* rgba, int w, int h, const Rect& r, float radius,
                    float opacity = 1.0f);
    /// The image in proportion, as large as fits, smoothed.
    Rect ImageFit(const uint8_t* rgba, int w, int h, const Rect& r, float radius,
                  float opacity = 1.0f);
    /// A state layer of `rgb` over `r` for `state` (nothing at rest or disabled).
    void StateLayer(const Rect& r, float radius, uint32_t rgb, State state);

    // Components (dp). Hit targets are the rectangles given; each is at least 48 dp tall. Each is
    // the look's own part when it has one (look.h), else Material's, M3... below.
    /// The whole menu's ground, and the open tab's.
    void Panel(const Rect& r, float radius);
    void Pane(const Rect& r, float radius);
    /// The open page's name over it (Material: nothing), with Back before an inner page's.
    void Heading(const Rect& r, const std::string& text, bool back = false,
                 State state = State::Rest);
    /// Where Back is in a heading.
    static Rect HeadingBack(const Rect& r);
    /// Under a row's label and control: Material's state layer when the row itself is clicked
    /// (`whole`), else nothing.
    void Row(const Rect& r, float radius, State state, bool whole);
    /// A ground of its own: a save slot, the autosave card, an open list, a dialog. Material: `rgb`
    /// at `opacity`, `on` over it for the state.
    void Card(const Rect& r, CardKind kind, float radius, uint32_t rgb, float opacity, uint32_t on,
              State state);
    /// A navigation rail item: the indicator pill (56 x 32) with the icon, the label under it.
    void RailItem(const Rect& r, char32_t icon, const std::string& label, bool active, State state);
    /// A common button: the icon (may be 0) before the label, a full pill.
    void Button(const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
                State state, Type type = Type::Label);
    /// A large button with the icon over the label (the Main tab's tiles).
    void Tile(const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
              State state);
    /// Segmented buttons: equal segments, the selected one filled with a check. `hover` and
    /// `pressed` are segment indices or -1.
    void Segmented(const Rect& r, const std::vector<std::string>& options, int selected, int hover,
                   int pressed, bool disabled = false);
    /// A switch centred vertically in `r`, at its right end (52 x 32).
    void Switch(const Rect& r, bool on, State state);
    /// Where Slider's track is in `r` (hit testing).
    SliderEnds SliderTrack(const Rect& r, bool with_value = true) const;
    /// A slider in `r`: `t` 0..1, the value text at the right.
    void Slider(const Rect& r, float t, const std::string& value, State state, int stops = 0,
                bool with_value = true);
    /// A tonal menu button showing `value` with a drop-down arrow.
    /// `recommended`: the Recommended badge (name_chip.h) after the value.
    void MenuButton(const Rect& r, const std::string& value, bool open, State state,
                    bool recommended = false);
    /// An open menu of `options` at `r` (its top left and width; the height follows).
    /// `recommended` is the index of the option with the Recommended badge after it (-1 = none).
    Rect Menu(const Rect& r, const std::vector<std::string>& options, int selected, int hover,
              int recommended = -1);
    /// How tall a menu of `options` is, and where its item `i` is in its box (hit testing).
    static float MenuHeight(std::size_t options) {
        return Dim::kMenuPad * 2.0f + Dim::kMenuItemH * static_cast<float>(options);
    }
    static Rect MenuItem(const Rect& box, std::size_t i) {
        const float y0 = box.y0 + Dim::kMenuPad;
        return {box.x0, y0 + Dim::kMenuItemH * static_cast<float>(i), box.x1,
                y0 + Dim::kMenuItemH * static_cast<float>(i + 1)};
    }
    /// A plain tooltip above (or below) the point.
    void Tooltip(float cx, float y, const std::string& text, bool above = true);
    /// AzaharFrame modcat2: a tooltip of up to three sentences, wrapped to `max_w` and sized to
    /// fit (left aligned lines); `lines` is the line count it needs (for placing it).
    void TooltipWrapped(float cx, float y, const std::string& text, bool above, float max_w);
    /// The lines TooltipWrapped draws.
    std::vector<std::string> TooltipLines(const std::string& text, float max_w) const;

    /// The width a segmented button wants for `options` within `max_width`: equal segments as
    /// wide as the widest label, or, when those do not fit, each as wide as its own label.
    float SegmentedWidth(const std::vector<std::string>& options, float max_width = 1e9f) const;
    /// The segments' edges in `r` (count + 1 values), as Segmented draws them (hit testing).
    std::vector<float> SegmentEdges(const Rect& r, const std::vector<std::string>& options) const;

    // Material's own, for a look's part that draws over them.
    void M3RailItem(const Rect& r, char32_t icon, const std::string& label, bool active, State state);
    void M3Button(const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
                  State state, Type type);
    void M3Tile(const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
                State state);
    void M3Segmented(const Rect& r, const std::vector<std::string>& options, int selected, int hover,
                     int pressed, bool disabled);
    float M3SegmentedWidth(const std::vector<std::string>& options, float max_width) const;
    std::vector<float> M3SegmentEdges(const Rect& r, const std::vector<std::string>& options) const;
    void M3Switch(const Rect& r, bool on, State state);
    void M3Slider(const Rect& r, float t, const std::string& value, State state, int stops,
                  bool with_value);
    void M3MenuButton(const Rect& r, const std::string& value, bool open, State state,
                      bool recommended);
    void M3Menu(const Rect& box, const std::vector<std::string>& options, int selected, int hover,
                int recommended);

private:
    float D(float dp) const {
        return dp * s;
    }
    bool StripTooltip(const std::string& text);
    float SizeOf(Type type) const;
    Face FaceOf(Type type) const;

    Canvas* cv = nullptr;
    float s;
    frame_xr::ui::TtfFont* faces[3]; ///< by Face
    std::vector<DrawnText>* record = nullptr; ///< AzaharFrame menuux
    Rect clip{-1e9f, -1e9f, 1e9f, 1e9f};
    Rect tip_strip{}; ///< AzaharVR: TooltipsIn
    bool knob_hidden = false; ///< AzaharVR: HideKnob
};

/// Opaque colour from 0xRRGGBB with an opacity.
inline Color Rgb(uint32_t rgb, float opacity = 1.0f) {
    return frame_xr::ui::rgb(static_cast<int>((rgb >> 16) & 255), static_cast<int>((rgb >> 8) & 255),
                             static_cast<int>(rgb & 255), opacity);
}

} // namespace FrameXr::Menu

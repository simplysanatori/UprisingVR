// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/look/look.h"

#include <algorithm>
#include <cmath>

#include "frame_xr/menu/md3.h"
#include "frame_xr/menu/md3_fonts.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/look/look_fonts.h"
#include "uprising_vr/look/paint.h"

namespace UprisingVr::Look {

using namespace FrameXr::Menu;
namespace Sym = FrameXr::Menu::Icon;

namespace {

constexpr float kPanelW = 840.0f, kPanelH = 560.0f; // tab_menu.h
constexpr float kPaperRadius = 26.0f;
constexpr float kBandY = 502.0f;                 ///< the black band, to the panel's bottom
constexpr float kBandText = kPanelW - 84.0f;     ///< the widest line in it
constexpr float kLeft = 206.0f, kRight = 812.0f; ///< the heading and its line
constexpr float kDim = 0.42f;                    ///< what can't be used now

/// Room round every control for the rim of what I point at, so it stays inside its rectangle.
constexpr float kRim = 3.0f;
constexpr float kColumn = 336.0f; ///< the controls' column
constexpr float kPillRadius = 9.0f;
constexpr float kValueW = 72.0f; ///< a slider's number, right of its track
constexpr float kKnobW = 30.0f, kKnobH = 26.0f;

bool Pointed(State s) {
    return s == State::Hover || s == State::Pressed;
}
Rect Grown(const Rect& r, float by) {
    return {r.x0 - by, r.y0 - by, r.x1 + by, r.y1 + by};
}

/// A frame with its fill: the game's dialog buttons, the ways to play, the open lists.
void Framed(Kit& kit, const Rect& r, float radius, uint32_t ring, uint32_t fill, float side,
            float top, float opacity = 1.0f) {
    kit.Fill(r, radius, ring, opacity);
    kit.Fill({r.x0 + side, r.y0 + top, r.x1 - side, r.y1 - top}, std::max(2.0f, radius - top), fill,
             opacity);
}

/// A dialog button inside `r`, pointed at or not, without its words.
void Pill(Kit& kit, const Rect& r, State state, uint32_t ring, uint32_t fill) {
    const Rect in = Grown(r, -kRim);
    const float radius = std::min(kPillRadius, in.H() * 0.5f);
    const float op = state == State::Disabled ? kDim : 1.0f;
    if (Pointed(state)) {
        FillSoft(kit, r, radius + kRim, 1.2f, Colour::kPoint);
        kit.Fill(Grown(in, 0.8f), radius + 0.8f, 0xFFFFFF);
    }
    Framed(kit, in, radius, ring, fill, std::min(6.0f, in.W() * 0.08f), 3.0f, op);
    if (state == State::Pressed) {
        kit.Fill(in, radius, Colour::kInk, 0.12f);
    }
}
void Pill(Kit& kit, const Rect& r, bool chosen, State state) {
    Pill(kit, r, state, chosen ? Colour::kChosenRing : Colour::kTan,
         chosen ? Colour::kChosen : Colour::kCream);
}
uint32_t PillInk(bool chosen) {
    return chosen ? Colour::kChosenRing : Colour::kBrown;
}

// ---- Grounds ---------------------------------------------------------------------------------

void Panel(Kit& kit, const Rect& r) {
    Paper(kit, r, kPaperRadius);
    if (r.W() == kPanelW && r.H() == kPanelH) { // the menu, not the keyboard
        kit.FillCorners({r.x0, r.y0 + kBandY, r.x1, r.y1}, 0.0f, 0.0f, kPaperRadius, kPaperRadius,
                        Colour::kInk);
    }
}

void Pane(Kit&, const Rect&) {}

void Heading(Kit& kit, const Rect& r, const std::string& text, bool back, State state) {
    float x = kLeft, size = 32.0f;
    if (back) {
        // The game's black arrow, 32 wide, its middle on the capitals'.
        const float cy = r.y0 + 39.0f;
        const auto arrow = [&](float grow, uint32_t rgb) {
            const float w = 9.0f + grow * 2.0f;
            // The head, then the hook: up its right side and back under.
            for (float i = 0.0f; i <= 11.0f + grow; i += 0.5f) {
                const float half = i * 0.95f + grow;
                kit.Fill(
                    {x + 1.0f + i - grow, cy - 4.5f - half, x + 2.0f + i - grow, cy - 4.5f + half},
                    0.0f, rgb);
            }
            kit.Line(x + 10.0f, cy - 4.5f, x + 25.0f, cy - 4.5f, w, rgb);
            kit.Line(x + 25.0f, cy - 4.5f, x + 29.0f, cy, w, rgb);
            kit.Line(x + 29.0f, cy, x + 29.0f, cy + 6.0f, w, rgb);
            kit.Line(x + 29.0f, cy + 6.0f, x + 25.0f, cy + 10.5f, w, rgb);
            kit.Line(x + 25.0f, cy + 10.5f, x + 7.0f, cy + 10.5f, w, rgb);
        };
        arrow(1.6f, Pointed(state) ? Colour::kPoint : 0xFFFFFF);
        arrow(0.0f, Colour::kInk);
        x += 52.0f;
    }
    const float room = std::min(kRight, r.x1 - 24.0f) - x;
    const auto wide = [&](const std::string& s) {
        return kit.TextWidthIn(Face::Heading, size, s) > room;
    };
    while (size > 20.0f && wide(text)) {
        size -= 1.0f;
    }
    std::string shown = text; // a pack's or an archive's name can be any length
    while (wide(shown + (shown == text ? "" : "…")) && !shown.empty()) {
        do {
            shown.pop_back();
        } while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80);
        if (!shown.empty() && static_cast<unsigned char>(shown.back()) >= 0xC0) {
            shown.pop_back(); // a lead byte alone
        }
    }
    kit.TextIn(Face::Heading, x, 54.0f, size, Colour::kInk, shown == text ? text : shown + "…");
    const float mid = kLeft + (kRight - kLeft) * 0.5f;
    FillGradient(kit, {kLeft, 67.0f, mid + 1.0f, 70.0f}, 1.5f, {0xFF13DF, 0x4A2BE0, 0, 0, 1, 0});
    FillGradient(kit, {mid - 1.0f, 67.0f, kRight, 70.0f}, 1.5f, {0x4A2BE0, 0x27E0D0, 0, 0, 1, 0});
}

/// The options bar: grey between two black lines, a black scroll end at each side.
void Row(Kit& kit, const Rect& r, float, State state, bool) {
    const float gap = kRim; // between two bars, both have a part of it for the rim
    const Rect b{r.x0, r.y0 + gap, r.x1, r.y1 - gap};
    const bool hot = Pointed(state);
    if (hot) {
        const float g = gap;
        ScrollEnd(kit, b.x0, 1, b.y0, b.y1, g, Colour::kPoint);
        ScrollEnd(kit, b.x1, -1, b.y0, b.y1, g, Colour::kPoint);
        FillSoft(kit, {b.x0 + 9.0f, b.y0 - g, b.x1 - 9.0f, b.y1 + g}, 0.0f, 1.2f, Colour::kPoint);
    }
    ScrollEnd(kit, b.x0, 1, b.y0, b.y1, 0.0f, Colour::kInk);
    ScrollEnd(kit, b.x1, -1, b.y0, b.y1, 0.0f, Colour::kInk);
    kit.Fill({b.x0 + 8.0f, b.y0, b.x1 - 8.0f, b.y1}, 0.0f, Colour::kInk);
    const Rect in{b.x0 + 11.0f, b.y0 + 2.6f, b.x1 - 11.0f, b.y1 - 2.6f};
    FillGradient(kit, in, 0.0f,
                 hot ? Gradient{Colour::kBarHotTop, Colour::kBarHotBottom}
                     : Gradient{Colour::kBarTop, Colour::kBarBottom});
    if (state == State::Pressed) {
        kit.Fill(in, 0.0f, Colour::kInk, 0.08f);
    }
    for (const int side : {1, -1}) {
        const float x = side > 0 ? b.x0 : b.x1, s = static_cast<float>(side);
        const float cy = b.Cy(), h = b.H();
        // The curl in the scroll's end.
        for (const float up : {-1.0f, 1.0f}) {
            kit.Line(x + s * 5.0f, cy, x + s * 8.5f, cy + up * h * 0.13f, 1.3f, 0xC9C9C9);
            kit.Line(x + s * 8.5f, cy + up * h * 0.13f, x + s * 11.0f, cy + up * h * 0.03f, 1.3f,
                     0xC9C9C9);
        }
        kit.Line(x + s * 14.5f, in.y0 + 0.5f, x + s * 14.5f, in.y1 - 0.5f, 0.8f, Colour::kTrack);
    }
}

/// Save slots and the autosave card: cream in tan, as the choices. Lists and dialogs: black round
/// the dialog's yellowish paper.
void Card(Kit& kit, const Rect& r, CardKind kind, float opacity, State state) {
    if (kind == CardKind::List || kind == CardKind::Dialog) {
        FillSoft(kit, Grown(r, 6.0f), 22.0f, 6.0f, Colour::kInk, 0.22f);
        Framed(kit, r, 17.0f, Colour::kInk, Colour::kDialog, 4.0f, 4.0f);
        return;
    }
    if (kind == CardKind::Snackbar) {
        kit.Fill(r, 12.0f, Colour::kInk);
        kit.Stroke(Grown(r, -4.0f), 9.0f, 1.5f, 0xCCC4AB);
        return;
    }
    if (kind == CardKind::Keyboard) {
        Paper(kit, r, kPaperRadius);
        return;
    }
    if (kind == CardKind::Key || kind == CardKind::KeyLit) {
        Pill(kit, r, kind == CardKind::KeyLit, state);
        return;
    }
    if (Pointed(state)) {
        FillSoft(kit, Grown(r, 3.5f), 15.0f, 1.2f, Colour::kPoint);
    }
    Framed(kit, r, 12.0f, Colour::kTan, Colour::kCream, 4.0f, 4.0f, opacity);
    if (state == State::Pressed) {
        kit.Fill(r, 12.0f, Colour::kInk, 0.12f);
    }
}

// ---- Plates ----------------------------------------------------------------------------------

struct Plate {
    char32_t icon;
    uint32_t frame, tint;
};
constexpr Plate kPlates[]{
    {Sym::kHome, 0xB3261E, 0xFFD0C4},      {Sym::kViewInAr, 0x75611B, 0xFFE244},
    {Sym::kOpenWith, 0x275CA3, 0xA9E3FF},  {Sym::kStadiaController, 0x275CA3, 0xA9E3FF},
    {Sym::kCode, 0x277327, 0x8FEA74},      {Sym::kExtension, 0x277327, 0x8FEA74},
    {Sym::kMonitoring, 0x277327, 0x8FEA74}, {Sym::kSettings, 0x753391, 0xDDA0F4},
};

void RailItem(Kit& kit, const Rect& r, char32_t icon, const std::string& label, bool active,
              State state) {
    const Plate* plate = &kPlates[std::size(kPlates) - 1];
    for (const Plate& p : kPlates) {
        if (p.icon == icon) {
            plate = &p;
        }
    }
    const Rect at{r.x0 + 20.0f, r.Cy() - 22.0f, r.x1, r.Cy() + 22.0f};
    if (active) {
        if (Pointed(state)) { // apart from its own red
            FillSoft(kit, Grown(at, 10.0f), 21.0f, 1.2f, Colour::kPoint);
            kit.Fill(Grown(at, 7.0f), 19.0f, 0xFFFFFF);
        }
        // Red to orange along the plate, black inside it.
        FillGradient(kit, Grown(at, 5.0f), 17.0f, {0xFF4542, 0xFF8A1E, 0, 0, 1, 0});
        kit.Fill(Grown(at, 1.0f), 13.0f, Colour::kInk);
    } else {
        if (Pointed(state)) {
            FillSoft(kit, Grown(at, 4.0f), 15.0f, 1.2f, Colour::kPoint);
        }
        kit.Fill(at, 12.0f, plate->frame);
    }
    FillGradient(kit, Grown(at, -4.0f), 8.0f, {0xFFFFF6, plate->tint, 0.3f, 0.0f, 1.0f, 0.1f});
    if (state == State::Pressed) {
        kit.Fill(Grown(at, -4.0f), 8.0f, Colour::kInk, 0.10f);
    }
    const uint32_t ink = active ? Colour::kInk : plate->frame;
    kit.Icon(at.x0 + 28.0f, at.Cy(), 25.0f, icon, true, ink);
    const float x = at.x0 + 48.0f, room = at.x1 - 8.0f - x;
    float size = 18.5f;
    while (size > 15.0f && kit.TextWidthIn(Face::Heading, size, label) > room) {
        size -= 0.5f;
    }
    HaloText(kit, Face::Heading, x, at.Cy() + kit.CapHeightIn(Face::Heading, size) * 0.5f, size,
             ink, 0xFFFFFF, 1.25f, label);
}

// ---- Buttons ---------------------------------------------------------------------------------

/// The icon and the words, centred together.
void Pair(Kit& kit, const Rect& r, char32_t icon, float icon_size, float gap, Face face, float size,
          uint32_t ink, const std::string& text, float opacity) {
    const float room = r.W() - 16.0f;
    float w = 0.0f;
    const float lead = icon ? icon_size + gap : 0.0f;
    while ((w = kit.TextWidthIn(face, size, text)) + lead > room && size > 13.5f) {
        size -= 0.5f;
    }
    const float x = r.Cx() - (w + lead) * 0.5f;
    if (icon) {
        kit.Icon(x + icon_size * 0.5f, r.Cy(), icon_size, icon, true, ink, opacity);
    }
    kit.TextIn(face, x + lead, r.Cy() + kit.CapHeightIn(face, size) * 0.5f, size, ink, text, 0,
               opacity);
}

void Button(Kit& kit, const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
            State state, Type type) {
    const float op = state == State::Disabled ? kDim : 1.0f;
    if (style == ButtonStyle::Filled && type == Type::Title) {
        // Continue: the game's black Resume plate.
        if (Pointed(state)) {
            FillSoft(kit, Grown(r, 3.5f), 15.0f, 1.2f, Colour::kPoint);
        }
        kit.Fill(r, 12.0f, Colour::kInk, op);
        kit.Stroke(Grown(r, -4.0f), 9.0f, 1.5f,
                   state == State::Pressed ? Colour::kChosen : 0xCCC4AB, op);
        Pair(kit, r, icon, r.H() * 0.6f, 6.0f, Face::Heading, r.H() * 0.467f, 0xFFFFFF, label, op);
        return;
    }
    const bool chosen = style == ButtonStyle::Filled;
    const bool danger = style == ButtonStyle::Danger;
    Pill(kit, r, state,
         danger   ? Colour::kDanger
         : chosen ? Colour::kChosenRing
                  : Colour::kTan,
         chosen ? Colour::kChosen : Colour::kCream);
    const uint32_t ink = danger ? Colour::kDanger : PillInk(chosen);
    Pair(kit, r, icon, 20.0f, 8.0f, Face::Medium, type == Type::Title ? 17.0f : 15.0f, ink, label,
         op);
}

void Tile(Kit& kit, const Rect& r, ButtonStyle style, char32_t icon, const std::string& label,
          State state) {
    const float op = state == State::Disabled ? kDim : 1.0f;
    Pill(kit, r, false, state);
    const uint32_t ink = style == ButtonStyle::Danger ? Colour::kDanger : Colour::kBrown;
    kit.Icon(r.Cx(), r.Cy() - 14.0f, 30.0f, icon, true, ink, op);
    kit.TextIn(Face::Medium, r.Cx(), r.Cy() + 24.0f, 15.0f, ink,
               kit.Fit(Type::Label, label, r.W() - 16.0f), 1, op);
}

// ---- Choices ---------------------------------------------------------------------------------

constexpr float kPillPad = 28.0f; ///< round a choice's words, its frame and the gap with it

float SegmentedWidth(const Kit& kit, const std::vector<std::string>& options, float max_width) {
    float widest = 0.0f, sum = 0.0f;
    for (const auto& o : options) {
        const float w = kit.TextWidth(Type::Label, o) + kPillPad;
        widest = std::max(widest, w);
        sum += w;
    }
    // As wide as the column where there's room, more only for words that need it.
    const float equal = widest * static_cast<float>(options.size());
    const float want =
        sum <= kColumn ? kColumn : std::max(kColumn, equal <= max_width ? equal : sum);
    return std::min(want, max_width);
}

std::vector<float> SegmentEdges(const Kit& kit, const Rect& r,
                                const std::vector<std::string>& options) {
    const std::size_t n = options.size();
    std::vector<float> edges(n + 1, r.x0), w(n);
    float widest = 0.0f, sum = 0.0f;
    for (std::size_t i = 0; i < n; i++) {
        w[i] = kit.TextWidth(Type::Label, options[i]) + kPillPad;
        widest = std::max(widest, w[i]);
        sum += w[i];
    }
    const bool equal = widest * static_cast<float>(n) <= r.W() + 0.5f;
    // Else each what its words need, and the rest shared out.
    const float spare = n > 0 ? (r.W() - sum) / static_cast<float>(n) : 0.0f;
    for (std::size_t i = 0; i < n; i++) {
        edges[i + 1] = edges[i] + (equal        ? r.W() / static_cast<float>(n)
                                   : spare >= 0 ? w[i] + spare
                                                : r.W() * w[i] / sum);
    }
    edges[n] = r.x1;
    return edges;
}

void Choice(Kit& kit, const Rect& r, const std::string& text, bool chosen, State state) {
    Pill(kit, r, chosen, state);
    const float room = r.W() - kRim * 2.0f - 12.0f;
    float size = 15.0f;
    while (size > 13.5f && kit.TextWidthIn(Face::Medium, size, text) > room) {
        size -= 0.25f;
    }
    const std::string shown =
        kit.TextWidthIn(Face::Medium, size, text) > room ? kit.Fit(Type::Label, text, room) : text;
    kit.TextIn(Face::Medium, r.Cx(), r.Cy() + kit.CapHeightIn(Face::Medium, size) * 0.5f, size,
               PillInk(chosen), shown, 1, state == State::Disabled ? kDim : 1.0f);
}

void Segmented(Kit& kit, const Rect& r, const std::vector<std::string>& options, int selected,
               int hover, int pressed, bool disabled) {
    const std::vector<float> e = SegmentEdges(kit, r, options);
    for (int i = 0; i < static_cast<int>(options.size()); i++) {
        const std::size_t at = static_cast<std::size_t>(i);
        Choice(kit, {e[at], r.y0, e[at + 1], r.y1}, options[at], i == selected,
               disabled       ? State::Disabled
               : i == pressed ? State::Pressed
               : i == hover   ? State::Hover
                              : State::Rest);
    }
}

/// Off and On side by side, as the game's own Options has them. The whole row turns it over, so
/// pointing marks the row alone.
void Toggle(Kit& kit, const Rect& r, bool on, State state) {
    const float w = std::clamp(r.W(), 104.0f, kColumn);
    const float h = std::min(r.H(), 40.0f);
    const Rect at{r.x1 - w, r.Cy() - h * 0.5f, r.x1, r.Cy() + h * 0.5f};
    const State st = state == State::Disabled ? State::Disabled : State::Rest;
    Choice(kit, {at.x0, at.y0, at.Cx(), at.y1}, "Off", !on, st);
    Choice(kit, {at.Cx(), at.y0, at.x1, at.y1}, "On", on, st);
}

SliderEnds Ends(const Kit&, const Rect& r, bool with_value) {
    return {r.x0 + kRim, r.x1 - (with_value ? kValueW + 6.0f : kRim), kKnobW * 0.5f};
}

/// A thin line and the light block with two grip lines of the game's chapter list.
void Slider(Kit& kit, const Rect& r, float t, const std::string& value, State state, int stops,
            bool with_value) {
    const SliderEnds e = Ends(kit, r, with_value);
    const float cy = r.Cy(), op = state == State::Disabled ? kDim : 1.0f;
    const float cx = e.x0 + e.inset + std::clamp(t, 0.0f, 1.0f) * (e.x1 - e.x0 - e.inset * 2.0f);
    kit.Fill({e.x0, cy - 2.5f, e.x1, cy + 2.5f}, 2.5f, Colour::kTrack, op);
    kit.Fill({e.x0, cy - 3.5f, cx, cy + 3.5f}, 3.0f, Colour::kInk, op);
    for (int i = 0; i <= stops && stops > 1; i++) {
        const float x =
            e.x0 + e.inset +
            (e.x1 - e.x0 - e.inset * 2.0f) * static_cast<float>(i) / static_cast<float>(stops);
        kit.Fill({x - 1.0f, cy + 6.0f, x + 1.0f, cy + 11.0f}, 1.0f, Colour::kTrack, op);
    }
    if (!kit.KnobHidden()) {
        const Rect knob{cx - kKnobW * 0.5f, cy - kKnobH * 0.5f, cx + kKnobW * 0.5f,
                        cy + kKnobH * 0.5f};
        if (Pointed(state)) {
            FillSoft(kit, Grown(knob, 2.6f), 6.0f, 1.2f, Colour::kPoint);
        }
        kit.Fill(Grown(knob, 1.0f), 5.0f, Colour::kInk, op);
        kit.Fill(Grown(knob, -1.4f), 3.0f,
                 state == State::Pressed ? Colour::kChosen : Colour::kKnob,
                 state == State::Disabled ? 0.8f : 1.0f);
        for (const float dx : {-3.5f, 3.5f}) {
            kit.Fill({cx + dx - 1.1f, cy - 6.5f, cx + dx + 1.1f, cy + 6.5f}, 0.5f, Colour::kGrip,
                     op);
        }
    }
    if (with_value) {
        kit.TextIn(Face::Medium, r.x1 - 4.0f, cy + kit.CapHeightIn(Face::Medium, 17.0f) * 0.5f,
                   17.0f, Colour::kPurple, value, 2, op);
    }
}

// ---- Lists that open -------------------------------------------------------------------------

/// The Recommended badge after a name (name_chip.h has its size).
constexpr float kBadge = 20.0f, kBadgeGap = 8.0f;

void MenuButton(Kit& kit, const Rect& r, const std::string& value, bool open, State state,
                bool recommended) {
    Pill(kit, r, open, state);
    const float op = state == State::Disabled ? kDim : 1.0f;
    const uint32_t ink = PillInk(open);
    const float room = r.W() - 18.0f - 40.0f - (recommended ? kBadge + kBadgeGap : 0.0f);
    const float w = kit.TextMid(r.x0 + 18.0f, r.Cy(), Type::Label, ink,
                                kit.Fit(Type::Label, value, room), 0, op);
    if (recommended) {
        kit.Icon(r.x0 + 18.0f + w + kBadgeGap + kBadge * 0.5f, r.Cy(), kBadge, Sym::kVerified, true,
                 Tok::kPrimary, op);
    }
    kit.Icon(r.x1 - 24.0f, r.Cy(), 26.0f, Sym::kArrowDropDown, true, ink, op);
}

void Menu(Kit& kit, const Rect& box, const std::vector<std::string>& options, int selected,
          int hover, int recommended) {
    kit.Fill(Grown(box, 5.0f), 17.0f, Colour::kInk, 0.16f);
    Framed(kit, box, 13.0f, Colour::kInk, Colour::kDialog, 3.0f, 3.0f);
    for (std::size_t i = 0; i < options.size(); i++) {
        const Rect at = Kit::MenuItem(box, i);
        const Rect ir{at.x0 + 6.0f, at.y0, at.x1 - 6.0f, at.y1};
        const bool on = static_cast<int>(i) == selected, hot = static_cast<int>(i) == hover;
        if (on || hot) {
            Pill(kit, ir, on, hot ? State::Hover : State::Rest);
        }
        const bool badge = static_cast<int>(i) == recommended;
        const uint32_t ink = PillInk(on);
        const float w = kit.TextMid(
            ir.x0 + 20.0f, ir.Cy(), Type::Label, ink,
            kit.Fit(Type::Label, options[i], ir.W() - 40.0f - (badge ? kBadge + kBadgeGap : 0.0f)));
        if (badge) {
            kit.Icon(ir.x0 + 20.0f + w + kBadgeGap + kBadge * 0.5f, ir.Cy(), kBadge, Sym::kVerified,
                     true, Tok::kPrimary);
        }
    }
}

/// Bars cut by the list's ends fade into the paper.
void ListEnds(Kit& kit, const Rect& list, bool above, bool below) {
    if (above) {
        PaperFade(kit, {list.x0, list.y0, list.x1, list.y0 + 7.0f}, true);
    }
    if (below) {
        PaperFade(kit, {list.x0, list.y1 - 16.0f, list.x1, list.y1}, false);
    }
}

/// `text` in two lines, as even as they get.
std::vector<std::string> Halves(const Kit& kit, const std::string& text, float size) {
    std::size_t best = std::string::npos;
    float least = 0.0f;
    for (std::size_t at = text.find(' '); at != std::string::npos; at = text.find(' ', at + 1)) {
        const float w = std::max(kit.TextWidthIn(Face::Regular, size, text.substr(0, at)),
                                 kit.TextWidthIn(Face::Regular, size, text.substr(at + 1)));
        if (best == std::string::npos || w < least) {
            best = at;
            least = w;
        }
    }
    return best == std::string::npos ? std::vector{text}
                                     : std::vector{text.substr(0, best), text.substr(best + 1)};
}

/// The sentence in the band; elsewhere (the keyboard has none) in a black box where it belongs.
void Tooltip(Kit& kit, const Rect& box, const std::vector<std::string>& given) {
    const bool band = box.y0 >= kBandY - 10.0f && box.W() > 600.0f;
    const float cx = band ? kPanelW * 0.5f : box.Cx();
    // One line is drawn larger than it was measured, and the window has no words in the band's
    // corners (window/host.cpp SquareStrip).
    const bool wide = band && given.size() == 1 &&
                      kit.TextWidthIn(Face::Regular, 16.5f, given[0]) > kBandText;
    const std::vector<std::string> lines = wide ? Halves(kit, given[0], 15.0f) : given;
    const float size = lines.size() > 1 ? 15.0f : 16.5f, step = 20.0f;
    // A long one (a texture pack's) makes the band higher.
    const float top =
        std::min(kBandY, kPanelH - step * static_cast<float>(lines.size()) - 14.0f);
    const float middle = band ? (top + kPanelH) * 0.5f : box.Cy();
    if (!band) {
        kit.Fill(box, 8.0f, Colour::kInk);
    } else if (top < kBandY) {
        kit.FillCorners({0.0f, top, kPanelW, kBandY + 1.0f}, 14.0f, 14.0f, 0.0f, 0.0f,
                        Colour::kInk);
    }
    float cy = middle - step * 0.5f * static_cast<float>(lines.size() - 1);
    for (const std::string& line : lines) {
        kit.TextIn(Face::Regular, cx, cy + kit.CapHeightIn(Face::Regular, size) * 0.5f, size,
                   0xFFFFFF, line, 1);
        cy += step;
    }
}

} // namespace

void WayButton(Kit& kit, const Rect& r, char32_t icon, const std::string& label, bool chosen,
               State state) {
    const float op = state == State::Disabled ? kDim : 1.0f;
    if (Pointed(state)) {
        FillSoft(kit, Grown(r, 4.0f), 15.0f, 1.2f, Colour::kPoint);
    }
    Framed(kit, r, 12.0f, chosen ? Colour::kChosenRing : Colour::kTan,
           chosen ? Colour::kChosen : Colour::kCream, 4.0f, 4.0f, op);
    if (state == State::Pressed) {
        kit.Fill(r, 12.0f, Colour::kInk, 0.12f);
    }
    Pair(kit, r, icon, 24.0f, 10.0f, Face::Heading, 18.5f, PillInk(chosen), label, op);
}

void IconBar(Kit& kit, const Rect& r, char32_t icon, uint32_t icon_rgb, const std::string& label,
             State state) {
    Row(kit, r, 0.0f, state, true);
    const float op = state == State::Disabled ? kDim : 1.0f;
    const uint32_t ink = Pointed(state) ? Colour::kInk : Colour::kPurple;
    kit.Icon(r.x0 + 42.0f, r.Cy(), 25.0f, icon, true, icon_rgb ? icon_rgb : ink, op);
    kit.TextMid(r.x0 + 66.0f, r.Cy(), Type::Body, ink, label, 0, op);
}

FrameXr::Menu::Look Make() {
    FrameXr::Menu::Look look;

    Palette& p = look.palette;
    p.primary = 0x275CA3;
    p.on_primary = 0xFFFFFF;
    p.primary_container = Colour::kChosen;
    p.on_primary_container = Colour::kChosenRing;
    p.secondary = 0x753391;
    p.secondary_container = Colour::kSand; // chips, what is left of a progress bar
    p.on_secondary_container = 0x553B20;
    p.surface = 0xFFFEFA;
    p.surface_container_low = 0xF6F4F8;
    p.surface_container = 0xF1EFF5;
    p.surface_container_high = 0xE6E4EE;
    p.surface_container_highest = 0xD6D4E2;
    p.on_surface = Colour::kPurple;
    p.on_surface_variant = 0x474566;
    p.outline = 0x807D9A;
    p.outline_variant = 0xC5C2D6;
    p.inverse_surface = Colour::kInk;
    p.inverse_on_surface = 0xFFFFFF;
    p.inverse_primary = Colour::kChosen;
    p.error = Colour::kDanger;
    p.error_container = 0xFFD8D0;
    p.on_error_container = 0x7A0000;

    Sizes& s = look.sizes;
    s.panel_radius = kPaperRadius;
    s.rail_w = 182.0f;
    s.rail_item_h = s.rail_item_small_h = 60.0f; // eight over the band
    s.rail_top = 11.0f;
    s.pane_margin = 4.0f;
    s.pad = 54.0f;
    s.pad_y = 22.0f;
    s.row_out = 26.0f;
    s.heading_h = 60.0f;
    s.strip_h = 58.0f;
    s.row_h = 66.0f;
    s.front_row_h = 57.5f; // seven fit
    s.control_h = 40.0f;
    s.control_w = kColumn;
    s.one_column = true;
    s.label_gap = 14.0f;
    s.chip_h = 25.0f;
    s.one_mark = true;
    s.bar_gap = 20.0f;
    s.diagram_text = 1.43f; // 14.6 dp at the controllers (menu/controls.cpp has the lines)
    s.stat_row_h = 36.0f;
    s.switch_w = 120.0f;
    s.menu_item_h = 42.0f;
    s.menu_pad = 8.0f;

    Types& t = look.types;
    t.rail_label = {17.0f, Face::Heading};
    t.label = {15.0f, Face::Medium};
    t.body = {18.0f, Face::Medium};
    t.value = {17.0f, Face::Regular};
    t.title = {22.0f, Face::Heading};
    t.headline = {26.0f, Face::Heading};
    t.tooltip = {16.0f, Face::Regular};
    t.typed = {24.0f, Face::Medium};

    look.toasts = {.ground = Colour::kInk,
                   .text = 0xFFFFFF,
                   .icon = 0xFFFFFF,
                   .mark = Colour::kChosen,
                   .track = 0x5A4A42};
    look.faces = {Fonts::kText500, Fonts::kText600, Fonts::kHead};

    look.parts = {.panel = &Panel,
                  .pane = &Pane,
                  .heading = &Heading,
                  .row = &Row,
                  .card = &Card,
                  .rail_item = &RailItem,
                  .button = &Button,
                  .tile = &Tile,
                  .segmented_width = &SegmentedWidth,
                  .segment_edges = &SegmentEdges,
                  .segmented = &Segmented,
                  .toggle = &Toggle,
                  .slider_ends = &Ends,
                  .slider = &Slider,
                  .menu_button = &MenuButton,
                  .menu = &Menu,
                  .list_ends = &ListEnds,
                  .tooltip = &Tooltip};
    return look;
}

void Register() {
    SetLook(Make());
}

} // namespace UprisingVr::Look

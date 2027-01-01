// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include "common/param_package.h"
#include "common/settings.h"
#include "frame_xr/input/controller_choice.h"
#include "frame_xr/input/default_bindings.h"
#include "frame_xr/input/key_names.h"
#include "frame_xr/input/kiu_trigger_layout.h"
#include "frame_xr/input/mouse.h"
#include "frame_xr/menu/md3.h"
#include "frame_xr/menu/tab_menu.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/menu/controls.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/one_screen/aim/hands.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Menu {

using namespace FrameXr::Menu;
using Common::FrameWay::Way;
using FrameXr::Input::AnalogControl;
using FrameXr::Input::Control;
using FrameXr::Input::ControllerScheme;
using FrameXr::Input::GamepadMapping;
using FrameXr::Input::PadInput;
using FrameXr::Vis::CtrlPart;
using FrameXr::Vis::DiagramLine;
using FrameXr::Vis::HelpBindings;
using FrameXr::Vis::HelpRow;
namespace Input = FrameXr::Input;
namespace Key = FrameXr::Input::Key;
namespace Tok = FrameXr::Menu::Tok;
namespace NB = Settings::NativeButton;
namespace NA = Settings::NativeAnalog;

namespace {

ControlsCalls g_calls;

// ---- What the game does with a 3DS button ----
// L, X, Start and the D-pad: kiu_trigger_layout.h and one_screen/aim/hands.cpp. A, B, ZR and D-pad
// Up fire as L does, Y in the air only (measured in one air and one land battle, four presses
// each); nothing was found for R and ZL. In the air D-pad Left, Right and Down are all the special
// attack.

constexpr const char* kFire = "Fire";
constexpr const char* kFireInTheAir = "Fire (Air)";
constexpr const char* kSpecial = "Special Attack";
constexpr const char* kUsePower = "Use Power";
constexpr const char* kAbility = "Vehicle Ability";
constexpr const char* kLeave = "Leave Vehicle";
constexpr const char* kInTheAir = "In the Air";
constexpr const char* kOnLand = "On Land"; // the stick that aims turns the view there (aimer.cpp)

const char* ActionOf(int button) {
    switch (button) {
    case NB::L:
    case NB::Up:
    case NB::ZR:
        return kFire;
    case NB::X:
        return "Change View";
    case NB::Start:
    case NB::Select:
        return "Pause";
    case NB::Left:
        return "Previous Power";
    case NB::Right:
        return "Next Power";
    case NB::Down:
        return kUsePower;
    case NB::A:
        return "Confirm";
    case NB::B:
        return "Back";
    case NB::Y:
        return kFireInTheAir;
    default:
        return "";
    }
}

bool FiresToo(int button) {
    return button == NB::A || button == NB::B || button == NB::Up || button == NB::ZR;
}

bool IsPower(int button) {
    return button == NB::Left || button == NB::Right || button == NB::Down;
}

bool Has(const std::vector<int>& buttons, int button) {
    return std::find(buttons.begin(), buttons.end(), button) != buttons.end();
}

/// "Fire", "Back, Dodge"; empty: nothing.
std::string Say(const std::vector<int>& buttons) {
    std::vector<std::string> said;
    for (const int b : buttons) {
        const std::string a = ActionOf(b);
        if (a.empty() || std::find(said.begin(), said.end(), a) != said.end() ||
            (a == kFireInTheAir && buttons.size() > 1)) { // beside something else it says little
            continue;
        }
        said.push_back(a);
    }
    if (said.empty() && Has(buttons, NB::Y)) {
        return kFireInTheAir;
    }
    std::string out;
    for (const std::string& a : said) {
        out += (out.empty() ? "" : ", ") + a;
    }
    return out;
}

// ---- The VR controllers ----

/// A button on a controller and the 3DS buttons it presses.
struct Button {
    int hand = 0;
    CtrlPart part = CtrlPart::A;
    std::string name; ///< "Left Bumper", "D-Pad Up", "A"
    std::string key;  ///< among others of one label: "Up", "A"
    std::vector<int> presses;
    std::string also{};     ///< what the app does with it itself
    bool quiet = false; ///< in the air: Fire and Power's bumpers send nothing there
};

struct Pads {
    const MenuModel& m;
    HelpBindings bindings;
    const Input::ControllerSchemeTable& t;
    bool aims = false, fire_and_power = false;
    int aiming = 1; ///< the aiming hand, -1: the head

    explicit Pads(const MenuModel& model)
        : m{model}, bindings{g_calls.bindings ? g_calls.bindings() : HelpBindings{}},
          t{Input::SchemeTable(static_cast<ControllerScheme>(model.controls_scheme))} {
        if (!bindings.valid) {
            bindings = FrameXr::Vis::DefaultHelpBindings();
        }
        aims = m.gyro_aim != 0;
        fire_and_power = aims && m.trigger_layout == 1;
        aiming = m.motion_controls == 3 ? -1
                 : Input::KiuTriggers::AimingHand(static_cast<uint32_t>(m.motion_controls)) ==
                         Input::Hand::Left
                     ? 0
                     : 1;
    }

    bool Frame() const {
        return t.scheme == ControllerScheme::Frame;
    }
    bool Index() const {
        return t.scheme == ControllerScheme::Index;
    }
    bool FirstPerson() const {
        return m.core.way != Way::BigScreen;
    }

    std::vector<int> Bound(Control control) const {
        std::vector<int> out;
        for (int i = 0; i < NB::NumButtons; i++) {
            const Common::ParamPackage p(bindings.buttons[static_cast<std::size_t>(i)]);
            if (p.Get("engine", "") == "frame_xr" &&
                p.Get("button", -1) == static_cast<int>(control)) {
                out.push_back(i);
            }
        }
        return out;
    }
    std::vector<int> Bound(Control a, Control b) const {
        std::vector<int> out = Bound(a);
        for (const int i : Bound(b)) {
            if (!Has(out, i)) {
                out.push_back(i);
            }
        }
        return out;
    }

    /// What a stick is: "Move", "Turn" or "Aim", empty for nothing.
    std::string StickSays(AnalogControl stick) const {
        for (int i = 0; i < NA::NumAnalogs; i++) {
            const Common::ParamPackage p(bindings.analogs[static_cast<std::size_t>(i)]);
            if (p.Get("engine", "") == "frame_xr" &&
                p.Get("analog", -1) == static_cast<int>(stick)) {
                if (i == NA::CirclePad) {
                    return "Move";
                }
                if (i == NA::CStick) {
                    // On the big screen the beam aims and the stick turns; with no beam, or
                    // with Aim With on it, the stick aims (one_screen/aim).
                    return FirstPerson() || (m.gyro_aim == 2 && !StickAims(m)) ? "Turn" : "Aim";
                }
            }
        }
        return {};
    }

    std::vector<Button> Buttons() const {
        std::vector<Button> out;
        const auto add = [&out](int hand, CtrlPart part, std::string name, std::string key,
                                std::vector<int> presses) -> Button& {
            out.push_back({hand, part, std::move(name), std::move(key), std::move(presses)});
            return out.back();
        };
        // The triggers and what is over or under them: the Frame's bumpers, the others' grips. The
        // PC schemes' triggers are L and R, but not while Aiming is on (triggers_are_lr).
        const bool swapped = t.triggers_are_lr && !aims;
        for (int h = 0; h < 2; h++) {
            const std::string side = h == 0 ? "Left " : "Right ";
            Control trigger = h == 0 ? Control::TriggerL : Control::TriggerR;
            Control bumper = h == 0 ? Control::BumperL : Control::BumperR;
            if (swapped) {
                std::swap(trigger, bumper);
            }
            std::vector<int> trigger_does = Bound(trigger), bumper_does = Bound(bumper);
            if (fire_and_power) { // kiu_trigger_layout.h: the head's is the right hand
                const bool fires = h == (aiming == 0 ? 0 : 1);
                trigger_does = Bound(fires ? Control::BumperL : Control::DpadDown);
                bumper_does = Bound(h == 0 ? Control::DpadLeft : Control::DpadRight);
            } else if (aims) {
                trigger_does = Bound(Control::BumperL, trigger); // point and pull
            }
            Button& b = add(h, CtrlPart::Trigger, side + "Trigger", {}, trigger_does);
            if (!aims) {
                b.also = "Touch Bottom Screen";
            }
            if (Frame() || t.grips_are_lr) {
                Button& g = add(h, Frame() ? CtrlPart::Bumper : CtrlPart::Grip,
                                side + (Frame() ? "Bumper" : "Grip"), {}, bumper_does);
                g.quiet = fire_and_power; // Powers::AirNoBumpersWanted, Triggers() in keys.cpp
            }
        }
        // The D-pad, or what stands in for it.
        const std::string pad = Frame() ? "D-Pad " : Index() ? "Left Trackpad " : "Left Stick ";
        const CtrlPart pad_part = Frame()   ? CtrlPart::Dpad
                                  : Index() ? CtrlPart::Trackpad
                                            : CtrlPart::Stick;
        constexpr std::pair<const char*, Control> kDirections[]{{"Left", Control::DpadLeft},
                                                                {"Right", Control::DpadRight},
                                                                {"Down", Control::DpadDown},
                                                                {"Up", Control::DpadUp}};
        for (const auto& [name, control] : kDirections) {
            add(0, pad_part, pad + name, name, Bound(control));
        }
        if (Frame()) {
            add(0, CtrlPart::View, "View", {}, Bound(Control::View));
        }
        add(Index()                               ? 1
            : t.scheme == ControllerScheme::Frame ? 1
                                                  : 0,
            Index() ? CtrlPart::Trackpad : CtrlPart::Menu, Index() ? "Right Trackpad" : "Menu", {},
            Bound(Control::Menu));
        // The face buttons: which of the pad's each one is (input/mapper.cpp).
        const int faces = Frame() ? (m.face_buttons == 0 ? 1 : 0) : m.pc_face_buttons;
        const bool position = faces == 1, alternate = faces == 2;
        const std::tuple<const char*, CtrlPart, Control> kFaces[]{
            {"A", CtrlPart::A, position ? Control::B : Control::A},
            {"B", CtrlPart::B,
             position    ? Control::A
             : alternate ? Control::Y
                         : Control::B},
            {"X", CtrlPart::X, position ? Control::Y : Control::X},
            {"Y", CtrlPart::Y,
             position    ? Control::X
             : alternate ? Control::B
                         : Control::Y},
        };
        for (const auto& [name, part, control] : kFaces) {
            const bool left = !Frame() && (part == CtrlPart::X || part == CtrlPart::Y);
            std::string key = name;
            if (Index() && left) { // the left hand's A and B
                key = part == CtrlPart::X ? "A" : "B";
            }
            Button& b = add(left ? 0 : 1, part, Index() ? (left ? "Left " : "Right ") + key : key,
                            key, Bound(control));
            if (control == Control::B && m.kiu_dodge == 2) {
                b.also = "Dodge";
            }
        }
        return out;
    }
};

std::string SayAll(const Button& b) {
    std::string s = Say(b.presses);
    if (!b.also.empty()) {
        s += (s.empty() ? "" : ", ") + b.also;
    }
    return s;
}

bool SpecialInTheAir(const Button& b) {
    return !b.quiet && std::any_of(b.presses.begin(), b.presses.end(), IsPower);
}

DiagramLine Title(std::string key, std::string action) {
    return {std::move(key), std::move(action), true, false, false};
}
DiagramLine Under(std::string key, std::string action) {
    return {std::move(key), std::move(action), false, false, false};
}

/// "Grip: ..." of one hand; empty: nothing. Not for controllers whose grips are buttons.
std::string GripSays(const Pads& p, int hand) {
    if (!p.Frame()) {
        return {};
    }
    if (p.aims && p.aiming == hand) {
        return "Free the Aim";
    }
    if (!p.FirstPerson()) {
        return "Move a Screen";
    }
    return p.m.kiu_bottom_screen == 1 ? "Move Bottom Screen" : std::string{};
}

/// Larger than Azahar VR's, so its lines are further apart: 17.5 dp in this pane.
constexpr float kLabelLine = 34.0f;

// ---- The window ----

PadNow PadIs(const MenuModel& m) {
    PadNow pad;
    if (!g_calls.pad || !g_calls.pad(pad)) {
        pad.mapping = Input::DefaultGamepadMapping(pad.type, m.face_buttons == 0);
    }
    return pad;
}

/// Fire and Power is the gamepad's: nobody changed its triggers and bumpers (gamepads.h).
bool PadFireAndPower(const PadNow& pad, const MenuModel& m) {
    return m.trigger_layout == 1 &&
           Input::DefaultTriggers(pad.mapping,
                                  Input::DefaultGamepadMapping(pad.type, m.face_buttons == 0));
}

/// The 3DS buttons an input presses in a mapping.
std::vector<int> PressedBy(const GamepadMapping& mapping, int input, bool fire_and_power) {
    std::vector<int> out;
    if (fire_and_power && mapping.enabled) {
        switch (static_cast<PadInput>(input)) {
        case PadInput::RightTrigger:
            return {NB::L};
        case PadInput::LeftTrigger:
            return {NB::Down};
        case PadInput::LeftShoulder:
            return {NB::Left};
        case PadInput::RightShoulder:
            return {NB::Right};
        default:
            break;
        }
    }
    for (int b = 0; mapping.enabled && b < NB::NumButtons; b++) {
        if (mapping.buttons[static_cast<std::size_t>(b)] == input) {
            out.push_back(b);
        }
    }
    return out;
}

// ---- Drawing ----

constexpr float kText = 15.5f;    ///< the lists, 0.85 degrees
constexpr float kPadText = 15.0f; ///< at the gamepad
constexpr float kLine = 26.0f, kHeadingLine = 34.0f;
constexpr float kKeyLine = 32.0f, kKeyH = 25.0f, kKeyText = 14.5f;
constexpr float kPadPageH = 274.0f, kPadLine = 20.0f;

Rect Inside(const Rect& area) { // the rows' own edges
    return {area.x0 + Dim::kPad - 8.0f, area.y0, area.x1 - Dim::kPad + 8.0f, area.y1};
}

void Words(Kit& kit, float x, float cy, float size, bool strong, uint32_t rgb, const std::string& s,
           int align = 0) {
    kit.TextSized(x, cy + kit.CapHeightSized(size, strong) * 0.5f, size, strong, rgb, s, align);
}

float RowsHeight(const std::vector<HelpRow>& rows) {
    float h = 8.0f;
    for (std::size_t i = 0; i < rows.size(); i++) {
        h += rows[i].kind == HelpRow::Kind::Heading ? (i > 0 ? kHeadingLine : kLine) : kLine;
    }
    return h;
}

void DrawRows(Kit& kit, const std::vector<HelpRow>& rows, const Rect& area) {
    const Rect c = Inside(area);
    float key_w = 0.0f;
    for (const HelpRow& r : rows) {
        if (r.kind == HelpRow::Kind::Row) {
            key_w = std::max(key_w, kit.TextWidthSized(kText, false, r.control));
        }
    }
    float y = area.y0;
    for (std::size_t i = 0; i < rows.size(); i++) {
        const HelpRow& r = rows[i];
        if (r.kind == HelpRow::Kind::Heading) {
            y += i > 0 ? kHeadingLine : kLine;
            Words(kit, c.x0, y - kLine * 0.5f, kText, true, Tok::kPrimary, r.control);
            continue;
        }
        y += kLine;
        Words(kit, c.x0, y - kLine * 0.5f, kText, false, Tok::kOnSurfaceVariant, r.control);
        Words(kit, c.x0 + key_w + 26.0f, y - kLine * 0.5f, kText, true, Tok::kOnSurface, r.action);
    }
}

/// A key; returns where the next one starts.
float KeyCap(Kit& kit, float x, float cy, const std::string& name) {
    const float w = std::max(kKeyH + 3.0f, kit.TextWidthSized(kKeyText, true, name) + 17.0f);
    const Rect r{x, cy - kKeyH * 0.5f, x + w, cy + kKeyH * 0.5f};
    kit.Fill(r, 6.0f, Look::Colour::kTan);
    kit.Fill({r.x0 + 1.5f, r.y0 + 1.5f, r.x1 - 1.5f, r.y1 - 3.0f}, 4.5f, Look::Colour::kCream);
    Words(kit, r.Cx(), cy - 0.75f, kKeyText, true, Look::Colour::kBrown, name, 1);
    return r.x1 + 5.0f;
}

float KeysHeight() {
    return 26.0f + kKeyLine * static_cast<float>(KeyRows().size()) + 8.0f;
}

void DrawKeys(Kit& kit, const Rect& area) {
    const Rect c = Inside(area);
    const float keys_x = c.x0 + 192.0f, mouse_x = c.x1 - 176.0f;
    float y = area.y0 + 13.0f;
    Words(kit, keys_x, y, kText, true, Tok::kPrimary, "Keyboard");
    Words(kit, mouse_x, y, kText, true, Tok::kPrimary, "Mouse");
    y += 13.0f;
    for (const KeyRow& row : KeyRows()) {
        const float cy = y + kKeyLine * 0.5f;
        Words(kit, c.x0, cy, kText, false, Tok::kOnSurface, row.action);
        float x = keys_x;
        for (const std::string& k : row.keys) {
            x = KeyCap(kit, x, cy, k);
        }
        x = mouse_x;
        for (const std::string& k : row.mouse) {
            x = KeyCap(kit, x, cy, k);
        }
        y += kKeyLine;
    }
}

struct Spot {
    float x = 0.0f, y = 0.0f; ///< from the pad's middle and top
};
Spot SpotOf(PadInput input) {
    switch (input) {
    case PadInput::LeftTrigger:
        return {-76.0f, 10.0f};
    case PadInput::RightTrigger:
        return {76.0f, 10.0f};
    case PadInput::LeftShoulder:
        return {-76.0f, 33.0f};
    case PadInput::RightShoulder:
        return {76.0f, 33.0f};
    case PadInput::Back:
        return {-23.0f, 66.0f};
    case PadInput::Start:
        return {23.0f, 66.0f};
    case PadInput::LeftStick:
        return {-74.0f, 90.0f};
    case PadInput::RightStick:
        return {40.0f, 138.0f};
    case PadInput::DpadUp:
    case PadInput::DpadDown:
    case PadInput::DpadLeft:
    case PadInput::DpadRight:
        return {-40.0f, 138.0f};
    case PadInput::North:
    case PadInput::East:
    case PadInput::South:
    case PadInput::West:
        return {76.0f, 90.0f};
    default:
        return {};
    }
}
bool IsDpad(PadInput i) {
    return i >= PadInput::DpadUp && i <= PadInput::DpadRight;
}
bool IsFace(PadInput i) {
    return i >= PadInput::South && i <= PadInput::North;
}
bool OnPicture(const PadLabel& l) {
    return SpotOf(l.input).y > 0.0f &&
           (l.stick || (l.input != PadInput::LeftStick && l.input != PadInput::RightStick));
}

/// Our own drawing of a gamepad, `cx` its middle and `y` its top: 240 x 210.
void DrawPad(Kit& kit, float cx, float y) {
    const uint32_t line = Tok::kOnSurfaceVariant, body = 0xEFEDF4, part = 0xD9D6E2;
    const auto rect = [&](float x0, float y0, float x1, float y1) {
        return Rect{cx + x0, y + y0, cx + x1, y + y1};
    };
    const auto framed = [&](const Rect& r, float radius, uint32_t rgb) {
        kit.Fill(r, radius, line);
        kit.Fill({r.x0 + 2.0f, r.y0 + 2.0f, r.x1 - 2.0f, r.y1 - 2.0f},
                 std::max(radius - 2.0f, 0.0f), rgb);
    };
    for (const float side : {-1.0f, 1.0f}) {
        const float m = side * 76.0f;
        framed(rect(m - 24.0f, 0.0f, m + 24.0f, 40.0f), 11.0f, part);
        framed(rect(m - 32.0f, 24.0f, m + 32.0f, 56.0f), 9.0f, part);
    }
    // The body: three shapes with one edge round them all.
    const Rect shapes[]{rect(-118.0f, 44.0f, 118.0f, 160.0f), rect(-118.0f, 92.0f, -58.0f, 208.0f),
                        rect(58.0f, 92.0f, 118.0f, 208.0f)};
    constexpr float kRound[]{46.0f, 30.0f, 30.0f};
    for (int i = 0; i < 3; i++) {
        kit.Fill(shapes[i], kRound[i], line);
    }
    for (int i = 0; i < 3; i++) {
        const Rect& r = shapes[i];
        kit.Fill({r.x0 + 2.0f, r.y0 + 2.0f, r.x1 - 2.0f, r.y1 - 2.0f}, kRound[i] - 2.0f, body);
    }
    const auto round = [&](Spot s, float radius, uint32_t rgb) {
        kit.Dot(cx + s.x, y + s.y, radius, line);
        kit.Dot(cx + s.x, y + s.y, radius - 2.0f, rgb);
    };
    for (const PadInput stick : {PadInput::LeftStick, PadInput::RightStick}) {
        round(SpotOf(stick), 22.0f, part);
        round(SpotOf(stick), 14.0f, body);
    }
    const Spot d = SpotOf(PadInput::DpadUp);
    kit.Fill(rect(d.x - 21.0f, d.y - 8.0f, d.x + 21.0f, d.y + 8.0f), 4.0f, line);
    kit.Fill(rect(d.x - 8.0f, d.y - 21.0f, d.x + 8.0f, d.y + 21.0f), 4.0f, line);
    kit.Fill(rect(d.x - 19.0f, d.y - 6.0f, d.x + 19.0f, d.y + 6.0f), 2.5f, part);
    kit.Fill(rect(d.x - 6.0f, d.y - 19.0f, d.x + 6.0f, d.y + 19.0f), 2.5f, part);
    const Spot f = SpotOf(PadInput::South);
    for (const Spot by : {Spot{0, -17}, Spot{17, 0}, Spot{0, 17}, Spot{-17, 0}}) {
        round({f.x + by.x, f.y + by.y}, 9.0f, part);
    }
    for (const PadInput small : {PadInput::Back, PadInput::Start}) {
        const Spot s = SpotOf(small);
        framed(rect(s.x - 10.0f, s.y - 6.0f, s.x + 10.0f, s.y + 6.0f), 6.0f, part);
    }
}

bool UsesPowers(const std::vector<PadLabel>& labels) {
    return std::any_of(labels.begin(), labels.end(),
                       [](const PadLabel& l) { return l.action == kUsePower; });
}

float PadPageHeight(const MenuModel& m) {
    const std::vector<PadLabel> labels = PadLabels(m);
    // Fast Forward's line and these two, the page has the room of one.
    const int more = UsesPowers(labels) + !std::all_of(labels.begin(), labels.end(), &OnPicture);
    return kPadPageH + static_cast<float>(more) * kPadLine;
}

void DrawPadPage(Kit& kit, const MenuModel& m, const Rect& area) {
    // Right of the middle: the D-pad's lines are the long ones.
    const Rect c{area.x0 + 6.0f, area.y0, area.x1 - 6.0f, area.y1};
    const float cx = area.Cx() + 34.0f, top = area.y0 + 4.0f;
    constexpr float kBeside = 118.0f + 24.0f;
    DrawPad(kit, cx, top);
    constexpr float kPitch = 20.0f, kGap = 9.0f;
    struct Group {
        std::vector<const PadLabel*> lines;
        std::string where, there; ///< a line under them: what they do in the air or on land
        float Height() const {
            return kPitch * static_cast<float>(lines.size() + (where.empty() ? 0 : 1));
        }
    };
    const std::vector<PadLabel> labels = PadLabels(m);
    std::array<std::vector<Group>, 2> columns;
    std::string more;
    for (const PadLabel& l : labels) {
        if (!OnPicture(l)) {
            more += (more.empty() ? "" : "   ") + l.key + ": " + l.action;
            continue;
        }
        auto& column = columns[SpotOf(l.input).x < 0.0f ? 0 : 1];
        const bool grouped = IsDpad(l.input) || IsFace(l.input);
        if (grouped && !column.empty() &&
            (IsDpad(l.input) ? IsDpad(column.back().lines.front()->input)
                             : IsFace(column.back().lines.front()->input))) {
            column.back().lines.push_back(&l);
        } else {
            column.push_back({{&l}});
        }
        if (l.special) {
            column.back().where = std::string(kInTheAir) + ": ";
            column.back().there = kSpecial;
        } else if (l.stick && l.action == "Aim") {
            column.back().where = std::string(kOnLand) + ": ";
            column.back().there = "Turn";
        } else if (!l.held.empty()) {
            column.back().where = "Hold: ";
            column.back().there = l.held;
        }
    }
    // The line under all of it: below the longer column, from where the left one starts.
    float foot = area.y0 + kPadPageH - 16.0f, foot_x = cx;
    for (int side = 0; side < 2; side++) {
        const bool left = side == 0;
        const float text_x = left ? c.x0 : cx + kBeside;
        float y = top - 8.0f;
        for (const Group& g : columns[static_cast<std::size_t>(side)]) {
            const Spot s = SpotOf(g.lines.front()->input);
            y = std::max(y, top + s.y - kPitch * 0.5f);
            // The longest line ends at the leader.
            float w = 0.0f;
            const auto name = [&](const PadLabel& l) {
                return IsDpad(l.input)   ? l.key.substr(6) + ": " // without "D-Pad "
                       : IsFace(l.input) ? l.key + ": "
                                         : std::string{};
            };
            for (const PadLabel* l : g.lines) {
                w = std::max(w, kit.TextWidthSized(kPadText, true, name(*l)) +
                                    kit.TextWidthSized(kPadText, true, l->action));
            }
            if (!g.where.empty()) {
                w = std::max(w, kit.TextWidthSized(kPadText, false, g.where) +
                                    kit.TextWidthSized(kPadText, false, g.there));
            }
            const float x = left ? std::max(c.x0, cx - kBeside - w) : text_x;
            foot_x = std::min(foot_x, x);
            const float first = y + kPitch * 0.5f;
            const float edge = left ? x + w + 7.0f : x - 7.0f;
            const float dot_x = cx + s.x, dot_y = top + s.y;
            const bool ring = IsFace(g.lines.front()->input);
            kit.Line(edge, first, ring ? dot_x + 30.0f : dot_x, dot_y, 1.5f, Tok::kOutline);
            if (ring) {
                kit.Stroke({dot_x - 30.0f, dot_y - 30.0f, dot_x + 30.0f, dot_y + 30.0f}, 30.0f,
                           1.5f, Tok::kPrimary);
            } else {
                kit.Dot(dot_x, dot_y, 3.5f, Tok::kPrimary);
            }
            float cy = first;
            for (const PadLabel* l : g.lines) {
                const std::string key = name(*l);
                Words(kit, x, cy, kPadText, true, Tok::kOnSurfaceVariant, key);
                Words(kit, x + kit.TextWidthSized(kPadText, true, key), cy, kPadText, true,
                      Tok::kOnSurface, l->action);
                cy += kPitch;
            }
            if (!g.where.empty()) {
                Words(kit, x, cy, kPadText, false, Tok::kOnSurfaceVariant, g.where);
                Words(kit, x + kit.TextWidthSized(kPadText, false, g.where), cy, kPadText, false,
                      Tok::kOnSurface, g.there);
            }
            y += g.Height() + kGap;
        }
        foot = std::max(foot, y + kPitch * 0.5f);
    }
    if (UsesPowers(labels)) {
        Words(kit, foot_x, foot, kPadText, false, Tok::kOnSurface,
              "In a Vehicle: Previous or Next Power is its ability, Use Power leaves it.");
        foot += kPadLine;
    }
    Words(kit, foot_x, foot, kPadText, false, Tok::kOnSurface, PadForwardLine());
    foot += kPadLine;
    if (!more.empty()) { // buttons of the pad the picture hasn't got
        Words(kit, foot_x, foot, kPadText, false, Tok::kOnSurface, more);
    }
}

// ---- The hooks ----

bool InWindow(const MenuModel& m) {
    return m.core.way == Way::Window;
}
/// There is no drawing of these controllers here (menu_panel.cpp says so).
bool NoPicture(const MenuModel& m) {
    return m.controls_text_rows[0] > 0 || m.controls_picture_aspect > 0.0f;
}

/// In the window the first page is what is played with.
bool KeysFirst() {
    return g_calls.keys_first && g_calls.keys_first();
}
bool IsKeysPage(int page) {
    return (page == 0) == KeysFirst();
}

/// Edit Controls starts on what is played with, in the window.
std::string FirstToEdit(const MenuModel& m) {
    if (!InWindow(m)) {
        return {};
    }
    const std::string pad = KeysFirst() || !g_calls.pad_id ? std::string{} : g_calls.pad_id();
    return pad.empty() ? FrameXr::Input::kKeyboardDeviceId : pad;
}

std::array<std::string, 2> Pages(const MenuModel& m) {
    if (!InWindow(m)) {
        return {"Controllers", "Shortcuts"};
    }
    std::array<std::string, 2> names{"Gamepad", "Keyboard & Mouse"};
    if (KeysFirst()) {
        std::swap(names[0], names[1]);
    }
    return names;
}

float Height(const Kit& kit, const MenuModel& m, int page, float width) {
    (void)kit;
    if (InWindow(m)) {
        return IsKeysPage(page) ? KeysHeight() : PadPageHeight(m);
    }
    if (page == 0) {
        // Azahar VR's has room for the grips' label under the drawings.
        return NoPicture(m) ? RowsHeight(ShortcutRows(m, true)) : width * 0.5f;
    }
    return RowsHeight(ShortcutRows(m));
}

bool Draw(Kit& kit, const MenuModel& m, int page, const Rect& area) {
    if (InWindow(m)) {
        IsKeysPage(page) ? DrawKeys(kit, area) : DrawPadPage(kit, m, area);
        return true;
    }
    if (page == 0 && !NoPicture(m)) {
        return false;
    }
    DrawRows(kit, ShortcutRows(m, page == 0), area);
    return true;
}

} // namespace

void SetControlsCalls(const ControlsCalls& calls) {
    g_calls = calls;
}

FrameXr::Menu::AppControls ControlsPages() {
    return {.pages = &Pages,
            .height = &Height,
            .draw = &Draw,
            .diagram = &ControllersDiagram,
            .edit = &FirstToEdit,
            .headset = [] { return !g_calls.headset || g_calls.headset(); }};
}

FrameXr::Vis::HelpDiagram ControllersDiagram(const MenuModel& model) {
    const Pads p(model);
    FrameXr::Vis::HelpDiagram d;
    auto& page = d.pages[0];
    page.name = Pages(model)[0];
    const auto label = [&page](int hand, std::vector<CtrlPart> parts,
                               std::vector<DiagramLine> lines) {
        if (!lines.empty()) {
            page.labels.push_back({hand, std::move(parts), std::move(lines), kLabelLine});
        }
    };
    const std::vector<Button> buttons = p.Buttons();
    const bool stick_is_dpad = !p.Frame() && !p.Index(); // on the second page
    for (int hand = 0; hand < 2; hand++) {
        std::vector<DiagramLine> dpad, faces;
        std::vector<CtrlPart> face_parts;
        CtrlPart dpad_part = CtrlPart::Dpad;
        bool air = false;
        for (const Button& b : buttons) {
            const std::string says = SayAll(b);
            const bool menu = b.name == "Menu" || b.name == "Right Trackpad";
            if (b.hand != hand || (says.empty() && !menu)) {
                continue;
            }
            const bool face = b.part == CtrlPart::A || b.part == CtrlPart::B ||
                              b.part == CtrlPart::X || b.part == CtrlPart::Y;
            if (face) {
                faces.push_back(Title(b.key, says));
                face_parts.push_back(b.part);
            } else if (!b.key.empty()) {
                if (!stick_is_dpad) {
                    dpad.push_back(Title(b.key, says));
                    dpad_part = b.part;
                    air |= SpecialInTheAir(b);
                }
            } else {
                std::vector<DiagramLine> lines; // one for each thing it does
                for (std::size_t at = 0; at < says.size();) {
                    const std::size_t end = std::min(says.find(", ", at), says.size());
                    lines.push_back(Title({}, says.substr(at, end - at)));
                    at = end + 2;
                }
                if (SpecialInTheAir(b)) {
                    lines.push_back(Under(kInTheAir, kSpecial));
                }
                if (menu) {
                    lines.push_back(Under("Hold", "This Menu"));
                }
                label(hand, {b.part}, std::move(lines));
            }
        }
        if (air) {
            dpad.push_back(Under(kInTheAir, kSpecial));
        }
        label(hand, {dpad_part}, std::move(dpad));
        label(hand, face_parts, std::move(faces));
        const std::string stick =
            p.StickSays(hand == 0 ? AnalogControl::StickL : AnalogControl::StickR);
        if (!stick.empty()) {
            std::vector<DiagramLine> lines{Title({}, stick)};
            if (stick == "Move" && FlickDashes(model)) {
                lines.push_back(Under("Flick", "Dash"));
            } else if (stick == "Aim") {
                lines.push_back(Under(kOnLand, "Turn"));
            }
            label(hand, {CtrlPart::Stick}, std::move(lines));
        }
        if (const std::string grip = GripSays(p, hand); !grip.empty()) {
            label(hand, {CtrlPart::Grip}, {Title({}, grip)});
        }
    }
    return d;
}

std::vector<HelpRow> ShortcutRows(const MenuModel& model, bool with_buttons) {
    const Pads p(model);
    std::vector<HelpRow> rows;
    const auto row = [&rows](std::string control, std::string action) {
        rows.push_back({HelpRow::Kind::Row, std::move(control), std::move(action)});
    };
    const auto heading = [&rows](std::string text) {
        rows.push_back({HelpRow::Kind::Heading, std::move(text), {}});
    };
    const std::vector<Button> buttons = p.Buttons();
    const bool stick_is_dpad = !p.Frame() && !p.Index();
    const auto in_mode = [&](const Button& b) {
        return stick_is_dpad && b.part == CtrlPart::Stick;
    };
    if (with_buttons) {
        for (const AnalogControl stick : {AnalogControl::StickL, AnalogControl::StickR}) {
            if (const std::string says = p.StickSays(stick); !says.empty()) {
                row(stick == AnalogControl::StickL ? "Left Stick" : "Right Stick",
                    says == "Aim" ? "Aim, on Land Turn" : says);
            }
        }
        for (const Button& b : buttons) {
            if (const std::string says = SayAll(b); !says.empty() && !in_mode(b)) {
                row(b.name, says);
            }
        }
        return rows;
    }
    heading("In Battle");
    const bool left_moves = p.StickSays(AnalogControl::StickL) == "Move";
    if (FlickDashes(model) && (left_moves || p.StickSays(AnalogControl::StickR) == "Move")) {
        row(std::string("Flick ") + (left_moves ? "Left Stick" : "Right Stick"), "Dash");
    }
    if (model.kiu_dodge == 1) {
        row("L3 while Moving", "Dodge");
    }
    std::vector<std::string> fire{""}, air{""}; // a line each: some controllers have long names
    const auto join = [](std::vector<std::string>& lines, const std::string& name) {
        if (lines.back().size() + name.size() > 24) {
            lines.back() += ",";
            lines.emplace_back();
        }
        lines.back() += (lines.back().empty() ? "" : ", ") + name;
    };
    for (const Button& b : buttons) {
        if (in_mode(b)) {
            continue;
        }
        if (std::any_of(b.presses.begin(), b.presses.end(), FiresToo) &&
            !Has(b.presses, NB::L)) {
            join(fire, b.name);
        }
        if (SpecialInTheAir(b) && b.key.empty()) {
            join(air, b.name);
        }
    }
    for (std::size_t i = 0; i < fire.size() && !fire[0].empty(); i++) {
        row(fire[i], i == 0 ? kFire : "");
    }
    for (std::size_t i = 0; i < air.size() && !air[0].empty(); i++) {
        row(air[i] + (i + 1 == air.size() ? " in the Air" : ""), i == 0 ? kSpecial : "");
    }
    if (p.FirstPerson()) {
        row("R3", model.kiu_stick_click == 0 ? "Switch Camera" : "Swap Screens");
    } else {
        row("R3", "Swap Screens");
    }
    // With One Screen a battle has no second screen to hide or to lay out. In Angel's Aim L3 leaves
    // the view for both screens and back, and the layouts change nothing: a battle's bottom screen
    // is where its own page puts it, and the menus' two screens are fixed.
    const bool two_in_battle = p.FirstPerson() || model.kiu_battle_screens == 1;
    if (two_in_battle) {
        row("L3", "Show or Hide Bottom Screen");
    }
    std::vector<std::string> ability{""}, leave{""};
    for (const Button& b : buttons) {
        if (in_mode(b)) {
            continue;
        }
        if (Has(b.presses, NB::Left) || Has(b.presses, NB::Right)) {
            join(ability, b.name);
        } else if (Has(b.presses, NB::Down)) {
            join(leave, b.name);
        }
    }
    if (!ability[0].empty() || !leave[0].empty()) {
        heading("In a Vehicle");
        for (std::size_t i = 0; i < ability.size() && !ability[0].empty(); i++) {
            row(ability[i], i == 0 ? kAbility : "");
        }
        for (std::size_t i = 0; i < leave.size() && !leave[0].empty(); i++) {
            row(leave[i], i == 0 ? kLeave : "");
        }
    }
    if (stick_is_dpad) {
        heading("Left Stick as D-Pad");
        row("Hold L3 (1 s)", "On or Off");
        for (const Button& b : buttons) {
            if (const std::string says = Say(b.presses); in_mode(b) && !says.empty()) {
                row(b.name, says);
            }
        }
    }
    heading("Any Time");
    const std::string menu = p.Index() ? "Right Trackpad" : "Menu";
    std::string layout_row;
    row("Hold " + menu + " (1 s)", "This Menu");
    if (p.Frame()) {
        row("Hold View (1.5 s)", "Quit");
        layout_row = "Hold L3 (1 s)";
        row("Hold R3 (1 s)", "Reset Screens and View");
        row("View + Right Bumper", "Quick Save");
        row("View + Hold Left Bumper", "Quick Load");
        row("View + Right Trigger", "Fast Forward On or Off");
        if (!Standalone::g_on) {
            row("Both Bumpers + View + Menu", "Switch VR and Flat");
        }
    } else {
        layout_row = "L3 + R3"; // Index: or L3 held
        row("Hold R3 (1 s)", p.FirstPerson() ? "Settings" : "Pause");
        row(menu + " + Right Grip", "Quick Save");
        row(menu + " + Hold Left Grip", "Quick Load");
        row(menu + " + Right Trigger", "Fast Forward On or Off");
    }
    if (!p.FirstPerson()) {
        if (!two_in_battle) {
            heading("Outside a Battle");
            row("L3", "Show or Hide Bottom Screen");
        }
        row(layout_row, "Next Screen Layout");
    }
    if (p.Frame() && !p.FirstPerson()) {
        heading("Grip on a Screen");
        row("Move Your Hand", "Move the Screen");
        row("Stick Up or Down", "Nearer or Farther");
        row("Stick Left or Right", "Screen Size");
        row("D-Pad Left or Right", "Nudge");
        row("D-Pad Up or Down", "Curve");
    }
    return rows;
}

std::vector<PadLabel> PadLabels(const MenuModel& model) {
    const PadNow pad = PadIs(model);
    std::vector<PadLabel> out;
    if (!pad.mapping.enabled) {
        return out;
    }
    const auto stick = [&](int which, PadInput click) {
        for (int a = 0; a < NA::NumAnalogs; a++) {
            if (pad.mapping.analogs[static_cast<std::size_t>(a)] == which) {
                out.push_back(
                    {click, true, Input::PadStickName(which), a == NA::CirclePad ? "Move" : "Aim"});
                return;
            }
        }
    };
    const bool layout = PadFireAndPower(pad, model);
    // Top to bottom, the left side and the right one.
    constexpr PadInput kOrder[]{
        PadInput::LeftTrigger,   PadInput::RightTrigger, PadInput::LeftShoulder,
        PadInput::RightShoulder, PadInput::Back,         PadInput::Start,
        PadInput::LeftStick,     PadInput::DpadLeft,     PadInput::DpadRight,
        PadInput::DpadDown,      PadInput::DpadUp,       PadInput::South,
        PadInput::East,          PadInput::West,         PadInput::North,
        PadInput::RightStick,    PadInput::Guide,        PadInput::Misc1,
        PadInput::Paddle1,       PadInput::Paddle2,      PadInput::Paddle3,
        PadInput::Paddle4,       PadInput::Touchpad};
    for (const PadInput input : kOrder) {
        if (input == PadInput::LeftStick) {
            stick(0, input);
        } else if (input == PadInput::RightStick) {
            stick(1, input);
        }
        const std::vector<int> presses =
            PressedBy(pad.mapping, static_cast<int>(input), layout);
        std::string says = Say(presses);
        if ((model.kiu_dodge == 1 && input == PadInput::LeftStick) ||
            (model.kiu_dodge == 2 && Has(presses, NB::B))) {
            says += says.empty() ? "Dodge" : ", Dodge";
        }
        // The window has these itself (window/host.cpp, frame_xr's Flat), whatever is mapped.
        const bool menu = input == PadInput::Start;
        if (input == PadInput::RightStick && g_calls.swaps && g_calls.swaps()) {
            says += says.empty() ? "Swap Screens" : ", Swap Screens"; // draft
        }
        if (!says.empty() || menu) {
            const bool bumper =
                input == PadInput::LeftShoulder || input == PadInput::RightShoulder;
            std::string key = Input::PadInputName(pad.type, static_cast<int>(input));
            if (input == PadInput::LeftStick || input == PadInput::RightStick) {
                key = input == PadInput::LeftStick ? "L3" : "R3";
            }
            out.push_back({input, false, key,
                           says,
                           !(layout && bumper) &&
                               std::any_of(presses.begin(), presses.end(), IsPower),
                           menu ? "This Menu" : ""});
        }
    }
    return out;
}

std::string ButtonForB(bool window) {
    std::string name;
    if (window) {
        const PadNow pad = PadIs({});
        if (pad.mapping.enabled) {
            name = Input::PadInputName(pad.type, pad.mapping.buttons[NB::B]);
            if (std::string text = Prompts::ForPad(name).text; !text.empty()) {
                name = std::move(text); // "RB"
            }
        }
    } else {
        name = PromptSymbols(false, false)[static_cast<std::size_t>(Prompts::Input::B)].text;
    }
    return name.empty() ? "B" : name;
}

Prompts::Symbols PromptSymbols(bool window, bool with_keys) {
    using Prompts::Symbol;
    Prompts::Symbols out;
    const auto at = [&out](Prompts::Input i) -> Symbol& {
        return out[static_cast<std::size_t>(i)];
    };
    constexpr std::pair<Prompts::Input, int> kButtons[]{
        {Prompts::Input::A, NB::A}, {Prompts::Input::B, NB::B}, {Prompts::Input::X, NB::X},
        {Prompts::Input::Y, NB::Y}, {Prompts::Input::L, NB::L}, {Prompts::Input::R, NB::R}};
    const auto stick = [](bool left) {
        return Symbol{.shape = Symbol::Shape::Stick, .text = left ? "L" : "R"};
    };
    const Symbol kCross{.shape = Symbol::Shape::DPad};
    if (window && with_keys) {
        const GamepadMapping keys = g_calls.keys ? g_calls.keys() : Aim::DefaultKeys();
        const GamepadMapping mouse = g_calls.mouse ? g_calls.mouse() : Aim::DefaultMouse();
        const auto key = [&keys](int code) {
            return keys.enabled && Input::BindableKey(code) ? Prompts::ForKey(Input::KeyName(code))
                                                            : Symbol{};
        };
        for (const auto& [input, b] : kButtons) {
            at(input) = key(keys.buttons[static_cast<std::size_t>(b)]);
            if (at(input).shape == Symbol::Shape::None && mouse.enabled) {
                at(input) = Prompts::ForMouse(
                    Input::MouseInputName(mouse.buttons[static_cast<std::size_t>(b)]));
            }
        }
        const auto four = [&](const std::array<int, 4>& codes) {
            Symbol s{.shape = Symbol::Shape::Four};
            for (std::size_t i = 0; i < 4; i++) {
                s.four[i] = key(codes[i]).text;
                if (s.four[i].empty()) {
                    return Symbol{};
                }
            }
            return s.four == std::array<std::string, 4>{"Up", "Down", "Left", "Right"}
                       ? Symbol{.shape = Symbol::Shape::DPad}
                       : s;
        };
        const auto sticks = keys.StickKeys(NA::CirclePad);
        at(Prompts::Input::CirclePad) = four({sticks[0], sticks[1], sticks[2], sticks[3]});
        at(Prompts::Input::DPad) = four({keys.buttons[NB::Up], keys.buttons[NB::Down],
                                         keys.buttons[NB::Left], keys.buttons[NB::Right]});
        return out;
    }
    if (window) {
        PadNow pad;
        if (!g_calls.pad || !g_calls.pad(pad) || !pad.mapping.enabled) {
            return out;
        }
        for (const auto& [input, b] : kButtons) {
            at(input) = Prompts::ForPad(
                Input::PadInputName(pad.type, pad.mapping.buttons[static_cast<std::size_t>(b)]));
        }
        at(Prompts::Input::CirclePad) = stick(pad.mapping.analogs[NA::CirclePad] != 1);
        if (pad.mapping.buttons[NB::Up] == static_cast<int>(PadInput::DpadUp)) {
            at(Prompts::Input::DPad) = kCross;
        }
        return out;
    }
    const auto& v = Settings::values;
    MenuModel m; // as menu_panel.cpp fills it
    m.core.way = Way::BigScreen;
    m.controls_scheme = static_cast<uint8_t>(Input::g_active_scheme.load());
    m.face_buttons = static_cast<int>(std::min<u32>(v.vr_face_buttons.GetValue(), 1));
    m.pc_face_buttons = static_cast<int>(std::min<u32>(v.vr_pc_face_buttons.GetValue(), 2));
    m.motion_controls = static_cast<int>(std::min<u32>(v.vr_motion_controls.GetValue(), 3));
    m.gyro_aim = static_cast<int>(std::min<u32>(v.vr_gyro_aim.GetValue(), 2));
    m.trigger_layout = static_cast<int>(std::min<u32>(v.vr_kiu_trigger_layout.GetValue(), 1));
    const Pads pads(m);
    const std::vector<Button> buttons = pads.Buttons();
    for (const auto& [input, b] : kButtons) {
        // One that is this alone before one that is among others.
        const Button* found = nullptr;
        for (const Button& button : buttons) {
            if (Has(button.presses, b) &&
                (!found || button.presses.size() < found->presses.size())) {
                found = &button;
            }
        }
        if (found) {
            const bool face = found->part == CtrlPart::A || found->part == CtrlPart::B ||
                              found->part == CtrlPart::X || found->part == CtrlPart::Y;
            at(input) = Prompts::ForPad(face ? found->key : found->name);
        }
    }
    if (pads.Frame() || pads.Index()) {
        at(Prompts::Input::DPad) = kCross;
    }
    at(Prompts::Input::CirclePad) = stick(pads.StickSays(AnalogControl::StickR) != "Move");
    return out;
}

bool HasGamepad() {
    PadNow pad;
    return g_calls.pad && g_calls.pad(pad) && pad.mapping.enabled;
}

std::string PadForwardLine() { // draft
    PadNow pad;
    if (g_calls.pad) {
        g_calls.pad(pad);
    }
    const auto name = [&](PadInput input) {
        return std::string(Input::PadInputName(pad.type, static_cast<int>(input)));
    };
    return name(PadInput::Back) + " + " + name(PadInput::RightTrigger) + ": Fast Forward";
}

int DodgeKeyNow() {
    return Aim::DodgeKey(g_calls.keys ? g_calls.keys() : Aim::DefaultKeys());
}

std::vector<KeyRow> KeyRows() {
    const GamepadMapping keys = g_calls.keys ? g_calls.keys() : Aim::DefaultKeys();
    const GamepadMapping mouse = g_calls.mouse ? g_calls.mouse() : Aim::DefaultMouse();
    std::vector<KeyRow> out;
    const auto add = [&out](KeyRow row) {
        if (!row.keys.empty() || !row.mouse.empty()) {
            out.push_back(std::move(row));
        }
    };
    const auto held = [&](std::initializer_list<int> buttons, std::string action) {
        KeyRow row{std::move(action), {}, {}};
        const auto put = [](std::vector<std::string>& to, const char* name) {
            if (name[0] != '\0' && std::find(to.begin(), to.end(), name) == to.end()) {
                to.emplace_back(name);
            }
        };
        for (const int b : buttons) {
            if (keys.enabled) {
                put(row.keys, Input::KeyName(keys.buttons[static_cast<std::size_t>(b)]));
            }
            if (mouse.enabled) {
                put(row.mouse, Input::MouseInputName(mouse.buttons[static_cast<std::size_t>(b)]));
            }
        }
        // Up and down of one action: "Wheel".
        const auto up = std::find(row.mouse.begin(), row.mouse.end(), "Wheel Up");
        const auto down = std::find(row.mouse.begin(), row.mouse.end(), "Wheel Down");
        if (up != row.mouse.end() && down != row.mouse.end()) {
            *up = "Wheel";
            row.mouse.erase(down);
        }
        return row;
    };
    if (keys.enabled) {
        KeyRow move{"Move", {}, {}};
        const auto sticks = keys.StickKeys(NA::CirclePad);
        if (Input::KeyStickName(sticks) == "Arrow Keys") {
            move.keys = {"Arrow Keys"};
        } else {
            for (const std::size_t i : {0u, 2u, 1u, 3u}) { // W A S D
                if (Input::BindableKey(sticks[i])) {
                    move.keys.emplace_back(Input::KeyName(sticks[i]));
                }
            }
        }
        add(std::move(move));
        if (Input::BindableKey(keys.modifier)) {
            add({"Walk", {Input::KeyName(keys.modifier)}, {}});
        }
    }
    add({"Aim (Land: Turn)", {}, {"Move Mouse"}});
    add(held({NB::L}, kFire));
    add(held({NB::Down}, kUsePower));
    add(held({NB::Left}, ActionOf(NB::Left)));
    add(held({NB::Right}, ActionOf(NB::Right)));
    add(held({NB::Down, NB::Left, NB::Right}, "Special Attack (Air)"));
    if (const int dodge = Aim::DodgeKey(keys); dodge != 0) {
        add({"Dodge", {Input::KeyName(dodge)}, {}});
    }
    add(held({NB::Left, NB::Right}, kAbility));
    add(held({NB::Down}, kLeave));
    add(held({NB::X}, ActionOf(NB::X)));
    add(held({NB::Start, NB::Select}, ActionOf(NB::Start)));
    add(held({NB::A}, ActionOf(NB::A)));
    add(held({NB::B}, ActionOf(NB::B)));
    add(held({NB::A, NB::B, NB::Up, NB::ZR}, "Also Fire"));
    add(held({NB::Y}, kFireInTheAir));
    out.push_back({"This Menu", {"Esc"}, {}}); // the window has it, never the game (window/host)
    return out;
}

} // namespace UprisingVr::Menu

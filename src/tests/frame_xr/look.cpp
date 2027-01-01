// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The menu with a second look (frame_xr/menu/look.h): what it draws and where clicks land follow
// the look, and without one everything is as it was.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/menu/md3.h"
#include "frame_xr/menu/md3_fonts.h"
#include "frame_xr/menu/tab_menu.h"
#include "frame_xr/ui/ui_canvas.h"
#include "frame_xr/ui/ui_ttf.h"
#include "tests/frame_xr/test_look.h"

using namespace FrameXr::Menu;

namespace {

MenuModel Kiu() {
    MenuModel m;
    m.game_title = "Kid Icarus: Uprising";
    m.save_slots = {{1, "2026-11-08 21:14"}, {3, "2026-11-09 19:02"}};
    m.immersive_mode = 4;
    m.stats = {{{"App FPS", "30"}}};
    m.mods.angels_aim.shown = m.mods.angels_aim.mapped = true;
    m.gyro_aim = 2;
    m.recoil = m.weapon_in_hand = m.muzzle_flash = m.projectiles = true;
    m.bottom_screen_reticle = 3;
    return m;
}

struct Drawn {
    Kit kit{1.0f};
    frame_xr::ui::Canvas canvas;
    TabMenu menu;
    void Draw(const MenuModel& m, const MenuView& v) {
        canvas.Init(static_cast<int>(kPanelW * kit.Px()), static_cast<int>(kPanelH * kit.Px()));
        kit.Begin(canvas);
        menu.Draw(kit, m, v);
    }
    /// 0xRRGGBB of a pixel (opaque ones only: premultiplied RGBA8).
    uint32_t At(int x, int y) const {
        const uint32_t p = canvas.px[static_cast<std::size_t>(y * canvas.w + x)];
        return (p & 255) << 16 | (p >> 8 & 255) << 8 | (p >> 16 & 255);
    }
};

} // namespace

TEST_CASE("Look: Tok is the registered palette", "[frame_xr][tabmenu][look]") {
    const Palette material;
    CHECK(Tok::kPrimary == material.primary);
    CHECK(Tok::kOnErrorContainer == material.on_error_container);
    {
        const TestLook::Use use(TestLook::Make());
        CHECK(Tok::kPrimary == TestLook::Colours().primary);
        CHECK(Tok::kOnErrorContainer == TestLook::Colours().on_error_container);
    }
    CHECK(Tok::kPrimary == material.primary);
}

TEST_CASE("Look: no page keeps one of Material's colours", "[frame_xr][tabmenu][look]") {
    const TestLook::Use use(TestLook::Make());
    const Palette p;
    const std::set<uint32_t> material{
        p.primary, p.on_primary, p.primary_container, p.secondary_container, p.surface,
        p.surface_container_low, p.surface_container, p.surface_container_high,
        p.surface_container_highest, p.on_surface, p.on_surface_variant, p.outline,
        p.outline_variant, p.inverse_on_surface, p.inverse_primary, p.error, p.error_container};
    Drawn d;
    for (int tab = 0; tab < static_cast<int>(Tab::Count); tab++) {
        MenuView v;
        v.tab = static_cast<Tab>(tab);
        for (const bool editing : {false, true}) {
            v.remap.editing = editing && v.tab == Tab::Controls;
            d.Draw(Kiu(), v);
            CHECK(d.At(50, 6) == Tok::kSurfaceContainer); // the panel, over the rail
            CHECK(d.At(static_cast<int>(kPanelW) - 10, static_cast<int>(kPanelH) / 2) ==
                  Tok::kSurface);                         // the pane
            // Large grounds only: a letter's edge can mix into any colour.
            std::size_t found = 0;
            for (int y = 0; y < static_cast<int>(kPanelH); y++) {
                for (int x = 0; x < static_cast<int>(kPanelW); x++) {
                    found += material.count(d.At(x, y));
                }
            }
            INFO("tab " << tab << (editing ? " editing" : ""));
            CHECK(found < 20);
        }
    }
}

namespace {
std::map<std::string, int> asked; ///< how often the look's parts were

/// Every part, counted and then drawn by Material.
Parts CountedParts() {
    return {
        .panel = [](Kit& k, const Rect& r) { asked["panel"]++; k.Fill(r, 32.0f, Tok::kSurfaceContainer); },
        .pane = [](Kit& k, const Rect& r) { asked["pane"]++; k.Fill(r, 24.0f, Tok::kSurface); },
        .row = [](Kit& k, const Rect& r, float radius, State st, bool whole) {
            asked["row"]++; if (whole) { k.StateLayer(r, radius, Tok::kOnSurface, st); } },
        .rail_item = [](Kit& k, const Rect& r, char32_t icon, const std::string& label, bool active, State st) {
            asked["rail_item"]++; k.M3RailItem(r, icon, label, active, st); },
        .button = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon, const std::string& label, State st, Type t) {
            asked["button"]++; k.M3Button(r, b, icon, label, st, t); },
        .tile = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon, const std::string& label, State st) {
            asked["tile"]++; k.M3Tile(r, b, icon, label, st); },
        .segmented_width = [](const Kit& k, const std::vector<std::string>& o, float w) {
            asked["segmented_width"]++; return k.M3SegmentedWidth(o, w); },
        .segment_edges = [](const Kit& k, const Rect& r, const std::vector<std::string>& o) {
            asked["segment_edges"]++; return k.M3SegmentEdges(r, o); },
        .segmented = [](Kit& k, const Rect& r, const std::vector<std::string>& o, int sel, int hover, int pressed, bool off) {
            asked["segmented"]++; k.M3Segmented(r, o, sel, hover, pressed, off); },
        .toggle = [](Kit& k, const Rect& r, bool on, State st) { asked["toggle"]++; k.M3Switch(r, on, st); },
        .slider = [](Kit& k, const Rect& r, float t, const std::string& v, State st, int stops, bool with_value) {
            asked["slider"]++; k.M3Slider(r, t, v, st, stops, with_value); },
        .menu_button = [](Kit& k, const Rect& r, const std::string& v, bool open, State st, bool badge) {
            asked["menu_button"]++; k.M3MenuButton(r, v, open, st, badge); },
        .menu = [](Kit& k, const Rect& r, const std::vector<std::string>& o, int sel, int hover, int badge) {
            asked["menu"]++; k.M3Menu(r, o, sel, hover, badge); },
        .tooltip = [](Kit& k, const Rect& r, const std::vector<std::string>& lines) {
            asked["tooltip"]++; k.Fill(r, 6.0f, Tok::kInverseSurface);
            k.TextMid(r.Cx(), r.Cy(), Type::Tooltip, Tok::kInverseOnSurface, lines[0], 1); },
    };
}
} // namespace

TEST_CASE("Look: every part is the look's, and Material's own draw the same", "[frame_xr][tabmenu][look]") {
    std::vector<MenuView> views(5);
    views[1].tab = Tab::Position;
    views[1].tooltip = Id::PrimaryScreenSize;
    views[2].tab = Tab::Settings;
    views[2].section = SettingsSection::Graphics;
    views[2].open_menu = Id::InternalResolution;
    views[3].tab = Tab::Controls;
    views[3].controls_section = ControlsSection::Pointing;
    views[4].tab = Tab::Stats;
    asked.clear();
    Look look;
    look.parts = CountedParts();
    for (const MenuView& v : views) {
        Drawn plain, own;
        plain.Draw(Kiu(), v);
        const TestLook::Use use(look);
        own.Draw(Kiu(), v);
        INFO("tab " << static_cast<int>(v.tab));
        CHECK(plain.canvas.px == own.canvas.px);
    }
    for (const char* part : {"panel", "pane", "row", "rail_item", "button", "tile", "segmented_width", "segment_edges",
                             "segmented", "toggle", "slider", "menu_button", "menu", "tooltip"}) {
        INFO(part);
        CHECK(asked[part] > 0);
    }
}

TEST_CASE("Look: a face's missing letters come from the fallback", "[frame_xr][tabmenu][look]") {
    // Material Symbols has no letters: as the look's face, all of them are Google Sans Flex's.
    frame_xr::ui::TtfFont sans, symbols;
    REQUIRE(sans.LoadBase64(Fonts::kSans400));
    REQUIRE(symbols.LoadBase64(Fonts::kSymbols));
    REQUIRE(!symbols.HasGlyph(U'k'));
    const std::string text = "Pokémon – Kid Icarus";
    symbols.SetFallback(&sans);
    CHECK(symbols.Width(20.0f, text) == sans.Width(20.0f, text));
    frame_xr::ui::Canvas a, b;
    a.Init(300, 40);
    b.Init(300, 40);
    const frame_xr::ui::Color ink = Rgb(0xFFFFFF);
    sans.Draw(a, 4.0f, 28.0f, 20.0f, ink, text);
    symbols.Draw(b, 4.0f, 28.0f, 20.0f, ink, text);
    CHECK(a.px == b.px);
    // An icon keeps its own face beside them.
    const std::string icon = frame_xr::ui::Utf8Of(Icon::kPlayArrow);
    CHECK(symbols.Width(20.0f, icon + "k") ==
          symbols.Width(20.0f, icon) + sans.Width(20.0f, "k"));
}

// ---- Clicks land where the controls are drawn, in Material and in the test look ----
//
// Each part's own drawing says where a control is (Recorded, over either look; a slider's handle is
// found in the pixels). Then both ends of it are clicked.

namespace {

enum class Part { Rail, Button, Tile, Choice, Switch, Slider, MenuButton, MenuItem };

struct Shown {
    Part part;
    Rect r;
    int choice; ///< Choice, MenuItem: which
    bool off;
    Rect clip;
};
std::vector<Shown> drawn;
Look under; ///< the look Recorded draws with

void Note(const Kit& k, Part part, const Rect& r, int choice = -1, bool off = false) {
    drawn.push_back({part, r, choice, off, k.Clipped()});
}

/// `look`, noting where its parts are drawn.
Look Recorded(Look look) {
    under = look;
    Parts& p = look.parts;
    p.rail_item = [](Kit& k, const Rect& r, char32_t icon, const std::string& label, bool active, State st) {
        Note(k, Part::Rail, r);
        under.parts.rail_item ? under.parts.rail_item(k, r, icon, label, active, st)
                              : k.M3RailItem(r, icon, label, active, st);
    };
    p.button = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon, const std::string& label, State st, Type t) {
        Note(k, Part::Button, r, -1, st == State::Disabled);
        under.parts.button ? under.parts.button(k, r, b, icon, label, st, t) : k.M3Button(r, b, icon, label, st, t);
    };
    p.tile = [](Kit& k, const Rect& r, ButtonStyle b, char32_t icon, const std::string& label, State st) {
        Note(k, Part::Tile, r, -1, st == State::Disabled);
        under.parts.tile ? under.parts.tile(k, r, b, icon, label, st) : k.M3Tile(r, b, icon, label, st);
    };
    p.segmented = [](Kit& k, const Rect& r, const std::vector<std::string>& o, int sel, int hover, int pressed, bool off) {
        const float gap = under.parts.segmented ? 3.0f : 0.0f;
        const auto e = under.parts.segment_edges ? under.parts.segment_edges(k, r, o) : k.M3SegmentEdges(r, o);
        for (std::size_t i = 0; i < o.size(); i++) {
            Note(k, Part::Choice, {e[i] + gap, r.y0, e[i + 1] - gap, r.y1}, static_cast<int>(i), off);
        }
        under.parts.segmented ? under.parts.segmented(k, r, o, sel, hover, pressed, off)
                              : k.M3Segmented(r, o, sel, hover, pressed, off);
    };
    p.toggle = [](Kit& k, const Rect& r, bool on, State st) {
        const float w = under.parts.toggle ? 78.0f : 52.0f;
        Note(k, Part::Switch, {r.x1 - w, r.Cy() - 14.0f, r.x1, r.Cy() + 14.0f}, -1, st == State::Disabled);
        under.parts.toggle ? under.parts.toggle(k, r, on, st) : k.M3Switch(r, on, st);
    };
    p.slider = [](Kit& k, const Rect& r, float t, const std::string& v, State st, int stops, bool with_value) {
        Note(k, Part::Slider, r, -1, st == State::Disabled);
        under.parts.slider ? under.parts.slider(k, r, t, v, st, stops, with_value)
                           : k.M3Slider(r, t, v, st, stops, with_value);
    };
    p.menu_button = [](Kit& k, const Rect& r, const std::string& v, bool open, State st, bool badge) {
        Note(k, Part::MenuButton, r, -1, st == State::Disabled);
        under.parts.menu_button ? under.parts.menu_button(k, r, v, open, st, badge)
                                : k.M3MenuButton(r, v, open, st, badge);
    };
    p.menu = [](Kit& k, const Rect& box, const std::vector<std::string>& o, int sel, int hover, int badge) {
        // An item fills the menu's width, the menu's own space over and under them all.
        const float pad = under.parts.menu ? 14.0f : 8.0f;
        const float h = (box.H() - pad * 2.0f) / static_cast<float>(o.size());
        for (std::size_t i = 0; i < o.size(); i++) {
            const float y = box.y0 + pad + h * static_cast<float>(i);
            Note(k, Part::MenuItem, {box.x0, y, box.x1, y + h}, static_cast<int>(i));
        }
        under.parts.menu ? under.parts.menu(k, box, o, sel, hover, badge) : k.M3Menu(box, o, sel, hover, badge);
    };
    return look;
}

/// Every page with controls of Kid Icarus' menu: what Azahar VR's shows, with everything on.
std::vector<std::pair<MenuModel, MenuView>> Pages() {
    MenuModel full = Kiu();
    full.autosave = true;
    full.quick_load_available = true;
    full.show_controllers = true;
    full.two_touchpads = true;
    full.touchpad_side = 2;
    MenuModel plain = full; // out of Angel's Aim, where the Position tab has more to do
    plain.immersive_mode = 0;
    plain.gyro_aim = 1;
    std::vector<std::pair<MenuModel, MenuView>> pages;
    for (const MenuModel& m : {full, plain}) {
        MenuView v;
        for (const Tab tab : {Tab::Main, Tab::Position, Tab::Stats}) {
            v.tab = tab;
            pages.emplace_back(m, v);
        }
        v.tab = Tab::Main;
        v.page = Page::LoadSlots;
        pages.emplace_back(m, v);
        v.page = Page::Tabs;
        v.tab = Tab::Settings;
        for (int i = 0; i < static_cast<int>(SettingsSection::Count); i++) {
            v.section = static_cast<SettingsSection>(i);
            pages.emplace_back(m, v);
            for (const Id menu : {Id::InternalResolution, Id::ImmersiveMode, Id::Shader}) {
                v.open_menu = menu;
                pages.emplace_back(m, v);
            }
            v.open_menu = Id::None;
        }
        v.tab = Tab::Controls;
        for (int i = 0; i < static_cast<int>(ControlsSection::Count); i++) {
            v.controls_section = static_cast<ControlsSection>(i);
            pages.emplace_back(m, v);
        }
        v.tab = Tab::Mods;
        v.mods_segment = ModsSegment::AngelsAim;
        for (int g = -1; g < static_cast<int>(AimGroup::Count); g++) {
            for (const bool more : {false, true}) {
                v.aim_group = g;
                v.aim_more = more;
                pages.emplace_back(m, v);
            }
        }
    }
    // Mods: each segment with a few of everything.
    MenuModel mods = full;
    for (int i = 0; i < 12; i++) {
        CheatItem cheat;
        cheat.name = "Cheat " + std::to_string(i);
        mods.mods.cheats.cheats.push_back(cheat);
    }
    mods.mods.mods.loaded = {
        {"a", "No Bloom", "simplysanatori", "https://github.com/simplysanatori/3ds-game-fixes", "", true, true, true},
        {"b", "Another", "", "", "", false, true, false}};
    mods.mods.textures.custom_textures = true;
    for (int i = 0; i < 3; i++) {
        mods.mods.textures.packs.push_back({"p" + std::to_string(i), "Pack " + std::to_string(i), "", i == 1});
        mods.mods.textures.packs.back().customize = mods.mods.textures.packs.back().can_delete = true;
    }
    for (const ModsSegment s : {ModsSegment::Cheats, ModsSegment::Mods, ModsSegment::Textures}) {
        MenuView v;
        v.tab = Tab::Mods;
        v.mods_segment = s;
        pages.emplace_back(mods, v);
    }
    // Edit Controls on each kind of device.
    MenuModel edit = full;
    edit.devices.list.resize(4);
    edit.devices.list[0].name = "Frame Controllers";
    edit.devices.list[1].name = "DualShock 4";
    edit.devices.list[1].kind = DeviceKind::Gamepad;
    edit.devices.list[1].has_touchpad = true;
    edit.devices.list[2].name = "Mouse";
    edit.devices.list[2].kind = DeviceKind::Mouse;
    edit.devices.list[2].sticks = {-1, -1};
    edit.devices.list[3].name = "Keyboard";
    edit.devices.list[3].kind = DeviceKind::Keyboard;
    for (int i = 0; i < 4; i++) {
        edit.devices.selected = i;
        MenuView v;
        v.tab = Tab::Controls;
        v.remap.editing = true;
        pages.emplace_back(edit, v);
    }
    return pages;
}

/// The middle of the slider's handle, found in the pixels: over the track only the handle has the
/// primary colour. -1: none.
float HandleAt(const Drawn& d, const Rect& r) {
    const float s = d.kit.Px();
    const int y = static_cast<int>((r.Cy() - 17.0f) * s);
    float sum = 0.0f;
    int n = 0;
    for (int x = static_cast<int>(r.x0 * s) - 4; x < static_cast<int>(r.x1 * s); x++) {
        if (d.At(x, y) == Tok::kPrimary) {
            sum += static_cast<float>(x) + 0.5f;
            n++;
        }
    }
    return n ? sum / static_cast<float>(n) / s : -1.0f;
}

/// Edit Controls' switches are chips in a narrow pane, no part draws those: found by pointing.
bool Reaches(const TabMenu& menu, Id id) {
    for (float y = 2.0f; y < kPanelH; y += 8.0f) {
        for (float x = 2.0f; x < kPanelW; x += 8.0f) {
            if (menu.HitTest(x, y).id == id) {
                return true;
            }
        }
    }
    return false;
}

using Reached = std::set<std::tuple<Part, Id, int>>;

/// Clicks both ends of every control on every page, at every scroll; what was reached.
Reached ClickAll(const Look& look) {
    const TestLook::Use use(Recorded(look));
    Reached reached;
    Drawn d, at;
    at.kit = Kit{2.0f}; // a held handle is 2 dp wide
    const auto pages = Pages();
    for (std::size_t n = 0; n < pages.size(); n++) {
        const MenuModel& m = pages[n].first;
        MenuView v = pages[n].second;
        std::set<Id> dragged;
        float& scroll = v.scroll[static_cast<std::size_t>(v.tab)];
        for (scroll = 0.0f;; scroll += 48.0f) {
            drawn.clear();
            d.Draw(m, v);
            const float max_scroll = d.menu.MaxScroll();
            const std::vector<Shown> now = drawn;
            if (v.remap.editing) {
                for (const Id id : {Id::UseDevice, Id::ShareButtons}) {
                    if (Reaches(d.menu, id)) {
                        reached.emplace(Part::Switch, id, -1);
                    }
                }
            }
            INFO("page " << n << " tab " << static_cast<int>(v.tab) << " scroll " << scroll);
            const bool menu = std::any_of(now.begin(), now.end(),
                                          [](const Shown& c) { return c.part == Part::MenuItem; });
            for (const Shown& c : now) {
                // (a slider's handle is taller than its track)
                const float over = c.part == Part::Slider ? 20.0f : 0.0f;
                // (an open menu whose row is scrolled out can leave the panel; the panel doesn't
                // scroll with a menu open)
                if (c.off || (menu && c.part != Part::MenuItem) || c.r.y0 < 0.0f || c.r.y1 > kPanelH ||
                    !c.clip.Contains(c.r.x0 + 1.0f, c.r.Cy() - over) ||
                    !c.clip.Contains(c.r.x1 - 1.0f, c.r.Cy() + over)) {
                    continue;
                }
                const Target left = d.menu.HitTest(c.r.x0 + 1.0f, c.r.Cy());
                const Target right = d.menu.HitTest(c.r.x1 - 1.0f, c.r.Cy());
                INFO("part " << static_cast<int>(c.part) << " choice " << c.choice << " at " << c.r.x0 << ","
                             << c.r.y0 << " to " << c.r.x1 << "," << c.r.y1 << ": "
                             << static_cast<int>(left.id) << "/" << left.index << " and "
                             << static_cast<int>(right.id) << "/" << right.index);
                CHECK(left.id != Id::None);
                CHECK(left.index != kLabelIndex);
                CHECK(left == right);
                reached.emplace(c.part, left.id, left.index);
                if (c.part != Part::Slider || !dragged.insert(left.id).second) {
                    continue;
                }
                // The value where the handle is drawn at both ends, and a little inside them.
                MenuView held = v;
                held.dragging = left.id;
                held.drag_t = 0.0f;
                at.Draw(m, held);
                const float x0 = HandleAt(at, c.r);
                held.drag_t = 1.0f;
                at.Draw(m, held);
                const float x1 = HandleAt(at, c.r);
                INFO("handle from " << x0 << " to " << x1);
                REQUIRE(x0 >= c.r.x0);
                REQUIRE(x1 > x0 + 60.0f);
                const MenuLayout& l = d.menu.Layout();
                CHECK(l.SliderAt(left.id, x0) <= 0.01f);
                CHECK(l.SliderAt(left.id, x0 + 5.0f) > 0.0f);
                CHECK(l.SliderAt(left.id, x1) >= 0.99f);
                CHECK(l.SliderAt(left.id, x1 - 5.0f) < 1.0f);
                CHECK(d.menu.HitTest(x0, c.r.Cy()) == left);
                CHECK(d.menu.HitTest(x1, c.r.Cy()) == left);
            }
            if (scroll >= max_scroll) {
                break;
            }
        }
    }
    drawn.clear();
    return reached;
}

} // namespace

TEST_CASE("Look: both ends of every control are clicked where they are drawn", "[frame_xr][tabmenu][look]") {
    const Reached material = ClickAll({});
    const Reached second = ClickAll(TestLook::Make());
    // Nothing is out of reach with the other sizes.
    for (const auto& [part, id, index] : material) {
        INFO("part " << static_cast<int>(part) << " id " << static_cast<int>(id) << " index " << index);
        CHECK(second.count({part, id, index}) == 1);
    }
    std::map<Part, int> count;
    for (const auto& [part, id, index] : material) {
        count[part]++;
    }
    CHECK(count[Part::Slider] >= 20);
    CHECK(count[Part::Switch] >= 20);
    CHECK(count[Part::Choice] >= 60);
    WARN("sliders " << count[Part::Slider] << ", switches " << count[Part::Switch] << ", choices "
                    << count[Part::Choice] << ", menu items " << count[Part::MenuItem] << ", all "
                    << material.size() << " and " << second.size());
}

TEST_CASE("Look: with a strip, tooltips show in it", "[frame_xr][tabmenu][look]") {
    const TestLook::Use use(TestLook::Make());
    const Sizes z = TestLook::Measures();
    // across the panel, under the rail too
    const Rect strip{z.pane_margin, kPanelH - z.pane_margin - z.strip_h, kPanelW - z.pane_margin,
                     kPanelH - z.pane_margin};
    Drawn d;
    MenuView v;
    v.tab = Tab::Settings;
    v.section = SettingsSection::Graphics;
    d.Draw(Kiu(), v);
    const auto before = d.canvas.px;
    v.tooltip = Id::InternalResolution;
    d.Draw(Kiu(), v);
    int in = 0, out = 0;
    for (int y = 0; y < d.canvas.h; y++) {
        for (int x = 0; x < d.canvas.w; x++) {
            if (d.canvas.px[static_cast<std::size_t>(y * d.canvas.w + x)] !=
                before[static_cast<std::size_t>(y * d.canvas.w + x)]) {
                (strip.Contains(static_cast<float>(x), static_cast<float>(y)) ? in : out)++;
            }
        }
    }
    CHECK(in > 1000);
    CHECK(out == 0);
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The menu as a pointer uses it: presses go through MenuPanel, on what it has drawn.

#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "common/frame_way.h"
#include "common/settings.h"
#include "frame_xr/frame_xr.h"
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/tab_menu.h"
#include "frame_xr/menu_panel.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/menu.h"

using namespace FrameXr;
using Menu::Id;
using Menu::Target;

namespace {

/// The panel, a pointer on it and what the panel asks for.
struct Pressed {
    explicit Pressed(int autosaves) {
        std::vector<Menu::AutosaveCard> cards;
        for (int i = 0; i < autosaves; i++) {
            const std::string at = std::to_string(i);
            cards.push_back({at + " Minutes Ago",
                             "2026-12-25 10:1" + at,
                             "10:1" + at,
                             false,
                             {},
                             "file-" + at});
        }
        SetInGameMenuAutosaves(cards, {});
        host.request = [this](const MenuRequest& r) { asked.push_back(r); };
        panel.SetInfo("Kid Icarus: Uprising", {{1, "2026-12-25 09:00", false}}, true);
        panel.Start(0.25f);
        panel.Open({});
        Go({});
    }
    ~Pressed() {
        panel.Stop();
        SetInGameMenuAutosaves({}, {});
    }

    /// One frame, and the drawing it asks for.
    void Go(const MenuPanel::Pointer& pointer) {
        now += 16'000'000;
        panel.Frame(now, pointer, {}, false, host);
        panel.Redraw();
        for (int i = 0; i < 2000 && !panel.Current(); i++) {
            panel.Take([](const uint32_t*) {});
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(panel.Current());
    }

    void Press(float x, float y) {
        MenuPanel::Pointer p{.here = true, .on_plane = true, .on_panel = true, .x = x, .y = y};
        Go(p); // there
        p.press = p.held = true;
        Go(p);
        p.press = p.held = false;
        Go(p);
    }

    std::optional<Menu::Rect> Find(Target t) const {
        for (const auto& hit : panel.Layout().hits) {
            if (hit.t == t) {
                return hit.r;
            }
        }
        return {};
    }
    void Press(Target t) {
        const auto r = Find(t);
        INFO(static_cast<int>(t.id) << " " << t.index);
        REQUIRE(r);
        Press(r->Cx(), r->Cy());
    }

    MenuPanel panel;
    MenuPanel::Host host;
    std::vector<MenuRequest> asked;
    int64_t now = 1'000'000'000;
};

} // namespace

TEST_CASE("Panel: each autosave in Load State's list loads its own file", "[menu][panel]") {
    const bool was = Settings::values.autosave_enabled.GetValue();
    Settings::values.autosave_enabled.SetValue(true);
    for (const bool ours : {true, false}) { // the app's look, and Azahar VR's
        if (ours) {
            UprisingVr::Look::Register();
            UprisingVr::Menu::Register();
        }
        for (int i = 0; i < 3; i++) {
            Pressed p(3);
            p.Press({Id::LoadState});
            p.Press({Id::AutosaveCard});
            CHECK(p.panel.View().open_menu == Id::AutosaveCard);
            CHECK(p.asked.empty());
            p.Press({Id::AutosaveEntry, i});
            REQUIRE(p.asked.size() == 1);
            CHECK(p.asked[0].command == MenuCommand::LoadAutosave);
            CHECK(p.asked[0].text == "file-" + std::to_string(i));
            CHECK(p.asked[0].value == i);
            CHECK(p.panel.View().open_menu == Id::None);
            CHECK(p.panel.View().page == Menu::Page::Tabs);
        }
        { // Beside the list, on a slot: the list closes, nothing else.
            Pressed p(3);
            p.Press({Id::LoadState});
            const auto slot = p.Find({Id::Slot, 1});
            p.Press({Id::AutosaveCard});
            REQUIRE(slot);
            const float x = slot->x0 + 6.0f, y = slot->Cy();
            CHECK(p.panel.Layout().HitTest(x, y) == Target{Id::Slot, 1});
            p.Press(x, y);
            CHECK(p.asked.empty());
            CHECK(p.panel.View().open_menu == Id::None);
            CHECK(p.panel.View().page == Menu::Page::LoadSlots);
        }
        { // One alone has no list.
            Pressed p(1);
            p.Press({Id::LoadState});
            p.Press({Id::AutosaveCard});
            REQUIRE(p.asked.size() == 1);
            CHECK(p.asked[0].text == "file-0");
        }
        if (ours) {
            Menu::SetLook({});
            Menu::SetAppMenu({});
            Menu::SetGraphicsRowsBehindPages(true);
        }
    }
    Settings::values.autosave_enabled.SetValue(was);
}

TEST_CASE("Panel: no tooltip while the window has a message there", "[menu][panel]") {
    UprisingVr::Look::Register();
    UprisingVr::Menu::Register();
    auto& way = Common::FrameWay::g_now.way;
    const auto was = way.load();
    way = Common::FrameWay::Way::Window;
    Pressed p(0);
    p.Press({Id::TabButton, static_cast<int>(Menu::Tab::Settings)});
    std::optional<Menu::Rect> row; // the first with a text
    Id id = Id::None;
    for (const auto& hit : p.panel.Layout().hits) {
        if (!row && !Menu::HasOptionTips(hit.t.id) && !Menu::ExplainFor(hit.t.id).empty()) {
            row = hit.r;
            id = hit.t.id;
        }
    }
    REQUIRE(row);
    const MenuPanel::Pointer rests{
        .here = true, .on_plane = true, .on_panel = true, .x = row->x0 + 8.0f, .y = row->Cy()};
    const auto rest = [&] {
        for (int i = 0; i < 60; i++) { // a second
            p.Go(rests);
        }
        return p.panel.View().tooltip;
    };
    CHECK(rest() == id);
    p.panel.no_tooltip = true;
    CHECK(rest() == Id::None);
    p.panel.no_tooltip = false; // and it is back
    p.Go(rests);
    CHECK(p.panel.View().tooltip == id);
    way = was;
    Menu::SetLook({});
    Menu::SetAppMenu({});
    Menu::SetGraphicsRowsBehindPages(true);
}

TEST_CASE("Secondary Screen Size goes down to a quarter", "[panel]") {
    const float normal = NormalBottomSize().height;
    for (const float scale : {0.25f, 0.4f, 1.0f, 3.0f}) { // the slider starts at 25 %
        CHECK(std::abs(NormalBottomSize(scale).height - scale * normal) < 1e-4f);
    }
}

TEST_CASE("Panel: Restart on Main asks for the question", "[menu][panel]") {
    UprisingVr::Look::Register();
    UprisingVr::Menu::Register();
    auto& way = Common::FrameWay::g_now.way;
    const auto was = way.load();
    way = Common::FrameWay::Way::Window;
    Pressed p(0);
    p.Press({Id::Restart});
    REQUIRE(p.asked.size() == 1);
    CHECK(p.asked[0].command == MenuCommand::Restart);
    CHECK(p.asked[0].value == 1);
    way = was;
    Menu::SetLook({});
    Menu::SetAppMenu({});
    Menu::SetGraphicsRowsBehindPages(true);
}

TEST_CASE("Panel: Reset Bottom Screen Position is there once it's moved, and sends the default",
          "[menu][panel]") {
    UprisingVr::Look::Register();
    UprisingVr::Menu::Register();
    auto& v = Settings::values;
    auto& way = Common::FrameWay::g_now.way;
    const auto way_was = way.load();
    const auto mode = v.vr_immersive_mode.GetValue();
    const auto bottom = v.vr_kiu_bottom_screen.GetValue();
    way = Common::FrameWay::Way::AngelsAim;
    v.vr_immersive_mode.SetValue(4);
    v.vr_kiu_bottom_screen.SetValue(1); // Persistent
    Menu::AngelsAimModel aim;
    aim.shown = aim.mapped = true;
    SetInGameMenuAngelsAim(aim);
    struct Place {
        float x, y;
        bool there;
    };
    for (const Place at : {Place{4.5f, -0.1f, false}, Place{4.5f, -0.2f, true},
                           Place{0.0f, 0.0f, true}, Place{-12.3f, 7.0f, true}}) {
        INFO(at.x << " " << at.y);
        v.vr_kiu_bottom_x.SetValue(at.x);
        v.vr_kiu_bottom_y.SetValue(at.y);
        Pressed p(0);
        p.Press({Id::TabButton, Menu::kSegmentPlateIndex + 4});
        p.Press({Id::AngelsAimGroup, static_cast<int>(Menu::AimGroup::BottomScreen)});
        REQUIRE(p.Find({Id::KiuBottomReset}).has_value() == at.there);
        if (!at.there) {
            continue;
        }
        p.asked.clear(); // the page asked for its lists
        p.Press({Id::KiuBottomReset});
        REQUIRE(p.asked.size() == 2);
        CHECK(p.asked[0].setting == MenuSetting::KiuBottomX);
        CHECK(p.asked[0].value == 45); // tenths of a degree
        CHECK(p.asked[1].setting == MenuSetting::KiuBottomY);
        CHECK(p.asked[1].value == -1);
        // The panel is there at once, and as the file will have it.
        CHECK(v.vr_kiu_bottom_x.GetValue() == 45 / 10.0f);
        CHECK(v.vr_kiu_bottom_y.GetValue() == -1 / 10.0f);
        p.Go({});
        CHECK_FALSE(p.Find({Id::KiuBottomReset}));
    }
    SetInGameMenuAngelsAim({});
    v.vr_kiu_bottom_x.SetValue(v.vr_kiu_bottom_x.GetDefault());
    v.vr_kiu_bottom_y.SetValue(v.vr_kiu_bottom_y.GetDefault());
    v.vr_kiu_bottom_screen.SetValue(bottom);
    v.vr_immersive_mode.SetValue(mode);
    way = way_was;
    Menu::SetLook({});
    Menu::SetAppMenu({});
    Menu::SetGraphicsRowsBehindPages(true);
}

TEST_CASE("Panel: HUD Places: Reset sends the defaults of what was moved, nothing else",
          "[menu][panel][places]") {
    UprisingVr::Look::Register();
    UprisingVr::Menu::Register();
    auto& v = Settings::values;
    auto& way = Common::FrameWay::g_now.way;
    const auto way_was = way.load();
    const auto mode = v.vr_immersive_mode.GetValue();
    way = Common::FrameWay::Way::AngelsAim;
    v.vr_immersive_mode.SetValue(4);
    Menu::AngelsAimModel aim;
    aim.shown = aim.mapped = true;
    SetInGameMenuAngelsAim(aim);

    v.vr_kiu_hud_linked.SetValue(false); // how, not where: it stays
    v.vr_kiu_bar_across.SetValue(-5);
    v.vr_kiu_score_height.SetValue(3);
    v.vr_kiu_subtitle_height.SetValue(-7);
    v.vr_kiu_power_menu_across.SetValue(12);
    v.vr_kiu_portraits_height.SetValue(16);
    const Id button = static_cast<Id>(static_cast<int>(Id::AppRow) + 124);
    {
        Pressed p(0);
        p.Press({Id::TabButton, Menu::kSegmentPlateIndex + 4});
        p.Press({Id::AngelsAimGroup, static_cast<int>(Menu::AimGroup::Hud)});
        p.panel.ScrollBy(5000.0f);
        p.Go({});
        p.Press({Id::AngelsAimGroup, Menu::kAimMoreIndex});
        p.panel.ScrollBy(5000.0f);
        p.Go({});
        p.asked.clear();
        p.Press({button});
        std::vector<std::pair<MenuSetting, int>> asked;
        for (const MenuRequest& r : p.asked) {
            CHECK(r.command == MenuCommand::SetSetting);
            CHECK(r.per_game); // the game's own file, as its rows
            asked.emplace_back(r.setting, r.value);
        }
        CHECK(asked ==
              std::vector<std::pair<MenuSetting, int>>{
                  {MenuSetting::KiuBarAcross, v.vr_kiu_bar_across.GetDefault()},
                  {MenuSetting::KiuScoreHeight, v.vr_kiu_score_height.GetDefault()},
                  {MenuSetting::KiuSubtitleHeight, v.vr_kiu_subtitle_height.GetDefault()},
                  {MenuSetting::KiuPowerMenuAcross, v.vr_kiu_power_menu_across.GetDefault()},
                  {MenuSetting::KiuPortraitsHeight, v.vr_kiu_portraits_height.GetDefault()}});
        CHECK(v.vr_kiu_bar_across.GetValue() == v.vr_kiu_bar_across.GetDefault()); // at once
        CHECK(v.vr_kiu_score_height.GetValue() == v.vr_kiu_score_height.GetDefault());
        CHECK_FALSE(v.vr_kiu_hud_linked.GetValue());
        p.asked.clear();
        p.Press({button}); // all there: nothing to write
        CHECK(p.asked.empty());
    }
    SetInGameMenuAngelsAim({});
    for (auto* setting : {&v.vr_kiu_bar_across, &v.vr_kiu_score_height, &v.vr_kiu_subtitle_height,
                          &v.vr_kiu_power_menu_across, &v.vr_kiu_portraits_height}) {
        setting->SetValue(setting->GetDefault());
    }
    v.vr_kiu_hud_linked.SetValue(v.vr_kiu_hud_linked.GetDefault());
    v.vr_immersive_mode.SetValue(mode);
    way = way_was;
    Menu::SetLook({});
    Menu::SetAppMenu({});
    Menu::SetGraphicsRowsBehindPages(true);
}

TEST_CASE("Panel: Multiplayer has its page in the headset, and each part does its own",
          "[menu][panel]") {
    using UprisingVr::Menu::RoomsPart;
    using Seen = UprisingVr::Menu::RoomsSeen;
    static std::vector<RoomsPart> done;
    static std::shared_ptr<const Seen> seen;
    done.clear();
    seen = std::make_shared<const Seen>(Seen{.name = "Pit1"});
    UprisingVr::Look::Register();
    UprisingVr::Menu::SetAppCalls({.rooms = [] { return seen; },
                                   .rooms_press = [](RoomsPart part) { done.push_back(part); }});
    UprisingVr::Menu::Register();
    auto& way = Common::FrameWay::g_now.way;
    const auto before = way.load();
    const Id row = Menu::CurrentAppMenu().row_page.row;
    const auto part = [row](RoomsPart p) { return Target{row, static_cast<int>(p)}; };
    for (const auto in : {Common::FrameWay::Way::AngelsAim, Common::FrameWay::Way::BigScreen}) {
        way = in;
        Pressed p(0);
        for (const auto& hit : p.panel.Layout().hits) {
            if (hit.t.id == Id::TabButton &&
                hit.t.index == static_cast<int>(Menu::Tab::Settings)) {
                p.Press(hit.t);
                break;
            }
        }
        const auto open = [&] {
            for (int i = 0; i < 30 && !p.Find({row}); i++) {
                p.panel.ScrollBy(60.0f);
                p.Go({});
            }
            p.Press({row});
            CHECK(p.panel.View().page == Menu::Page::App);
        };
        open();
        done.clear(); // the question from the last time is closed
        for (const auto what : {RoomsPart::Name, RoomsPart::Internet, RoomsPart::Create,
                                RoomsPart::Join}) {
            p.Press(part(what));
            REQUIRE(done.size() == 1);
            CHECK(done[0] == what);
            done.clear();
        }
        CHECK_FALSE(p.Find(part(RoomsPart::Leave)));
        seen = std::make_shared<const Seen>(Seen{}); // no name yet: no way in
        p.Go({});
        CHECK(p.Find(part(RoomsPart::Name)));
        CHECK_FALSE(p.Find(part(RoomsPart::Create)));
        CHECK_FALSE(p.Find(part(RoomsPart::Join)));
        seen = std::make_shared<const Seen>(Seen{.at = Seen::At::Busy, .name = "Pit1"});
        p.Go({});
        for (const auto what : {RoomsPart::Name, RoomsPart::Internet, RoomsPart::Create,
                                RoomsPart::Join}) {
            CHECK_FALSE(p.Find(part(what)));
        }
        seen = std::make_shared<const Seen>(Seen{.at = Seen::At::In, .code = "K7MX-4Q2P"});
        p.Go({}); // drawn again by itself, nobody pressed anything
        p.Press(part(RoomsPart::Leave));
        CHECK_FALSE(p.Find(part(RoomsPart::LeaveNow))); // asked first
        seen = std::make_shared<const Seen>(Seen{.at = Seen::At::In, .asks = true});
        p.Go({});
        p.Press(part(RoomsPart::Stay));
        p.Press(part(RoomsPart::LeaveNow));
        CHECK(done == std::vector{RoomsPart::Leave, RoomsPart::Stay, RoomsPart::LeaveNow});
        p.Press({Id::SlotsBack});
        CHECK(p.panel.View().page == Menu::Page::Tabs);
        CHECK(p.panel.View().tab == Menu::Tab::Settings);
        CHECK(p.asked.empty());
        seen = std::make_shared<const Seen>(Seen{.name = "Pit1"});
        open();
        way = Common::FrameWay::Way::Window; // which has its own page
        p.Go({});
        p.Go({});
        CHECK(p.panel.View().page == Menu::Page::Tabs);
    }
    way = before;
    UprisingVr::Menu::SetAppCalls({});
    Menu::SetLook({});
    Menu::SetAppMenu({});
    Menu::SetGraphicsRowsBehindPages(true);
}

// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame kiufix: the Mods tab's Angel's Aim segment (angels_aim_tab.h); the Required section's
// catalog rows are Install Mods' own (DrawOfferList).

#include <algorithm>
#include <cmath>

#include "common/frame_app.h" // AzaharVR appnames
#include "frame_xr/immersive_names.h"
#include "frame_xr/menu/angels_aim_tab.h"
#include "frame_xr/menu/app_menu.h"
#include "frame_xr/menu/md3_fonts.h"
#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Menu {

namespace Sym = ::FrameXr::Menu::Icon;

namespace {

using Dim::kControlW;
using Dim::kFrontRowH;
using Dim::kPad;
using Dim::kPadY;
using Dim::kRowOut;
constexpr float kBody = 16.0f;
constexpr float kBodyLine = 24.0f;
constexpr float kSmall = 14.0f;
constexpr float kButtonH = 40.0f;
constexpr float kItemH = 56.0f;  ///< a one-line list item with its trailing text
constexpr float kTitleH = 40.0f; ///< a section's title
constexpr float kDividerH = 16.0f;
constexpr float kNoteLine = 20.0f; ///< AzaharFrame kiu132: a line of the C-Stick mods' note
// AzaharFrame kiuaim: the page. The front view is a bar and eight rows in the segment's 452 dp
// (the sketch's 56 dp rows would need 496); a group's page is a bar, five rows and More.
constexpr float kPageBarH = 48.0f;  ///< the front view's title and scope control
constexpr float kBackBarH = 40.0f;  ///< a page's title; Back's target is 48, 4 over it each way
constexpr float kMoreRowH = 48.0f;  ///< More, under a page's rows
constexpr float kPageEnd = 4.0f;    ///< a page's rows end this far over the pane's edge


std::vector<std::string> Wrap(const Kit& kit, const std::string& s, float size, float width) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t at = 0;
    while (at < s.size()) {
        std::size_t end = s.find(' ', at);
        if (end == std::string::npos) {
            end = s.size();
        }
        const std::string word = s.substr(at, end - at);
        const std::string next = line.empty() ? word : line + " " + word;
        if (!line.empty() && kit.TextWidthSized(size, false, next) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = next;
        }
        at = end + 1;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

std::string Percent(const std::string& s) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char ch : s) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '.' || ch == '_' || ch == '~') {
            out += static_cast<char>(ch);
        } else {
            out += '%';
            out += kHex[ch >> 4];
            out += kHex[ch & 15];
        }
    }
    return out;
}

} // namespace

std::string AngelsAimIssuesUrl() {
    const std::string url = Common::FrameApp::Get().project_url;
    return url.empty() ? url
                       : url + "/issues/new?title=%5BAngel%27s%20Aim%5D%20&labels=Angel%27s%20Aim";
}

std::string AngelsAimReportUrl(const std::string& app_version, const std::string& game,
                               bool mod_installed) {
    const std::string page = AngelsAimIssuesUrl();
    if (page.empty()) {
        return {};
    }
    const auto clip = [](const std::string& s) { return s.substr(0, 40); };
    const std::string body = std::string(Common::FrameApp::Get().long_name) + " " +
                             clip(app_version.empty() ? "?" : app_version) +
                             "\nGame: " + clip(game.empty() ? "?" : game) +
                             "\nC-Stick & Gyro mod: " + (mod_installed ? "installed" : "not installed") +
                             "\n\n";
    return page + "&body=" + Percent(body);
}

bool IsAngelsAimReportUrl(const std::string& url) {
    const std::string page = AngelsAimIssuesUrl();
    return !page.empty() && url.starts_with(page);
}

std::vector<int> AngelsAimModRows(const ModsListModel& m) {
    std::vector<int> out;
    for (std::size_t i = 0; i < m.available.size(); i++) {
        // AzaharFrame kiu132: and hosiniku's region builds of kiu-cstick-aim (the catalogue's
        // "kiu-cstick-aim-usa", "-eur", "-jpn"), as FrameXr::IsCStickModId.
        // (Only this game's region of those: the other regions' entries stay in Install Mods.)
        const std::string& id = m.available[i].id;
        bool cstick = id.rfind("kiu-cstick-aim-", 0) == 0 && !m.available[i].mismatch;
        for (const char* known : kAngelsAimModIds) {
            cstick = cstick || id == known;
        }
        if (cstick) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

// ---- AzaharFrame kiuaim ----
bool AimPageRowShown(const MenuModel& model, Id id) {
    switch (id) {
    case Id::KiuBottomReset:
        return model.kiu_bottom_screen == 1 && model.kiu_bottom_moved;
    case Id::GyroSensitivity:
        return model.gyro_aim == 1;
    default:
        return true;
    }
}

const char* AimPageTip(Id id) {
    switch (id) {
    case Id::GyroAim:
        return kAimTipAiming;
    case Id::GyroSensitivity:
        return kAimTipGyroSensitivity;
    case Id::Recoil:
        return kAimTipRecoil;
    case Id::RecoilCharged:
        return kAimTipRecoilCharged;
    case Id::RecoilRapid:
        return kAimTipRecoilRapid;
    default:
        return nullptr;
    }
}

const char* AimGroupName(AimGroup group) {
    switch (group) {
    case AimGroup::Aiming:
        return kAngelsAimGroupAiming;
    case AimGroup::View:
        return kAngelsAimGroupView;
    case AimGroup::Hud:
        return kAngelsAimGroupHud;
    case AimGroup::BottomScreen:
        return kAngelsAimGroupBottomScreen;
    case AimGroup::Weapon:
        return kAngelsAimGroupWeapon;
    case AimGroup::ModsAndPack:
        return kAngelsAimGroupModsAndPack;
    case AimGroup::Mouse:
        return kAimPageMouse;
    case AimGroup::RightStick:
        return kAimPageRightStick;
    case AimGroup::Gyro:
        return kAimPageGyro;
    case AimGroup::About:
    case AimGroup::Count:
        break;
    }
    return kAngelsAimTitle;
}

std::string AimMoreTitle(AimGroup group) {
    return std::string(AimGroupName(group)) + " \xC2\xB7 " + kAimMore;
}

namespace {

struct AimPlace {
    AimGroup group;
    bool more;
    Id id;
};
/// Each row's place, in the order drawn.
const std::vector<AimPlace>& AimPlaces() {
    using G = AimGroup;
    static const std::vector<AimPlace> kPlaces{
        {G::Aiming, false, Id::GyroAim},
        {G::Aiming, false, Id::TriggerLayout},
        {G::Aiming, false, Id::KiuReticleSize},
        {G::Aiming, false, Id::KiuMarkerSize}, // AzaharVR
        {G::Aiming, false, Id::LaserSight},
        {G::Aiming, false, Id::GyroSensitivity},
        {G::Aiming, true, Id::KiuDodge}, // Aiming's page and View's are full
        {G::Aiming, true, Id::KeepOnScreen},
        {G::Aiming, true, Id::GripFreesAim},
        {G::Aiming, true, Id::TurnZoneFrom},
        {G::Aiming, true, Id::TurnZone},
        {G::Aiming, true, Id::TurnSpeed},
        {G::Aiming, true, Id::TurnSpeedVertical},
        {G::Aiming, true, Id::CalibrateAim},
        {G::View, false, Id::KiuOverShoulder},
        {G::View, false, Id::KiuPitOpacity}, // under Camera, the row that shows it
        {G::View, false, Id::KiuSnapTurn},
        {G::View, false, Id::KiuCutscenes},
        {G::View, false, Id::KiuStickClick},
        {G::View, false, Id::Kiu60Fps}, // AzaharFrame kiu60
        {G::View, false, Id::FoveatedRendering}, // AzaharVR foveation
        {G::View, true, Id::SuperResolution},
        {G::View, true, Id::SuperResolutionSharpness},
        {G::View, true, Id::MetaSuperResolution},
        {G::View, true, Id::FoveationInnerRadius},
        {G::View, true, Id::FoveationMiddleRadius},
        {G::View, true, Id::FoveationMiddleRate},
        {G::View, true, Id::FoveationOuterRate},
        {G::Hud, false, Id::KiuHud},
        {G::Hud, false, Id::KiuHudSize},
        {G::Hud, false, Id::KiuHudOpacity}, // AzaharFrame kiuhs3a
        {G::Hud, false, Id::KiuSubtitleSize},
        {G::Hud, false, Id::KiuPowerMenu},
        {G::Hud, true, Id::KiuHudLinked},
        {G::Hud, true, Id::KiuHudAcross},
        {G::Hud, true, Id::KiuHudHeight},
        {G::Hud, true, Id::KiuBarAcross},
        {G::Hud, true, Id::KiuBarHeight},
        {G::Hud, true, Id::KiuScoreAcross},
        {G::Hud, true, Id::KiuScoreHeight},
        {G::Hud, true, Id::KiuSubtitleHeight},
        {G::Hud, true, Id::KiuPowerMenuAcross},
        {G::Hud, true, Id::KiuPowerMenuHeight},
        {G::Hud, true, Id::KiuPowerMenuOpacity},
        // (HUD Position)
        {G::BottomScreen, false, Id::KiuBottomScreen},
        {G::BottomScreen, false, Id::KiuBattleScreens}, // AzaharVR: the other ways'
        {G::BottomScreen, false, Id::KiuBottomSize},
        {G::BottomScreen, false, Id::KiuBottomOpacity},
        {G::BottomScreen, false, Id::KiuWristAngle},
        {G::BottomScreen, false, Id::KiuWristAlong},
        {G::BottomScreen, false, Id::KiuBottomReset},
        // AzaharFrame kiuhud2: while Off (the rows above with it In View or on the Wrist)
        {G::BottomScreen, false, Id::KiuBottomHudHeader},
        {G::BottomScreen, false, Id::KiuBottomHudHearts},
        {G::BottomScreen, false, Id::KiuBottomHudItems},
        {G::BottomScreen, false, Id::KiuBottomHudPopup},
        // Under More: the page has five rows with Wrist already.
        {G::BottomScreen, true, Id::KiuTalkPortraits},
        {G::BottomScreen, true, Id::KiuTalkPortraitsOpacity},
        {G::BottomScreen, true, Id::KiuPortraitsBoth},
        {G::BottomScreen, true, Id::KiuPortraitsLinked},
        {G::BottomScreen, true, Id::KiuPortraitsAcross},
        {G::BottomScreen, true, Id::KiuPortraitsHeight},
        {G::Weapon, false, Id::WeaponInHand},
        {G::Weapon, false, Id::MuzzleFlash},
        {G::Weapon, false, Id::Projectiles},
        {G::Weapon, false, Id::Recoil},
        {G::Weapon, false, Id::KiuHideOffHand}, // Free Hand
        {G::Weapon, true, Id::WeaponOpacity},
        {G::Weapon, true, Id::WeaponSize},
        {G::Weapon, true, Id::WeaponScale},
        {G::Weapon, true, Id::MuzzleFlashSize},
        {G::Weapon, true, Id::ProjectileOpacity},
        {G::Weapon, true, Id::ProjectileSize},
        {G::Weapon, true, Id::ProjectileSpeed},
        {G::Weapon, true, Id::RecoilCharged},
        {G::Weapon, true, Id::RecoilRapid},
        {G::Weapon, true, Id::KiuArm}, // not offered yet (kPitArmOffered)
    };
    return kPlaces;
}

bool Placed(Id id) {
    const auto& places = AimPlaces();
    const auto& own = CurrentAppMenu().camera_rows;
    return std::any_of(places.begin(), places.end(), [&](const AimPlace& p) { return p.id == id; }) ||
           std::any_of(own.begin(), own.end(), [&](const auto& p) { return p.second == id; });
}

/// The rows there are now, each list's own conditions kept: {from AimingRows, first person's}.
std::pair<std::vector<Id>, std::vector<Id>> AimRowsNow(const MenuModel& model) {
    std::pair<std::vector<Id>, std::vector<Id>> now;
    if (!model.mods.angels_aim.shown) {
        return now;
    }
    for (const Id id : AimingRows(model)) {
        if (AimPageRowShown(model, id)) {
            now.first.push_back(id);
        }
    }
    for (const Id id : AngelsAimFirstPersonRows(model)) {
        if (AimPageRowShown(model, id)) {
            now.second.push_back(id);
        }
    }
    if (AngelsAimRowsShown(model.mods.angels_aim.shown && model.mods.angels_aim.mapped,
                           model.immersive_mode)) {
        // AzaharVR foveation: linked under View right below 60 FPS; its ring controls sit in More.
        now.second.push_back(Id::FoveatedRendering);
        if (model.foveated_rendering > 0) {
            now.second.push_back(Id::FoveationInnerRadius);
            now.second.push_back(Id::FoveationMiddleRadius);
            now.second.push_back(Id::FoveationMiddleRate);
            now.second.push_back(Id::FoveationOuterRate);
        }
        now.second.push_back(Id::SuperResolution);
        if (model.super_resolution > 0) {
            now.second.push_back(Id::SuperResolutionSharpness);
        }
        if (model.has_meta_super_resolution) {
            now.second.push_back(Id::MetaSuperResolution);
        }
        for (const auto& [group, id] : CurrentAppMenu().camera_rows) {
            if ((id != Id::HudSpacingX && id != Id::HudSpacingY) ||
                HudSpacingRowsShown(true, model.kiu_hud)) {
                now.second.push_back(id);
            }
        }
    }
    if (const auto app = CurrentAppMenu().row) { // the app's own say: the way to play
        const auto gone = [&](Id id) { return !app(id, model.core); };
        std::erase_if(now.first, gone);
        std::erase_if(now.second, gone);
    }
    return now;
}

bool In(const std::vector<Id>& ids, Id id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

AimPage AimPageRows(const MenuModel& model, AimGroup group) {
    AimPage page;
    const auto now = AimRowsNow(model);
    const auto place = CurrentAppMenu().aim_group;
    const auto own = [&](bool last) {
        for (const AppRow& row : CurrentAppMenu().rows) {
            if (row.group == group && row.section == SettingsSection::Count && row.last == last &&
                model.mods.angels_aim.shown && (!row.shown || row.shown(model))) {
                (row.more ? page.more : page.rows).push_back(row.id);
            }
        }
    };
    own(false);
    for (const AimPlace& p : AimPlaces()) {
        const AimGroup at = place ? place(p.id, p.group, model) : p.group;
        if (at == group && (In(now.first, p.id) || In(now.second, p.id))) {
            (p.more && at == p.group ? page.more : page.rows).push_back(p.id);
        }
    }
    own(true);
    for (const AppRow& row : CurrentAppMenu().rows) {
        auto& ids = row.more ? page.more : page.rows;
        const auto it = std::find(ids.begin(), ids.end(), row.id);
        if (row.before != Id::None && it != ids.end() && In(ids, row.before)) {
            ids.erase(it);
            ids.insert(std::find(ids.begin(), ids.end(), row.before), row.id);
        }
    }
    for (const auto& [at, id] : CurrentAppMenu().camera_rows) {
        if (at == group && In(now.second, id)) {
            page.more.push_back(id);
        }
    }
    const std::vector<Id>* loose = group == AimGroup::Aiming ? &now.first
                                   : group == AimGroup::View ? &now.second
                                                             : nullptr;
    if (loose) {
        for (const Id id : *loose) {
            if (!Placed(id)) {
                page.more.push_back(id);
            }
        }
    }
    if (CurrentAppMenu().row && page.more.size() == 1) { // not a page for one row
        page.rows.push_back(page.more.front());
        page.more.clear();
    }
    return page;
}

std::vector<Id> AimPageUnplaced(const MenuModel& model) {
    std::vector<Id> out;
    const auto now = AimRowsNow(model);
    for (const auto* list : {&now.first, &now.second}) {
        for (const Id id : *list) {
            if (!Placed(id)) {
                out.push_back(id);
            }
        }
    }
    return out;
}

std::vector<Id> AimScopeRows(const MenuModel& model) {
    std::vector<Id> rows;
    if (!model.mods.angels_aim.shown) {
        return rows;
    }
    rows.push_back(Id::ImmersiveMode);
    const auto now = AimRowsNow(model);
    for (const AimPlace& p : AimPlaces()) {
        if (In(now.first, p.id) || In(now.second, p.id) || KiuOnlyControlsRow(p.id)) {
            rows.push_back(p.id);
        }
    }
    for (const auto& [group, id] : CurrentAppMenu().camera_rows) {
        if (In(now.second, id)) {
            rows.push_back(id);
        }
    }
    for (const Id id : AimPageUnplaced(model)) {
        rows.push_back(id);
    }
    return rows;
}

std::vector<AimGroup> AimFrontGroups(const MenuModel& model) {
    std::vector<AimGroup> groups;
    if (!model.mods.angels_aim.shown) {
        return groups;
    }
    for (const AimGroup g : {AimGroup::Aiming, AimGroup::View, AimGroup::Hud,
                             AimGroup::BottomScreen, AimGroup::Weapon}) {
        const AimPage page = AimPageRows(model, g);
        if (!page.rows.empty() || !page.more.empty()) {
            groups.push_back(g);
        }
    }
    groups.push_back(AimGroup::ModsAndPack);
    groups.push_back(AimGroup::About);
    return groups;
}

std::vector<AimGroup> AimPagesOf(const MenuModel& model, AimGroup group) {
    std::vector<AimGroup> out;
    if (group == AimGroup::Aiming) {
        for (const AimGroup g : {AimGroup::Mouse, AimGroup::RightStick, AimGroup::Gyro}) {
            if (!AimPageRows(model, g).rows.empty()) {
                out.push_back(g);
            }
        }
    }
    return out;
}

namespace {
/// The page `group`'s Back goes to: Aiming for its own ones, else the front view.
int AimParent(int group) {
    return group >= static_cast<int>(AimGroup::Mouse) && group < static_cast<int>(AimGroup::Count)
               ? static_cast<int>(AimGroup::Aiming)
               : -1;
}
/// Whether `group` is on the front view, or on its parent's page. (A page whose other rows go while
/// it's open stays open with the one left.)
bool AimPageThere(const MenuModel& model, int group) {
    if (group < 0 || group >= static_cast<int>(AimGroup::Count)) {
        return false;
    }
    const int parent = AimParent(group);
    const auto pages = parent < 0 ? AimFrontGroups(model)
                                  : AimPagesOf(model, static_cast<AimGroup>(parent));
    return std::find(pages.begin(), pages.end(), static_cast<AimGroup>(group)) != pages.end();
}
} // namespace

std::string AimGroupValue(const MenuModel& model, AimGroup group) {
    const auto option = [](Id id, int index) {
        const auto& opts = OptionsFor(id);
        return opts.empty() ? std::string()
                            : opts[static_cast<std::size_t>(
                                  std::clamp(index, 0, static_cast<int>(opts.size()) - 1))];
    };
    const auto shown = [&model](Id id) { return RowApplies(id, model.core); };
    switch (group) {
    case AimGroup::Aiming:
        return option(Id::GyroAim, AimingIndexOf(model.gyro_aim));
    case AimGroup::View:
        if (!shown(Id::KiuOverShoulder)) {
            return {}; // what is left has no one value
        }
        return option(Id::KiuOverShoulder, model.kiu_view) + " \xC2\xB7 " +
               option(Id::KiuSnapTurn, model.kiu_snap_turn);
    case AimGroup::Hud:
        return shown(Id::KiuHud) ? option(Id::KiuHud, model.kiu_hud) : std::string();
    case AimGroup::BottomScreen:
        return shown(Id::KiuBottomScreen)    ? option(Id::KiuBottomScreen, model.kiu_bottom_screen)
               : shown(Id::KiuBattleScreens) ? option(Id::KiuBattleScreens, model.kiu_battle_screens)
                                             : std::string();
    case AimGroup::Weapon:
        if (!In(AimPageRows(model, group).rows, Id::WeaponInHand)) {
            return {}; // Aiming is Off: Free Hand alone
        }
        return model.weapon_in_hand ? kAimWeaponInHand : kAimWeaponOff;
    case AimGroup::ModsAndPack: {
        const AngelsAimModel& m = model.mods.angels_aim;
        const bool hand = m.mapped && kPitArmOffered;
        const bool required = CurrentAppMenu().required_mod;
        const int all = (hand ? 2 : 1) + (required ? 1 : 0);
        const int have = (required && m.mod_installed ? 1 : 0) + (m.textures_pack ? 1 : 0) +
                         (hand && m.hand_installed ? 1 : 0);
        return have == all ? std::string(kAngelsAimInstalled)
               : have == 0 ? std::string(kAngelsAimNotInstalled)
                           : std::to_string(have) + " of " + std::to_string(all) + " " +
                                 kAngelsAimInstalled;
    }
    case AimGroup::Mouse:
    case AimGroup::RightStick:
    case AimGroup::Gyro: { // the first row's, where it is what the page is about
        const AimPage page = AimPageRows(model, group);
        const AppRow* row = page.rows.empty() ? nullptr : AppRowOf(page.rows.front());
        const int value = row ? AppRowValue(model, row->id) : 0;
        return !row                                ? std::string()
               : row->kind == AppRow::Kind::Switch ? (value != 0 ? "On" : "Off")
               : row->kind == AppRow::Kind::Choice ? option(row->id, value)
                                                   : std::string();
    }
    case AimGroup::About:
    case AimGroup::Count:
        break;
    }
    return {};
}

bool AimGroupAlone(const MenuModel& model, AimGroup group) {
    if (!CurrentAppMenu().row) {
        return false; // Azahar VR's pages stay pages
    }
    const AimPage page = AimPageRows(model, group);
    return page.rows.size() == 1 && page.more.empty() && AimPagesOf(model, group).empty();
}

AimShown AimPageShown(const MenuModel& model, const MenuView& view) {
    AimShown at;
    if (!AimPageThere(model, view.aim_group)) {
        return at;
    }
    at.group = view.aim_group;
    at.more = view.aim_more &&
              !AimPageRows(model, static_cast<AimGroup>(view.aim_group)).more.empty();
    return at;
}

namespace {
bool AimPageGo(MenuView& view, int group, bool more) {
    if (view.aim_group == group && view.aim_more == more) {
        return false;
    }
    view.aim_group = group;
    view.aim_more = more;
    view.scroll[static_cast<std::size_t>(Tab::Mods)] = 0.0f;
    view.open_menu = Id::None;
    return true;
}
} // namespace

void AimPageOpen(MenuView& view, int group) {
    view.tab = Tab::Mods;
    view.page = Page::Tabs;
    view.mods_segment = ModsSegment::AngelsAim;
    view.aim_group = group;
    view.aim_more = false;
    view.scroll[static_cast<std::size_t>(Tab::Mods)] = 0.0f;
    view.open_menu = Id::None;
}

bool AimPagePress(const MenuModel& model, MenuView& view, int index) {
    const AimShown at = AimPageShown(model, view);
    if (index == kAimBackIndex) {
        return AimPageBack(model, view);
    }
    if (index == kAimMoreIndex) {
        return at.group >= 0 && !at.more &&
               !AimPageRows(model, static_cast<AimGroup>(at.group)).more.empty() &&
               AimPageGo(view, at.group, true);
    }
    if (!at.more && at.group == AimParent(index) && AimPageThere(model, index) &&
        (at.group >= 0 || !AimGroupAlone(model, static_cast<AimGroup>(index)))) {
        return AimPageGo(view, index, false);
    }
    return false;
}

bool AimPageBack(const MenuModel& model, MenuView& view) {
    const AimShown at = AimPageShown(model, view);
    if (at.group < 0) {
        AimPageGo(view, -1, false); // fields that show nothing: the front view's
        return false;
    }
    return AimPageGo(view, at.more ? at.group : AimParent(at.group), false);
}

void AimPageKeep(const MenuModel& model, MenuView& view) {
    if (!model.mods.angels_aim.shown && view.mods_segment == ModsSegment::AngelsAim) {
        view.mods_segment = ModsSegment::Cheats;
    }
    const bool on_view = view.tab == Tab::Mods && view.mods_segment == ModsSegment::AngelsAim;
    const AimShown at = on_view ? AimPageShown(model, view) : AimShown{};
    if (view.aim_group != at.group || view.aim_more != at.more) {
        view.aim_group = at.group;
        view.aim_more = at.more;
        if (on_view) {
            view.scroll[static_cast<std::size_t>(Tab::Mods)] = 0.0f;
        }
    }
}

bool AimBottomPageOpen(const MenuModel& model, const MenuView& view) {
    return view.tab == Tab::Mods && view.mods_segment == ModsSegment::AngelsAim &&
           !(model.mods.zip.open && model.mods.zip.target == ZipTarget::Hand) &&
           AimPageShown(model, view).group == static_cast<int>(AimGroup::BottomScreen);
}

void TabMenu::DrawAngelsAim(Kit& kit, const MenuModel& model, const MenuView& view,
                            const Rect& area) {
    const AngelsAimModel& m = model.mods.angels_aim;
    // AzaharFrame kiu140: Install from Zip's page, for a hand model, over the segment.
    if (model.mods.zip.open && model.mods.zip.target == ZipTarget::Hand) {
        DrawZip(kit, model.mods.zip, view, area, area.y1 - 8.0f);
        return;
    }
    const Rect c{area.x0 + kPad, area.y0, area.x1 - kPad, area.y1 - kPadY};
    const Rect shown{area.x0, area.y0, area.x1, area.y1 - 8.0f};
    // AzaharVR: what About and Mods & Pack draw and press in: the page's list, under its Back
    // bar (set with the page). The whole pane let their rows scroll over Back and its title.
    Rect page_clip = shown;
    const std::vector<int> rows = AngelsAimModRows(model.mods.mods);
    OfferListOptions opt;
    opt.manage = true;
    opt.in_page = true;
    const auto paras = [&] {
        std::vector<std::vector<std::string>> out;
        if (const auto& own = CurrentAppMenu().about; !own.empty()) {
            for (const std::string& p : own) {
                out.push_back(Wrap(kit, p, kBody, c.W()));
            }
            return out;
        }
        for (const char* p : {kAngelsAimAbout1, kAngelsAimAbout2}) {
            out.push_back(Wrap(kit, p, kBody, c.W()));
        }
        return out;
    }();
    // The About text under its title, the two buttons and their line.
    const bool can_report = !AngelsAimIssuesUrl().empty(); // AzaharVR appnames
    const bool own_about = !CurrentAppMenu().about.empty();
    float about_h =
        (own_about ? 0.0f : 28.0f) + (m.can_send || can_report ? kButtonH + 24.0f : 0.0f);
    for (const auto& p : paras) {
        about_h += kBodyLine * static_cast<float>(p.size()) + 8.0f;
    }
    const bool required = CurrentAppMenu().required_mod;
    // AzaharFrame kiu132: the C-Stick mods' note under Required (single-screen modes only).
    const std::vector<std::string> mod_note = Wrap(kit, kAngelsAimModNote, kSmall, c.W());
    // Required, its catalog rows, Suggested, the pack, the hand model's row (kiu140).
    float mods_h = kTitleH + kItemH + 16.0f;
    if (required) {
        mods_h += kTitleH + kNoteLine * static_cast<float>(mod_note.size()) + kItemH + kDividerH;
        if (!rows.empty()) {
            mods_h += OfferListHeight(kit, model.mods.mods, c, rows, opt);
        }
    }
    if (m.mapped && kPitArmOffered) {
        mods_h += kItemH;
    }
    float y = 0.0f;

    const auto title = [&](const char* text) {
        kit.TextMid(c.x0, y + 16.0f, Type::Title, Tok::kOnSurface, text);
        y += kTitleH;
    };
    const auto divider = [&] {
        kit.Line(c.x0, y + 8.0f, c.x1, y + 8.0f, 1.0f, Tok::kOutlineVariant);
        y += kDividerH;
    };
    // The Alpha chip after a title (as the Mods list's version chips).
    const auto alpha_chip = [&](float x, float cy) {
        constexpr float kChipH = 32.0f, kChipPad = 12.0f;
        const float cw = kit.TextWidth(Type::Label, kAngelsAimAlpha) + kChipPad * 2.0f;
        const Rect chip{x, cy - kChipH * 0.5f, x + cw, cy + kChipH * 0.5f};
        kit.Fill(chip, 8.0f, Tok::kSecondaryContainer);
        kit.TextMid(chip.Cx(), chip.Cy(), Type::Label, Tok::kOnSecondaryContainer, kAngelsAimAlpha, 1);
    };
    // A one-line item: its name, and Installed / Not Installed at the end.
    const auto status_item = [&](const char* name, bool installed, float right = 0.0f,
                                 const char* other = kAngelsAimNotInstalled) {
        const float cy = y + kItemH * 0.5f, x1 = c.x1 - right;
        kit.Row({c.x0 - kRowOut, y, c.x1 + kRowOut, y + kItemH}, 16.0f, State::Rest, false);
        const char* state = installed ? kAngelsAimInstalled : other;
        const float sw = kit.TextWidth(Type::Body, state);
        if (installed) {
            kit.Icon(x1 - sw - 16.0f, cy, 20.0f, Sym::kCheck, false, Tok::kPrimary);
        }
        kit.TextMid(x1 - sw, cy, Type::Body, installed ? Tok::kPrimary : Tok::kOnSurfaceVariant,
                    state);
        kit.TextMid(c.x0, cy, Type::Body, Tok::kOnSurface,
                    kit.Fit(Type::Body, name, x1 - c.x0 - sw - 48.0f));
        y += kItemH;
    };
    // The status line, the paragraphs, Send Report (to the developer, Qt's dialog) and Report an
    // Issue (GitHub), then their line.
    const auto about = [&] {
        if (!own_about) {
            kit.TextSized(c.x0, y + 10.0f + kit.CapHeightSized(kSmall, true) * 0.5f, kSmall, true,
                          Tok::kPrimary, kAngelsAimStatus);
            y += 28.0f;
        }
        for (const auto& p : paras) {
            for (const std::string& l : p) {
                kit.TextSized(c.x0, y + kBodyLine * 0.5f + kit.CapHeightSized(kBody, false) * 0.5f,
                              kBody, false, Tok::kOnSurfaceVariant, l);
                y += kBodyLine;
            }
            y += 8.0f;
        }
        if (!m.can_send && !can_report) { // AzaharVR appnames
            return;
        }
        float x = c.x0;
        if (m.can_send) {
            const std::string send = LabelFor(Id::AngelsAimSend);
            const float sw = kit.TextWidth(Type::Label, send) + 48.0f;
            const Rect sb{x, y, x + sw, y + kButtonH};
            kit.Button(sb, ButtonStyle::Tonal, 0, send, StateOf(view, {Id::AngelsAimSend}));
            AddHit({sb.x0, sb.Cy() - 24.0f, sb.x1, sb.Cy() + 24.0f}, {Id::AngelsAimSend}, page_clip);
            x = sb.x1 + 8.0f;
        }
        if (can_report) {
            const std::string label = LabelFor(Id::AngelsAimReport);
            const float w = kit.TextWidth(Type::Label, label) + 28.0f + 24.0f;
            const Rect b{x, y, x + w, y + kButtonH};
            const bool can = !m.report_url.empty();
            kit.Button(b, ButtonStyle::Text, Sym::kOpenInNew, label,
                       StateOf(view, {Id::AngelsAimReport}, can));
            if (can) {
                AddHit({b.x0, b.Cy() - 24.0f, b.x1, b.Cy() + 24.0f}, {Id::AngelsAimReport}, page_clip);
            }
        }
        y += kButtonH;
        kit.TextSized(c.x0, y + 10.0f + kit.CapHeightSized(kSmall, false) * 0.5f, kSmall, false,
                      Tok::kOnSurfaceVariant, kAngelsAimReportLine);
        y += 24.0f;
    };
    // Required (in the single-screen modes): the mod, the catalog's rows. Suggested: the
    // catalog's weapons and effects texture pack, one row; a hand model from the player's zip.
    const auto required_mods = [&] {
        title(kAngelsAimRequired);
        for (const std::string& l : mod_note) {
            kit.TextSized(c.x0, y + kNoteLine * 0.5f + kit.CapHeightSized(kSmall, false) * 0.5f,
                          kSmall, false, Tok::kOnSurfaceVariant, l);
            y += kNoteLine;
        }
        status_item(kAngelsAimModName, m.mod_installed);
        if (!rows.empty()) {
            opt.page_top = y;
            DrawOfferList(kit, model, view, area, c, page_clip, rows, opt);
            kit.Clip(page_clip); // AzaharVR: DrawOfferList clears its clip at the end
            y += OfferListHeight(kit, model.mods.mods, c, rows, opt);
        }
        divider();
    };
    const auto mods_and_pack = [&] {
        if (required) {
            required_mods();
        }
        title(kAngelsAimSuggested);
        status_item(kAngelsAimTexturesPack, m.textures_pack);
        if (m.mapped && kPitArmOffered) { // AzaharFrame kiu140
            const bool found = !m.hand_installed && !m.hand_zip.empty();
            const std::string zip =
                found ? std::string(kAngelsAimHandInstall) : LabelFor(Id::InstallFromZip);
            const Target zt{Id::InstallFromZip,
                            found ? kAngelsAimHandFoundIndex : static_cast<int>(ZipTarget::Hand)};
            const float w = kit.TextWidth(Type::Label, zip) + 8.0f + 18.0f + 48.0f;
            const Rect b{c.x1 - w, y + (kItemH - kButtonH) * 0.5f, c.x1,
                         y + (kItemH + kButtonH) * 0.5f};
            kit.Button(b, ButtonStyle::Tonal, Sym::kFolderOpen, zip, StateOf(view, zt));
            AddHit({b.x0, y, b.x1, y + kItemH}, zt, page_clip);
            status_item(kAngelsAimHandModel, m.hand_installed, w + 16.0f,
                        found ? kAngelsAimHandFound : kAngelsAimNotInstalled);
        }
        y += 16.0f;
    };
    // The page's own tips over ExplainFor's, for the anchors from `first` on.
    const auto own_tips = [&](std::size_t first) {
        for (std::size_t i = first; i < anchors.size(); i++) {
            // (AzaharVR: a program's words stay over the page's)
            if (const char* tip = AimPageTip(anchors[i].id);
                tip && anchors[i].index < 0 && !AppTipOf(anchors[i].id)) {
                anchors[i].text = tip;
            }
        }
    };
    Rect open_anchor{};
    int open_selected = -1;

    // ---- AzaharFrame kiuaim: the front view, or the open group's page ----
    const AimShown at = AimPageShown(model, view);
    layout.max_scroll = 0.0f;
    // AzaharVR: a look's heading has the title and Back, for an app with this page in the rail
    const bool in_heading = Dim::kHeadingH > 0.0f && OnAimPlate(view);
    y = c.y0;
    // A row to press: its name, a value, a chevron.
    const auto press_row = [&](float h, const std::string& name, const std::string& value,
                               int index, const Rect& clip) {
        const float inset = h < kRowH ? 2.0f : 4.0f;
        const Rect row{c.x0 - kRowOut, y, c.x1 + kRowOut, y + h};
        const Target t{Id::AngelsAimGroup, index};
        kit.Row({row.x0, row.y0 + inset, row.x1, row.y1 - inset}, 16.0f, StateOf(view, t), true);
        AddHit(row, t, clip);
        kit.TextMid(c.x0, row.Cy(), Type::Body, Tok::kOnSurface, name);
        kit.Icon(c.x1 - 8.0f, row.Cy(), 24.0f, Sym::kChevronRight, false,
                 Tok::kOnSurfaceVariant);
        if (!value.empty()) {
            const float room = c.x1 - 32.0f - (c.x0 + kit.TextWidth(Type::Body, name) + 24.0f);
            kit.TextMid(c.x1 - 32.0f, row.Cy(), Type::Body, Tok::kOnSurfaceVariant,
                        kit.Fit(Type::Body, value, room), 2);
        }
        y += h;
    };
    if (at.group < 0) {
        const std::vector<AimGroup> groups = AimFrontGroups(model);
        // AzaharVR: all of it fits, unless a look (look.h) leaves the pane less room.
        const bool mode_row = RowApplies(Id::ImmersiveMode, model.core);
        const float content = (in_heading ? 0.0f : kPageBarH) +
                              kFrontRowH * static_cast<float>(groups.size() + (mode_row ? 1 : 0));
        const float max_scroll = std::max(0.0f, content - shown.H());
        const float scroll =
            std::clamp(view.scroll[static_cast<std::size_t>(view.tab)], 0.0f, max_scroll);
        if (max_scroll > 0.0f) {
            layout.max_scroll = max_scroll;
            layout.scroll_step = kFrontRowH;
            kit.Clip(shown);
            y -= scroll;
        }
        // The title with its Alpha chip, and the scope control at its right: the same
        // toggle as on the Settings, Controls and Position tabs (one scope for the menu).
        if (in_heading) {
            y -= 2.0f;
        } else {
            kit.TextMid(c.x0, y + kPageBarH * 0.5f, Type::Title, Tok::kOnSurface, kAimPageTitle);
            alpha_chip(c.x0 + kit.TextWidth(Type::Title, kAimPageTitle) + 16.0f,
                       y + kPageBarH * 0.5f);
            DrawScope(kit, model, view, {c.x0, y, c.x1, y + kPageBarH}, shown, &shown);
            y += kPageBarH;
        }
        if (mode_row) { // Immersive Mode, a menu button as on the Settings tab, in a front row's
                        // height
            const Id id = Id::ImmersiveMode;
            const Rect row{c.x0 - kRowOut, y, c.x1 + kRowOut, y + kFrontRowH};
            const bool enabled = model.locked[static_cast<std::size_t>(id)] == Lock::None;
            AddHit(row, {id, kLabelIndex}, shown);
            anchors.push_back({id, c.x0, row.y0 + 6.0f,
                               model.locked[static_cast<std::size_t>(id)]});
            kit.Row({row.x0, row.y0 + 2.0f, row.x1, row.y1 - 2.0f}, 16.0f,
                    RowState(view, {id}, kAnyIndex, enabled), false);
            kit.TextMid(c.x0, row.Cy(), Type::Body, Tok::kOnSurface, LabelFor(id), 0,
                        enabled ? 1.0f : kDisabledContent);
            const auto& opts = OptionsFor(id);
            const int sel = std::clamp(
                Immersive::Names::ModeIndexOf(static_cast<std::uint32_t>(model.immersive_mode)),
                0, static_cast<int>(opts.size()) - 1);
            const Rect mb{c.x1 - kControlW, row.Cy() - 20.0f, c.x1, row.Cy() + 20.0f};
            kit.MenuButton(mb, opts[static_cast<std::size_t>(sel)], view.open_menu == id,
                           StateOf(view, {id}, enabled), sel == RecommendedModeIndex(model));
            if (enabled) {
                AddHit({mb.x0, row.Cy() - 24.0f, mb.x1, row.Cy() + 24.0f}, {id}, shown);
            }
            if (view.open_menu == id) {
                open_anchor = mb;
                open_selected = sel;
            }
            y += kFrontRowH;
        }
        // (Single Screen's row comes here with its lane, while the mode is not Angel's Aim.)
        for (const AimGroup g : groups) {
            if (!in_heading) {
                kit.Line(c.x0, y, c.x1, y, 1.0f, Tok::kOutlineVariant);
            }
            if (AimGroupAlone(model, g)) { // its one row, not a page for it
                const std::size_t first_anchor = anchors.size();
                y = DrawAimRows(kit, model, view, AimPageRows(model, g).rows, c, shown, y,
                                open_anchor, open_selected, kFrontRowH);
                own_tips(first_anchor);
                continue;
            }
            press_row(kFrontRowH, AimGroupName(g), AimGroupValue(model, g),
                      static_cast<int>(g), shown);
        }
        if (max_scroll > 0.0f) {
            kit.ClearClip();
            DrawScrollbar(kit, view, shown, area.x1, content, max_scroll, scroll);
        }
    } else {
        const AimGroup g = static_cast<AimGroup>(at.group);
        // Back and the page's title.
        const bool is_rows = g != AimGroup::ModsAndPack && g != AimGroup::About;
        if (!in_heading) {
            const float bar_cy = y + kBackBarH * 0.5f;
            const Rect back{c.x0 - 12.0f, bar_cy - 24.0f, c.x0 + 36.0f, bar_cy + 24.0f};
            const Target bt{Id::AngelsAimGroup, kAimBackIndex};
            kit.StateLayer(back, 24.0f, Tok::kOnSurfaceVariant, StateOf(view, bt));
            kit.Icon(back.Cx(), back.Cy(), 24.0f, Sym::kArrowBack, false, Tok::kOnSurface);
            AddHit(back, bt, back);
            const std::string name = at.more ? AimMoreTitle(g) : std::string(AimGroupName(g));
            kit.TextMid(back.x1 + 12.0f, back.Cy(), Type::Title, Tok::kOnSurface, name);
            if (g == AimGroup::About) {
                alpha_chip(back.x1 + 12.0f + kit.TextWidth(Type::Title, name) + 16.0f, back.Cy());
            }
            y += is_rows ? kBackBarH : kPageBarH;
        } else { // every page starts as far under the heading's line: a row's own gap, a text's
            y -= is_rows ? 4.0f : g == AimGroup::About ? 2.0f : 5.0f;
        }
        const float more_h = in_heading ? kRowH : kMoreRowH;
        const float room = area.y1 - kPageEnd - y;
        const AimPage rows_now = AimPageRows(model, g);
        const std::vector<Id>& ids = at.more ? rows_now.more : rows_now.rows;
        const bool more_row = !at.more && !rows_now.more.empty();
        const auto pages = at.more ? std::vector<AimGroup>{} : AimPagesOf(model, g);
        const float content = g == AimGroup::ModsAndPack ? mods_h
                              : g == AimGroup::About     ? about_h
                                                         : kRowH * static_cast<float>(ids.size()) +
                                                               more_h * static_cast<float>(pages.size() + (more_row ? 1 : 0));
        // Any scrolling rows list shows whole rows only, so no row is clipped mid-line.
        const float list_h = !is_rows                      ? shown.y1 - y
                             : (at.more || content > room) ? std::floor(room / kRowH) * kRowH
                                                           : room;
        const Rect list{area.x0, y, area.x1, y + list_h};
        page_clip = list; // AzaharVR
        // Rows scroll in whole rows (as the Settings tab's), the rest as the page did.
        const float over = content - list.H();
        const float max_scroll =
            over <= 0.0f ? 0.0f : is_rows ? std::ceil(over / kRowH) * kRowH : over;
        const float scroll =
            std::clamp(view.scroll[static_cast<std::size_t>(view.tab)], 0.0f, max_scroll);
        layout.max_scroll = max_scroll;
        layout.scroll_step = is_rows ? kRowH : 48.0f;
        if (scroll > 0.0f) { // AzaharVR: a line under Back once the page has scrolled under it
            kit.Line(c.x0, list.y0, c.x1, list.y0, 1.0f, Tok::kOutlineVariant);
        }
        kit.Clip(list);
        y -= scroll;
        if (g == AimGroup::ModsAndPack) {
            mods_and_pack();
        } else if (g == AimGroup::About) {
            about();
        } else {
            const std::size_t first_anchor = anchors.size();
            y = DrawAimRows(kit, model, view, ids, c, list, y, open_anchor, open_selected, kRowH);
            own_tips(first_anchor);
            for (const AimGroup page : pages) {
                press_row(more_h, AimGroupName(page), AimGroupValue(model, page),
                          static_cast<int>(page), list);
            }
            if (more_row) {
                if (!in_heading) {
                    kit.Line(c.x0, y, c.x1, y, 1.0f, Tok::kOutlineVariant);
                }
                press_row(more_h, kAimMore, {}, kAimMoreIndex, list);
            }
        }
        kit.ClearClip();
        DrawScrollbar(kit, view, list, area.x1, content, max_scroll, scroll, !is_rows);
    }
    DrawOpenMenu(kit, model, view, area, open_anchor, open_selected);
    DrawScopeMenu(kit, model, view, area);
    DrawModsDialog(kit, ModsDialogFor(model, view), view);
}

} // namespace FrameXr::Menu

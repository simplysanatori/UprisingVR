// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <array>
#include "frame_xr/menu/md3_fonts.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/menu.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Menu {

using namespace FrameXr::Menu;
namespace Sym = FrameXr::Menu::Icon;
using Common::FrameWay::Way;

namespace {

struct WayCard {
    Way way;
    char32_t icon;
    const char* label;
    const char* tip;
};
constexpr std::array<WayCard, 3> kCards{{
    {Way::AngelsAim, Sym::kViewInAr, "Angel's Aim",
     "First person with full 6DoF: you stand where Pit does and aim with your hand."},
    {Way::BigScreen, Sym::kAspectRatio, "Big Screen",
     "The whole game on one big floating screen in front of you."},
    {Way::Window, Sym::kTv, "Flat",
     "The game as a normal flat window, in SteamVR or on your monitor."},
}};

struct Action {
    Id id;
    char32_t icon;
};
constexpr std::array<Action, 7> kActions{{
    {Id::QuickSave, Sym::kSave},
    {Id::QuickLoad, Sym::kHistory},
    {Id::SaveState, Sym::kSaveAs},
    {Id::LoadState, Sym::kFolderOpen},
    {Id::Screenshot, Sym::kPhotoCamera},
    {Id::Restart, Sym::kRestartAlt},
    {Id::CloseGame, Sym::kClose},
}};

constexpr float kGap = 12.0f;

} // namespace

void MainPage(AppPage& page) {
    Kit& kit = page.kit;
    const Rect c{page.pane.x0 + 24.0f, page.pane.y0 + 25.0f, page.pane.x1 - 24.0f, page.pane.y1};
    // Flat is the last, and a standalone headset has none.
    const std::size_t cards = kCards.size() - (Standalone::g_on ? 1 : 0);
    const float way_w = (c.W() - kGap * static_cast<float>(cards - 1)) / static_cast<float>(cards);
    const Lock lock = page.model.locked[static_cast<std::size_t>(Id::PlayWay)];
    for (std::size_t i = 0; i < cards; i++) {
        const WayCard& card = kCards[i];
        const float x = c.x0 + static_cast<float>(i) * (way_w + kGap);
        const Rect r{x, c.y0, x + way_w, c.y0 + 52.0f};
        const bool can = lock == Lock::None || card.way == Way::Window;
        const Target t{Id::PlayWay, static_cast<int>(i)};
        Look::WayButton(kit, r, card.icon, card.label, page.model.core.way == card.way,
                        page.StateOf(t, can));
        page.Hit(r, t);
        page.Tip(t, r, card.tip, can ? Lock::None : lock);
    }
    const Rect go{c.x0, c.y0 + 72.0f, c.x1, c.y0 + 132.0f};
    kit.Button(go, ButtonStyle::Filled, Sym::kPlayArrow, LabelFor(Id::Continue),
               page.StateOf({Id::Continue}), Type::Title);
    page.Hit(go, {Id::Continue});

    // The bars' scroll ends reach over their sides.
    const float x0 = c.x0 + 4.0f, x1 = c.x1 - 4.0f, half = (x1 - x0 - kGap) * 0.5f;
    for (std::size_t i = 0; i < kActions.size(); i++) {
        const Action& a = kActions[i];
        const bool wide = i + 1 == kActions.size();
        const float x = x0 + static_cast<float>(i % 2) * (half + kGap);
        const float y = c.y0 + 145.0f + static_cast<float>(i / 2) * 64.0f;
        const Rect r{x, y, wide ? x1 : x + half, y + 56.0f};
        const bool state = a.id == Id::QuickSave || a.id == Id::QuickLoad ||
                           a.id == Id::SaveState || a.id == Id::LoadState;
        const char* const why = state ? NoStates() : nullptr;
        const bool can = !why && (a.id != Id::QuickLoad || page.model.quick_load_available);
        Look::IconBar(kit, r, a.icon, a.id == Id::CloseGame ? Look::Colour::kDanger : 0,
                      LabelFor(a.id), page.StateOf({a.id}, can));
        if (can) {
            page.Hit(r, {a.id});
        } else if (why) {
            page.Hit(r, {a.id, kLabelIndex}); // for its tooltip
            page.Tip({a.id}, r, why);
        }
    }
}

} // namespace UprisingVr::Menu

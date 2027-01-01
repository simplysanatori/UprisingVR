// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The game's own menus on one screen: every part of the bottom screen at a place of its own in the
// top screen's picture, whose background is as wide as the picture (video_core/kiu_menu.h draws
// it). A menu that isn't here, or has something up that isn't known, has both screens side by side
// in the window, and the bottom one on the wrist on the big screen.
//
// The menus are in layouts.cpp.

#pragma once

#include <memory>
#include <optional>
#include <utility>

#include "common/frame_way.h"
#include "core/frontend/framebuffer_layout.h"
#include "frame_xr/kiu_scene.h"
#include "video_core/kiu_menu.h"

namespace UprisingVr::Menus {

using Common::FrameWay::Picture;
using VideoCore::KiuMenu::Table;

/// The game's numbers of its menus (frame_xr/kiu_ui.h Menu).
enum Id : int {
    kHub = 3,
    kFloating = 120, ///< ours: what every pause has besides in Angel's Aim's view
    kFloatingCounts = 121, ///< and the Practice Range's
    kQuestions = 122,      ///< every page's
};

/// The menu's places in a picture `wide` times as wide as the game's own; null: both screens.
/// `floats`: frame_xr/kiu_scene.h Lay.
std::shared_ptr<const Table> Lay(int menu, const FrameXr::Kiu::Scene::Models& models, float wide,
                                 bool floats = false, bool dialog = false,
                                 bool anything = false);

/// Each VBlank: the test switch for making layouts (pages.cpp).
void WatchLayouts();
/// Each VBlank: the test switch that tells where the page's buttons are.
void TellPlaces();

/// Where a press at `x`, `y` of the picture touches the bottom screen (0 to 1): on the part that
/// was drawn there. `held`: it was pressed before, and stays on its part wherever it goes.
/// `id`: the part's (kiu_menu.h Part). `rests`: a press stays where it began until it is farther
/// than that from there, in the picture's pixels: a hand shakes, and the game takes a pixel for a
/// drag, which picks what the list then shows in the middle.
std::optional<std::pair<float, float>> TouchAt(float x, float y, bool held, uint32_t* id = nullptr,
                                               float rests = 0.0f);

/// Whether the window has one picture or both screens. Between a menu and what comes after it the
/// game has neither for a moment, its screens dark: it stays as it was meanwhile.
class Keeper {
public:
    static constexpr int kHoldVBlanks = 90;
    /// True: both screens. `vblank`: once a VBlank; else the picture only changed.
    bool Update(const Picture& picture, bool one_screen, bool vblank);

private:
    bool both_ = false;
    int held_ = kHoldVBlanks;
};

/// Both screens, each whole and as large as fits, as large as each other: side by side, in a tall
/// window one above the other.
Layout::FramebufferLayout BothScreens(u32 width, u32 height);

} // namespace UprisingVr::Menus

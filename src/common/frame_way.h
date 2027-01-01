// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The way the game is played, for a program that has more than one and changes between them while
// the game runs (Uprising VR: src/uprising_vr/one_screen/ways). The shared code asks here who has
// the game's camera, the aim and the 2D; the program says it in g_now. Never said, as in Azahar VR:
// every answer is what the code did before there were ways.
//
// Its own header, without settings.h: the emulation, renderer, XR and GUI threads read it.

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace Common::FrameWay {

enum class Way : uint8_t {
    None,      ///< the program has no ways
    AngelsAim, ///< in VR, in Pit's place: the headset has the camera
    BigScreen, ///< in VR, the game's picture on a floating screen
    Window,    ///< no headset: the picture is the window's
};

struct Now {
    std::atomic<Way> way{Way::None};
    /// The battle's picture, wide over high (0: the game's own). Not in Angel's Aim, whose camera
    /// has the headset's view.
    std::atomic<float> shape{0.0f};
    /// The app writes the game's reticle and turns its land camera, where Angel's Aim is off.
    std::atomic<bool> aims{false}, turns{false};
    /// The controllers' beam doesn't aim in a battle, though Direct Aim is on: the app does with
    /// something else.
    std::atomic<bool> no_beam{false};
    /// The aim has another source now: the reticle to the middle, once (the hook takes it).
    std::atomic<bool> middle{false};
    /// Save states loaded, counted; only a program with ways asks (LoadsSeen).
    std::atomic<uint32_t> loads{0};
    /// The far scenery's two pictures at the 3D slider's full, this far apart, of the picture's
    /// height (0: not known). With it a floating screen gets no more 3D than the eyes can look at:
    /// at 3D Depth 100 the far scenery is at infinity, whatever the screen's size
    /// (frame_xr/input/screen_rig.h ParallelDepth).
    std::atomic<float> far_apart{0.0f};
    /// What's on view has both eyes' pictures in its file, that far apart whatever the slider says.
    std::atomic<bool> film{false};
    /// 3D is off: one top picture is drawn, for both eyes.
    std::atomic<bool> one_eye{false};
    /// In a battle the bottom screen's parts are to be drawn in the top screen's picture
    /// (video_core/kiu_hud2.h KiuOneScreen). Not in Angel's Aim, which has places of its own.
    std::atomic<bool> one_screen{false};
    /// Angel's Aim: a menu of the game's that has no world around it is one screen too, its picture
    /// this wide over high (0: the game's two screens). The hub, a battle and its pause aren't.
    std::atomic<float> page_shape{0.0f};
};
inline Now g_now;

/// Held while the emulated console is made or taken apart: a start, the end, a save state's load.
/// Core::System::IsPoweredOn() is already true for a part of that. Another thread that reads from
/// the console holds it meanwhile and only tries to get it: the load may wait for that thread.
inline std::recursive_timed_mutex g_console;

/// Picture::page: none, the battle's pause, the pause with its display removed (the game's row, to
/// see the picture). From 0 on it is the game's own number of the menu that is up
/// (frame_xr/kiu_ui.h).
inline constexpr int kNoPage = -1, kPause = 100, kPauseAway = 101;
/// Midstage Loading, between a chapter's parts. (102: frame_xr/kiu_scene.h kPauseAsk.)
inline constexpr int kLoading = 103;

/// What the top screen's picture is now, as the game's hook sees it each VBlank (frame_xr/
/// kiu_hooks.cpp, emulation thread; any thread reads it).
struct Picture {
    bool battle = false; ///< a battle, its films with it; not its pages (the results), no menu
    float wide = 1.0f;   ///< this many times as wide as the game's own (1: a menu, a film, 5:3);
                         ///< below 1 a battle's alone: it shows more above and below
    bool parts = false;  ///< the bottom screen has nothing but the parts drawn in it (one_screen)
    int page = kNoPage;  ///< the menu or the pause that is up
    bool play = false;   ///< a battle's camera is the player's: not a cutscene of the game's
    bool film = false;   ///< a film with both eyes' pictures in its file
    bool room = false; ///< Together's practice arena or a match, from its stage's coming up to the
                       ///< next menu; in Angel's Aim too
    bool below = false; ///< a battle's picture, and nobody knows what the bottom screen has for it
                        ///< (frame_xr/kiu_hud2.h KnowsBelow): it is needed, at once
    bool operator==(const Picture&) const = default;
};
struct Hooks {
    /// At each VBlank of the game, before its hook asks any of the above: where the program
    /// changes from one way to another.
    std::atomic<void (*)()> vblank{nullptr};
    std::atomic<void (*)(Picture)> picture{nullptr}; ///< it changed
    std::atomic<void (*)(Way)> pick{nullptr};
    /// What a point of the top screen's picture, 0 to 1 from its left top, touches of the bottom
    /// one (likewise), whose parts are in it; `held`: the press goes on. False: nothing.
    std::atomic<bool (*)(float& u, float& v, bool held)> point{nullptr};
    /// Emulation thread, each time the game reads its touch screen: what it is to be told.
    std::atomic<void (*)(float& x, float& y, bool& pressed)> touch{nullptr};
    /// Emulation thread, right before that: the buttons it is to be told (HID's bits).
    std::atomic<void (*)(uint32_t& buttons)> buttons{nullptr};
    /// A setting that `vblank` goes by was changed in the menu, where the game may stand; any
    /// thread.
    std::atomic<void (*)()> changed{nullptr};
    /// Emulation thread: the console's own page for an error would be up, which has no picture
    /// here. `text`: the game's, empty for an error code. `internet`: a code, and the game was
    /// refused the internet before (RefuseInternet).
    std::atomic<void (*)(bool internet, const std::string& text)> error{nullptr};
    /// In a room with other players, or on the way into one. Any thread.
    std::atomic<bool (*)()> together{nullptr};
};
inline Hooks g_hooks;
inline std::atomic<bool> g_battle{false};
inline std::atomic<float> g_wide{1.0f};
inline std::atomic<bool> g_parts{false};
inline std::atomic<int> g_page{kNoPage};
inline std::atomic<bool> g_play{false};
inline std::atomic<bool> g_film{false};
inline std::atomic<bool> g_room{false};
inline std::atomic<bool> g_below{false};
/// The app's own menu is open: what is pressed is for it and the game gets nothing, though it may
/// run on. Never in Azahar VR, whose menu keeps its input by itself.
inline std::atomic<bool> g_menu_open{false};
/// The player wants the bottom screen shown in a battle too (a menu's row; kept for each way).
inline std::atomic<bool> g_both_screens{false};

inline Picture OnView() {
    return {g_battle.load(std::memory_order_relaxed), g_wide.load(std::memory_order_relaxed),
            g_parts.load(std::memory_order_relaxed),  g_page.load(std::memory_order_relaxed),
            g_play.load(std::memory_order_relaxed),   g_film.load(std::memory_order_relaxed),
            g_room.load(std::memory_order_relaxed),   g_below.load(std::memory_order_relaxed)};
}
inline void Publish(const Picture& p) {
    if (p == OnView()) {
        return;
    }
    g_battle.store(p.battle, std::memory_order_relaxed);
    g_wide.store(p.wide, std::memory_order_relaxed);
    g_parts.store(p.parts, std::memory_order_relaxed);
    g_page.store(p.page, std::memory_order_relaxed);
    g_play.store(p.play, std::memory_order_relaxed);
    g_film.store(p.film, std::memory_order_relaxed);
    g_room.store(p.room, std::memory_order_relaxed);
    g_below.store(p.below, std::memory_order_relaxed);
    if (const auto changed = g_hooks.picture.load(std::memory_order_acquire)) {
        changed(p);
    }
}
/// Play this way from now on (a menu's card), any thread. Nothing without ways.
inline void Pick(Way way) {
    if (const auto pick = g_hooks.pick.load(std::memory_order_acquire)) {
        pick(way);
    }
}
inline void RunVBlank() {
    if (const auto vblank = g_hooks.vblank.load(std::memory_order_acquire)) {
        vblank();
    }
}

inline bool HasWays() {
    return g_now.way.load(std::memory_order_relaxed) != Way::None;
}
/// The game is played with others now: it goes on for them, so nothing here may stop it, change its
/// speed, save it or load it, whoever asks. Never without the hook, as in Azahar VR.
inline bool Together() {
    const auto together = g_hooks.together.load(std::memory_order_acquire);
    return together && together();
}
inline std::atomic<bool> g_refused{false};
/// The game asks for the internet. With ways it is told what a console without a connection says:
/// with one it asks Nintendo's servers for things that never come, and waits for good.
inline bool RefuseInternet() {
    if (!HasWays()) {
        return false;
    }
    g_refused.store(true, std::memory_order_relaxed);
    return true;
}
inline void ShowError(const std::string& text) {
    if (const auto error = g_hooks.error.load(std::memory_order_acquire)) {
        error(g_refused.exchange(false, std::memory_order_relaxed) && text.empty(), text);
    }
}
/// Changes when a save state was loaded: what code is in the game's memory is to be looked at
/// again. Always 0 without ways.
inline uint32_t LoadsSeen() {
    return HasWays() ? g_now.loads.load(std::memory_order_relaxed) : 0u;
}
/// Not in Pit's place: on Big Screen or in the window.
inline bool OnScreen() {
    const Way way = g_now.way.load(std::memory_order_relaxed);
    return way == Way::BigScreen || way == Way::Window;
}
/// A battle that is played: no page, pause or film over it.
inline bool Plays(const Picture& picture) {
    return picture.battle && picture.play && picture.page == kNoPage;
}
/// There, and what is pressed is Pit's: a battle, no page, film or menu over it.
inline bool PlaysOnScreen() {
    return OnScreen() && Plays(OnView()) && !g_menu_open.load(std::memory_order_relaxed);
}
/// There, and nothing is aimed: a menu, a page, a pause or a film. The aiming hand's beam points
/// then, as the other one's always does.
inline bool PointsOnScreen() {
    return OnScreen() && !Plays(OnView());
}
inline float Shape() {
    return g_now.shape.load(std::memory_order_relaxed);
}
inline bool OneScreen() {
    return g_now.one_screen.load(std::memory_order_relaxed);
}
/// Angel's Aim, and a menu or How to Play's film on one screen (Now::page_shape). Its picture is
/// the big screen's then, and no screen is below, also for the moment before the menu's parts are
/// laid out (Picture::parts).
inline bool PageOnOneScreen() {
    return g_now.way.load(std::memory_order_relaxed) == Way::AngelsAim &&
           (g_page.load(std::memory_order_relaxed) != kNoPage ||
            g_film.load(std::memory_order_relaxed)) &&
           !g_below.load(std::memory_order_relaxed);
}
inline void SettingChanged() {
    if (const auto changed = g_hooks.changed.load(std::memory_order_acquire)) {
        changed();
    }
}
/// On the big screen, one screen: what of the bottom one isn't in the picture is on the wrist
/// (Screen Layout: Wrist), whatever the layout.
inline bool BottomOnWrist() {
    return OneScreen() && g_now.way.load(std::memory_order_relaxed) == Way::BigScreen;
}
/// Direct Aim without first person and without the C-Stick mod.
inline bool AimsByItself() {
    return g_now.aims.load(std::memory_order_relaxed);
}
/// Right Stick turning without first person.
inline bool TurnsByItself() {
    return g_now.turns.load(std::memory_order_relaxed);
}

} // namespace Common::FrameWay

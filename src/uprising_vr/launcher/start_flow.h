// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What the first start asks, without how it looks (start_page.h draws it): the copy from Azahar VR,
// and the game when there's none the app can play. The same for a game the app was started with
// that it can't play. On a page process of their own, the game's shaders (shaders/prepare.h). One
// thread calls it; the copy and the shaders have their own.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "uprising_vr/data/azahar_copy.h"
#include "uprising_vr/launcher/game_finder.h"

namespace UprisingVr {

/// Building the game's shaders before it's played (shaders/prepare.h).
class Preparation {
public:
    virtual ~Preparation() = default;
    virtual bool Asks() const = 0; ///< the player hasn't said yet
    virtual void Answer(bool yes) = 0;
    virtual void Start() = 0; ///< once the page is there: what it builds for is up then
    virtual int Percent() const = 0;
    virtual bool Finished() const = 0; ///< also after Stop, or when it couldn't
    /// It finishes soon, and what's built stays. `skipped`: the player pressed Skip.
    virtual void Stop(bool skipped) = 0;
    /// SteamVR quit: the app is to end.
    virtual bool Gone() const = 0;
};

class StartFlow {
public:
    enum class Page {
        Offer,
        Copying,
        NotCopied,
        HalfCopied,
        NoGame,
        Problem,
        ShaderOffer,
        Preparing,
        Done
    };
    enum class Action {
        Copy,
        StartFresh,
        Cancel,
        TryAgain,
        LookAgain,
        ChooseFile,
        Quit,
        Prepare,
        NotNow,
        Skip
    };
    struct Button {
        Action action;
        const char* label;
        bool main = false; ///< the one Enter presses
    };
    struct View {
        Page page = Page::Done;
        std::string title;
        std::vector<std::string> lines;
        std::vector<Button> buttons;
        int percent = -1; ///< a progress bar, 0 to 100; -1: none
    };
    struct Setup {
        std::string user; ///< our user folder, with a slash
        GamePlaces places;
        std::vector<Copy::AzaharVr> azahar;
        Copy::Conditions conditions;
        std::string asked{}; ///< the game the app was started with, that it can't play
        /// Why the app can't start at all: the page says it and nothing else is looked at.
        std::string problem{};
        std::string problem_line{}; ///< under it
        bool no_file_access = false; ///< a headset's, that the player has to allow in its settings
    };

    explicit StartFlow(Setup setup);
    explicit StartFlow(Preparation& shaders); ///< only their pages
    ~StartFlow();
    StartFlow(const StartFlow&) = delete;
    StartFlow& operator=(const StartFlow&) = delete;

    View Show() const;
    /// ChooseFile only asks for ChooseGame, which the page calls with what the player picked.
    void Press(Action action);
    void ChooseGame(const std::string& path);
    /// Often while Works(): looks whether the copy or the shaders have finished. True when the page
    /// changed.
    bool Poll();
    bool Works() const {
        return page == Page::Copying || page == Page::Preparing;
    }
    /// The window closes, or the app ends without that: waits until nothing uses what goes with it.
    void WindowCloses();

    /// There's something to ask. Without it the app goes straight to the game.
    bool Needed() const {
        return page != Page::Done;
    }
    bool Quit() const {
        return quit;
    }
    /// The copy that couldn't be put in place is to be taken back (Copy::Undo), once no window can
    /// write its settings over that any more.
    bool TakeBack() const {
        return take_back;
    }
    /// The page is through and the game can start.
    bool Finished() const {
        return page == Page::Done && !quit;
    }

private:
    void Next();  ///< the page after the offer
    void Look();  ///< for the game
    void Shown(); ///< the page for what was found
    void StartCopy();
    void StopCopy();

    Setup setup;
    Preparation* shaders = nullptr;
    bool started = false; ///< the shaders
    bool skipped = false; ///< they stop
    Page page = Page::Done;
    bool quit = false;
    bool again = false; ///< asked for in the menu
    bool take_back = false;
    Copy::Found found;
    FoundGame game;
    Copy::Progress progress;
    Copy::Result result = Copy::Result::Done;
    std::atomic_bool finished{false};
    std::thread copying;
};

} // namespace UprisingVr

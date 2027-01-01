// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/start_flow.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>
#include <utility>

#include <fmt/format.h>

namespace UprisingVr {

namespace {

constexpr u64 kUsaTitle = 0x0004000000030100;

/// "2.9 GB", "340 MB"; 1 MB at least.
std::string Size(u64 bytes) {
    constexpr double kMb = 1000.0 * 1000.0;
    const double mb = std::max(static_cast<double>(bytes) / kMb, 1.0);
    return mb >= 1000.0 ? fmt::format("{:.1f} GB", mb / 1000.0) : fmt::format("{:.0f} MB", mb);
}

const char* Games(const std::vector<u64>& titles) {
    if (titles.size() > 1) {
        return "European and American game";
    }
    return !titles.empty() && titles.front() == kUsaTitle ? "American game" : "European game";
}

/// What is wrong, over what to do. Drafts.
const char* TitleFor(const FoundGame& game) {
    if (!game.path.empty()) { // it can be played, only the next start couldn't find it (ChooseGame)
        return "Your Choice Can't Be Saved";
    }
    if (game.message == kNoGameMessage) {
        return "Choose Your Game";
    }
    switch (game.game.check) {
    case GameCheck::OtherGame:
        return "This Isn't Kid Icarus: Uprising";
    case GameCheck::OtherVersion:
        return "This Version Can't Be Played";
    case GameCheck::FirstUsa:
        return "The First American Version Can't Be Played";
    case GameCheck::Encrypted:
        return "This Copy Is Encrypted";
    case GameCheck::NeedsInstall:
        return "A .cia File Can't Be Played";
    case GameCheck::Damaged:
        return "This Copy Can't Be Read";
    case GameCheck::Missing:
    case GameCheck::Usable:
        break;
    }
    return "Your Game Isn't Where It Was";
}

std::string Why(Copy::Result result, const Copy::Progress& progress) {
    switch (result) {
    case Copy::Result::AzaharIsOpen:
        return "Azahar VR is open. Close it first.";
    case Copy::Result::NoSpace:
        return fmt::format("There isn't enough space. The copy needs {} free.",
                           Size(progress.needed));
    case Copy::Result::CantRead:
        return "Azahar VR's files couldn't be read.";
    case Copy::Result::Changed:
        return "Azahar VR's files changed during the copy.";
    case Copy::Result::CantWrite:
    case Copy::Result::Done:
    case Copy::Result::Cancelled:
        break;
    }
    return "The copy couldn't be written.";
}

} // namespace

StartFlow::StartFlow(Setup setup_) : setup{std::move(setup_)} {
    if (!setup.problem.empty()) {
        page = Page::Problem;
        return;
    }
    again = Copy::ReadAnswer(setup.user) == Copy::Answer::Again;
    if (Copy::Unfinished(setup.user)) { // whatever game was asked for: none runs on half a copy
        page = Page::HalfCopied;
        return;
    }
    if (!setup.asked.empty()) { // another one the app can play isn't what was asked for
        game = FindGame(setup.asked, setup.places);
        Shown();
        return;
    }
    if (Copy::Asks(Copy::ReadAnswer(setup.user))) {
        found = Copy::Find(setup.azahar);
    }
    if (found.Any()) {
        page = Page::Offer;
    } else {
        Next();
    }
}

StartFlow::StartFlow(Preparation& shaders_) : shaders{&shaders_} {
    page = shaders->Asks() ? Page::ShaderOffer : Page::Preparing;
}

StartFlow::~StartFlow() {
    StopCopy();
}

void StartFlow::WindowCloses() {
    if (page != Page::Preparing) {
        return;
    }
    shaders->Stop(false);
    while (!shaders->Finished()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void StartFlow::Look() {
    if (setup.asked.empty()) {
        game = FindGame("", setup.places);
        return;
    }
    game = FindGame(setup.asked, setup.places);
    if (game.path.empty()) { // another one if it can be played, else the page is about this one
        if (FoundGame other = FindGame("", setup.places); !other.path.empty()) {
            game = std::move(other);
        }
    }
    if (!game.path.empty()) { // where the start looks first
        WriteSavedPath(setup.places.saved, game.path);
    }
}

void StartFlow::Next() {
    Look();
    Shown();
}

void StartFlow::Shown() {
    page = game.path.empty() ? Page::NoGame : Page::Done;
    if (page == Page::NoGame && !setup.places.folder.empty()) {
        std::error_code ec; // so the player finds it
        std::filesystem::create_directories(setup.places.folder, ec);
    }
}

void StartFlow::StartCopy() {
    StopCopy();
    progress.done = 0;
    progress.total = 0;
    progress.cancel = false;
    finished = false;
    page = Page::Copying;
    copying = std::thread([this] {
        result = Copy::Make(found, setup.user, progress, setup.conditions);
        finished = true;
    });
}

void StartFlow::StopCopy() {
    if (copying.joinable()) {
        progress.cancel = true;
        copying.join();
    }
}

bool StartFlow::Poll() {
    if (page == Page::Preparing) {
        if (!started) { // the page is there
            started = true;
            shaders->Start();
        }
        if (shaders->Gone()) {
            quit = true;
            shaders->Stop(false);
        }
        if (!shaders->Finished()) {
            return false;
        }
        page = Page::Done;
        return true;
    }
    if (page != Page::Copying || !finished) {
        return false;
    }
    copying.join();
    if (result == Copy::Result::Done) {
        Next(); // the copy goes in place when the game starts (Copy::Finish)
    } else {
        page = result == Copy::Result::Cancelled ? Page::Offer : Page::NotCopied;
    }
    return true;
}

void StartFlow::Press(Action action) {
    switch (action) {
    case Action::Copy:
    case Action::TryAgain:
        if (page == Page::HalfCopied) { // Copy::Finish again, once this window is closed
            page = Page::Done;
        }
        if (page == Page::Offer || page == Page::NotCopied) {
            StartCopy();
        }
        break;
    case Action::StartFresh:
        if (page == Page::HalfCopied) {
            take_back = true;
            page = Page::Done;
        }
        if (page == Page::Offer || page == Page::NotCopied) {
            Copy::WriteAnswer(setup.user, Copy::Answer::Fresh);
            Next();
        }
        break;
    case Action::Cancel:
        progress.cancel = true; // Poll sees the end
        break;
    case Action::LookAgain:
        if (page == Page::NoGame) {
            Next();
        }
        break;
    case Action::Quit:
        StopCopy();
        quit = true;
        page = Page::Done;
        break;
    case Action::Prepare:
        if (page == Page::ShaderOffer) {
            shaders->Answer(true);
            page = Page::Preparing;
        }
        break;
    case Action::NotNow:
        if (page == Page::ShaderOffer) {
            shaders->Answer(false);
            page = Page::Done;
        }
        break;
    case Action::Skip:
        if (page == Page::Preparing) {
            skipped = true; // Poll sees the end
            shaders->Stop(true);
        }
        break;
    case Action::ChooseFile:
        break;
    }
}

void StartFlow::ChooseGame(const std::string& path) {
    if (page != Page::NoGame || path.empty()) {
        return;
    }
    FoundGame chosen = FindGame(path, setup.places);
    if (!chosen.path.empty() && WriteSavedPath(setup.places.saved, chosen.path)) {
        page = Page::Done;
        return;
    }
    game = std::move(chosen);
}

StartFlow::View StartFlow::Show() const {
    View view{.page = page};
    const auto offer = [&] {
        using Copy::Kind;
        if (found.Has(Kind::Save)) {
            view.lines.push_back(fmt::format("Save data: {}", Games(found.Titles(Kind::Save))));
        }
        if (found.Has(Kind::Settings)) {
            view.lines.emplace_back("Settings and controls");
        }
        if (found.Has(Kind::States)) {
            view.lines.emplace_back("Save states");
        }
        if (found.Has(Kind::Textures)) {
            view.lines.push_back(
                fmt::format("Texture packs: {}", Size(found.Bytes(Kind::Textures))));
        }
        if (found.Has(Kind::Mods)) {
            view.lines.emplace_back("Mods and cheats");
        }
    };
    switch (page) {
    case Page::Offer:
        view.title = "Copy from Azahar VR?";
        offer();
        if (found.states_left > 0) {
            view.lines.emplace_back("Save states from other versions stay there.");
        }
        if (again) {
            view.lines.emplace_back("What you have here goes to a backup.");
        }
        view.buttons = {{Action::Copy, "Copy", true},
                        {Action::StartFresh, again ? "Don't Copy" : "Start Fresh"}};
        break;
    case Page::Copying:
        view.percent = progress.Percent();
        view.title = fmt::format("Copying · {}%", view.percent);
        view.buttons = {{Action::Cancel, "Cancel"}};
        break;
    case Page::NotCopied:
        view.title = "Nothing Was Copied";
        view.lines = {Why(result, progress)};
        view.buttons = {{Action::TryAgain, "Try Again", true},
                        {Action::StartFresh, again ? "Don't Copy" : "Start Fresh"}};
        break;
    case Page::HalfCopied:
        view.title = "The Copy Isn't Finished";
        view.lines = {
            "Some of Azahar VR's files couldn't be put in place. The drive may be full, or "
            "a folder can't be written to.",
            fmt::format("{} takes out what was copied and puts back what you had here. "
                        "Azahar VR keeps everything.",
                        again ? "Don't Copy" : "Start Fresh")};
        view.buttons = {{Action::TryAgain, "Try Again", true},
                        {Action::StartFresh, again ? "Don't Copy" : "Start Fresh"},
                        {Action::Quit, "Quit"}};
        break;
    case Page::NoGame: {
        view.title = TitleFor(game);
        const std::string& about = game.path.empty() ? game.wrong : game.path;
        if (const auto file = std::filesystem::path(about).filename().string(); !file.empty()) {
            view.lines.push_back(file);
        }
        view.buttons = {{Action::LookAgain, "Look Again", true},
                        {Action::ChooseFile, "Choose File"},
                        {Action::Quit, "Quit"}};
        if (!game.path.empty()) {
            view.lines.push_back(fmt::format(
                "The drive may be full, or a folder can't be written to. Or put the game in {} and "
                "look again.",
                setup.places.told));
            break;
        }
        if (setup.no_file_access) { // else it would have been found, or could be put there
            view.title = "File Access Is Off"; // Azahar VR's words for it
            view.lines = {"Allow file access for Uprising VR in the headset's settings, then start "
                          "it again. Until then, games and saves are in the app's own folder."};
            break;
        }
        view.lines.emplace_back("You need the European game or the American one (Rev\u00A01), "
                                "decrypted, as a .3ds, .cci or .cxi file.");
        view.lines.push_back(
            fmt::format("Put it in {} and look again, or choose the file.", setup.places.told));
        break;
    }
    case Page::ShaderOffer:
        view.title = "Prepare Shaders?";
        view.lines = {"Prepares the game's shaders before you play. Recommended for smoother "
                      "gameplay on standalone."};
        view.buttons = {{Action::Prepare, "Prepare", true}, {Action::NotNow, "Not Now"}};
        break;
    case Page::Preparing:
        view.percent = shaders->Percent();
        view.title = fmt::format("Preparing Shaders · {}%", view.percent);
        if (!skipped) {
            view.buttons = {{Action::Skip, "Skip"}};
        }
        break;
    case Page::Problem:
        view.title = setup.problem;
        view.lines = {setup.problem_line};
        view.buttons = {{Action::Quit, "Quit", true}};
        break;
    case Page::Done:
        break;
    }
    return view;
}

} // namespace UprisingVr

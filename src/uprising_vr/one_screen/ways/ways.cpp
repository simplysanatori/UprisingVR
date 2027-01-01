// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <filesystem>
#include <utility>
#include "common/file_util.h"
#include "common/logging/log.h"
#include "uprising_vr/one_screen/ways/ways.h"

namespace UprisingVr::Ways {

Way WayOf(const State& state) {
    if (!state.vr) {
        return Way::Window;
    }
    switch (state.immersive_mode) {
    case 0:
        return Way::BigScreen;
    case 4:
        return Way::AngelsAim;
    default:
        return Way::None;
    }
}

Policy PolicyOf(Way way) {
    switch (way) {
    case Way::BigScreen: // the controller's beam finds its point on the screen, else as the window
    case Way::Window:    // the mouse, a gamepad (aim/)
        return {.aims = true, .turns = true};
    case Way::AngelsAim: // first person asks for its own
    case Way::None:
        break;
    }
    return {};
}

Rest::Do Rest::Update(bool room, Way way) {
    if (room && way == Way::AngelsAim) {
        rests_ = true;
        return Do::Begin;
    }
    // In the window it goes on: what VR shows next is still his.
    return !room && Drop() ? Do::End : Do::Nothing;
}

bool Rest::Drop() {
    return std::exchange(rests_, false);
}

void Keeper::Open(std::string file) {
    std::scoped_lock lock{mutex_};
    file_ = std::move(file);
    store_ = saved_ = {};
    now_ = Way::None;
    run_ = stopped_ = read_run_ = 0;
    std::string text;
    if (FileUtil::Exists(file_) && FileUtil::ReadFileToString(true, file_, text) != 0) {
        if (auto read = Read(text)) {
            store_ = saved_ = std::move(*read);
        }
    }
}

Change Keeper::Update(Way way, uint32_t run) {
    std::scoped_lock lock{mutex_};
    const bool new_run = run != run_;
    if (way == Way::None || run == stopped_ || (way == now_ && !new_run)) {
        // A mode that isn't offered: the values stay the last way's.
        return Change::None;
    }
    if (now_ != Way::None && !new_run) {
        store_.ways[now_] = Current(); // changed since the last look
    } else if (store_.ways.empty()) {
        // The first time: what is set is meant for Angel's Aim, as the presets are.
        store_.ways[Way::AngelsAim] = Current();
    } else if (now_ == Way::None) {
        FillAngelsAimLocked();
    }
    Values values = Defaults(way); // a setting the file doesn't have yet
    if (const auto it = store_.ways.find(way); it != store_.ways.end()) {
        for (const auto& [key, value] : it->second) {
            values.insert_or_assign(key, value);
        }
    }
    if (new_run && read_run_ == run) {
        for (const auto& [key, value] : Current()) {
            if (const auto it = read_.find(key); it != read_.end() && it->second != value) {
                values.insert_or_assign(key, value);
            }
        }
    }
    run_ = run;
    const Way from = now_;
    const int changed = Apply(values);
    now_ = way;
    store_.last = way;
    store_.ways[way] = Current();
    SaveLocked();
    LOG_INFO(Frontend, "ways: {} -> {}, {} settings changed", Name(from), Name(way), changed);
    return new_run || from == Way::None ? Change::Start : Change::Way;
}

void Keeper::FillAngelsAimLocked() {
    const auto aim = store_.ways.find(Way::AngelsAim);
    if (aim == store_.ways.end()) {
        return;
    }
    const auto last = store_.ways.find(store_.last);
    for (const auto& [key, value] : Current()) {
        // The last way has a value of its own: what is set now is that one's.
        const bool others = store_.last != Way::AngelsAim && last != store_.ways.end() &&
                            last->second.contains(key);
        if (!others) {
            aim->second.try_emplace(key, value);
        }
    }
}

void Keeper::Capture(uint32_t run) {
    std::scoped_lock lock{mutex_};
    CaptureLocked(run);
}

void Keeper::Stop(uint32_t run) {
    std::scoped_lock lock{mutex_};
    CaptureLocked(run);
    stopped_ = run;
}

void Keeper::CaptureLocked(uint32_t run) {
    if (run == stopped_) {
        return;
    }
    if (run != run_) {
        if (run != read_run_) {
            read_ = Current();
            read_run_ = run;
        }
        return;
    }
    if (now_ == Way::None) {
        return;
    }
    store_.ways[now_] = Current();
    SaveLocked();
}

void Keeper::SaveLocked() {
    if (file_.empty() || store_ == saved_) {
        return;
    }
    // Whole or not at all: a crash in between leaves the old one.
    const std::string next = file_ + ".new";
    const std::string text = Write(store_);
    std::error_code error;
    if (FileUtil::CreateFullPath(file_) &&
        FileUtil::WriteStringToFile(true, next, text) == text.size()) {
        std::filesystem::rename(next, file_, error);
        if (!error) {
            saved_ = store_;
            return;
        }
    }
    LOG_ERROR(Frontend, "ways: can't write {}", file_);
    saved_ = store_; // not again until something changes
}

Way Keeper::Now() const {
    std::scoped_lock lock{mutex_};
    return now_;
}

Store Keeper::Copy() const {
    std::scoped_lock lock{mutex_};
    return store_;
}

} // namespace UprisingVr::Ways

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The code of game_code.h in one running game: put there, taken back, and left alone where the
// game's own isn't there (a code mod). Pure (tests/refresh.cpp); app.cpp has the game's memory.

#pragma once

#include <optional>
#include <utility>
#include "uprising_vr/refresh/game_code.h"

namespace UprisingVr::Refresh {

/// The game's memory.
class Words {
public:
    virtual ~Words() = default;
    virtual uint32_t Read(uint32_t address) const = 0;
    /// `code`: an instruction, what was made of the one before is out of date.
    virtual void Write(uint32_t address, uint32_t value, bool code) = 0;
};

/// Which of the game's runs, and since which loaded state.
struct Run {
    uint32_t process = 0;
    uint32_t start = 0; ///< a Restart has the same process id as the run before
    uint32_t loads = 0;
    bool usa = false;
    bool operator==(const Run&) const = default;
};

class Patch {
public:
    /// Before a VBlank's turn: whether what is there can be changed. Another run or state than the
    /// last time: its code is looked at again, and nothing is known of what is in it.
    bool Look(const Words& words, const Run& run) {
        if (run_ == run) {
            return !strange_;
        }
        if (!run_ || run_->usa != run.usa) {
            code_ = MakeCode(run.usa);
        }
        run_ = run;
        ticks_.reset();
        strange_.reset();
        for (const Branch& b : code_.branches) {
            const uint32_t word = words.Read(b.address);
            if (word != b.game && !IntoCave(b.address, word)) {
                strange_ = Word{b.address, word};
                break;
            }
        }
        return !strange_;
    }
    /// The place that isn't the game's own, as far as looked.
    const std::optional<Word>& Strange() const {
        return strange_;
    }
    /// The updates of the game since the last time.
    int Updates(const Words& words) {
        const uint32_t now = words.Read(kCave + 4 * kUpdates);
        return static_cast<int>(now - std::exchange(updates_, now));
    }
    /// `ticks` from one VBlank to the next; 0: the console's (`console`), with the game's own code.
    /// Whether that is another rate than before.
    bool Set(Words& words, uint32_t ticks, uint32_t console) {
        if (!run_ || strange_ || ticks_ == ticks) {
            return false;
        }
        const auto write = [&](uint32_t at, uint32_t value, bool code) {
            if (words.Read(at) == value) {
                return false;
            }
            words.Write(at, value, code);
            return true;
        };
        const Word& last = code_.stubs.back();
        if (ticks != 0 || words.Read(last.address) == last.value) {
            bool made = false;
            for (const Word& w : code_.stubs) {
                made |= write(w.address, w.value, true);
            }
            for (const Word& w : DataFor(
                     ticks != 0 ? static_cast<float>(ticks) / static_cast<float>(console) : 1.0f)) {
                write(w.address, w.value, false);
            }
            if (made || ticks == 0) { // at 60 the gate is open for a thread still in a stub
                for (const Word& w : FirstData()) {
                    write(w.address, w.value, false);
                }
            }
        }
        for (const Branch& b : code_.branches) {
            write(b.address, ticks != 0 ? b.ours : b.game, true);
        }
        const bool news = ticks_ || ticks != 0;
        ticks_ = ticks;
        return news;
    }

private:
    Code code_;
    std::optional<Run> run_;
    std::optional<Word> strange_;
    std::optional<uint32_t> ticks_; ///< none: not known
    uint32_t updates_ = 0;
};

} // namespace UprisingVr::Refresh

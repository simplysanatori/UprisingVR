// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// The copy from Azahar VR, in two steps, because a running program has its settings and the game
// its save:
//   Make()    reads Azahar VR's folder and puts everything into a folder of its own in ours
//             (user/.azahar-copy). Nothing that's in use changes. The plan is written last: with no
//             plan the folder is a copy that was cut off, and goes.
//   Finish()  at the next start, before anything reads the user folder: what's in our place goes to
//             user/backups/<name>, the copy is renamed to it. Cut off, it goes on where it was.
//   Undo()    puts back what was there, when Finish() can't get through and the player wants on.
// Azahar VR's folder is only ever read. A texture pack's files get a second name on the same disk
// (a hard link) where they can't be cloned: the pack is about 3 GB and the Frame has little room.
// Neither app writes into a pack's pictures, they only replace them; what is written in place (a
// pack.json, the textures a mod put into a pack) is copied.
//
// On a standalone headset the packs, and the links to those in use, are not in the user folder but
// where common/folder_link.h says. The copy and the backup are beside them there, because every
// step is a rename.

#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "common/common_types.h"

namespace UprisingVr::Copy {

/// One Azahar VR's folders, each with a slash at its end.
struct AzaharVr {
    std::string data;   ///< the user folder
    std::string config; ///< qt-config.ini, custom/
    std::string sdmc;   ///< its SD card, elsewhere when the player moved it
    std::string packs{}; ///< where texture-packs/ is, when not in the user folder's load/ alone
};
/// The Steam Frame's (steam-frame/azaharframe.sh) and the one a PC has; a standalone headset's
/// (standalone.h). Not whether they're there.
std::vector<AzaharVr> DefaultAzaharVr();

enum class Kind { Save, Settings, States, Textures, Mods, Shaders };

struct Item {
    enum class How {
        Replace,    ///< ours goes to the backup
        Keep,       ///< ours stays, if there is one (a pack)
        MergeIni,   ///< settings into ours (settings_part.h), which is backed up
        MergeLines, ///< lines into ours, which is backed up
        Remove,     ///< ours only goes to the backup, nothing comes in its place
    };
    Kind kind{};
    How how{};
    u64 title = 0;
    std::string to;   ///< under our user folder
    std::string from; ///< a file or folder of Azahar VR's; "" with `text` or `link`
    std::string text; ///< a file's content, made from Azahar VR's
    std::string link; ///< a link to this folder under our user folder
    std::vector<std::string> own_files; ///< a pack's subfolders that are never hard linked
    bool pack = false;
};

struct Found {
    AzaharVr azahar;
    std::vector<Item> items;
    int states_left = 0; ///< save states another version made: they stay where they are
    u64 bytes = 0;       ///< of all files

    bool Has(Kind kind) const;
    u64 Bytes(Kind kind) const;
    std::vector<u64> Titles(Kind kind) const;
    /// Something of this game's. The settings for every game alone are no reason to ask.
    bool Any() const {
        return !items.empty();
    }
};

/// What the Azahar VR played last has of the European game and USA Rev 1. Only reads.
Found Find(const std::vector<AzaharVr>& places);
/// Azahar VR runs on this folder now: its save may be half written.
bool IsOpen(const AzaharVr& azahar);

enum class Result {
    Done,
    Cancelled,
    AzaharIsOpen,
    NoSpace,
    CantRead,
    CantWrite,
    Changed, ///< a file changed while it was read
};

struct Progress {
    std::atomic<u64> done{0};
    std::atomic<u64> total{0};
    std::atomic_bool cancel{false};
    std::atomic<u64> needed{0}; ///< with NoSpace: free space that's needed, in bytes
    int Percent() const;
};

/// For tests: links and clones off, the free space, Azahar VR open or not.
struct Conditions {
    bool cheap = true;
    std::function<u64(const std::string& folder)> free_space;
    std::function<bool(const AzaharVr&)> open = IsOpen;
};

/// Blocking, for a thread. `user`: our user folder, with a slash. After anything but Done our
/// folder is as it was.
Result Make(const Found& found, const std::string& user, Progress& progress,
            const Conditions& conditions = {});

enum class Finished { Nothing, Copied, Failed };
/// Before anything opens the user folder. With Failed the folder is half the old and half the new
/// one: no game may start on it, and Finish again goes on with the rest. A save or save state
/// written after Make stays, Azahar VR's older one doesn't go over it.
Finished Finish(const std::string& user);
/// Finish has failed, or was never run since Make.
bool Unfinished(const std::string& user);
/// Takes back what Finish did so far; the answer is Fresh then. With Failed, Finish and this go on
/// taking it back.
Finished Undo(const std::string& user);

/// Whether to ask at the start: once, until the player answered or a row in the menu asks again.
enum class Answer { None, Copied, Fresh, Again };
Answer ReadAnswer(const std::string& user);
bool WriteAnswer(const std::string& user, Answer answer);
inline bool Asks(Answer answer) {
    return answer == Answer::None || answer == Answer::Again;
}

/// For the menu: the next start asks again, and copies before the game runs. False when it
/// couldn't be written.
inline bool AskAtNextStart(const std::string& user) {
    return WriteAnswer(user, Answer::Again);
}

} // namespace UprisingVr::Copy

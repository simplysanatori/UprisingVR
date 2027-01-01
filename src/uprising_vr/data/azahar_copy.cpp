// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/data/azahar_copy.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <system_error>

#include <fmt/chrono.h>
#include <fmt/format.h>

#ifdef _WIN32
#include <windows.h>

#include <tlhelp32.h> // after windows.h
#else
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include "common/atomic_file.h"
#include "common/common_paths.h"
#include "common/file_util.h"
#include "common/folder_link.h"
#include "common/scope_exit.h"
#include "core/custom_tex/layers.h"
#include "core/custom_tex/packs.h"
#include "core/file_sys/archive_extsavedata.h"
#include "core/savestate.h"
#include "frame_xr/input/kiu_turn.h"
#include "uprising_vr/data/settings_part.h"
#include "uprising_vr/launcher/azahar_config.h"
#include "uprising_vr/platform.h"
#include "uprising_vr/standalone.h"

namespace UprisingVr::Copy {

namespace fs = std::filesystem;

namespace {

constexpr const char* kFolder = ".azahar-copy/";
constexpr const char* kPlan = "plan.txt";
constexpr const char* kUndo = "undo.txt"; ///< the plan's name once it's taken back
constexpr std::string_view kNew = ".new"; ///< beside a line's file: its place was empty
constexpr std::string_view kPlanStart = "uprising-vr copy 1";
constexpr const char* kAnswer = "config/azahar-copy.txt";
constexpr const char* kQtConfig = "qt-config.ini";
constexpr u64 kReserve = 256ull << 20; ///< stays free: the game's own files, the log

/// An item's place on a standalone headset: the link to the pack in use (Common::FS::TextureLink).
constexpr std::string_view kLinks = "texture-links/";
constexpr std::string_view kPacks = LOAD_DIR "/texture-packs/";

struct HowName {
    Item::How how;
    std::string_view name;
};
constexpr std::array kHowNames{
    HowName{Item::How::Replace, "replace"},    HowName{Item::How::Keep, "keep"},
    HowName{Item::How::MergeIni, "merge-ini"}, HowName{Item::How::MergeLines, "merge-lines"},
    HowName{Item::How::Remove, "remove"},
};

/// Nothing when it isn't there or can't be read.
std::optional<std::string> ReadWhole(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::string text;
    std::array<char, 4096> part;
    while (in.read(part.data(), part.size()) || in.gcount() > 0) {
        text.append(part.data(), static_cast<std::size_t>(in.gcount()));
    }
    return in.bad() ? std::nullopt : std::optional{std::move(text)};
}

std::string ReadText(const fs::path& path) {
    return ReadWhole(path).value_or("");
}

bool Lexists(const fs::path& path) {
    std::error_code ec;
    return fs::exists(fs::symlink_status(path, ec));
}

bool IsFolder(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec);
}

/// The plan has a line per item, so a name with a line break or a tab can't be in it.
bool PlainName(std::string_view name) {
    return std::ranges::none_of(name, [](char c) { return static_cast<u8>(c) < 0x20; });
}

/// Where a place under our user folder is: in the folder `base`, which has the copy and the backup
/// of it too.
struct Root {
    std::string base; ///< with a slash
    std::string to;
};
std::string PacksBase(const std::string& user) {
    // As the app finds them: PackRoot + "/texture-packs".
    const fs::path load = user + LOAD_DIR;
    const fs::path root = Common::FS::PackRoot(load);
    return root == load ? std::string{} : root.generic_string() + "/";
}
std::string LinksBase() {
    const fs::path links = Common::FS::TextureLinks();
    return links.empty() ? std::string{} : links.parent_path().generic_string() + "/";
}
Root RootOf(const std::string& user, std::string_view to) {
    if (to.starts_with(kPacks)) {
        if (std::string base = PacksBase(user); !base.empty()) {
            return {std::move(base), std::string{to.substr(sizeof(LOAD_DIR))}};
        }
    }
    if (to.starts_with(kLinks)) {
        if (std::string base = LinksBase(); !base.empty()) {
            return {std::move(base), fs::path(Common::FS::TextureLinks()).filename().string() +
                                         "/" + std::string{to.substr(kLinks.size())}};
        }
    }
    return {user, std::string{to}};
}
/// Each of them once, the user folder last: what's there says whether there's a copy.
std::vector<std::string> Bases(const std::string& user) {
    std::vector<std::string> bases;
    for (std::string base : {PacksBase(user), LinksBase(), user}) {
        if (!base.empty() && std::ranges::find(bases, base) == bases.end()) {
            bases.push_back(std::move(base));
        }
    }
    return bases;
}
void RemoveCopies(const std::string& user, std::error_code& ec) {
    for (const std::string& base : Bases(user)) {
        fs::remove_all(base + kFolder, ec);
    }
}

/// The names in a folder, sorted; none when it isn't there.
std::vector<std::string> Names(const fs::path& folder) {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it{folder, ec}, end; !ec && it != end; it.increment(ec)) {
        names.push_back(it->path().filename().string());
    }
    std::ranges::sort(names);
    return names;
}

struct File {
    fs::path from;
    fs::path to; ///< under the item's place; empty for the item itself
    u64 size = 0;
    fs::file_time_type time{};
    bool folder = false;
};

/// Every file and folder of `from`, a link as what it points at. False when one can't be read.
/// `above`: the real folders this one is in.
bool Walk(const fs::path& from, const fs::path& to, std::set<fs::path>& above,
          std::vector<File>& files) {
    std::error_code ec;
    const fs::file_status status = fs::status(from, ec);
    if (ec || !fs::exists(status)) {
        return Common::FS::IsLink(from, ec); // a link to nothing: left out
    }
    if (fs::is_regular_file(status)) {
        File file{from, to, 0, {}, false};
        file.size = static_cast<u64>(fs::file_size(from, ec));
        if (ec) {
            return false;
        }
        file.time = fs::last_write_time(from, ec);
        files.push_back(std::move(file));
        return !ec;
    }
    if (!fs::is_directory(status)) {
        return true;
    }
    const fs::path real = fs::canonical(from, ec);
    if (ec) {
        return false;
    }
    if (!above.insert(real).second) {
        return true; // a link back to a folder this one is in
    }
    files.push_back({from, to, 0, {}, true});
    fs::directory_iterator it{from, ec};
    bool ok = !ec;
    for (; ok && it != fs::directory_iterator{}; it.increment(ec)) {
        ok = Walk(it->path(), to / it->path().filename(), above, files);
        if (ec) {
            ok = false;
        }
    }
    above.erase(real);
    return ok && !ec;
}

u64 SizeOf(const fs::path& from) {
    std::set<fs::path> above;
    std::vector<File> files;
    Walk(from, {}, above, files);
    u64 bytes = 0;
    for (const File& file : files) {
        bytes += file.size;
    }
    return bytes;
}

std::string Title(u64 title) {
    return CustomTex::TitleFolder(title);
}

/// Where a game's save is, and its extra data (whose number its header has: 0x302 and 0x301).
std::array<std::string, 2> SavePlaces(u64 title) {
    const std::string extra = FileSys::GetExtDataPathFromId("", title >> 8 & 0xFFFFFF);
    return {fmt::format("Nintendo 3DS/{}/{}/title/{:08x}/{:08x}/data", SYSTEM_ID, SDCARD_ID,
                        static_cast<u32>(title >> 32), static_cast<u32>(title)),
            extra.substr(0, extra.size() - 1)};
}

/// The file written last in there (or the file itself); nothing without one.
std::optional<fs::file_time_type> LastWritten(const fs::path& place) {
    std::optional<fs::file_time_type> newest;
    const auto look = [&](const fs::path& path) {
        std::error_code ec;
        if (!fs::is_regular_file(path, ec)) {
            return;
        }
        const auto time = fs::last_write_time(path, ec);
        if (!ec && (!newest || time > *newest)) {
            newest = time;
        }
    };
    look(place);
    std::error_code ec;
    for (fs::recursive_directory_iterator it{place, ec}, end; !ec && it != end; it.increment(ec)) {
        look(it->path());
    }
    return newest;
}

struct Finder {
    const AzaharVr& azahar;
    Found& found;

    void Add(Item item) {
        if (!PlainName(item.to) || !PlainName(item.link)) {
            return;
        }
        found.items.push_back(std::move(item));
    }

    /// The file or folder, when it's there and not empty.
    void AddPath(Kind kind, u64 title, const fs::path& from, const std::string& to,
                 Item::How how = Item::How::Replace) {
        std::error_code ec;
        if (!fs::exists(from, ec) || (IsFolder(from) && fs::is_empty(from, ec))) {
            return;
        }
        Add({.kind = kind, .how = how, .title = title, .to = to, .from = from.string()});
    }

    void Save(u64 title) {
        for (const std::string& place : SavePlaces(title)) {
            AddPath(Kind::Save, title, azahar.sdmc + place, SDMC_DIR "/" + place);
        }
    }

    void States(u64 title) {
        for (const std::string& name : Names(azahar.data + STATES_DIR)) {
            if (!name.starts_with(Title(title) + ".") || !name.ends_with(".cst")) {
                continue;
            }
            const std::string from = azahar.data + STATES_DIR "/" + name;
            // The same check a load makes: only the build that made it loads it without asking.
            // Azahar VR's folders are still in the copy, the load makes them ours
            // (common/state_paths.h). The save and the mods it goes with are copied too.
            const auto info = Core::GetSaveStateInfoAt(from, title);
            if (info.slot != 0) {
                continue; // no state of this game's
            }
            if (info.status != Core::SaveStateInfo::ValidationStatus::OK) {
                ++found.states_left;
                continue;
            }
            AddPath(Kind::States, title, from, STATES_DIR "/" + name);
        }
    }

    void Mods(u64 title, std::vector<std::string>& ids) {
        const std::string library = LOAD_DIR "/mod-library/" + Title(title);
        const std::string mods = LOAD_DIR "/mods/" + Title(title);
        ids = Names(azahar.data + library);
        AddPath(Kind::Mods, title, azahar.data + library, library);
        AddPath(Kind::Mods, title, azahar.data + mods, mods);
        const std::string cheats = CHEATS_DIR "/" + Title(title) + ".txt";
        AddPath(Kind::Mods, title, azahar.data + cheats, cheats);
    }

    void Textures(u64 title, const std::vector<std::string>& mod_ids) {
        const std::string packs = LOAD_DIR "/texture-packs/" + Title(title) + "/";
        const std::string load = LOAD_DIR "/textures/" + Title(title);
        std::map<std::string, std::string> names; // the pack's real folder, its name with us
        const auto add = [&](const fs::path& folder) -> std::string {
            std::error_code ec;
            const std::string real = fs::canonical(folder, ec).string();
            if (ec || !IsFolder(real) || fs::is_empty(real, ec)) {
                return {};
            }
            if (const auto it = names.find(real); it != names.end()) {
                return it->second;
            }
            const std::string base = folder.filename().string();
            std::string name = base;
            const auto taken = [&] {
                return std::ranges::any_of(names,
                                           [&](const auto& pack) { return pack.second == name; });
            };
            for (int n = 2; taken(); ++n) {
                name = fmt::format("{} ({})", base, n);
            }
            if (!PlainName(name)) {
                return {};
            }
            names.emplace(real, name);
            Add({.kind = Kind::Textures,
                 .how = Item::How::Keep,
                 .title = title,
                 .to = packs + name,
                 .from = real,
                 .own_files = mod_ids,
                 .pack = true});
            return name;
        };
        std::vector<std::string> libraries{azahar.data + packs};
        if (!azahar.packs.empty()) { // the newer place first
            libraries.insert(libraries.begin(),
                             azahar.packs + "texture-packs/" + Title(title) + "/");
        }
        for (const std::string& library : libraries) {
            for (const std::string& name : Names(library)) {
                if (!name.starts_with('.') && IsFolder(library + name)) { // not an update
                    add(library + name);
                }
            }
        }
        // The packs that are on: a link to one, and a list when there's more than one.
        const std::string from = azahar.data + load;
        std::error_code ec;
        if (Common::FS::IsLink(from, ec)) { // a junction on Windows
            const fs::path real = fs::canonical(from, ec);
            if (const std::string name = ec ? std::string{} : add(real); !name.empty()) {
                Add({.kind = Kind::Textures,
                     .how = Item::How::Replace,
                     .title = title,
                     .to = load,
                     .link = packs + name});
            }
        } else {
            const auto inside = Names(from);
            const bool only_mods = std::ranges::all_of(inside, [&](const std::string& name) {
                return std::ranges::find(mod_ids, name) != mod_ids.end();
            });
            AddPath(only_mods ? Kind::Mods : Kind::Textures, title, from, load);
            if (!inside.empty() && !Common::FS::TextureLinks().empty()) { // a link goes before it
                Add({.kind = Kind::Textures,
                     .how = Item::How::Remove,
                     .title = title,
                     .to = std::string{kLinks} + Title(title)});
            }
        }
        namespace Layers = CustomTex::Layers;
        for (const std::string& library : libraries) {
            const auto saved = Layers::ReadSavedAt(library + Layers::kStateFile);
            if (!saved) {
                continue;
            }
            Layers::State ours;
            for (const Layers::Entry& entry : saved->entries) {
                if (const std::string name = add(entry.pack); !name.empty()) {
                    ours.entries.push_back({name, entry.key});
                }
            }
            if (!ours.entries.empty()) {
                Add({.kind = Kind::Textures,
                     .how = Item::How::Replace,
                     .title = title,
                     .to = packs + Layers::kStateFile,
                     .text = Layers::StateJson(ours)});
                // Its link is in Azahar VR's own storage. It's to the first pack of the list
                // (core/custom_tex/layers.h), which counts for nothing without one.
                if (!Common::FS::TextureLinks().empty()) {
                    Add({.kind = Kind::Textures,
                         .how = Item::How::Replace,
                         .title = title,
                         .to = std::string{kLinks} + Title(title),
                         .link = packs + ours.entries.front().pack});
                }
            }
            break;
        }
    }

    /// What the renderer has seen the game draw (vk_shader_disk_cache.h), so that it's built before
    /// it's needed. The renderer drops what doesn't fit it. Ours stays when there is one, and
    /// without the marker both apps throw the folder away (PipelineCache::EnsureDirectories).
    void Shaders(u64 title) {
        const std::string folder = SHADER_DIR "/vulkan/";
        const std::string marker = folder + "azaharvr-cache-epoch-1";
        std::error_code ec;
        if (!fs::exists(azahar.data + marker, ec)) {
            return;
        }
        for (const char* kind : {"vs", "fs", "gs", "pl"}) {
            const std::string store =
                fmt::format("{}transferable/{}_{}.vkch", folder, Title(title), kind);
            AddPath(Kind::Shaders, title, azahar.data + store, store, Item::How::Keep);
        }
        if (found.Has(Kind::Shaders)) {
            Add({.kind = Kind::Shaders, .how = Item::How::Keep, .to = marker});
        }
    }

    void Settings(u64 title) {
        const std::string custom = "custom/" + Title(title);
        if (const std::string part = GamePart(ReadText(azahar.config + custom + ".ini"));
            !part.empty()) {
            Add({.kind = Kind::Settings,
                 .how = Item::How::Replace,
                 .title = title,
                 .to = CONFIG_DIR "/" + custom + ".ini",
                 .text = part});
        }
        // The stick as a D-pad. Not Check Aim's .aim: there's no such row here to reset it.
        AddPath(Kind::Settings, title, azahar.config + custom + ".dpad",
                CONFIG_DIR "/" + custom + ".dpad");
    }

    /// The settings that aren't a game's own. Only with something of the game's.
    void SharedSettings() {
        const bool pack = found.Has(Kind::Textures);
        const auto text = [&](Item::How how, const char* to, std::string content) {
            if (!content.empty()) {
                Add({.kind = Kind::Settings, .how = how, .to = to, .text = std::move(content)});
            }
        };
        text(Item::How::MergeIni, "config/qt-config.ini",
             GlobalPart(ReadText(azahar.config + kQtConfig), pack));
        for (const char* file : {"screen-placement.txt", "immersive-placement.txt"}) {
            std::string lines;
            const std::string places = ReadText(azahar.data + file);
            for (const auto* build : FrameXr::Input::KiuTurn::kBuilds) {
                lines += LinesOf(places, build->title);
            }
            text(Item::How::MergeLines, file, lines);
        }
        AddPath(Kind::Settings, 0, azahar.data + "controller-mappings.txt",
                "controller-mappings.txt");
        // Without it the new values count as Angel's Aim's (one_screen/ways); with it, the ones
        // kept there would go over them.
        Add({.kind = Kind::Settings, .how = Item::How::Remove, .to = "config/ways.ini"});
    }
};

/// When the save was written last; nothing without one.
std::optional<fs::file_time_type> SaveTime(const Found& found) {
    std::optional<fs::file_time_type> newest;
    for (const Item& item : found.items) {
        if (item.kind != Kind::Save) {
            continue;
        }
        const auto time = LastWritten(item.from);
        if (time && (!newest || *time > *newest)) {
            newest = time;
        }
    }
    return newest;
}

/// Our files as they come: the content on disk with syncfs, at the end.
bool WriteText(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    out.flush();
    return static_cast<bool>(out);
}

bool Sync([[maybe_unused]] const std::string& folder) {
#ifdef _WIN32
    return true; // as Common::SyncDirectory: there's no call for a whole drive
#else
    const int fd = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    const bool ok = syncfs(fd) == 0;
    close(fd);
    return ok;
#endif
}

/// What the disk can do without room, tried with one of the files.
struct Cheap {
    bool clone = false; ///< Linux only
    bool link = false;
};

/// A second name for the file `from` (or the one it links to).
bool Link(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
    std::error_code ec;
    const fs::path real = fs::canonical(from, ec);
    if (!ec) {
        fs::create_hard_link(real, to, ec);
    }
    return !ec;
#else
    return linkat(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), AT_SYMLINK_FOLLOW) == 0;
#endif
}

#ifndef _WIN32
bool Clone(int from, int to) {
    return ioctl(to, FICLONE, from) == 0;
}
#endif

Cheap TryCheap(const fs::path& from, const std::string& folder) {
    Cheap cheap;
    const fs::path probe = folder + "probe";
    std::error_code ec;
#ifndef _WIN32
    const int in = open(from.c_str(), O_RDONLY | O_CLOEXEC);
    const int out = open(probe.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    cheap.clone = in >= 0 && out >= 0 && Clone(in, out);
    if (in >= 0) {
        close(in);
    }
    if (out >= 0) {
        close(out);
    }
    fs::remove(probe, ec);
#endif
    cheap.link = Link(from, probe);
    fs::remove(probe, ec);
    return cheap;
}

/// A pack's picture: both apps only ever replace those.
bool IsPicture(const Item& item, const File& file) {
    if (!item.pack || file.folder || file.to.empty()) {
        return false;
    }
    const std::string first = file.to.begin()->string();
    if (std::ranges::find(item.own_files, first) != item.own_files.end()) {
        return false;
    }
    const std::string ext = file.from.extension().string();
    return ext == ".png" || ext == ".dds" || ext == ".ktx" || ext == ".ktx2";
}

#ifdef _WIN32

Result WriteError() {
    return errno == ENOSPC ? Result::NoSpace : Result::CantWrite;
}

struct Copying {
    Progress* progress;
    u64 before;
};

DWORD CALLBACK OnCopied(LARGE_INTEGER, LARGE_INTEGER copied, LARGE_INTEGER, LARGE_INTEGER, DWORD,
                        DWORD, HANDLE, HANDLE, LPVOID data) {
    const auto& copying = *static_cast<const Copying*>(data);
    copying.progress->done = copying.before + static_cast<u64>(copied.QuadPart);
    return copying.progress->cancel ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

Result CopyOne(const File& file, const fs::path& to, bool picture, const Cheap& cheap,
               Progress& progress) {
    if (cheap.link && picture && Link(file.from, to)) {
        progress.done += file.size;
        return Result::Done;
    }
    // The dates come along: an optimized pack is up to date by them.
    Copying copying{&progress, progress.done};
    if (!CopyFileExW(file.from.c_str(), to.c_str(), &OnCopied, &copying, nullptr,
                     COPY_FILE_FAIL_IF_EXISTS)) {
        const DWORD error = GetLastError();
        if (error == ERROR_REQUEST_ABORTED) {
            return Result::Cancelled;
        }
        if (error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL) {
            return Result::NoSpace;
        }
        return std::ifstream(file.from, std::ios::binary) ? Result::CantWrite : Result::CantRead;
    }
    progress.done = copying.before + file.size; // however often Windows said how far it was
    // A read-only file would come along as one, and could then not be replaced.
    SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);
    return Result::Done;
}

#else

Result WriteError() {
    return errno == ENOSPC || errno == EDQUOT ? Result::NoSpace : Result::CantWrite;
}

Result CopyOne(const File& file, const fs::path& to, bool picture, const Cheap& cheap,
               Progress& progress) {
    const int in = open(file.from.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) {
        return Result::CantRead;
    }
    SCOPE_EXIT({ close(in); });
    if (!cheap.clone && cheap.link && picture && Link(file.from, to)) {
        progress.done += file.size;
        return Result::Done;
    }
    const int out = open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (out < 0) {
        return WriteError();
    }
    {
        SCOPE_EXIT({ close(out); });
        if (cheap.clone && Clone(in, out)) {
            progress.done += file.size;
        } else {
            std::vector<char> buffer(1 << 20);
            while (true) {
                if (progress.cancel) {
                    return Result::Cancelled;
                }
                const ssize_t got = read(in, buffer.data(), buffer.size());
                if (got < 0) {
                    if (errno == EINTR) {
                        continue;
                    }
                    return Result::CantRead;
                }
                if (got == 0) {
                    break;
                }
                for (ssize_t at = 0; at < got;) {
                    const ssize_t n =
                        write(out, buffer.data() + at, static_cast<std::size_t>(got - at));
                    if (n < 0) {
                        if (errno == EINTR) {
                            continue;
                        }
                        return WriteError();
                    }
                    at += n;
                }
                progress.done += static_cast<u64>(got);
            }
        }
    }
    // The dates count: an optimized pack is up to date by them.
    std::error_code ec;
    fs::last_write_time(to, file.time, ec);
    return Result::Done;
}

#endif

bool SameAsBefore(const File& file) {
    std::error_code ec;
    if (!fs::exists(file.from, ec)) {
        return false;
    }
    if (file.folder) {
        return true;
    }
    const auto size = fs::file_size(file.from, ec);
    if (ec || static_cast<u64>(size) != file.size) {
        return false;
    }
    return fs::last_write_time(file.from, ec) == file.time && !ec;
}

u64 FreeSpace(const std::string& folder) {
    std::error_code ec;
    const auto space = fs::space(folder, ec);
    return ec ? 0 : static_cast<u64>(space.available);
}

/// A place under the user folder: nothing that leads out of it.
bool SafePlace(std::string_view to) {
    const fs::path path{to};
    return !path.empty() && path.is_relative() && !path.has_root_path() &&
           std::ranges::none_of(path, [](const fs::path& part) { return part == ".."; });
}

struct Plan {
    std::string backup;
    struct Line {
        Item::How how;
        std::string file; ///< in the copy's folder
        std::string to;
    };
    std::vector<Line> lines;
};

std::string PlanText(const Plan& plan) {
    std::string out = fmt::format("{}\nbackup\t{}\n", kPlanStart, plan.backup);
    for (const Plan::Line& line : plan.lines) {
        const auto name = std::ranges::find(kHowNames, line.how, &HowName::how)->name;
        out += fmt::format("{}\t{}\t{}\n", name, line.file, line.to);
    }
    return out + "end\n";
}

std::optional<Plan> ReadPlan(const std::string& path) {
    const std::string text = ReadText(path);
    std::string_view rest = text;
    Plan plan;
    for (int n = 0; !rest.empty(); ++n) {
        const auto end = rest.find('\n');
        if (end == rest.npos) {
            return std::nullopt;
        }
        const std::string_view line = rest.substr(0, end);
        rest.remove_prefix(end + 1);
        if (n == 0) {
            if (line != kPlanStart) {
                return std::nullopt;
            }
            continue;
        }
        if (line == "end") {
            return SafePlace(plan.backup) ? std::optional{plan} : std::nullopt;
        }
        const auto tab = line.find('\t');
        const std::string_view what = line.substr(0, tab);
        const std::string_view value = tab == line.npos ? std::string_view{} : line.substr(tab + 1);
        if (what == "backup") {
            plan.backup = value;
            continue;
        }
        const auto how = std::ranges::find(kHowNames, what, &HowName::name);
        const auto second = value.find('\t');
        if (how == kHowNames.end() || second == value.npos) {
            return std::nullopt;
        }
        Plan::Line out{how->how, std::string{value.substr(0, second)},
                       std::string{value.substr(second + 1)}};
        if (!SafePlace(out.file) || !SafePlace(out.to)) {
            return std::nullopt;
        }
        plan.lines.push_back(std::move(out));
    }
    return std::nullopt; // no end: not written whole
}

bool Rename(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::rename(from, to, ec);
    return !ec;
}

/// Something played since the plan was made, which nothing goes over: a game's save with its extra
/// data, as they belong together, and a save state. A copied file has Azahar VR's older time.
bool PlayedSince(const std::string& user, const std::string& to, fs::file_time_type plan) {
    const auto newer = [&](const std::string& place) {
        const auto time = LastWritten(user + place);
        return time && *time > plan;
    };
    if (to.starts_with(STATES_DIR "/")) {
        return newer(to);
    }
    for (const auto* build : FrameXr::Input::KiuTurn::kBuilds) {
        const auto places = SavePlaces(build->title);
        const auto is = [&](const std::string& place) { return to == SDMC_DIR "/" + place; };
        if (std::ranges::any_of(places, is)) {
            return std::ranges::any_of(
                places, [&](const std::string& place) { return newer(SDMC_DIR "/" + place); });
        }
    }
    return false;
}

struct Places {
    fs::path file;  ///< the copy's
    fs::path place; ///< where it goes
    fs::path old;   ///< the backup of what was there
    fs::path fresh; ///< there: nothing was
};
Places PlacesOf(const Plan& plan, const Plan::Line& line, const std::string& user) {
    const Root root = RootOf(user, line.to);
    const std::string file = root.base + kFolder + line.file;
    return {file, root.base + root.to, root.base + "backups/" + plan.backup + "/" + line.to,
            file + std::string{kNew}};
}

/// One line of the plan. Whatever a cut left behind is a state this starts from: the copy's file
/// goes last, so while it's there the line isn't done. TakeBack can tell from the backup and the
/// mark for an empty place what was there.
bool Apply(const Plan& plan, const Plan::Line& line, const std::string& user,
           fs::file_time_type made) {
    auto [file, place, old, fresh] = PlacesOf(plan, line, user);
    if (!Lexists(file)) {
        return true;
    }
    std::error_code ec;
    if (PlayedSince(user, line.to, made)) {
        fs::remove_all(file, ec); // Azahar VR still has it
        return !ec;
    }
    if (!Lexists(place) && !Lexists(old) && !Lexists(fresh) && !WriteText(fresh, {})) {
        return false;
    }
    switch (line.how) {
    case Item::How::Keep:
        if (Lexists(place)) {
            fs::remove_all(file, ec);
            return !ec;
        }
        return Rename(file, place);
    case Item::How::Replace:
    case Item::How::Remove: {
        for (int n = 2; Lexists(place) && Lexists(old); ++n) {
            old = RootOf(user, line.to).base + "backups/" + plan.backup + "/" + line.to +
                  fmt::format(" ({})", n);
        }
        const bool moved = Lexists(place);
        if (moved && !Rename(place, old)) {
            return false;
        }
        if (line.how == Item::How::Remove) {
            return fs::remove(file, ec);
        }
        if (!Rename(file, place)) {
            if (moved) {
                Rename(old, place);
            }
            return false;
        }
        return true;
    }
    case Item::How::MergeIni:
    case Item::How::MergeLines: {
        const auto read = ReadWhole(place);
        const auto part = ReadWhole(file);
        if ((!read && Lexists(place)) || !part) {
            return false;
        }
        const std::string ours = read.value_or("");
        if (Lexists(place) && !Lexists(old) && !Lexists(fresh)) {
            fs::create_directories(old.parent_path(), ec);
            if (!Common::WriteFileAtomic(old.string(), ours)) {
                return false;
            }
        }
        fs::create_directories(place.parent_path(), ec);
        return Common::WriteFileAtomic(place.string(), line.how == Item::How::MergeIni
                                                           ? MergeIni(ours, *part)
                                                           : MergeLines(ours, *part)) &&
               fs::remove(file, ec);
    }
    }
    return false;
}

/// One line back to what was there before, only with renames, which need no room. Cut off, it can
/// run again.
bool TakeBack(const Plan& plan, const Plan::Line& line, const std::string& user,
              fs::file_time_type made) {
    const auto [file, place, old, fresh] = PlacesOf(plan, line, user);
    const bool had = Lexists(old);
    if ((!had && !Lexists(fresh)) || PlayedSince(user, line.to, made)) {
        return true; // nothing was changed, or it isn't the copy's any more
    }
    const fs::path away = file.string() + ".away";
    std::error_code ec;
    if (Lexists(place)) {
        fs::remove_all(away, ec);
        if (!Rename(place, away)) {
            return false;
        }
    }
    fs::remove(fresh, ec);
    return !ec && (!had || Rename(old, place));
}

/// The backup's folders that are empty now.
void RemoveEmpty(const fs::path& folder) {
    std::error_code ec;
    for (const std::string& name : Names(folder)) {
        const fs::path inside = folder / name;
        if (fs::is_directory(fs::symlink_status(inside, ec))) {
            RemoveEmpty(inside);
        }
    }
    fs::remove(folder, ec); // only an empty one goes
}

Finished GoBack(const std::string& user, const Plan& plan) {
    const std::string folder = user + kFolder;
    std::error_code ec;
    const auto made = fs::last_write_time(folder + kUndo, ec);
    if (ec) {
        return Finished::Failed;
    }
    bool all = true; // as much as can be, whatever one of them does
    for (auto line = plan.lines.rbegin(); line != plan.lines.rend(); ++line) {
        all = TakeBack(plan, *line, user, made) && all;
    }
    if (!all || !std::ranges::all_of(Bases(user), Sync)) {
        return Finished::Failed;
    }
    for (const std::string& base : Bases(user)) {
        RemoveEmpty(base + "backups/" + plan.backup);
    }
    WriteAnswer(user, Answer::Fresh); // when it can't be written the next start asks again
    if (!fs::remove(folder + kUndo, ec)) {
        return Finished::Failed;
    }
    RemoveCopies(user, ec);
    return Finished::Nothing;
}

} // namespace

std::vector<AzaharVr> DefaultAzaharVr() {
    if (Standalone::g_on) {
        return Standalone::AzaharVrs();
    }
    std::vector<AzaharVr> out;
    const auto add = [&](std::string data, std::string config) {
        std::string sdmc = ParseAzaharConfig(ReadText(config + kQtConfig)).sdmc;
        if (sdmc.empty()) {
            sdmc = data + SDMC_DIR "/";
        }
        out.push_back({std::move(data), std::move(config), std::move(sdmc)});
    };
#ifdef _WIN32
    // Its own folder (FileUtil::SetUserPath), and the ones beside portable copies that can be
    // found.
    const std::string data = Platform::DataFolder() + "/" EMU_DATA_DIR "/";
    add(data, data + CONFIG_DIR "/");
    for (const std::string& user : Platform::PortableAzaharVr()) {
        add(user, user + CONFIG_DIR "/");
    }
#else
    const std::string frame = FrameAzaharUser();
    add(frame, frame + CONFIG_DIR "/");
    add(FileUtil::GetUserDirectory("XDG_DATA_HOME") + "/" EMU_DATA_DIR "/",
        FileUtil::GetUserDirectory("XDG_CONFIG_HOME") + "/" EMU_DATA_DIR "/");
#endif
    return out;
}

bool Found::Has(Kind kind) const {
    return std::ranges::any_of(items, [&](const Item& item) { return item.kind == kind; });
}

u64 Found::Bytes(Kind kind) const {
    u64 total = 0;
    for (const Item& item : items) {
        if (item.kind == kind && !item.from.empty()) {
            total += SizeOf(item.from);
        }
    }
    return total;
}

std::vector<u64> Found::Titles(Kind kind) const {
    std::vector<u64> out;
    for (const Item& item : items) {
        if (item.kind == kind && item.title != 0 &&
            std::ranges::find(out, item.title) == out.end()) {
            out.push_back(item.title);
        }
    }
    return out;
}

Found Find(const std::vector<AzaharVr>& places) {
    Found best;
    std::optional<fs::file_time_type> best_time;
    for (const AzaharVr& azahar : places) {
        if (!IsFolder(azahar.data) && !IsFolder(azahar.config)) {
            continue;
        }
        Found found{.azahar = azahar};
        Finder finder{azahar, found};
        for (const auto* build : FrameXr::Input::KiuTurn::kBuilds) {
            std::vector<std::string> mod_ids;
            finder.Save(build->title);
            finder.Settings(build->title);
            finder.States(build->title);
            finder.Mods(build->title, mod_ids);
            finder.Textures(build->title, mod_ids);
        }
        if (!found.Any()) {
            continue;
        }
        for (const auto* build : FrameXr::Input::KiuTurn::kBuilds) {
            finder.Shaders(build->title); // no reason to ask either
        }
        finder.SharedSettings();
        for (const Item& item : found.items) {
            found.bytes += item.from.empty() ? 0 : SizeOf(item.from);
        }
        const auto time = SaveTime(found);
        if (!best.Any() || (time && (!best_time || *time > *best_time))) {
            best = std::move(found);
            best_time = time;
        }
    }
    return best;
}

#ifdef _WIN32

namespace {
/// Whether a program of this name runs.
bool Runs(const wchar_t* name) {
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) {
        return false;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL more = Process32FirstW(all, &entry); more && !found;
         more = Process32NextW(all, &entry)) {
        found = _wcsicmp(entry.szExeFile, name) == 0;
    }
    CloseHandle(all);
    return found;
}
} // namespace

bool IsOpen(const AzaharVr& azahar) {
    // The marker a running Azahar VR has in its folder (common/frame_crash.h). It names no process
    // on Windows, and stays after a crash: the program has to be there too.
    std::error_code ec;
    return fs::exists(fs::path(azahar.data + "crash-reports/running"), ec) && Runs(L"azahar.exe");
}

#else

bool IsOpen(const AzaharVr& azahar) {
    // The marker a running Azahar VR has in its folder (common/frame_crash.h), and whether that
    // process still is one: after a crash the marker stays.
    const std::string marker = ReadText(azahar.data + "crash-reports/running");
    constexpr std::string_view kPid = "pid=";
    const auto at = marker.starts_with(kPid) ? 0 : marker.find("\npid=");
    if (at == marker.npos) {
        return false;
    }
    const char* from = marker.data() + marker.find('=', at) + 1;
    int pid = 0;
    if (std::from_chars(from, marker.data() + marker.size(), pid).ec != std::errc{} || pid <= 0) {
        return false;
    }
    return ReadText(fmt::format("/proc/{}/comm", pid)) == "azahar\n";
}

#endif

int Progress::Percent() const {
    const u64 all = total;
    return all == 0 ? 0 : static_cast<int>(std::min<u64>(done * 100 / all, 100));
}

Result Make(const Found& found, const std::string& user, Progress& progress,
            const Conditions& conditions) {
    if (conditions.open && conditions.open(found.azahar)) {
        return Result::AzaharIsOpen;
    }
    const std::string folder = user + kFolder;
    std::error_code ec;
    RemoveCopies(user, ec);
    bool keep = false;
    SCOPE_EXIT({
        if (!keep) {
            std::error_code ignored;
            RemoveCopies(user, ignored);
        }
    });
    for (const std::string& base : Bases(user)) {
        fs::create_directories(base + kFolder, ec);
        if (ec) {
            return Result::CantWrite;
        }
    }

    std::vector<std::vector<File>> files(found.items.size());
    const File* sample = nullptr;
    for (std::size_t i = 0; i < found.items.size(); ++i) {
        const Item& item = found.items[i];
        std::set<fs::path> above;
        if (!item.from.empty() && !Walk(item.from, {}, above, files[i])) {
            return Result::CantRead;
        }
        for (const File& file : files[i]) {
            if (sample == nullptr || (!IsPicture(item, *sample) && IsPicture(item, file))) {
                sample = file.folder ? sample : &file;
            }
        }
    }
    const Cheap cheap =
        conditions.cheap && sample != nullptr ? TryCheap(sample->from, folder) : Cheap{};
    u64 total = 0;
    u64 room = 0;
    for (std::size_t i = 0; i < files.size(); ++i) {
        for (const File& file : files[i]) {
            total += file.size;
            room += cheap.clone || (cheap.link && IsPicture(found.items[i], file)) ? 0 : file.size;
        }
    }
    progress.total = total;
    progress.done = 0;
    progress.needed = room + kReserve;
    if ((conditions.free_space ? conditions.free_space(user) : FreeSpace(user)) < room + kReserve) {
        return Result::NoSpace;
    }

    std::tm now{};
    const std::time_t seconds = std::time(nullptr);
#ifdef _WIN32
    localtime_s(&now, &seconds);
#else
    localtime_r(&seconds, &now);
#endif
    Plan plan{.backup = fmt::format("before-copy-{:%Y%m%d-%H%M%S}", now)};
    for (std::size_t i = 0; i < found.items.size(); ++i) {
        const Item& item = found.items[i];
        const std::string name = fmt::format("{:03}", i);
        const fs::path to = RootOf(user, item.to).base + kFolder + name;
        if (item.how == Item::How::Remove) {
            if (!WriteText(to, {})) {
                return Result::CantWrite;
            }
        } else if (!item.link.empty()) {
            const Root goal = RootOf(user, item.link);
            Common::FS::CreateFolderLink(goal.base + goal.to, to, ec);
            if (ec) {
                return Result::CantWrite;
            }
        } else if (item.from.empty()) {
            if (!WriteText(to, item.text)) {
                return WriteError();
            }
        } else {
            for (const File& file : files[i]) {
                if (progress.cancel) {
                    return Result::Cancelled;
                }
                const fs::path target = file.to.empty() ? to : to / file.to;
                if (file.folder) {
                    if (!fs::create_directory(target, ec) || ec) {
                        return Result::CantWrite;
                    }
                    continue;
                }
                const Result result = CopyOne(file, target, IsPicture(item, file), cheap, progress);
                if (result != Result::Done) {
                    return result;
                }
            }
            // A save written meanwhile would be half the old and half the new one.
            if (!std::ranges::all_of(files[i], SameAsBefore)) {
                return Result::Changed;
            }
        }
        plan.lines.push_back({item.how, name, item.to});
    }
    // Azahar VR may have been started meanwhile.
    if (conditions.open && conditions.open(found.azahar)) {
        return Result::AzaharIsOpen;
    }
    for (const std::string& base : Bases(user)) {
        if (!Sync(base + kFolder)) {
            return WriteError();
        }
    }
    if (!Common::WriteFileAtomic(folder + kPlan, PlanText(plan))) {
        return Result::CantWrite;
    }
    keep = true;
    return Result::Done;
}

Finished Finish(const std::string& user) {
    const std::string folder = user + kFolder;
    std::error_code ec;
    if (!Lexists(folder)) {
        return Finished::Nothing;
    }
    if (const auto undo = ReadPlan(folder + kUndo)) {
        return GoBack(user, *undo);
    }
    const auto plan = ReadPlan(folder + kPlan);
    if (!plan) {
        RemoveCopies(user, ec); // cut off while it was made
        return Finished::Nothing;
    }
    const auto made = fs::last_write_time(folder + kPlan, ec);
    if (ec) {
        return Finished::Failed;
    }
    for (const Plan::Line& line : plan->lines) {
        if (!Apply(*plan, line, user, made)) {
            return Finished::Failed;
        }
    }
    if (!WriteAnswer(user, Answer::Copied) || !std::ranges::all_of(Bases(user), Sync)) {
        return Finished::Failed;
    }
    fs::remove(folder + kPlan, ec);
    RemoveCopies(user, ec);
    return Finished::Copied;
}

bool Unfinished(const std::string& user) {
    return ReadPlan(user + kFolder + kPlan) || ReadPlan(user + kFolder + kUndo);
}

Finished Undo(const std::string& user) {
    const std::string folder = user + kFolder;
    // From here on Finish goes back too, not on.
    if (Lexists(folder + kPlan) && !Rename(folder + kPlan, folder + kUndo)) {
        return Finished::Failed;
    }
    return Finish(user);
}

Answer ReadAnswer(const std::string& user) {
    const std::string text = ReadText(user + kAnswer);
    return text.starts_with("copied")  ? Answer::Copied
           : text.starts_with("fresh") ? Answer::Fresh
           : text.starts_with("again") ? Answer::Again
                                       : Answer::None;
}

bool WriteAnswer(const std::string& user, Answer answer) {
    std::error_code ec;
    fs::create_directories(fs::path(user + kAnswer).parent_path(), ec);
    return Common::WriteFileAtomic(user + kAnswer, answer == Answer::Copied  ? "copied\n"
                                                   : answer == Answer::Fresh ? "fresh\n"
                                                   : answer == Answer::Again ? "again\n"
                                                                             : "\n");
}

} // namespace UprisingVr::Copy

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// A save state has the full path of the folders the game had open. Loaded with another user folder,
// they have to be the running app's (common/state_paths.h), with a real state's archive classes.

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <boost/serialization/unique_ptr.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include "common/archives.h"
#include "common/common_paths.h"
#include "common/file_util.h"
#include "common/state_paths.h"
#include "core/file_sys/archive_extsavedata.h"
#include "core/file_sys/archive_nand.h"
#include "core/file_sys/archive_sdmc.h"
#include "core/file_sys/archive_source_sd_savedata.h"
#include "core/file_sys/archive_systemsavedata.h"
#include "core/file_sys/errors.h"
#include "core/file_sys/file_backend.h"
#include "core/hle/service/fs/archive.h"

namespace fs = std::filesystem;
using namespace FileSys;
using namespace Common::StatePaths;

namespace {

const std::string kZero(32, '0');
const std::string kTitleSave =
    "Nintendo 3DS/" + kZero + "/" + kZero + "/title/00040000/00030200/data/00000001/";
const Roots kOurs{"/ours/user/sdmc/", "/ours/user/nand/", "/ours/user/load/"};

std::string ReadText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

/// Two user folders. The program's paths are put back at the end.
struct TwoFolders {
    std::string dir;
    std::string sdmc = FileUtil::GetUserPath(FileUtil::UserPath::SDMCDir);
    std::string nand = FileUtil::GetUserPath(FileUtil::UserPath::NANDDir);

    TwoFolders() {
        static int count = 0;
        dir = (fs::temp_directory_path() /
               ("azvr_state_paths_" + std::to_string(getpid()) + "_" + std::to_string(count++)))
                  .generic_string() +
              "/";
        for (const char* user : {"first/", "second/"}) {
            fs::create_directories(dir + user + "sdmc");
            fs::create_directories(dir + user + "nand");
        }
        Use("first/");
    }
    ~TwoFolders() {
        fs::create_directories(sdmc);
        fs::create_directories(nand);
        FileUtil::UpdateUserPath(FileUtil::UserPath::SDMCDir, sdmc);
        FileUtil::UpdateUserPath(FileUtil::UserPath::NANDDir, nand);
        fs::remove_all(dir);
    }
    void Use(const std::string& user) const {
        FileUtil::UpdateUserPath(FileUtil::UserPath::SDMCDir, dir + user + "sdmc");
        FileUtil::UpdateUserPath(FileUtil::UserPath::NANDDir, dir + user + "nand");
    }
    std::string Write(const std::string& path, const std::string& text) const {
        fs::create_directories(fs::path(dir + path).parent_path());
        std::ofstream(dir + path, std::ios::binary) << text;
        return dir + path;
    }
};

template <typename T>
std::string Save(const std::unique_ptr<T>& object) {
    std::ostringstream out;
    {
        oarchive ar{out};
        ar << object;
    }
    return out.str();
}

template <typename T>
std::unique_ptr<T> Load(const std::string& state) {
    std::istringstream in{state};
    iarchive ar{in};
    std::unique_ptr<T> object;
    ar >> object;
    return object;
}

Mode ReadWrite() {
    Mode mode{};
    mode.read_flag.Assign(1);
    mode.write_flag.Assign(1);
    return mode;
}

std::string Read(FileBackend& file) {
    std::vector<u8> bytes(static_cast<std::size_t>(file.GetSize()));
    const auto read = file.Read(0, bytes.size(), bytes.data());
    return read.Succeeded() ? std::string(bytes.begin(), bytes.begin() + *read) : "an error";
}

} // namespace

TEST_CASE("Save state paths: every kind of save is in our folders", "[core][file_sys][states]") {
    const std::string nand = "data/" + kZero + "/";
    for (const std::string user :
         {"/elsewhere/.local/share/AzaharFrame/user/", "C:/Users/me/AppData/Roaming/AzaharVR/",
          "C:\\Users\\me\\AppData\\Roaming\\AzaharVR/", "/", "./user/", "/data/Nintendo 3DS/x/"}) {
        CAPTURE(user);
        for (const std::string& sd : {user + "sdmc/", user + "another card/"}) {
            CHECK(SaveHere(sd + kTitleSave, kOurs) == kOurs.sdmc + kTitleSave);
            const std::string extra =
                "Nintendo 3DS/" + kZero + "/" + kZero + "/extdata/00000000/00000302/user/";
            CHECK(SaveHere(sd + extra, kOurs) == kOurs.sdmc + extra);
        }
        CHECK(SaveHere(user + "nand/" + nand + "extdata/00048000/F000000B/user/", kOurs) ==
              kOurs.nand + nand + "extdata/00048000/F000000B/user/");
        CHECK(SaveHere(user + "nand/" + nand + "sysdata/00010017/00000000/", kOurs) ==
              kOurs.nand + nand + "sysdata/00010017/00000000/");
        CHECK(SaveHere(user + "nand/" + nand + "sysdata/", kOurs) ==
              kOurs.nand + nand + "sysdata/");
        CHECK(NandHere(user + "nand/rw/", kOurs) == kOurs.nand + "rw/");
        CHECK(NandHere(user + "nand/ro/", kOurs) == kOurs.nand + "ro/");
        CHECK(ModsHere(user + "load/mods/0004000000030200/romfs/", kOurs) ==
              kOurs.load + "mods/0004000000030200/romfs/");
        CHECK(ModsHere(user + "load/mods/0004000000030200/romfs_ext", kOurs) ==
              kOurs.load + "mods/0004000000030200/romfs_ext");
        CHECK(PluginHere(user + "sdmc/luma/plugins/default.3gx", "", kOurs) ==
              kOurs.sdmc + "luma/plugins/default.3gx");
        CHECK(PluginHere(user + "sdmc/my/own.3gx", "/my/own.3gx", kOurs) ==
              kOurs.sdmc + "my/own.3gx");
    }
}

TEST_CASE("Save state paths: our own paths stay the same", "[core][file_sys][states]") {
    // The user folder of a console's SD card copy: the names are in the root too.
    const std::string deep = "/x/Nintendo 3DS/" + kZero + "/" + kZero + "/data/" + kZero +
                             "/sysdata/mods/0004000000030200/";
    for (const Roots& roots : {kOurs, Roots{"/card/", "/nand/", "/ours/user/load/"},
                               Roots{deep + "sdmc/", deep + "nand/", deep + "load/"}}) {
        CAPTURE(roots.sdmc);
        const std::string save = roots.sdmc + kTitleSave + "00.SAV";
        const std::string system =
            roots.nand + "data/" + kZero + "/sysdata/00010026/00000000/CEC/a";
        const std::string mods = roots.load + "mods/0004000000030200/romfs/";
        CHECK(SaveHere(save, roots) == save);
        CHECK(SaveHere(system, roots) == system);
        CHECK(ModsHere(mods, roots) == mods);
        CHECK(IsOurs(save, roots));
        CHECK(IsOurs(system, roots));
    }
}

TEST_CASE("Save state paths: anything else isn't guessed at", "[core][file_sys][states]") {
    for (const std::string path :
         {"", "/", "/a/sdmc/photo/x.jpg", "/a/Nintendo 3DS/title/", "/a/Nintendo 3DS",
          "/a/data/0000/sysdata/", "/a/mods/", "/a/mods/readme/", "/a/mydata/"}) {
        CAPTURE(path);
        CHECK(SaveHere(path, kOurs) == path);
        CHECK(ModsHere(path, kOurs) == path);
        CHECK(PluginHere(path, "", kOurs) == path);
        CHECK_FALSE(IsOurs(path, kOurs));
    }
}

TEST_CASE("Save state paths: a state's archives write in the running app's folder",
          "[core][file_sys][states]") {
    const TwoFolders f;
    const std::string there = f.Write("first/sdmc/" + kTitleSave + "00.SAV", "theirs");
    const std::string here = f.Write("second/sdmc/" + kTitleSave + "00.SAV", "ours");
    const u64 title = 0x0004000000030200;
    const auto id = Service::FS::ArchiveIdCode::SaveData;
    auto source = std::make_unique<ArchiveSource_SDSaveData>(f.dir + "first/sdmc/");
    auto archive = source->Open(id, {}, title).Unwrap();
    auto file = archive->OpenFile("/00.SAV", ReadWrite(), 0).Unwrap();
    std::unique_ptr<ArchiveFactory> system =
        std::make_unique<ArchiveFactory_SystemSaveData>(f.dir + "first/nand/");
    std::unique_ptr<ArchiveFactory> extra = std::make_unique<ArchiveFactory_ExtSaveData>(
        f.dir + "first/sdmc/", ExtSaveDataType::Normal);
    std::unique_ptr<ArchiveFactory> card =
        std::make_unique<ArchiveFactory_SDMC>(f.dir + "first/sdmc/");
    std::unique_ptr<ArchiveBackend> nand =
        std::make_unique<NANDArchive>(f.dir + "first/nand/ro/", NANDArchiveType::RO);
    const std::string states[] = {Save(source), Save(archive), Save(file), Save(system),
                                  Save(extra),  Save(card),    Save(nand)};
    file->Close();

    const bool gone = GENERATE(false, true);
    CAPTURE(gone);
    if (gone) {
        fs::remove_all(f.dir + "first");
    }
    f.Use("second/");
    const auto put = [](FileBackend& to, const std::string& text) {
        return to.Write(0, text.size(), true, false, reinterpret_cast<const u8*>(text.data()));
    };

    // The archive the game had open
    archive = Load<ArchiveBackend>(states[1]);
    CHECK(archive->GetName() == "SaveDataArchive: " + f.dir + "second/sdmc/" + kTitleSave);
    auto again = archive->OpenFile("/00.SAV", ReadWrite(), 0);
    REQUIRE(again.Succeeded());
    CHECK(Read(**again) == "ours");
    REQUIRE(put(**again, "new1").Succeeded());
    (*again)->Close();
    CHECK(ReadText(here) == "new1");
    // A file it had open
    file = Load<FileBackend>(states[2]);
    CHECK(Read(*file) == "new1");
    REQUIRE(put(*file, "new2").Succeeded());
    file->Close();
    CHECK(ReadText(here) == "new2");
    // The save opened again
    source = Load<ArchiveSource_SDSaveData>(states[0]);
    archive = source->Open(id, {}, title).Unwrap();
    CHECK(archive->GetName() == "SaveDataArchive: " + f.dir + "second/sdmc/" + kTitleSave);

    // Where the others make theirs
    system = Load<ArchiveFactory>(states[3]);
    extra = Load<ArchiveFactory>(states[4]);
    card = Load<ArchiveFactory>(states[5]);
    const Path extra_path = ConstructExtDataBinaryPath(1, 0, 0x302);
    REQUIRE(static_cast<ArchiveFactory_ExtSaveData&>(*extra)
                .FormatAsExtData(extra_path, {}, 0, title, 0, std::nullopt)
                .IsSuccess());
    CHECK(extra->Open(extra_path, title).Unwrap()->GetName() ==
          "ExtSaveDataArchive: " + f.dir + "second/sdmc/Nintendo 3DS/" + kZero + "/" + kZero +
              "/extdata/00000000/00000302/user/");
    const Path system_path = ConstructSystemSaveDataBinaryPath(0, 0x00010017);
    REQUIRE(static_cast<ArchiveFactory_SystemSaveData&>(*system)
                .FormatAsSysData(0, 0x00010017, 0, 0, 0, 0, 0, 0, 0)
                .IsSuccess());
    CHECK(system->Open(system_path, 0).Unwrap()->GetName() == "SaveDataArchive: " + f.dir +
                                                                  "second/nand/data/" + kZero +
                                                                  "/sysdata/00010017/00000000/");
    CHECK(card->Open({}, title).Unwrap()->GetName() == "SDMCArchive: " + f.dir + "second/sdmc/");
    CHECK(Load<ArchiveBackend>(states[6])->GetName() ==
          "NANDArchive: " + f.dir + "second/nand/ro/");

    // Nothing was written in the first folder, or made there again.
    if (gone) {
        CHECK_FALSE(fs::exists(f.dir + "first"));
    } else {
        CHECK(ReadText(there) == "theirs");
        CHECK_FALSE(fs::exists(f.dir + "first/nand/data"));
    }
}

TEST_CASE("Save state paths: a state from the same folder is the same",
          "[core][file_sys][states]") {
    const TwoFolders f;
    const std::string path = f.Write("first/sdmc/" + kTitleSave + "00.SAV", "theirs");
    ArchiveSource_SDSaveData source{f.dir + "first/sdmc/"};
    auto archive =
        source.Open(Service::FS::ArchiveIdCode::SaveData, {}, 0x0004000000030200).Unwrap();
    auto file = archive->OpenFile("/00.SAV", ReadWrite(), 0).Unwrap();
    const std::string archive_state = Save(archive);
    const std::string file_state = Save(file);
    archive = Load<ArchiveBackend>(archive_state);
    file = Load<FileBackend>(file_state);
    CHECK(Read(*file) == "theirs");
    // Saved again it's the same state, byte for byte: the full path is still in it.
    CHECK(Save(archive) == archive_state);
    CHECK(archive_state.find(f.dir + "first/sdmc/" + kTitleSave) != std::string::npos);
    CHECK(ReadText(path) == "theirs");
}

TEST_CASE("Save state paths: a file that isn't here is an error for the game",
          "[core][file_sys][states]") {
    const TwoFolders f;
    const bool elsewhere = GENERATE(false, true); // a file no folder of ours can stand for
    CAPTURE(elsewhere);
    const std::string there = elsewhere ? f.Write("first/sdmc/photo/x.jpg", "theirs")
                                        : f.Write("first/sdmc/" + kTitleSave + "00.SAV", "theirs");
    std::unique_ptr<FileBackend> file;
    if (elsewhere) {
        // As an old state has it: its folder wasn't the app's any more when it was saved
        SDMCArchive card{f.dir + "first/sdmc/", std::make_unique<DefaultDelayGenerator>()};
        file = card.OpenFile("/photo/x.jpg", ReadWrite(), 0).Unwrap();
        f.Use("second/");
    } else {
        ArchiveSource_SDSaveData source{f.dir + "first/sdmc/"};
        file = source.Open(Service::FS::ArchiveIdCode::SaveData, {}, 0x0004000000030200)
                   .Unwrap()
                   ->OpenFile("/00.SAV", ReadWrite(), 0)
                   .Unwrap();
    }
    const std::string state = Save(file);
    f.Use("second/");

    const auto check = [&](FileBackend& gone) {
        std::vector<u8> bytes(6, 0xCC);
        CHECK(gone.Read(0, bytes.size(), bytes.data()).Code() == ResultFileNotFound);
        CHECK(bytes == std::vector<u8>(6, 0xCC));
        CHECK(gone.Write(0, bytes.size(), true, false, bytes.data()).Code() == ResultFileNotFound);
        CHECK_FALSE(gone.SetSize(1));
        CHECK(gone.GetSize() == 0);
        gone.Flush();
    };
    file = Load<FileBackend>(state);
    check(*file);
    // It can be in the next state again.
    file = Load<FileBackend>(Save(file));
    check(*file);
    file->Close();
    CHECK(ReadText(there) == "theirs");
    CHECK(fs::is_empty(f.dir + "second/sdmc"));
}

TEST_CASE("Save state paths: an SD card elsewhere", "[core][file_sys][states]") {
    // A state's open files have the user folder's name left out. With the card in the user folder
    // where it was made and elsewhere here, it's the card that counts.
    const TwoFolders f;
    f.Use("second/");
    const std::string sdmc = FileUtil::GetUserPath(FileUtil::UserPath::SDMCDir);
    const std::string nand = FileUtil::GetUserPath(FileUtil::UserPath::NANDDir);
    CHECK(FileUtil::SerializePath("%CITRA_USER_DIR%sdmc/a/b", false) == sdmc + "a/b");
    CHECK(FileUtil::SerializePath("%CITRA_USER_DIR%nand/a/b", false) == nand + "a/b");
    CHECK(FileUtil::SerializePath("%CITRA_USER_SDMC%a/b", false) == sdmc + "a/b");
    CHECK(FileUtil::SerializePath("%CITRA_USER_DIR%load/a", false) ==
          FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "load/a");
    CHECK(FileUtil::SerializePath(FileUtil::SerializePath(sdmc + "a", true), false) == sdmc + "a");
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/launcher/game_check.h"

#include <cstring>
#include <vector>

#include "common/file_util.h"
#include "common/string_util.h"
#include "core/file_sys/cia_container.h"
#include "core/file_sys/ncch_container.h"
#include "core/loader/loader.h"
#include "frame_xr/input/kiu_turn.h"
#include "frame_xr/kiu_scan.h"

namespace UprisingVr {

namespace {

namespace Kiu = FrameXr::Input::KiuTurn;

/// Where the running game has its code (core/file_sys/kiu_60fps.h).
constexpr u32 kCodeBase = 0x100000;

class CodeReader final : public Kiu::Reader {
public:
    explicit CodeReader(std::span<const u8> code_) : code(code_) {}
    bool Read32(uint32_t addr, uint32_t& value) const override {
        return Read(addr, value);
    }
    bool Read8(uint32_t addr, uint8_t& value) const override {
        return Read(addr, value);
    }

private:
    template <typename T>
    bool Read(uint32_t addr, T& value) const {
        if (addr < kCodeBase || code.size() < sizeof(T) ||
            addr - kCodeBase > code.size() - sizeof(T)) {
            return false;
        }
        std::memcpy(&value, code.data() + (addr - kCodeBase), sizeof(T));
        return true;
    }
    std::span<const u8> code;
};

bool IsCia(const std::string& path) {
    std::string ext;
    Common::SplitPath(path, nullptr, nullptr, &ext);
    ext = Common::ToLower(ext);
    return ext == ".cia" || ext == ".zcia" || ext == ".bcia";
}

} // namespace

bool CheckedGame::IsTheGame() const {
    return FrameXr::Kiu::IsKidIcarus(title);
}

CheckedGame CheckCode(u64 title, std::span<const u8> code) {
    CheckedGame game;
    game.title = title;
    if (!game.IsTheGame()) {
        game.check = GameCheck::OtherGame;
    } else if (!Kiu::IsMappedTitle(title)) {
        game.check = GameCheck::OtherVersion;
    } else if (const Kiu::Build* build = Kiu::MatchBuild(title, CodeReader{code})) {
        game.check = GameCheck::Usable;
        game.build = build->name;
    } else {
        game.check = title == Kiu::kTitleUsa ? GameCheck::FirstUsa : GameCheck::OtherVersion;
    }
    return game;
}

CheckedGame CheckGame(const std::string& path) {
    CheckedGame game;
    if (path.empty() || !FileUtil::Exists(path) || FileUtil::IsDirectory(path)) {
        return game;
    }
    if (IsCia(path)) {
        game.check = GameCheck::NeedsInstall;
        FileUtil::IOFile file{path, "rb"};
        FileSys::CIAContainer cia;
        if (cia.Load(&file) == Loader::ResultStatus::Success) { // not a packed one
            game.title = cia.GetTitleMetadata().GetTitleID();
            if (!game.IsTheGame()) {
                game.check = GameCheck::OtherGame;
            }
        }
        return game;
    }

    if (!FileUtil::IOFile{path, "rb"}.IsOpen()) {
        game.check = GameCheck::Damaged; // there, but not for us
        return game;
    }
    FileSys::NCCHContainer ncch{path};
    const Loader::ResultStatus header = ncch.LoadHeader();
    const bool encrypted = header == Loader::ResultStatus::ErrorEncrypted;
    if (header != Loader::ResultStatus::Success && !encrypted) {
        game.check = GameCheck::OtherGame; // no 3DS game at all
        return game;
    }
    // The header is never encrypted itself, so the title is known either way.
    game = CheckCode(ncch.ncch_header.program_id, {});
    if (game.check == GameCheck::OtherGame || !Kiu::IsMappedTitle(game.title)) {
        return game;
    }
    if (encrypted) {
        game.check = GameCheck::Encrypted;
        return game;
    }
    std::vector<u8> code;
    if (ncch.LoadSectionExeFS(".code", code) != Loader::ResultStatus::Success) {
        game.check = GameCheck::Damaged;
        return game;
    }
    return CheckCode(game.title, code);
}

const char* MessageFor(GameCheck check) {
    switch (check) {
    case GameCheck::Usable:
        break;
    case GameCheck::Missing:
        return "Your game isn't where it was. Choose it again.";
    case GameCheck::OtherGame:
        return "This isn't Kid Icarus: Uprising.";
    case GameCheck::OtherVersion:
        return "This version isn't supported. You need the European game or the American one (Rev "
               "1).";
    case GameCheck::FirstUsa:
        return "This is the first American version. You need Rev 1.";
    case GameCheck::Encrypted:
        return "This copy is encrypted. You need a decrypted one.";
    case GameCheck::NeedsInstall:
        return "A .cia file can't be used here. You need a .3ds, .cci or .cxi file.";
    case GameCheck::Damaged:
        return "This copy can't be read. It may be damaged.";
    }
    return "";
}

} // namespace UprisingVr

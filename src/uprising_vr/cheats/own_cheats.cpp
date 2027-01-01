// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <fmt/format.h>
#include "uprising_vr/cheats/own_cheats.h"

namespace UprisingVr::Cheats {

namespace {

constexpr uint32_t kMark = 0xA5C, kMarkBits = 0xFFF;
constexpr uint32_t kTimesFour = 2u << 23; // two more in the exponent
constexpr uint32_t kOne = 0x3F800000;
constexpr uint32_t kNoHurtBits = std::bit_cast<uint32_t>(kNoHurt);
constexpr uint32_t kPlayerHere = 0x10000000; // the player's handle: his kind in its top bits

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

/// The word at `addr`, 0 when nothing is there.
uint32_t At(const Memory& m, uint32_t addr) {
    uint32_t v = 0;
    return m.Read32(addr, v) ? v : 0;
}
float FloatAt(const Memory& m, uint32_t addr) {
    return std::bit_cast<float>(At(m, addr));
}
bool Between(float v, float low, float high) {
    return std::isfinite(v) && v >= low && v <= high;
}
/// Who the player is, by the game's numbers.
uint32_t Who(const Memory& m) {
    const uint32_t characters = At(m, kCharacters);
    return characters != 0 ? At(m, characters) & 0xFFFF : 0xFFFF;
}
/// A chapter with the one player in it (companions the game steers may be there).
bool InChapter(const Memory& m) {
    if ((At(m, kBattleMode) & 0xFF) != kChapter || At(m, kPlayers) != kPlayerHere) {
        return false;
    }
    for (uint32_t i = 1; i < kPlayerCount; i++) {
        if (At(m, kPlayers + i * kPlayerBytes) != 0) {
            return false;
        }
    }
    return std::ranges::find(kPlayable, Who(m)) != kPlayable.end();
}
/// The save of the file that was picked is in the game's memory.
bool SaveRead(const Memory& m, const Build& build) {
    const int menu = FrameXr::Kiu::Ui::Menu(m, build.menus);
    return menu == kMainMenu || menu == FrameXr::Kiu::Ui::kMenuHub;
}
/// The player's part the aim points at, 0: not there.
uint32_t Owner(const Memory& m, const Build& build) {
    const uint32_t root = At(m, kAimRoot);
    const uint32_t aim = root != 0 ? At(m, root + 8) : 0;
    const uint32_t owner = aim != 0 ? At(m, aim + kAimOwner) : 0;
    return owner != 0 && At(m, owner) == build.owner_vtable ? owner : 0;
}
/// Who is in a place, 0: nobody.
uint32_t Handle(const Memory& m, std::size_t place) {
    const uint32_t at = kPlaces + static_cast<uint32_t>(place) * kPlaceBytes;
    return At(m, at + kPlaceTaken) >> 16 == 1 ? At(m, at + kPlaceHandle) : 0;
}
/// His health part, 0: not there. (Not through the aim: the Lightning Chariot has none.)
uint32_t Status(const Memory& m, const Build& build, std::size_t place) {
    const uint32_t fighter =
        At(m, kPlaces + static_cast<uint32_t>(place) * kPlaceBytes + kPlaceFighter);
    if (fighter == 0 || At(m, fighter) != build.fighter_vtable ||
        At(m, fighter + kFighterSelf) != fighter) {
        return 0;
    }
    const uint32_t actor = At(m, fighter + kFighterActor);
    const uint32_t status = actor != 0 ? At(m, actor + kActorStatus) : 0;
    return status != 0 && At(m, status) == build.status_vtable ? status : 0;
}

void Stamina(Memory& m, uint32_t owner) {
    const uint32_t at = owner + kOwnerStamina;
    const uint32_t most = At(m, at + 4);
    const float full = std::bit_cast<float>(most);
    if (At(m, owner + kOwnerLand) != 0 && At(m, at + 8) == kOne && Between(full, 0.5f, 100.0f) &&
        Between(FloatAt(m, at), -10.0f, full) && At(m, at) != most) {
        m.Write32(at, most);
    }
}
/// Nobody else has one: with the Great Sacred Treasure and the chariot the charge is there, but it
/// never grows and nothing uses it.
bool HasSpecial(uint32_t who) {
    return who == 1 || who == 2 || who == 808;
}
void Special(Memory& m, uint32_t owner) {
    const float now = FloatAt(m, kSpecial);
    if (At(m, owner + kOwnerLand) == 0 && Between(now, 0.0f, kSpecialFull) && now < kSpecialFull) {
        m.Write32(kSpecial, std::bit_cast<uint32_t>(kSpecialFull));
    }
}
void Powers(Memory& m) {
    for (uint32_t i = 0; i < kPowerCount; i++) {
        const uint32_t at = kPowers + i * kPowerBytes;
        const uint32_t uses = At(m, at + 4), most = At(m, at + 12);
        if (At(m, at) < kNoPower && most > 0 && most < 100 && uses < most) {
            m.Write32(at + 4, most);
        }
    }
}

} // namespace

bool WrongOnLand(std::string_view code) {
    bool there = false; // the offset is [E4F100]
    while (!code.empty()) {
        const auto end = code.find('\n');
        const std::string_view line = Trim(code.substr(0, end));
        code = end == code.npos ? std::string_view{} : code.substr(end + 1);
        uint32_t first = 0;
        if (line.size() < 8 ||
            std::from_chars(line.data(), line.data() + 8, first, 16).ptr != line.data() + 8) {
            continue;
        }
        if (first == 0xB0E4F100) {
            there = true;
        } else if (first >> 28 == 0xB || first >> 28 == 0xD) {
            there = false;
        } else if (there && first == 0x1150) {
            return true;
        }
    }
    return false;
}

uint32_t Stronger(uint32_t bits) {
    return ((bits + kTimesFour) & ~kMarkBits) | kMark;
}
bool IsStronger(uint32_t bits) {
    return (bits & kMarkBits) == kMark;
}
uint32_t Weaker(uint32_t bits) {
    return (bits & ~kMarkBits) - kTimesFour;
}

/// The player, whoever he is, and the vehicle he's in; one he has left is the game's again. Past
/// the chapter there may be only their memory: only a number that's exactly ours is written.
void Runner::Health(Memory& m, const Build& build, bool on, bool chapter) {
    const uint32_t ridden = At(m, kRidden);
    for (std::size_t i = 0; i < kPlaceCount; i++) {
        const uint32_t handle = Handle(m, i);
        const bool player = i == 0 && handle == kPlayerHere;
        if (!player && handle >> 28 != kVehicle) {
            continue;
        }
        const uint32_t status = Status(m, build, i);
        if (status != 0 && (chapter || At(m, status + kStatusHurt) == kNoHurtBits)) {
            Health(m, status, hurt_[i], on && (player || handle == ridden));
            if (player && on) {
                HealthBar(m, status);
            }
        }
    }
}

/// What the game does itself with a heal (EUR 005C8E30), to a full bar: it grows, and no longer
/// blinks. It's the player's, also while he's in a vehicle. Nothing while it's right.
void Runner::HealthBar(Memory& m, uint32_t status) {
    const uint32_t page = At(m, kPage);
    if (page == 0) {
        return;
    }
    const uint32_t bar = page + kBar;
    const float most = FloatAt(m, status + kStatusHealth + 4);
    const float now = FloatAt(m, bar + Bar::kHealth);
    if (FloatAt(m, status + kStatusHealth) != most || !Between(most, 1.0f, 10000.0f) ||
        FloatAt(m, bar + Bar::kHealth + 4) != most || !(now > 0.0f && now < most)) {
        return;
    }
    const auto write = [&](uint32_t at, float v) {
        m.Write32(bar + at, std::bit_cast<uint32_t>(v));
    };
    write(Bar::kHealth, most);
    uint32_t flags = At(m, bar + Bar::kFlags);
    if ((flags & Bar::kBlinks) != 0) {
        write(Bar::kBlink, 0.01f);
        write(Bar::kBlink + 4, 0.04f);
        m.Write32(bar + Bar::kBlink + 8, 0);
        m.Write32(bar + Bar::kBlink + 12, 0);
    }
    if ((flags & (Bar::kGrows | Bar::kGrew)) == 0) {
        for (uint32_t i = 0; i < 3; i++) {
            m.Write32(bar + Bar::kSparkle + i * 4, 0);
        }
    }
    flags = (flags & ~Bar::kBlinks) | Bar::kGrows;
    m.Write32(bar + Bar::kFlags, flags);
    const uint32_t from = At(m, bar + Bar::kMoves + 8);
    for (const uint32_t move : {Bar::kMoves, Bar::kMoves + 0x18}) {
        m.Write32(bar + move, 2);
        write(move + 4, (flags & Bar::kSmall) != 0 ? Bar::kNarrow : Bar::kWide);
        m.Write32(bar + move + 8, from);
        write(move + 12, 0.25f);
    }
}

void Runner::Health(Memory& m, uint32_t status, float& own, bool on) {
    const float hurt = FloatAt(m, status + kStatusHurt);
    const bool ours = hurt > 0.0f && hurt < 1.0e-10f;
    if (!on) {
        if (ours) {
            m.Write32(status + kStatusHurt, std::bit_cast<uint32_t>(own));
        }
        own = 1.0f;
        return;
    }
    if (!ours && Between(hurt, 0.0f, 1000.0f)) {
        own = hurt;
        m.Write32(status + kStatusHurt, kNoHurtBits);
    }
    // Not at 0: he is falling already, and the game counts on it.
    const float now = FloatAt(m, status + kStatusHealth);
    const float most = FloatAt(m, status + kStatusHealth + 4);
    if (Between(most, 1.0f, 10000.0f) && now > 0.0f && now < most) {
        m.Write32(status + kStatusHealth, std::bit_cast<uint32_t>(most));
    }
}

void Runner::Attacks(Memory& m, bool on) {
    std::array<uint32_t, kAttackCount> now;
    bool there = true, all_marked = true;
    for (std::size_t i = 0; i < kAttackCount; i++) {
        now[i] = At(m, kAttacks + static_cast<uint32_t>(i) * 4);
        there = there && Between(std::bit_cast<float>(now[i]), 1.0e-3f, 1.0e4f);
        all_marked = all_marked && IsStronger(now[i]);
    }
    if (on && !there) {
        return; // not yet
    }
    for (std::size_t i = 0; i < kAttackCount; i++) {
        bool ours = stronger_[i] != 0 && now[i] == stronger_[i];
        if (!ours && there && all_marked) { // a save state made with it on
            stronger_[i] = now[i];
            attacks_[i] = Weaker(now[i]);
            ours = true;
        } else if (!ours && on) {
            attacks_[i] = now[i];
            stronger_[i] = Stronger(now[i]);
        }
        const uint32_t want = on ? stronger_[i] : ours ? attacks_[i] : now[i];
        if (want != now[i]) {
            m.Write32(kAttacks + static_cast<uint32_t>(i) * 4, want);
        }
    }
    if (!on) {
        stronger_ = {};
    }
}

/// Not in a chapter (any more), or not alone: what the game wouldn't put right goes back. Whether
/// the player is still there or only his memory, only what's exactly ours is written.
void Runner::PutBack(Memory& m, const Build& build) {
    Attacks(m, false);
    Health(m, build, false, false);
}

void Runner::Step(Memory& m, const Build& build, const Switches& wanted, bool online) {
    const Switches on = online ? Switches{} : wanted;
    const bool chapter = InChapter(m);
    if (On(on, Cheat::Hearts)) {
        const uint32_t hearts = At(m, kHearts);
        // 0: a player's who has none yet, or no save read yet.
        if (hearts < kHeartsFull && (hearts != 0 || SaveRead(m, build))) {
            m.Write32(kHearts, kHeartsFull);
        }
    }
    if (!chapter) {
        PutBack(m, build);
        return;
    }
    Attacks(m, On(on, Cheat::Attacks));
    if (On(on, Cheat::Powers)) {
        Powers(m);
    }
    Health(m, build, On(on, Cheat::Health), true);
    const uint32_t owner = Owner(m, build);
    if (owner == 0) {
        return;
    }
    if (On(on, Cheat::Stamina)) {
        Stamina(m, owner);
    }
    if (On(on, Cheat::Special) && HasSpecial(Who(m))) {
        Special(m, owner);
    }
}

std::string Write(const Store& store) {
    std::string out = "# The app's own cheats that are on, for each game.\n";
    for (const auto& [title, on] : store) {
        out += fmt::format("\n[{:016X}]\n", title);
        for (std::size_t i = 0; i < kCheatCount; i++) {
            if (on[i]) {
                out += fmt::format("{}=1\n", kTexts[i].key);
            }
        }
    }
    return out;
}

Store Read(std::string_view text) {
    Store store;
    std::optional<uint64_t> title;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const std::string_view line = Trim(text.substr(0, end));
        text = end == text.npos ? std::string_view{} : text.substr(end + 1);
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            uint64_t id = 0;
            const std::string_view name = line.substr(1, line.size() - 2);
            const auto read = std::from_chars(name.data(), name.data() + name.size(), id, 16);
            title = read.ec == std::errc{} && read.ptr == name.data() + name.size()
                        ? std::optional{id}
                        : std::nullopt;
            continue;
        }
        const auto eq = line.find('=');
        if (!title || line.empty() || line.front() == '#' || eq == line.npos) {
            continue;
        }
        for (std::size_t i = 0; i < kCheatCount; i++) {
            if (Trim(line.substr(0, eq)) == kTexts[i].key) {
                store[*title][i] = Trim(line.substr(eq + 1)) == "1";
            }
        }
    }
    return store;
}

} // namespace UprisingVr::Cheats

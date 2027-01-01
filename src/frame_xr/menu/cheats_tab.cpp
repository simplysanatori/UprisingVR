// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// AzaharFrame cheatstab: the Mods tab's Cheats segment (cheats_tab.h), Material 3 on the pane:
//
//   [Download] [Add Cheat]           Azahar's Window [Install from File]  top bar (ui2)
//   12 cheats added, 3 for another version                             status (after a download)
//   No Bloom (USA) [Verified]                                ( o)      48 dp rows, file order
//   Infinite HP in Battle                                    (o )
//   Max Money                                                (o )      the player's own
//   ------------------------------------------------------------
//   For Another Version (1)                                   v        closed by default (scroll)
//   Max EXP After Battle                              [v1.0] (o )      open: made for another version
//
// With nothing in the list the segment shows one centred state instead: No Cheats (with
// Download), Downloading (a progress ring) or Download Failed (the reason, Try Again).

#include "frame_xr/menu/cheats_tab.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

#include "frame_xr/menu/app_menu.h"
#include "frame_xr/menu/md3_fonts.h"
#include "frame_xr/menu/mods_segments.h" // AzaharFrame ui2: ZipTarget
#include "frame_xr/menu/name_chip.h"     // AzaharFrame fixd
#include "frame_xr/menu/tab_menu.h"

namespace FrameXr::Menu {

namespace Sym = ::FrameXr::Menu::Icon;

namespace {

using Dim::kPad;
using Dim::kPadY;
using Dim::kRowOut;
using Dim::kSwitchW;
const float& kBarH = Dim::kControlH; ///< the top bar's buttons
constexpr float kBarSide = 16.0f; ///< AzaharFrame ui2: their sides, so four fit in the bar
constexpr float kStatusH = 24.0f; ///< the status line under the bar
constexpr float kItemH = 48.0f;   ///< a list item (48 dp, the minimum touch target)
constexpr float kTrailGap = 16.0f; ///< between the trailing chip and the switch
constexpr float kNameGap = 24.0f;  ///< between the name and what trails it
using Dim::kChipH;
constexpr float kChipPad = 12.0f;
constexpr float kSmall = 14.0f; ///< Body Small, one step up as the menu's type scale
constexpr float kPi = 3.14159265f;

/// An arc of a circle (angles in radians, 0 = up, clockwise) as short round-capped strokes.
void Arc(Kit& kit, float cx, float cy, float r, float a0, float a1, float width, uint32_t rgb) {
    if (a1 <= a0) {
        return;
    }
    const int n = std::max(1, static_cast<int>(std::ceil((a1 - a0) / (kPi / 30.0f))));
    float px = cx + r * std::sin(a0), py = cy - r * std::cos(a0);
    for (int i = 1; i <= n; i++) {
        const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n);
        const float x = cx + r * std::sin(a), y = cy - r * std::cos(a);
        kit.Line(px, py, x, y, width, rgb);
        px = x;
        py = y;
    }
}

/// Material 3 (2024) indeterminate circular progress, 48 dp with a 4 dp stroke: an arc that
/// turns and grows and shrinks over the track, with gaps. `spin` steps 15 a second.
void ProgressRing(Kit& kit, float cx, float cy, int spin) {
    const float stroke = 4.0f, r = 22.0f;
    const float gap = (stroke + 4.0f) / r; // the gap and the caps, in radians
    const float t = static_cast<float>(spin) / 15.0f;
    const float start = std::fmod(t * 1.6f * kPi, 2.0f * kPi);
    const float len = kPi * (0.35f + 0.55f * (0.5f - 0.5f * std::cos(t * 2.0f * kPi / 1.5f)));
    Arc(kit, cx, cy, r, start, start + len, stroke, Tok::kPrimary);
    Arc(kit, cx, cy, r, start + len + gap, start + 2.0f * kPi - gap, stroke,
        Tok::kSecondaryContainer);
}

/// Material 3 (2024) indeterminate linear progress: a 4 dp track and an active segment that
/// runs along it, a 4 dp gap each side.
void ProgressBar(Kit& kit, float x0, float x1, float cy, int spin) {
    const float h = 4.0f, gap = 4.0f, w = x1 - x0;
    const float t = std::fmod(static_cast<float>(spin) / 15.0f / 1.8f, 1.0f); // 1.8 s a sweep
    const float a0 = x0 + w * std::clamp(t * 1.4f - 0.4f, 0.0f, 1.0f);
    const float a1 = x0 + w * std::clamp(t * 1.4f, 0.0f, 1.0f);
    const auto track = [&](float s0, float s1) {
        if (s1 - s0 > h) {
            kit.Fill({s0, cy - h * 0.5f, s1, cy + h * 0.5f}, h * 0.5f, Tok::kSecondaryContainer);
        }
    };
    track(x0, a0 - gap);
    if (a1 - a0 > h) {
        kit.Fill({a0, cy - h * 0.5f, a1, cy + h * 0.5f}, h * 0.5f, Tok::kPrimary);
    }
    track(a1 + gap, x1);
}

/// One column's: how far it is, and the percentage at the end.
void PercentBar(Kit& kit, float x0, float x1, float cy, int percent) {
    const float h = 10.0f, bar = x1 - 60.0f;
    kit.TextMid(x1, cy, Type::Label, Tok::kOnSurface, std::to_string(percent) + "%", 2);
    kit.Fill({x0, cy - h * 0.5f, bar, cy + h * 0.5f}, h * 0.5f, Tok::kSecondaryContainer);
    if (percent > 0) {
        const float to = x0 + std::max(h, (bar - x0) * static_cast<float>(percent) / 100.0f);
        kit.Fill({x0, cy - h * 0.5f, to, cy + h * 0.5f}, h * 0.5f, Tok::kPrimary);
    }
}

/// A button's width for its label and icon (Material: 24 dp each side, icon 20 and gap 8).
float ButtonWidth(const Kit& kit, const std::string& label, bool icon, float side = 24.0f) {
    return kit.TextWidth(Type::Label, label) + (icon ? 28.0f : 0.0f) + side * 2.0f;
}

/// A category or For Another Version: it opens and closes what is under it. Material: a divider,
/// the title in the primary colour, a chevron where the switches are. In one column a card between
/// the rows' bars, its chevron at their right edge.
void SectionRow(Kit& kit, const Rect& c, const Rect& row, const std::string& title, bool open,
                bool divider, State state) {
    const float cy = row.Cy(), d = open ? -1.0f : 1.0f;
    float vx = c.x1 - kSwitchW * 0.5f, stroke = 2.0f;
    if (Dim::kOneColumn) {
        const Rect w = Wide(c);
        kit.Card({w.x0 + 3.0f, row.y0 + 3.0f, w.x1 - 3.0f, row.y1 - 3.0f}, CardKind::Slot, 12.0f,
                 Tok::kSurfaceContainerHigh, 1.0f, Tok::kOnSurface, state);
        vx = c.x1 - 10.0f;
        stroke = 3.0f;
        kit.TextMid(c.x0, cy, Type::Body, Tok::kOnSurface,
                    kit.Fit(Type::Body, title, c.W() - 40.0f));
    } else {
        if (divider) {
            kit.Line(c.x0, row.y0, c.x1, row.y0, 1.0f, Tok::kOutlineVariant);
        }
        kit.Row(row, 12.0f, state, true);
        kit.TextMid(c.x0, cy, Type::Label, Tok::kPrimary,
                    kit.Fit(Type::Label, title, c.W() - 48.0f));
    }
    kit.Line(vx - 6.0f, cy - 3.0f * d, vx, cy + 3.0f * d, stroke, Tok::kOnSurfaceVariant);
    kit.Line(vx, cy + 3.0f * d, vx + 6.0f, cy - 3.0f * d, stroke, Tok::kOnSurfaceVariant);
}

} // namespace

std::string VersionChip(const std::string& note) {
    // "for v1.0, this game is v1.1" / "for Rev0, this cartridge is Rev1": the word after "for".
    const std::size_t at = note.rfind("for ", 0) == 0 ? 4 : 0;
    const std::size_t end = note.find_first_of(", ", at);
    std::string v = note.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (v.size() > 8) {
        v = v.substr(0, 8); // a chip, not a sentence
    }
    return v;
}

int CheatChip(const CheatItem& cheat) {
    // A built-in fix shows no chip until it is recommended (owner: Recommended, not Verified).
    return static_cast<int>(ChipFor(cheat.source == CheatSource::Developer, cheat.recommended));
}

bool CheatForOtherVersion(const CheatItem& cheat) {
    return !VersionChip(cheat.version_note).empty();
}

std::string OtherVersionHeader(int count, int on) {
    std::string s = "For Another Version (" + std::to_string(count);
    if (on > 0) {
        s += " · " + std::to_string(on) + " On"; // as the menu's detail lines
    }
    return s + ")";
}

std::string CategoryHeader(const std::string& category, int count, int on) {
    std::string s = category + " (" + std::to_string(count);
    if (on > 0) {
        s += " · " + std::to_string(on) + " On";
    }
    return s + ")";
}

std::vector<std::string> CheatCategories(const CheatsModel& m) {
    std::vector<std::string> cats;
    std::set<std::string> seen;
    for (const CheatItem& ch : m.cheats) {
        if (!CheatForOtherVersion(ch) && !ch.category.empty() && seen.insert(ch.category).second) {
            cats.push_back(ch.category);
        }
    }
    return cats;
}

std::vector<CheatRow> CheatRows(const CheatsModel& m, bool other_open,
                                const std::set<std::string>& toggled_groups) {
    std::vector<CheatRow> rows;
    std::vector<int> other;
    const std::vector<std::string> cats = CheatCategories(m);
    std::unordered_map<std::string_view, std::size_t> cat_index;
    cat_index.reserve(cats.size());
    for (std::size_t g = 0; g < cats.size(); ++g) {
        cat_index.emplace(cats[g], g);
    }
    std::vector<std::vector<int>> cat_items(cats.size());
    std::vector<int> cat_on(cats.size(), 0);

    for (int i = 0; i < static_cast<int>(m.cheats.size()); i++) {
        const CheatItem& ch = m.cheats[static_cast<std::size_t>(i)];
        if (CheatForOtherVersion(ch)) {
            other.push_back(i);
        } else if (ch.category.empty()) {
            rows.push_back({CheatRow::Kind::Cheat, i});
        } else {
            const auto it = cat_index.find(ch.category);
            if (it != cat_index.end()) {
                const std::size_t g = it->second;
                cat_items[g].push_back(i);
                cat_on[g] += ch.enabled ? 1 : 0;
            }
        }
    }
    // AzaharVR sm3dl: recommended cheats first in their section (file order otherwise).
    const auto recommended = [&m](int i) { return m.cheats[static_cast<std::size_t>(i)].recommended; };
    std::stable_partition(rows.begin(), rows.end(),
                          [&](const CheatRow& r) { return recommended(r.index); });
    for (auto& items : cat_items) {
        std::stable_partition(items.begin(), items.end(), recommended);
    }
    std::stable_partition(other.begin(), other.end(), recommended);
    // Small lists (<= 3 groups) start expanded; large multi-folder lists (like DQ IX) start
    // collapsed so players see the clean folder list right away.
    const bool default_open = cats.size() <= 3;
    for (std::size_t g = 0; g < cats.size(); ++g) {
        const bool toggled = toggled_groups.count(cats[g]) > 0;
        const bool is_open = toggled ? !default_open : default_open;
        CheatRow hdr;
        hdr.kind = CheatRow::Kind::GroupHeader;
        hdr.index = static_cast<int>(g);
        hdr.count = static_cast<int>(cat_items[g].size());
        hdr.on = cat_on[g];
        hdr.open = is_open;
        hdr.label = cats[g];
        rows.push_back(std::move(hdr));
        if (is_open) {
            for (const int i : cat_items[g]) {
                CheatRow r;
                r.kind = CheatRow::Kind::Cheat;
                r.index = i;
                r.indented = true;
                rows.push_back(r);
            }
        }
    }
    if (other.empty()) {
        return rows;
    }
    if (rows.empty()) {
        rows.push_back({CheatRow::Kind::Note});
    }
    rows.push_back({CheatRow::Kind::Header});
    if (other_open) {
        for (const int i : other) {
            rows.push_back({CheatRow::Kind::Cheat, i});
        }
    }
    return rows;
}

std::vector<CheatRow> CheatRows(const CheatsModel& m, bool other_open) {
    static const std::set<std::string> kEmpty;
    return CheatRows(m, other_open, kEmpty);
}

bool CanDeleteCheat(const CheatItem& cheat) {
    return cheat.source != CheatSource::BuiltIn;
}

bool CanDeleteCheats(const CheatsModel& m) {
    return std::any_of(m.cheats.begin(), m.cheats.end(), CanDeleteCheat);
}

bool CheatsDeletePage(const MenuModel& model, const MenuView& view) {
    return view.cheats_delete && Dim::kOneColumn && CurrentAppMenu().delete_cheats &&
           view.tab == Tab::Mods && view.mods_segment == ModsSegment::Cheats &&
           CanDeleteCheats(model.mods.cheats);
}

std::string CheatMismatchBody(const std::string& note) {
    // "for v1.1, installed v1.0" / "for v1.0, this game is v1.1" / "for Rev0, this cartridge is
    // Rev1": the word after "for", and the last word.
    if (note.empty()) {
        return {};
    }
    const std::string theirs = VersionChip(note);
    const std::size_t space = note.find_last_of(' ');
    const std::string yours = space == std::string::npos ? std::string{} : note.substr(space + 1);
    const auto spell = [](const std::string& v) -> std::string {
        if (v.size() > 1 && (v[0] == 'v' || v[0] == 'V') && v[1] >= '0' && v[1] <= '9') {
            return "version " + v.substr(1);
        }
        if (v.size() > 3 && (v.rfind("Rev", 0) == 0 || v.rfind("rev", 0) == 0)) {
            return "revision " + v.substr(3);
        }
        return v;
    };
    // AzaharFrame compat: only a note in that form names both; anything else says less.
    if (note.rfind("for ", 0) != 0 || theirs.empty() || yours.empty() || yours == theirs ||
        spell(theirs) == theirs || spell(yours) == yours) {
        return "This cheat was made for another version of the game. It may not work.";
    }
    return "This cheat was made for " + spell(theirs) + ", and your game is " + spell(yours) +
           ". It may not work.";
}

std::string FailureReason(const std::string& error) {
    // "Download failed: No reply" gives "No reply", then a capital first letter as a sentence.
    std::string why = error;
    for (const char* prefix : {"Download failed: ", "Download Failed: "}) {
        if (why.rfind(prefix, 0) == 0) {
            why = why.substr(std::char_traits<char>::length(prefix));
        }
    }
    if (!why.empty() && why[0] >= 'a' && why[0] <= 'z') {
        why[0] = static_cast<char>(why[0] - 'a' + 'A');
    }
    return why;
}

std::string FailureText(CheatsFailure why) {
    switch (why) {
    case CheatsFailure::NoConnection:
        return "Check your internet connection, then try again.";
    case CheatsFailure::TooMany:
        return "Too many downloads for now. Try again later.";
    case CheatsFailure::Other:
        break;
    }
    return "The cheat lists can't be reached right now. Try again later.";
}

int DownloadPercent(const CheatsModel& m) {
    return m.total > 0 ? static_cast<int>(std::clamp<int64_t>(m.done * 100 / m.total, 0, 100)) : 0;
}

void TabMenu::DrawCheats(Kit& kit, const MenuModel& model, const MenuView& view, const Rect& area) {
    const CheatsModel& m = model.mods.cheats;
    const Rect c{area.x0 + kPad, area.y0, area.x1 - kPad, area.y1 - kPadY};
    const Rect w = Wide(c);
    const bool downloading = m.download == DownloadState::Downloading;
    const bool failed = m.download == DownloadState::Failed;
    // Cheat files and Azahar's cheat window are for 3DS cheats only.
    const bool cheats_3ds = model.core.has_3ds_cheats;
    // DS, GBA and Game Boy games download theirs from libretro-database (lane/cheats-dl).
    const bool can_download = cheats_3ds || model.core.has_alt_cheats;

    // AzaharFrame ui2: Install from Zip's page, for a cheat file, over the segment.
    if (model.mods.zip.open && model.mods.zip.target == ZipTarget::Cheats) {
        DrawZip(kit, model.mods.zip, view, area, area.y1 - 8.0f);
        return;
    }
    // ---- Top bar: Download and Add Cheat on the left (with a list), Azahar's Window and
    // Install from File on the right (AzaharFrame ui2: at the bar's end, as Install from Zip on
    // the Mods and Textures pages) ----
    // In one column they stand side by side as wide as the list, and with no cheats in the middle.
    std::vector<std::pair<Id, char32_t>> actions;
    if (can_download) {
        actions.push_back({Id::DownloadCheats, Sym::kCloudDownload});
    }
    actions.push_back({Id::AddCheat, Sym::kAdd});
    if (cheats_3ds) {
        actions.push_back({Id::InstallCheatFile, Sym::kFolderOpen});
        if (RowApplies(Id::CheatsWindow, model.core)) {
            actions.push_back({Id::CheatsWindow, Sym::kOpenInNew});
        }
    }
    // AzaharVR: Delete, away from the switches and only while there is something to delete. Its page
    // is the list with a button to delete in place of each switch.
    const bool deleting = CheatsDeletePage(model, view);
    const bool with_delete =
        Dim::kOneColumn && CurrentAppMenu().delete_cheats && CanDeleteCheats(m);
    if (Dim::kOneColumn && !m.cheats.empty() && !deleting) {
        constexpr float kGap = 6.0f;
        if (with_delete) {
            actions.push_back({Id::DeleteCheats, 0});
        }
        const float n = static_cast<float>(actions.size()), room = w.W() - kGap * (n - 1.0f);
        float texts = 0.0f; // with Delete: by their words, equal ones would cut the longest
        for (const auto& [id, icon] : actions) {
            texts += ButtonWidth(kit, LabelFor(id), icon != 0, 0.0f);
        }
        float x = w.x0;
        for (const auto& [id, icon] : actions) {
            const float bw = with_delete ? ButtonWidth(kit, LabelFor(id), icon != 0, 0.0f) +
                                               (room - texts) / n
                                         : room / n;
            const Rect b{x, c.y0, x + bw, c.y0 + kBarH};
            const bool can = !downloading || id == Id::AddCheat || id == Id::CheatsWindow;
            kit.Button(b, ButtonStyle::Tonal, icon, LabelFor(id), StateOf(view, {id}, can));
            if (can) {
                AddHit(b, {id}, area);
            }
            x += bw + kGap;
        }
    }
    if (cheats_3ds && !Dim::kOneColumn) {
        const std::string file = LabelFor(Id::InstallCheatFile);
        const float fw = ButtonWidth(kit, file, true, kBarSide);
        const Rect fb{w.x1 - fw, c.y0, w.x1, c.y0 + kBarH};
        kit.Button(fb, ButtonStyle::Tonal, Sym::kFolderOpen, file,
                   StateOf(view, {Id::InstallCheatFile}, !downloading));
        if (!downloading) {
            AddHit(fb, {Id::InstallCheatFile}, area);
        }
        if (RowApplies(Id::CheatsWindow, model.core)) {
            const std::string label = LabelFor(Id::CheatsWindow);
            const float ww = ButtonWidth(kit, label, true, 16.0f);
            const Rect win{fb.x0 - 8.0f - ww, c.y0, fb.x0 - 8.0f, c.y0 + kBarH};
            kit.Button(win, ButtonStyle::Text, Sym::kOpenInNew, label,
                       StateOf(view, {Id::CheatsWindow}));
            AddHit(win, {Id::CheatsWindow}, area);
        }
    }
    if (m.cheats.empty()) {
        // ---- One centred state: No Cheats, Downloading or Download Failed ----
        const Rect mid{c.x0, c.y0 + (Dim::kOneColumn ? 0.0f : kBarH), c.x1, c.y1};
        const float icon = 48.0f, title_h = 24.0f, small_h = 20.0f, button_h = 48.0f;
        // After a download that found nothing the title says so; a failure says why under it.
        const bool none_found = m.download == DownloadState::Done;
        const bool own_words = Dim::kOneColumn;
        const bool with_status = failed && (own_words || !m.status.empty());
        const bool with_bar = downloading && own_words;
        const bool with_button = !downloading;
        const float h = icon + 16.0f + title_h + (with_status || with_bar ? 8.0f + small_h : 0.0f) +
                        (with_button ? 24.0f + button_h : 0.0f);
        float y = mid.Cy() - h * 0.5f;
        if (downloading && !with_bar) {
            ProgressRing(kit, mid.Cx(), y + icon * 0.5f, m.spin);
        } else {
            kit.Icon(mid.Cx(), y + icon * 0.5f, icon,
                     failed        ? Sym::kCloudOff
                     : downloading ? Sym::kCloudDownload
                                   : Sym::kCode,
                     false,
                     failed ? Tok::kError : Tok::kOnSurfaceVariant);
        }
        y += icon + 16.0f;
        const char* title = downloading  ? "Downloading Cheats"
                            : failed     ? "Download Failed"
                            : none_found ? "No Cheats for This Game"
                                         : "No Cheats";
        kit.TextMid(mid.Cx(), y + title_h * 0.5f, Type::Title, Tok::kOnSurface, title, 1);
        y += title_h;
        if (with_status) {
            y += 8.0f;
            kit.TextSized(mid.Cx(), y + 15.0f, kSmall, false, Tok::kOnSurfaceVariant,
                          kit.FitSized(kSmall,
                                       own_words ? FailureText(m.failure) : FailureReason(m.status),
                                       mid.W()),
                          1);
            y += small_h;
        }
        if (with_bar) {
            y += 8.0f;
            PercentBar(kit, mid.Cx() - 170.0f, mid.Cx() + 170.0f, y + small_h * 0.5f,
                       DownloadPercent(m));
        }
        if (with_button && Dim::kOneColumn) {
            constexpr float kGap = 10.0f;
            const auto text = [&](Id id) {
                return failed && id == Id::DownloadCheats ? std::string("Try Again") : LabelFor(id);
            };
            float all = -kGap;
            for (const auto& [id, icon] : actions) {
                all += ButtonWidth(kit, text(id), true) + kGap;
            }
            float x = mid.Cx() - all * 0.5f;
            y += 24.0f;
            for (const auto& [id, icon] : actions) {
                const bool first = id == Id::DownloadCheats;
                const Rect b{x, y, x + ButtonWidth(kit, text(id), true), y + button_h};
                kit.Button(b, first ? ButtonStyle::Filled : ButtonStyle::Tonal,
                           first && failed ? Sym::kRefresh : icon, text(id), StateOf(view, {id}));
                AddHit(b, {id}, area);
                x = b.x1 + kGap;
            }
        } else if (with_button) {
            // AzaharFrame ui2: Add Cheat beside it
            y += 24.0f;
            const std::string label = failed ? "Try Again" : LabelFor(Id::DownloadCheats);
            const std::string add = LabelFor(Id::AddCheat);
            const float w = can_download ? ButtonWidth(kit, label, true) : 0.0f;
            const float gap = can_download ? 8.0f : 0.0f;
            const float aw = ButtonWidth(kit, add, true);
            const float x0 = mid.Cx() - (w + gap + aw) * 0.5f;
            if (can_download) {
                const Rect b{x0, y, x0 + w, y + button_h};
                kit.Button(b, ButtonStyle::Filled, failed ? Sym::kRefresh : Sym::kCloudDownload,
                           label, StateOf(view, {Id::DownloadCheats}));
                AddHit(b, {Id::DownloadCheats}, area);
            }
            const Rect ab{x0 + w + gap, y, x0 + w + gap + aw, y + button_h};
            kit.Button(ab, ButtonStyle::Tonal, Sym::kAdd, add, StateOf(view, {Id::AddCheat}));
            AddHit(ab, {Id::AddCheat}, area);
        }
        layout.max_scroll = 0.0f;
        return;
    }
    if (!Dim::kOneColumn) {
        float x = w.x0;
        if (can_download) {
            const std::string label = LabelFor(Id::DownloadCheats);
            const Rect dl{x, c.y0, x + ButtonWidth(kit, label, true, kBarSide), c.y0 + kBarH};
            kit.Button(dl, ButtonStyle::Tonal, Sym::kCloudDownload, label,
                       StateOf(view, {Id::DownloadCheats}, !downloading));
            if (!downloading) {
                AddHit(dl, {Id::DownloadCheats}, area);
            }
            x = dl.x1 + 8.0f;
        }
        // AzaharFrame ui2: Add Cheat after Download
        const std::string add = LabelFor(Id::AddCheat);
        const Rect ab{x, c.y0, x + ButtonWidth(kit, add, true, kBarSide), c.y0 + kBarH};
        kit.Button(ab, ButtonStyle::Tonal, Sym::kAdd, add, StateOf(view, {Id::AddCheat}));
        AddHit(ab, {Id::AddCheat}, area);
    }
    float top = deleting ? c.y0 : c.y0 + kBarH + Dim::kBarGap;
    if (deleting) {
        // The list alone: no download's line either.
    } else if (downloading || (failed && Dim::kOneColumn) || !m.status.empty()) {
        // ---- The status line: progress while downloading, then what the download did ----
        const float cy = top + kStatusH * 0.5f;
        if (downloading) {
            float x0 = c.x0;
            if (Dim::kOneColumn) { // it says what runs
                x0 += kit.TextMid(c.x0, cy, Type::Label, Tok::kOnSurfaceVariant,
                                  "Downloading Cheats") +
                      16.0f;
                PercentBar(kit, x0, c.x1, cy, DownloadPercent(m));
            } else {
                ProgressBar(kit, x0, c.x1, cy, m.spin);
            }
        } else {
            const std::string text = !failed ? m.status
                                     : Dim::kOneColumn
                                         ? FailureText(m.failure) // whole, in red
                                         : "Download Failed: " + FailureReason(m.status);
            kit.TextSized(c.x0, cy + kit.CapHeightSized(kSmall, false) * 0.5f, kSmall, false,
                          failed ? Tok::kError : Tok::kOnSurfaceVariant,
                          kit.FitSized(kSmall, text, c.W()));
        }
        top += kStatusH + 4.0f;
    }

    // ---- The list: file order, scrolled by the beam or the stick; AzaharFrame scroll: the
    // cheats for another version last, in a section that opens and closes ----
    Rect list{area.x0, top, area.x1, area.y1 - 8.0f};
    std::vector<CheatRow> rows = CheatRows(m, view.cheats_other_open, view.cheats_toggled_groups);
    if (deleting) {
        std::erase_if(rows, [&m](const CheatRow& r) {
            return r.kind == CheatRow::Kind::Cheat &&
                   !CanDeleteCheat(m.cheats[static_cast<std::size_t>(r.index)]);
        });
    }
    const std::string delete_label = LabelFor(Id::DeleteCheat);
    /// What a row has at its end: the switch, or Delete.
    const float end_w = deleting ? ButtonWidth(kit, delete_label, false, 14.0f) : kSwitchW;
    const float content_h = kItemH * static_cast<float>(rows.size());
    if (Dim::kOneColumn) { // bars: none cut at the bottom either
        list.y1 = top + std::floor(list.H() / kItemH) * kItemH;
    }
    // In whole rows, as the Settings tab: at the end the top row shows whole.
    const float max_scroll = std::max(0.0f, std::ceil((content_h - list.H()) / kItemH) * kItemH);
    layout.max_scroll = max_scroll;
    layout.scroll_step = kItemH;
    const float scroll = std::clamp(view.scroll[static_cast<int>(Tab::Mods)], 0.0f, max_scroll);
    kit.Clip(list);
    // AzaharVR sm3dl: a row's own tooltip (built-in fixes), drawn after the list.
    std::string tip;
    Rect tip_row{};
    for (std::size_t n = 0; n < rows.size(); n++) {
        const float y = list.y0 - scroll + kItemH * static_cast<float>(n);
        if (y + kItemH <= list.y0 || y >= list.y1) {
            continue;
        }
        const Rect row{c.x0 - kRowOut, y, c.x1 + kRowOut, y + kItemH};
        const float cy = row.Cy();
        if (rows[n].kind == CheatRow::Kind::Note) {
            kit.TextSized(c.x0, cy + kit.CapHeightSized(kSmall, false) * 0.5f, kSmall, false,
                          Tok::kOnSurfaceVariant, kAllOtherVersionNote);
            continue;
        }
        if (rows[n].kind == CheatRow::Kind::GroupHeader) {
            const Target t{Id::CheatGroup, rows[n].index};
            SectionRow(kit, c, row, CategoryHeader(rows[n].label, rows[n].count, rows[n].on),
                       rows[n].open, n > 0, StateOf(view, t));
            AddHit(row, t, list);
            continue;
        }
        if (rows[n].kind == CheatRow::Kind::Header) {
            int count = 0, on = 0;
            for (const CheatItem& ch : m.cheats) {
                if (CheatForOtherVersion(ch)) {
                    count++;
                    on += ch.enabled ? 1 : 0;
                }
            }
            const bool divider = n > 0 && (rows[n - 1].kind == CheatRow::Kind::Cheat ||
                                           rows[n - 1].kind == CheatRow::Kind::GroupHeader);
            const Target t{Id::CheatsOtherVersion};
            SectionRow(kit, c, row, OtherVersionHeader(count, on), view.cheats_other_open, divider,
                       StateOf(view, t));
            AddHit(row, t, list);
            continue;
        }
        const int i = rows[n].index;
        const CheatItem& cheat = m.cheats[static_cast<std::size_t>(i)];
        const Target t{deleting ? Id::DeleteCheat : Id::Cheat, i};
        const State st = StateOf(view, t);
        kit.Row(row, 12.0f, st, true);
        AddHit(row, t, list);
        // AzaharVR sm3dl: a fix this copy can't use: its switch disabled, off.
        if (deleting) {
            kit.Button({c.x1 - end_w, cy - 17.0f, c.x1, cy + 17.0f}, ButtonStyle::Tonal, 0,
                       delete_label, st);
        } else {
            kit.Switch({c.x1 - kSwitchW, row.y0, c.x1, row.y1},
                       cheat.enabled && !cheat.unavailable,
                       cheat.unavailable ? State::Disabled : st);
        }
        if (!deleting && !cheat.tooltip.empty() && (st == State::Hover || st == State::Pressed) &&
            row.y0 >= list.y0 && row.y1 <= list.y1) {
            tip = cheat.tooltip;
            tip_row = row;
        }
        float right = c.x1 - end_w - kNameGap; // where the name must end
        const std::string version = VersionChip(cheat.version_note);
        if (!version.empty()) {
            // Material's outlined chip in the error colour: made for another version of the game.
            const float cw = kit.TextWidth(Type::Label, version) + kChipPad * 2.0f;
            const Rect chip{c.x1 - end_w - kTrailGap - cw, cy - kChipH * 0.5f,
                            c.x1 - end_w - kTrailGap, cy + kChipH * 0.5f};
            kit.Stroke(chip, 8.0f, 1.0f, Tok::kError);
            kit.TextMid(chip.Cx(), cy, Type::Label, Tok::kError, version, 1);
            right = chip.x0 - kNameGap;
        }
        // AzaharFrame fixd: the developer's own (made for Azahar for Frame): the Verified chip right
        // after the name, as the Mods and Textures lists' verified entries (it was a badge)
        const float left_x = rows[n].indented ? c.x0 + 16.0f : c.x0;
        // AzaharVR sm3dl: recommended: the Mods list's badge (Recommended over Verified).
        const NameChip name_chip = static_cast<NameChip>(CheatChip(cheat));
        NameWithChip(kit, left_x, right, cy, cheat.name, name_chip);
        if (Dim::kStripH > 0.0f && (deleting || cheat.tooltip.empty()) &&
            (st == State::Hover || st == State::Pressed) &&
            kit.TextWidth(Type::Body, cheat.name) > NameRoom(kit, left_x, right, name_chip)) {
            tip = cheat.name; // cut: the strip has room for all of it
            tip_row = row;
        }
    }
    kit.ClearClip();
    if (!tip.empty()) {
        // Over the row (under it at the top of the list), from the names' left edge.
        const float max_w = std::min(c.W(), 560.0f);
        const auto lines = kit.TooltipLines(tip, max_w - 20.0f);
        float widest = 0.0f;
        for (const auto& l : lines) {
            widest = std::max(widest, kit.TextWidth(Type::Tooltip, l));
        }
        const float h = 20.0f * static_cast<float>(lines.size()) + 10.0f;
        const bool above = tip_row.y0 - h - 2.0f >= list.y0;
        kit.TooltipWrapped(c.x0 + (widest + 20.0f) * 0.5f, above ? tip_row.y0 + 2.0f : tip_row.y1 - 2.0f,
                           tip, above, max_w);
    }
    DrawScrollbar(kit, view, list, area.x1, content_h, max_scroll, scroll,
                  !Dim::kOneColumn); // AzaharFrame scroll
    // AzaharFrame compat: "This May Not Work" before a cheat for another version turns on
    DrawModsDialog(kit, CompatConfirmDialog(model, view), view);
}

} // namespace FrameXr::Menu

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>
#include "frame_xr/menu/md3_fonts.h"
#include "uprising_vr/look/colours.h"
#include "uprising_vr/look/look.h"
#include "uprising_vr/menu/menu.h"

namespace UprisingVr::Menu {

using namespace FrameXr::Menu;
namespace Sym = FrameXr::Menu::Icon;

namespace {

constexpr const char* kWhere = // draft
    "Players in the same room find each other in the game: Together, Nearby.";
constexpr float kText = 18.0f, kLine = 25.0f, kButtonH = 56.0f, kGap = 12.0f;

/// `text` from `y` down, broken at blanks and its own line ends; returns where it ends.
float Words(Kit& kit, const Rect& c, float y, const std::string& text, uint32_t rgb,
            std::size_t most = 99) {
    std::vector<std::string> lines;
    std::string_view rest = text;
    while (!rest.empty()) {
        const auto end = std::min(rest.find('\n'), rest.size());
        std::string_view part = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        std::string line;
        while (!part.empty()) {
            const auto blank = std::min(part.find(' '), part.size());
            const std::string word{part.substr(0, blank)};
            part.remove_prefix(std::min(blank + 1, part.size()));
            const std::string longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && kit.TextWidthSized(kText, false, longer) > c.W()) {
                lines.push_back(std::exchange(line, word));
            } else {
                line = longer;
            }
        }
        lines.push_back(std::move(line));
    }
    for (std::size_t i = 0; i < std::min(lines.size(), most); ++i) {
        const std::string shown =
            i + 1 == most && lines.size() > most ? lines[i] + "..." : lines[i];
        kit.TextSized(c.x0, y + 18.0f, kText, false, rgb, kit.FitSized(kText, shown, c.W()));
        y += kLine;
    }
    return y;
}

} // namespace

// All its words are drafts.
void RoomsPage(AppPage& page, const void* what) {
    using At = RoomsSeen::At;
    static const RoomsSeen kNothing; // the page dump, the tests
    const RoomsSeen& seen = what ? *static_cast<const RoomsSeen*>(what) : kNothing;
    Kit& kit = page.kit;
    const Id id = CurrentAppMenu().row_page.row;
    const auto target = [id](RoomsPart part) { return Target{id, static_cast<int>(part)}; };
    const Rect c{page.pane.x0 + 24.0f, page.pane.y0 + 14.0f, page.pane.x1 - 24.0f,
                 page.pane.y1 - 10.0f};
    const float half = (c.W() - kGap) * 0.5f;
    const auto button = [&](const Rect& r, RoomsPart part, ButtonStyle style, char32_t icon,
                            const char* label, bool can, const char* tip, const char* why = "") {
        const Target t = target(part);
        kit.Button(r, style, icon, label, page.StateOf(t, can), Type::Title);
        page.Hit(r, can ? t : Target{id, kLabelIndex});
        const std::string words = can ? tip : why;
        if (!words.empty()) {
            page.Tip(can ? t : Target{id, kLabelIndex}, r, words);
        }
    };

    if (seen.at == At::In) {
        kit.TextIn(Face::Heading, c.x0, c.y0 + 20.0f, 22.0f, Look::Colour::kInk,
                   kit.Fit(Type::Headline, seen.says, c.W()));
        float y = Words(kit, c, c.y0 + 32.0f, seen.players, Tok::kOnSurface, 2) + 8.0f;
        if (!seen.code.empty()) {
            const Rect card{c.x0, y, c.x1, y + 82.0f};
            kit.Card(card, CardKind::Slot, 16.0f, Tok::kSurfaceContainerHigh, 1.0f, Tok::kOnSurface,
                     State::Rest);
            kit.TextMid(card.x0 + 24.0f, card.Cy(), Type::Title, Tok::kOnSurfaceVariant,
                        "Room Code");
            // Not in the heading's letters: their 0 and 1 are read as o and i.
            const float size = seen.code.size() > 9 ? 36.0f : 44.0f;
            kit.TextIn(Face::Medium, card.x1 - 24.0f,
                       card.Cy() + kit.CapHeightIn(Face::Medium, size) * 0.5f, size,
                       Look::Colour::kInk, seen.code, 2);
            y = card.y1 + 10.0f;
        }
        const Rect low{c.x0, c.y1 - kButtonH, c.x1, c.y1};
        if (!seen.asks) {
            Words(kit, c, y, seen.mine && !seen.reach.empty() ? seen.reach : kWhere,
                  Tok::kOnSurface);
            // Where Stay is next, so a second press by mistake leaves nothing.
            button({low.x0, low.y0, low.x0 + half, low.y1}, RoomsPart::Leave, ButtonStyle::Tonal, 0,
                   "Leave Room", true, "");
            return;
        }
        Words(kit, c, y,
              seen.mine ? "Leave this room? You created it, so it closes for everyone."
                        : "Leave this room?",
              Look::Colour::kDanger);
        button({low.x0, low.y0, low.x0 + half, low.y1}, RoomsPart::Stay, ButtonStyle::Tonal, 0,
               "Stay", true, "");
        button({low.x1 - half, low.y0, low.x1, low.y1}, RoomsPart::LeaveNow, ButtonStyle::Danger, 0,
               "Leave Room", true, "");
        return;
    }

    const bool idle = seen.at == At::Out, named = !seen.name.empty();
    const auto row = [&](float y, RoomsPart part, const char* label, const char* tip) {
        const Rect r{c.x0 - 4.0f, y + 3.0f, c.x1 + 4.0f, y + 53.0f};
        const Target t = target(part);
        kit.Row(r, 16.0f, page.StateOf(t, idle), false);
        const float w = kit.TextMid(c.x0 + 24.0f, r.Cy(), Type::Body, Tok::kOnSurface, label, 0,
                                    idle ? 1.0f : kDisabledContent);
        page.Hit(r, idle ? t : Target{id, kLabelIndex});
        page.Tip(t, r, tip);
        return Rect{c.x0 + 24.0f + w + 14.0f, r.Cy() - 20.0f, c.x1 - 24.0f, r.Cy() + 20.0f};
    };
    const Rect name = row(c.y0, RoomsPart::Name, "Your Name", "The name the others in a room see.");
    const std::string mine = named ? seen.name : "Choose";
    kit.Button({name.x1 - kit.TextWidth(Type::Label, mine) - 48.0f, name.y0, name.x1, name.y1},
               ButtonStyle::Tonal, 0, mine, page.StateOf(target(RoomsPart::Name), idle));
    const Rect ask = row(c.y0 + 56.0f, RoomsPart::Internet, "Let Friends Join over the Internet",
                         "Asks your router to open the room's port, and to close it with the "
                         "room.");
    kit.Switch(ask, seen.internet, page.StateOf(target(RoomsPart::Internet), idle));

    const float y = c.y0 + 126.0f;
    const char* const why = named ? "" : "Choose your name first.";
    button({c.x0, y, c.x0 + half, y + kButtonH}, RoomsPart::Create, ButtonStyle::Filled, 0,
           "Create Room", idle && named, "Then it shows a code for your friends.", why);
    button({c.x1 - half, y, c.x1, y + kButtonH}, RoomsPart::Join, ButtonStyle::Filled, 0,
           "Join Room", idle && named, "With a friend's room code or address.", why);
    const bool failed = idle && !seen.says.empty();
    Words(kit, c, y + kButtonH + 16.0f, !seen.says.empty() ? seen.says : kWhere,
          failed ? Look::Colour::kDanger : Tok::kOnSurface);
}

} // namespace UprisingVr::Menu

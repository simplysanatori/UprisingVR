// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>
#include "uprising_vr/one_screen/hud/battle_plan.h"
#include "uprising_vr/one_screen/hud/make_room.h"
#include "video_core/kiu_powers.h"

namespace UprisingVr::Hud {

namespace {

namespace One = VideoCore::KiuOneScreen;
namespace K2 = VideoCore::KiuHud2;
namespace KP = VideoCore::KiuPowers;
using K2::Together;

constexpr std::size_t At(Part p) {
    return static_cast<std::size_t>(p);
}

constexpr float kEdge = 2.0f, kGap = 4.0f;
constexpr float kPowersSize = 0.75f, kHeartsSize = 0.8f, kHeldSize = 1.0f, kPopupSize = 0.75f,
                kQuitSize = 0.55f, kClockSize = 0.62f, kPlayersSize = 0.68f, kTabsSize = 0.7f,
                kBackSize = 0.8f;
/// The list with its name under it (KP::BelowRow), in the strip's pixels.
constexpr Box kPowers{0.0f, KP::kTop, KP::kWide, 230.0f};
/// Where the game takes a touch for one of the three powers (0xA17778 in the European game); beside
/// it, still in the list, it does nothing with one.
constexpr Box kPick{9.0f, 200.0f, 124.0f, 236.0f};
/// So far beside the list in the picture is still on it: the trigger uses the middle power there.
constexpr float kBeside = 6.0f;
/// All of the way the pop-up slides in on.
constexpr Box kPopup{14.0f, 112.0f, 310.0f, 196.0f};
constexpr Box kIllustration{0.0f, 56.0f, 320.0f, 184.0f};
constexpr float kIllustrationWide = 150.0f, kIllustrationMost = 200.0f;
/// UprisingHack's half in the corners, more where two whole ones have room beside the words.
constexpr float kPortraitWide = 256.0f;
constexpr float kPortraitSize = 0.5f, kPortraitMost = 0.7f, kPortraitLeast = 0.16f;
constexpr float kPortraitInFilm = 0.42f, kPortraitFade = 0.14f;
/// The hearts' card has no upper edge of its own, "You got treasure!" sits on its card's.
constexpr float kCardRise = 0.12f, kHeadingDown = 7.0f;

Box OnScreen(const Box& b) {
    return {std::max(b.x0, 0.0f), std::max(b.y0, 0.0f), std::min(b.x1, 320.0f),
            std::min(b.y1, One::kHigh)};
}

/// How much of the width the powers, the hearts and what is under them may take, each side.
constexpr float kSide = 0.32f;
float SizeOf(const Look& look) {
    return std::clamp(look.size, 0.4f, 2.0f);
}
/// The powers', or the special attack's: that has no opacity of its own without the others.
float SolidOf(const Look& look) {
    return look.powers == PowerMenu::Off ? 1.0f : look.powers_opacity;
}
/// The special attack's icon.
Box Icon(Box from) {
    from.y0 += 1.0f; // the sheet's next piece shows along its top when it is drawn larger
    return from;
}

/// In a picture `wide` x `high` pixels, both at least the game's: with the powers under the health
/// bar.
Plan Usual(const In& in, const Look& look, float wide, float high) {
    Plan plan{};
    // The practice arena has the match's rules there instead of a health bar and a score.
    const bool arena = in.room == Together::Arena;
    const float row_foot = arena ? kRulesFoot : kRowFoot, first_top = row_foot + 2.0f;
    if (!in.at[At(Part::Quit)].Empty()) { // small: the film shows things all over
        const Box from = in.at[At(Part::Quit)];
        plan[At(Part::Quit)] = {
            from,
            {kEdge, kEdge, kEdge + from.Width() * kQuitSize, kEdge + from.Height() * kQuitSize},
            1.0f};
    }
    const float middle = 0.5f * wide, words_top = high - kWordsHigh;
    const float size = SizeOf(look);
    const auto there = [&](Part p) {
        const bool match = p == Part::Clock || p == Part::Team || p == Part::Others;
        return !in.at[At(p)].Empty() && (p != Part::Powers || look.powers != PowerMenu::Off) &&
               (p != Part::Power || look.special) && (!match || look.match);
    };
    const auto put = [&](Part p, const Box& from, float x, float y, float k, float opacity,
                         float fade = 0.0f) {
        plan[At(p)] = {from, {x, y, x + from.Width() * k, y + from.Height() * k}, opacity, fade};
        return plan[At(p)].to;
    };

    // Left, under the health bar: the list on land, the special attack in the air. The room it is
    // held to leaves the middle to the pop-up.
    const float side = kSide * wide;
    float left_foot = row_foot, left_edge = 0.0f;
    // A boss's card is up in its film: no powers to pick then (the game greys them).
    const bool film = there(Part::Boss) && in.boss == Boss::Shown;
    // In a match its players are under the list: as large as asked for as long as both fit.
    float list_k = std::min(kPowersSize * size, side / kPowers.Width()),
          team_k = std::min(kPlayersSize * size, side / K2::kTeam.Width());
    if (there(Part::Team)) {
        const float listed = there(Part::Powers) ? kPowers.Height() * list_k : 0.0f;
        const float fit = (words_top - kGap - first_top) / (listed + K2::kTeam.Height() * team_k);
        list_k *= std::min(fit, 1.0f);
        team_k *= std::min(fit, 1.0f);
    }
    if (there(Part::Powers) && !film) {
        const float k = list_k;
        const Box to =
            put(Part::Powers, kPowers, kEdge, first_top, k, look.opacity * SolidOf(look));
        left_foot = to.y1;
        left_edge = to.x1;
    }
    if (there(Part::Power) && !film) {
        const Box from = Icon(in.at[At(Part::Power)]);
        const float k = std::min(kPowersSize * size, side / from.Width());
        const Box to = put(Part::Power, from, kEdge, first_top, k, look.opacity * SolidOf(look));
        left_foot = std::max(left_foot, to.y1);
        left_edge = std::max(left_edge, to.x1);
    }
    // Under them what is at work on Pit, by the time it still is (video_core/kiu_effects.h).
    const float list_foot = left_foot;
    if (there(Part::Effects) && !film) {
        const Box from = in.at[At(Part::Effects)];
        const float top = left_foot > row_foot ? left_foot + kGap : first_top;
        const float room = (words_top - kGap - top) / from.Height();
        const float k = std::min({kPowersSize * size, side / from.Width(), room});
        const Box to = put(Part::Effects, from, kEdge, top, k, look.opacity);
        left_foot = to.y1;
        left_edge = std::max(left_edge, to.x1);
    }

    // A match's players: the left column under the powers, the right one under the score, both as
    // large. Their whole box, so nothing moves as a bubble comes over one of them.
    if (there(Part::Team)) {
        const float top = std::max(left_foot, first_top);
        team_k = std::min(team_k, (words_top - kGap - top) / K2::kTeam.Height());
        const Box to = put(Part::Team, K2::kTeam, 0.0f, top, team_k, look.opacity);
        left_foot = to.y1;
        left_edge = std::max(left_edge, to.x1);
    }

    // Right, under the score: the hearts, the item held under them.
    float right_foot = row_foot, right_edge = wide;
    if (there(Part::Others)) {
        const Box to = put(Part::Others, K2::kOthers, wide - K2::kOthers.Width() * team_k,
                           first_top, team_k, look.opacity);
        right_foot = to.y1;
        right_edge = to.x0;
    }
    if (there(Part::Tabs)) { // to press them, so whatever the HUD's size is
        const Box& from = K2::kTabs;
        put(Part::Tabs, from, wide - kEdge - from.Width() * kTabsSize, first_top, kTabsSize, 1.0f);
    }
    if (there(Part::Back)) { // at the left, over the words and the training's counters
        put(Part::Back, K2::kBack, kEdge, words_top - kEdge - K2::kBack.Height() * kBackSize,
            kBackSize, 1.0f);
    }
    if (there(Part::Hearts)) {
        const Box from = in.at[At(Part::Hearts)];
        const float k = std::min(kHeartsSize * size, side / from.Width());
        const Box to = put(Part::Hearts, from, wide - from.Width() * k, first_top, k, look.opacity);
        plan[At(Part::Hearts)].rise = kCardRise;
        right_foot = to.y1;
        right_edge = to.x0;
    }
    if (there(Part::Held)) {
        const Box from = in.at[At(Part::Held)];
        const float k = kHeldSize * std::min(size, 1.5f);
        const Box to = put(Part::Held, from, wide - kEdge - from.Width() * k, right_foot + kGap, k,
                           look.opacity);
        right_foot = to.y1;
        right_edge = std::min(right_edge, to.x0);
    }

    // The middle: in the health bar's row where there is room between it and the score.
    float middle_top = 6.0f;
    const auto centred = [&](Part p, const Box& from, float k) {
        const float half = 0.5f * from.Width();
        // In the row's height, or under it beside what is there.
        const float in_row =
            std::min(middle - kBarWide - kGap, wide - kScoreWide - kGap - middle) / half;
        const float under = std::min(middle - left_edge - kGap, right_edge - kGap - middle) / half;
        if (in_row >= k && (under >= k || middle_top + from.Height() * k <= first_top)) {
            // as it is
        } else {
            middle_top = std::max(middle_top, first_top);
            k = std::min(k, under);
        }
        const Box to = put(p, from, middle - half * k, middle_top, k, look.opacity);
        middle_top = to.y1 + kGap;
    };
    if (there(Part::Clock)) {
        middle_top = kEdge;
        centred(Part::Clock, K2::kClock, kClockSize * size);
    }
    if (there(Part::Boss)) {
        const bool shown = in.boss == Boss::Shown; // no health bar then
        const Box from = in.at[At(Part::Boss)];
        const float k = shown ? 0.4f : 0.5f;
        if (shown) {
            const Box to = put(Part::Boss, from, middle - 0.5f * from.Width() * k, middle_top, k,
                               look.opacity);
            middle_top = to.y1 + kGap;
        } else {
            centred(Part::Boss, from, k);
        }
    }
    const float popup_size = kPopupSize * std::min(size, 1.25f);
    if (there(Part::Popup)) {
        centred(Part::Popup, kPopup, popup_size);
        plan[At(Part::Popup)].heading = kHeadingDown;
    }

    // The talk's pictures.
    if (!(look.portraits > 0.0f)) {
        return plan;
    }
    if (there(Part::Illustration)) {
        const float across = std::clamp(0.3f * wide, kIllustrationWide, kIllustrationMost);
        const float k = std::min(across / kIllustration.Width(),
                                 (words_top - kGap - right_foot - kGap) / kIllustration.Height());
        put(Part::Illustration, kIllustration, wide - kEdge - kIllustration.Width() * k,
            right_foot + kGap, k, look.portraits);
        // The pop-up is there for a moment only, so it gives way: to the left of it, under what is
        // on the left or under both, where it stays the largest, as near the middle as it can.
        const Box at = plan[At(Part::Illustration)].to;
        const Box was = plan[At(Part::Popup)].to;
        if (there(Part::Popup) && was.x1 + kGap > at.x0 && was.y0 < at.y1 + kGap &&
            at.y0 < was.y1 + kGap) {
            const float foot = words_top - kGap;
            const float left = std::max(left_edge, was.y0 < first_top ? kBarWide : 0.0f) + kGap;
            const float under = std::max(left_foot + kGap, was.y0);
            const Box rooms[] = {{left, was.y0, at.x0 - kGap, foot},
                                 {kEdge, under, at.x0 - kGap, foot},
                                 {kEdge, std::max(under, at.y1 + kGap), wide - kEdge, foot}};
            const auto size_in = [&](const Box& room) {
                return std::min(
                    {popup_size, room.Width() / kPopup.Width(), room.Height() / kPopup.Height()});
            };
            const Box& room = *std::max_element(
                std::begin(rooms), std::end(rooms),
                [&](const Box& a, const Box& b) { return size_in(a) < size_in(b); });
            const float popup_k = size_in(room), across = kPopup.Width() * popup_k;
            put(Part::Popup, kPopup,
                std::clamp(middle - 0.5f * across, room.x0, std::max(room.x0, room.x1 - across)),
                room.y0, popup_k, look.opacity);
            plan[At(Part::Popup)].heading = kHeadingDown;
        }
    }
    if (there(Part::PortraitLeft) || there(Part::PortraitRight)) {
        const float top = std::max(list_foot, right_foot) + kGap;
        // In the picture's lower corners, the words in front of them (renderer_vulkan_kiu_one_
        // screen.cpp). Above the film's words and the training's counters, where the figure's cut
        // edge fades out.
        const bool in_corner = !in.film && (!look.foot || look.places[Placed::Portraits].Any());
        const float foot = in_corner ? high : words_top - 2.0f;
        const float fade = in_corner ? 0.0f : kPortraitFade;
        const float usual = in.film ? kPortraitInFilm
                                    : std::clamp((middle - kWordsAside) / kPortraitWide,
                                                 kPortraitSize, kPortraitMost);
        float k = std::min(usual * std::min(size, 1.0f), (foot - top) / One::kHigh) *
                  std::clamp(look.portrait_size, 0.5f, 1.0f);
        if (film) { // beside the card, which is down to where the heads are
            k = std::min(k, (plan[At(Part::Boss)].to.x0 - kGap) / kPortraitWide);
        }
        // The left one keeps its size when something is at work on Pit: beside that, or under it
        // where that leaves it more.
        const Box work = plan[At(Part::Effects)].to;
        float left_k = k, left_x = 0.0f;
        if (!work.Empty() && foot - One::kHigh * k < work.y1 + kGap) {
            const float x = work.x1 + kGap;
            const float under = std::min(k, (foot - work.y1 - kGap) / One::kHigh);
            // Out of its corner it isn't behind the words either.
            const float beside = in_corner ? middle - kWordsAside - kGap - x : middle - x;
            left_k = std::min(k, beside / kPortraitWide);
            left_x = x;
            if (under >= left_k) {
                left_k = under;
                left_x = 0.0f;
            }
        }
        const auto portrait = [&](Part p, bool right) {
            const float size_k = right ? k : left_k;
            Box from = OnScreen(in.at[At(p)]);
            from.y0 = 0.0f;
            from.y1 = One::kHigh;
            // The How to Play film draws the console's controls in its lower right corner: there
            // both are at the left, as they stand on the lower screen.
            const float x = in.film ? from.x0 * k : right ? wide - from.Width() * k : left_x;
            put(p, from, x, foot - One::kHigh * size_k, size_k, look.portraits, fade);
        };
        if (there(Part::PortraitLeft)) {
            portrait(Part::PortraitLeft, false);
        }
        if (there(Part::PortraitRight)) {
            portrait(Part::PortraitRight, true);
        }
    }
    return plan;
}

Box Shifted(const Box& b, float x, float y) {
    return {b.x0 + x, b.y0 + y, b.x1 + x, b.y1 + y};
}
/// As far as there is picture.
Box Within(const Box& b, float wide, float high, float edge = 0.0f) {
    const float x = std::clamp(b.x0, edge, std::max(edge, wide - edge - b.Width()));
    const float y = std::clamp(b.y0, edge, std::max(edge, high - edge - b.Height()));
    return Shifted(b, x - b.x0, y - b.y0);
}

/// With the powers, or the special attack in the air, where Power Menu has them, and each part
/// where the player has it.
Plan Lay(const In& in, const Look& look, float wide, float high) {
    const bool list = !in.at[At(Part::Powers)].Empty() && look.powers != PowerMenu::Off;
    const Part own = list ? Part::Powers : Part::Power;
    const bool there = list || (!in.at[At(Part::Power)].Empty() && look.special);
    const bool usual =
        look.powers == PowerMenu::Off ||
        (look.powers == PowerMenu::HealthBar && look.across == 0.0f && look.height == 0.0f);
    const bool elsewhere =
        !usual && there && !(!in.at[At(Part::Boss)].Empty() && in.boss == Boss::Shown);
    const bool places = !in.film && look.places.Any();
    if (!elsewhere && !places) {
        return Usual(in, look, wide, high);
    }
    In rest = in;
    if (elsewhere) {
        rest.at[At(Part::Powers)] = rest.at[At(Part::Power)] = {};
    }
    Plan plan = Usual(rest, look, wide, high);

    // The game's own, which nothing is over.
    const bool arena = in.room == Together::Arena;
    const GameParts game = GamePartsFor(places && !arena ? look.places : Places{}, wide, high);
    const bool rows_moved = game.bar_moved.Any() || game.score_moved.Any();

    // What the player has moved is out of its row, the others close up. What follows the health
    // bar or the score goes with it.
    constexpr std::pair<Part, Placed> kOwnPlace[] = {{Part::Hearts, Placed::Hearts},
                                                     {Part::Held, Placed::Held},
                                                     {Part::Effects, Placed::Effects}};
    if (places) {
        const Plan whole = plan;
        for (const auto& [part, placed] : kOwnPlace) {
            if (look.places[placed].Any()) {
                rest.at[At(part)] = {};
            }
        }
        plan = Usual(rest, look, wide, high);
        for (const auto& [part, placed] : kOwnPlace) {
            if (look.places[placed].Any()) {
                plan[At(part)] = whole[At(part)];
            }
        }
        const auto follow = [&](Part part, const Move& move) {
            Box& to = plan[At(part)].to;
            if (!to.Empty() && move.Any()) {
                to = Within(Shifted(to, move.across * wide, -move.up * high), wide, high);
            }
        };
        for (const Part part : {Part::Powers, Part::Power, Part::Effects}) {
            follow(part, game.bar_moved);
        }
        for (const Part part : {Part::Hearts, Part::Held}) {
            follow(part, game.score_moved);
        }
    }
    const float middle = 0.5f * wide, words_top = high - kWordsHigh;
    const float under_row = (arena ? kRulesFoot : kRowFoot) + kEdge;
    std::vector<Taken> taken;
    const auto keep = [&taken](const Box& b) { taken.push_back({b, kEdge}); };
    if (arena) {
        keep({0.0f, 0.0f, wide, kRulesFoot});
    } else {
        keep(game.bar);
        keep(game.score);
    }
    const std::size_t rows = taken.size(), words = rows;
    keep(look.foot ? Box{0.0f, high - kFootHigh, wide, high} : game.words);
    const bool words_moved = game.words_moved.Any();
    if (look.foot && words_moved) {
        keep(game.words);
    }

    // One that moves keeps off the reticle too, where there is another place.
    const Taken reticle = Reticle(wide, high);
    const Box picture{0.0f, 0.0f, wide, high};
    const auto nearest = [&](const Box& to, const Box& room, float side, bool on_foot) {
        taken.push_back(reticle);
        auto place = Nearest(to, room, taken, side, on_foot);
        taken.pop_back();
        return place ? place : Nearest(to, room, taken, side, on_foot);
    };
    // What the player has moved, and what follows it, doesn't jump as something comes along the
    // foot: the marks of where a shot comes from do for a moment.
    const auto over_foot = [&](const auto& place) {
        const Box was = std::exchange(taken[words].box, game.words);
        const Box to = place();
        taken[words].box = was;
        return to;
    };
    // Where the player has it, but for the game's own and what he has there already: as large if
    // that can be.
    const auto put_there = [&](const Box& wish) {
        return over_foot([&] {
            const Box to = Within(wish, wide, high);
            if (Free(to, taken)) {
                return to;
            }
            const auto whole = Nearest(to, picture, taken, 0.5f, false, 1.0f);
            return (whole ? whole : Nearest(to, picture, taken, 0.5f, false)).value_or(to);
        });
    };
    const auto follows = [&](Part p) {
        return p == Part::Powers || p == Part::Power || p == Part::Effects ? game.bar_moved.Any()
               : p == Part::Hearts || p == Part::Held                      ? game.score_moved.Any()
                                                                           : false;
    };

    if (elsewhere) {
        const Box from = list ? kPowers : Icon(in.at[At(Part::Power)]);
        const float k = std::min(kPowersSize * SizeOf(look), kSide * wide / from.Width());
        const float w = from.Width() * k, h = from.Height() * k;
        const float between = wide - kScoreWide - kBarWide;
        float x = kEdge, y = under_row;
        if (look.powers == PowerMenu::Score) {
            x = wide - kEdge - w;
        } else if (look.powers == PowerMenu::Middle && arena) {
            x = middle - 0.5f * w;
        } else if (look.powers == PowerMenu::Middle) {
            x = kBarWide + 0.5f * (between - w);
            y = w + 2.0f * kGap <= between ? kEdge : under_row;
        }
        const float base_x = x, base_y = y;
        x = std::clamp(x + look.across * wide, kEdge, wide - kEdge - w);
        float top = kEdge, foot = words_top - kGap - h;
        const auto across = [&](const Box& b) { return !b.Empty() && b.x0 < x + w && x < b.x1; };
        for (std::size_t i = 0; i < rows; ++i) {
            top = across(taken[i].box) ? under_row : top;
        }
        // What is to be pressed keeps its place.
        if (const Box& tabs = plan[At(Part::Tabs)].to; across(tabs)) {
            top = tabs.y1 + kGap;
        }
        if (const Box& back = plan[At(Part::Back)].to; across(back)) {
            foot = back.y0 - kGap - h;
        }
        y = std::clamp(y - look.height * high, top, std::max(top, foot));
        Box at{x, y, x + w, y + h};
        if (rows_moved || words_moved) {
            if (look.powers == PowerMenu::HealthBar) {
                at = {game.bar.x0 + kEdge, game.bar.y1 + kEdge, 0.0f, 0.0f};
            } else if (look.powers == PowerMenu::Score) {
                at = {game.score.x1 - kEdge - w, game.score.y1 + kEdge, 0.0f, 0.0f};
            } else {
                at = {base_x, base_y, 0.0f, 0.0f};
            }
            at = {at.x0, at.y0, at.x0 + w, at.y0 + h};
            at = put_there(
                Within(Shifted(at, look.across * wide, -look.height * high), wide, high, kEdge));
        }
        plan[At(own)] = {from, at, look.opacity * SolidOf(look)};
        taken.push_back({at, kGap, true});
    }
    for (const auto& [part, placed] : kOwnPlace) {
        One::Place& place = plan[At(part)];
        const Move& move = look.places[placed];
        if (!places || !move.Any() || !(place.opacity > 0.0f) || place.to.Empty()) {
            continue;
        }
        place.to = put_there(Shifted(place.to, move.across * wide, -move.up * high));
        taken.push_back({place.to, kGap, true});
    }
    const auto placed_already = [&](Part p) {
        return (elsewhere && p == own) ||
               (places &&
                std::any_of(std::begin(kOwnPlace), std::end(kOwnPlace), [&](const auto& one) {
                    return one.first == p && look.places[one.second].Any();
                }));
    };

    // Each stays where it is while that is free.
    for (const Part p :
         {Part::Tabs, Part::Back, Part::Powers, Part::Power, Part::Clock, Part::Others, Part::Team,
          Part::Hearts, Part::Effects, Part::Boss, Part::Held, Part::Illustration, Part::Popup}) {
        One::Place& place = plan[At(p)];
        if (!(place.opacity > 0.0f) || place.to.Empty() || placed_already(p)) {
            continue;
        }
        const auto make_way = [&] {
            if (Free(place.to, taken)) {
                return place.to;
            }
            const float at_middle = 0.5f * (place.to.x0 + place.to.x1) - middle;
            const float side = std::abs(at_middle) < 0.1f * wide ? 0.5f
                               : at_middle < 0.0f                ? 0.0f
                                                                 : 1.0f;
            return nearest(place.to, picture, side, false).value_or(place.to);
        };
        place.to = follows(p) ? over_foot(make_way) : make_way();
        taken.push_back({place.to, kGap});
    }
    // Both columns of a match as large.
    One::Place &team = plan[At(Part::Team)], &others = plan[At(Part::Others)];
    if (!team.to.Empty() && !others.to.Empty()) {
        const float size =
            std::min(team.to.Width() / team.from.Width(), others.to.Width() / others.from.Width());
        team.to = {team.to.x0, team.to.y0, team.to.x0 + team.from.Width() * size,
                   team.to.y0 + team.from.Height() * size};
        others.to = {others.to.x1 - others.from.Width() * size, others.to.y0, others.to.x1,
                     others.to.y0 + others.from.Height() * size};
    }
    // The pop-up may be over a portrait's empty corner for its moment.
    if (!plan[At(Part::Popup)].to.Empty()) {
        taken.pop_back();
    }
    const bool in_corner = !look.foot && !in.film;
    if (const Move& move = look.places[Placed::Portraits]; places && move.Any()) {
        // Both by as much, as far as there is picture and never past each other. The words are in
        // front of them wherever they are; what else is there makes them smaller.
        Box &left = plan[At(Part::PortraitLeft)].to, &right = plan[At(Part::PortraitRight)].to;
        const auto shift = [&](const Box& b) {
            return b.Empty() ? b
                             : Within(Shifted(b, move.across * wide, -move.up * high), wide, high);
        };
        left = shift(left);
        right = shift(right);
        if (!left.Empty() && !right.Empty() && left.x1 > right.x0) {
            if (move.across > 0.0f) {
                left = Shifted(left, right.x0 - left.x1, 0.0f);
            } else {
                right = Shifted(right, left.x1 - right.x0, 0.0f);
            }
        }
        taken[words].box = {};
        if (look.foot && words_moved) {
            taken[words + 1].box = {};
        }
        for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
            One::Place& place = plan[At(p)];
            if (place.to.Empty()) {
                continue;
            }
            if (!Free(place.to, taken)) {
                const float side = p == Part::PortraitRight ? 1.0f : 0.0f;
                auto to = InPlace(place.to, taken, side, 0.5f);
                to = to ? to : nearest(place.to, picture, side, false);
                to = to ? to : Nearest(place.to, picture, taken, side, false, 0.1f);
                place.to = to.value_or(place.to);
            }
            if (place.to.y1 < high - 0.5f) {
                place.fade = kPortraitFade;
            }
            taken.push_back({place.to, kEdge});
        }
        return plan;
    }
    for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
        One::Place& place = plan[At(p)];
        const bool right = p == Part::PortraitRight;
        const float side = right ? 1.0f : 0.0f;
        const Box half{right ? middle : 0.0f, 0.0f, right ? wide : middle, high};
        // At its edge, as long as it is large enough there. In the corner the words are in front of
        // it, so it only gets smaller there: anywhere else it would be behind their middle.
        std::optional<Box> to;
        const Box said = taken[words].box;
        if (in_corner && !words_moved) {
            taken[words].box = {};
        }
        if (place.to.Empty() || Free(place.to, taken)) {
            taken[words].box = said;
            continue;
        }
        if (in_corner) {
            const float usual = place.to.Width();
            to = InPlace(place.to, taken, side,
                         std::min(0.5f, kPortraitLeast * kPortraitWide / usual));
        } else {
            to = nearest(place.to, {place.to.x0, 0.0f, place.to.x1, high}, side, true);
        }
        taken[words].box = said;
        if (to && (in_corner || to->Width() >= 0.5f * place.to.Width())) {
            place.to = *to;
            continue;
        }
        // Beside the words or above them, whichever leaves it larger, else in the air.
        to = nearest(place.to, half, side, true);
        Box above = place.to;
        above.y0 -= above.y1 - (words_top - kEdge);
        above.y1 = words_top - kEdge;
        const Box& other = plan[At(right ? Part::PortraitLeft : Part::PortraitRight)].to;
        for (const bool on_foot : {true, false}) {
            taken.push_back({other, kEdge});
            const auto next = nearest(above, on_foot ? half : picture, side, on_foot);
            taken.pop_back();
            if (next && (!to || next->Width() > 1.2f * to->Width())) {
                to = next;
                place.fade = kPortraitFade;
            }
        }
        place.to = to.value_or(place.to);
    }
    return plan;
}

} // namespace

Plan PlanFor(const In& in, const Look& look) {
    // Less wide than the game's own it is as wide, and higher.
    const float narrow = std::min(in.wide, 1.0f);
    Plan plan = Lay(in, look, One::kWide * std::max(in.wide, 1.0f), One::kHigh / narrow);
    for (One::Place& place : plan) {
        place.to = {place.to.x0 * narrow, place.to.y0 * narrow, place.to.x1 * narrow,
                    place.to.y1 * narrow};
    }
    return plan;
}

std::optional<std::pair<float, float>> TouchAt(const Plan& plan, float x, float y, Part* on) {
    if (const Box& quit = plan[At(Part::Quit)].to;
        x >= quit.x0 && x < quit.x1 && y >= quit.y0 && y < quit.y1) {
        if (on) {
            *on = Part::Quit;
        }
        const Box& from = plan[At(Part::Quit)].from;
        return std::pair{from.x0 + (x - quit.x0) / quit.Width() * from.Width(),
                         from.y0 + (y - quit.y0) / quit.Height() * from.Height()};
    }
    // The powers last: beside them is still on them, where nothing else is.
    for (const Part p : {Part::Power, Part::Tabs, Part::Back, Part::Powers}) {
        const One::Place& place = plan[At(p)];
        const float more = p == Part::Powers ? kBeside : 0.0f;
        if (!(place.opacity > 0.0f) || place.to.Empty() || place.from.Empty() ||
            x < place.to.x0 - more || x >= place.to.x1 + more || y < place.to.y0 - more ||
            y >= place.to.y1) {
            continue;
        }
        if (on) {
            *on = p;
        }
        const float bx = place.from.x0 + (x - place.to.x0) / place.to.Width() * place.from.Width();
        float by = place.from.y0 + (y - place.to.y0) / place.to.Height() * place.from.Height();
        if (p == Part::Powers) { // the row, not its name; back to where the game has it
            by += KP::kRowTop - static_cast<float>(KP::kTop);
            const float foot = more / place.to.Height() * place.from.Height();
            if (by >= KP::kRowTop + KP::kRowHigh + foot) {
                return std::nullopt;
            }
            return std::pair{std::clamp(bx, kPick.x0, kPick.x1),
                             std::clamp(by, kPick.y0, kPick.y1)};
        }
        return std::pair{bx, by};
    }
    return std::nullopt;
}

} // namespace UprisingVr::Hud

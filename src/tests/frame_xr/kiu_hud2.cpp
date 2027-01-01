// Copyright 2026 AzaharFrame contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <bit>
#include <cmath>
#include <map>
#include <vector>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "frame_xr/kiu_hud2.h"
#include "video_core/kiu_hud.h"
#include "video_core/kiu_hud2.h"
#include "video_core/kiu_powers.h"
#include "video_core/kiu_talk.h"
#include "video_core/xr_layer_limit.h"

using namespace FrameXr::Kiu;
namespace K2 = VideoCore::KiuHud2;
using Catch::Approx;

namespace {
/// The game's memory as the hooks read it: a word not set is not mapped.
struct Memory {
    std::map<uint32_t, uint32_t> words;
    bool Read32(uint32_t addr, uint32_t& value) const {
        const auto it = words.find(addr);
        if (it == words.end()) {
            return false;
        }
        value = it->second;
        return true;
    }
    void Float(uint32_t addr, float f) {
        words[addr] = std::bit_cast<uint32_t>(f);
    }
    void WriteData(uint32_t addr, uint32_t value) {
        words[addr] = value;
    }
};
constexpr uint32_t kCtx = 0x14155330, kList = 0x14200000, kVerts0 = 0x14300000,
                   kVerts1 = 0x14310000, kPopup = 0x14400000;

/// A quad at x, y (w x h) in buffer 1, as the game's add-quad writes its corners.
void Quad(Memory& m, uint32_t q, float x, float y, float w, float h) {
    const float xs[4] = {x, x + w, x, x + w}, ys[4] = {y, y, y + h, y + h};
    for (uint32_t k = 0; k < 4; ++k) {
        const uint32_t at = kVerts1 + q * Hud2::kQuadBytes + k * Hud2::kVertexBytes;
        m.Float(at, xs[k]);
        m.Float(at + 4, ys[k]);
    }
}
constexpr uint32_t State(uint32_t texture) {
    return 0x80000000u | 0x08000000u | (texture << 4);
}
constexpr uint32_t RunWord(uint32_t first, uint32_t count, uint32_t extra = 0, uint32_t flags = 0) {
    return (flags << 24) | (extra << 18) | (first << 8) | count;
}

/// The last frame: the top pass's 3 quads, then the bottom pass: the hearts' strip (texture 21, two
/// quads), a run with a matrix of its own, the item held.
Memory Frame() {
    Memory m;
    m.words[kCtx + Hud2::kList] = kList;
    m.words[kCtx + Hud2::kBufferIndex] = 1;
    m.words[kCtx + Hud2::kBuffers] = kVerts0;
    m.words[kCtx + Hud2::kBuffers + 4] = kVerts1;
    m.words[kCtx + Hud2::kTopEnd] = 3;
    m.words[kCtx + Hud2::kQuadsNow] = 9;
    std::vector<uint32_t> list = {State(2), RunWord(0, 3), State(21), RunWord(3, 2),
                                  RunWord(5, 1, 16, 1)};
    for (int i = 0; i < 16; ++i) {
        list.push_back(0x3F800000u); // its matrix: not a word of the list
    }
    list.push_back(State(2));
    list.push_back(RunWord(6, 3));
    for (uint32_t i = 0; i < list.size(); ++i) {
        m.words[kList + 4 * i] = list[i];
    }
    m.words[kCtx + Hud2::kListLength] = static_cast<uint32_t>(list.size());
    for (uint32_t q = 0; q < 3; ++q) {
        Quad(m, q, 10.0f * q, 0.0f, 8.0f, 8.0f);
    }
    Quad(m, 3, 220.0f, 4.0f, 40.0f, 16.0f);
    Quad(m, 4, 262.0f, 20.0f, 50.0f, 18.0f);
    Quad(m, 5, 0.0f, 0.0f, 100.0f, 20.0f);
    Quad(m, 6, 286.0f, 206.0f, 34.0f, 34.0f);
    Quad(m, 7, 289.0f, 209.0f, 32.0f, 32.0f);
    Quad(m, 8, 290.0f, 210.0f, 10.0f, 10.0f);
    return m;
}
Memory Fields(uint32_t flags, bool here, float popup_alpha, uint32_t held, float held_alpha) {
    Memory m;
    const uint32_t ui = kCtx + Ui::kBottom;
    m.words[ui] = flags;
    m.words[kCtx + Hud2::kPowersHere] = here ? 1 : 0;
    m.Float(ui + Hud2::kUiItemAlpha, 1.0f);
    m.Float(ui + Hud2::kUiPowerAlpha, 1.0f);
    m.words[ui + Hud2::kUiBossArt] = 0xFFFFFFFFu;
    m.Float(ui + Hud2::kUiBossShare, 0.0f);
    m.words[ui + Hud2::kUiPopup] = kPopup;
    m.Float(kPopup + Hud2::kPopupAlpha, popup_alpha);
    m.words[kPopup + Hud2::kHeld] = held;
    m.Float(kPopup + Hud2::kHeldAlpha, held_alpha);
    return m;
}
Ui::State Shown() {
    Ui::State s;
    s.known = s.shown = true;
    s.context = kCtx;
    return s;
}
} // namespace

TEST_CASE("Kid Icarus bottom HUD: the code that names the fields", "[frame_xr][kiuhud2]") {
    Memory eur, usa;
    for (const auto& c : Hud2::kCodeEur) {
        eur.words[c.addr] = c.word;
    }
    for (const auto& c : Hud2::kCodeUsaRev1) {
        usa.words[c.addr] = c.word;
    }
    CHECK(Hud2::CodeMatches(eur, false));
    CHECK_FALSE(Hud2::CodeMatches(eur, true));
    CHECK(Hud2::CodeMatches(usa, true));
    eur.words[Hud2::kCodeEur[4].addr] ^= 1; // another call
    CHECK_FALSE(Hud2::CodeMatches(eur, false));
}

TEST_CASE("Kid Icarus bottom HUD: the list's words", "[frame_xr][kiuhud2]") {
    CHECK(Hud2::IsState(State(21)));
    CHECK(Hud2::TextureOf(State(21)) == 21);
    CHECK(Hud2::TextureOf(0x80000000u | (21u << 4)) == Hud2::kNoTexture); // no texture bit
    const uint32_t w = RunWord(300, 7, 16, 1);
    CHECK_FALSE(Hud2::IsState(w));
    CHECK(Hud2::RunFirst(w) == 300);
    CHECK(Hud2::RunCount(w) == 7);
    CHECK(Hud2::RunExtra(w) == 16);
    CHECK(Hud2::RunMoved(w));
    CHECK_FALSE(Hud2::RunMoved(RunWord(1, 1)));
}

TEST_CASE("Kid Icarus bottom HUD: the bottom pass's runs", "[frame_xr][kiuhud2]") {
    Memory m = Frame();
    std::vector<Hud2::Run> runs;
    REQUIRE(Hud2::BottomRuns(m, kCtx, runs));
    REQUIRE(runs.size() == 3); // the top pass's run left out, the matrix's words skipped
    CHECK(runs[0].texture == 21);
    CHECK(runs[0].first == 3);
    CHECK(runs[0].count == 2);
    CHECK(runs[0].rect == Hud2::Rect{220.0f, 4.0f, 312.0f, 38.0f});
    CHECK(runs[1].moved);
    CHECK(runs[2].texture == 2);
    CHECK(runs[2].rect == Hud2::Rect{286.0f, 206.0f, 321.0f, 241.0f});
    SECTION("a run past the quads drawn: a frame half built") {
        m.words[kCtx + Hud2::kQuadsNow] = 7;
        CHECK_FALSE(Hud2::BottomRuns(m, kCtx, runs));
    }
    SECTION("the other buffer") {
        m.words[kCtx + Hud2::kBufferIndex] = 0;
        CHECK_FALSE(Hud2::BottomRuns(m, kCtx, runs)); // nothing mapped there
    }
    SECTION("no list") {
        m.words[kCtx + Hud2::kList] = 0;
        CHECK_FALSE(Hud2::BottomRuns(m, kCtx, runs));
    }
}

TEST_CASE("Kid Icarus bottom HUD: which piece a run is", "[frame_xr][kiuhud2]") {
    const auto of = [](float x0, float y0, float x1, float y1, bool here = true,
                       uint32_t texture = 0) {
        Hud2::Run r;
        r.rect = {x0, y0, x1, y1};
        r.texture = texture;
        return Hud2::PieceOf(r, here);
    };
    using K2::Piece;
    // Census c1 (EUR): the runs of the bottom pass in a land and an air battle.
    CHECK(of(233, 0, 320, 50) == static_cast<std::size_t>(Piece::Hearts)); // the strip's frame
    CHECK(of(215, 5, 247, 24) == static_cast<std::size_t>(Piece::Hearts)); // the heart
    CHECK(of(244, 3, 264, 44) == static_cast<std::size_t>(Piece::Hearts)); // the count
    CHECK(of(19, 11, 213, 51) == K2::kPieces);                             // the chapter's banner
    CHECK(of(1, 0, 48, 41) == K2::kPieces);
    CHECK(of(0, 176, 136, 240, true) == static_cast<std::size_t>(Piece::Item));
    CHECK(of(-2, 210, 11, 227, true) == static_cast<std::size_t>(Piece::Item));
    CHECK(of(5, 180, 126, 195, true) == static_cast<std::size_t>(Piece::Item)); // the name bubble
    CHECK(of(5, 192, 53, 240, false) == static_cast<std::size_t>(Piece::Power));
    CHECK(of(51, 220, 93, 236, false) == static_cast<std::size_t>(Piece::Power)); // its charge
    CHECK(of(0, 0, 320, 56) == K2::kPieces);   // the talk's band
    CHECK(of(0, 0, 320, 240) == K2::kPieces);  // the backdrop
    CHECK(of(69, 0, 325, 256) == K2::kPieces); // a picture
    CHECK(of(40, 65, 280, 175) == K2::kPieces); // a boss's art
    CHECK(of(-1, -1, -1, -1) == K2::kPieces);   // a quad of nothing
    // By the reference, not seen.
    CHECK(of(286, 206, 320, 240) == static_cast<std::size_t>(Piece::Held));
    CHECK(of(23, 118, 301, 191, true, 2) == static_cast<std::size_t>(Piece::Popup));
    CHECK(of(23, 118, 301, 191, true, 20) == K2::kPieces);
    Hud2::Run moved;
    moved.rect = {233, 0, 320, 50};
    moved.moved = true;
    CHECK(Hud2::PieceOf(moved, true) == K2::kPieces);
}

TEST_CASE("Kid Icarus bottom HUD: the game's tests say what is drawn", "[frame_xr][kiuhud2]") {
    Memory frame = Frame();
    std::vector<Hud2::Run> runs;
    REQUIRE(Hud2::BottomRuns(frame, kCtx, runs));
    Hud2::Asked asked;
    asked.on = true;
    const auto hearts = static_cast<std::size_t>(K2::Piece::Hearts);
    const auto held = static_cast<std::size_t>(K2::Piece::Held);
    SECTION("the strip and the item held") {
        const Hud2::Fields f = Hud2::ReadFields(Fields(0, true, 0.0f, 0x3A, 1.0f), kCtx);
        REQUIRE(f.known);
        CHECK(f.held == 0x3A);
        Hud2::Tracker t;
        const K2::Pieces p = t.Update(asked, true, Shown(), f, runs, true);
        CHECK(p.alpha[hearts] == 1.0f);
        CHECK(p.at[hearts] == K2::Box{220.0f, 4.0f, 312.0f, 38.0f});
        CHECK(p.alpha[held] == 1.0f);
        CHECK(p.at[held] == K2::Box{286.0f, 206.0f, 320.0f, 240.0f}); // held to the screen
        CHECK(p.alpha[static_cast<std::size_t>(K2::Piece::Popup)] == 0.0f);
        SECTION("a frame half built: the last place, for a while") {
            for (int i = 0; i < Hud2::kHold - 1; ++i) {
                CHECK(t.Update(asked, true, Shown(), f, {}, false).alpha[hearts] == 1.0f);
            }
            CHECK(t.Update(asked, true, Shown(), f, {}, false).alpha[hearts] == 0.0f);
        }
        SECTION("the game says it is not drawn: at once") {
            const Hud2::Fields gone = Hud2::ReadFields(Fields(0, true, 0.0f, 0, 0.0f), kCtx);
            CHECK(t.Update(asked, true, Shown(), gone, {}, true).alpha[held] == 0.0f);
        }
    }
    SECTION("none with the words on the bottom screen, the strip's own flags, paused") {
        Hud2::Tracker t;
        Ui::State talk = Shown();
        talk.talk = talk.talk_below = true;
        const Hud2::Fields f = Hud2::ReadFields(Fields(0, true, 0.0f, 0, 0.0f), kCtx);
        CHECK(t.Update(asked, true, talk, f, runs, true).alpha[hearts] == 0.0f);
        const Hud2::Fields off = Hud2::ReadFields(Fields(0x20, true, 0.0f, 0, 0.0f), kCtx);
        CHECK(t.Update(asked, true, Shown(), off, runs, true).alpha[hearts] == 0.0f);
        Ui::State paused = Shown();
        paused.paused = true;
        CHECK(t.Update(asked, true, paused, f, runs, true).alpha[hearts] == 0.0f);
        CHECK(t.Update(asked, false, Shown(), f, runs, true).alpha[hearts] == 0.0f); // no battle
    }
    SECTION("a piece's switch, the pop-up's alpha, the item box beside the Power Menu") {
        Hud2::Tracker t;
        asked.piece[hearts] = false;
        const Hud2::Fields f = Hud2::ReadFields(Fields(0, true, 0.5f, 0, 0.0f), kCtx);
        const K2::Pieces p = t.Update(asked, true, Shown(), f, runs, true);
        CHECK(p.alpha[hearts] == 0.0f);
        CHECK(p.alpha[static_cast<std::size_t>(K2::Piece::Popup)] == 0.0f); // no run of its own
        Hud2::Run popup;
        popup.rect = {23, 118, 301, 191};
        popup.texture = 2;
        Hud2::Run item;
        item.rect = {0, 176, 136, 240};
        std::vector<Hud2::Run> more = runs;
        more.push_back(popup);
        more.push_back(item);
        const K2::Pieces q = t.Update(asked, true, Shown(), f, more, true);
        CHECK(q.alpha[static_cast<std::size_t>(K2::Piece::Popup)] == 0.5f);
        CHECK(q.alpha[static_cast<std::size_t>(K2::Piece::Item)] == 1.0f);
        asked.power_menu = true;
        CHECK(t.Update(asked, true, Shown(), f, more, true)
                  .alpha[static_cast<std::size_t>(K2::Piece::Item)] == 0.0f);
    }
    SECTION("the item box on land, the power icon in the air, each not beside the Power Menu") {
        Hud2::Tracker t;
        Hud2::Run corner;
        corner.rect = {5, 192, 93, 240};
        std::vector<Hud2::Run> more = {corner};
        const auto i = static_cast<std::size_t>(K2::Piece::Item);
        const auto w = static_cast<std::size_t>(K2::Piece::Power);
        const K2::Pieces a = t.Update(asked, true, Shown(),
                                      Hud2::ReadFields(Fields(0x4000, true, 0, 0, 0), kCtx), more, true);
        CHECK(a.alpha[i] == 1.0f);
        CHECK(a.alpha[w] == 0.0f);
        const K2::Pieces b = t.Update(asked, true, Shown(),
                                      Hud2::ReadFields(Fields(0x4000, false, 0, 0, 0), kCtx), more, true);
        CHECK(b.alpha[i] == 0.0f);
        CHECK(b.alpha[w] == 1.0f);
        CHECK(b.at[w] == K2::Box{5.0f, 192.0f, 93.0f, 240.0f});
        asked.power_dots = true;
        CHECK(t.Update(asked, true, Shown(), Hud2::ReadFields(Fields(0x4000, false, 0, 0, 0), kCtx),
                       more, true)
                  .alpha[w] == 0.0f);
    }
}

TEST_CASE("Kid Icarus bottom HUD: the part in the bottom screen's image", "[frame_xr][kiuhud2]") {
    constexpr uint32_t s = 3, w = 320 * s;
    const uint32_t picture = 240 * s;
    const uint32_t powers = VideoCore::KiuPowers::ImageHeight(s, true);
    const uint32_t talk = VideoCore::KiuTalk::ImageHeight(picture, s, true);
    const uint32_t both = VideoCore::KiuTalk::ImageHeight(powers, s, true);
    for (const uint32_t without : {picture, powers, talk, both}) {
        CHECK(K2::PartIn(w, without).width == 0); // none where there is none
        const uint32_t with = K2::ImageHeight(without, s, true);
        REQUIRE(with == without + 8 + K2::kHigh * s);
        CHECK(K2::PartIn(w, with) == K2::PixelRect{0, with - K2::kHigh * s, w, K2::kHigh * s});
        CHECK(K2::Without(w, with) == without);
        // The others still find theirs, and the picture is the picture.
        CHECK(VideoCore::KiuPowers::StripIn(w, with) == VideoCore::KiuPowers::StripIn(w, without));
        CHECK(VideoCore::KiuTalk::StripIn(w, with) == VideoCore::KiuTalk::StripIn(w, without));
        CHECK(VideoCore::KiuPowers::PictureHeight(w, with) == picture);
    }
    CHECK(K2::ImageHeight(picture, s, false) == picture);
    CHECK(K2::ImageHeight(4000, s, true) == 4000); // too high: none
    // Across every 1x..8x scale, the stacked bottom swapchain stays under SteamVR's 3458 px limit.
    for (uint32_t k = 1; k <= 8; ++k) {
        const uint32_t p = VideoCore::KiuPowers::ImageHeight(k, true);
        const uint32_t t = VideoCore::KiuTalk::ImageHeight(p, k, true);
        const uint32_t h = K2::ImageHeight(t, k, true);
        CHECK(h <= 3456u);
    }
}

TEST_CASE("Kid Icarus bottom HUD: the pieces' places with the HUD", "[frame_xr][kiuhud2]") {
    VideoCore::KiuHud::Wanted wanted; // linked, 22 degrees up, HUD Size 100 %
    const VideoCore::KiuHud::Place hud =
        VideoCore::KiuHud::PlaceFor(wanted, std::tan(1.1f), std::tan(0.98f), 0.0f);
    REQUIRE(hud.on);
    const K2::Layout l = K2::LayoutFor(hud, {}, 0.6f);
    REQUIRE(l.on);
    CHECK(l.opacity == Approx(0.6f));
    // Under the HUD's row: the part's top a gap under the groups' feet.
    const float foot = hud.score_up + hud.half_up * K2::kGroupBottom;
    CHECK(l.part.up == Approx(foot - K2::kGap * hud.half_up / 120.0f));
    const float score_right = hud.score_across + hud.half_across;
    const float bar_left = hud.bar_across - hud.half_across;
    CHECK(l.part.right == Approx(score_right).margin(1e-5f));
    CHECK(l.part.left == Approx(bar_left).margin(1e-5f));
    const auto room = [&](K2::Piece p) { return l.room[static_cast<std::size_t>(p)]; };
    CHECK(room(K2::Piece::Hearts).box.x1 == Approx(1.0f));
    CHECK(room(K2::Piece::Hearts).align == K2::Align::Right);
    CHECK(room(K2::Piece::Item).box.x0 == Approx(0.0f));
    CHECK(room(K2::Piece::Held).box.y0 > room(K2::Piece::Item).box.y1); // under the item box
    for (const K2::Room& r : l.room) {
        CHECK(r.box.x0 >= -1e-5f);
        CHECK(r.box.x1 <= 1.0f + 1e-5f);
        CHECK(r.box.y0 >= -1e-5f);
        CHECK(r.box.y1 <= 1.0f + 1e-5f);
    }
    SECTION("a heart count's cut: its size, at its room's right") {
        const K2::Cut c = K2::CutFor(l, K2::Piece::Hearts, {220.0f, 4.0f, 312.0f, 38.0f});
        const float pw = l.part.right - l.part.left;
        CHECK(c.dst.x1 == Approx(1.0f));
        CHECK((c.dst.x1 - c.dst.x0) * pw ==
              Approx(92.0f * K2::kScale * hud.half_across / 200.0f));
        CHECK(c.src == K2::Box{220.0f, 4.0f, 312.0f, 38.0f});
    }
    SECTION("larger than its room: cut") {
        const K2::Cut c = K2::CutFor(l, K2::Piece::Held, {200.0f, 100.0f, 320.0f, 240.0f});
        const K2::Box& b = room(K2::Piece::Held).box;
        CHECK(c.dst.x1 == Approx(b.x1));
        CHECK(c.dst.y1 == Approx(b.y1));
        CHECK(c.src.x0 == Approx(200.0f));
        CHECK(c.src.x1 == Approx(200.0f + K2::kMost[3].Width()).margin(1e-3f));
    }
    SECTION("nothing: no cut") {
        CHECK(K2::CutFor(l, K2::Piece::Popup, {}).dst.Empty());
    }
    SECTION("clear of the powers between the bar and the score") {
        const float mid = 0.5f * (bar_left + score_right);
        const K2::ScreenRect powers{mid - 0.1f, mid + 0.1f, foot - 0.2f, foot + 0.05f};
        const K2::Layout p = K2::LayoutFor(hud, powers, 1.0f);
        // The pop-up's room now starts under the powers.
        const K2::Room& r = p.room[static_cast<std::size_t>(K2::Piece::Popup)];
        const float top = p.part.up - r.box.y0 * (p.part.up - p.part.down);
        CHECK(top < powers.down);
        CHECK(p.part.down < l.part.down);
    }
    SECTION("separate: under each") {
        VideoCore::KiuHud::Wanted apart;
        apart.linked = false;
        apart.bar_height = 10.0f;
        const VideoCore::KiuHud::Place h2 =
            VideoCore::KiuHud::PlaceFor(apart, std::tan(1.1f), std::tan(0.98f), 0.0f);
        const K2::Layout s = K2::LayoutFor(h2, {}, 1.0f);
        REQUIRE(s.on);
        CHECK(s.part.left == Approx(h2.bar_across - h2.half_across).margin(1e-5f));
        CHECK(s.part.right == Approx(h2.score_across + h2.half_across).margin(1e-5f));
    }
}

TEST_CASE("Kid Icarus bottom HUD: what is at work beside the pieces", "[frame_xr][kiuhud2]") {
    namespace KE = VideoCore::KiuEffects;
    for (const int size : {40, 100, 200}) {
        VideoCore::KiuHud::Wanted wanted;
        wanted.size = size;
        const VideoCore::KiuHud::Place hud =
            VideoCore::KiuHud::PlaceFor(wanted, std::tan(1.1f), std::tan(0.98f), 0.0f);
        const float foot = hud.score_up + hud.half_up * K2::kGroupBottom;
        const K2::ScreenRect powers{-0.1f, 0.1f, foot - 0.2f, foot + 0.05f};
        for (const K2::ScreenRect& p : {K2::ScreenRect{}, powers}) {
            const K2::Layout without = K2::LayoutFor(hud, p, 1.0f);
            CHECK(without.effects.Empty());
            CHECK(without == K2::LayoutFor(hud, p, 1.0f, K2::Boss::None, {.item = true}));
            for (const std::size_t count : {1u, 2u, 3u, 6u}) {
                for (int with_what = 0; with_what < 8; ++with_what) {
                    const bool item = with_what & 1, held = with_what & 2, popup = with_what & 4;
                    INFO("size " << size << " powers " << !p.Empty() << " count " << count
                                 << " item " << item << " held " << held << " popup " << popup);
                    const K2::Layout with =
                        K2::LayoutFor(hud, p, 1.0f, K2::Boss::None,
                                      {.count = count, .item = item, .held = held, .popup = popup});
                    const auto on_screen = [](const K2::Layout& l, const K2::Box& b) {
                        const float pw = l.part.right - l.part.left;
                        const float ph = l.part.up - l.part.down;
                        return K2::ScreenRect{l.part.left + b.x0 * pw, l.part.left + b.x1 * pw,
                                              l.part.up - b.y1 * ph, l.part.up - b.y0 * ph};
                    };
                    const K2::ScreenRect at = on_screen(with, with.effects);
                    const float px_x = hud.half_across / 200.0f, px_y = hud.half_up / 120.0f;
                    REQUIRE(with.effects_columns != 0);
                    const std::size_t rows = KE::RowsOf(count, with.effects_columns);
                    // Never small, however many, and not stretched.
                    const float k = (at.right - at.left) /
                                    (px_x * K2::kScale * KE::Wide(with.effects_columns));
                    CHECK(k >= K2::kEffectsLeast - 1e-3f);
                    CHECK(k <= 1.0f + 1e-3f);
                    CHECK((at.up - at.down) / (px_y * K2::kScale * KE::High(rows)) ==
                          Approx(k).epsilon(0.001));
                    CHECK(rows <= 2);
                    if (count == 1) {
                        CHECK(rows == 1);
                    }
                    // Within the HUD's sides, right under the bar with nothing else there.
                    CHECK(at.left >= hud.bar_across - hud.half_across - 1e-5f);
                    CHECK(at.right <=
                          hud.score_across + hud.half_across * VideoCore::KiuHud::kScoreRight + 1e-5f);
                    CHECK(at.up < foot);
                    if (p.Empty() && !item && !held && !popup && count <= 3) {
                        CHECK(at.up ==
                              Approx(hud.bar_up + hud.half_up * K2::kGroupBottom - K2::kGap * px_y)
                                  .margin(1e-5f));
                    }
                    for (std::size_t i = 0; i < K2::kPieces; ++i) {
                        if (without.room[i].box.Empty()) {
                            continue; // the boss's card: none here
                        }
                        // Every piece is where it is without it.
                        const K2::ScreenRect a = on_screen(without, without.room[i].box);
                        const K2::ScreenRect b = on_screen(with, with.room[i].box);
                        CHECK(b.left == Approx(a.left).margin(1e-5f));
                        CHECK(b.right == Approx(a.right).margin(1e-5f));
                        CHECK(b.up == Approx(a.up).margin(1e-5f));
                        CHECK(b.down == Approx(a.down).margin(1e-5f));
                        const auto piece = static_cast<K2::Piece>(i);
                        const bool there =
                            piece == K2::Piece::Hearts || (piece == K2::Piece::Popup && popup) ||
                            ((piece == K2::Piece::Item || piece == K2::Piece::Power) && item) ||
                            (piece == K2::Piece::Held && held);
                        const bool meet = at.left < b.right - 1e-5f && b.left < at.right - 1e-5f &&
                                          at.down < b.up - 1e-5f && b.down < at.up - 1e-5f;
                        CHECK_FALSE((there && meet));
                    }
                }
            }
        }
    }
}

TEST_CASE("Kid Icarus bottom HUD: what is at work also with the bottom screen on view",
          "[frame_xr][kiuhud2]") {
    CHECK(Hud2::ForEffectsAlone(nullptr, true, true));
    CHECK_FALSE(Hud2::ForEffectsAlone(nullptr, true, false)); // Azahar VR
    CHECK_FALSE(Hud2::ForEffectsAlone(nullptr, false, true));
    CHECK_FALSE(Hud2::ForEffectsAlone("0", true, true));
}

TEST_CASE("Kid Icarus bottom HUD: its settings ask for the pieces", "[frame_xr][kiuhud2]") {
    using K2::Piece;
    const auto at = [](Piece p) { return static_cast<std::size_t>(p); };
    const auto all = Hud2::PiecesWanted(true, true, true);
    for (const bool b : all) {
        CHECK(b);
    }
    const auto items_off = Hud2::PiecesWanted(true, false, true);
    CHECK(items_off[at(Piece::Hearts)]);
    CHECK_FALSE(items_off[at(Piece::Item)]);
    CHECK_FALSE(items_off[at(Piece::Power)]);
    CHECK_FALSE(items_off[at(Piece::Held)]);
    CHECK(items_off[at(Piece::Popup)]);
    const auto two_off = Hud2::PiecesWanted(false, true, false);
    CHECK_FALSE(two_off[at(Piece::Hearts)]);
    CHECK(two_off[at(Piece::Held)]);
    CHECK_FALSE(two_off[at(Piece::Popup)]);
    CHECK(two_off[at(Piece::Boss)]); // with any of them
    CHECK_FALSE(Hud2::PiecesWanted(false, false, false)[at(Piece::Boss)]);
}

TEST_CASE("Kid Icarus bottom HUD: a boss's card", "[frame_xr][kiuhud2]") {
    using K2::Region;
    // The runs of the Chapter 1 boss (EUR): the art's two tiles, then an effect over all of it.
    CHECK(K2::RegionOf(0, 0, 256, 240) == Region::Boss);
    CHECK(K2::RegionOf(256, 0, 320, 240) == Region::Boss);
    CHECK(K2::RegionOf(0, 0, 320, 240) == Region::None);
    CHECK(K2::RegionOf(77, 0, 333, 256) == Region::None); // a portrait
    CHECK(K2::RegionFor(K2::Piece::Boss) == Region::Boss);

    const auto boss = static_cast<std::size_t>(K2::Piece::Boss);
    const auto hearts = static_cast<std::size_t>(K2::Piece::Hearts);
    Memory m = Fields(0x10800000, true, 0.0f, 0, 0.0f);
    const uint32_t ui = kCtx + Ui::kBottom;
    m.words[ui + Hud2::kUiBossArt] = 0;
    m.Float(ui + Hud2::kUiBossShare, 0.8f);
    const Hud2::Fields f = Hud2::ReadFields(m, kCtx);
    REQUIRE(f.boss);
    std::vector<Hud2::Run> runs(2);
    runs[0].rect = {0, 0, 256, 240};
    runs[0].texture = 22;
    runs[1].rect = {256, 0, 320, 240};
    runs[1].texture = 26;
    Hud2::Asked asked;
    asked.on = true;
    Hud2::Tracker t;
    Ui::State state = Shown();
    state.raw_parts = 0xFFFFFFF8; // as they are shown: no health bar
    const K2::Pieces reveal = t.Update(asked, true, state, f, runs, true);
    CHECK(reveal.boss == K2::Boss::Shown);
    CHECK(reveal.alpha[boss] == 0.8f);
    CHECK(reveal.at[boss] == K2::Box{0, 0, 320, 240});
    CHECK(reveal.alpha[hearts] == 0.0f);
    state.raw_parts = 0xFFFFFFFB; // the fight: their name
    const K2::Pieces fight = t.Update(asked, true, state, f, runs, true);
    CHECK(fight.boss == K2::Boss::Fight);
    CHECK(fight.at[boss] == K2::Box{0, 0, 320, 64});
    asked.piece[boss] = false;
    CHECK(t.Update(asked, true, state, f, runs, true).boss == K2::Boss::None);
    // What is at work goes by the game, not by the pieces asked for: away in the film.
    CHECK(Hud2::InTheFight(true, state, f));
    state.raw_parts = 0xFFFFFFF8;
    CHECK_FALSE(Hud2::InTheFight(true, state, f));
    state.raw_parts = 0xFFFFFFFB;
    CHECK_FALSE(Hud2::InTheFight(false, state, f));
    for (bool Ui::State::*const not_with : {&Ui::State::page, &Ui::State::paused}) {
        Ui::State other = state;
        other.*not_with = true;
        CHECK_FALSE(Hud2::InTheFight(true, other, f));
    }
    CHECK_FALSE(Hud2::InTheFight(true, {}, f));
    CHECK_FALSE(Hud2::InTheFight(true, state, {}));
    CHECK(t.Update(asked, true, state, f, runs, true).alpha[boss] == 0.0f);

    VideoCore::KiuHud::Wanted wanted;
    const VideoCore::KiuHud::Place hud =
        VideoCore::KiuHud::PlaceFor(wanted, std::tan(1.1f), std::tan(0.98f), 0.0f);
    const float px_x = hud.half_across / 200.0f, px_y = hud.half_up / 120.0f;
    const float foot = hud.score_up + hud.half_up * K2::kGroupBottom;
    const K2::ScreenRect powers{-0.1f, 0.1f, foot - 0.2f, foot + 0.05f};
    for (const K2::ScreenRect& p : {K2::ScreenRect{}, powers}) {
        const K2::Layout without = K2::LayoutFor(hud, p, 1.0f);
        CHECK(without == K2::LayoutFor(hud, p, 1.0f, K2::Boss::None));
        CHECK(without.room[boss].box.Empty()); // nothing for it, and nothing drawn
        CHECK(K2::CutFor(without, K2::Piece::Boss, reveal.at[boss]).dst.Empty());
        const float row_top = hud.score_up + hud.half_up;
        for (const K2::Boss when : {K2::Boss::Shown, K2::Boss::Fight}) {
            const bool shown = when == K2::Boss::Shown;
            const K2::Layout with = K2::LayoutFor(hud, p, 1.0f, when);
            const float pw = with.part.right - with.part.left, ph = with.part.up - with.part.down;
            const auto up_at = [&](float y) { return with.part.up - y * ph; };
            const K2::Cut c = K2::CutFor(with, K2::Piece::Boss, shown ? reveal.at[boss] : fight.at[boss]);
            CHECK(c.src.Width() == Approx(320.0f)); // whole
            CHECK(c.src.Height() == Approx(shown ? 240.0f : 64.0f));
            CHECK(c.dst.Width() * pw == Approx((shown ? 128.0f : 160.0f) * px_x));
            CHECK(c.dst.Height() * ph == Approx((shown ? 96.0f : 32.0f) * px_y));
            if (shown) { // under the row, which is not on view then
                CHECK(up_at(c.dst.y0) < foot);
            } else { // above it
                CHECK(up_at(c.dst.y1) > row_top);
            }
            // Every other piece is where it is without it.
            for (std::size_t i = 0; i < K2::kPieces; ++i) {
                if (i == boss) {
                    continue;
                }
                const K2::Box& a = without.room[i].box;
                const K2::Box& b = with.room[i].box;
                CHECK(with.part.left + b.x0 * pw ==
                      Approx(without.part.left + a.x0 * (without.part.right - without.part.left))
                          .margin(1e-5));
                CHECK(up_at(b.y1) ==
                      Approx(without.part.up - a.y1 * (without.part.up - without.part.down))
                          .margin(1e-5));
            }
            for (const K2::Room& r : with.room) {
                CHECK(r.box.x0 >= -1e-5f);
                CHECK(r.box.x1 <= 1.0f + 1e-5f);
                CHECK(r.box.y0 >= -1e-5f);
                CHECK(r.box.y1 <= 1.0f + 1e-5f);
            }
        }
    }
}

TEST_CASE("Kid Icarus bottom HUD: drawn with the Bottom Screen Off", "[frame_xr][kiuhud2]") {
    using B = FirstPerson::BottomScreen;
    // Unset: the rule (Angel's Aim's first person, its Bottom Screen Off).
    CHECK(Hud2::OnFor(nullptr, true, B::Off));
    CHECK_FALSE(Hud2::OnFor(nullptr, true, B::Persistent));
    CHECK_FALSE(Hud2::OnFor(nullptr, true, B::Wrist));
    CHECK_FALSE(Hud2::OnFor(nullptr, false, B::Off)); // not in first person
    CHECK(Hud2::OnFor("", true, B::Off));             // any other value: the rule
    CHECK_FALSE(Hud2::OnFor("on", true, B::Wrist));
    // 0 forces it off, 1 on (with the Bottom Screen visible, out of first person too).
    CHECK_FALSE(Hud2::OnFor("0", true, B::Off));
    CHECK(Hud2::OnFor("1", true, B::Persistent));
    CHECK(Hud2::OnFor("1", true, B::Wrist));
    CHECK(Hud2::OnFor("1", false, B::Off));
}

TEST_CASE("Kid Icarus bottom HUD: whether the bottom screen has more", "[frame_xr][kiuhud2]") {
    Ui::State ui;
    ui.known = ui.shown = true;
    ui.quads = 100;
    Hud2::Fields f;
    f.known = true;
    CHECK(Hud2::OnlyPieces(ui, f, true));
    CHECK(Hud2::OnlyPieces(ui, f, false));
    const auto with = [&](auto change) {
        Ui::State other = ui;
        change(other);
        return Hud2::OnlyPieces(other, f, true);
    };
    CHECK_FALSE(with([](Ui::State& s) { s.known = false; }));
    CHECK_FALSE(with([](Ui::State& s) { s.shown = false; }));
    CHECK_FALSE(with([](Ui::State& s) { s.quads = 0; }));
    CHECK_FALSE(with([](Ui::State& s) { s.page = true; }));
    CHECK_FALSE(with([](Ui::State& s) { s.paused = true; }));
    CHECK_FALSE(with([](Ui::State& s) { s.menu = Ui::kMenuHub; }));
    CHECK_FALSE(with([](Ui::State& s) { s.raw_flags = Ui::kFlagOtherBottom; }));
    // A line of the talk on the bottom screen: fine only where the top screen has it as well.
    CHECK(with([](Ui::State& s) { s.talk = s.talk_below = true; }));
    ui.talk = ui.talk_below = true;
    CHECK_FALSE(Hud2::OnlyPieces(ui, f, false));
    ui.talk_below = false;
    f.flags = Ui::kBottomOther;
    CHECK_FALSE(Hud2::OnlyPieces(ui, f, true));
    CHECK_FALSE(Hud2::OnlyPieces(ui, {}, true));
    // Battle Results need nothing of it.
    CHECK_FALSE(Hud2::OnlyResults(ui, true));
    ui.page = ui.results = true;
    CHECK(Hud2::OnlyResults(ui, false));
    ui.talk_below = true;
    CHECK(Hud2::OnlyResults(ui, true));
    CHECK_FALSE(Hud2::OnlyResults(ui, false));
    ui.paused = true;
    CHECK_FALSE(Hud2::OnlyResults(ui, true));
}

TEST_CASE("Kid Icarus bottom HUD: where the bottom screen is known", "[frame_xr][kiuhud2]") {
    const auto knows = [](uint32_t stage, bool room, uint32_t top, uint32_t bottom) {
        Ui::State ui;
        ui.known = ui.shown = true;
        ui.raw_flags = top;
        Hud2::Fields f;
        f.known = true;
        f.flags = bottom;
        return Hud2::KnowsBelow(stage, room, ui, f);
    };
    // Chapters, in the air and on land, as read in the game: the 1st, 2nd, 9th, 18th and 22nd.
    CHECK(knows(0, false, 1, 0x10004000));
    CHECK(knows(0x100, false, 1, 0x8000000));
    CHECK(knows(0x101, false, 1, 0x8000000));
    CHECK(knows(8, false, 1, 0x18004000));
    CHECK(knows(0x111, false, 1, 0x10000000));
    CHECK(knows(0x15, false, 1, 0x10004000));
    CHECK(knows(0x100, false, 0x101, 0x18800000)); // Battle Results
    // A room has no chapter's number: its arena, its match, its end.
    CHECK(knows(Hud2::kNoStage, true, 1, 0x18002800));
    CHECK(knows(Hud2::kNoStage, true, 1, 0x18000800));
    CHECK(knows(Hud2::kNoStage, true, 1, 0x18900800));
    CHECK(knows(Hud2::kNoStage, false, 0x41, 0x10000020)); // the How to Play film
    // Reticle/Camera. The Practice Range and Try It!, with nothing else that isn't known.
    CHECK_FALSE(knows(Hud2::kNoStage, false, 0x21, 0x18000000));
    CHECK(knows(Hud2::kNoStage, false, 1, 0x18004004));
    CHECK(knows(Hud2::kNoStage, false, 1, 0x18000004));
    CHECK(knows(Hud2::kNoStage, false, 1, 0x1880000E));
    CHECK_FALSE(knows(Hud2::kNoStage, false, 0x21, 0x18000004));
    CHECK_FALSE(knows(Hud2::kNoStage, false, 1, 0x18000804));
    CHECK_FALSE(knows(Hud2::kNoStage, false, 1, 0x18000024));
    CHECK_FALSE(knows(Hud2::kNoStage, true, 1, 0x18000004));
    // And if a chapter's number were left from before.
    CHECK_FALSE(knows(0x100, false, 1, 0x18000004));
    CHECK_FALSE(knows(0x100, false, 0x21, 0x18000000));
    // An unknown page: nothing of it is known, though it looks like a chapter's battle.
    CHECK_FALSE(knows(Hud2::kNoStage, false, 1, 0x10000000));
    CHECK_FALSE(knows(0x19, false, 1, 0x10000000));
    CHECK_FALSE(knows(0x200, false, 1, 0x10000000));
    CHECK_FALSE(knows(0xFFFFFFFF, false, 1, 0x10000000));
}

TEST_CASE("Kid Icarus bottom HUD: the pause's pages that are known", "[frame_xr][kiuhud2]") {
    // The runs that tell them, as the game drew them in the first chapter, land and air, and in a
    // room's arena.
    const auto here = [](std::initializer_list<Hud2::Rect> rects) {
        std::vector<Hud2::Run> runs(1); // the backdrop
        runs[0].rect = Hud2::kScreen;
        for (const Hud2::Rect& rect : rects) {
            runs.push_back({.count = 1, .rect = rect});
        }
        return Hud2::PauseHere(runs);
    };
    using Shows = Hud2::PauseShows;
    constexpr Hud2::Rect kDim{0, 0, 320, 240}, kBack{2, 197, 49, 238};
    CHECK(here({kDim, {0, 55, 148, 111}, {35, 124, 285, 144}, {26, 119, 294, 149}}) == Shows::Own);
    CHECK(here({{35, 52, 285, 72}, {35, 79, 285, 99}, {35, 106, 285, 126}, {35, 133, 285, 153}}) ==
          Shows::Own);
    CHECK(here({kBack, {187, -20, 335, 36}, {35, 124, 285, 144}}) == Shows::Own); // the arena's
    CHECK(here({{35, 66, 285, 86}, {35, 93, 285, 113}, {35, 120, 285, 140}}) == Shows::Own);

    CHECK(here({kDim, {0, 34, 320, 172}, {35, 39, 285, 59}, {35, 66, 285, 86}, kBack}) ==
          Shows::More);
    CHECK(here({{35, 39, 285, 59}, {35, 66, 285, 86}}) == Shows::Other);
    CHECK(here({{35, 39, 285, 59}, kBack, kDim}) == Shows::Other); // something over it
    CHECK(here({kDim, {21, 36, 301, 78}, {21, 87, 301, 129}, {16, 177, 63, 218}}) == Shows::Volume);
    CHECK(here({kDim, {31, 39, 139, 215}, {175, 39, 283, 215}, {0, 216, 28, 240}}) ==
          Shows::Config);
    CHECK(here({kDim, {0, 39, 109, 215}, {106, 39, 214, 215}, {0, 216, 28, 240}}) == Shows::Config);
    CHECK(here({kDim, {14, 2, 162, 33}, {158, 2, 306, 33}, {214, 206, 321, 241}, {0, 216, 28, 240}}) ==
          Shows::Buttons);
    CHECK(here({kDim, {14, 2, 162, 33}, {0, 216, 28, 240}, kDim}) == Shows::Other);
    // Reticle/Camera (land, air), and nothing.
    CHECK(here({{42, 82, 278, 188}, {2, 0, 318, 66}, {218, 185, 320, 240}}) == Shows::Adjust);
    CHECK(here({{42, 90, 278, 180}, {2, 0, 318, 66}, {218, 185, 320, 240}, {4, 171, 216, 211}}) ==
          Shows::Adjust);
    CHECK(here({{2, 0, 318, 66}, {218, 185, 320, 240}, kDim}) == Shows::Other);
    CHECK(here({kDim, {42, 82, 278, 188}, {4, 171, 216, 211}}) == Shows::Other);
    CHECK(here({}) == Shows::Other);
}

TEST_CASE("Kid Icarus bottom HUD: a room's bottom screens", "[frame_xr][kiuhud2]") {
    using K2::Together;
    Ui::State ui;
    ui.known = ui.shown = true;
    ui.quads = 100;
    Hud2::Fields f;
    f.known = true;
    // The flags seen in the European game.
    f.flags = 0x18002800;
    CHECK(Hud2::RoomOf(true, ui, f) == Together::Arena);
    CHECK(Hud2::RoomOf(false, ui, f) == Together::None);
    f.flags = 0x18000800;
    CHECK(Hud2::RoomOf(true, ui, f) == Together::Match);
    CHECK(Hud2::OnlyPieces(ui, f, true, Together::Match));
    CHECK(Hud2::OnlyPieces(ui, f, true, Together::Arena));
    CHECK_FALSE(Hud2::OnlyPieces(ui, f, true));
    f.flags = 0x18900800;
    CHECK(Hud2::RoomOf(true, ui, f) == Together::Over);
    CHECK_FALSE(Hud2::OnlyPieces(ui, f, true, Together::Over));
    f.flags = 0; // a chapter's
    CHECK(Hud2::RoomOf(true, ui, f) == Together::None);

    const auto run = [](float x0, float y0, float x1, float y1) {
        Hud2::Run r;
        r.rect = {x0, y0, x1, y1};
        return r;
    };
    CHECK(Hud2::OptionsButton({run(0, 0, 320, 240), run(35, 124, 285, 144)}));
    CHECK(Hud2::OptionsButton({run(26, 119, 294, 149)}));                           // outlined
    CHECK_FALSE(Hud2::OptionsButton({run(0, 0, 320, 240), run(23, 77, 297, 129)})); // the names

    // Quads of a match: the clock, a row and its bubble on both sides, the powers and the frame.
    using K2::Region;
    const auto of = [](Together room, float x0, float y0, float x1, float y1) {
        return K2::RegionInRoom(room, x0, y0, x1, y1);
    };
    CHECK(of(Together::Match, 85, 5, 110, 24) == Region::Clock);
    CHECK(of(Together::Match, 133, 25, 188, 41) == Region::Clock);
    CHECK(of(Together::Match, -1, 69, 102, 93) == Region::Team);
    CHECK(of(Together::Match, 25, 74, 57, 113) == Region::Team);
    CHECK(of(Together::Match, 231, 71, 299, 78) == Region::Others);
    CHECK(of(Together::Match, 299, 72, 318, 91) == Region::Others);
    CHECK(of(Together::Match, 0, 198, 136, 240) == Region::None);
    CHECK(of(Together::Match, 0, 0, 320, 240) == Region::None);
    CHECK(of(Together::Match, 0, 60, 8, 180) == Region::None);
    CHECK(of(Together::Arena, 33, 0, 129, 29) == Region::Tabs);
    CHECK(of(Together::Arena, 128, 0, 222, 29) == Region::Tabs);
    CHECK(of(Together::Arena, 7, 33, 35, 47) == Region::None);
    CHECK(of(Together::Over, 33, 0, 129, 29) == Region::None);
}

TEST_CASE("Kid Icarus bottom HUD: whose a draw of the bottom pass is", "[frame_xr][kiuhud2]") {
    using K2::Region;
    // The owner's states and census c1 (EUR): each draw's bounds.
    CHECK(K2::RegionOf(233, 0, 320, 50) == Region::Hearts);   // the strip's card
    CHECK(K2::RegionOf(266, 29, 315, 39) == Region::Hearts);  // the hearts' count
    CHECK(K2::RegionOf(215, 5, 247, 24) == Region::Hearts);   // the intensity's mark
    CHECK(K2::RegionOf(0, 198, 136, 240) == Region::Corner);  // the powers' panel
    CHECK(K2::RegionOf(5, 192, 93, 240) == Region::Corner);   // the special attack
    CHECK(K2::RegionOf(286, 206, 320, 240) == Region::Held);  // the item held's tab
    CHECK(K2::RegionOf(289, 209, 321, 241) == Region::Held);  // and its icon
    CHECK_FALSE(K2::IsHeldIcon(0, 1));                        // the tab alone, as one is picked up
    CHECK_FALSE(K2::IsHeldIcon(0, 2));
    CHECK(K2::IsHeldIcon(1, 2));
    CHECK(K2::RegionOf(23, 118, 301, 191) == Region::Popup);  // the pop-up's card
    CHECK(K2::RegionOf(-94, 118, 184, 191) == Region::Popup); // sliding in
    CHECK(K2::RegionOf(175, 133, 284, 149) == Region::Popup); // its words
    CHECK(K2::RegionOf(36, 135, 100, 199) == Region::Popup);  // its icon
    CHECK(K2::RegionOf(290, 125, 320, 180) == Region::None);  // the wing at the right
    CHECK(K2::RegionOf(0, 0, 320, 240) == Region::None);      // the backdrop
    CHECK(K2::RegionOf(19, 11, 213, 51) == Region::None);     // the chapter's banner
    CHECK(K2::RegionOf(-5, 0, 251, 256) == Region::None);     // a portrait
    CHECK(K2::RegionOf(0, 0, 320, 56) == Region::None);       // the talk's band
    CHECK(K2::RegionOf(40, 65, 280, 175) == Region::None);    // a boss's art
    CHECK(K2::RegionOf(-1, -1, -1, -1) == Region::None);
    CHECK(K2::RegionFor(K2::Piece::Item) == Region::Corner);
    CHECK(K2::RegionFor(K2::Piece::Power) == Region::Corner);
    CHECK(K2::RegionFor(K2::Piece::Popup) == Region::Popup);
}

TEST_CASE("Kid Icarus bottom HUD: the hearts' card's colour", "[frame_xr][kiuhud2]") {
    // Census (the owner's states): the card's two quads white at 0xCC alpha, its marks opaque.
    CHECK((K2::kHeartsCard >> 24) == 0xCCu);
    CHECK((K2::kHeartsCard & 0xFFFFFFu) == 0xFFFFFFu);
}

TEST_CASE("XR images: never higher than SteamVR on the Frame takes, no strip lost",
          "[frame_xr][kiuhud2][xrlimit]") {
    namespace L = VideoCore::XrLayerLimit;
    // The crash (2026-12-07): the game at 5x, every strip on, bottom 1600x3624.
    CHECK(L::BottomHeight(5, true, true, true) == 3624u);
    for (uint32_t s = 1; s <= 8; ++s) {
        for (int bits = 0; bits < 8; ++bits) {
            const bool p = bits & 1, t = bits & 2, h = bits & 4;
            const uint32_t b = L::BottomScale(s, p, t, h);
            CHECK(b >= 1);
            CHECK(b <= s);
            CHECK(L::BottomHeight(b, p, t, h) <= L::kMostHigh);
            // The image the renderer asks for at that scale has every strip that is on.
            const uint32_t asked = K2::ImageHeight(
                VideoCore::KiuTalk::ImageHeight(VideoCore::KiuPowers::ImageHeight(b, p), b, t), b,
                h);
            CHECK(asked == L::BottomHeight(b, p, t, h));
            // The highest such scale: one step more would be too high (or is the game's).
            CHECK((b == s || L::BottomHeight(b + 1, p, t, h) > L::kMostHigh));
        }
        CHECK(L::TopHeight(L::TopScale(s, true), true) <= L::kMostHigh);
        CHECK(L::TopScale(s, false) == s); // one eye: 1920 px at 8x
    }
    CHECK(L::TopScale(8, true) == 7); // both eyes at 8x: 3848 px; at 7x: 3368
    CHECK(L::MostTopScale(true) == 7); // AzaharVR Optimize: no higher than the image takes
    CHECK(L::MostTopScale(false) == 8);
    CHECK(L::BottomScale(8, true, true, true) == 4);
    CHECK(L::BottomScale(4, true, true, true) == 4);
}

TEST_CASE("Kid Icarus HUD: the How to Play film's Quit has the game's five seconds",
          "[frame_xr][kiuhud2]") {
    constexpr uint32_t ui = kCtx + Ui::kBottom;
    Memory m;
    CHECK(Hud2::FilmQuit(m, kCtx, true) == 0.0f); // not readable: nothing written
    CHECK(m.words.empty());
    m.words[ui] = Hud2::kFlagFilm;
    CHECK(Hud2::OnFilm(m, kCtx));
    m.words[ui + Hud2::kUiMoves] = 0x11 | Hud2::kMoveQuitOut;
    m.Float(ui + Hud2::kUiQuitFade, 0.25f);
    m.Float(ui + Hud2::kUiQuitTime, 5.0f);
    const auto before = m.words;
    CHECK(Hud2::FilmQuit(m, kCtx, false) == 0.25f); // on its way out, left alone
    CHECK(m.words == before);
    CHECK(Hud2::FilmQuit(m, kCtx, true) == 1.0f);
    CHECK(m.words[ui + Hud2::kUiMoves] == 0x11);
    CHECK(m.words[ui + Hud2::kUiQuitTime] == 0);
    CHECK(Hud2::FilmQuit(m, kCtx, false) == 1.0f);
    m.Float(ui + Hud2::kUiQuitFade, -0.1f);
    CHECK(Hud2::FilmQuit(m, kCtx, false) == 0.0f);
}

// AzaharVR: a program's rows for the pieces' places (K2::Moves).
TEST_CASE("Kid Icarus bottom HUD: pieces the player moved", "[frame_xr][kiuhud2]") {
    constexpr float kDeg = 3.14159265f / 180.0f;
    const float tan_x = std::tan(1.1f), tan_y = std::tan(0.98f);
    const auto on_screen = [](const K2::Layout& l, const K2::Box& b) {
        const float pw = l.part.right - l.part.left, ph = l.part.up - l.part.down;
        return K2::ScreenRect{l.part.left + b.x0 * pw, l.part.left + b.x1 * pw,
                              l.part.up - b.y1 * ph, l.part.up - b.y0 * ph};
    };
    const auto of = [&](const K2::Layout& l, K2::Piece p) {
        return on_screen(l, l.room[static_cast<std::size_t>(p)].box);
    };
    const auto over = [](const K2::ScreenRect& a, const K2::ScreenRect& b) {
        constexpr float kIn = 1e-4f;
        return a.left < b.right - kIn && b.left < a.right - kIn && a.down < b.up - kIn &&
               b.down < a.up - kIn;
    };
    const K2::EffectsAsk ask{.count = 3, .item = true, .held = true, .popup = true};
    int crowded = 0, cases = 0;
    for (const int size : {40, 100, 200}) {
        VideoCore::KiuHud::Wanted wanted;
        wanted.size = size;
        const VideoCore::KiuHud::Place hud =
            VideoCore::KiuHud::PlaceFor(wanted, tan_x, tan_y, 0.0f);
        const K2::Layout usual = K2::LayoutFor(hud, {}, 1.0f, K2::Boss::None, ask);
        K2::Moves none;
        none.tan_x = tan_x;
        none.tan_y = tan_y;
        CHECK(usual == K2::LayoutFor(hud, {}, 1.0f, K2::Boss::None, ask, none));
        for (const float across : {-40.0f, -10.0f, 0.0f, 25.0f}) {
            for (const float up : {-40.0f, -15.0f, 0.0f, 40.0f}) {
                if (across == 0.0f && up == 0.0f) {
                    continue;
                }
                for (int which = 1; which < 8; ++which) {
                    INFO("size " << size << " across " << across << " up " << up << " which "
                                 << which);
                    K2::Moves moves = none;
                    const K2::Moves::By by{across, up};
                    (which & 1) != 0 ? void(moves.hearts = by) : void();
                    (which & 2) != 0 ? void(moves.held = by) : void();
                    (which & 4) != 0 ? void(moves.effects = by) : void();
                    const K2::Layout l = K2::LayoutFor(hud, {}, 1.0f, K2::Boss::None, ask, moves);
                    REQUIRE(l.on);
                    if (which == 1) { // that many degrees from its place, or at the edge
                        const K2::ScreenRect a = of(usual, K2::Piece::Hearts),
                                             b = of(l, K2::Piece::Hearts);
                        const auto middle = [&](const K2::ScreenRect& r) {
                            return std::atan(0.5f * (r.left + r.right) * tan_x) / kDeg;
                        };
                        CHECK(b.right - b.left == Approx(a.right - a.left).margin(1e-4f));
                        CHECK(b.up - b.down == Approx(a.up - a.down).margin(1e-4f));
                        if (b.left > -0.999f && b.right < 0.999f) {
                            CHECK(middle(b) - middle(a) == Approx(across).margin(0.05f));
                        }
                    }
                    std::vector<K2::ScreenRect> all{
                        of(l, K2::Piece::Hearts), of(l, K2::Piece::Item), of(l, K2::Piece::Held),
                        of(l, K2::Piece::Popup), on_screen(l, l.effects)};
                    const bool moved[]{(which & 1) != 0, false, (which & 2) != 0, false,
                                       (which & 4) != 0};
                    const float ring = K2::kReticleTan;
                    const K2::ScreenRect reticle{-ring / tan_x, ring / tan_x, -ring / tan_y,
                                                 ring / tan_y};
                    const std::vector<K2::ScreenRect> before{
                        of(usual, K2::Piece::Hearts), of(usual, K2::Piece::Item),
                        of(usual, K2::Piece::Held), of(usual, K2::Piece::Popup),
                        on_screen(usual, usual.effects)};
                    for (std::size_t i = 0; i < all.size(); ++i) {
                        for (std::size_t j = i + 1; j < all.size(); ++j) {
                            if (!moved[i] || !moved[j]) { // two he put there: his choice
                                ++cases;
                                // Rooms over each other at their places: the pictures aren't.
                                crowded += over(all[i], all[j]) && !over(before[i], before[j]);
                            }
                        }
                        if (moved[i]) {
                            CHECK((all[i].left > -1.001f && all[i].right < 1.001f &&
                                   all[i].down > -1.001f && all[i].up < 1.001f));
                        } else if (!over(before[i], reticle)) {
                            CHECK_FALSE(over(all[i], reticle));
                        }
                    }
                }
            }
        }
    }
    INFO(crowded << " of " << cases);
    CHECK(crowded * 100 < cases);
}

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus: Uprising's menus on one screen: the two screens' own draws, part by part, elsewhere
// in one picture. The game's draws of a part are drawn into a see-through picture of our own
// instead of into the game's (renderer_vulkan/vk_kiu_menu.h), each at its part's place, at the
// internal resolution, and that goes over the top screen's. So nothing is copied from a screen, and
// what the game cut off at its edge is there.
//
// A program fills the table in (Uprising VR: src/uprising_vr/one_screen/menus/). None: every draw
// is the game's.
//
// The picture is 240 high and `wide` times 400 wide; places in it and on the game's screens are
// from their left top. Pure but for the live state (unit tested:
// src/tests/video_core/kiu_menu.cpp).

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace VideoCore::KiuMenu {

inline constexpr float kHigh = 240.0f, kTopWide = 400.0f, kBottomWide = 320.0f;

struct Point {
    float x = 0, y = 0;
    bool operator==(const Point&) const = default;
};
struct Box {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    constexpr bool Has(Point p) const {
        return p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1;
    }
    bool operator==(const Box&) const = default;
};

/// A pixel of the game's screen goes to `scale` times it and `at`; `stretch` more across, and
/// `tall` down. One of them below 0: mirrored.
struct Place {
    float scale = 1.0f;
    Point at;
    float stretch = 1.0f;
    float tall = 1.0f;
    constexpr Point To(Point p) const {
        return {p.x * scale * stretch + at.x, p.y * scale * tall + at.y};
    }
    constexpr Point From(Point p) const {
        return {(p.x - at.x) / (scale * stretch), (p.y - at.y) / (scale * tall)};
    }
    constexpr bool Mirrors() const {
        return stretch * tall < 0.0f;
    }
    bool operator==(const Place&) const = default;
};

/// What becomes of a draw: the game's, as it is; left out; put at its part's place.
inline constexpr int kLeave = -1, kDrop = -2;
struct Mesh {
    uint32_t vertices = 0; ///< physical: its first vertex array
    int part = kLeave;
};
/// Words have no model, nor has a battle's pause: the quads that are wholly in the box, the first
/// such box.
struct Words {
    Box from;
    int part = kLeave;
    bool whole = false; ///< only one that fills the box, but for some pixels
    /// A question's dim (it fills the box): all the words after it in the lower screen's picture
    /// go to this part. kLeave: it is no question's.
    int asks = kLeave;
    bool also = false; ///< and to what the lines after this one say: a quad drawn twice
    constexpr bool Has(const Box& quad) const {
        constexpr float kSome = 4.0f;
        return (!whole || (quad.x0 <= from.x0 + kSome && quad.x1 >= from.x1 - kSome &&
                           quad.y0 <= from.y0 + kSome && quad.y1 >= from.y1 - kSome)) &&
               quad.x0 >= from.x0 && quad.x1 <= from.x1 && quad.y0 >= from.y0 && quad.y1 <= from.y1;
    }
};
/// The dark layer under a question (Part::asks): how much of the page is left, and in how many
/// pictures it comes. The game's own come as fast, and go at once.
inline constexpr float kAskLeaves = 0.25f;
inline constexpr int kAskComes = 6;
/// `pictures`: with the question, this one too. `last`: once it's all there.
constexpr float AskLeaves(int pictures, float last = kAskLeaves) {
    return 1.0f -
           (1.0f - last) * static_cast<float>(std::clamp(pictures, 0, kAskComes)) / kAskComes;
}

struct Part {
    Place place;
    bool bottom = false; ///< of the bottom screen
    bool touch = false;  ///< pointing at it is touching the bottom screen there
    uint32_t id = 0;     ///< what the game calls it, where it can be outlined
    Point press{-1, -1}; ///< of one with an id: where the game is touched; x below 0: its middle
    Box clip{};          ///< of the game's screen: nothing of it is drawn outside; empty: all is
    std::vector<Box> more; ///< of its words: these too, beside `clip`
    float round = 0;     ///< of the clip's corners, for quads without a model
    bool cut = false;    ///< the clip and its corners cut its models' triangles too
    bool onscreen = false; ///< a mesh or a letter wholly off the game's screen (parked): not drawn
    bool tiles = false; ///< its models and words are tiles of a sheet: InTile
    float row = -1;     ///< every corner of its models samples this row of the sheet; below 0: its own
    bool under = false;  ///< it stays in the game's own picture (below what the GPU draws there)
    bool edge = false;   ///< its words get a dark edge, to be read on anything
    bool light = false;  ///< the edge is a light one, for dark words
    /// Its words are one block (Middled) with the middle here in the picture; below 0: they stay as
    /// the game has them. `room`: so much is free at each side of the picture.
    float middle = -1.0f, room = 0.0f;
    float beyond = 0.0f; ///< its words' quads that end at the game's screen's edge: so much longer
    bool ends = false;   ///< they are whole in Angel's Aim's view: no SoftEdge
    bool pale = false;   ///< a black sign the game takes from what is there: with its white edge
    bool rest = false;   ///< pointing at nothing is pointing at it
    bool fine = false;   ///< a press follows the pointer from its first pixel, as a slider's does
    int each = 0;        ///< of a mesh: so many of its vertices are a piece (below); 0: all
    /// Of a row whose pieces don't have the distance of their size: each piece by its middle.
    float apart = 0.0f;   ///< that distance in the picture for a pixel of the game's; 0: `scale`
    float lines_from = 0; ///< with `lines`: the game has the row in lines this high from there on,
    float lines = 0;      ///< and they are one
    /// A question's box: the first piece of it that is on the game's screen puts one dark layer over
    /// all that is in the picture, and words after it are its. The game's own dim, a piece as large
    /// as the screen, isn't drawn, nor what is parked beside it. While it's up only it is touched.
    bool asks = false;
    float leaves = kAskLeaves; ///< with `asks`: AskLeaves
    bool solid = false; ///< its models, or its paper (IsPaper), let some through: drawn 3 times
    /// Of a question's box too (kiu_question.h):
    float wider = 0;      ///< its plain paper, on each side
    bool centred = false; ///< its lines of text are in the middle
    bool no_lines = false; ///< its models are drawn without their lines
    Box even{};           ///< its paper has one colour in here; empty: as it is
    int family = kLeave;  ///< one for the parts of the same question (Table::asked)
    /// It is only there while that part is in the picture, or while it isn't; kLeave: always.
    int with = kLeave, unless = kLeave, also = kLeave; ///< also: a second `unless`
    int other = kLeave; ///< while it isn't there, its models are drawn as this part's
    /// Its words end just left of that part's (by the last picture's); in the game's they end at
    /// `right`.
    int before = kLeave;
    float right = 0;

    constexpr bool Clips() const {
        return clip.x1 > clip.x0;
    }
    constexpr bool Moves() const {
        return apart > 0.0f || lines > 0.0f;
    }
    /// How much farther a piece is put, by its middle on the game's screen.
    Point Shift(Point middle) const {
        return {apart > 0.0f ? (apart - place.scale) * middle.x : 0.0f,
                lines > 0.0f && middle.y > 0.0f && middle.y < kHigh
                    ? -std::floor((middle.y - lines_from) / lines) * lines * place.scale
                    : 0.0f};
    }
};
struct Side {
    std::vector<Mesh> meshes; ///< by their vertices, sorted (Sort)
    std::vector<Words> words;

    void Sort() {
        std::stable_sort(meshes.begin(), meshes.end(),
                         [](const Mesh& a, const Mesh& b) { return a.vertices < b.vertices; });
    }
    /// kLeave for one that isn't in the table.
    int PartOf(uint32_t vertices) const {
        const auto it = std::lower_bound(meshes.begin(), meshes.end(), vertices,
                                         [](const Mesh& a, uint32_t b) { return a.vertices < b; });
        return it != meshes.end() && it->vertices == vertices ? it->part : kLeave;
    }
    bool Knows(uint32_t vertices) const {
        const auto it = std::lower_bound(meshes.begin(), meshes.end(), vertices,
                                         [](const Mesh& a, uint32_t b) { return a.vertices < b; });
        return it != meshes.end() && it->vertices == vertices;
    }
};
struct Table {
    float wide = 1.0f;
    int menu = 0; ///< whose page
    bool battle = false; ///< the top screen has a battle's picture, which is as wide already
    bool last = false;   ///< Under
    /// Angel's Aim: the parts float in the view, in the bottom screen's picture and without what
    /// the game has behind them: nothing goes over the top screen.
    bool panel = false;
    bool plays = false; ///< he plays meanwhile: the battle's display is all there
    /// The part of models nobody has a place for. They are a question's if their first piece on the
    /// screen is its dim; else the page can't be on one screen (Live::lost). kLeave: none.
    int unknown = kLeave;
    std::vector<Part> parts;
    Side top, bottom;
    std::vector<Words> asked; ///< the words of a question that has several parts

    /// Whose a question's word is. `asks`: the part of its first piece.
    int AskedPart(int asks, const Box& quad) const {
        for (const Words& w : asked) {
            if (parts[w.part].family == parts[asks].family && w.Has(quad)) {
                return w.part;
            }
        }
        return asks;
    }
};

/// The bottom screen's words of a picture, where the page lies over what the game has there
/// besides (Table::last): it begins with the last quad that fills the screen, its dim or its own
/// backdrop. How many come before that is as in the picture before; until it is known the page has
/// none.
class Under {
public:
    /// What becomes of a quad that would be `to`'s.
    int Of(const Table& t, int to, const Box& quad) {
        constexpr float kSome = 2.0f;
        if (quad.x0 <= kSome && quad.y0 <= kSome && quad.x1 >= kBottomWide - kSome &&
            quad.y1 >= kHigh - kSome) {
            ++now_;
        }
        return Ready(t) ? to : kLeave;
    }
    /// A question's dim (Words::asks) is one here.
    bool Ready(const Table& t) const {
        return !t.last || (before_ > 0 && now_ >= before_);
    }
    /// The picture is complete.
    void Done() {
        before_ = std::exchange(now_, 0);
    }

private:
    int before_ = 0, now_ = 0;
};

/// A vertex as the game's shader leaves it: `x` is up the screen and `y` to its left, from -1 to 1
/// times `w` (the screens' pictures are kept turned).
struct Clip {
    float x = 0, y = 0, w = 1;
};
/// Where it is on a screen this wide.
inline Point PixelOf(const Clip& c, float screen_wide) {
    return {0.5f * (1.0f - c.y / c.w) * screen_wide, 0.5f * (1.0f - c.x / c.w) * kHigh};
}
/// Put at `place` in the picture; right behind the eye too, as it is linear.
inline Clip Put(const Clip& c, const Place& place, float screen_wide, float wide) {
    const float picture = kTopWide * wide;
    const float across =
        0.5f * (c.w - c.y) * screen_wide * place.scale * place.stretch + place.at.x * c.w;
    const float down = 0.5f * (c.w - c.x) * kHigh * place.scale * place.tall + place.at.y * c.w;
    return {c.w - 2.0f * down / kHigh, c.w - 2.0f * across / picture, c.w};
}

/// A box's outline with round corners, clockwise on the screen from its left top.
inline std::vector<Point> Outline(const Box& b, float round) {
    if (round <= 0.0f) {
        return {{b.x0, b.y0}, {b.x1, b.y0}, {b.x1, b.y1}, {b.x0, b.y1}};
    }
    constexpr int kSteps = 6;
    constexpr float kQuarter = 1.57079633f;
    std::vector<Point> out;
    const Point middles[4] = {{b.x0 + round, b.y0 + round},
                              {b.x1 - round, b.y0 + round},
                              {b.x1 - round, b.y1 - round},
                              {b.x0 + round, b.y1 - round}};
    for (int corner = 0; corner < 4; ++corner) {
        for (int k = 0; k <= kSteps; ++k) {
            const float at = kQuarter * (static_cast<float>(corner + 2) +
                                         static_cast<float>(k) / static_cast<float>(kSteps));
            out.push_back({middles[corner].x + round * std::cos(at),
                           middles[corner].y + round * std::sin(at)});
        }
    }
    return out;
}

/// A triangle without what is outside of an outline, as triangles. `at`: where a vertex is on the
/// screen; `mix(a, b, t)`: the one that far from one to the other.
template <class Vertex, class At, class Mix>
std::vector<Vertex> Cut(const Vertex* triangle, const std::vector<Point>& outline, const At& at,
                        const Mix& mix) {
    std::vector<Vertex> now{triangle[0], triangle[1], triangle[2]}, next;
    for (std::size_t e = 0; e < outline.size() && !now.empty(); ++e) {
        const Point a = outline[e], b = outline[(e + 1) % outline.size()];
        const auto in = [&](const Vertex& v) { // to the right of a to b, as y goes down
            const Point p = at(v);
            return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        };
        next.clear();
        for (std::size_t k = 0; k < now.size(); ++k) {
            const Vertex &v = now[k], &w = now[(k + 1) % now.size()];
            const float of_v = in(v), of_w = in(w);
            if (of_v >= 0.0f) {
                next.push_back(v);
            }
            if ((of_v < 0.0f) != (of_w < 0.0f)) {
                next.push_back(mix(v, w, of_v / (of_v - of_w)));
            }
        }
        now.swap(next);
    }
    std::vector<Vertex> out;
    for (std::size_t k = 1; k + 1 < now.size(); ++k) {
        out.insert(out.end(), {now[0], now[k], now[k + 1]});
    }
    return out;
}

/// A tile's edge samples up to half a texel of what is beside it in the sheet, which is a line where
/// two tiles meet once the picture is enlarged. A triangle with its corners as much further in, on a
/// sheet this large.
/// `texels`: so many texels, a battle's own pieces need a whole one.
inline void InTile(std::span<Point> uv, float wide, float high, float texels = 0.5f) {
    const auto in = [&uv, texels](float Point::* of, float size) {
        constexpr float kLeast = 4.0f; // texels; less is a border's or one colour's
        float low = uv[0].*of, up = low;
        for (const Point& p : uv) {
            low = std::min(low, p.*of);
            up = std::max(up, p.*of);
        }
        if ((up - low) * size < kLeast) {
            return;
        }
        const float middle = 0.5f * (low + up), by = 1.0f - 2.0f * texels / ((up - low) * size);
        for (Point& p : uv) {
            p.*of = middle + (p.*of - middle) * by;
        }
    };
    in(&Point::x, wide);
    in(&Point::y, high);
}

/// What was drawn, in the picture: a triangle and its part.
struct Shape {
    int part = 0;
    Point p[3];
    Point shift{}; ///< Part::Shift of its piece, in it
};
inline bool Inside(const Shape& s, Point p) {
    const auto side = [&p](Point a, Point b) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    };
    const float a = side(s.p[0], s.p[1]), b = side(s.p[1], s.p[2]), c = side(s.p[2], s.p[0]);
    return (a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0);
}
/// The part is drawn in the picture, not only beside it: a triangle's middle is in it.
inline bool InPicture(const std::vector<Shape>& shapes, int part, float wide) {
    return std::ranges::any_of(shapes, [&](const Shape& s) {
        const Point middle{(s.p[0].x + s.p[1].x + s.p[2].x) / 3.0f,
                           (s.p[0].y + s.p[1].y + s.p[2].y) / 3.0f};
        return s.part == part && Box{0, 0, kTopWide * wide, kHigh}.Has(middle);
    });
}
/// The left end of the part in a picture's shapes, or `none` if it has none there.
inline float LeftOf(const std::vector<Shape>& shapes, int part, float none) {
    for (const Shape& s : shapes) {
        if (s.part == part) {
            none = std::min({none, s.p[0].x, s.p[1].x, s.p[2].x});
        }
    }
    return none;
}
/// Where words go whose middle has to be at `x`, the picture `wide` pixels wide: the game has them
/// where its own screen leaves room (the hall's, left of the hearts). What would come nearer than
/// `room` to a side is smaller, around its middle.
constexpr Place Middled(const Place& place, const Box& words, float x, float wide, float room) {
    Place out = place;
    const float across = (words.x1 - words.x0) * place.scale * place.stretch;
    const float most = 2.0f * (std::min(x, wide - x) - room);
    if (across > most && most > 0.0f) {
        out.scale *= most / across;
    }
    out.at.x = x - 0.5f * (words.x0 + words.x1) * out.scale * out.stretch;
    out.at.y += 0.5f * (words.y0 + words.y1) * (place.scale - out.scale) * place.tall;
    return out;
}
/// The words of the parts that have a `middle`, as the last picture had them: a line's letters come
/// in several draws (an accent has a sheet of its own).
class Blocks {
public:
    void Add(int menu, int part, const Box& b) {
        if (b.x1 - b.x0 < 0.05f) { // a space
            return;
        }
        for (One& one : now) {
            if (one.menu == menu && one.part == part) {
                one.box = {std::min(one.box.x0, b.x0), std::min(one.box.y0, b.y0),
                           std::max(one.box.x1, b.x1), std::max(one.box.y1, b.y1)};
                return;
            }
        }
        now.push_back({menu, part, b});
    }
    /// The picture is complete.
    void Done() {
        last = std::exchange(now, {});
    }
    /// Null: the last picture had none.
    const Box* Of(int menu, int part) const {
        const auto it = std::ranges::find_if(
            last, [&](const One& one) { return one.menu == menu && one.part == part; });
        return it != last.end() ? &it->box : nullptr;
    }

private:
    struct One {
        int menu, part;
        Box box;
    };
    std::vector<One> now, last;
};
/// A quad that ends at the side of the game's screen, `by` longer there with what its sheet has
/// next: the pause's plates are whole on it. `quad`: its box; `get`, `set`: a vertex's place on the
/// screen and on the sheet.
template <class Vertex, class Get, class Set>
void Beyond(std::span<Vertex> piece, const Box& quad, float by, float screen, const Get& get,
            const Set& set) {
    const float across = quad.x1 - quad.x0;
    const bool left = quad.x0 <= 0.5f, right = quad.x1 >= screen - 0.5f;
    if (across <= 0.0f || left == right) {
        return;
    }
    const float edge = left ? quad.x0 : quad.x1, other = left ? quad.x1 : quad.x0;
    const std::vector<Vertex> was(piece.begin(), piece.end());
    for (Vertex& v : piece) {
        const auto [at, uv] = get(v);
        if (std::abs(at.x - edge) > 0.5f) {
            continue;
        }
        for (const Vertex& w : was) { // the corner across
            const auto [to, next] = get(w);
            if (std::abs(to.x - other) <= 0.5f && std::abs(to.y - at.y) <= 0.5f) {
                const float more = by / across;
                set(v, Point{edge + (left ? -by : by), at.y},
                    Point{uv.x + (uv.x - next.x) * more, uv.y + (uv.y - next.y) * more});
                break;
            }
        }
    }
}
/// Is the part there, by what the last picture had?
inline bool There(const Part& p, const std::vector<Shape>* last, float wide) {
    const auto in = [&](int part) { return last && InPicture(*last, part, wide); };
    return (p.with == kLeave || in(p.with)) && (p.unless == kLeave || !in(p.unless)) &&
           (p.also == kLeave || !in(p.also));
}
/// Is `p` of the picture within what the part shows? What it clips away takes no press: a window the
/// game keeps parked beside its screen would else lie, unseen, over another part's place.
inline bool Shows(const Part& part, Point p, Point shift) {
    if (!part.Clips()) {
        return true;
    }
    const Point at = part.place.From({p.x - shift.x, p.y - shift.y});
    return part.clip.Has(at) ||
           std::ranges::any_of(part.more, [at](const Box& b) { return b.Has(at); });
}
/// The question that is up, by what the picture had (Part::asks); kLeave: none.
inline int Asks(const Table& t, const std::vector<Shape>& shapes) {
    const auto it = std::ranges::find_if(shapes, [&t](const Shape& s) {
        return s.part >= 0 && s.part < static_cast<int>(t.parts.size()) && t.parts[s.part].asks;
    });
    return it != shapes.end() ? it->part : kLeave;
}
/// The part to touch at `p`, the uppermost drawn there; else the one with `p` in a gap of it (the
/// smallest box round a part), and `p` goes to the nearest of its triangles. kLeave: none.
inline int PartAt(const Table& t, const std::vector<Shape>& shapes, Point& p,
                  Point* shift = nullptr) {
    const auto found = [shift](const Shape& s) {
        if (shift) {
            *shift = s.shift;
        }
    };
    const bool asks = Asks(t, shapes) != kLeave; // nothing under its dark layer
    const auto touched = [&t, asks](int part) {
        return part >= 0 && part < static_cast<int>(t.parts.size()) && t.parts[part].touch &&
               (!asks || t.parts[part].asks);
    };
    std::vector<Box> boxes(t.parts.size(), {1e9f, 1e9f, -1e9f, -1e9f});
    for (auto it = shapes.rbegin(); it != shapes.rend(); ++it) {
        if (!touched(it->part)) {
            continue;
        }
        if (Inside(*it, p) && Shows(t.parts[it->part], p, it->shift)) {
            found(*it);
            return it->part;
        }
        const Point centre{(it->p[0].x + it->p[1].x + it->p[2].x) / 3.0f,
                           (it->p[0].y + it->p[1].y + it->p[2].y) / 3.0f};
        if (!Shows(t.parts[it->part], centre, it->shift)) {
            continue;
        }
        Box& b = boxes[it->part];
        for (const Point& q : it->p) {
            b = {std::min(b.x0, q.x), std::min(b.y0, q.y), std::max(b.x1, q.x),
                 std::max(b.y1, q.y)};
        }
    }
    int part = kLeave;
    float least = 1e9f;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const Box& b = boxes[i];
        if (const float area = (b.x1 - b.x0) * (b.y1 - b.y0); b.Has(p) && area < least) {
            part = static_cast<int>(i);
            least = area;
        }
    }
    if (part == kLeave && !asks) {
        const auto rest =
            std::find_if(t.parts.begin(), t.parts.end(), [](const Part& one) { return one.rest; });
        part = rest != t.parts.end() ? static_cast<int>(rest - t.parts.begin()) : kLeave;
    }
    float near = 1e9f;
    const Point from = p;
    for (const Shape& s : shapes) {
        const Point middle{(s.p[0].x + s.p[1].x + s.p[2].x) / 3.0f,
                           (s.p[0].y + s.p[1].y + s.p[2].y) / 3.0f};
        const float x = middle.x - from.x, y = middle.y - from.y;
        if (part != kLeave && s.part == part && x * x + y * y < near &&
            Shows(t.parts[part], middle, s.shift)) {
            near = x * x + y * y;
            p = middle;
            found(s);
        }
    }
    return part;
}

/// A question's buttons: the plate A would press is orange with a red frame round it, the others
/// are pale. A tap there is an answer at once, so the pointer can't have the game mark one first,
/// and its cursor is not to be moved: A would give another answer than before. The plate pointed at
/// gets the half of the orange here, and no frame.
struct Colour {
    float r = 0, g = 0, b = 0;
};
inline constexpr Colour kPlatePale{248 / 255.0f, 243 / 255.0f, 229 / 255.0f},
    kPlateLit{251 / 255.0f, 207 / 255.0f, 182 / 255.0f};
constexpr bool IsPale(const Colour& c) {
    constexpr float kSome = 1.5f / 255.0f;
    const auto near = [](float a, float b) { return a - b < kSome && b - a < kSome; };
    return near(c.r, kPlatePale.r) && near(c.g, kPlatePale.g) && near(c.b, kPlatePale.b);
}
/// A quad of the bottom screen; a plate is some of them side by side.
struct Slice {
    Box box;
    bool pale = false;
};
/// The slices {first, how many} of the pale plate with `p` in it; none: {0, 0}.
inline std::pair<std::size_t, std::size_t> PlateAt(const std::vector<Slice>& slices, Point p) {
    constexpr float kSome = 1.0f;
    const auto next_to = [](const Box& a, const Box& b) {
        return std::abs(a.x1 - b.x0) < kSome && std::abs(a.y0 - b.y0) < kSome &&
               std::abs(a.y1 - b.y1) < kSome;
    };
    for (std::size_t i = 0, end = 0; i < slices.size(); i = end) {
        end = i + 1;
        if (!slices[i].pale) {
            continue;
        }
        Box all = slices[i].box;
        while (end < slices.size() && slices[end].pale &&
               next_to(slices[end - 1].box, slices[end].box)) {
            all.x1 = slices[end++].box.x1;
        }
        if (all.Has(p)) {
            return {i, end - i};
        }
    }
    return {0, 0};
}

/// How the game goes to black, between two pages and into and out of a battle or a film: the last
/// draw of each screen is a plane over all of it, which leaves as much of what is there as its
/// alpha and adds its colour (black; a grey flash in a battle, on the top screen alone).
struct Plane {
    uint32_t vertices = 0;
    bool textured = false, depth_test = false, blended = false;
    uint32_t blend = 0;   ///< the register: the equations and factors
    uint32_t sources = 0; ///< the first combiner stage's
};
inline constexpr uint32_t kFadeBlend = 0x10610000;   ///< it + there * its alpha, there's alpha kept
inline constexpr uint32_t kFadeSources = 0x0EEE0EEE; ///< the stage's constant, nothing else
constexpr bool MayBeFade(const Plane& p) {
    return p.vertices == 6 && !p.textured && !p.depth_test && p.blended && p.blend == kFadeBlend &&
           p.sources == kFadeSources;
}
/// The box is all of the screen.
constexpr bool Covers(const Box& b, float screen) {
    constexpr float kSome = 1.0f;
    return b.x0 <= kSome && b.y0 <= kSome && b.x1 >= screen - kSome && b.y1 >= kHigh - kSome;
}

/// Nothing of the box is on the screen.
constexpr bool Beside(const Box& b, float screen) {
    return b.x1 <= 0.0f || b.x0 >= screen || b.y1 <= 0.0f || b.y0 >= kHigh;
}

/// Whether a piece of a question's box is its paper, or one of its sides: longer than a button's.
constexpr bool IsPaper(const Box& b) {
    return b.x1 - b.x0 >= 160.0f || b.y1 - b.y0 >= 100.0f;
}

/// The table in force and what it drew last. Set by the emulation thread at a VBlank, asked by the
/// thread that draws at each draw and by the ones that point.
class Live {
public:
    bool On() const {
        return on.load(std::memory_order_relaxed);
    }
    /// Table::panel is in force, rather than a menu on one screen.
    bool Panel() const {
        return panel.load(std::memory_order_relaxed);
    }
    bool OnOneScreen() const {
        return On() && !Panel();
    }
    bool Plays() const { ///< Table::plays
        return plays.load(std::memory_order_relaxed);
    }
    /// What the game draws into the top screen beside the parts is as much narrower, so it is
    /// right in the picture and there is more of it at the sides.
    float Spread() const {
        return spread.load(std::memory_order_relaxed);
    }
    float Wide() const {
        return wide.load(std::memory_order_relaxed);
    }
    void Set(std::shared_ptr<const Table> t) {
        const std::scoped_lock lock{mutex};
        on.store(t != nullptr, std::memory_order_relaxed);
        panel.store(t && t->panel, std::memory_order_relaxed);
        plays.store(t && t->plays, std::memory_order_relaxed);
        spread.store(t && !t->battle ? t->wide : 1.0f, std::memory_order_relaxed);
        wide.store(t ? t->wide : 1.0f, std::memory_order_relaxed);
        // The same page with its models in another order: what was drawn is still where it was.
        if (!t || !table ||
            !std::ranges::equal(t->parts, table->parts, {}, &Part::place, &Part::place)) {
            shapes.reset();
            PointAt(std::nullopt);
        }
        table = std::move(t);
        lost.store(false, std::memory_order_relaxed);
    }
    std::shared_ptr<const Table> Get() const {
        const std::scoped_lock lock{mutex};
        return table;
    }
    void SetShapes(std::shared_ptr<const std::vector<Shape>> s) {
        const std::scoped_lock lock{mutex};
        shapes = table ? std::move(s) : nullptr;
    }
    std::shared_ptr<const std::vector<Shape>> Shapes() const {
        const std::scoped_lock lock{mutex};
        return shapes;
    }

    /// The id of the part the game has outlined, while it takes another; 0: not known.
    std::atomic<uint32_t> outlined{0};
    /// How much darker the world is behind a question that floats in it, in linear light; 0: not.
    std::atomic<float> darker{0.0f};
    /// Something of Table::unknown was drawn that is no question.
    std::atomic<bool> lost{false};
    /// The page the table is laid out for: Angel's Aim's panel is no page of the picture's.
    std::atomic<int> page{-1};
    /// Where the player points, on the game's bottom screen; none: at none of the parts. A beam
    /// says so again at each picture while it is on them and nothing once it isn't (`stays` false),
    /// a mouse only when it moves.
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds kBeamStays{200};
    void PointAt(std::optional<Point> at, bool stays = true, Clock::time_point now = {}) {
        until.store(stays ? Clock::time_point::max() : now + kBeamStays, std::memory_order_relaxed);
        pointed.store(at.value_or(Point{-1.0f, -1.0f}), std::memory_order_relaxed);
    }
    std::optional<Point> Pointed(Clock::time_point now) const {
        const Point at = pointed.load(std::memory_order_relaxed);
        return at.x < 0.0f || now > until.load(std::memory_order_relaxed) ? std::nullopt
                                                                          : std::optional{at};
    }

private:
    std::atomic<Point> pointed{Point{-1.0f, -1.0f}};
    std::atomic<Clock::time_point> until{Clock::time_point{}};
    std::atomic<bool> on{false}, panel{false}, plays{false};
    std::atomic<float> wide{1.0f}, spread{1.0f};
    mutable std::mutex mutex;
    std::shared_ptr<const Table> table;
    std::shared_ptr<const std::vector<Shape>> shapes;
};
inline Live g_live;

} // namespace VideoCore::KiuMenu

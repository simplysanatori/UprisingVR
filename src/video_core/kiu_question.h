// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// What a question's box (kiu_menu.h Part::asks) has other than in the game: its plain paper wider,
// its lines in the middle, its models without the lines they are drawn with, a paper of one colour.
// Boxes are on the game's bottom screen.

#pragma once

#include <algorithm>
#include <vector>
#include "video_core/kiu_menu.h"

namespace VideoCore::KiuMenu {

/// The nine pieces of the 2D box's paper: IsPaper, or one of its corners.
constexpr bool OfPaper(const Box& b) {
    return IsPaper(b) ||
           ((b.x1 <= 34.0f || b.x0 >= 286.0f) && (b.y1 <= 36.0f || b.y0 >= 204.0f));
}
/// Where a corner of the paper goes that is `by` wider at each side.
constexpr float Wider(float x, float by) {
    return x < 0.5f * kBottomWide ? x - by : x + by;
}

/// A triangle that is a line: long and flat.
constexpr bool IsLine(const Box& b) {
    return b.x1 - b.x0 >= 100.0f && b.y1 - b.y0 < 8.0f;
}

/// The 2D box's lines of text begin at its left. By what each is out of the middle, from the
/// picture before: a line's letters can come in several draws (an accent has a sheet of its own).
/// The answers side by side aren't a line, nor is a sign.
class TextLines {
public:
    void Add(const Box& b) {
        if (b.x1 - b.x0 > 28.0f || b.y1 - b.y0 > 28.0f || b.x1 <= b.x0) {
            return;
        }
        for (Line& l : now) {
            if (l.Has(b)) {
                l.letters.push_back(b);
                return;
            }
        }
        now.push_back({b.y0, b.y1, 0.0f, {b}});
    }
    /// The picture is complete.
    void Done() {
        for (Line& l : now) {
            std::ranges::sort(l.letters, {}, &Box::x0);
            float right = l.letters.front().x1;
            bool one = l.letters.size() >= 3;
            for (const Box& b : l.letters) {
                one &= b.x0 - right < kGap;
                right = std::max(right, b.x1);
            }
            l.off = one ? 0.5f * (kBottomWide - l.letters.front().x0 - right) : 0.0f;
        }
        last = std::move(now);
        now.clear();
    }
    float Off(const Box& b) const {
        if (b.x1 - b.x0 > 28.0f || b.y1 - b.y0 > 28.0f) {
            return 0.0f;
        }
        const auto it = std::ranges::find_if(last, [&](const Line& l) { return l.Has(b); });
        return it != last.end() ? it->off : 0.0f;
    }

private:
    static constexpr float kGap = 40.0f;
    struct Line {
        float y0, y1, off;
        std::vector<Box> letters;
        bool Has(const Box& b) const { // by its middle
            const float y = 0.5f * (b.y0 + b.y1);
            return y > y0 && y < y1;
        }
    };
    std::vector<Line> now, last;
};

/// A paper with a light painted in its middle: in `even` it has the colour it has at that box's
/// left top. `piece`: triangles; `at` and `mix` as Cut's; `set(v, uv)` and `get(v)`: the texture's
/// place.
template <class Vertex, class At, class Mix, class Get, class Set>
std::vector<Vertex> EvenOut(const Vertex* piece, std::size_t count, const Box& even, const At& at,
                            const Mix& mix, const Get& get, const Set& set) {
    // The texture's place at the box's left top, from the triangle that has it.
    Point uv{};
    bool known = false;
    for (std::size_t i = 0; i + 3 <= count && !known; i += 3) {
        const Point a = at(piece[i]), b = at(piece[i + 1]), c = at(piece[i + 2]);
        const float all = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (all == 0.0f) {
            continue;
        }
        const float s =
            ((even.x0 - a.x) * (c.y - a.y) - (c.x - a.x) * (even.y0 - a.y)) / all;
        const float t =
            ((b.x - a.x) * (even.y0 - a.y) - (even.x0 - a.x) * (b.y - a.y)) / all;
        if (s < -1e-3f || t < -1e-3f || s + t > 1.001f) {
            continue;
        }
        const Point u = get(piece[i]), v = get(piece[i + 1]), w = get(piece[i + 2]);
        uv = {u.x + s * (v.x - u.x) + t * (w.x - u.x), u.y + s * (v.y - u.y) + t * (w.y - u.y)};
        known = true;
    }
    if (!known) {
        return {piece, piece + count};
    }
    constexpr float kFar = 1e4f;
    const float x[4] = {-kFar, even.x0, even.x1, kFar}, y[4] = {-kFar, even.y0, even.y1, kFar};
    std::vector<Vertex> out;
    for (std::size_t i = 0; i + 3 <= count; i += 3) {
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                auto some = Cut(piece + i,
                                Outline({x[column], y[row], x[column + 1], y[row + 1]}, 0.0f), at,
                                mix);
                if (row == 1 && column == 1) {
                    std::ranges::for_each(some, [&](Vertex& v) { set(v, uv); });
                }
                out.insert(out.end(), some.begin(), some.end());
            }
        }
    }
    return out;
}

/// What the game has at its screen's edge ends there in a straight line. Floating in the room there
/// is no edge: a piece that goes up to one fades out over the last pixels.
inline constexpr float kSoftEdge = 6.0f, kSoftFoot = 2.0f; ///< a sign's words go down to the lower one
constexpr bool AtEdge(const Box& b, float screen) {
    return b.x0 <= 0.5f || b.y0 <= 0.5f || b.x1 >= screen - 0.5f || b.y1 >= kHigh - 0.5f;
}
/// `fade(v, there)`: so much of the vertex is there.
template <class Vertex, class At, class Mix, class Fade>
std::vector<Vertex> SoftEdge(const Vertex* piece, std::size_t count, const Box& b, float screen,
                             const At& at, const Mix& mix, const Fade& fade) {
    constexpr float kFar = 1e4f;
    const bool left = b.x0 <= 0.5f, right = b.x1 >= screen - 0.5f, up = b.y0 <= 0.5f,
               down = b.y1 >= kHigh - 0.5f;
    const float x[4] = {-kFar, left ? kSoftEdge : -kFar, right ? screen - kSoftEdge : kFar, kFar};
    const float y[4] = {-kFar, up ? kSoftEdge : -kFar, down ? kHigh - kSoftFoot : kFar, kFar};
    std::vector<Vertex> out;
    for (std::size_t i = 0; i + 3 <= count; i += 3) {
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (x[column] == x[column + 1] || y[row] == y[row + 1]) {
                    continue;
                }
                const auto some =
                    Cut(piece + i, Outline({x[column], y[row], x[column + 1], y[row + 1]}, 0.0f),
                        at, mix);
                out.insert(out.end(), some.begin(), some.end());
            }
        }
    }
    for (Vertex& v : out) {
        const Point p = at(v);
        float there = 1.0f;
        const auto near = [&there](bool one, float from, float over = kSoftEdge) {
            if (one) {
                there *= std::clamp(from / over, 0.0f, 1.0f);
            }
        };
        near(left, p.x);
        near(right, screen - p.x);
        near(up, p.y);
        near(down, kHigh - p.y, kSoftFoot);
        fade(v, there);
    }
    return out;
}

} // namespace VideoCore::KiuMenu

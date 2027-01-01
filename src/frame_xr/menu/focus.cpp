// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include "frame_xr/menu/focus.h"

namespace FrameXr::Menu::Focus {

namespace {

constexpr float kTouching = 4.0f; ///< dp two neighbours may lie over each other

float Gap(float a0, float a1, float b0, float b1) {
    return std::max({0.0f, b0 - a1, a0 - b1});
}

/// How far `to` is that way, sideways counting more; under 0: it isn't that way.
float Cost(Dir dir, const Rect& from, const Rect& to) {
    float ahead = 0.0f, beside = 0.0f, off = 0.0f;
    switch (dir) {
    case Dir::Up:
        ahead = from.y0 - to.y1;
        break;
    case Dir::Down:
        ahead = to.y0 - from.y1;
        break;
    case Dir::Left:
        ahead = from.x0 - to.x1;
        break;
    case Dir::Right:
        ahead = to.x0 - from.x1;
        break;
    case Dir::None:
        return -1.0f;
    }
    if (dir == Dir::Up || dir == Dir::Down) {
        beside = Gap(from.x0, from.x1, to.x0, to.x1);
        off = std::fabs(from.Cx() - to.Cx());
    } else {
        beside = Gap(from.y0, from.y1, to.y0, to.y1);
        off = std::fabs(from.Cy() - to.Cy());
    }
    if (ahead < -kTouching) {
        return -1.0f;
    }
    const bool sideways = dir == Dir::Left || dir == Dir::Right;
    if (sideways && beside > 0.0f) {
        return -1.0f; // left and right stay on the line
    }
    return std::max(ahead, 0.0f) + 2.0f * beside + 0.05f * off;
}

bool InRail(const Rect& r) {
    return r.Cx() < Dim::kRailW;
}

const Stop* Find(const std::vector<Stop>& stops, Target t) {
    const auto it = std::find_if(stops.begin(), stops.end(), [t](const Stop& s) { return s.t == t; });
    return it == stops.end() ? nullptr : &*it;
}

const Stop* Nearest(const std::vector<Stop>& stops, Point p) {
    const Stop* best = nullptr;
    float least = 0.0f;
    for (const Stop& s : stops) {
        const float dx = Gap(s.r.x0, s.r.x1, p.x, p.x), dy = Gap(s.r.y0, s.r.y1, p.y, p.y);
        const float d = std::hypot(dx, dy) + 0.01f * std::hypot(s.r.Cx() - p.x, s.r.Cy() - p.y);
        if (!best || d < least) {
            best = &s;
            least = d;
        }
    }
    return best;
}

bool InList(const MenuLayout& layout, const Rect& r) {
    return layout.bar.Valid() && layout.bar.list.Contains(r.Cx(), r.Cy());
}

bool IsSlider(const MenuLayout& layout, Target t) {
    return std::any_of(layout.sliders.begin(), layout.sliders.end(),
                       [t](const auto& s) { return s.id == t.id; });
}

/// Where a drop-down's or a dialog's things begin, 0: none is open. Its own area comes first.
std::size_t InnerFrom(const MenuLayout& layout) {
    for (std::size_t i = layout.hits.size(); i-- > 0;) {
        if (layout.hits[i].t == Target{Id::None, kMenuAreaIndex}) {
            return i + 1 < layout.hits.size() ? i + 1 : 0;
        }
    }
    return 0;
}

/// Of the page itself: not the rail, not its way back.
bool OfPage(const Stop& s) {
    return !InRail(s.r) && s.t.id != Id::SlotsBack;
}

/// Where a page begins.
const Stop* First(const std::vector<Stop>& stops) {
    for (const bool any : {false, true}) {
        const auto it = std::find_if(stops.begin(), stops.end(), [any](const Stop& s) {
            return any ? !InRail(s.r) : OfPage(s);
        });
        if (it != stops.end()) {
            return &*it;
        }
    }
    return stops.empty() ? nullptr : &stops.front();
}

} // namespace

std::vector<Stop> StopsOf(const MenuLayout& layout) {
    std::vector<Stop> out;
    for (std::size_t i = InnerFrom(layout); i < layout.hits.size(); ++i) {
        const auto& hit = layout.hits[i];
        if (hit.t.id == Id::None || hit.t.id == Id::Scrollbar || hit.t.index == kLabelIndex) {
            continue;
        }
        const Rect& r = hit.r;
        // Its middle, else a place on it that nothing over it covers
        constexpr std::array<float, 5> kAcross{0.5f, 0.25f, 0.75f, 0.08f, 0.92f};
        std::optional<Point> at;
        for (const float fy : {0.5f, 0.2f, 0.8f}) {
            for (const float fx : kAcross) {
                const Point p{r.x0 + r.W() * fx, r.y0 + r.H() * fy};
                if (!at && layout.HitTest(p.x, p.y) == hit.t) {
                    at = p;
                }
            }
        }
        if (!at) {
            continue;
        }
        const auto same = std::find_if(out.begin(), out.end(),
                                       [&hit](const Stop& s) { return s.t == hit.t; });
        if (same == out.end()) {
            out.push_back({hit.t, r, *at});
        } else { // a row and its control: one stop, as large as both
            same->r = {std::min(same->r.x0, r.x0), std::min(same->r.y0, r.y0),
                       std::max(same->r.x1, r.x1), std::max(same->r.y1, r.y1)};
        }
    }
    return out;
}

void PageFocus::Show(const MenuLayout& layout, Target prefer, std::optional<Point> near) {
    const auto stops = StopsOf(layout);
    chase_ = Dir::None;
    from_.clear();
    waits_ = false;
    Saw(stops, layout);
    const Stop* s = Find(stops, InnerFrom(layout) != 0 ? layout.chosen : prefer);
    if (!s && near) {
        s = Nearest(stops, *near);
    }
    if (!s && !stops.empty()) {
        s = First(stops);
    }
    if (s) {
        on_ = *s;
        shown_ = true;
    }
}

float PageFocus::IntoView(const MenuLayout& layout, float scroll) const {
    if (!InList(layout, on_.r) || layout.scroll_locked || InnerFrom(layout) != 0) {
        return 0.0f;
    }
    // A row that the list's edge cuts (its place is as much of it as shows)
    const Rect& list = layout.bar.list;
    const float part = std::max(0.0f, layout.scroll_step - on_.r.H());
    if (on_.r.y0 <= list.y0 + 1.0f && scroll > 0.0f) {
        return -std::min(scroll, std::max(part, 8.0f));
    }
    if (on_.r.y1 >= list.y1 - 1.0f && scroll < layout.max_scroll) {
        return std::min(layout.max_scroll - scroll, std::max(part, 8.0f));
    }
    return 0.0f;
}

PageFocus::Moved PageFocus::Step(Dir dir, const std::vector<Stop>& stops,
                                 const MenuLayout& layout, float scroll, bool may_scroll) {
    const bool along = dir == Dir::Up || dir == Dir::Down;
    const bool in_list = InList(layout, on_.r);
    const Stop* best = nullptr;
    float least = 0.0f;
    for (const Stop& s : stops) {
        if (s.t == on_.t || (along && InRail(s.r) != InRail(on_.r))) {
            continue;
        }
        const float cost = Cost(dir, on_.r, s.r);
        if (cost >= 0.0f && (!best || cost < least)) {
            best = &s;
            least = cost;
        }
    }
    if (may_scroll && along && !in_list && layout.bar.Valid() && !layout.scroll_locked &&
        InnerFrom(layout) == 0 && !InRail(on_.r) &&
        std::none_of(stops.begin(), stops.end(),
                     [&layout](const Stop& s) { return InList(layout, s.r); })) {
        // A page of text: there is nothing to go to, it scrolls
        const float by = std::max(layout.scroll_step, 24.0f);
        return {.scroll = dir == Dir::Up ? -std::min(by, std::max(scroll, 0.0f))
                                         : std::min(by, layout.max_scroll - scroll)};
    }
    const bool can = may_scroll && along && in_list && !layout.scroll_locked &&
                     InnerFrom(layout) == 0 &&
                     (dir == Dir::Up ? scroll > 0.5f : scroll < layout.max_scroll - 0.5f);
    if (can && (!best || !InList(layout, best->r))) { // more of the list first
        chase_ = dir;
        const float by = std::max(layout.scroll_step, 24.0f);
        return {.scroll = dir == Dir::Up ? -std::min(by, scroll)
                                         : std::min(by, layout.max_scroll - scroll)};
    }
    if (best) {
        on_ = *best;
        return {.scroll = IntoView(layout, scroll)};
    }
    return {};
}

PageFocus::Moved PageFocus::Move(Dir dir, const MenuLayout& layout, float scroll) {
    if (!shown_ || dir == Dir::None) {
        return {};
    }
    if (chase_ != Dir::None && chase_ == dir) {
        return {}; // on its way
    }
    chase_ = Dir::None;
    waits_ = false;
    if ((dir == Dir::Left || dir == Dir::Right) && IsSlider(layout, on_.t)) {
        return {.step = dir == Dir::Left ? -1 : 1};
    }
    return Step(dir, StopsOf(layout), layout, scroll, true);
}

void PageFocus::Saw(const std::vector<Stop>& stops, const MenuLayout& layout) {
    if (InnerFrom(layout) != 0) {
        return; // the page is still under it
    }
    page_.clear();
    for (const Stop& s : stops) {
        if (OfPage(s)) {
            page_.push_back(s.t);
        }
    }
}

PageFocus::Moved PageFocus::Follow(const MenuLayout& layout, float scroll) {
    if (!shown_) {
        return {};
    }
    const auto stops = StopsOf(layout);
    const bool inner = InnerFrom(layout) != 0;
    const bool other_page =
        !inner && std::none_of(page_.begin(), page_.end(),
                               [&stops](Target t) { return Find(stops, t) != nullptr; });
    Saw(stops, layout);
    const Dir chase = std::exchange(chase_, Dir::None);
    const bool returned = std::any_of(from_.begin(), from_.end(), [&stops](Target t) {
        return Find(stops, t) != nullptr;
    });
    if (waits_ && !inner && !returned && std::any_of(stops.begin(), stops.end(), OfPage)) {
        waits_ = false; // the rest of the page came
        on_ = *First(stops);
        return {};
    }
    if (const Stop* same = Find(stops, on_.t)) {
        on_ = *same;
        while (!from_.empty() && Find(stops, from_.back())) {
            from_.pop_back(); // back at it already
        }
        return chase == Dir::None ? Moved{} : Step(chase, stops, layout, scroll, true);
    }
    for (std::size_t i = from_.size(); i-- > 0;) {
        if (const Stop* back = Find(stops, from_[i])) {
            on_ = *back;
            from_.resize(i);
            waits_ = false; // the page that was still coming is left
            return {};
        }
    }
    const bool in_pane = !InRail(on_.r);
    const Stop* next = other_page && in_pane ? First(stops) : nullptr;
    waits_ = next && !OfPage(*next);
    if (inner) {
        next = Find(stops, layout.chosen);
    }
    if (!next) { // scrolled out of the list, gone, or a drop-down or dialog opened
        std::vector<Stop> pane = stops;
        std::erase_if(pane, [in_pane](const Stop& s) { return in_pane && InRail(s.r); });
        const Stop* near = Nearest(pane.empty() ? stops : pane, on_.at);
        next = near ? Find(stops, near->t) : nullptr;
    }
    if (!next) {
        return {};
    }
    if (inner || other_page) {
        from_.push_back(on_.t);
    }
    on_ = *next;
    return chase == Dir::None ? Moved{} : Moved{.scroll = IntoView(layout, scroll)};
}

std::optional<Point> PageFocus::At() const {
    return shown_ ? std::optional{on_.at} : std::nullopt;
}

bool PageFocus::OnSlider(const MenuLayout& layout) const {
    return shown_ && IsSlider(layout, on_.t);
}

} // namespace FrameXr::Menu::Focus

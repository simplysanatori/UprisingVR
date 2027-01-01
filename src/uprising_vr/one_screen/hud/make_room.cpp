// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "uprising_vr/one_screen/hud/make_room.h"

namespace UprisingVr::Hud {

namespace {
constexpr float kStep = 0.05f;
/// A part at half its size is as bad as one this many pixels away; smaller soon is worse.
constexpr float kHalf = 150.0f;
constexpr float kNear = 0.01f; ///< of a pixel: an edge on an edge isn't over it
} // namespace

bool Free(const Box& box, std::span<const Taken> taken) {
    return std::none_of(taken.begin(), taken.end(), [&box](const Taken& t) {
        return Meet(box, t.box, (t.pushes ? t.gap : 0.0f) - kNear);
    });
}

std::optional<Box> Nearest(const Box& wish, const Box& room, std::span<const Taken> taken,
                           float side, bool foot, float least_of) {
    std::optional<Box> best;
    float least = std::numeric_limits<float>::max();
    std::vector<float> xs, ys;
    for (int step = 0;; ++step) {
        const float k = 1.0f - kStep * static_cast<float>(step);
        const float smaller = kHalf * (1.0f - k) / k;
        if (k < least_of - kNear || smaller >= least) {
            return best;
        }
        const float w = wish.Width() * k, h = wish.Height() * k;
        const float x = wish.x0 + side * (wish.Width() - w), y = 0.5f * (wish.y0 + wish.y1 - h);
        xs.assign({wish.x0, x, wish.x1 - w, room.x0, room.x1 - w});
        ys.assign({wish.y1 - h});
        if (!foot) {
            ys.insert(ys.end(), {wish.y0, y, room.y0, room.y1 - h});
        }
        for (const Taken& t : taken) {
            xs.insert(xs.end(), {t.box.x0 - t.gap - w, t.box.x1 + t.gap});
            if (!foot) {
                ys.insert(ys.end(), {t.box.y0 - t.gap - h, t.box.y1 + t.gap});
            }
        }
        for (const float to_x : xs) {
            for (const float to_y : ys) {
                const float cost = smaller + std::abs(to_x - x) + std::abs(to_y - y);
                const Box box{to_x, to_y, to_x + w, to_y + h};
                if (cost < least && box.x0 >= room.x0 - kNear && box.x1 <= room.x1 + kNear &&
                    box.y0 >= room.y0 - kNear && box.y1 <= room.y1 + kNear &&
                    std::none_of(
                        taken.begin(), taken.end(),
                        [&box](const Taken& t) { return Meet(box, t.box, t.gap - kNear); })) {
                    best = box;
                    least = cost;
                }
            }
        }
    }
}

std::optional<Box> InPlace(const Box& wish, std::span<const Taken> taken, float side, float least) {
    for (float k = 1.0f; k >= least; k -= 0.02f) {
        const float w = wish.Width() * k, x = wish.x0 + side * (wish.Width() - w);
        const Box box{x, wish.y1 - wish.Height() * k, x + w, wish.y1};
        if (std::none_of(taken.begin(), taken.end(),
                         [&box](const Taken& t) { return Meet(box, t.box, t.gap - kNear); })) {
            return box;
        }
    }
    return std::nullopt;
}

} // namespace UprisingVr::Hud

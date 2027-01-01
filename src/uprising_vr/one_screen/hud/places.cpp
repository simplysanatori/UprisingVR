// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <vector>
#include "uprising_vr/one_screen/hud/places.h"

namespace UprisingVr::Hud {

namespace {
constexpr float kApart = 2.0f;
/// The game fits every line into 50 to 350 of its 400 pixels: that much has to stay in the
/// picture.
constexpr float kLineAside = 150.0f;
} // namespace

bool Places::Any() const {
    return std::any_of(of.begin(), of.end(), [](const Move& m) { return m.Any(); });
}

Places PlacesNow() {
    Places out;
    for (std::size_t i = 0; i < kPlaced; ++i) {
        out.of[i] = {
            static_cast<float>(g_places[i].across.load(std::memory_order_relaxed)) / 100.0f,
            static_cast<float>(g_places[i].height.load(std::memory_order_relaxed)) / 100.0f};
    }
    return out;
}

GameParts GamePartsFor(const Places& places, float wide, float high) {
    const float middle = 0.5f * wide;
    GameParts out{.bar = {0.0f, 0.0f, kBarWide, kRowFoot},
                  .score = {wide - kScoreWide, 0.0f, wide, kRowFoot},
                  .words = {middle - kWordsAside, high - kWordsHigh, middle + kWordsAside, high}};
    struct One {
        Placed part;
        Box* box;
        Move* moved;
    };
    const One all[] = {{Placed::HealthBar, &out.bar, &out.bar_moved},
                       {Placed::Score, &out.score, &out.score_moved},
                       {Placed::Subtitles, &out.words, &out.words_moved}};
    if (std::none_of(std::begin(all), std::end(all),
                     [&](const One& one) { return places[one.part].Any(); })) {
        return out;
    }
    const Box picture{0.0f, 0.0f, wide, high};
    std::vector<Taken> taken;
    for (const bool moved : {true, false}) {
        for (const One& one : all) {
            const Move& move = places[one.part];
            if (move.Any() != moved) {
                continue;
            }
            const bool words = one.part == Placed::Subtitles;
            Box line = *one.box;
            if (words) {
                line = {middle - kLineAside, line.y0, middle + kLineAside, line.y1};
            }
            const Box was = line;
            const float x = std::clamp(line.x0 + move.across * wide, 0.0f, wide - line.Width());
            const float y = std::clamp(line.y0 - move.up * high, 0.0f, high - line.Height());
            line = {x, y, x + was.Width(), y + was.Height()};
            if (!Free(line, taken)) {
                std::optional<Box> place;
                if (!moved) {
                    taken.push_back(Reticle(wide, high));
                    place = Nearest(line, picture, taken, 0.5f, false, 1.0f);
                    taken.pop_back();
                }
                if (!place) {
                    place = Nearest(line, picture, taken, 0.5f, false, 1.0f);
                }
                line = place.value_or(line);
            }
            const float dx = line.x0 - was.x0, dy = line.y0 - was.y0;
            *one.box = {one.box->x0 + dx, one.box->y0 + dy, one.box->x1 + dx, one.box->y1 + dy};
            *one.moved = {dx / wide, -dy / high};
            taken.push_back({line, kApart});
        }
    }
    return out;
}

Taken Reticle(float wide, float high) {
    constexpr float kHalf = 14.0f;
    return {{0.5f * wide - kHalf, 0.5f * high - kHalf, 0.5f * wide + kHalf, 0.5f * high + kHalf}};
}

} // namespace UprisingVr::Hud

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include "uprising_vr/look/paint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>

namespace UprisingVr::Look {

namespace {

using frame_xr::ui::Canvas;

struct Rgb3 {
    float r, g, b;
};
Rgb3 Split(uint32_t rgb) {
    return {static_cast<float>(rgb >> 16 & 255), static_cast<float>(rgb >> 8 & 255),
            static_cast<float>(rgb & 255)};
}
Rgb3 Mix(const Rgb3& a, const Rgb3& b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
uint32_t Pixel(const Rgb3& c) {
    return static_cast<uint32_t>(c.r + 0.5f) | static_cast<uint32_t>(c.g + 0.5f) << 8 |
           static_cast<uint32_t>(c.b + 0.5f) << 16 | 0xFF000000u;
}

struct Box {
    int x0, y0, x1, y1;
};
/// The canvas's pixels a shape can touch.
Box Visible(const Canvas& cv, float x0, float y0, float x1, float y1) {
    return {std::max({static_cast<int>(std::floor(x0)), cv.clip_x0, 0}),
            std::max({static_cast<int>(std::floor(y0)), cv.clip_y0, 0}),
            std::min({static_cast<int>(std::ceil(x1)), cv.clip_x1, cv.w}),
            std::min({static_cast<int>(std::ceil(y1)), cv.clip_y1, cv.h})};
}

/// How far a pixel's middle is outside a rounded rectangle (negative inside).
struct Rounded {
    float cx, cy, hx, hy, radius;
    float At(float x, float y) const {
        const float qx = std::fabs(x - cx) - hx + radius, qy = std::fabs(y - cy) - hy + radius;
        const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
        return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
    }
};

/// `color(x, y)` over a rounded rectangle (pixels), its edge `soft` pixels wide.
template <typename ColorAt>
void Shape(Canvas& cv, float x0, float y0, float x1, float y1, float radius, float soft,
           float opacity, ColorAt&& color) {
    const Rounded shape{(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (x1 - x0) * 0.5f, (y1 - y0) * 0.5f,
                        std::min({radius, (x1 - x0) * 0.5f, (y1 - y0) * 0.5f})};
    const Box b = Visible(cv, x0 - soft, y0 - soft, x1 + soft, y1 + soft);
    // Inside this every pixel is whole.
    const float edge = shape.radius + soft;
    for (int y = b.y0; y < b.y1; y++) {
        const float py = static_cast<float>(y) + 0.5f;
        const bool middle = py > y0 + edge && py < y1 - edge;
        for (int x = b.x0; x < b.x1; x++) {
            const float px = static_cast<float>(x) + 0.5f;
            float cover = 1.0f;
            if (!middle || px < x0 + edge || px > x1 - edge) {
                cover = std::clamp(0.5f - shape.At(px, py) / soft, 0.0f, 1.0f);
            }
            cover *= opacity;
            if (cover <= 0.0f) {
                continue;
            }
            const Rgb3 c = color(px, py);
            if (cover >= 1.0f) {
                cv.px[static_cast<std::size_t>(y) * static_cast<std::size_t>(cv.w) +
                      static_cast<std::size_t>(x)] = Pixel(c);
            } else {
                cv.Blend(x, y, {c.r, c.g, c.b, 1.0f}, cover);
            }
        }
    }
}

// ---- The scroll ends -------------------------------------------------------------------------

struct Point {
    float x, y;
};

/// A left end's outline, x from its outer edge (dp), of a bar from 0 to h, grown by g.
std::vector<Point> EndOutline(float h, float g) {
    std::vector<Point> out{{13.0f, -g}, {4.0f, -g}};
    const auto curve = [&out](Point a, Point b, Point to) {
        const Point from = out.back();
        constexpr int kSteps = 12;
        for (int i = 1; i <= kSteps; i++) {
            const float t = static_cast<float>(i) / kSteps, u = 1.0f - t;
            const float c0 = u * u * u, c1 = 3.0f * u * u * t, c2 = 3.0f * u * t * t,
                        c3 = t * t * t;
            out.push_back({c0 * from.x + c1 * a.x + c2 * b.x + c3 * to.x,
                           c0 * from.y + c1 * a.y + c2 * b.y + c3 * to.y});
        }
    };
    curve({-1.0f - g, -g}, {-1.0f - g, 5.0f}, {2.0f - g * 0.6f, h * 0.27f});
    curve({-4.0f - g, h * 0.32f}, {-4.0f - g, h * 0.68f}, {2.0f - g * 0.6f, h * 0.73f});
    curve({-1.0f - g, h - 5.0f}, {-1.0f - g, h + g}, {4.0f, h + g});
    out.push_back({13.0f, h + g});
    return out;
}

struct Mask {
    int w = 0, h = 0;
    float left = 0.0f, top = 0.0f; ///< of the outer edge and the bar's top, pixels
    std::vector<uint8_t> cover, mirrored;
};

/// Drawn from one thread each: the menu's, the keyboard's.
const Mask& EndMask(float scale, float h, float grow) {
    static thread_local std::map<std::tuple<int, int, int>, Mask> kept;
    const auto key = std::tuple{static_cast<int>(std::lround(scale * 256.0f)),
                                static_cast<int>(std::lround(h * 16.0f)),
                                static_cast<int>(std::lround(grow * 16.0f))};
    Mask& m = kept[key];
    if (m.w > 0) {
        return m;
    }
    const std::vector<Point> outline = EndOutline(h, grow);
    m.left = std::ceil((5.0f + grow) * scale);
    m.top = std::ceil((1.0f + grow) * scale);
    m.w = static_cast<int>(m.left + std::ceil(13.0f * scale));
    m.h = static_cast<int>(2.0f * m.top + std::ceil(h * scale));
    m.cover.assign(static_cast<std::size_t>(m.w) * static_cast<std::size_t>(m.h), 0);
    constexpr int kSub = 4;
    std::vector<int> counts(static_cast<std::size_t>(m.w));
    for (int y = 0; y < m.h; y++) {
        std::fill(counts.begin(), counts.end(), 0);
        for (int sy = 0; sy < kSub; sy++) {
            const float py =
                (static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / kSub - m.top) / scale;
            std::vector<float> cuts;
            for (std::size_t i = 0; i < outline.size(); i++) {
                const Point& a = outline[i];
                const Point& b = outline[(i + 1) % outline.size()];
                if ((a.y <= py) != (b.y <= py)) {
                    cuts.push_back(a.x + (py - a.y) * (b.x - a.x) / (b.y - a.y));
                }
            }
            std::sort(cuts.begin(), cuts.end());
            for (int x = 0; x < m.w * kSub; x++) {
                const float px = ((static_cast<float>(x) + 0.5f) / kSub - m.left) / scale;
                const auto before = std::upper_bound(cuts.begin(), cuts.end(), px) - cuts.begin();
                counts[static_cast<std::size_t>(x / kSub)] += static_cast<int>(before & 1);
            }
        }
        for (int x = 0; x < m.w; x++) {
            m.cover[static_cast<std::size_t>(y * m.w + x)] =
                static_cast<uint8_t>(counts[static_cast<std::size_t>(x)] * 255 / (kSub * kSub));
        }
    }
    m.mirrored = m.cover;
    for (int y = 0; y < m.h; y++) {
        std::reverse(m.mirrored.begin() + y * m.w, m.mirrored.begin() + (y + 1) * m.w);
    }
    return m;
}

} // namespace

void FillGradient(Kit& kit, const Rect& r, float radius, const Gradient& g, float opacity) {
    const float s = kit.Px();
    const Rgb3 from = Split(g.from), to = Split(g.to);
    const float x0 = r.x0 * s, y0 = r.y0 * s, w = r.W() * s, h = r.H() * s;
    const float dx = g.x1 - g.x0, dy = g.y1 - g.y0, len = dx * dx + dy * dy;
    Shape(kit.Target(), x0, y0, r.x1 * s, r.y1 * s, radius * s, 1.0f, opacity,
          [&](float x, float y) {
              const float t = ((x - x0) / w - g.x0) * dx + ((y - y0) / h - g.y0) * dy;
              return Mix(from, to, std::clamp(t / len, 0.0f, 1.0f));
          });
}

void FillSoft(Kit& kit, const Rect& r, float radius, float soft, uint32_t rgb, float opacity) {
    const float s = kit.Px();
    const Rgb3 c = Split(rgb);
    Shape(kit.Target(), r.x0 * s, r.y0 * s, r.x1 * s, r.y1 * s, radius * s,
          std::max(1.0f, soft * s), opacity, [&](float, float) { return c; });
}

namespace {
struct Kept {
    float s = 0.0f, x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f, radius = 0.0f;
    Canvas cv;
};
thread_local Kept kept;
} // namespace

void Paper(Kit& kit, const Rect& r, float radius) {
    const float s = kit.Px();
    Canvas& to = kit.Target();
    if (kept.s != s || kept.w != r.W() || kept.h != r.H() || kept.radius != radius) {
        kept.s = s;
        kept.w = r.W();
        kept.h = r.H();
        kept.radius = radius;
        const float w = r.W() * s, h = r.H() * s;
        kept.cv.Init(static_cast<int>(std::ceil(w)), static_cast<int>(std::ceil(h)));
        kept.cv.Clear({0.0f, 0.0f, 0.0f, 0.0f});
        const Rgb3 pink = Split(0xFAE1FA), pearl = Split(0xF9FAF9), blue = Split(0xD9DEFA),
                   mint = Split(0xDCF8F6);
        Shape(kept.cv, 0.0f, 0.0f, w, h, radius * s, 1.0f, 1.0f, [&](float x, float y) {
            const float t = (x / w + y / h) * 0.5f;
            const Rgb3 paper = t < 0.3f    ? Mix(pink, pearl, t / 0.3f)
                               : t < 0.65f ? pearl
                                           : Mix(pearl, blue, (t - 0.65f) / 0.35f);
            const float ex = (x / w - 1.0f) / 0.5f, ey = y / h / 0.5f;
            const float far = std::sqrt(ex * ex + ey * ey);
            return far < 1.0f ? Mix(mint, paper, far) : paper;
        });
        const float in = 7.0f * s, half = s;
        kept.cv.StrokeRoundRect(in + half, in + half, w - in - half, h - in - half,
                                std::max(0.0f, (radius - 7.0f) * s), 2.0f * s,
                                frame_xr::ui::rgb(255, 255, 255, 0.9f));
    }
    kept.x0 = r.x0;
    kept.y0 = r.y0;
    // Whole pixels, so it's a copy.
    const int ox = static_cast<int>(std::lround(r.x0 * s)),
              oy = static_cast<int>(std::lround(r.y0 * s));
    const int x0 = std::max({ox, to.clip_x0, 0});
    const int x1 = std::min({ox + kept.cv.w, to.clip_x1, to.w});
    for (int y = std::max({oy, to.clip_y0, 0}); y < std::min({oy + kept.cv.h, to.clip_y1, to.h});
         y++) {
        const uint32_t* from = kept.cv.px.data() + static_cast<std::ptrdiff_t>(y - oy) * kept.cv.w;
        uint32_t* out = to.px.data() + static_cast<std::ptrdiff_t>(y) * to.w;
        for (int x = x0; x < x1; x++) {
            const uint32_t p = from[x - ox];
            if (p >> 24 == 255) {
                out[x] = p;
            } else if (const float a = static_cast<float>(p >> 24) / 255.0f; a > 0.0f) {
                to.Blend(x, y,
                         {static_cast<float>(p & 255) / a, static_cast<float>(p >> 8 & 255) / a,
                          static_cast<float>(p >> 16 & 255) / a, 1.0f},
                         a);
            }
        }
    }
}

void PaperFade(Kit& kit, const Rect& r, bool from_top) {
    const float s = kit.Px();
    if (kept.s != s) {
        return;
    }
    Canvas& to = kit.Target();
    const int ox = static_cast<int>(std::lround(kept.x0 * s));
    const int oy = static_cast<int>(std::lround(kept.y0 * s));
    const int y0 = static_cast<int>(std::lround(r.y0 * s)),
              y1 = static_cast<int>(std::lround(r.y1 * s));
    const int x0 = std::max(static_cast<int>(std::lround(r.x0 * s)), std::max(ox, 0));
    const int x1 = std::min({static_cast<int>(std::lround(r.x1 * s)), ox + kept.cv.w, to.w});
    for (int y = std::max({y0, oy, 0}); y < std::min({y1, oy + kept.cv.h, to.h}); y++) {
        const float t = (static_cast<float>(y - y0) + 0.5f) / static_cast<float>(y1 - y0);
        const float cover = from_top ? 1.0f - t : t;
        const uint32_t* from = kept.cv.px.data() + static_cast<std::ptrdiff_t>(y - oy) * kept.cv.w;
        for (int x = x0; x < x1; x++) {
            const uint32_t p = from[x - ox];
            if (p >> 24 == 255) {
                to.Blend(x, y,
                         {static_cast<float>(p & 255), static_cast<float>(p >> 8 & 255),
                          static_cast<float>(p >> 16 & 255), 1.0f},
                         cover);
            }
        }
    }
}

void ScrollEnd(Kit& kit, float x, int side, float y0, float y1, float grow, uint32_t rgb) {
    const float s = kit.Px();
    const Mask& m = EndMask(s, y1 - y0, grow);
    const int top = static_cast<int>(std::lround(y0 * s - m.top));
    const int left = side > 0 ? static_cast<int>(std::lround(x * s - m.left))
                              : static_cast<int>(std::lround(x * s + m.left)) - m.w;
    kit.Target().BlendMask(left, top, (side > 0 ? m.cover : m.mirrored).data(), m.w, m.h, m.w,
                           FrameXr::Menu::Rgb(rgb));
}

void HaloText(Kit& kit, FrameXr::Menu::Face face, float x, float baseline, float size, uint32_t rgb,
              uint32_t halo_rgb, float halo, const std::string& text, int align, float opacity) {
    constexpr std::array<Point, 8> kRound{{{1.0f, 0.0f},
                                           {0.7f, 0.7f},
                                           {0.0f, 1.0f},
                                           {-0.7f, 0.7f},
                                           {-1.0f, 0.0f},
                                           {-0.7f, -0.7f},
                                           {0.0f, -1.0f},
                                           {0.7f, -0.7f}}};
    for (const Point& p : kRound) {
        kit.TextIn(face, x + p.x * halo, baseline + p.y * halo, size, halo_rgb, text, align,
                   opacity);
    }
    kit.TextIn(face, x, baseline, size, rgb, text, align, opacity);
}

} // namespace UprisingVr::Look

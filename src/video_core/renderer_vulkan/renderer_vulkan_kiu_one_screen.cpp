// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// One screen in a battle: the bottom screen's parts over the top screen's picture
// (video_core/kiu_hud2.h KiuOneScreen), in the pass that shows that picture: the window's, or the
// XR screens', once an eye. No pass of its own, and nothing at all without parts. All the parts
// are in one vertex buffer, drawn as strips: a draw for each texture and way of colouring.
//
// One screen in the menus (video_core/kiu_menu.h): the picture their parts were drawn into, over
// the top screen's. One draw.

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "common/frame_way.h"
#include "common/settings.h"
#include "video_core/kiu_effects.h"
#include "video_core/kiu_hud2.h"
#include "video_core/kiu_menu.h"
#include "video_core/kiu_powers.h"
#include "video_core/kiu_talk.h"
#include "video_core/renderer_vulkan/renderer_vulkan.h"
#include "video_core/vr_depth_shift.h"
#include "video_core/vr_hud_spacing.h"
#include "video_core/vulkan_hooks.h"

namespace Vulkan {

namespace {

namespace One = VideoCore::KiuOneScreen;
namespace K2 = VideoCore::KiuHud2;
namespace KE = VideoCore::KiuEffects;
namespace KP = VideoCore::KiuPowers;
namespace KT = VideoCore::KiuTalk;
using One::Part;

constexpr std::size_t At(Part p) {
    return static_cast<std::size_t>(p);
}

/// The pass's fragment shader's ways of colouring that aren't the sprites' own (vk_kiu_talk.cpp).
constexpr int kTevModulate = 1, kTevText = 3, kTevPowerIcon = 8, kTevMenu = 9;

struct Corner {
    float x = 0, y = 0, u = 0, v = 0;
    std::array<float, 4> color{};
};
/// Top left, top right, bottom left, bottom right.
using Quad = std::array<Corner, 4>;

Corner Mix(const Corner& a, const Corner& b, float t) {
    const auto mix = [t](float p, float q) { return p + (q - p) * t; };
    Corner c{mix(a.x, b.x), mix(a.y, b.y), mix(a.u, b.u), mix(a.v, b.v), {}};
    for (std::size_t i = 0; i < 4; ++i) {
        c.color[i] = mix(a.color[i], b.color[i]);
    }
    return c;
}

/// The part of `q`, whose sides are the screen's, that is in `box`; false: nothing. One that is
/// turned is left whole.
bool Clip(Quad& q, const K2::Box& box) {
    const auto near = [](float a, float b) { return a - b < 0.5f && b - a < 0.5f; };
    if (!near(q[0].x, q[2].x) || !near(q[1].x, q[3].x) || !near(q[0].y, q[1].y) ||
        !near(q[2].y, q[3].y)) {
        return true;
    }
    // The shares of the way across and down where the box begins and ends (it may be mirrored).
    const auto shares = [](float from, float to, float low, float high) {
        const float d = to - from;
        if (d > -1e-3f && d < 1e-3f) {
            return std::pair{0.0f, 0.0f};
        }
        float a = (low - from) / d, b = (high - from) / d;
        if (a > b) {
            std::swap(a, b);
        }
        return std::pair{std::clamp(a, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f)};
    };
    const auto [s0, s1] = shares(q[0].x, q[1].x, box.x0, box.x1);
    const auto [t0, t1] = shares(q[0].y, q[2].y, box.y0, box.y1);
    if (!(s1 > s0) || !(t1 > t0)) {
        return false;
    }
    const Quad from = q;
    const auto at = [&from](float s, float t) {
        return Mix(Mix(from[0], from[1], s), Mix(from[2], from[3], s), t);
    };
    q = {at(s0, t0), at(s1, t0), at(s0, t1), at(s1, t1)};
    return true;
}

std::array<float, 4> Color(u32 abgr) {
    std::array<float, 4> c;
    for (u32 i = 0; i < 4; ++i) {
        c[i] = static_cast<float>(abgr >> (8 * i) & 0xFF) / 255.0f;
    }
    return c;
}

Quad From(const KT::Quad& q) {
    Quad out;
    for (std::size_t i = 0; i < 4; ++i) {
        out[i] = {q.x[i], q.y[i], q.u[i], q.v[i], Color(q.color[i])};
    }
    return out;
}

/// Two triangles of the words, in the picture's pixels: of six corners the one farthest out each
/// way.
Quad QuadOf(const KiuWords::Vertex* v, float wide) {
    Quad out;
    std::array<float, 4> most;
    most.fill(-1e9f);
    for (std::size_t i = 0; i < 6; ++i) {
        const float x = 0.5f * One::kWide * wide * (1.0f + v[i].x);
        const float y = 0.5f * One::kHigh * (1.0f + v[i].y);
        const std::array<float, 4> far{-x - y, x - y, y - x, x + y};
        for (std::size_t k = 0; k < 4; ++k) {
            if (far[k] > most[k]) {
                most[k] = far[k];
                out[k] = {x, y, v[i].u, v[i].v, v[i].color};
            }
        }
    }
    return out;
}

void Grow(K2::Box& box, const KT::Quad& q) {
    const auto [x0, x1] = std::minmax_element(q.x.begin(), q.x.end());
    const auto [y0, y1] = std::minmax_element(q.y.begin(), q.y.end());
    const bool first = box.Empty();
    box = {first ? *x0 : std::min(box.x0, *x0), first ? *y0 : std::min(box.y0, *y0),
           first ? *x1 : std::max(box.x1, *x1), first ? *y1 : std::max(box.y1, *y1)};
}

/// A room's parts (Together), each from the sprites of its own.
constexpr std::pair<Part, K2::Region> kInRoom[] = {{Part::Clock, K2::Region::Clock},
                                                   {Part::Team, K2::Region::Team},
                                                   {Part::Others, K2::Region::Others},
                                                   {Part::Tabs, K2::Region::Tabs}};

Part PartOf(KT::Kind kind) {
    return kind == KT::Kind::PortraitLeft    ? Part::PortraitLeft
           : kind == KT::Kind::PortraitRight ? Part::PortraitRight
                                             : Part::Illustration;
}
Part PartOf(K2::Piece piece) {
    switch (piece) {
    case K2::Piece::Hearts:
        return Part::Hearts;
    case K2::Piece::Item: // the powers' list, from its own sprites
        return Part::Powers;
    case K2::Piece::Power:
        return Part::Power;
    case K2::Piece::Held:
        return Part::Held;
    case K2::Piece::Popup:
        return Part::Popup;
    case K2::Piece::Boss:
        break;
    }
    return Part::Boss;
}

} // namespace

void RendererVulkan::PrepareKiuPass(bool xr) {
    auto& one = kiu_one_screen;
    if (xr) {
        if (!one.xr_pass || one.xr_generation != xr_target_generation) {
            const auto format =
                static_cast<vk::Format>(VideoCore::GetXrScreenSink()->SwapchainFormat());
            one.xr_generation = xr_target_generation;
            scheduler.Finish(); // the old ones may be in use
            one.xr_pass = std::make_unique<KiuTalkPass>(
                instance, xr_target->RenderPass(), *present_pipeline_layout,
                format == vk::Format::eR8G8B8A8Srgb || format == vk::Format::eB8G8R8A8Srgb);
        }
    } else if (!one.window_pass) {
        one.window_pass = std::make_unique<KiuTalkPass>(instance, main_present_window.Renderpass(),
                                                        *present_pipeline_layout, false);
    }
    one.pipeline = (xr ? one.xr_pass : one.window_pass)->Over();
}

void RendererVulkan::UploadKiuOneScreen() {
    auto& one = kiu_one_screen;
    if (one.draws.empty()) {
        return;
    }

    constexpr u32 kStride = sizeof(float) * KiuTalkPass::kFloats;
    const u64 size = one.vertices.size() * sizeof(float);
    auto [data, offset, invalidate] = vertex_buffer.Map(size, kStride);
    std::memcpy(data, one.vertices.data(), size);
    vertex_buffer.Commit(size);
    for (auto& draw : one.draws) {
        draw.first += static_cast<u32>(offset / kStride);
    }
    if (one.draws.size() != one.told) {
        one.told = one.draws.size();
        LOG_DEBUG(Render_Vulkan, "one screen: {} draws, {} vertices", one.told,
                  one.vertices.size() / KiuTalkPass::kFloats);
    }
}

void RendererVulkan::PrepareKiuOneScreen(bool xr) {
    auto& one = kiu_one_screen;
    one.draws.clear();
    const KiuMenuLayer& layer = rasterizer.KiuMenu();
    const vk::ImageView menu = VideoCore::KiuMenu::g_live.On() ? layer.Lower() : vk::ImageView{};
    one.panel = VideoCore::KiuMenu::g_live.Panel();
    if (one.panel && !xr) {
        return; // the window has the game's own picture
    }
    if (menu) {
        PrepareKiuPass(xr);
        const auto set_for = [&](int eye) {
            const auto set = present_heap.Commit();
            const vk::ImageView top = layer.Top(eye);
            for (u32 index = 0; index < screen_infos.size(); index++) {
                update_queue.AddImageSampler(set, 0, index, index == 0 ? menu : top,
                                             present_samplers[0]);
            }
            return set;
        };
        const auto set = set_for(0);
        // Over a battle narrower than it: in its middle, as wide; what is at its edge goes on.
        const float laid = layer.Wide();
        const Common::FrameWay::Picture picture = Common::FrameWay::OnView();
        one.wide = picture.battle && !one.panel ? std::min(picture.wide, laid) : laid;
        one.vertices.clear();
        const float right = One::kWide * one.wide;
        const float past = 0.5f * (laid / one.wide - 1.0f);
        const auto corner = [&one](float x, float y, float u, float v) {
            one.vertices.insert(one.vertices.end(), {x, y, u, v, 1.0f, 1.0f, 1.0f, 1.0f});
        };
        corner(0.0f, 0.0f, 1.0f + past, 1.0f);
        corner(right, 0.0f, 1.0f + past, 0.0f);
        corner(0.0f, One::kHigh, -past, 1.0f);
        corner(right, One::kHigh, -past, 0.0f);
        one.draws.push_back(
            {0, 4, set, kTevMenu, {}, layer.TwoEyes() ? set_for(1) : vk::DescriptorSet{}});
        UploadKiuOneScreen();
        return;
    }
    if (!One::g_on.load(std::memory_order_relaxed)) {
        return;
    }
    // Whether the talk's draws are what the game says, also while they aren't drawn here.
    const KiuTalkDraws& talk = rasterizer.KiuTalk();
    if (const KT::Expected expected = KT::g_live.GetExpected(); expected.known) {
        One::g_talk_differs.store(one.choice.Card(expected, talk.Seen()),
                                  std::memory_order_relaxed);
    }
    const One::PlanFor plan_for = One::g_plan.load(std::memory_order_acquire);
    const Common::FrameWay::Picture picture = Common::FrameWay::OnView();
    if (!picture.parts || !plan_for) {
        return;
    }

    // What there is.
    const KiuHud2Draws& hud = rasterizer.KiuHud2();
    const K2::Pieces pieces = K2::g_live.GetPieces();
    const std::vector<KP::Sprite>& powers = rasterizer.KiuPowersSprites();
    const bool hud_fresh = hud.Fresh(), talk_fresh = talk.Fresh();
    const bool powers_fresh =
        rasterizer.KiuPowersFresh() && !powers.empty() && KP::g_live.Get().quads != 0;
    One::In in;
    in.wide = picture.wide;
    in.boss = pieces.boss;
    for (std::size_t i = 0; i < K2::kPieces; ++i) {
        const auto piece = static_cast<K2::Piece>(i);
        if (hud_fresh && piece != K2::Piece::Item && pieces.alpha[i] * 255.0f >= 1.0f) {
            in.at[At(PartOf(piece))] = pieces.at[i];
        }
    }
    if (powers_fresh) {
        in.at[At(Part::Powers)] = {KP::kLeft, KP::kTop, KP::kLeft + KP::kWide,
                                   KP::kTop + KP::kHigh};
    }
    if (talk_fresh && KT::g_live.Get().quads != 0) {
        for (const KT::Sprite& s : talk.Sprites()) {
            Grow(in.at[At(PartOf(s.kind))], s.quad);
        }
    }
    KE::List work = hud_fresh ? KE::g_live.Get() : KE::List{};
    work.Keep([&hud](const KE::Effect& e) { // those whose sheet the game has drawn from
        return (e.ailment ? hud.AilmentSheet() : hud.IconSheet()) != KiuHud2Draws::kNoSheet;
    });
    in.film = K2::g_live.film.load(std::memory_order_relaxed);
    if (hud_fresh && in.film && K2::g_live.quit.load(std::memory_order_relaxed) > 0.0f) {
        in.at[At(Part::Quit)] = K2::kQuit;
    }
    if (hud_fresh && K2::g_live.back.load(std::memory_order_relaxed)) {
        in.at[At(Part::Back)] = K2::kBack;
    }
    in.room = K2::g_live.room.load(std::memory_order_relaxed);
    if (hud_fresh && in.room != K2::Together::None) {
        for (const KiuHud2Draws::Sprite& s : hud.Sprites()) {
            for (const auto& [part, region] : kInRoom) {
                if (s.region == region) {
                    Grow(in.at[At(part)], s.quad);
                }
            }
        }
    }
    in.at[At(Part::Effects)] = {0.0f, 0.0f, KE::Wide(work.count), KE::kHigh};
    const One::Plan plan = plan_for(in);
    if (std::none_of(plan.begin(), plan.end(), [](const One::Place& p) {
            return p.opacity > 0.0f && !p.from.Empty() && !p.to.Empty();
        })) {
        return;
    }

    PrepareKiuPass(xr);
    one.wide = in.wide;
    one.vertices.clear();

    // The textures, a set each (a second one, an icon's alpha, in the middle).
    using View = std::pair<vk::ImageView, vk::Sampler>;
    const auto set_of = [this](const View& first, const View& second) {
        const auto set = present_heap.Commit();
        for (u32 index = 0; index < screen_infos.size(); index++) {
            const auto& [view, sampler] = index == 1 ? second : first;
            update_queue.AddImageSampler(set, 0, index, view, sampler);
        }
        return set;
    };

    /// `q` in the bottom screen's pixels, into its part's place.
    const auto add = [&one](Quad q, const One::Place& place, const K2::Box& clip,
                            vk::DescriptorSet set, int tev, const Common::Vec4f& constant,
                            float rise = 0.0f) {
        const K2::Box box{std::max(place.from.x0, clip.x0), std::max(place.from.y0, clip.y0),
                          std::min(place.from.x1, clip.x1), std::min(place.from.y1, clip.y1)};
        const float sx = place.to.Width() / place.from.Width();
        const float sy = place.to.Height() / place.from.Height();
        enum class Fades { No, Out, In };
        const auto emit = [&](Quad part, const K2::Box& within, Fades fades) {
            if (!Clip(part, within)) {
                return;
            }
            auto& v = one.vertices;
            const auto corner = [&](const Corner& c, bool low) {
                v.insert(v.end(), {place.to.x0 + (c.x - place.from.x0) * sx,
                                   place.to.y0 + (c.y - place.from.y0) * sy, c.u, c.v, c.color[0],
                                   c.color[1], c.color[2],
                                   fades == (low ? Fades::Out : Fades::In) ? 0.0f : c.color[3]});
            };
            // Joined to the strip before it by two triangles without area.
            const bool joined = !one.draws.empty() && one.draws.back().set == set &&
                                one.draws.back().tev == tev &&
                                one.draws.back().constant == constant;
            if (joined) {
                std::array<float, KiuTalkPass::kFloats> last;
                std::copy(v.end() - KiuTalkPass::kFloats, v.end(), last.begin());
                v.insert(v.end(), last.begin(), last.end());
                corner(part[0], false);
                one.draws.back().count += 6;
            } else {
                one.draws.push_back(
                    {static_cast<u32>(v.size() / KiuTalkPass::kFloats), 4, set, tev, constant});
            }
            corner(part[0], false);
            corner(part[1], false);
            corner(part[2], true);
            corner(part[3], true);
        };
        const float from = place.from.y1 - place.fade * place.from.Height();
        if (place.fade > 0.0f && box.y1 > from) {
            emit(q, {box.x0, box.y0, box.x1, from}, Fades::No);
            emit(q, {box.x0, from, box.x1, box.y1}, Fades::Out);
        } else if (rise > 0.0f) {
            const float whole = place.from.y0 + rise * place.from.Height();
            emit(q, {box.x0, box.y0, box.x1, whole}, Fades::In);
            emit(q, {box.x0, whole, box.x1, box.y1}, Fades::No);
        } else {
            emit(q, box, Fades::No);
        }
    };
    const auto shown = [&plan](Part p) -> const One::Place* {
        const One::Place& place = plan[At(p)];
        return place.opacity > 0.0f && !place.from.Empty() && !place.to.Empty() ? &place : nullptr;
    };

    // The talk's pictures, under the rest.
    if (shown(Part::PortraitLeft) || shown(Part::PortraitRight) || shown(Part::Illustration)) {
        std::vector<vk::DescriptorSet> sets;
        rasterizer.KiuTalkTextures([&](vk::ImageView view, vk::Sampler sampler) {
            sets.push_back(set_of({view, sampler}, {view, sampler}));
        });
        for (const KT::Sprite& s : talk.Sprites()) {
            const One::Place* place = shown(PartOf(s.kind));
            if (!place || s.texture >= sets.size()) {
                continue;
            }
            Quad q = From(s.quad);
            for (Corner& c : q) {
                c.color[3] *= place->opacity;
            }
            const auto constant = [&s](u32 c) { // its stage's scale is 2
                return 2.0f * static_cast<float>(s.constant >> (8 * c) & 0xFF) / 255.0f;
            };
            K2::Box clip = place->from;
            if (s.kind == KT::Kind::Illustration) { // the bands are over the rest of it
                clip.y0 = std::max(clip.y0, static_cast<float>(KT::kWindowTop));
                clip.y1 = std::min(clip.y1, static_cast<float>(KT::kWindowBottom));
            }
            add(q, *place, clip, sets[s.texture], static_cast<int>(s.tev),
                {constant(0), constant(1), constant(2), 0.0f});
        }
    }

    // What is being said, over the portraits where they are: its shadow, then its letters, with the
    // dark edge the film's have (RasterizerVulkan::EdgeKiuFilmWords): both have white clothes.
    const bool each = rasterizer.KiuWordsNow(0) && rasterizer.KiuWordsNow(1);
    for (int eye = 0; eye < 2; ++eye) {
        const KiuWords* const words = rasterizer.KiuWordsNow(eye);
        if (!words || (!shown(Part::PortraitLeft) && !shown(Part::PortraitRight))) {
            continue;
        }
        const View view = rasterizer.KiuTextureOf(*words);
        const auto set = set_of(view, view);
        const Quad shadow = QuadOf(&words->vertices[0], in.wide);
        const Quad letters = QuadOf(&words->vertices[6], in.wide);
        const std::size_t before = one.draws.size();
        constexpr float kFar = 0.55f;
        for (const Part p : {Part::PortraitLeft, Part::PortraitRight}) {
            const One::Place* portrait = shown(p);
            if (!portrait) {
                continue;
            }
            const One::Place place{portrait->to, portrait->to, 1.0f};
            const auto put = [&](const Quad& q) { add(q, place, place.from, set, kTevText, {}); };
            put(shadow);
            for (int side = 0; side < 9; ++side) {
                Quad edge = letters;
                for (Corner& c : edge) {
                    c.x += kFar * static_cast<float>(side % 3 - 1);
                    c.y += kFar * static_cast<float>(side / 3 - 1);
                    c.color = {0.0f, 0.0f, 0.0f, c.color[3]};
                }
                put(edge);
            }
            put(letters);
        }
        for (std::size_t i = before; each && i < one.draws.size(); ++i) {
            one.draws[i].eye = eye;
        }
    }

    // The HUD's pieces, coloured as in Angel's Aim (renderer_vulkan_kiu_hud2.cpp).
    {
        std::vector<View> views;
        std::vector<vk::DescriptorSet> sets(hud.Pairs().size());
        const auto draw = [&](const One::Place* place, K2::Region region, float alpha) {
            if (!place) {
                return;
            }
            if (views.empty()) {
                rasterizer.KiuHud2Textures([&views](vk::ImageView view, vk::Sampler sampler) {
                    views.emplace_back(view, sampler);
                });
            }
            const bool boss = region == K2::Region::Boss;
            for (const KiuHud2Draws::Sprite& s : hud.Sprites()) {
                if (s.region != region || !s.plain || !hud.Keep(s) || s.set >= sets.size()) {
                    continue;
                }
                const auto& [t0, t1] = hud.Pairs()[s.set];
                if (t0 >= views.size() || t1 >= views.size()) {
                    continue;
                }
                if (!sets[s.set]) {
                    sets[s.set] = set_of(views[t0], views[t1]);
                }
                Quad q = From(s.quad);
                if (region == K2::Region::Clock && K2::IsClockDigit(q[2].y, q[0].v, q[2].v)) {
                    Clip(q, {q[0].x + 1.0f, q[0].y + 1.0f, q[1].x - 1.0f, q[2].y - 1.0f});
                }
                const bool card =
                    region == K2::Region::Hearts && s.quad.color[0] == K2::kHeartsCard;
                if (region == K2::Region::Popup && One::IsHeading(q[0].y, q[2].y)) {
                    for (Corner& c : q) {
                        c.y += place->heading;
                    }
                }
                for (std::size_t k = 0; k < 4; ++k) {
                    if (boss || region == K2::Region::Back ||
                        (region == K2::Region::Hearts && s.quad.color[k] == K2::kHeartsCard)) {
                        q[k].color = {1.0f, 1.0f, 1.0f, 1.0f};
                    }
                    q[k].color[3] *= place->opacity * (boss ? std::min(alpha, 1.0f) : 1.0f);
                }
                add(q, *place, place->from, sets[s.set], s.tev, {}, card ? place->rise : 0.0f);
            }
        };
        for (std::size_t i = 0; i < K2::kPieces; ++i) {
            const auto piece = static_cast<K2::Piece>(i);
            draw(piece == K2::Piece::Item ? nullptr : shown(PartOf(piece)), K2::RegionFor(piece),
                 pieces.alpha[i]);
        }
        draw(shown(Part::Quit), K2::Region::Quit, 1.0f);
        draw(shown(Part::Back), K2::Region::Back, 1.0f);
        for (const auto& [part, region] : kInRoom) {
            draw(shown(part), region, 1.0f);
        }
    }

    // The powers' list, its name under it.
    if (const One::Place* place = shown(Part::Powers)) {
        std::vector<vk::DescriptorSet> sets;
        rasterizer.KiuPowersTextures([&](vk::ImageView view, vk::Sampler sampler) {
            sets.push_back(set_of({view, sampler}, {view, sampler}));
        });
        const float fade = KP::BarFade(powers);
        for (const KP::Sprite& sprite : powers) {
            if (sprite.texture >= sets.size()) {
                continue;
            }
            const KP::Sprite s = KP::BelowRow(sprite);
            const bool icon = s.tev == KP::Tev::Icon;
            Quad q;
            for (std::size_t k = 0; k < 4; ++k) {
                q[k] = {s.x[k], s.y[k], s.u[k], s.v[k], s.color};
                if (!icon) { // an icon's is how grey it is
                    q[k].color[3] = KP::Unfaded(s.part, s.color[3], fade) * place->opacity;
                }
            }
            K2::Box clip = place->from;
            if (KP::Clipped(s.part)) {
                clip.x0 = std::max(clip.x0, KP::kPlacesLeft);
                clip.x1 = std::min(clip.x1, KP::kPlacesRight);
            }
            add(q, *place, clip, sets[s.texture],
                icon                     ? kTevPowerIcon
                : s.tev == KP::Tev::Text ? kTevText
                                         : kTevModulate,
                icon ? Common::Vec4f{0.0f, 0.0f, 0.0f,
                                     KP::Unfaded(s.part, s.constant, fade) * place->opacity}
                     : Common::Vec4f{});
        }
    }
    // What is at work, from the game's sheets.
    if (const One::Place* place = shown(Part::Effects)) {
        std::vector<View> views;
        rasterizer.KiuHud2Textures([&views](vk::ImageView view, vk::Sampler sampler) {
            views.emplace_back(view, sampler);
        });
        const KE::Quads quads = KE::Draw(work);
        const auto put = [&](const std::vector<KE::Quad>& from, u32 sheet) {
            if (from.empty() || sheet >= hud.Pairs().size() ||
                hud.Pairs()[sheet].first >= views.size()) {
                return;
            }
            const View& view = views[hud.Pairs()[sheet].first];
            const auto set = set_of(view, view);
            for (const KE::Quad& q : from) {
                std::array<float, 4> color = q.color;
                color[3] *= place->opacity;
                add({{{q.x0, q.y0, q.u0, q.v0, color},
                      {q.x1, q.y0, q.u1, q.v0, color},
                      {q.x0, q.y1, q.u0, q.v1, color},
                      {q.x1, q.y1, q.u1, q.v1, color}}},
                    *place, place->from, set, kTevModulate, {});
            }
        };
        put(quads.icons, hud.IconSheet());
        put(quads.ailments, hud.AilmentSheet());
        put(quads.rest, hud.DigitSheet());
    }
    // The game's fade is over the lower screen's picture, these are not in it. (A power's icon has
    // its colour for how grey it is: there the constant's red is how much of it goes.)
    if (const float left = rasterizer.KiuFade(); left < 1.0f) {
        constexpr std::size_t kColor = 4;
        for (std::size_t v = kColor; v + 2 < one.vertices.size(); v += KiuTalkPass::kFloats) {
            for (std::size_t c = 0; c < 3; ++c) {
                one.vertices[v + c] *= left;
            }
        }
        for (auto& draw : one.draws) {
            if (draw.tev == kTevPowerIcon) {
                draw.constant.r() = 1.0f - left;
            }
        }
    }
    UploadKiuOneScreen();
}

void RendererVulkan::DrawKiuOneScreen(int eye, const Common::Rectangle<float>& to, float width,
                                      float height, float offset_y, const ViewPlace* place) {
    const auto& one = kiu_one_screen;
    // As deep as the HUD beside them (RasterizerVulkan::HudShiftFor): a share of the picture.
    float shift = 0.0f;
    const bool true_3d = Settings::values.vr_synthetic_3d.GetValue() == 2 &&
                         Settings::values.factor_3d.GetValue() > 0;
    if (!one.panel &&
        (true_3d || !VideoCore::DepthShift::g_top_mono.load(std::memory_order_relaxed))) {
        shift = 0.5f *
                VideoCore::HudSpacing::HudShiftNow(Settings::values.vr_hud_depth.GetValue(),
                                                        eye == 1) /
                one.wide;
    }
    const float across = to.right - to.left, down = to.bottom - to.top;
    const float sx = 2.0f * across / (One::kWide * one.wide * width);
    const float sy = 2.0f * down / (One::kHigh * height);
    PresentUniformData info = draw_info;
    // clang-format off
    info.modelview = {sx,  0.f, 0.f, 2.0f * (to.left + shift * across) / width - 1.0f,
                      0.f, sy,  0.f, 2.0f * to.top / height - 1.0f,
                      0.f, 0.f, 1.f, 0.f,
                      0.f, 0.f, 0.f, 1.f};
    // clang-format on
    vk::Viewport viewport = {
        .x = 0.0f,
        .y = offset_y,
        .width = width,
        .height = height,
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    vk::Rect2D scissor = {{static_cast<s32>(to.left), static_cast<s32>(offset_y + to.top)},
                          {static_cast<u32>(across), static_cast<u32>(down)}};
    if (place) {
        place->Apply(info.modelview, viewport, scissor, width, height);
    }
    scheduler.Record([this, viewport, scissor,
                      pipeline = place ? place->pipeline : one.pipeline](vk::CommandBuffer cmdbuf) {
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
        cmdbuf.setViewport(0, viewport);
        cmdbuf.setScissor(0, scissor);
        cmdbuf.bindVertexBuffers(0, vertex_buffer.Handle(), {0});
    });
    for (const auto& draw : one.draws) {
        if (draw.eye >= 0 && draw.eye != (eye == 1 ? 1 : 0)) {
            continue;
        }
        info.i_resolution = draw.constant;
        info.screen_id_l = draw.tev;
        const vk::DescriptorSet set = eye == 1 && draw.right ? draw.right : draw.set;
        scheduler.Record([this, info, draw, set](vk::CommandBuffer cmdbuf) {
            cmdbuf.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *present_pipeline_layout, 0,
                                      set, {});
            cmdbuf.pushConstants(*present_pipeline_layout,
                                 vk::ShaderStageFlagBits::eFragment |
                                     vk::ShaderStageFlagBits::eVertex,
                                 0, sizeof(info), &info);
            cmdbuf.draw(draw.count, 1, draw.first, 0);
        });
    }
}

} // namespace Vulkan

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// KiuMenuLayer::CoverByColor (vk_kiu_menu.h): a menu's draw that takes its colour from what is
// there covers as much as it takes. And the plane the game fades a screen with (kiu_menu.h).

#include <bit>
#include <chrono>
#include <memory>
#include <catch2/catch_test_macros.hpp>

#include "video_core/pica/regs_internal.h"
#include "video_core/renderer_vulkan/vk_kiu_menu.h"

using R = Pica::FramebufferRegs;
using Stage = Pica::TexturingRegs::TevStageConfig;

namespace {

/// Kid Icarus: Uprising's Back in a pause, as it draws it.
std::unique_ptr<Pica::RegsInternal> Back() {
    auto regs = std::make_unique<Pica::RegsInternal>();
    auto& m = regs->framebuffer.output_merger;
    m.alphablend_enable.Assign(1);
    m.alpha_test.enable.Assign(0);
    m.alpha_blending.blend_equation_rgb.Assign(R::BlendEquation::ReverseSubtract);
    m.alpha_blending.factor_source_rgb.Assign(R::BlendFactor::SourceAlpha);
    m.alpha_blending.factor_dest_rgb.Assign(R::BlendFactor::One);
    auto& last = regs->texturing.tev_stage5;
    last.sources_raw = 0x0FFF0FFF;
    last.modifiers_raw = last.ops_raw = last.scales_raw = 0;
    return regs;
}

} // namespace

TEST_CASE("KiuMenuLayer: what takes colour covers by it", "[video_core]") {
    const auto regs = Back();
    using ByColor = Vulkan::KiuMenuLayer::ByColor;
    REQUIRE(Vulkan::KiuMenuLayer::CoverByColor(*regs) == ByColor::Taken);
    const Stage& last = regs->texturing.tev_stage5;
    CHECK(last.color_op == Stage::Operation::Modulate);
    CHECK(last.color_modifier1 == Stage::ColorModifier::SourceColor);
    CHECK(last.color_modifier2 == Stage::ColorModifier::SourceAlpha);
    CHECK(last.alpha_op == Stage::Operation::Modulate);
    CHECK(last.alpha_modifier1 == Stage::AlphaModifier::SourceAlpha);
    CHECK(last.alpha_modifier2 == Stage::AlphaModifier::SourceRed);
}

TEST_CASE("KiuMenuLayer: any other draw stays the game's", "[video_core]") {
    const auto other = [](auto&& change) {
        const auto regs = Back();
        change(*regs);
        const u32 sources = regs->texturing.tev_stage5.sources_raw;
        CHECK(Vulkan::KiuMenuLayer::CoverByColor(*regs) == Vulkan::KiuMenuLayer::ByColor::No);
        CHECK(regs->texturing.tev_stage5.sources_raw == sources);
        CHECK(regs->texturing.tev_stage5.modifiers_raw == 0);
        CHECK(regs->texturing.tev_stage5.ops_raw == 0);
    };
    other([](auto& r) { r.framebuffer.output_merger.alphablend_enable.Assign(0); });
    other([](auto& r) { r.framebuffer.output_merger.alpha_test.enable.Assign(1); });
    other([](auto& r) {
        r.framebuffer.output_merger.alpha_blending.blend_equation_rgb.Assign(R::BlendEquation::Add);
    });
    other([](auto& r) {
        r.framebuffer.output_merger.alpha_blending.factor_source_rgb.Assign(R::BlendFactor::One);
    });
    other([](auto& r) { r.texturing.tev_stage5.sources_raw = 0x0F030F03; }); // it's in use
}

TEST_CASE("KiuMenu: the plane the game fades a screen with", "[video_core]") {
    namespace KM = VideoCore::KiuMenu;
    // What it adds to so much of what is there, as the game sets it.
    decltype(R::output_merger.alpha_blending) blend{};
    blend.blend_equation_rgb.Assign(R::BlendEquation::Add);
    blend.blend_equation_a.Assign(R::BlendEquation::Add);
    blend.factor_source_rgb.Assign(R::BlendFactor::One);
    blend.factor_dest_rgb.Assign(R::BlendFactor::SourceAlpha);
    blend.factor_source_a.Assign(R::BlendFactor::Zero);
    blend.factor_dest_a.Assign(R::BlendFactor::One);
    CHECK(std::bit_cast<u32>(blend) == KM::kFadeBlend);

    const KM::Plane fade{
        .vertices = 6, .blended = true, .blend = KM::kFadeBlend, .sources = KM::kFadeSources};
    CHECK(KM::MayBeFade(fade));
    const auto but = [&fade](auto KM::Plane::* of, auto to) {
        KM::Plane p = fade;
        p.*of = to;
        return KM::MayBeFade(p);
    };
    CHECK_FALSE(but(&KM::Plane::vertices, 12u));
    CHECK_FALSE(but(&KM::Plane::textured, true));
    CHECK_FALSE(but(&KM::Plane::depth_test, true));
    CHECK_FALSE(but(&KM::Plane::blended, false));
    CHECK_FALSE(but(&KM::Plane::blend, 0x01760000u)); // its alpha over what is there
    CHECK_FALSE(but(&KM::Plane::sources, 0x0FFF0FFFu));

    CHECK(KM::Covers({0.0f, 0.0f, 400.0f, 240.0f}, KM::kTopWide));
    CHECK(KM::Covers({-0.5f, 0.2f, 319.5f, 241.0f}, KM::kBottomWide));
    CHECK_FALSE(KM::Covers({0.0f, 0.0f, 320.0f, 240.0f}, KM::kTopWide));
    CHECK_FALSE(KM::Covers({0.0f, 30.0f, 320.0f, 240.0f}, KM::kBottomWide));
}

TEST_CASE("Kid Icarus menus: a question's pale button is lit where it is pointed at",
          "[video_core][kiu]") {
    namespace KM = VideoCore::KiuMenu;
    CHECK(KM::IsPale({248 / 255.0f, 243 / 255.0f, 229 / 255.0f}));
    CHECK_FALSE(KM::IsPale({1.0f, 172 / 255.0f, 135 / 255.0f}));         // what A presses
    CHECK_FALSE(KM::IsPale({252 / 255.0f, 248 / 255.0f, 224 / 255.0f})); // the window
    CHECK_FALSE(KM::IsPale(KM::kPlateLit));
    using Range = std::pair<std::size_t, std::size_t>;
    // No with its frame, then Yes, each in three.
    std::vector<KM::Slice> s{
        {{30, 147, 54, 195}},         {{54, 147, 137, 195}},        {{137, 147, 161, 195}},
        {{36, 154, 54, 188}},         {{54, 154, 137, 188}},        {{137, 154, 155, 188}},
        {{173, 154, 191, 188}, true}, {{191, 154, 274, 188}, true}, {{274, 154, 292, 188}, true}};
    CHECK(KM::PlateAt(s, {180, 170}) == Range{6, 3});
    CHECK(KM::PlateAt(s, {290, 160}) == Range{6, 3});
    CHECK(KM::PlateAt(s, {100, 170}) == Range{0, 0}); // A's
    CHECK(KM::PlateAt(s, {164, 170}) == Range{0, 0}); // between them
    CHECK(KM::PlateAt(s, {200, 100}) == Range{0, 0});
    for (int i = 3; i < 6; ++i) {
        s[i].pale = true; // three answers: two pale ones side by side
    }
    CHECK(KM::PlateAt(s, {100, 170}) == Range{3, 3});
    CHECK(KM::PlateAt(s, {200, 170}) == Range{6, 3});
    CHECK(KM::PlateAt({}, {0, 0}) == Range{0, 0});
}

TEST_CASE("Kid Icarus menus: a beam off the menu points at nothing", "[video_core][kiu]") {
    namespace KM = VideoCore::KiuMenu;
    using namespace std::chrono_literals;
    KM::Live live;
    const KM::Live::Clock::time_point t{1h};
    CHECK_FALSE(live.Pointed(t));
    live.PointAt(KM::Point{180, 170}, false, t);
    CHECK(live.Pointed(t + 100ms) == KM::Point{180, 170});
    CHECK_FALSE(live.Pointed(t + 300ms)); // it said nothing since
    live.PointAt(KM::Point{180, 170});    // a mouse that rests
    CHECK(live.Pointed(t + 2h));
    live.PointAt(std::nullopt);
    CHECK_FALSE(live.Pointed(t + 2h));
}

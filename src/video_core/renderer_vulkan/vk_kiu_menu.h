// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus: Uprising's menus on one screen (video_core/kiu_menu.h): the see-through picture the
// parts are drawn into, and the one before it, which is shown meanwhile. Turned as the game's own
// pictures are: a row of the image is a column of the screen, from its bottom up. Its alpha is how
// much of what is behind shows (1: all of it), so any of the game's blends can be kept.
//
// It has layers: the bottom screen's parts over the top screen's, and those once more for the
// other eye where the game draws both, so its own depth is in them. The present pass puts them
// together (vk_kiu_talk.cpp, tev 9).

#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "video_core/kiu_menu.h"
#include "video_core/renderer_vulkan/vk_texture_runtime.h"

namespace Pica {
struct RegsInternal;
}

namespace Vulkan {

struct BlendingState;

/// The emulation thread.
class KiuMenuLayer {
public:
    enum Layer { First, Other, Bottom, Count, None = Count };

    /// The layer to draw into, cleared if this is its first draw. `greater`: the depth test asks
    /// for greater, so the farthest is 0. Outside a pass. Null: it can't be made.
    const Framebuffer* Begin(TextureRuntime& runtime, u32 scale, u8 samples, bool greater,
                             Layer layer);
    /// The top screen's picture the game draws first; the other eye's has the same parts.
    bool IsFirst(u32 color_address) {
        if (top_address == 0) {
            top_address = color_address;
        }
        return top_address == color_address;
    }
    /// Where a draw of the top screen goes. `eye`: the one its picture is for, -1 not known. None:
    /// not another eye's, so it has nothing new.
    Layer LayerOf(u32 color_address, int eye) {
        if (IsFirst(color_address)) {
            first_eye = eye;
            return First;
        }
        return eye >= 0 && first_eye == 1 - eye ? Other : None;
    }
    /// Something of this picture is in the layer.
    bool Has(Layer layer) const {
        return open && layer < Count && begun[layer];
    }
    /// Begun, its depth is as it began: what is drawn next is over all there is in it.
    void ClearDepth(TextureRuntime& runtime);
    /// What the next draw is, in the picture (kiu_menu.h Shape), three points each.
    std::vector<VideoCore::KiuMenu::Shape>& Shapes() {
        return shapes;
    }
    /// The game's bottom screen is done, the last of a picture's: what was drawn is shown now.
    void Done();
    void Reset();

    /// The one to show, if any (null: none), and how wide it is.
    vk::ImageView Top(int eye) const {
        const Picture& p = pictures[1 - next];
        const bool other = p.has_other && (eye == 1) != p.first_is_right;
        return ViewOf(p, other ? Other : First);
    }
    vk::ImageView Lower() const {
        return ViewOf(pictures[1 - next], Bottom);
    }
    bool TwoEyes() const {
        return pictures[1 - next].has_other;
    }
    float Wide() const {
        return pictures[1 - next].wide;
    }

    enum class ByColor { No, Taken, Pale }; ///< CoverByColor
    /// The blend for a draw into it: the colour's as the game has it, the alpha as above.
    /// `by_color`: CoverByColor changed the draw.
    static void SeeThrough(BlendingState& blending, ByColor by_color);
    /// The game's fade (kiu_menu.h MayBeFade) over a layer: how much of what is behind shows stays,
    /// as the game's picture has faded by itself, and its colour is for what covers that.
    static void FadeOver(BlendingState& blending);
    /// The dark layer under a question (kiu_menu.h Part::asks): as much of what is in the layer stays
    /// as the blend's constant says. `behind`: and of what is behind it too.
    static void Darken(BlendingState& blending, bool behind);
    /// A draw that takes its colour from what is there takes nothing where it is black, whatever
    /// its alpha: the last combiner stage, where it is free, makes the alpha say so. The caller
    /// puts tev_stage5 back.
    /// `pale` (kiu_menu.h Part): drawn over what is there instead, black and white.
    static ByColor CoverByColor(Pica::RegsInternal& regs, bool pale = false);

private:
    struct Picture {
        std::array<std::unique_ptr<Surface>, Count> color; ///< the other eye's once there is one
        std::unique_ptr<Surface> depth; ///< of the layer being drawn, they come one after another
        std::array<std::unique_ptr<Framebuffer>, Count> framebuffer;
        float wide = 0.0f;
        u32 scale = 0;
        u8 samples = 0;
        bool has_other = false, first_is_right = false;
    };
    vk::ImageView ViewOf(const Picture& p, Layer layer) const {
        return shown && p.color[layer] ? p.color[layer]->ImageView() : vk::ImageView{};
    }
    std::array<Picture, 2> pictures;
    u32 next = 0; ///< the one being drawn
    bool open = false, shown = false, greater = false;
    std::array<bool, Count> begun{};
    u32 top_address = 0;
    int first_eye = -1; ///< whose the picture at it is
    std::vector<VideoCore::KiuMenu::Shape> shapes;
};

} // namespace Vulkan

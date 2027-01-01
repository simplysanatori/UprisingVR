// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Kid Icarus: Uprising, first person: the pictures a battle's 2D is drawn into
// (video_core/kiu_hud_apart.h), one for each of the last pictures of the game's, so that the one
// that goes with the eyes' pictures on view is there. On its side as the game's own; its first
// half is over black, the other over white. The present pass puts them together
// (renderer_vulkan_kiu_hud_layer.cpp).

#pragma once

#include <array>
#include <memory>

#include "video_core/kiu_hud_apart.h"
#include "video_core/renderer_vulkan/vk_texture_runtime.h"

namespace Vulkan {

/// The emulation thread.
class KiuHudLayer {
public:
    struct Picture {
        std::unique_ptr<Surface> color;
        std::unique_ptr<Framebuffer> framebuffer;
        VideoCore::KiuHud::Place place;    ///< the 2D's, as it was begun
        VideoCore::KiuHudApart::Rect rect; ///< what it is of
        VideoCore::KiuHudApart::Rect used; ///< and where it was drawn to
        float fade = 1.0f;            ///< how much the game's fades over it leave of its colours
        std::array<float, 3> light{}; ///< and what they add
        u32 out = 0; ///< where the game has the eye's picture it was drawn for; 0: nowhere
    };

    using Take = VideoCore::KiuHudApart::Taker::Take;
    Take Ask(bool use, u32 target) {
        return taker.Ask(use, target);
    }
    /// The picture to draw into, cleared if this is its first draw. Outside a pass.
    const Picture& Begin(TextureRuntime& runtime);
    /// After Begin: a draw goes there.
    void Use(const VideoCore::KiuHudApart::Rect& box) {
        pictures[next].used = VideoCore::KiuHudApart::Union(pictures[next].used, box);
    }
    bool Open() const {
        return open;
    }
    /// The game's fade is drawn over what is at `target`, after the 2D: over that too.
    void Fade(u32 target, float left, const std::array<float, 3>& light) {
        if (!open || !taker.Is(target)) {
            return;
        }
        Picture& p = pictures[next];
        p.fade *= left;
        for (std::size_t i = 0; i < light.size(); ++i) {
            p.light[i] = p.light[i] * left + light[i];
        }
    }
    /// A picture of the top screen is copied out.
    void Sent(u32 from, u32 to);
    /// The one that goes with the picture there. Null: that has no 2D apart.
    const Picture* For(u32 address) const;

private:
    std::array<Picture, 3> pictures; ///< the one on view, the one after it, the one being drawn
    std::size_t next = 0;
    bool open = false;
    VideoCore::KiuHudApart::Taker taker;
};

} // namespace Vulkan

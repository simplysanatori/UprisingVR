// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

// Draws a program's overlay (video_core/window_overlay.h) on the swapchain image, over the
// game's frame. The present thread's.

#pragma once

#include <array>
#include <memory>
#include <vector>
#include "video_core/renderer_vulkan/vk_common.h"
#include "video_core/window_overlay.h"

VK_DEFINE_HANDLE(VmaAllocation)

namespace Vulkan {

class Instance;

class PresentOverlay {
public:
    explicit PresentOverlay(const Instance& instance, vk::Format format);
    /// The queue is done with it.
    ~PresentOverlay();

    /// Into `cmdbuf`, after the game's frame was copied to `target` (in TransferDstOptimal). Leaves
    /// it in PresentSrcKHR.
    void Record(vk::CommandBuffer cmdbuf, const VideoCore::OverlayFrame& frame, vk::Image target,
                vk::Extent2D extent);
    /// After that command buffer was submitted, under the queue's lock.
    void Submitted(vk::Queue queue);
    /// The swapchain is made again (the queue is idle): its images are gone.
    void ForgetSwapchain();
    /// Nothing shows: the pictures' memory goes once the queue is done with them.
    void Rest(vk::Queue queue, std::mutex& queue_mutex);

private:
    struct Texture {
        vk::Image image;
        VmaAllocation image_memory{};
        vk::ImageView view;
        vk::Buffer staging;
        VmaAllocation staging_memory{};
        void* mapped = nullptr;
        vk::DescriptorSet set;
        vk::Fence done;       ///< signalled once nothing on the queue reads it
        bool waiting = false; ///< `done` was submitted
        std::shared_ptr<const VideoCore::OverlayPicture> picture;
        u32 width = 0, height = 0;
    };
    struct Layer {
        std::array<Texture, 2> textures;
        int now = -1;
    };
    struct Target {
        vk::Image image;
        vk::ImageView view;
        vk::Framebuffer framebuffer;
    };

    void Wait(Texture& t);
    void Make(Texture& t, u32 width, u32 height);
    void Free(Texture& t);
    void Upload(vk::CommandBuffer cmdbuf, Layer& layer,
                std::shared_ptr<const VideoCore::OverlayPicture> picture);
    vk::Framebuffer FramebufferFor(vk::Image image, vk::Extent2D extent);
    vk::Pipeline MakePipeline(bool picture);

    const Instance& instance;
    vk::Format format;
    vk::RenderPass renderpass;
    vk::DescriptorSetLayout set_layout;
    vk::DescriptorPool pool;
    vk::PipelineLayout layout;
    vk::Sampler sampler;
    vk::Pipeline fill_pipeline;
    vk::Pipeline picture_pipeline;
    std::array<Layer, VideoCore::OverlayFrame::kImages> layers;
    std::vector<Target> targets;
    std::vector<Texture*> replaced; ///< read by the last command buffer for the last time
    bool resting = true;
};

} // namespace Vulkan

// Copyright 2026 AzaharVR contributors
// Licensed under GPLv3 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
#include "common/assert.h"
#include "common/logging/log.h"
#include "video_core/host_shaders/vulkan_overlay_frag.h"
#include "video_core/host_shaders/vulkan_overlay_vert.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_present_overlay.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"

#include <vk_mem_alloc.h>

namespace Vulkan {

namespace {

constexpr vk::Format kPictureFormat = vk::Format::eR8G8B8A8Unorm;
constexpr vk::ImageSubresourceRange kColour{
    .aspectMask = vk::ImageAspectFlagBits::eColor,
    .baseMipLevel = 0,
    .levelCount = 1,
    .baseArrayLayer = 0,
    .layerCount = 1,
};

struct Push {
    std::array<float, 4> box;
    std::array<float, 4> colour;
    std::array<float, 4> across, down;
};

/// A line of a place's in clip space, where the middle is 0 and the edges are 1 away.
std::array<float, 4> InClip(const std::array<float, 3>& p) {
    return {p[0], p[1], p[0] + p[1] + 2.0f * p[2] - 1.0f, 0.0f};
}

std::array<float, 4> Clip(const VideoCore::OverlayBox& b, std::pair<u32, u32> size) {
    const float w = static_cast<float>(std::max(size.first, 1u));
    const float h = static_cast<float>(std::max(size.second, 1u));
    return {static_cast<float>(b.x0) / w * 2.0f - 1.0f, static_cast<float>(b.y0) / h * 2.0f - 1.0f,
            static_cast<float>(b.x1) / w * 2.0f - 1.0f, static_cast<float>(b.y1) / h * 2.0f - 1.0f};
}

} // namespace

PresentOverlay::PresentOverlay(const Instance& instance_, vk::Format format_)
    : instance{instance_}, format{format_} {
    const vk::Device device = instance.GetDevice();

    const vk::AttachmentDescription attachment = {
        .format = format,
        .loadOp = vk::AttachmentLoadOp::eLoad,
        .storeOp = vk::AttachmentStoreOp::eStore,
        .stencilLoadOp = vk::AttachmentLoadOp::eDontCare,
        .stencilStoreOp = vk::AttachmentStoreOp::eDontCare,
        .initialLayout = vk::ImageLayout::eTransferDstOptimal,
        .finalLayout = vk::ImageLayout::ePresentSrcKHR,
    };
    const vk::AttachmentReference color_ref = {
        .attachment = 0,
        .layout = vk::ImageLayout::eColorAttachmentOptimal,
    };
    const vk::SubpassDescription subpass = {
        .pipelineBindPoint = vk::PipelineBindPoint::eGraphics,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color_ref,
    };
    const std::array dependencies = {
        vk::SubpassDependency{
            .srcSubpass = VK_SUBPASS_EXTERNAL,
            .dstSubpass = 0,
            .srcStageMask = vk::PipelineStageFlagBits::eTransfer,
            .dstStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput,
            .srcAccessMask = vk::AccessFlagBits::eTransferWrite,
            .dstAccessMask = vk::AccessFlagBits::eColorAttachmentRead |
                             vk::AccessFlagBits::eColorAttachmentWrite,
        },
        vk::SubpassDependency{
            .srcSubpass = 0,
            .dstSubpass = VK_SUBPASS_EXTERNAL,
            .srcStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput,
            .dstStageMask = vk::PipelineStageFlagBits::eAllCommands,
            .srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
            .dstAccessMask = vk::AccessFlagBits::eMemoryRead,
        },
    };
    renderpass = device.createRenderPass({
        .attachmentCount = 1,
        .pAttachments = &attachment,
        .subpassCount = 1,
        .pSubpasses = &subpass,
        .dependencyCount = static_cast<u32>(dependencies.size()),
        .pDependencies = dependencies.data(),
    });

    sampler = device.createSampler({
        .magFilter = vk::Filter::eLinear,
        .minFilter = vk::Filter::eLinear,
        .mipmapMode = vk::SamplerMipmapMode::eNearest,
        .addressModeU = vk::SamplerAddressMode::eClampToEdge,
        .addressModeV = vk::SamplerAddressMode::eClampToEdge,
        .addressModeW = vk::SamplerAddressMode::eClampToEdge,
    });
    const vk::DescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = vk::DescriptorType::eCombinedImageSampler,
        .descriptorCount = 1,
        .stageFlags = vk::ShaderStageFlagBits::eFragment,
        .pImmutableSamplers = &sampler,
    };
    set_layout = device.createDescriptorSetLayout({.bindingCount = 1, .pBindings = &binding});
    constexpr u32 kSets = static_cast<u32>(VideoCore::OverlayFrame::kImages) * 2;
    const vk::DescriptorPoolSize pool_size = {vk::DescriptorType::eCombinedImageSampler, kSets};
    pool = device.createDescriptorPool(
        {.maxSets = kSets, .poolSizeCount = 1, .pPoolSizes = &pool_size});
    const std::array<vk::DescriptorSetLayout, kSets> set_layouts = [&] {
        std::array<vk::DescriptorSetLayout, kSets> out;
        out.fill(set_layout);
        return out;
    }();
    const auto sets = device.allocateDescriptorSets({
        .descriptorPool = pool,
        .descriptorSetCount = kSets,
        .pSetLayouts = set_layouts.data(),
    });
    std::size_t at = 0;
    for (Layer& layer : layers) {
        for (Texture& t : layer.textures) {
            t.set = sets[at++];
            t.done = device.createFence({});
        }
    }

    const vk::PushConstantRange push = {
        .stageFlags = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
        .offset = 0,
        .size = sizeof(Push),
    };
    layout = device.createPipelineLayout({
        .setLayoutCount = 1,
        .pSetLayouts = &set_layout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push,
    });
    fill_pipeline = MakePipeline(false);
    picture_pipeline = MakePipeline(true);
}

PresentOverlay::~PresentOverlay() {
    const vk::Device device = instance.GetDevice();
    ForgetSwapchain();
    for (Layer& layer : layers) {
        for (Texture& t : layer.textures) {
            Free(t);
            device.destroyFence(t.done);
        }
    }
    device.destroyPipeline(fill_pipeline);
    device.destroyPipeline(picture_pipeline);
    device.destroyPipelineLayout(layout);
    device.destroyDescriptorPool(pool);
    device.destroyDescriptorSetLayout(set_layout);
    device.destroySampler(sampler);
    device.destroyRenderPass(renderpass);
}

vk::Pipeline PresentOverlay::MakePipeline(bool picture) {
    const vk::Device device = instance.GetDevice();
    const vk::ShaderModule vert =
        Compile(HostShaders::VULKAN_OVERLAY_VERT, vk::ShaderStageFlagBits::eVertex, device);
    const vk::ShaderModule frag =
        Compile(HostShaders::VULKAN_OVERLAY_FRAG, vk::ShaderStageFlagBits::eFragment, device,
                picture ? "#define PICTURE 1\n" : "");
    const std::array stages = {
        vk::PipelineShaderStageCreateInfo{
            .stage = vk::ShaderStageFlagBits::eVertex, .module = vert, .pName = "main"},
        vk::PipelineShaderStageCreateInfo{
            .stage = vk::ShaderStageFlagBits::eFragment, .module = frag, .pName = "main"},
    };
    const vk::PipelineVertexInputStateCreateInfo vertex_input{};
    const vk::PipelineInputAssemblyStateCreateInfo assembly = {
        .topology = vk::PrimitiveTopology::eTriangleStrip};
    const vk::PipelineViewportStateCreateInfo viewport = {.viewportCount = 1, .scissorCount = 1};
    const vk::PipelineRasterizationStateCreateInfo raster = {
        .cullMode = vk::CullModeFlagBits::eNone, .lineWidth = 1.0f};
    const vk::PipelineMultisampleStateCreateInfo multisample = {
        .rasterizationSamples = vk::SampleCountFlagBits::e1};
    const vk::PipelineDepthStencilStateCreateInfo depth{};
    const vk::PipelineColorBlendAttachmentState blend = {
        .blendEnable = true,
        .srcColorBlendFactor = vk::BlendFactor::eOne,
        .dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .colorBlendOp = vk::BlendOp::eAdd,
        .srcAlphaBlendFactor = vk::BlendFactor::eOne,
        .dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .alphaBlendOp = vk::BlendOp::eAdd,
        .colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                          vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA,
    };
    const vk::PipelineColorBlendStateCreateInfo blending = {.attachmentCount = 1,
                                                            .pAttachments = &blend};
    const std::array dynamic = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    const vk::PipelineDynamicStateCreateInfo dynamic_state = {
        .dynamicStateCount = static_cast<u32>(dynamic.size()), .pDynamicStates = dynamic.data()};
    const auto [result, pipeline] = device.createGraphicsPipeline(
        {}, {
                .stageCount = static_cast<u32>(stages.size()),
                .pStages = stages.data(),
                .pVertexInputState = &vertex_input,
                .pInputAssemblyState = &assembly,
                .pViewportState = &viewport,
                .pRasterizationState = &raster,
                .pMultisampleState = &multisample,
                .pDepthStencilState = &depth,
                .pColorBlendState = &blending,
                .pDynamicState = &dynamic_state,
                .layout = layout,
                .renderPass = renderpass,
            });
    ASSERT_MSG(result == vk::Result::eSuccess, "Unable to build the overlay's pipeline");
    device.destroyShaderModule(vert);
    device.destroyShaderModule(frag);
    return pipeline;
}

void PresentOverlay::Wait(Texture& t) {
    if (!t.waiting) {
        return;
    }
    const vk::Device device = instance.GetDevice();
    while (device.waitForFences(t.done, true, std::numeric_limits<u64>::max()) !=
           vk::Result::eSuccess) {
    }
    device.resetFences(t.done);
    t.waiting = false;
}

void PresentOverlay::Free(Texture& t) {
    const vk::Device device = instance.GetDevice();
    if (t.view) {
        device.destroyImageView(t.view);
        t.view = nullptr;
    }
    if (t.image) {
        vmaDestroyImage(instance.GetAllocator(), t.image, t.image_memory);
        t.image = nullptr;
    }
    if (t.staging) {
        vmaDestroyBuffer(instance.GetAllocator(), t.staging, t.staging_memory);
        t.staging = nullptr;
    }
    t.mapped = nullptr;
    t.picture.reset();
    t.width = t.height = 0;
}

void PresentOverlay::Make(Texture& t, u32 width, u32 height) {
    if (t.image && t.width == width && t.height == height) {
        return;
    }
    Free(t);
    const vk::Device device = instance.GetDevice();
    const VkImageCreateInfo image_info = static_cast<VkImageCreateInfo>(vk::ImageCreateInfo{
        .imageType = vk::ImageType::e2D,
        .format = kPictureFormat,
        .extent = {width, height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = vk::SampleCountFlagBits::e1,
        .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
    });
    const VmaAllocationCreateInfo image_alloc = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
    VkImage image{};
    VkResult result = vmaCreateImage(instance.GetAllocator(), &image_info, &image_alloc, &image,
                                     &t.image_memory, nullptr);
    ASSERT_MSG(result == VK_SUCCESS, "Failed allocating the overlay's picture: {}",
               static_cast<int>(result));
    t.image = vk::Image{image};
    t.view = device.createImageView({
        .image = t.image,
        .viewType = vk::ImageViewType::e2D,
        .format = kPictureFormat,
        .subresourceRange = kColour,
    });

    const VkBufferCreateInfo buffer_info = static_cast<VkBufferCreateInfo>(vk::BufferCreateInfo{
        .size = static_cast<vk::DeviceSize>(width) * height * sizeof(u32),
        .usage = vk::BufferUsageFlagBits::eTransferSrc,
    });
    const VmaAllocationCreateInfo buffer_alloc = {
        .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                 VMA_ALLOCATION_CREATE_MAPPED_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST,
    };
    VkBuffer buffer{};
    VmaAllocationInfo mapped{};
    result = vmaCreateBuffer(instance.GetAllocator(), &buffer_info, &buffer_alloc, &buffer,
                             &t.staging_memory, &mapped);
    ASSERT_MSG(result == VK_SUCCESS, "Failed allocating the overlay's upload: {}",
               static_cast<int>(result));
    t.staging = vk::Buffer{buffer};
    t.mapped = mapped.pMappedData;
    t.width = width;
    t.height = height;

    const vk::DescriptorImageInfo info = {
        .imageView = t.view,
        .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
    };
    device.updateDescriptorSets(
        vk::WriteDescriptorSet{
            .dstSet = t.set,
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = vk::DescriptorType::eCombinedImageSampler,
            .pImageInfo = &info,
        },
        {});
}

void PresentOverlay::Upload(vk::CommandBuffer cmdbuf, Layer& layer,
                            std::shared_ptr<const VideoCore::OverlayPicture> picture) {
    if (layer.now >= 0 && layer.textures[layer.now].picture == picture) {
        return;
    }
    const int next = layer.now < 0 ? 0 : 1 - layer.now;
    if (layer.now >= 0) {
        replaced.push_back(&layer.textures[layer.now]);
    }
    layer.now = next;
    Texture& t = layer.textures[next];
    Wait(t);
    Make(t, picture->width, picture->height);
    std::memcpy(t.mapped, picture->pixels.data(),
                std::min(picture->pixels.size(),
                         static_cast<std::size_t>(picture->width) * picture->height) *
                    sizeof(u32));
    vmaFlushAllocation(instance.GetAllocator(), t.staging_memory, 0, VK_WHOLE_SIZE);
    t.picture = std::move(picture);

    const auto barrier = [&](vk::ImageLayout from, vk::ImageLayout to, vk::AccessFlags src,
                             vk::AccessFlags dst, vk::PipelineStageFlags src_stage,
                             vk::PipelineStageFlags dst_stage) {
        const vk::ImageMemoryBarrier b = {
            .srcAccessMask = src,
            .dstAccessMask = dst,
            .oldLayout = from,
            .newLayout = to,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = t.image,
            .subresourceRange = kColour,
        };
        cmdbuf.pipelineBarrier(src_stage, dst_stage, {}, {}, {}, b);
    };
    barrier(vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal, {},
            vk::AccessFlagBits::eTransferWrite, vk::PipelineStageFlagBits::eTopOfPipe,
            vk::PipelineStageFlagBits::eTransfer);
    cmdbuf.copyBufferToImage(
        t.staging, t.image, vk::ImageLayout::eTransferDstOptimal,
        vk::BufferImageCopy{
            .imageSubresource = {vk::ImageAspectFlagBits::eColor, 0, 0, 1},
            .imageExtent = {t.width, t.height, 1},
        });
    barrier(vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
            vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader);
}

vk::Framebuffer PresentOverlay::FramebufferFor(vk::Image image, vk::Extent2D extent) {
    const auto it = std::find_if(targets.begin(), targets.end(),
                                 [image](const Target& t) { return t.image == image; });
    if (it != targets.end()) {
        return it->framebuffer;
    }
    const vk::Device device = instance.GetDevice();
    Target t{.image = image};
    t.view = device.createImageView({
        .image = image,
        .viewType = vk::ImageViewType::e2D,
        .format = format,
        .subresourceRange = kColour,
    });
    t.framebuffer = device.createFramebuffer({
        .renderPass = renderpass,
        .attachmentCount = 1,
        .pAttachments = &t.view,
        .width = extent.width,
        .height = extent.height,
        .layers = 1,
    });
    targets.push_back(t);
    return t.framebuffer;
}

void PresentOverlay::ForgetSwapchain() {
    const vk::Device device = instance.GetDevice();
    for (const Target& t : targets) {
        device.destroyFramebuffer(t.framebuffer);
        device.destroyImageView(t.view);
    }
    targets.clear();
}

void PresentOverlay::Record(vk::CommandBuffer cmdbuf, const VideoCore::OverlayFrame& frame,
                            vk::Image target, vk::Extent2D extent) {
    resting = false;
    for (std::size_t i = 0; i < layers.size(); i++) {
        Layer& layer = layers[i];
        if (const auto& picture = frame.images[i].picture) {
            Upload(cmdbuf, layer, picture);
        } else if (layer.now >= 0) {
            replaced.push_back(&layer.textures[layer.now]);
            layer.now = -1;
        }
    }

    const vk::RenderPassBeginInfo begin = {
        .renderPass = renderpass,
        .framebuffer = FramebufferFor(target, extent),
        .renderArea = {{0, 0}, extent},
    };
    cmdbuf.beginRenderPass(begin, vk::SubpassContents::eInline);
    cmdbuf.setViewport(0, vk::Viewport{0.0f, 0.0f, static_cast<float>(extent.width),
                                       static_cast<float>(extent.height), 0.0f, 1.0f});
    cmdbuf.setScissor(0, vk::Rect2D{{0, 0}, extent});
    const auto size = Layout::PictureSize(frame.view, extent.width, extent.height);
    const auto draw = [&](const VideoCore::OverlayBox& box, const std::array<float, 4>& colour) {
        for (int i = 0; i < frame.view.Places(); ++i) {
            const Layout::Place place = Layout::PlaceOf(frame.view, i);
            const Push push{Clip(box, size), colour, InClip(place.x), InClip(place.y)};
            cmdbuf.pushConstants(
                layout, vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment, 0,
                sizeof(push), &push);
            cmdbuf.draw(4, 1, 0, 0);
        }
    };
    if (!frame.fills.empty()) {
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, fill_pipeline);
        for (const auto& fill : frame.fills) {
            draw(fill.box, fill.colour);
        }
    }
    for (std::size_t i = 0; i < layers.size(); i++) {
        if (layers[i].now < 0) {
            continue;
        }
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eGraphics, picture_pipeline);
        cmdbuf.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, layout, 0,
                                  layers[i].textures[layers[i].now].set, {});
        draw(frame.images[i].box, {});
    }
    cmdbuf.endRenderPass();
}

void PresentOverlay::Submitted(vk::Queue queue) {
    for (Texture* t : replaced) {
        if (!t->waiting) { // signals once everything submitted before it is done
            queue.submit(vk::ArrayProxy<const vk::SubmitInfo>{}, t->done);
            t->waiting = true;
        }
    }
    replaced.clear();
}

void PresentOverlay::Rest(vk::Queue queue, std::mutex& queue_mutex) {
    if (resting) {
        return;
    }
    for (Layer& layer : layers) {
        if (layer.now >= 0) {
            replaced.push_back(&layer.textures[layer.now]);
            layer.now = -1;
        }
    }
    if (!replaced.empty()) {
        std::scoped_lock lock{queue_mutex};
        Submitted(queue);
        return; // freed at a later frame
    }
    const vk::Device device = instance.GetDevice();
    for (Layer& layer : layers) {
        for (Texture& t : layer.textures) {
            if (t.waiting && device.getFenceStatus(t.done) != vk::Result::eSuccess) {
                return;
            }
        }
    }
    for (Layer& layer : layers) {
        for (Texture& t : layer.textures) {
            Wait(t);
            Free(t);
        }
    }
    resting = true;
}

} // namespace Vulkan

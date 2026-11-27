#pragma once

#include "VulkanContext.hpp"

#include <algorithm>
#include <array>
#include <vector>

// The images shown in the window + depth buffer + render pass + framebuffers.
// recreate() rebuilds everything when the window changes size.
class Swapchain {
public:
    Swapchain(const VulkanContext& ctx, const Window& window) : ctx_(ctx) {
        pickDepthFormat();
        create(window);
        createRenderPass();  // needs the color format -> after create()
        createFramebuffers();
    }

    ~Swapchain() {
        destroyResources();
        vkDestroyRenderPass(ctx_.device(), renderPass_, nullptr);
    }

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    void recreate(const Window& window) {
        window.waitWhileMinimized();
        ctx_.waitIdle();
        destroyResources();
        create(window);
        createFramebuffers();
    }

    VkSwapchainKHR handle() const                { return swapchain_; }
    VkExtent2D     extent() const                { return extent_; }
    VkRenderPass   renderPass() const            { return renderPass_; }
    VkFramebuffer  framebuffer(uint32_t i) const { return framebuffers_[i]; }
    VkSemaphore    renderFinished(uint32_t i) const { return renderFinished_[i]; }
    float aspect() const { return static_cast<float>(extent_.width) / static_cast<float>(extent_.height); }

private:
    void pickDepthFormat() {
        for (VkFormat f : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}) {
            VkFormatProperties props;
            vkGetPhysicalDeviceFormatProperties(ctx_.physicalDevice(), f, &props);
            if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
                depthFormat_ = f;
                return;
            }
        }
        throw std::runtime_error("no depth format");
    }

    void create(const Window& window) {
        VkPhysicalDevice gpu = ctx_.physicalDevice();
        VkSurfaceKHR surface = ctx_.surface();

        VkSurfaceCapabilitiesKHR caps;
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);

        uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, formats.data());
        VkSurfaceFormatKHR format = formats[0];
        for (auto& f : formats)
            if (f.format == VK_FORMAT_B8G8R8A8_SRGB && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                format = f;
        colorFormat_ = format.format;

        if (caps.currentExtent.width != UINT32_MAX) {
            extent_ = caps.currentExtent;
        } else {
            VkExtent2D size = window.framebufferSize();
            extent_.width = std::clamp(size.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent_.height = std::clamp(size.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }

        uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0) imageCount = std::min(imageCount, caps.maxImageCount);

        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface;
        ci.minImageCount = imageCount;
        ci.imageFormat = format.format;
        ci.imageColorSpace = format.colorSpace;
        ci.imageExtent = extent_;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        uint32_t families[] = {ctx_.graphicsFamily(), ctx_.presentFamily()};
        if (families[0] != families[1]) {
            ci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            ci.queueFamilyIndexCount = 2;
            ci.pQueueFamilyIndices = families;
        } else {
            ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }
        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;  // vsync, always available
        ci.clipped = VK_TRUE;
        vkCheck(vkCreateSwapchainKHR(ctx_.device(), &ci, nullptr, &swapchain_), "vkCreateSwapchainKHR");

        vkGetSwapchainImagesKHR(ctx_.device(), swapchain_, &n, nullptr);
        images_.resize(n);
        vkGetSwapchainImagesKHR(ctx_.device(), swapchain_, &n, images_.data());

        views_.resize(n);
        for (uint32_t i = 0; i < n; i++)
            views_[i] = ctx_.createImageView(images_[i], colorFormat_, VK_IMAGE_ASPECT_COLOR_BIT);

        // One "render finished" semaphore per image
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        renderFinished_.resize(n);
        for (auto& s : renderFinished_)
            vkCheck(vkCreateSemaphore(ctx_.device(), &si, nullptr, &s), "vkCreateSemaphore");

        createDepth();
    }

    void createDepth() {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.extent = {extent_.width, extent_.height, 1};
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.format = depthFormat_;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        vkCheck(vkCreateImage(ctx_.device(), &ci, nullptr, &depthImage_), "vkCreateImage");

        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(ctx_.device(), depthImage_, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = ctx_.findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkCheck(vkAllocateMemory(ctx_.device(), &ai, nullptr, &depthMemory_), "vkAllocateMemory (depth)");
        vkBindImageMemory(ctx_.device(), depthImage_, depthMemory_, 0);

        depthView_ = ctx_.createImageView(depthImage_, depthFormat_, VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    void createRenderPass() {
        VkAttachmentDescription color{};
        color.format = colorFormat_;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentDescription depth{};
        depth.format = depthFormat_;
        depth.samples = VK_SAMPLE_COUNT_1_BIT;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pDepthStencilAttachment = &depthRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        std::array<VkAttachmentDescription, 2> attachments{color, depth};
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ci.attachmentCount = static_cast<uint32_t>(attachments.size());
        ci.pAttachments = attachments.data();
        ci.subpassCount = 1;
        ci.pSubpasses = &subpass;
        ci.dependencyCount = 1;
        ci.pDependencies = &dep;
        vkCheck(vkCreateRenderPass(ctx_.device(), &ci, nullptr, &renderPass_), "vkCreateRenderPass");
    }

    void createFramebuffers() {
        framebuffers_.resize(views_.size());
        for (size_t i = 0; i < views_.size(); i++) {
            std::array<VkImageView, 2> attachments{views_[i], depthView_};
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass = renderPass_;
            ci.attachmentCount = static_cast<uint32_t>(attachments.size());
            ci.pAttachments = attachments.data();
            ci.width = extent_.width;
            ci.height = extent_.height;
            ci.layers = 1;
            vkCheck(vkCreateFramebuffer(ctx_.device(), &ci, nullptr, &framebuffers_[i]), "vkCreateFramebuffer");
        }
    }

    void destroyResources() {
        VkDevice d = ctx_.device();
        for (auto fb : framebuffers_) vkDestroyFramebuffer(d, fb, nullptr);
        framebuffers_.clear();
        vkDestroyImageView(d, depthView_, nullptr);
        vkDestroyImage(d, depthImage_, nullptr);
        vkFreeMemory(d, depthMemory_, nullptr);
        for (auto v : views_) vkDestroyImageView(d, v, nullptr);
        views_.clear();
        for (auto s : renderFinished_) vkDestroySemaphore(d, s, nullptr);
        renderFinished_.clear();
        vkDestroySwapchainKHR(d, swapchain_, nullptr);
    }

    const VulkanContext& ctx_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkSemaphore> renderFinished_;

    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;

    VkRenderPass renderPass_ = VK_NULL_HANDLE;
};

#pragma once

#include "Window.hpp"

#include <cstring>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

inline void vkCheck(VkResult r, const char* what) {
    if (r != VK_SUCCESS)
        throw std::runtime_error(std::string(what) + " failed (VkResult " + std::to_string(r) + ")");
}

// Everything you create once: instance, surface, GPU, device, queues, command pool.
// Also holds the memory helpers used by the other classes.
class VulkanContext {
public:
    explicit VulkanContext(Window& window) {
        createInstance();
        vkCheck(glfwCreateWindowSurface(instance_, window.handle(), nullptr, &surface_), "glfwCreateWindowSurface");
        pickPhysicalDevice();
        createDevice();
        createCommandPool();
    }

    ~VulkanContext() {
        if (device_) {
            vkDeviceWaitIdle(device_);
            vkDestroyCommandPool(device_, commandPool_, nullptr);
            vkDestroyDevice(device_, nullptr);
        }
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        vkDestroyInstance(instance_, nullptr);
    }

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    VkDevice         device() const         { return device_; }
    VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    VkSurfaceKHR     surface() const        { return surface_; }
    VkQueue          graphicsQueue() const  { return graphicsQueue_; }
    VkQueue          presentQueue() const   { return presentQueue_; }
    uint32_t         graphicsFamily() const { return graphicsFamily_; }
    uint32_t         presentFamily() const  { return presentFamily_; }
    VkCommandPool    commandPool() const    { return commandPool_; }

    void waitIdle() const { vkDeviceWaitIdle(device_); }

    // ---- Helpers ----------------------------------------------------------
    uint32_t findMemoryType(uint32_t bits, VkMemoryPropertyFlags wanted) const {
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & wanted) == wanted)
                return i;
        throw std::runtime_error("no suitable memory type");
    }

    void createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                      VkBuffer& buffer, VkDeviceMemory& memory) const {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size;
        bi.usage = usage;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        vkCheck(vkCreateBuffer(device_, &bi, nullptr, &buffer), "vkCreateBuffer");

        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device_, buffer, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = findMemoryType(req.memoryTypeBits, props);
        vkCheck(vkAllocateMemory(device_, &ai, nullptr, &memory), "vkAllocateMemory");
        vkBindBufferMemory(device_, buffer, memory, 0);
    }

    void copyBuffer(VkBuffer src, VkBuffer dst, VkDeviceSize size) const {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = commandPool_;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VkCommandBuffer cmd;
        vkCheck(vkAllocateCommandBuffers(device_, &ai, &cmd), "vkAllocateCommandBuffers");

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        VkBufferCopy region{0, 0, size};
        vkCmdCopyBuffer(cmd, src, dst, 1, &region);
        vkEndCommandBuffer(cmd);

        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        vkQueueSubmit(graphicsQueue_, 1, &submit, VK_NULL_HANDLE);
        vkQueueWaitIdle(graphicsQueue_);
        vkFreeCommandBuffers(device_, commandPool_, 1, &cmd);
    }

    VkImageView createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspect) const {
        VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        ci.image = image;
        ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ci.format = format;
        ci.subresourceRange = {aspect, 0, 1, 0, 1};
        VkImageView view;
        vkCheck(vkCreateImageView(device_, &ci, nullptr, &view), "vkCreateImageView");
        return view;
    }

private:
#ifdef NDEBUG
    static constexpr bool kValidation = false;
#else
    static constexpr bool kValidation = true;
#endif

    void createInstance() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "OBJ Viewer";
        app.apiVersion = VK_API_VERSION_1_0;

        uint32_t extCount = 0;
        const char** exts = glfwGetRequiredInstanceExtensions(&extCount);
        if (!exts) throw std::runtime_error("Vulkan not supported by GLFW");

        // Validation layers in debug, if installed (they come with the SDK)
        std::vector<const char*> layers;
        if (kValidation) {
            uint32_t n = 0;
            vkEnumerateInstanceLayerProperties(&n, nullptr);
            std::vector<VkLayerProperties> available(n);
            vkEnumerateInstanceLayerProperties(&n, available.data());
            for (auto& l : available)
                if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0)
                    layers.push_back("VK_LAYER_KHRONOS_validation");
        }

        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        ci.enabledExtensionCount = extCount;
        ci.ppEnabledExtensionNames = exts;
        ci.enabledLayerCount = static_cast<uint32_t>(layers.size());
        ci.ppEnabledLayerNames = layers.data();
        vkCheck(vkCreateInstance(&ci, nullptr, &instance_), "vkCreateInstance");
    }

    void pickPhysicalDevice() {
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(instance_, &n, nullptr);
        if (n == 0) throw std::runtime_error("no Vulkan GPU found");
        std::vector<VkPhysicalDevice> gpus(n);
        vkEnumeratePhysicalDevices(instance_, &n, gpus.data());

        int bestScore = -1;
        for (auto gpu : gpus) {
            uint32_t qn = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qn, qs.data());

            std::optional<uint32_t> g, p;
            for (uint32_t i = 0; i < qn; i++) {
                if (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) g = g.value_or(i);
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface_, &present);
                if (present) p = p.value_or(i);
            }
            if (!g || !p) continue;

            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(gpu, &props);
            int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
            if (score > bestScore) {
                bestScore = score;
                physicalDevice_ = gpu;
                graphicsFamily_ = *g;
                presentFamily_ = *p;
            }
        }
        if (!physicalDevice_) throw std::runtime_error("no suitable GPU");

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physicalDevice_, &props);
        std::cout << "GPU: " << props.deviceName << "\n";
    }

    void createDevice() {
        float priority = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> queues;
        for (uint32_t family : {graphicsFamily_, presentFamily_}) {
            if (!queues.empty() && queues[0].queueFamilyIndex == family) continue;
            VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            q.queueFamilyIndex = family;
            q.queueCount = 1;
            q.pQueuePriorities = &priority;
            queues.push_back(q);
        }

        const char* ext = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        VkPhysicalDeviceFeatures features{};

        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = static_cast<uint32_t>(queues.size());
        ci.pQueueCreateInfos = queues.data();
        ci.enabledExtensionCount = 1;
        ci.ppEnabledExtensionNames = &ext;
        ci.pEnabledFeatures = &features;
        vkCheck(vkCreateDevice(physicalDevice_, &ci, nullptr, &device_), "vkCreateDevice");

        vkGetDeviceQueue(device_, graphicsFamily_, 0, &graphicsQueue_);
        vkGetDeviceQueue(device_, presentFamily_, 0, &presentQueue_);
    }

    void createCommandPool() {
        VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        ci.queueFamilyIndex = graphicsFamily_;
        vkCheck(vkCreateCommandPool(device_, &ci, nullptr, &commandPool_), "vkCreateCommandPool");
    }

    VkInstance       instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR     surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice         device_ = VK_NULL_HANDLE;
    uint32_t         graphicsFamily_ = 0, presentFamily_ = 0;
    VkQueue          graphicsQueue_ = VK_NULL_HANDLE, presentQueue_ = VK_NULL_HANDLE;
    VkCommandPool    commandPool_ = VK_NULL_HANDLE;
};

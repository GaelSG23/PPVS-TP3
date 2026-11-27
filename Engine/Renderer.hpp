#pragma once

#include "Camera.hpp"
#include "MeshBuffer.hpp"
#include "Pipeline.hpp"
#include "Swapchain.hpp"
#include "VulkanContext.hpp"

#include <array>

class Renderer {
public:
    static constexpr int kFramesInFlight = 2;

    Renderer(const VulkanContext& ctx, Swapchain& swapchain) : ctx_(ctx), swapchain_(swapchain) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = ctx_.commandPool();
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = kFramesInFlight;
        vkCheck(vkAllocateCommandBuffers(ctx_.device(), &ai, commandBuffers_.data()), "vkAllocateCommandBuffers");

        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;  // the first frame shouldn't wait
        for (int i = 0; i < kFramesInFlight; i++) {
            vkCheck(vkCreateSemaphore(ctx_.device(), &si, nullptr, &imageAvailable_[i]), "vkCreateSemaphore");
            vkCheck(vkCreateFence(ctx_.device(), &fi, nullptr, &inFlight_[i]), "vkCreateFence");
        }
    }

    ~Renderer() {
        ctx_.waitIdle();
        for (int i = 0; i < kFramesInFlight; i++) {
            vkDestroySemaphore(ctx_.device(), imageAvailable_[i], nullptr);
            vkDestroyFence(ctx_.device(), inFlight_[i], nullptr);
        }
        vkFreeCommandBuffers(ctx_.device(), ctx_.commandPool(), kFramesInFlight, commandBuffers_.data());
    }

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void drawFrame(Window& window, const Pipeline& pipeline, const MeshBuffer& mesh, const Camera& camera) {
        VkDevice d = ctx_.device();
        vkWaitForFences(d, 1, &inFlight_[frame_], VK_TRUE, UINT64_MAX);

        uint32_t imageIndex;
        VkResult r = vkAcquireNextImageKHR(d, swapchain_.handle(), UINT64_MAX, imageAvailable_[frame_],
                                           VK_NULL_HANDLE, &imageIndex);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { swapchain_.recreate(window); return; }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) vkCheck(r, "vkAcquireNextImageKHR");

        vkResetFences(d, 1, &inFlight_[frame_]);

        VkCommandBuffer cmd = commandBuffers_[frame_];
        vkResetCommandBuffer(cmd, 0);
        record(cmd, imageIndex, pipeline, mesh, camera);

        VkSemaphore renderFinished = swapchain_.renderFinished(imageIndex);
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &imageAvailable_[frame_];
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &renderFinished;
        vkCheck(vkQueueSubmit(ctx_.graphicsQueue(), 1, &submit, inFlight_[frame_]), "vkQueueSubmit");

        VkSwapchainKHR sc = swapchain_.handle();
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &renderFinished;
        present.swapchainCount = 1;
        present.pSwapchains = &sc;
        present.pImageIndices = &imageIndex;
        r = vkQueuePresentKHR(ctx_.presentQueue(), &present);

        bool resized = window.consumeResized();
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR || resized)
            swapchain_.recreate(window);
        else if (r != VK_SUCCESS)
            vkCheck(r, "vkQueuePresentKHR");

        frame_ = (frame_ + 1) % kFramesInFlight;
    }

private:
    void record(VkCommandBuffer cmd, uint32_t imageIndex, const Pipeline& pipeline,
                const MeshBuffer& mesh, const Camera& camera) {
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkCheck(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");

        VkExtent2D extent = swapchain_.extent();
        std::array<VkClearValue, 2> clears{};
        clears[0].color = {{0.10f, 0.11f, 0.13f, 1.0f}};  // background
        clears[1].depthStencil = {1.0f, 0};

        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = swapchain_.renderPass();
        rp.framebuffer = swapchain_.framebuffer(imageIndex);
        rp.renderArea = {{0, 0}, extent};
        rp.clearValueCount = static_cast<uint32_t>(clears.size());
        rp.pClearValues = clears.data();
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);

        if (!mesh.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.handle());

            VkViewport vp{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
            VkRect2D scissor{{0, 0}, extent};
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            CameraMatrices m = camera.matrices(swapchain_.aspect());
            vkCmdPushConstants(cmd, pipeline.layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(m), &m);

            mesh.draw(cmd);
        }

        vkCmdEndRenderPass(cmd);
        vkCheck(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    }

    const VulkanContext& ctx_;
    Swapchain& swapchain_;
    std::array<VkCommandBuffer, kFramesInFlight> commandBuffers_{};
    std::array<VkSemaphore, kFramesInFlight> imageAvailable_{};
    std::array<VkFence, kFramesInFlight> inFlight_{};
    uint32_t frame_ = 0;
};

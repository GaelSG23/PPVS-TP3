#pragma once

#include "Glm.hpp"
#include "VulkanContext.hpp"
#include "../ObjProjector/ObjLoader.hpp"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <cstring>
#include <vector>

// One vertex as the GPU sees it
struct GpuVertex {
    glm::vec3 pos;
    glm::vec3 normal;

    static VkVertexInputBindingDescription binding() {
        return {0, sizeof(GpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    }
    static std::array<VkVertexInputAttributeDescription, 2> attributes() {
        return {{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(GpuVertex, pos)},     // location 0
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(GpuVertex, normal)},  // location 1
        }};
    }
};

// The mesh in GPU memory (vertex buffer).
class MeshBuffer {
public:
    explicit MeshBuffer(const VulkanContext& ctx) : ctx_(ctx) {}
    ~MeshBuffer() { release(); }

    MeshBuffer(const MeshBuffer&) = delete;
    MeshBuffer& operator=(const MeshBuffer&) = delete;

    void upload(const Mesh& mesh) {
        std::vector<GpuVertex> vertices = buildVertices(mesh);
        if (vertices.empty()) return;

        ctx_.waitIdle();
        release();

        VkDevice d = ctx_.device();
        VkDeviceSize size = sizeof(GpuVertex) * vertices.size();

        // Staging buffer (CPU-visible) -> vertex buffer (GPU memory, fast)
        VkBuffer staging;
        VkDeviceMemory stagingMem;
        ctx_.createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          staging, stagingMem);
        void* data;
        vkMapMemory(d, stagingMem, 0, size, 0, &data);
        std::memcpy(data, vertices.data(), static_cast<size_t>(size));
        vkUnmapMemory(d, stagingMem);

        ctx_.createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, buffer_, memory_);
        ctx_.copyBuffer(staging, buffer_, size);

        vkDestroyBuffer(d, staging, nullptr);
        vkFreeMemory(d, stagingMem, nullptr);

        vertexCount_ = static_cast<uint32_t>(vertices.size());
    }

    void draw(VkCommandBuffer cmd) const {
        if (vertexCount_ == 0) return;
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &buffer_, &offset);
        vkCmdDraw(cmd, vertexCount_, 1, 0, 0);
    }

    uint32_t triangleCount() const { return vertexCount_ / 3; }
    bool empty() const { return vertexCount_ == 0; }

private:
    // Mesh -> centered vertices, size ~2, one normal per face (flat shading)
    static std::vector<GpuVertex> buildVertices(const Mesh& mesh) {
        glm::vec3 lo(FLT_MAX), hi(-FLT_MAX);
        for (const auto& v : mesh.vertices) {
            lo = glm::min(lo, glm::vec3(v.x, v.y, v.z));
            hi = glm::max(hi, glm::vec3(v.x, v.y, v.z));
        }
        glm::vec3 center = (lo + hi) * 0.5f;
        glm::vec3 size = hi - lo;
        float maxSize = std::max({size.x, size.y, size.z});
        float scale = maxSize > 0.0f ? 2.0f / maxSize : 1.0f;

        std::vector<Vector3> normals = mesh.calculateFaceNormals();
        std::vector<GpuVertex> out;

        for (size_t f = 0; f < mesh.faces.size(); f++) {
            const auto& idx = mesh.faces[f].verticesIdx;
            glm::vec3 n(normals[f].x, normals[f].y, normals[f].z);
            auto toGpu = [&](int i) {
                const Vector3& v = mesh.vertices[i];
                return GpuVertex{(glm::vec3(v.x, v.y, v.z) - center) * scale, n};
            };
            for (size_t i = 1; i + 1 < idx.size(); i++) {  // fan triangulation
                out.push_back(toGpu(idx[0]));
                out.push_back(toGpu(idx[i]));
                out.push_back(toGpu(idx[i + 1]));
            }
        }
        return out;
    }

    void release() {
        if (buffer_) vkDestroyBuffer(ctx_.device(), buffer_, nullptr);
        if (memory_) vkFreeMemory(ctx_.device(), memory_, nullptr);
        buffer_ = VK_NULL_HANDLE;
        memory_ = VK_NULL_HANDLE;
        vertexCount_ = 0;
    }

    const VulkanContext& ctx_;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    uint32_t vertexCount_ = 0;
};

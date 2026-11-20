#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>
#include <vector>

#include "device.hpp"
#include "commandpool.hpp"
#include "buffer.hpp"
#include "vertexbuffer.hpp"

namespace Tomulo {
    // Mesh in GPU vertex and index buffers, loaded from a Wavefront OBJ file or from generated data.
    class Model {
        public:
            // A copy from a staging buffer into a model's buffer that is still to be made (see the constructor below).
            struct PendingUpload {
                Tomulo::Buffer* staging = nullptr;
                VkBuffer target = VK_NULL_HANDLE;
                VkDeviceSize size = 0;
                // Where in target (a pooled model's place in its pool block), and whose copy it is.
                VkDeviceSize targetOffset = 0;
                Tomulo::Model* model = nullptr;
            };
            // Made like the one with pending below, but with no buffer of its own: Assets::adoptModel gives it a place in one of
            // its pool's big buffers (placeInPool) and the copy its target. The terrain's meshes: thousands of them, one
            // bind each, and as many memory allocations, were the most of a frame's draws.
            struct Pooled {};
            Model(Tomulo::Device* device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, PendingUpload& upload, Pooled);
            Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename);
            // These two wait for the GPU to copy the data into the model's buffer (fine while loading).
            Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            // This one does not: the copy goes into pending, to be recorded on the queue before anything draws the model
            // (Assets::recordUploads), and the staging buffer freed once that has run.
            Model(Tomulo::Device* device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, std::vector<PendingUpload>& pending);
            // A column's blades of grass: no mesh, only what is drawn per instance (getBuffer, vertexCount; see Pipeline::getGrass).
            // bounds: a sphere around them, for culling.
            Model(Tomulo::Device* device, const std::vector<GrassBlade>& blades, const glm::vec3& boundsCenter, float boundsRadius, std::vector<PendingUpload>& pending);
            ~Model();
            void bind(VkCommandBuffer commandBuffer);
            void draw(VkCommandBuffer commandBuffer);
            // instanceCount copies of the mesh, starting at firstInstance in the instance buffer on binding 1.
            void draw(VkCommandBuffer commandBuffer, uint32_t instanceCount, uint32_t firstInstance);
            // The same as an indirect draw's command (bound as bind does).
            VkDrawIndexedIndirectCommand indirect(uint32_t instanceCount, uint32_t firstInstance) const {
                return VkDrawIndexedIndirectCommand{indices, instanceCount, firstIndex, vertexOffset, firstInstance};
            }
            uint32_t vertexCount();
            uint32_t indexCount();
            // The buffer the vertices and indices are in (a PendingUpload's target).
            VkBuffer getBuffer();
            // Two models with the same one share their binding (bind once, then draw each).
            VkBuffer bindingBuffer() const;
            // Pooled: its bytes (vertices, then indices), and where it was put (block, offset in bytes: a multiple of
            // sizeof(Vertex)). placed is false until then.
            bool isPooled() const { return pooled; }
            VkDeviceSize pooledBytes() const { return bytes; }
            void placeInPool(VkBuffer poolBuffer, uint32_t block, VkDeviceSize offset);
            bool inPool(uint32_t& block, VkDeviceSize& offset) const;
            // Its place given back (it is drawn no more): not given back twice.
            void leavePool() { placed = false; }
            // A pooled model that fit no block: a buffer of its own after all.
            void makeOwnBuffer(Tomulo::Device* device);
            // Does it have normals (lit by the sun and casting shadows)? The sky, the HUD and names have none.
            bool isLit() const;
            // A sphere around all the vertices (in the model's own space), for culling.
            glm::vec3 boundsCenter() const;
            float boundsRadius() const;
            // The lowest y of its vertices: what it stands on.
            float boundsLowest() const;
        private:
            // Vertices, then indices, in one buffer: one device memory allocation per model (drivers
            // allow only about 4096 in all, and the terrain has thousands of meshes).
            Tomulo::Buffer* buffer = nullptr;
            VkDeviceSize indexOffset = 0;
            uint32_t vertices = 0;
            uint32_t indices = 0;
            bool lit = false;
            glm::vec3 center{0.0f};
            float radius = 0.0f;
            float lowest = 0.0f;
            bool pooled = false;
            bool placed = false;
            VkBuffer shared = VK_NULL_HANDLE;
            uint32_t poolBlock = 0;
            VkDeviceSize poolOffset = 0;
            VkDeviceSize bytes = 0;
            // Where its vertices and indices start in the buffer bound (0 in its own).
            int32_t vertexOffset = 0;
            uint32_t firstIndex = 0;
            // Without pending, waits for the copy (commandpool needed); with it, leaves the copy there.
            void upload(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertexData, const std::vector<uint32_t>& indexData,
                        std::vector<PendingUpload>* pending = nullptr, bool pool = false);
            static void loadObj(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // All of a glTF file's nodes, flattened (by each node's local-to-root transform) into one
            // static mesh, bind pose only (skins are ignored here -- see Tomulo::Rig for an animated,
            // possibly skinned, glTF model made of several per-node GameObjects instead of one Model).
            static void loadGltfFlattened(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    };
}

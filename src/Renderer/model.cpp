#include "model.hpp"

#include <unordered_map>
#include <iostream>

#define TINYOBJLOADER_IMPLEMENTATION
#include "tinyobjloader/tiny_obj_loader.h"
#include "gltfasset.hpp"

namespace Tomulo {
    namespace {
        bool hasSuffix(const std::string& value, const std::string& suffix) {
            return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
        }
    }
    Model::Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename) {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        if (hasSuffix(filename, ".gltf") || hasSuffix(filename, ".glb")) {
            loadGltfFlattened(filename, vertices, indices);
        } else {
            loadObj(filename, vertices, indices);
        }
        upload(device, commandpool, vertices, indices);
    }
    Model::Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        upload(device, commandpool, vertices, indices);
    }
    Model::Model(Tomulo::Device* device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, std::vector<PendingUpload>& pending) {
        upload(device, nullptr, vertices, indices, &pending);
    }
    Model::Model(Tomulo::Device* device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, PendingUpload& upload, Pooled) {
        std::vector<PendingUpload> pending;
        this->upload(device, nullptr, vertices, indices, &pending, true);
        upload = pending.front();
    }
    Model::Model(Tomulo::Device* device, const std::vector<GrassBlade>& blades, const glm::vec3& boundsCenter, float boundsRadius, std::vector<PendingUpload>& pending) {
        if (blades.empty()) {
            throw std::runtime_error("Grass needs at least one blade!");
        }
        vertices = static_cast<uint32_t>(blades.size());
        center = boundsCenter;
        radius = boundsRadius;
        const VkDeviceSize total = sizeof(GrassBlade) * blades.size();
        Tomulo::Buffer* staging = new Tomulo::Buffer(device, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* data;
        vkMapMemory(device->logical(), staging->getMemory(), 0, total, 0, &data);
        memcpy(data, blades.data(), static_cast<size_t>(total));
        vkUnmapMemory(device->logical(), staging->getMemory());
        buffer = new Tomulo::Buffer(device, total, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        pending.push_back({staging, buffer->getBuffer(), total, 0, this});
    }
    void Model::upload(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertexData, const std::vector<uint32_t>& indexData,
                       std::vector<PendingUpload>* pending, bool pool) {
        if (vertexData.empty() || indexData.empty()) {
            throw std::runtime_error("A model needs at least one vertex and one index!");
        }
        vertices = static_cast<uint32_t>(vertexData.size());
        lit = false;
        glm::vec3 low = vertexData[0].pos, high = vertexData[0].pos;
        for (const Vertex& vertex : vertexData) {
            if (vertex.normal != glm::vec3(0.0f)) {
                lit = true;
            }
            low = glm::min(low, vertex.pos);
            high = glm::max(high, vertex.pos);
        }
        center = 0.5f * (low + high);
        radius = glm::length(high - center);
        lowest = low.y;
        indices = static_cast<uint32_t>(indexData.size());
        VkDeviceSize vertexBytes = sizeof(vertexData[0]) * vertexData.size();
        VkDeviceSize indexBytes = sizeof(indexData[0]) * indexData.size();
        indexOffset = vertexBytes;
        VkDeviceSize total = vertexBytes + indexBytes;
        bytes = total;
        pooled = pool;

        Tomulo::Buffer* staging = new Tomulo::Buffer(device, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* data;
        vkMapMemory(device->logical(), staging->getMemory(), 0, total, 0, &data);
        memcpy(data, vertexData.data(), static_cast<size_t>(vertexBytes));
        memcpy(static_cast<char*>(data) + vertexBytes, indexData.data(), static_cast<size_t>(indexBytes));
        vkUnmapMemory(device->logical(), staging->getMemory());

        if (pool) {
            // (Its place, and so the copy's target, is given by Assets::adoptModel.)
            pending->push_back({staging, VK_NULL_HANDLE, total, 0, this});
            return;
        }
        buffer = new Tomulo::Buffer(device, total, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (pending != nullptr) {
            pending->push_back({staging, buffer->getBuffer(), total, 0, this});
            return;
        }
        SingleTimeCommands commands(device, commandpool);
        VkBufferCopy copyRegion{};
        copyRegion.size = total;
        vkCmdCopyBuffer(commands.get(), staging->getBuffer(), buffer->getBuffer(), 1, &copyRegion);
        commands.submit();
        delete staging;
    }
    Model::~Model() {
        delete buffer;
    }
    void Model::bind(VkCommandBuffer commandBuffer) {
        // (A pooled one: the whole block, its own place given in draw.)
        VkBuffer vertexBuffers[] = {bindingBuffer()};
        VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, vertexBuffers, offsets);
        vkCmdBindIndexBuffer(commandBuffer, vertexBuffers[0], placed ? 0 : indexOffset, VK_INDEX_TYPE_UINT32);
    }
    void Model::draw(VkCommandBuffer commandBuffer) {
        draw(commandBuffer, 1, 0);
    }
    void Model::draw(VkCommandBuffer commandBuffer, uint32_t instanceCount, uint32_t firstInstance) {
        vkCmdDrawIndexed(commandBuffer, indices, instanceCount, firstIndex, vertexOffset, firstInstance);
    }
    uint32_t Model::vertexCount() {
        return vertices;
    }
    VkBuffer Model::getBuffer() {
        return bindingBuffer();
    }
    VkBuffer Model::bindingBuffer() const {
        return placed ? shared : (buffer != nullptr ? buffer->getBuffer() : VK_NULL_HANDLE);
    }
    void Model::placeInPool(VkBuffer poolBuffer, uint32_t block, VkDeviceSize offset) {
        placed = true;
        shared = poolBuffer;
        poolBlock = block;
        poolOffset = offset;
        vertexOffset = static_cast<int32_t>(offset / sizeof(Vertex));
        firstIndex = static_cast<uint32_t>((offset + indexOffset) / sizeof(uint32_t));
    }
    bool Model::inPool(uint32_t& block, VkDeviceSize& offset) const {
        block = poolBlock;
        offset = poolOffset;
        return placed;
    }
    void Model::makeOwnBuffer(Tomulo::Device* device) {
        buffer = new Tomulo::Buffer(device, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }
    glm::vec3 Model::boundsCenter() const {
        return center;
    }
    float Model::boundsRadius() const {
        return radius;
    }
    float Model::boundsLowest() const {
        return lowest;
    }
    bool Model::isLit() const {
        return lit;
    }
    uint32_t Model::indexCount() {
        return indices;
    }
    void Model::loadObj(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        tinyobj::attrib_t attrib;
        std::vector<tinyobj::shape_t> shapes;
        std::vector<tinyobj::material_t> materials;
        std::string warn, err;

        // Look for .mtl files next to the .obj file.
        std::string baseDir = "";
        size_t slash = filename.find_last_of("/\\");
        if (slash != std::string::npos) {
            baseDir = filename.substr(0, slash + 1);
        }

        if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err, filename.c_str(), baseDir.c_str())) {
            throw std::runtime_error("Failed to load model " + filename + ": " + warn + err);
        }
        if (!warn.empty()) {
            std::cerr << "Model warning (" << filename << "): " << warn << std::endl;
        }

        // Faces are triangulated by tinyobj. Identical vertices are shared through the index buffer.
        std::unordered_map<Vertex, uint32_t> uniqueVertices{};
        for (const auto& shape : shapes) {
            for (const auto& index : shape.mesh.indices) {
                Vertex vertex{};
                vertex.pos = {
                    attrib.vertices[3 * index.vertex_index + 0],
                    attrib.vertices[3 * index.vertex_index + 1],
                    attrib.vertices[3 * index.vertex_index + 2]
                };
                if (attrib.colors.size() >= 3 * static_cast<size_t>(index.vertex_index) + 3) {
                    vertex.color = {
                        attrib.colors[3 * index.vertex_index + 0],
                        attrib.colors[3 * index.vertex_index + 1],
                        attrib.colors[3 * index.vertex_index + 2]
                    };
                } else {
                    vertex.color = {1.0f, 1.0f, 1.0f};
                }
                if (index.texcoord_index >= 0) {
                    // OBJ texture V points up, Vulkan image rows go down.
                    vertex.texCoord = {
                        attrib.texcoords[2 * index.texcoord_index + 0],
                        1.0f - attrib.texcoords[2 * index.texcoord_index + 1]
                    };
                }
                if (index.normal_index >= 0) {
                    vertex.normal = {
                        attrib.normals[3 * index.normal_index + 0],
                        attrib.normals[3 * index.normal_index + 1],
                        attrib.normals[3 * index.normal_index + 2]
                    };
                }
                if (uniqueVertices.count(vertex) == 0) {
                    uniqueVertices[vertex] = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(vertex);
                }
                indices.push_back(uniqueVertices[vertex]);
            }
        }
        if (vertices.empty() || indices.empty()) {
            throw std::runtime_error("Model " + filename + " has no triangles!");
        }
    }
    void Model::loadGltfFlattened(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
        Tomulo::GltfAsset asset(filename);
        // Bind pose, no animation: every node's local transform composed down from its roots once.
        std::vector<GltfLocalTransform> bindPose(asset.nodes().size());
        for (size_t i = 0; i < asset.nodes().size(); i++) {
            bindPose[i].translation = asset.nodes()[i].translation;
            bindPose[i].rotation = asset.nodes()[i].rotation;
            bindPose[i].scale = asset.nodes()[i].scale;
        }
        std::vector<glm::mat4> world = asset.worldTransforms(bindPose);
        for (size_t i = 0; i < asset.nodes().size(); i++) {
            int meshIndex = asset.nodes()[i].mesh;
            if (meshIndex < 0) continue;
            const GltfMesh& mesh = asset.meshes()[static_cast<size_t>(meshIndex)];
            glm::mat4 transform = world[i];
            glm::mat3 normalMatrix = glm::mat3(glm::transpose(glm::inverse(transform)));
            uint32_t base = static_cast<uint32_t>(vertices.size());
            for (const GltfVertex& gltfVertex : mesh.vertices) {
                Vertex vertex{};
                vertex.pos = glm::vec3(transform * glm::vec4(gltfVertex.pos, 1.0f));
                vertex.normal = glm::length(gltfVertex.normal) > 0.0f ? glm::normalize(normalMatrix * gltfVertex.normal) : glm::vec3(0.0f);
                vertex.texCoord = gltfVertex.texCoord;
                vertex.color = glm::vec3(1.0f);
                vertices.push_back(vertex);
            }
            for (uint32_t index : mesh.indices) {
                indices.push_back(base + index);
            }
        }
        if (vertices.empty() || indices.empty()) {
            throw std::runtime_error("Model " + filename + " has no triangles!");
        }
    }
}

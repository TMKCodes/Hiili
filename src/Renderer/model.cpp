#include "model.hpp"

#include <unordered_map>
#include <iostream>

#define TINYOBJLOADER_IMPLEMENTATION
#include "tinyobjloader/tiny_obj_loader.h"

namespace Tomulo {
    Model::Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename) {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        loadObj(filename, vertices, indices);
        vertexBuffer = new Tomulo::VertexBuffer(device, commandpool, vertices);
        indexBuffer = new Tomulo::IndexBuffer(device, commandpool, indices);
    }
    Model::Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        vertexBuffer = new Tomulo::VertexBuffer(device, commandpool, vertices);
        indexBuffer = new Tomulo::IndexBuffer(device, commandpool, indices);
    }
    Model::~Model() {
        delete indexBuffer;
        delete vertexBuffer;
    }
    void Model::bind(VkCommandBuffer commandBuffer) {
        VkBuffer vertexBuffers[] = {vertexBuffer->get()};
        VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, vertexBuffers, offsets);
        vkCmdBindIndexBuffer(commandBuffer, indexBuffer->get(), 0, VK_INDEX_TYPE_UINT32);
    }
    void Model::draw(VkCommandBuffer commandBuffer) {
        vkCmdDrawIndexed(commandBuffer, indexBuffer->count(), 1, 0, 0, 0);
    }
    uint32_t Model::vertexCount() {
        return vertexBuffer->count();
    }
    uint32_t Model::indexCount() {
        return indexBuffer->count();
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
}

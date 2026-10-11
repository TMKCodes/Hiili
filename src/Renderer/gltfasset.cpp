#include "gltfasset.hpp"

#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE
#include "tinygltf/tiny_gltf.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cstring>
#include <functional>
#include <stdexcept>

namespace Tomulo {
    namespace {
        // Reads an accessor as plain floats, one entry per component (a VEC3 accessor yields 3 floats
        // per element). Handles the normalized integer encodings some exporters use for compactness;
        // tools/generate_demo_rig.py always emits plain FLOAT.
        std::vector<float> readFloats(const tinygltf::Model& model, int accessorIndex) {
            if (accessorIndex < 0) return {};
            const tinygltf::Accessor& accessor = model.accessors[static_cast<size_t>(accessorIndex)];
            const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(accessor.bufferView)];
            const tinygltf::Buffer& buffer = model.buffers[static_cast<size_t>(view.buffer)];
            const int numComponents = tinygltf::GetNumComponentsInType(static_cast<uint32_t>(accessor.type));
            const int componentSize = tinygltf::GetComponentSizeInBytes(static_cast<uint32_t>(accessor.componentType));
            const int rawStride = accessor.ByteStride(view);
            const size_t stride = rawStride > 0 ? static_cast<size_t>(rawStride)
                                                 : static_cast<size_t>(numComponents) * static_cast<size_t>(componentSize);
            const unsigned char* base = buffer.data.data() + view.byteOffset + accessor.byteOffset;
            std::vector<float> out(static_cast<size_t>(accessor.count) * static_cast<size_t>(numComponents));
            for (size_t i = 0; i < accessor.count; i++) {
                const unsigned char* element = base + i * stride;
                for (int c = 0; c < numComponents; c++) {
                    const unsigned char* comp = element + static_cast<size_t>(c) * static_cast<size_t>(componentSize);
                    float value = 0.0f;
                    switch (accessor.componentType) {
                        case TINYGLTF_COMPONENT_TYPE_FLOAT:
                            std::memcpy(&value, comp, sizeof(float));
                            break;
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                            value = accessor.normalized ? static_cast<float>(*comp) / 255.0f : static_cast<float>(*comp);
                            break;
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
                            uint16_t raw;
                            std::memcpy(&raw, comp, sizeof(uint16_t));
                            value = accessor.normalized ? static_cast<float>(raw) / 65535.0f : static_cast<float>(raw);
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_BYTE: {
                            int8_t raw = static_cast<int8_t>(*comp);
                            value = accessor.normalized ? std::max(static_cast<float>(raw) / 127.0f, -1.0f) : static_cast<float>(raw);
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_SHORT: {
                            int16_t raw;
                            std::memcpy(&raw, comp, sizeof(int16_t));
                            value = accessor.normalized ? std::max(static_cast<float>(raw) / 32767.0f, -1.0f) : static_cast<float>(raw);
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
                            uint32_t raw;
                            std::memcpy(&raw, comp, sizeof(uint32_t));
                            value = static_cast<float>(raw);
                            break;
                        }
                        default:
                            throw std::runtime_error("Unsupported glTF accessor component type");
                    }
                    out[i * static_cast<size_t>(numComponents) + static_cast<size_t>(c)] = value;
                }
            }
            return out;
        }

        // Reads an accessor's raw (unnormalized) integers: vertex indices and JOINTS_0.
        std::vector<uint32_t> readIndices(const tinygltf::Model& model, int accessorIndex) {
            if (accessorIndex < 0) return {};
            const tinygltf::Accessor& accessor = model.accessors[static_cast<size_t>(accessorIndex)];
            const tinygltf::BufferView& view = model.bufferViews[static_cast<size_t>(accessor.bufferView)];
            const tinygltf::Buffer& buffer = model.buffers[static_cast<size_t>(view.buffer)];
            const int componentSize = tinygltf::GetComponentSizeInBytes(static_cast<uint32_t>(accessor.componentType));
            const int numComponents = tinygltf::GetNumComponentsInType(static_cast<uint32_t>(accessor.type));
            const int rawStride = accessor.ByteStride(view);
            const size_t stride = rawStride > 0 ? static_cast<size_t>(rawStride)
                                                 : static_cast<size_t>(numComponents) * static_cast<size_t>(componentSize);
            const unsigned char* base = buffer.data.data() + view.byteOffset + accessor.byteOffset;
            std::vector<uint32_t> out(static_cast<size_t>(accessor.count) * static_cast<size_t>(numComponents));
            for (size_t i = 0; i < accessor.count; i++) {
                const unsigned char* element = base + i * stride;
                for (int c = 0; c < numComponents; c++) {
                    const unsigned char* comp = element + static_cast<size_t>(c) * static_cast<size_t>(componentSize);
                    size_t slot = i * static_cast<size_t>(numComponents) + static_cast<size_t>(c);
                    switch (accessor.componentType) {
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                            out[slot] = *comp;
                            break;
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
                            uint16_t raw;
                            std::memcpy(&raw, comp, sizeof(uint16_t));
                            out[slot] = raw;
                            break;
                        }
                        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                            std::memcpy(&out[slot], comp, sizeof(uint32_t));
                            break;
                        default:
                            throw std::runtime_error("Unsupported glTF integer component type");
                    }
                }
            }
            return out;
        }

        glm::vec3 vec3At(const std::vector<float>& flat, size_t i) { return glm::vec3(flat[i * 3], flat[i * 3 + 1], flat[i * 3 + 2]); }
        glm::vec4 vec4At(const std::vector<float>& flat, size_t i) { return glm::vec4(flat[i * 4], flat[i * 4 + 1], flat[i * 4 + 2], flat[i * 4 + 3]); }
        glm::vec2 vec2At(const std::vector<float>& flat, size_t i) { return glm::vec2(flat[i * 2], flat[i * 2 + 1]); }
    }

    GltfAsset::GltfAsset(const std::string& path) {
        tinygltf::TinyGLTF loader;
        tinygltf::Model model;
        std::string warn, err;
        const bool binary = path.size() >= 4 && path.compare(path.size() - 4, 4, ".glb") == 0;
        const bool ok = binary ? loader.LoadBinaryFromFile(&model, &err, &warn, path)
                                : loader.LoadASCIIFromFile(&model, &err, &warn, path);
        if (!ok) {
            throw std::runtime_error("Failed to load glTF " + path + ": " + err);
        }

        // Nodes: bind-pose local TRS (decomposing a raw matrix if the file gives one instead), mesh/skin
        // references and children. Each node's parent is filled in afterwards from its children.
        nodeList.resize(model.nodes.size());
        for (size_t i = 0; i < model.nodes.size(); i++) {
            const tinygltf::Node& node = model.nodes[i];
            GltfNode& out = nodeList[i];
            out.name = node.name;
            out.mesh = node.mesh;
            out.skin = node.skin;
            out.children = node.children;
            if (node.matrix.size() == 16) {
                glm::mat4 m;
                for (int c = 0; c < 4; c++) {
                    for (int r = 0; r < 4; r++) {
                        m[c][r] = static_cast<float>(node.matrix[static_cast<size_t>(c) * 4 + static_cast<size_t>(r)]);
                    }
                }
                glm::vec3 skew;
                glm::vec4 perspective;
                glm::decompose(m, out.scale, out.rotation, out.translation, skew, perspective);
            } else {
                if (node.translation.size() == 3) {
                    out.translation = glm::vec3(node.translation[0], node.translation[1], node.translation[2]);
                }
                if (node.rotation.size() == 4) {
                    out.rotation = glm::quat(static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]),
                                              static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2]));
                }
                if (node.scale.size() == 3) {
                    out.scale = glm::vec3(node.scale[0], node.scale[1], node.scale[2]);
                }
            }
        }
        for (size_t i = 0; i < nodeList.size(); i++) {
            for (int child : nodeList[i].children) {
                nodeList[static_cast<size_t>(child)].parent = static_cast<int>(i);
            }
        }

        // Meshes: every primitive of a glTF mesh is flattened into one GltfMesh (our tooling and the
        // supported art workflow emit one primitive per mesh; extra primitives are just concatenated).
        meshList.resize(model.meshes.size());
        for (size_t i = 0; i < model.meshes.size(); i++) {
            GltfMesh& out = meshList[i];
            for (const tinygltf::Primitive& primitive : model.meshes[i].primitives) {
                if (primitive.mode != TINYGLTF_MODE_TRIANGLES && primitive.mode != -1) {
                    throw std::runtime_error("glTF mesh '" + model.meshes[i].name + "' is not triangles");
                }
                auto posIt = primitive.attributes.find("POSITION");
                if (posIt == primitive.attributes.end()) continue;
                std::vector<float> positions = readFloats(model, posIt->second);
                size_t count = positions.size() / 3;
                std::vector<float> normals, texcoords, weights;
                std::vector<uint32_t> joints;
                auto normIt = primitive.attributes.find("NORMAL");
                if (normIt != primitive.attributes.end()) normals = readFloats(model, normIt->second);
                auto uvIt = primitive.attributes.find("TEXCOORD_0");
                if (uvIt != primitive.attributes.end()) texcoords = readFloats(model, uvIt->second);
                auto jointsIt = primitive.attributes.find("JOINTS_0");
                auto weightsIt = primitive.attributes.find("WEIGHTS_0");
                const bool skinned = jointsIt != primitive.attributes.end() && weightsIt != primitive.attributes.end();
                if (skinned) {
                    joints = readIndices(model, jointsIt->second);
                    weights = readFloats(model, weightsIt->second);
                    out.skinned = true;
                }
                uint32_t base = static_cast<uint32_t>(out.vertices.size());
                for (size_t v = 0; v < count; v++) {
                    GltfVertex vertex;
                    vertex.pos = vec3At(positions, v);
                    if (!normals.empty()) vertex.normal = vec3At(normals, v);
                    if (!texcoords.empty()) vertex.texCoord = vec2At(texcoords, v);
                    if (skinned) {
                        vertex.joints = glm::ivec4(static_cast<int>(joints[v * 4]), static_cast<int>(joints[v * 4 + 1]),
                                                    static_cast<int>(joints[v * 4 + 2]), static_cast<int>(joints[v * 4 + 3]));
                        vertex.weights = vec4At(weights, v);
                    }
                    out.vertices.push_back(vertex);
                }
                std::vector<uint32_t> primitiveIndices;
                if (primitive.indices >= 0) {
                    primitiveIndices = readIndices(model, primitive.indices);
                } else {
                    // No index buffer: vertices are drawn in order.
                    primitiveIndices.resize(count);
                    for (size_t k = 0; k < count; k++) primitiveIndices[k] = static_cast<uint32_t>(k);
                }
                for (uint32_t index : primitiveIndices) {
                    out.indices.push_back(base + index);
                }
            }
        }

        // Skins: joint node indices and their inverse bind matrices, in matching order.
        skinList.resize(model.skins.size());
        for (size_t i = 0; i < model.skins.size(); i++) {
            const tinygltf::Skin& skin = model.skins[i];
            skinList[i].joints = skin.joints;
            std::vector<float> flat = readFloats(model, skin.inverseBindMatrices);
            size_t count = flat.size() / 16;
            skinList[i].inverseBindMatrices.resize(count);
            for (size_t m = 0; m < count; m++) {
                skinList[i].inverseBindMatrices[m] = glm::make_mat4(flat.data() + m * 16);
            }
        }

        // Animations: one named clip per glTF animation, channels in node-local TRS.
        animationList.resize(model.animations.size());
        for (size_t i = 0; i < model.animations.size(); i++) {
            const tinygltf::Animation& animation = model.animations[i];
            GltfAnimation& out = animationList[i];
            out.name = animation.name;
            for (const tinygltf::AnimationChannel& channel : animation.channels) {
                if (channel.target_node < 0 || channel.sampler < 0) continue;
                const tinygltf::AnimationSampler& sampler = animation.samplers[static_cast<size_t>(channel.sampler)];
                GltfChannel outChannel;
                outChannel.node = channel.target_node;
                if (channel.target_path == "translation") outChannel.path = GltfPath::Translation;
                else if (channel.target_path == "rotation") outChannel.path = GltfPath::Rotation;
                else if (channel.target_path == "scale") outChannel.path = GltfPath::Scale;
                else continue; // "weights" (morph targets): not supported.
                outChannel.interpolation = sampler.interpolation == "STEP" ? GltfInterpolation::Step : GltfInterpolation::Linear;
                outChannel.times = readFloats(model, sampler.input);
                std::vector<float> values = readFloats(model, sampler.output);
                const size_t stride = outChannel.path == GltfPath::Rotation ? 4 : 3;
                // CUBICSPLINE packs (in-tangent, value, out-tangent) per keyframe: keep only the value,
                // sampled as LINEAR (tangents aren't supported).
                const bool cubic = sampler.interpolation == "CUBICSPLINE";
                const size_t valueStride = cubic ? stride * 3 : stride;
                size_t keyframes = outChannel.times.size();
                outChannel.values.resize(keyframes);
                for (size_t k = 0; k < keyframes; k++) {
                    const float* v = values.data() + k * valueStride + (cubic ? stride : 0);
                    outChannel.values[k] = stride == 4 ? glm::vec4(v[0], v[1], v[2], v[3]) : glm::vec4(v[0], v[1], v[2], 0.0f);
                    out.duration = std::max(out.duration, outChannel.times[k]);
                }
                out.channels.push_back(std::move(outChannel));
            }
        }
    }

    int GltfAsset::findAnimation(const std::string& name) const {
        for (size_t i = 0; i < animationList.size(); i++) {
            if (animationList[i].name == name) return static_cast<int>(i);
        }
        return -1;
    }

    const GltfAnimation* GltfAsset::animation(int index) const {
        if (index < 0 || static_cast<size_t>(index) >= animationList.size()) return nullptr;
        return &animationList[static_cast<size_t>(index)];
    }

    namespace {
        // The keyframe pair surrounding time, interpolated (slerp for a rotation, lerp otherwise).
        // Clamps to the first/last keyframe outside the track's own range.
        glm::vec4 sampleChannel(const GltfChannel& channel, float time) {
            if (channel.times.empty()) return glm::vec4(0.0f);
            if (time <= channel.times.front()) return channel.values.front();
            if (time >= channel.times.back()) return channel.values.back();
            size_t next = 0;
            while (next < channel.times.size() && channel.times[next] < time) next++;
            size_t prev = next - 1;
            if (channel.interpolation == GltfInterpolation::Step) return channel.values[prev];
            float span = channel.times[next] - channel.times[prev];
            float alpha = span > 0.0f ? (time - channel.times[prev]) / span : 0.0f;
            if (channel.path == GltfPath::Rotation) {
                glm::quat from(channel.values[prev].w, channel.values[prev].x, channel.values[prev].y, channel.values[prev].z);
                glm::quat to(channel.values[next].w, channel.values[next].x, channel.values[next].y, channel.values[next].z);
                glm::quat result = glm::slerp(from, to, alpha);
                return glm::vec4(result.x, result.y, result.z, result.w);
            }
            return glm::mix(channel.values[prev], channel.values[next], alpha);
        }
    }

    std::vector<GltfLocalTransform> GltfAsset::sampleLocalTransforms(int animationIndex, float time) const {
        std::vector<GltfLocalTransform> out(nodeList.size());
        for (size_t i = 0; i < nodeList.size(); i++) {
            out[i].translation = nodeList[i].translation;
            out[i].rotation = nodeList[i].rotation;
            out[i].scale = nodeList[i].scale;
        }
        const GltfAnimation* clip = animation(animationIndex);
        if (clip == nullptr) return out;
        for (const GltfChannel& channel : clip->channels) {
            GltfLocalTransform& target = out[static_cast<size_t>(channel.node)];
            glm::vec4 value = sampleChannel(channel, time);
            if (channel.path == GltfPath::Translation) target.translation = glm::vec3(value);
            else if (channel.path == GltfPath::Scale) target.scale = glm::vec3(value);
            else target.rotation = glm::quat(value.w, value.x, value.y, value.z);
        }
        return out;
    }

    std::vector<glm::mat4> GltfAsset::worldTransforms(const std::vector<GltfLocalTransform>& local) const {
        std::vector<glm::mat4> world(nodeList.size(), glm::mat4(1.0f));
        std::function<void(int, const glm::mat4&)> visit = [&](int index, const glm::mat4& parentWorld) {
            const GltfLocalTransform& t = local[static_cast<size_t>(index)];
            glm::mat4 localMatrix = glm::translate(glm::mat4(1.0f), t.translation) * glm::mat4_cast(t.rotation);
            localMatrix = glm::scale(localMatrix, t.scale);
            world[static_cast<size_t>(index)] = parentWorld * localMatrix;
            for (int child : nodeList[static_cast<size_t>(index)].children) {
                visit(child, world[static_cast<size_t>(index)]);
            }
        };
        for (size_t i = 0; i < nodeList.size(); i++) {
            if (nodeList[i].parent == -1) visit(static_cast<int>(i), glm::mat4(1.0f));
        }
        return world;
    }

    void GltfAsset::skin(int meshIndex, int skinIndex, const std::vector<glm::mat4>& jointWorldMatrices,
                          std::vector<glm::vec3>& outPositions, std::vector<glm::vec3>& outNormals) const {
        const GltfMesh& mesh = meshList[static_cast<size_t>(meshIndex)];
        const GltfSkin& gltfSkin = skinList[static_cast<size_t>(skinIndex)];
        std::vector<glm::mat4> skinMatrices(gltfSkin.joints.size());
        for (size_t j = 0; j < gltfSkin.joints.size(); j++) {
            skinMatrices[j] = jointWorldMatrices[static_cast<size_t>(gltfSkin.joints[j])] * gltfSkin.inverseBindMatrices[j];
        }
        outPositions.resize(mesh.vertices.size());
        outNormals.resize(mesh.vertices.size());
        for (size_t v = 0; v < mesh.vertices.size(); v++) {
            const GltfVertex& vertex = mesh.vertices[v];
            glm::mat4 blended(0.0f);
            for (int k = 0; k < 4; k++) {
                float w = vertex.weights[k];
                if (w <= 0.0f) continue;
                blended += w * skinMatrices[static_cast<size_t>(vertex.joints[k])];
            }
            outPositions[v] = glm::vec3(blended * glm::vec4(vertex.pos, 1.0f));
            // Ignores non-uniform joint scale (adequate for this engine's rigid bone transforms).
            outNormals[v] = glm::length(vertex.normal) > 0.0f ? glm::normalize(glm::mat3(blended) * vertex.normal) : glm::vec3(0.0f);
        }
    }
}

#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace Tomulo {
    // A mesh vertex as parsed from glTF. Deliberately independent of Tomulo::Vertex
    // (Renderer/vertexbuffer.hpp), which pulls in Vulkan and GLFW headers: this file and its callers
    // (tools/gltf_selftest.cpp) build and run with no GPU, the same way tools/kas_selftest.cpp tests
    // wallet code headlessly.
    struct GltfVertex {
        glm::vec3 pos{0.0f};
        glm::vec3 normal{0.0f};
        glm::vec2 texCoord{0.0f};
        // Up to 4 joints influencing this vertex in its bind pose, and their weights (they sum to ~1).
        // An unskinned mesh leaves these at the default (joint 0, weight 0), i.e. no influence.
        glm::ivec4 joints{0};
        glm::vec4 weights{0.0f};
    };

    struct GltfMesh {
        std::vector<GltfVertex> vertices;
        std::vector<uint32_t> indices;
        bool skinned = false;
    };

    struct GltfSkin {
        // Node index of each joint, in the order WEIGHTS_0/JOINTS_0 refer to them.
        std::vector<int> joints;
        std::vector<glm::mat4> inverseBindMatrices;
    };

    struct GltfNode {
        std::string name;
        glm::vec3 translation{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 scale{1.0f};
        int parent = -1;
        std::vector<int> children;
        // -1 if this node carries no mesh/skin.
        int mesh = -1;
        int skin = -1;
    };

    enum class GltfPath { Translation, Rotation, Scale };
    enum class GltfInterpolation { Linear, Step };

    struct GltfChannel {
        int node = -1;
        GltfPath path = GltfPath::Translation;
        GltfInterpolation interpolation = GltfInterpolation::Linear;
        std::vector<float> times;
        // A translation/scale keyframe uses xyz; a rotation keyframe is a quaternion in xyzw.
        // CUBICSPLINE tangents are not supported: only the value itself is kept, sampled as LINEAR.
        std::vector<glm::vec4> values;
    };

    struct GltfAnimation {
        std::string name;
        std::vector<GltfChannel> channels;
        float duration = 0.0f;
    };

    // A node's local transform, sampled from an animation clip (or its bind pose where a clip has no
    // channel for that node/that property).
    struct GltfLocalTransform {
        glm::vec3 translation{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 scale{1.0f};
    };

    // A parsed glTF (.gltf/.glb) file: its geometry, node hierarchy, skins and animation clips. Pure data
    // and math, so it loads and can be exercised without Vulkan or a GPU. Shared/cached by Tomulo::Assets
    // like a Model or Material: parse it once, animate as many instances from it as needed.
    class GltfAsset {
        public:
            // Throws std::runtime_error if the file cannot be found or parsed.
            explicit GltfAsset(const std::string& path);

            const std::vector<GltfNode>& nodes() const { return nodeList; }
            const std::vector<GltfMesh>& meshes() const { return meshList; }
            const std::vector<GltfSkin>& skins() const { return skinList; }

            // -1 if no clip has this name.
            int findAnimation(const std::string& name) const;
            // nullptr if index is out of range.
            const GltfAnimation* animation(int index) const;

            // This instant's local transform for every node: the given clip sampled at time (if
            // animationIndex is valid and the node has a channel for a given property), else the node's
            // bind pose. time is not wrapped here -- callers loop/clamp it against animation()->duration.
            std::vector<GltfLocalTransform> sampleLocalTransforms(int animationIndex, float time) const;
            // local -> world matrix for every node, walking the hierarchy from its roots.
            std::vector<glm::mat4> worldTransforms(const std::vector<GltfLocalTransform>& local) const;
            // Skins a mesh's bind-pose vertices with the skeleton's current world matrices (as returned by
            // worldTransforms -- NOT yet combined with the inverse bind matrices, this does that itself).
            // Per the glTF spec, a skinned mesh's own node transform does not apply: the result is in the
            // same space worldTransforms was computed in (the asset's root space).
            void skin(int meshIndex, int skinIndex, const std::vector<glm::mat4>& jointWorldMatrices,
                      std::vector<glm::vec3>& outPositions, std::vector<glm::vec3>& outNormals) const;

        private:
            std::vector<GltfNode> nodeList;
            std::vector<GltfMesh> meshList;
            std::vector<GltfSkin> skinList;
            std::vector<GltfAnimation> animationList;
    };
}

#include "rig.hpp"

#include <algorithm>
#include <cmath>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"

#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/matrix_decompose.hpp>

namespace Tomulo {
    namespace {
        // The inverse of Transform::orientation() (yaw(Y) then pitch(X) then roll(Z)): exact for the
        // single/simple-axis rotations this engine's rigs animate (a leg, a head, a wing), the one known
        // limitation documented in docs/adding-3d-models-and-animations.md.
        void decomposeToTransform(const glm::mat4& matrix, Tomulo::Transform& out) {
            glm::vec3 scale, translation, skew;
            glm::vec4 perspective;
            glm::quat rotation;
            glm::decompose(matrix, scale, rotation, translation, skew, perspective);
            float yaw, pitch, roll;
            glm::extractEulerAngleYXZ(glm::mat4_cast(rotation), yaw, pitch, roll);
            out.position = glm::dvec3(translation);
            out.rotation = glm::degrees(glm::vec3(pitch, yaw, roll));
            out.scale = scale;
        }
    }

    Rig::Rig(Tomulo::Assets* assetsIn, Tomulo::Scene* sceneIn, const std::string& path, const std::string& namePrefix)
        : assets(assetsIn), scene(sceneIn), asset(path) {
        for (size_t i = 0; i < asset.nodes().size(); i++) {
            const GltfNode& node = asset.nodes()[i];
            if (node.mesh < 0) continue;
            Part part;
            part.node = static_cast<int>(i);
            const std::string label = node.name.empty() ? std::to_string(i) : node.name;
            Tomulo::GameObject& object = scene->addObject(namePrefix + "#" + label, nullptr, nullptr);
            if (node.skin < 0) {
                // Unskinned: the mesh's own bind-pose vertices, cached by node index so sibling Rig
                // instances of the same file share the Model. The part's GameObject::transform (set every
                // update()) carries the node's placement; the vertices themselves stay in local space.
                const GltfMesh& mesh = asset.meshes()[static_cast<size_t>(node.mesh)];
                std::vector<Vertex> vertices(mesh.vertices.size());
                for (size_t v = 0; v < mesh.vertices.size(); v++) {
                    vertices[v].pos = mesh.vertices[v].pos;
                    vertices[v].normal = mesh.vertices[v].normal;
                    vertices[v].texCoord = mesh.vertices[v].texCoord;
                    vertices[v].color = glm::vec3(1.0f);
                }
                object.model = assets->createModel(path + "#" + std::to_string(i), vertices, mesh.indices);
            }
            // A skinned part's model is created by the first update() (it needs a sampled pose to skin).
            part.objectId = object.id;
            ids.push_back(object.id);
            parts.push_back(part);
        }
    }

    Rig::~Rig() {
        for (Part& part : parts) {
            if (part.dynamicModel != nullptr) {
                assets->retireModel(part.dynamicModel);
            }
            scene->removeObject(part.objectId);
        }
    }

    void Rig::play(const std::string& clipName, bool loop) {
        animationIndex = asset.findAnimation(clipName);
        looping = loop;
        time = 0.0f;
    }

    void Rig::update(double deltaSeconds) {
        time += static_cast<float>(deltaSeconds);
        const GltfAnimation* clip = asset.animation(animationIndex);
        if (clip != nullptr && clip->duration > 0.0f) {
            time = looping ? std::fmod(time, clip->duration) : std::min(time, clip->duration);
        }
        std::vector<GltfLocalTransform> local = asset.sampleLocalTransforms(animationIndex, time);
        std::vector<glm::mat4> world = asset.worldTransforms(local);
        // (Turned and scaled as the root; its place is added in double.)
        glm::mat4 rootMatrix = root.local();

        for (Part& part : parts) {
            Tomulo::GameObject* object = scene->findById(part.objectId);
            if (object == nullptr) continue;
            const GltfNode& node = asset.nodes()[static_cast<size_t>(part.node)];
            if (node.skin >= 0) {
                // Per the glTF spec, a skinned mesh's own node transform does not apply: the skin
                // already carries the full effect of the joint hierarchy, in the asset's own root space.
                std::vector<glm::vec3> positions, normals;
                asset.skin(node.mesh, node.skin, world, positions, normals);
                const GltfMesh& mesh = asset.meshes()[static_cast<size_t>(node.mesh)];
                std::vector<Vertex> vertices(positions.size());
                for (size_t v = 0; v < positions.size(); v++) {
                    vertices[v].pos = positions[v];
                    vertices[v].normal = normals[v];
                    vertices[v].texCoord = mesh.vertices[v].texCoord;
                    vertices[v].color = glm::vec3(1.0f);
                }
                Tomulo::Model* fresh = assets->createDynamicModel(vertices, mesh.indices);
                if (part.dynamicModel != nullptr) {
                    assets->retireModel(part.dynamicModel);
                }
                part.dynamicModel = fresh;
                object->model = fresh;
                object->transform = root;
            } else {
                decomposeToTransform(rootMatrix * world[static_cast<size_t>(part.node)], object->transform);
                object->transform.position += root.position;
            }
        }
    }
}

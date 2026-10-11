#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Renderer/gltfasset.hpp"
#include "Scene/transform.hpp"

namespace Tomulo {
    // Render resources and the scene are only referenced here (see gameobject.hpp's own note), so this
    // header does not force Vulkan on anything that includes it.
    class Assets;
    class Scene;
    class Model;

    // Plays a glTF file's animation clips on one instance of its node hierarchy. One GameObject is
    // created per mesh-bearing node:
    //  - An unskinned node moves rigidly: every update() recomputes its world transform from the active
    //    clip (or its bind pose) and assigns it straight to that part's GameObject::transform, exactly
    //    the way Application::updateRigs poses a player's hand-coded body parts.
    //  - A skinned node's mesh is re-skinned on the CPU each update() (up to 4 weighted joints per
    //    vertex, the glTF JOINTS_0/WEIGHTS_0 convention) and pushed through Assets::createDynamicModel /
    //    retireModel -- the same path already used to re-upload terrain chunks that change at runtime.
    // Textures are not read from the glTF file: assign materialName on the returned parts yourself, the
    // same as any other GameObject (see docs/adding-3d-models-and-animations.md).
    class Rig {
        public:
            // path: a .gltf or .glb file. namePrefix: used to name this instance's GameObjects (and, for
            // its unskinned parts, to cache their per-node Model so sibling Rig instances of the same
            // file share it) -- make it unique per instance, e.g. the owning entity's id.
            Rig(Tomulo::Assets* assets, Tomulo::Scene* scene, const std::string& path, const std::string& namePrefix);
            ~Rig();
            Rig(const Rig&) = delete;
            Rig& operator=(const Rig&) = delete;

            // Starts clipName from its beginning. An unknown name stops animation (parts hold their bind
            // pose). loop = false stops on the clip's last frame instead of wrapping.
            void play(const std::string& clipName, bool loop = true);
            // Advances playback and re-poses (and, for skinned parts, re-skins) every part.
            void update(double deltaSeconds);
            // Places the whole rig in the world; takes effect on the next update().
            Tomulo::Transform root;
            // GameObject ids of every mesh-bearing node's part, in the same order as the glTF file's
            // nodes -- for a caller that wants to find a specific named part (e.g. to attach a held item
            // to a hand bone) via Scene::findById.
            const std::vector<uint32_t>& partIds() const { return ids; }

        private:
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::GltfAsset asset;
            int animationIndex = -1;
            bool looping = true;
            float time = 0.0f;
            struct Part {
                int node = -1;
                uint32_t objectId = 0;
                // Only set for a skinned node: the model currently bound, retired and replaced each frame.
                Tomulo::Model* dynamicModel = nullptr;
            };
            std::vector<Part> parts;
            std::vector<uint32_t> ids;
    };
}

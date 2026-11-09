#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Renderer/assets.hpp"
#include "Renderer/renderer.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The sky islands as seen from afar (Terrain::SkyIsland). The voxels of one are drawn by TerrainView like any ground, but
    // only as far as it draws the terrain (a few hundred meters), so each island within FarReach of the camera also has a
    // far mesh made from its shape alone (Terrain::buildSkyIslandMesh): drawn nearer than the sky when it is far off, and
    // left out where its voxels are drawn (GameObject::skyFar, shaders/shader.vert and shader.frag). The griffins' nest on
    // each island near is drawn too. And it picks the islands the shaders shade the land by and haze apart from it
    // (Renderer::setSkyIslands): those nearest the camera or whose shadows fall nearest it.
    class SkyIslandView {
        public:
            // Islands this far from the camera (along x and z) have their far mesh; dropped a little further out.
            static constexpr double FarReach = 5000.0;
            // The nests of the islands this close are drawn.
            static constexpr double NestReach = 700.0;
            SkyIslandView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~SkyIslandView();
            // Every frame: the far meshes (MeshesPerFrame of them made at most, nearest first), the nests, and the islands
            // for the shaders (lightDirection: towards the sun or the moon).
            void update(uint32_t seed, const glm::dvec3& camera, const glm::vec3& lightDirection, float viewChunks, Tomulo::Renderer& renderer);
            // Drops everything (a world with another seed).
            void clear();
            // The islands with a far mesh now (for the HUD's map and tests).
            size_t shownCount() const { return shown.size(); }
        private:
            static constexpr int MeshesPerFrame = 2;
            struct Shown {
                Tomulo::Terrain::SkyIsland island;
                uint32_t object = 0;
                Tomulo::Model* model = nullptr;
                uint32_t nest = 0;
            };
            void drop(Shown& entry);
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* groundMaterial = nullptr;
            Tomulo::Material* nestMaterial = nullptr;
            Tomulo::Model* nestModel = nullptr;
            std::unordered_map<uint64_t, Shown> shown;
            std::vector<Tomulo::Terrain::SkyIsland> near;
            glm::dvec3 scannedAt = glm::dvec3(1.0e18);
            uint32_t scannedSeed = 0;
            std::vector<Tomulo::Renderer::SkyShade> shades;
    };
}

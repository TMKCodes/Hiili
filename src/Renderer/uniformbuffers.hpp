#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstring>

#include "device.hpp"
#include "buffer.hpp"

namespace Tomulo {
    
    class UniformBuffers {
        public:
            UniformBuffers(Tomulo::Device* device);
            ~UniformBuffers();
            // Per-frame camera data. Per-object matrices go in push constants.
            struct UniformBufferObject {
                glm::mat4 view;
                glm::mat4 proj;
                // xyz: direction to the sun (world space); below the horizon (y < 0) it is night.
                glm::vec4 sun;
                // World space to the clip space of the light (the shadow map).
                glm::mat4 lightViewProj;
                // xyz: where the camera is (world space). w: the bottom of the view (Renderer::setViewRange).
                glm::vec4 camera;
                // x: time in seconds (the waves), y: 1 when the camera is under water, z: how hard it rains (0 to 1),
                // w: how far the wind has carried the clouds (meters).
                glm::vec4 water;
                // x: how many point lights (torches) follow, y and z the shadow options, w where the fog ends (meters).
                // The same block as shaders/shader.frag.
                glm::vec4 pointCount = glm::vec4(0.0f);
                // xyz: world position, w: radius in meters. pointColor is rgb.
                static constexpr int MaxPointLights = 16;
                glm::vec4 pointPos[MaxPointLights] = {};
                glm::vec4 pointColor[MaxPointLights] = {};
                // x: how hard the storm is (0 to 1), y: how bright the lightning's flash is now (0 to 1), zw: which way it is (x and z).
                glm::vec4 storm = glm::vec4(0.0f);
                // The rain's shelter map (Renderer::setRainShelter, shader.vert's shelterTop): xz the corner, y a cell's size,
                // w the cells a side (0: none); then the top of what shelters each cell, four to an entry, row by row.
                static constexpr int ShelterCells = 48;
                glm::vec4 rainShelter = glm::vec4(0.0f);
                glm::vec4 rainTops[ShelterCells * ShelterCells / 4] = {};
                // The sky islands near (Renderer::setSkyIslands; shader.frag's skyShade, skyAmbient, onSkyIsland and
                // inTerrainView): skyInfo x how many, y how far the terrain is drawn (chunks), z how far the land far off is (meters,
                // Renderer::setFarGround; 0: none); skyA the middle (x, z), radius and
                // rim (y) of each; skyB the corner of its edge noise's lattice (x, z), its top and the bottom of its underside;
                // skyC that corner's lattice cell (x, z), the noise's bits and its cell (mm). From the pattern origin.
                static constexpr int MaxSkyIslands = 16;
                glm::vec4 skyInfo = glm::vec4(0.0f);
                glm::vec4 skyA[MaxSkyIslands] = {};
                glm::vec4 skyB[MaxSkyIslands] = {};
                glm::uvec4 skyC[MaxSkyIslands] = {};
                // How near the camera each one's reach comes (meters across, four to an entry; the islands are in this order,
                // nearest first): its shadow's, or the ground's under it. A pixel that far from the camera or less looks at it;
                // at the first that is further the shaders stop (Renderer::drawFrame, shader.frag's skyBudget).
                glm::vec4 skyReach[MaxSkyIslands / 4] = {};
                // The columns of chunks around the camera whose ground is not drawn yet (TerrainView::holeMask; shader.frag's
                // terrainHole): the land far off is drawn there, not left out, so a chunk still on its way is no hole to the sky.
                // holeInfo xz the corner of the first column (from the pattern origin), y a column's size (meters), w the
                // columns a side (0: none); holeBits a bit for each column, row by row, 128 to an entry.
                static constexpr int HoleSide = 64;
                glm::vec4 holeInfo = glm::vec4(0.0f);
                glm::uvec4 holeBits[HoleSide * HoleSide / 128] = {};
                // xyz: the fixed squares' kept instances' origin from the camera (CommandBuffers::fixedOrigin; shader.vert).
                glm::vec4 fixedShift = glm::vec4(0.0f);
                // The holds of the ships near (Renderer::setShipHolds; shader.frag's inShipHold), where the water round a hull is
                // not drawn: holdInfo x how many; holdA the middle (x, z) and half the length and the breadth; holdB the way it
                // heads (x, z), its bottom and its top (y). From the pattern origin.
                static constexpr int MaxShipHolds = 8;
                glm::vec4 holdInfo = glm::vec4(0.0f);
                glm::vec4 holdA[MaxShipHolds] = {};
                glm::vec4 holdB[MaxShipHolds] = {};
                // Christmas (Renderer::setSeason): x how much snow lies on what faces up, y how many of the rain's drops are
                // snowflakes (shader.vert, shader.frag, grass.vert).
                glm::vec4 season = glm::vec4(0.0f);
            };
            void UpdateUniformBuffer(const UniformBufferObject& ubo, uint32_t currentFrame);
            VkBuffer get(uint32_t currentFrame);
        private:
            Tomulo::Device* device;
            std::vector<Tomulo::Buffer*> uniformBuffers;
    };
}
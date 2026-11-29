#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <deque>
#include <iostream>
#include <cstring>

#include "debugger.hpp"
#include "window.hpp"
#include "device.hpp"
#include "swapchain.hpp"
#include "renderpass.hpp"
#include "image.hpp"
#include "depthresources.hpp"
#include "descriptors.hpp"
#include "pipeline.hpp"
#include "commandpool.hpp"
#include "assets.hpp"
#include "camera.hpp"
#include "Scene/scene.hpp"
#include "uniformbuffers.hpp"
#include "descriptorpool.hpp"
#include "descriptorsets.hpp"
#include "commandbuffer.hpp"
#include "synobjects.hpp"
#include "shadows.hpp"
#include "cloudfield.hpp"
#include "buffer.hpp"


namespace Tomulo {
    class Renderer {
        public:
            Renderer(int height, int width, std::string name, bool fullscreen);
            ~Renderer();
            void printExtensions();
            bool shouldClose();
            // alpha: interpolation between the previous and current simulation step, see Simulation.
            void drawFrame(Tomulo::Camera& camera, Tomulo::Scene& scene, float alpha);
            // The time of day as a fraction of a day: 0 is midnight, 0.25 sunrise, 0.5 noon, 0.75 sunset.
            // Moves the sun, which lights the world and paints the sky.
            void setTimeOfDay(float dayFraction);
            // How far under a roof the camera is (0 in the open, 1 in a cave): no sky light there, only the sun
            // through holes.
            void setUnderground(float amount);
            // The clock of the waves, and whether the camera is under water (0 or 1).
            void setWater(float seconds, float underwater, float rain = 0.0f);
            // How far the terrain is drawn around the camera (meters: the fog ends there) and the bottom of that view (meters,
            // TerrainView::getViewFloor): the fog fades the ground by its distance from the line between the two.
            void setViewRange(float distance, float floor);
            // How far the wind has carried the clouds (meters along it, the same on every client: see Application).
            void setCloudDrift(float meters);
            // How hard the storm is, how bright the lightning's flash is now and which way it is (0 to 1; x and z).
            void setStorm(float storm, float flash, const glm::vec2& flashFrom);
            // Christmas (Game/christmas.hpp): how much snow lies on what faces up (0 to 1), and how many of the rain's drops fall as
            // snowflakes (0 to 1; 0: the rain is rain).
            void setSeason(float snow, float flakes);
            // The rain's shelter map (shader.vert hides the drops under it): the corner (world x, z), a cell's size (meters), and
            // the top of what shelters each of the cells (UniformBufferObject::ShelterCells a side, row by row; world y).
            // cells 0: none.
            void setRainShelter(const glm::dvec2& corner, float cell, const std::vector<float>& tops);
            // The columns whose ground is not drawn yet (TerrainView::holeMask): the corner of the first (world x, z), a column's
            // size (meters) and the bits (UniformBufferObject::HoleSide a side, row by row). Empty bits: none.
            void setTerrainHoles(const glm::dvec2& corner, float cell, const std::vector<uint32_t>& bits);
            // The sky islands the shaders shade the land by and haze apart from it (UniformBufferObject::MaxSkyIslands at
            // most; Client/skyislandview.hpp picks them), and how far the terrain is drawn (TerrainView's chunks): an
            // island's far mesh is left out where its voxels are drawn. Each: its middle at its rim's height, its radius,
            // its top and the bottom of its underside (world y), and its edge's noise: the corner of its lattice (world x, z,
            // and as lattice cells), its bits and its cell (mm).
            struct SkyShade {
                glm::dvec3 middle = glm::dvec3(0.0);
                float radius = 0.0f;
                double top = 0.0;
                double bottom = 0.0;
                glm::dvec2 corner = glm::dvec2(0.0);
                int32_t cellX = 0;
                int32_t cellZ = 0;
                uint32_t salt = 0;
                uint32_t cellMm = 1;
            };
            void setSkyIslands(const std::vector<SkyShade>& islands, float viewChunks);
            // The holds of the ships near the camera (Building::shipHold; the nearest first, the first
            // UniformBufferObject::MaxShipHolds of them): the water round a hull, higher than a hold's floor, is not drawn in
            // one. Each: its middle, the way it heads along the water (of length 1), half its length and breadth, and its
            // bottom and top (world y).
            struct ShipHoldShape {
                glm::dvec3 middle = glm::dvec3(0.0);
                glm::vec2 ahead = glm::vec2(1.0f, 0.0f);
                glm::vec2 half = glm::vec2(0.0f);
                double bottom = 0.0;
                double top = 0.0;
            };
            void setShipHolds(const std::vector<ShipHoldShape>& holds);
            // How far the land far off is drawn (meters; Client/fargroundview.hpp), 0 for none: with it the shaders dither
            // the drawn terrain out at the edge of its view (the far land shows there) instead of fading it into the fog.
            void setFarGround(float reach);
            // Which way the light comes from now (the sun's, or the moon's at night): towards it, of length 1.
            glm::vec3 getLightDirection() const;
            GLFWwindow* getWindow();
            Tomulo::Assets* getAssets();
            // Makes the swap chain again (the window's size changed, vsync); when the window has no surface to draw on now
            // (minimized, the display asleep) nothing is drawn until it has.
            void recreateSwapchain();
            // Graphics options: vsync caps the frame rate to the display's refresh rate. Changing it
            // rebuilds the swap chain (same work as a resize), so it is a deliberate choice, not a per-frame one.
            // How far the grass goes, as a share of its 60 m (the options menu's grass distance; which columns have blades
            // goes with it: TerrainView::setGrassReach).
            void setGrassReach(float reach);
            bool getVsync() const;
            void setVsync(bool enabled);
            // Shadows off skips the shadow depth pass entirely (see CommandBuffers::record) and tells the
            // shader to treat everything as lit (shaders/shader.frag, ubo.pointCount.y).
            bool getShadowsEnabled() const;
            void setShadowsEnabled(bool enabled);
            // The shadow map's resolution in texels: higher looks crisper but costs more to render and sample.
            uint32_t getShadowSize() const;
            void setShadowSize(uint32_t size);
            // How far around the camera shadows reach, in meters: shrinking it also shrinks how many objects
            // the shadow pass has to test and draw each frame (Shadows::record's clip-space culling).
            float getShadowDistance() const;
            void setShadowDistance(float meters);
            // Render scale: the fraction of the window's pixels the 3D scene actually renders at (1.0 =
            // native); CommandBuffers::record then blits it up to the window's real size. The biggest lever
            // against a weak GPU's fill-rate limit, since it's the one setting that shrinks every pixel cost
            // at once rather than cutting what's drawn.
            float getRenderScale() const;
            void setRenderScale(float scale);
            // Fullscreen (on the primary monitor) or windowed, and the window's current size. Both go
            // through the window, which triggers the same framebufferResized path a drag-resize would, so
            // the swap chain (and the scaled scene target on it) pick up the new size on their own.
            bool getFullscreen() const;
            void getResolution(int& width, int& height) const;
            // 0x0 picks the monitor's current desktop resolution (fullscreen) or keeps the window's last
            // windowed size (windowed); also used to change the resolution while already in that mode.
            void setDisplayMode(bool fullscreen, int width, int height);
            // The primary monitor's actual video modes (see Window::getSupportedResolutions): the options
            // menu's resolution presets, so picking one actually changes the picture in fullscreen.
            std::vector<std::pair<int, int>> getSupportedResolutions() const;
            // Video recording (Client/videorecorder.hpp). While capturing, a frame asked for with requestCapture is copied
            // from the scene image (the picture as drawn, at the render scale's size) into memory the CPU can read, and
            // handed out by takeCapturedFrame when the GPU has finished it: a frame or two later, so the game never waits
            // for the copy. Turning capturing off waits for the copies still on their way and hands them out too.
            // False when the picture's format can't be recorded (it isn't 8-bit RGBA or BGRA).
            bool setCapturing(bool on);
            bool isCapturing() const;
            // Copy this frame's picture, to last repeat frames of the video. Asked again before a frame was drawn (the swap
            // chain was being rebuilt), the counts add up.
            void requestCapture(uint32_t repeat);
            // The oldest finished copy: pixels gets it (four bytes a pixel, top row first, B G R A when bgra, else R G B A),
            // and the buffer passed in is kept for a later copy. False when there is none.
            bool takeCapturedFrame(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height, uint32_t& repeat, bool& bgra);
            // The size and byte order captured frames have now; false when the picture can't be recorded.
            bool getCaptureFormat(uint32_t& width, uint32_t& height, bool& bgra) const;
            // Whether captured frames have the HUD and the menus (GameObject::overlay) in them. They are on the screen either way.
            void setCaptureOverlays(bool include);
        private:
            Tomulo::Window* window;
            Tomulo::DebugMessenger* debugger;
            Tomulo::Device* device;
            Tomulo::SwapChain* swapchain;
            Tomulo::Renderpass* renderpass;
            // renderpass that keeps the picture: the HUD over the world after a video frame was copied without it.
            Tomulo::Renderpass* overlayRenderpass;
            Tomulo::Descriptors* descriptors;
            Tomulo::Pipeline* pipeline;
            // The scene renders into these (sized by renderScale), one set per frame in flight so a frame's
            // blit-read of it (see CommandBuffers::record) can never race the next frame's write to the same
            // image: the existing per-frame fence wait at the top of drawFrame already keeps that safe, the
            // same way it already does for commandBuffers/uniformbuffers.
            std::vector<Tomulo::Image*> sceneColor;
            std::vector<Tomulo::DepthResources*> sceneDepth;
            std::vector<VkFramebuffer> sceneFramebuffers;
            VkExtent2D sceneExtent{};
            float renderScale = 1.0f;
            void createSceneTargets();
            void destroySceneTargets();
            Tomulo::CommandPool* commandpool;
            Tomulo::UniformBuffers* uniformbuffers;
            Tomulo::Shadows* shadows;
            // The light the shadow map was last fitted to (it moves on in steps: drawFrame), and the map's matrix then.
            glm::vec3 shadowLight{0.0f, 1.0f, 0.0f};
            glm::mat4 shadowMatrix{0.0f};
            // The patterns of the clouds, looked up by the shaders (set 0, bindings 2 to 4).
            Tomulo::CloudField* cloudField;
            glm::vec4 sun{0.3f, 0.9f, 0.3f, 0.0f};
            glm::vec4 waterState{0.0f};
            // setViewRange: until set, the old fixed fog and a view around the camera only.
            float viewDistance = 160.0f;
            float viewFloor = 1.0e9f;
            float cloudDrift = 0.0f;
            glm::vec4 stormState = glm::vec4(0.0f);
            glm::vec4 seasonState = glm::vec4(0.0f);
            glm::dvec2 shelterCorner = glm::dvec2(0.0);
            float shelterCell = 0.0f;
            std::vector<float> shelterTops;
            glm::dvec2 holeCorner = glm::dvec2(0.0);
            float holeCell = 0.0f;
            std::vector<uint32_t> holeBits;
            std::vector<SkyShade> skyShades;
            std::vector<ShipHoldShape> shipHolds;
            float skyViewChunks = 0.0f;
            float farGroundReach = 0.0f;
            // Where the shaders' world is counted from (shader.frag's fragWorld, the camera, the torches and the shadow map
            // in the frame uniform): a whole number of PatternStep from the world's origin, moved by a step when the camera
            // gets far from it. Every pattern the shaders paint by world position (the clouds every 16384 m, the ground's
            // texture every 3.2 m and 12.8 m, its patches in cells of 16 m and 5 m) repeats within a step, so moving it changes
            // nothing on screen, and the numbers there stay small enough for float anywhere in the world.
            static constexpr double PatternStep = 81920.0;
            glm::dvec3 patternOrigin{0.0};
            Tomulo::Assets* assets;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::DescriptorSets* descriptorsets;
            Tomulo::CommandBuffers* commandbuffers;
            // One per frame in flight: the copies of the meshes made since the last frame (Assets::recordUploads),
            // submitted just before that frame's drawing.
            std::vector<VkCommandBuffer> uploadCommands;
            Tomulo::SynObjects* synobjects;
            // recreateSwapchain found no surface to draw on: the old swap chain is not used until a new one is made.
            bool swapchainSuspended = false;
            bool surfaceUsable();
            VkInstance instance;
            VkSurfaceKHR surface;
            VkFormat depthFormat;
            uint32_t currentFrame = 0;
            uint64_t submittedFrames = 0;
            // Off by default: mailbox or immediate (uncapped, low latency) when the driver has one, matching the game's
            // original behaviour before the options menu could change this.
            bool vsyncEnabled = false;
            bool shadowsEnabled = true;
            bool captureOverlays = false;
            // One readback buffer per frame in flight: pending while the GPU may still be copying into it.
            struct CaptureSlot {
                Tomulo::Buffer* buffer = nullptr;
                void* mapped = nullptr;
                VkDeviceSize size = 0;
                bool pending = false;
                uint32_t repeat = 0;
                VkExtent2D extent{};
            };
            struct CapturedFrame {
                std::vector<uint8_t> pixels;
                uint32_t width = 0;
                uint32_t height = 0;
                uint32_t repeat = 0;
            };
            bool capturing = false;
            uint32_t captureRequest = 0;
            std::vector<CaptureSlot> captureSlots;
            std::deque<CapturedFrame> capturedFrames;
            std::vector<std::vector<uint8_t>> captureSpares;
            // Copies the slot's finished frame out (its fence has been waited for) into capturedFrames.
            void collectCapture(uint32_t slot);
            void destroyCaptureSlot(CaptureSlot& slot);
            bool captureFormat(bool& bgra) const;

            void createSurface();
            void createValidation();
            bool checkValidationLayerSupport();
            void createInstance();
            std::vector<const char*> getRequiredExtensions();
    };
}
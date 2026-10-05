#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <string>
#include <chrono>
#include <algorithm>
#include <deque>
#include <iomanip>
#include <map>
#include "Renderer/renderer.hpp"
#include "Renderer/camera.hpp"
#include "Input/cameracontroller.hpp"
#include "Scene/scene.hpp"
#include "Simulation/simulation.hpp"
#include "Game/world.hpp"
#include "Game/building.hpp"
#include "Net/netclient.hpp"

namespace Tomulo {
    struct ApplicationConfig {
        // Simulation steps per second (--tick-rate N). Online the server's rate is used.
        double tickRate = 60.0;
        // Most simulation steps run in one frame before excess time is dropped.
        int maxStepsPerFrame = 5;
        // Print simulation and render rates once per second (--stats).
        bool printStats = false;
        // Server to join (--connect host:port). Empty = offline.
        std::string connectHost;
        uint16_t connectPort = Net::DefaultPort;
        // Player name shown to others (--name NAME).
        std::string playerName = "player";
        // Drive the player with generated input instead of the keyboard (--demo-input), for tests.
        bool demoInput = false;
        // Place and remove a fixed set of objects by script (--demo-build), for tests.
        bool demoBuild = false;
        // Testing aids (--sim-latency MS, --sim-jitter MS, --sim-loss PERCENT): extra round trip
        // time, random extra delay and dropped unreliable packets on this client's connection.
        double simLatencyMs = 0.0;
        double simJitterMs = 0.0;
        double simLossPercent = 0.0;
        // Offline only: world file to load and save placed objects (--world PATH).
        std::string worldPath;
    };

    class Application {
        public:
            // Our player's predicted position is corrected smoothly: the error fades over about
            // CorrectionSeconds, unless it is bigger than SnapDistance, then it jumps.
            static constexpr float CorrectionSeconds = 0.1f;
            static constexpr float SnapDistance = 2.0f;

            Application(const ApplicationConfig& config = ApplicationConfig());
            ~Application();

            void run();
        private:
            // ThirdPerson: orbit behind our player. FirstPerson: from our player's eyes (own body hidden).
            // Fly: free camera, the player stands still.
            enum class CameraMode { Fly, ThirdPerson, FirstPerson };

            struct PendingInput {
                uint32_t sequence = 0;
                Tomulo::PlayerInput input;
            };
            struct PredictionStats {
                uint64_t reconciles = 0;
                // Reconciles where the prediction was off by more than a millimeter.
                uint64_t corrections = 0;
                uint64_t snaps = 0;
                double errorSum = 0.0;
                double errorMax = 0.0;
                void record(double error, bool snapped);
            };

            Tomulo::ApplicationConfig config;
            Tomulo::NetClient* net = nullptr;
            Tomulo::Renderer* renderer = nullptr;
            Tomulo::Camera* camera = nullptr;
            Tomulo::CameraController* cameraController = nullptr;
            Tomulo::Scene* scene = nullptr;
            Tomulo::Simulation* simulation = nullptr;
            CameraMode cameraMode = CameraMode::Fly;
            // Mode to return to when leaving the fly camera.
            CameraMode playerCameraMode = CameraMode::ThirdPerson;
            bool followCameraPlaced = false;
            float followDistance = 7.0f;
            std::string baseTitle;
            // Server entity id -> id of the object mirroring it in our scene.
            std::map<uint32_t, uint32_t> netObjects;
            double demoTime = 0.0;

            // Client-side prediction of our own player: the inputs the server has not confirmed
            // yet, the predicted transform (pure simulation state) and the visual correction offset.
            bool predicting = false;
            Tomulo::Transform predicted;
            glm::vec3 correctionOffset = glm::vec3(0.0f);
            std::deque<PendingInput> pendingInputs;
            PredictionStats predictionSecond;
            PredictionStats predictionTotal;

            // Objects placed at runtime: authoritative offline, a mirror of the server online.
            Tomulo::Building::PlacedObjects placed;
            bool buildMode = false;
            size_t paletteIndex = 0;
            float buildYaw = 0.0f;
            uint32_t ghostSceneId = 0;
            bool ghostValid = false;
            glm::vec3 ghostPosition = glm::vec3(0.0f);
            // Placed object under the cursor (network id) and its scene object's own material.
            uint32_t hoveredId = 0;
            uint32_t hoveredSceneId = 0;
            Tomulo::Material* hoveredMaterial = nullptr;
            double demoBuildTime = 0.0;
            size_t demoBuildStep = 0;

            // Builds the world (see World::build in src/Game/world.cpp) and binds render resources.
            void createScene();
            // Looks up the model and material of every object that only has their names.
            void bindRenderResources();
            void bindRenderResources(Tomulo::GameObject& object);
            // Model for a name: "primitive:ground", "primitive:player" or an OBJ file path.
            Tomulo::Model* resolveModel(const std::string& name);
            void cleanup();
            void goOffline();
            // Network part of a frame: world edits, reconciliation, remote players.
            void updateNetwork(double frameSeconds);
            void processWorldEvents();
            void syncNetObjects();
            void removeNetObjects();
            Tomulo::GameObject* ownPlayerObject();
            // One simulation step of our player: read and send the input, predict the result.
            void predictStep(float deltaTime);
            // Compares the server's state for our player with the prediction and replays the
            // inputs it has not applied yet.
            void reconcile();
            Tomulo::PlayerInput readPlayerInput();
            void updatePlayerCamera();
            // Build mode: preview at the cursor, place, remove, rotate, choose an asset.
            void handleBuildKeys();
            void updateBuildMode();
            void updateDemoBuild(double frameSeconds);
            void requestPlace(const std::string& asset, const glm::vec3& position, float yaw);
            void requestRemove(uint32_t id);
            void setHovered(uint32_t sceneId);
            void hideGhost();
            bool cursorRay(glm::vec3& origin, glm::vec3& direction);
            void saveOfflineWorld();
            void updateTitle();
            void printStats(double seconds, uint32_t frames, uint64_t steps, uint64_t dropped);
    };
}

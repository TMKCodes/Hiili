#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <string>
#include <chrono>
#include <algorithm>
#include <iomanip>
#include <map>
#include "Renderer/renderer.hpp"
#include "Renderer/camera.hpp"
#include "Input/cameracontroller.hpp"
#include "Scene/scene.hpp"
#include "Simulation/simulation.hpp"
#include "Game/world.hpp"
#include "Net/netclient.hpp"

namespace Tomulo {
    struct ApplicationConfig {
        // Simulation steps per second (--tick-rate N).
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
    };

    class Application {
        public:
            Application(const ApplicationConfig& config = ApplicationConfig());
            ~Application();

            void run();
        private:
            // ThirdPerson: orbit behind our player. FirstPerson: from our player's eyes (own body hidden).
            // Fly: free camera, the player stands still.
            enum class CameraMode { Fly, ThirdPerson, FirstPerson };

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
            // Server entity id -> id of the object mirroring it in our scene.
            std::map<uint32_t, uint32_t> netObjects;
            double inputAccumulator = 0.0;
            double demoTime = 0.0;

            // Builds the world (see World::build in src/Game/world.cpp) and binds render resources.
            void createScene();
            // Looks up the model and material of every object that only has their names.
            void bindRenderResources();
            // Model for a name: "primitive:ground", "primitive:player" or an OBJ file path.
            Tomulo::Model* resolveModel(const std::string& name);
            void cleanup();
            // Network part of a frame: mirror server entities into the scene and send input.
            void updateNetwork(double frameSeconds);
            void syncNetObjects();
            void removeNetObjects();
            Tomulo::PlayerInput readPlayerInput();
            void updatePlayerCamera();
            void printStats(double seconds, uint32_t frames, uint64_t steps, uint64_t dropped);
    };
}

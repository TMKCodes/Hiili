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
#include "Renderer/renderer.hpp"
#include "Renderer/camera.hpp"
#include "Input/cameracontroller.hpp"
#include "Scene/scene.hpp"
#include "Simulation/simulation.hpp"

namespace Tomulo {
    struct ApplicationConfig {
        // Simulation steps per second (--tick-rate N).
        double tickRate = 60.0;
        // Most simulation steps run in one frame before excess time is dropped.
        int maxStepsPerFrame = 5;
        // Print simulation and render rates once per second (--stats).
        bool printStats = false;
    };

    class Application {
        public:
            Application(const ApplicationConfig& config = ApplicationConfig());
            ~Application();

            void run();
        private:
            Tomulo::Renderer* renderer;
            Tomulo::Camera* camera;
            Tomulo::CameraController* cameraController;
            Tomulo::ApplicationConfig config;
            Tomulo::Scene* scene;
            Tomulo::Simulation* simulation;
            // Builds the demo scene. Add new objects here.
            void createScene();
    };
}

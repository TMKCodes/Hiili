#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <string>
#include <chrono>
#include "Renderer/renderer.hpp"
#include "Renderer/camera.hpp"
#include "Input/cameracontroller.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    class Application {
        public:
            Application();
            ~Application();

            void run();
        private:
            Tomulo::Renderer* renderer;
            Tomulo::Camera* camera;
            Tomulo::CameraController* cameraController;
            Tomulo::Scene* scene;
            // Builds the demo scene. Add new objects here.
            void createScene();
    };
}

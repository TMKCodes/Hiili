#include "application.hpp"

namespace Tomulo {
    Application::Application() {
        renderer = new Tomulo::Renderer(800, 600, "Tomulo Engine", false);
        // Optionally print extensions.
        renderer->printExtensions();
        camera = new Tomulo::Camera(glm::vec3(1.2f, 1.0f, 1.6f));
        camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
        cameraController = new Tomulo::CameraController(renderer->getWindow());
    }

    Application::~Application() {
        delete cameraController;
        delete camera;
        delete renderer;
    }

    void Application::run() {
        auto lastTime = std::chrono::high_resolution_clock::now();
        float modelAngle = 0.0f;
        while(!renderer->shouldClose()) {
            glfwPollEvents();

            auto currentTime = std::chrono::high_resolution_clock::now();
            float deltaTime = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - lastTime).count();
            lastTime = currentTime;
            // Avoid a huge jump after a stall, e.g. while the window is being resized or minimized.
            if (deltaTime > 0.1f) {
                deltaTime = 0.1f;
            }

            cameraController->update(*camera, deltaTime);

            // Slowly spin the model around the world up axis.
            modelAngle += glm::radians(15.0f) * deltaTime;
            glm::mat4 modelMatrix = glm::rotate(glm::mat4(1.0f), modelAngle, glm::vec3(0.0f, 1.0f, 0.0f));

            renderer->drawFrame(*camera, modelMatrix);
        }
    }
}

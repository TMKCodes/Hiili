#include "application.hpp"
#include "Renderer/primitives.hpp"

namespace Tomulo {
    Application::Application() {
        renderer = new Tomulo::Renderer(800, 600, "Tomulo Engine", false);
        // Optionally print extensions.
        renderer->printExtensions();
        camera = new Tomulo::Camera(glm::vec3(4.0f, 2.5f, 6.0f));
        camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
        cameraController = new Tomulo::CameraController(renderer->getWindow());
        scene = new Tomulo::Scene();
        createScene();
    }

    Application::~Application() {
        // The scene only references assets, which the renderer owns, so it goes first.
        delete scene;
        delete cameraController;
        delete camera;
        delete renderer;
    }

    void Application::createScene() {
        Tomulo::Assets* assets = renderer->getAssets();

        // Shared resources. Each is loaded once and can be used by any number of objects.
        Tomulo::Model* cube = assets->loadModel("models/cube.obj");
        Tomulo::Material* tomulo = assets->loadMaterial("textures/tomulo.png");
        Tomulo::Material* crate = assets->loadMaterial("textures/crate.png");

        // Ground: a generated 30 x 30 plane with its texture repeated 15 times in each direction.
        std::vector<Tomulo::Vertex> groundVertices;
        std::vector<uint32_t> groundIndices;
        Tomulo::Primitives::plane(30.0f, 15.0f, groundVertices, groundIndices);
        Tomulo::Model* groundMesh = assets->createModel("ground", groundVertices, groundIndices);
        Tomulo::Material* grass = assets->loadMaterial("textures/ground.png");
        // The cube is 1 unit tall and centered on the origin, so the ground sits at y = -0.5.
        scene->addObject("ground", groundMesh, grass, Tomulo::Transform(glm::vec3(0.0f, -0.5f, 0.0f)));

        // Transform(position, rotation in degrees, scale)
        Tomulo::GameObject& spinner = scene->addObject("spinner", cube, tomulo, Tomulo::Transform(glm::vec3(0.0f, 0.0f, 0.0f)));
        spinner.spin = glm::vec3(0.0f, 30.0f, 0.0f);
        scene->addObject("crate", cube, crate, Tomulo::Transform(glm::vec3(2.0f, 0.0f, -1.0f), glm::vec3(0.0f, 25.0f, 0.0f)));
        scene->addObject("big crate", cube, crate, Tomulo::Transform(glm::vec3(-3.0f, 0.5f, -3.0f), glm::vec3(0.0f), glm::vec3(2.0f)));
        scene->addObject("stacked crate", cube, crate, Tomulo::Transform(glm::vec3(-3.0f, 2.0f, -3.0f), glm::vec3(0.0f, 15.0f, 0.0f)));
        scene->addObject("small cube", cube, tomulo, Tomulo::Transform(glm::vec3(1.2f, -0.25f, 1.5f), glm::vec3(0.0f, -20.0f, 0.0f), glm::vec3(0.5f)));
        scene->addObject("pillar", cube, tomulo, Tomulo::Transform(glm::vec3(3.5f, 1.0f, -2.5f), glm::vec3(0.0f), glm::vec3(0.4f, 3.0f, 0.4f)));
    }

    void Application::run() {
        auto lastTime = std::chrono::high_resolution_clock::now();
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
            scene->update(deltaTime);

            renderer->drawFrame(*camera, *scene);
        }
    }
}

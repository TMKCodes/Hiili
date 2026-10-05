#include "application.hpp"
#include "Renderer/primitives.hpp"

#include <cmath>
#include <sstream>

namespace Tomulo {
    Application::Application(const ApplicationConfig& config) : config{config} {
        try {
            // Connect first, so a missing server fails fast without opening a window.
            if (!config.connectHost.empty()) {
                net = new Tomulo::NetClient();
                net->connect(config.connectHost, config.connectPort, config.playerName);
                cameraMode = CameraMode::ThirdPerson;
            }
            std::string title = net ? "Tomulo Engine - " + config.playerName : "Tomulo Engine";
            renderer = new Tomulo::Renderer(800, 600, title, false);
            // Optionally print extensions.
            renderer->printExtensions();
            camera = new Tomulo::Camera(glm::vec3(4.0f, 2.5f, 6.0f));
            camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
            cameraController = new Tomulo::CameraController(renderer->getWindow());
            scene = new Tomulo::Scene();
            createScene();
            simulation = new Tomulo::Simulation(scene, config.tickRate, config.maxStepsPerFrame);
        } catch (...) {
            cleanup();
            throw;
        }
    }

    Application::~Application() {
        cleanup();
    }

    void Application::cleanup() {
        if (net) {
            net->disconnect();
        }
        delete net;
        net = nullptr;
        delete simulation;
        simulation = nullptr;
        // The scene only references assets, which the renderer owns, so it goes first.
        delete scene;
        scene = nullptr;
        delete cameraController;
        cameraController = nullptr;
        delete camera;
        camera = nullptr;
        delete renderer;
        renderer = nullptr;
    }

    void Application::createScene() {
        // The world is shared with the server; the client adds models and textures to it.
        Tomulo::World::build(*scene);
        bindRenderResources();
    }

    void Application::bindRenderResources() {
        Tomulo::Assets* assets = renderer->getAssets();
        for (auto& object : scene->getObjects()) {
            if (object.model == nullptr && !object.modelName.empty()) {
                object.model = resolveModel(object.modelName);
            }
            if (object.material == nullptr && !object.materialName.empty()) {
                object.material = assets->loadMaterial(object.materialName);
            }
        }
    }

    Tomulo::Model* Application::resolveModel(const std::string& name) {
        Tomulo::Assets* assets = renderer->getAssets();
        std::vector<Tomulo::Vertex> vertices;
        std::vector<uint32_t> indices;
        if (name == "primitive:ground") {
            // 30 x 30 plane with the texture repeated 15 times in each direction.
            Tomulo::Primitives::plane(30.0f, 15.0f, vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        if (name == Tomulo::World::PlayerModel) {
            Tomulo::Primitives::humanoid(vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        return assets->loadModel(name);
    }

    void Application::run() {
        using Clock = std::chrono::steady_clock;
        auto lastTime = Clock::now();
        auto statsStart = lastTime;
        uint32_t statsFrames = 0;
        uint64_t statsTick = simulation->getTick();
        uint64_t statsDropped = simulation->getDroppedSteps();
        if (net) {
            std::cout << "Third person camera. WASD: move, hold right mouse button: look around, V: first/third person, F: fly camera." << std::endl;
        }
        while(!renderer->shouldClose()) {
            glfwPollEvents();

            auto currentTime = Clock::now();
            double frameSeconds = std::chrono::duration<double>(currentTime - lastTime).count();
            lastTime = currentTime;

            if (net) {
                net->service();
                if (!net->isConnected()) {
                    std::cout << "Lost the connection (" << net->getDisconnectReason() << "), continuing offline." << std::endl;
                    removeNetObjects();
                    delete net;
                    net = nullptr;
                    cameraMode = CameraMode::Fly;
                }
            }
            // F: fly camera on/off. V: first/third person. Only with a player, i.e. online.
            bool flyPressed = cameraController->keyPressed(GLFW_KEY_F);
            bool viewPressed = cameraController->keyPressed(GLFW_KEY_V);
            if (net && flyPressed) {
                cameraMode = cameraMode == CameraMode::Fly ? playerCameraMode : CameraMode::Fly;
                std::cout << (cameraMode == CameraMode::Fly ? "Camera: fly (player stands still)" : "Camera: back to the player") << std::endl;
            }
            if (net && viewPressed && cameraMode != CameraMode::Fly) {
                cameraMode = cameraMode == CameraMode::ThirdPerson ? CameraMode::FirstPerson : CameraMode::ThirdPerson;
                playerCameraMode = cameraMode;
                std::cout << (cameraMode == CameraMode::FirstPerson ? "Camera: first person" : "Camera: third person") << std::endl;
            }
            bool following = net && cameraMode != CameraMode::Fly;

            // The camera is local view state, not part of the shared world, so it updates every frame
            // with the real frame time: lowest input latency and smooth mouse look at any refresh rate.
            // The cap avoids a big jump after a stall, e.g. while the window is resized.
            cameraController->update(*camera, static_cast<float>(std::min(frameSeconds, 0.1)), !following);

            // The world advances in fixed steps, then is drawn interpolated between the last two.
            simulation->advance(frameSeconds);
            if (net) {
                updateNetwork(frameSeconds);
                if (following) {
                    updatePlayerCamera();
                }
            }
            renderer->drawFrame(*camera, *scene, simulation->interpolationAlpha());

            statsFrames++;
            double statsSeconds = std::chrono::duration<double>(currentTime - statsStart).count();
            if (statsSeconds >= 1.0) {
                if (config.printStats) {
                    printStats(statsSeconds, statsFrames, simulation->getTick() - statsTick, simulation->getDroppedSteps() - statsDropped);
                }
                statsStart = currentTime;
                statsFrames = 0;
                statsTick = simulation->getTick();
                statsDropped = simulation->getDroppedSteps();
            }
        }
    }

    void Application::updateNetwork(double frameSeconds) {
        net->advanceClock(frameSeconds);
        syncNetObjects();

        // Input goes out once per server tick.
        double inputInterval = 1.0 / net->getTickRate();
        demoTime += frameSeconds;
        inputAccumulator += frameSeconds;
        int sent = 0;
        while (inputAccumulator >= inputInterval && sent < 3) {
            net->sendInput(readPlayerInput());
            inputAccumulator -= inputInterval;
            sent++;
        }
        if (inputAccumulator >= inputInterval) {
            inputAccumulator = 0.0;
        }
    }

    void Application::syncNetObjects() {
        const auto& entities = net->getEntities();
        for (auto it = netObjects.begin(); it != netObjects.end();) {
            if (entities.count(it->first) == 0) {
                scene->removeObject(it->second);
                it = netObjects.erase(it);
            } else {
                ++it;
            }
        }
        Tomulo::Assets* assets = renderer->getAssets();
        for (const auto& entry : entities) {
            const Tomulo::NetClient::RemoteEntity& entity = entry.second;
            Tomulo::GameObject* object = nullptr;
            auto found = netObjects.find(entity.id);
            if (found == netObjects.end()) {
                Tomulo::GameObject& added = scene->addObject("player:" + entity.name, nullptr, nullptr, entity.spawnTransform);
                added.modelName = Tomulo::World::PlayerModel;
                added.materialName = Tomulo::World::playerMaterial(entity.colorIndex);
                added.model = resolveModel(added.modelName);
                added.material = assets->loadMaterial(added.materialName);
                netObjects[entity.id] = added.id;
                object = &added;
            } else {
                object = scene->findById(found->second);
            }
            Tomulo::Transform transform;
            if (object != nullptr && net->sample(entity.id, transform)) {
                // Already interpolated between snapshots, so no extra render interpolation.
                object->transform = transform;
                object->previous = transform;
            }
            if (object != nullptr) {
                // Our own body would fill the view in first person.
                object->visible = !(entity.id == net->getPlayerId() && cameraMode == CameraMode::FirstPerson);
            }
        }
    }

    void Application::removeNetObjects() {
        for (const auto& entry : netObjects) {
            scene->removeObject(entry.second);
        }
        netObjects.clear();
    }

    Tomulo::PlayerInput Application::readPlayerInput() {
        Tomulo::PlayerInput input;
        glm::vec3 front = camera->getFront();
        input.yaw = glm::degrees(std::atan2(front.z, front.x));
        if (config.demoInput) {
            return Tomulo::World::demoInput(demoTime, net->getPlayerId());
        }
        if (cameraMode == CameraMode::Fly) {
            return input;
        }
        if (cameraController->keyDown(GLFW_KEY_W)) input.buttons |= Tomulo::PlayerInput::Forward;
        if (cameraController->keyDown(GLFW_KEY_S)) input.buttons |= Tomulo::PlayerInput::Back;
        if (cameraController->keyDown(GLFW_KEY_A)) input.buttons |= Tomulo::PlayerInput::Left;
        if (cameraController->keyDown(GLFW_KEY_D)) input.buttons |= Tomulo::PlayerInput::Right;
        return input;
    }

    void Application::updatePlayerCamera() {
        auto found = netObjects.find(net->getPlayerId());
        Tomulo::GameObject* player = found != netObjects.end() ? scene->findById(found->second) : nullptr;
        if (player == nullptr) {
            return;
        }
        if (cameraMode == CameraMode::FirstPerson) {
            camera->setPosition(player->transform.position + glm::vec3(0.0f, Tomulo::World::PlayerEyeHeight, 0.0f));
            return;
        }
        glm::vec3 target = player->transform.position + glm::vec3(0.0f, 1.3f, 0.0f);
        if (!followCameraPlaced) {
            // Start behind and above the player, looking towards -Z where the world objects are.
            camera->setPosition(target + glm::vec3(0.0f, 2.5f, 6.5f));
            camera->lookAt(target);
            followCameraPlaced = true;
        }
        // Orbit at a fixed distance; the mouse (right button held) turns the camera around the player.
        camera->setPosition(target - camera->getFront() * followDistance);
    }

    void Application::printStats(double seconds, uint32_t frames, uint64_t steps, uint64_t dropped) {
        std::ostringstream line;
        line << std::fixed << std::setprecision(1)
             << "sim " << steps / seconds << " Hz (target " << simulation->getTickRate() << ", dropped " << dropped << ")"
             << ", render " << frames / seconds << " fps"
             << ", frame " << 1000.0 * seconds / frames << " ms";
        if (net) {
            line << ", net " << net->takeSnapshotCount() / seconds << " snapshots/s, rtt " << net->getRoundTripMs() << " ms, players:";
            for (const auto& entry : net->getEntities()) {
                Tomulo::Transform transform;
                net->sample(entry.first, transform);
                line << " " << entry.second.name << (entry.first == net->getPlayerId() ? "*" : "")
                     << "(" << transform.position.x << ", " << transform.position.z << ")";
            }
        }
        std::cout << line.str() << std::endl;
    }
}

#include "application.hpp"
#include "Renderer/primitives.hpp"

#include <cmath>
#include <sstream>

namespace Tomulo {
    static const char* GhostValidMaterial = "textures/build_valid.png";
    static const char* GhostInvalidMaterial = "textures/build_invalid.png";
    static const char* TargetMaterial = "textures/build_target.png";

    Application::Application(const ApplicationConfig& config) : config{config} {
        try {
            // Connect first, so a missing server fails fast without opening a window.
            if (!config.connectHost.empty()) {
                net = new Tomulo::NetClient();
                net->connect(config.connectHost, config.connectPort, config.playerName);
                net->simulateNetwork(config.simLatencyMs, config.simJitterMs, config.simLossPercent);
                if (config.simLatencyMs > 0.0 || config.simJitterMs > 0.0 || config.simLossPercent > 0.0) {
                    std::cout << "Simulating network: +" << config.simLatencyMs << " ms round trip, jitter " << config.simJitterMs
                              << " ms, loss " << config.simLossPercent << "%" << std::endl;
                }
                cameraMode = CameraMode::ThirdPerson;
            }
            baseTitle = net ? "Tomulo Engine - " + config.playerName : "Tomulo Engine";
            renderer = new Tomulo::Renderer(800, 600, baseTitle, false);
            // Optionally print extensions.
            renderer->printExtensions();
            camera = new Tomulo::Camera(glm::vec3(4.0f, 2.5f, 6.0f));
            camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
            cameraController = new Tomulo::CameraController(renderer->getWindow());
            scene = new Tomulo::Scene();
            createScene();
            // Online the client steps at the server's rate: one step = one input = one server tick.
            double tickRate = net ? net->getTickRate() : config.tickRate;
            simulation = new Tomulo::Simulation(scene, tickRate, config.maxStepsPerFrame);
            simulation->setStepCallback([this](float deltaTime) { predictStep(deltaTime); });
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
        // Online the server sends the placed objects; offline they may come from a world file.
        if (!net && !config.worldPath.empty()) {
            std::string error;
            std::vector<std::string> warnings;
            if (!placed.load(config.worldPath, *scene, error, &warnings)) {
                throw std::runtime_error("World file: " + error);
            }
            for (const std::string& warning : warnings) {
                std::cout << config.worldPath << ": " << warning << std::endl;
            }
            std::cout << "World " << config.worldPath << ": " << placed.getObjects().size() << " placed objects loaded" << std::endl;
        }
        bindRenderResources();
    }

    void Application::bindRenderResources() {
        for (auto& object : scene->getObjects()) {
            bindRenderResources(object);
        }
    }
    void Application::bindRenderResources(Tomulo::GameObject& object) {
        if (object.model == nullptr && !object.modelName.empty()) {
            object.model = resolveModel(object.modelName);
        }
        if (object.material == nullptr && !object.materialName.empty()) {
            object.material = renderer->getAssets()->loadMaterial(object.materialName);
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
            std::cout << "Third person camera. WASD: move, hold right mouse button: look around, wheel: zoom, V: first/third person, F: fly camera, B: build mode." << std::endl;
        } else {
            std::cout << "Fly camera. WASD/Space/Ctrl: move, hold right mouse button: look around, B: build mode." << std::endl;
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
                    goOffline();
                }
            }
            if (net) {
                // Before the simulation steps, so they continue from the corrected prediction.
                processWorldEvents();
                reconcile();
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
            handleBuildKeys();
            bool following = net && cameraMode != CameraMode::Fly;

            // The camera is local view state, not part of the shared world, so it updates every frame
            // with the real frame time: lowest input latency and smooth mouse look at any refresh rate.
            // The cap avoids a big jump after a stall, e.g. while the window is resized.
            // In build mode the right button removes objects, so the middle button looks around.
            int lookButton = buildMode ? GLFW_MOUSE_BUTTON_MIDDLE : GLFW_MOUSE_BUTTON_RIGHT;
            cameraController->update(*camera, static_cast<float>(std::min(frameSeconds, 0.1)), !following, lookButton);

            // The world advances in fixed steps (our player's prediction included), then is drawn
            // interpolated between the last two.
            simulation->advance(frameSeconds);
            if (net) {
                updateNetwork(frameSeconds);
                if (following) {
                    updatePlayerCamera();
                }
            }
            if (config.demoBuild) {
                updateDemoBuild(frameSeconds);
            }
            updateBuildMode();
            renderer->drawFrame(*camera, *scene, simulation->interpolationAlpha());

            statsFrames++;
            double statsSeconds = std::chrono::duration<double>(currentTime - statsStart).count();
            if (statsSeconds >= 1.0) {
                if (config.printStats) {
                    printStats(statsSeconds, statsFrames, simulation->getTick() - statsTick, simulation->getDroppedSteps() - statsDropped);
                }
                predictionSecond = PredictionStats();
                statsStart = currentTime;
                statsFrames = 0;
                statsTick = simulation->getTick();
                statsDropped = simulation->getDroppedSteps();
            }
        }
        if (predictionTotal.reconciles > 0) {
            std::cout << std::fixed << std::setprecision(2) << "Prediction summary: " << predictionTotal.reconciles << " reconciles, "
                      << predictionTotal.corrections << " corrections (> 1 mm), mean error "
                      << 1000.0 * predictionTotal.errorSum / predictionTotal.reconciles << " mm, max " << 1000.0 * predictionTotal.errorMax
                      << " mm, snaps " << predictionTotal.snaps << std::endl;
            std::cout.unsetf(std::ios::floatfield);
            std::cout.precision(6);
        }
        if (!net && !config.worldPath.empty() && placed.isDirty()) {
            saveOfflineWorld();
        }
    }

    void Application::goOffline() {
        removeNetObjects();
        // The placed objects were the server's; offline starts from the static world again.
        setHovered(0);
        placed.clear(*scene);
        placed.clearDirty();
        predicting = false;
        pendingInputs.clear();
        delete net;
        net = nullptr;
        cameraMode = CameraMode::Fly;
        updateTitle();
    }

    void Application::updateNetwork(double frameSeconds) {
        net->advanceClock(frameSeconds);
        syncNetObjects();
    }

    void Application::processWorldEvents() {
        for (const Tomulo::NetClient::WorldEvent& event : net->takeWorldEvents()) {
            switch (event.type) {
                case Tomulo::NetClient::WorldEvent::Type::ObjectAdded: {
                    Tomulo::Building::PlacedObject object;
                    object.id = event.object.id;
                    object.asset = event.object.asset;
                    object.position = event.object.position;
                    object.yaw = event.object.yaw;
                    object.owner = event.object.owner;
                    placed.remove(*scene, object.id);
                    Tomulo::Building::PlacedObject& added = placed.add(*scene, object);
                    Tomulo::GameObject* sceneObject = scene->findById(added.sceneId);
                    if (sceneObject != nullptr) {
                        bindRenderResources(*sceneObject);
                    }
                    std::cout << "Object added: " << object.asset << " (object " << object.id << ") by " << object.owner
                              << ", " << placed.getObjects().size() << " placed" << std::endl;
                    break;
                }
                case Tomulo::NetClient::WorldEvent::Type::ObjectRemoved:
                    if (event.objectId == hoveredId) {
                        setHovered(0);
                    }
                    if (placed.remove(*scene, event.objectId)) {
                        std::cout << "Object removed: " << event.objectId << ", " << placed.getObjects().size() << " placed" << std::endl;
                    }
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Rejected:
                    std::cout << "Build request " << event.requestId << " rejected: "
                              << Tomulo::Building::resultText(static_cast<Tomulo::Building::Result>(event.result)) << std::endl;
                    break;
            }
        }
        placed.clearDirty();
    }

    Tomulo::GameObject* Application::ownPlayerObject() {
        if (!net) {
            return nullptr;
        }
        auto found = netObjects.find(net->getPlayerId());
        return found != netObjects.end() ? scene->findById(found->second) : nullptr;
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
        for (const auto& entry : entities) {
            const Tomulo::NetClient::RemoteEntity& entity = entry.second;
            bool own = entity.id == net->getPlayerId();
            Tomulo::GameObject* object = nullptr;
            auto found = netObjects.find(entity.id);
            if (found == netObjects.end()) {
                Tomulo::GameObject& added = scene->addObject("player:" + entity.name, nullptr, nullptr, entity.spawnTransform);
                added.modelName = Tomulo::World::PlayerModel;
                added.materialName = Tomulo::World::playerMaterial(entity.colorIndex);
                bindRenderResources(added);
                netObjects[entity.id] = added.id;
                object = &added;
                if (own) {
                    // Our player: predicted locally from here on, starting at the spawn point.
                    predicted = entity.spawnTransform;
                    correctionOffset = glm::vec3(0.0f);
                    pendingInputs.clear();
                    predicting = true;
                }
            } else {
                object = scene->findById(found->second);
            }
            if (object == nullptr) {
                continue;
            }
            Tomulo::Transform transform;
            if (!own && net->sample(entity.id, transform)) {
                // Others: already interpolated between snapshots, so no extra render interpolation.
                object->transform = transform;
                object->previous = transform;
            }
            // Our own body would fill the view in first person.
            object->visible = !(own && cameraMode == CameraMode::FirstPerson);
        }
    }

    void Application::removeNetObjects() {
        for (const auto& entry : netObjects) {
            scene->removeObject(entry.second);
        }
        netObjects.clear();
    }

    void Application::predictStep(float deltaTime) {
        if (!net || !predicting) {
            return;
        }
        Tomulo::GameObject* object = ownPlayerObject();
        if (object == nullptr) {
            return;
        }
        demoTime += deltaTime;
        Tomulo::PlayerInput input = readPlayerInput();
        uint32_t sequence = net->sendInput(input);
        pendingInputs.push_back({sequence, input});
        // Without acknowledgements for a long time (server stalled) forget the oldest.
        while (pendingInputs.size() > 600) {
            pendingInputs.pop_front();
        }
        // Same code as the server, so this is where the server will have us after this input.
        Tomulo::World::applyInput(predicted, input, deltaTime);
        correctionOffset *= std::exp(-deltaTime / CorrectionSeconds);
        if (glm::dot(correctionOffset, correctionOffset) < 1e-8f) {
            correctionOffset = glm::vec3(0.0f);
        }
        // Scene::beginStep saved the previous transform, so this moves with render interpolation.
        object->transform = predicted;
        object->transform.position += correctionOffset;
    }

    void Application::PredictionStats::record(double error, bool snapped) {
        reconciles++;
        if (error > 0.001) corrections++;
        if (snapped) snaps++;
        errorSum += error;
        errorMax = std::max(errorMax, error);
    }

    void Application::reconcile() {
        uint32_t inputAck = 0;
        Tomulo::Transform server;
        if (!predicting || !net->takeOwnState(inputAck, server)) {
            return;
        }
        Tomulo::GameObject* object = ownPlayerObject();
        if (object == nullptr) {
            return;
        }
        // Inputs up to inputAck are in the server's state (or were lost and never will be).
        while (!pendingInputs.empty() && pendingInputs.front().sequence <= inputAck) {
            pendingInputs.pop_front();
        }
        // Rewind to the server's state and replay what it hasn't applied yet.
        Tomulo::Transform replayed = server;
        float stepSeconds = static_cast<float>(simulation->getStepSeconds());
        for (const PendingInput& pending : pendingInputs) {
            Tomulo::World::applyInput(replayed, pending.input, stepSeconds);
        }
        glm::vec3 error = predicted.position - replayed.position;
        double distance = glm::length(error);
        bool snap = distance > SnapDistance || glm::length(correctionOffset + error) > SnapDistance;
        // Small errors: keep showing the old position and let the offset fade (predictStep).
        // Big ones (e.g. teleport): jump.
        correctionOffset = snap ? glm::vec3(0.0f) : correctionOffset + error;
        predictionSecond.record(distance, snap);
        predictionTotal.record(distance, snap);
        predicted = replayed;
        object->transform = predicted;
        object->transform.position += correctionOffset;
        if (snap) {
            object->snap();
        }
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
        Tomulo::GameObject* player = ownPlayerObject();
        if (player == nullptr) {
            return;
        }
        // Our player moves in simulation steps; follow its interpolated position for smoothness.
        glm::vec3 position = glm::mix(player->previous.position, player->transform.position, simulation->interpolationAlpha());
        if (cameraMode == CameraMode::FirstPerson) {
            camera->setPosition(position + glm::vec3(0.0f, Tomulo::World::PlayerEyeHeight, 0.0f));
            return;
        }
        glm::vec3 target = position + glm::vec3(0.0f, 1.3f, 0.0f);
        if (!followCameraPlaced) {
            // Start behind and above the player, looking towards -Z where the world objects are.
            camera->setPosition(target + glm::vec3(0.0f, 2.5f, 6.5f));
            camera->lookAt(target);
            followCameraPlaced = true;
        }
        // Orbit at a fixed distance; the mouse (right button held) turns the camera around the player.
        camera->setPosition(target - camera->getFront() * followDistance);
    }

    void Application::handleBuildKeys() {
        double scroll = cameraController->takeScroll();
        if (cameraController->keyPressed(GLFW_KEY_B)) {
            buildMode = !buildMode;
            if (buildMode) {
                std::cout << "Build mode: left click places, right click or Delete removes, R / wheel rotates, 1-"
                          << Tomulo::Building::palette().size() << " choose, middle mouse button looks around, B leaves." << std::endl;
            } else {
                hideGhost();
                setHovered(0);
                std::cout << "Build mode off" << std::endl;
            }
            updateTitle();
        }
        if (!buildMode) {
            // The wheel zooms the third person camera.
            followDistance = std::clamp(followDistance - static_cast<float>(scroll) * 0.75f, 2.5f, 15.0f);
            return;
        }
        const auto& palette = Tomulo::Building::palette();
        bool changed = false;
        for (size_t i = 0; i < palette.size() && i < 9; i++) {
            if (cameraController->keyPressed(GLFW_KEY_1 + static_cast<int>(i)) && paletteIndex != i) {
                paletteIndex = i;
                changed = true;
            }
        }
        if (cameraController->keyPressed(GLFW_KEY_R)) {
            bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
            buildYaw += shift ? -45.0f : 45.0f;
            changed = true;
        }
        if (scroll != 0.0) {
            buildYaw += static_cast<float>(std::round(scroll)) * Tomulo::Building::RotationStep;
            changed = true;
        }
        if (changed) {
            buildYaw = Tomulo::Building::snapYaw(buildYaw);
            updateTitle();
        }
    }

    bool Application::cursorRay(glm::vec3& origin, glm::vec3& direction) {
        GLFWwindow* window = renderer->getWindow();
        int width = 0, height = 0;
        glfwGetWindowSize(window, &width, &height);
        if (width <= 0 || height <= 0) {
            return false;
        }
        double x = width * 0.5, y = height * 0.5;
        // While looking around the cursor is hidden: aim with the middle of the screen.
        if (!cameraController->isLooking()) {
            glfwGetCursorPos(window, &x, &y);
            if (x < 0.0 || y < 0.0 || x >= width || y >= height) {
                return false;
            }
        }
        float ndcX = static_cast<float>(2.0 * x / width - 1.0);
        float ndcY = static_cast<float>(1.0 - 2.0 * y / height);
        float tanHalf = std::tan(glm::radians(camera->getFov()) * 0.5f);
        float aspect = static_cast<float>(width) / static_cast<float>(height);
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        origin = camera->getPosition();
        direction = glm::normalize(front + right * (ndcX * tanHalf * aspect) + up * (ndcY * tanHalf));
        return true;
    }

    void Application::updateBuildMode() {
        // Read the buttons every frame, so a click from before build mode doesn't count later.
        bool placePressed = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        bool removePressed = cameraController->mousePressed(GLFW_MOUSE_BUTTON_RIGHT);
        removePressed = cameraController->keyPressed(GLFW_KEY_DELETE) || removePressed;
        if (!buildMode) {
            return;
        }
        const Tomulo::Building::Asset& asset = Tomulo::Building::palette()[paletteIndex];
        glm::vec3 origin, direction;
        Tomulo::Building::RayHit hit;
        bool hasHit = cursorRay(origin, direction) && Tomulo::Building::raycast(*scene, origin, direction, Tomulo::Building::MaxReach, hit, ghostSceneId);
        setHovered(hasHit ? hit.sceneId : 0);

        glm::vec3 position;
        if (!hasHit || !Tomulo::Building::placementFor(hit, asset, buildYaw, position)) {
            hideGhost();
        } else {
            // The server decides, but checking here too shows a red preview where it would say no.
            ghostValid = placed.canPlace(asset.id, position, buildYaw) == Tomulo::Building::Result::Ok;
            ghostPosition = position;
            Tomulo::GameObject* ghost = ghostSceneId != 0 ? scene->findById(ghostSceneId) : nullptr;
            if (ghost == nullptr) {
                ghost = &scene->addObject("build:preview", nullptr, nullptr);
                ghostSceneId = ghost->id;
            }
            Tomulo::Assets* assets = renderer->getAssets();
            ghost->modelName = asset.model;
            ghost->model = resolveModel(asset.model);
            ghost->material = assets->loadMaterial(ghostValid ? GhostValidMaterial : GhostInvalidMaterial);
            ghost->transform = Tomulo::Building::transformFor(asset, position, buildYaw);
            // A little bigger, so it doesn't flicker against what it touches.
            ghost->transform.scale *= 1.02f;
            ghost->snap();
            ghost->visible = true;
        }

        if (cameraController->isLooking()) {
            return;
        }
        if (placePressed && ghostSceneId != 0 && ghostValid) {
            Tomulo::GameObject* ghost = scene->findById(ghostSceneId);
            if (ghost != nullptr && ghost->visible) {
                requestPlace(asset.id, ghostPosition, buildYaw);
            }
        }
        if (removePressed && hoveredId != 0) {
            requestRemove(hoveredId);
        }
    }

    void Application::requestPlace(const std::string& asset, const glm::vec3& position, float yaw) {
        if (net) {
            net->sendPlace(asset, position, yaw);
            return;
        }
        Tomulo::Building::PlacedObject object;
        Tomulo::Building::Result result = placed.place(*scene, asset, position, yaw, config.playerName, &object);
        if (result != Tomulo::Building::Result::Ok) {
            std::cout << "Can't place " << asset << ": " << Tomulo::Building::resultText(result) << std::endl;
            return;
        }
        Tomulo::GameObject* sceneObject = scene->findById(object.sceneId);
        if (sceneObject != nullptr) {
            bindRenderResources(*sceneObject);
        }
        std::cout << "Placed " << asset << " (object " << object.id << "), " << placed.getObjects().size() << " placed" << std::endl;
        saveOfflineWorld();
    }

    void Application::requestRemove(uint32_t id) {
        if (net) {
            net->sendRemove(id);
            return;
        }
        if (id == hoveredId) {
            setHovered(0);
        }
        if (placed.remove(*scene, id)) {
            std::cout << "Removed object " << id << ", " << placed.getObjects().size() << " placed" << std::endl;
            saveOfflineWorld();
        }
    }

    void Application::saveOfflineWorld() {
        if (net || config.worldPath.empty()) {
            return;
        }
        std::string error;
        if (placed.save(config.worldPath, error)) {
            placed.clearDirty();
        } else {
            std::cout << "Saving the world failed: " << error << std::endl;
        }
    }

    void Application::setHovered(uint32_t sceneId) {
        // Only placed objects can be removed, so only they get highlighted.
        const Tomulo::Building::PlacedObject* object = sceneId != 0 ? placed.findBySceneId(sceneId) : nullptr;
        uint32_t newSceneId = object != nullptr ? object->sceneId : 0;
        if (newSceneId == hoveredSceneId) {
            return;
        }
        if (Tomulo::GameObject* previous = hoveredSceneId != 0 ? scene->findById(hoveredSceneId) : nullptr) {
            previous->material = hoveredMaterial;
        }
        hoveredSceneId = newSceneId;
        hoveredId = object != nullptr ? object->id : 0;
        hoveredMaterial = nullptr;
        if (Tomulo::GameObject* current = newSceneId != 0 ? scene->findById(newSceneId) : nullptr) {
            hoveredMaterial = current->material;
            current->material = renderer->getAssets()->loadMaterial(TargetMaterial);
        }
    }

    void Application::hideGhost() {
        if (Tomulo::GameObject* ghost = ghostSceneId != 0 ? scene->findById(ghostSceneId) : nullptr) {
            ghost->visible = false;
        }
        ghostValid = false;
    }

    void Application::updateDemoBuild(double frameSeconds) {
        // A fixed script for tests: each action casts a ray straight down at (x, z) and places the
        // asset there (on top of whatever is hit) or removes the placed object hit.
        struct Action {
            bool remove;
            float x, z;
            size_t asset;
            float yaw;
        };
        // A row between the spawn points and the built-in objects: a stack of three, a cube, a pillar,
        // a crate that gets removed again and a turned crate.
        static const Action actions[] = {
            {false, -6.0f, 0.5f, 0, 0.0f},
            {false, -6.0f, 0.5f, 0, 15.0f},
            {false, -4.5f, 0.5f, 1, 45.0f},
            {false, -1.5f, 0.5f, 2, 0.0f},
            {false, 1.5f, 0.5f, 0, 0.0f},
            {true, 1.5f, 0.5f, 0, 0.0f},
            {false, 3.5f, 0.5f, 0, 30.0f},
            {false, -6.0f, 0.5f, 1, 0.0f},
        };
        const size_t count = sizeof(actions) / sizeof(actions[0]);
        demoBuildTime += frameSeconds;
        // Start after a moment and leave time between actions for the server's answer.
        if (demoBuildStep >= count || demoBuildTime < 1.5 + 0.75 * static_cast<double>(demoBuildStep)) {
            return;
        }
        const Action& action = actions[demoBuildStep++];
        Tomulo::Building::RayHit hit;
        if (!Tomulo::Building::raycast(*scene, glm::vec3(action.x, 30.0f, action.z), glm::vec3(0.0f, -1.0f, 0.0f), 60.0f, hit, ghostSceneId)) {
            return;
        }
        if (action.remove) {
            const Tomulo::Building::PlacedObject* object = placed.findBySceneId(hit.sceneId);
            if (object != nullptr) {
                std::cout << "Demo build: removing object " << object->id << std::endl;
                requestRemove(object->id);
            }
        } else {
            const Tomulo::Building::Asset& asset = Tomulo::Building::palette()[action.asset];
            glm::vec3 position;
            if (Tomulo::Building::placementFor(hit, asset, action.yaw, position)) {
                std::cout << "Demo build: placing " << asset.id << " at (" << position.x << ", " << position.y << ", " << position.z << ")" << std::endl;
                requestPlace(asset.id, position, action.yaw);
            }
        }
        if (demoBuildStep == count) {
            std::cout << "Demo build: done" << std::endl;
        }
    }

    void Application::updateTitle() {
        std::string title = baseTitle;
        if (buildMode) {
            const auto& palette = Tomulo::Building::palette();
            std::ostringstream text;
            text << baseTitle << " | BUILD: " << palette[paletteIndex].displayName << ", " << static_cast<int>(buildYaw) << " deg |";
            for (size_t i = 0; i < palette.size(); i++) {
                text << " " << (i + 1) << " " << palette[i].displayName;
            }
            text << " | LMB place, RMB/Del remove, R/wheel rotate";
            title = text.str();
        }
        glfwSetWindowTitle(renderer->getWindow(), title.c_str());
    }

    void Application::printStats(double seconds, uint32_t frames, uint64_t steps, uint64_t dropped) {
        std::ostringstream line;
        line << std::fixed << std::setprecision(1)
             << "sim " << steps / seconds << " Hz (target " << simulation->getTickRate() << ", dropped " << dropped << ")"
             << ", render " << frames / seconds << " fps"
             << ", frame " << 1000.0 * seconds / frames << " ms";
        if (net) {
            line << ", net " << net->takeSnapshotCount() / seconds << " snapshots/s, rtt " << net->getRoundTripMs() << " ms";
            if (net->getSimulatedLatencyMs() > 0.0) {
                line << " (+" << net->getSimulatedLatencyMs() << " simulated)";
            }
            line << ", players:";
            for (const auto& entry : net->getEntities()) {
                Tomulo::Transform transform;
                bool own = entry.first == net->getPlayerId();
                Tomulo::GameObject* object = own ? ownPlayerObject() : nullptr;
                if (object != nullptr) {
                    transform = object->transform;
                } else {
                    net->sample(entry.first, transform);
                }
                line << " " << entry.second.name << (own ? "*" : "")
                     << "(" << transform.position.x << ", " << transform.position.z << ")";
            }
            if (predicting) {
                // How far the prediction runs ahead of the server, and how wrong it was.
                line << ", prediction: ahead " << pendingInputs.size() << " ticks (" << 1000.0 * pendingInputs.size() * simulation->getStepSeconds() << " ms)"
                     << ", error avg " << (predictionSecond.reconciles > 0 ? 1000.0 * predictionSecond.errorSum / predictionSecond.reconciles : 0.0)
                     << " max " << 1000.0 * predictionSecond.errorMax << " mm, corrections " << predictionSecond.corrections;
            }
        }
        line << ", placed objects " << placed.getObjects().size();
        std::cout << line.str() << std::endl;
    }
}

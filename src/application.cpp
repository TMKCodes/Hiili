#include "application.hpp"
#include "Renderer/primitives.hpp"

#include <cmath>
#include <sstream>

namespace Tomulo {
    static const char* GhostValidMaterial = "textures/build_valid.png";
    static const char* GhostInvalidMaterial = "textures/build_invalid.png";
    static const char* TargetMaterial = "textures/build_target.png";
    static const char* HudSlotMaterial = "textures/hud_slot.png";
    static const char* HudSelectedMaterial = "textures/hud_selected.png";
    static const char* ItemsMaterial = "textures/items.png";
    static const char* HudQuadModel = "primitive:hud_quad";
    static const char* HandModel = "primitive:hand";
    static const char* HammerModel = "primitive:hammer";

    // Euler angles (degrees, Transform order: yaw Y, then pitch X, then roll Z) of a rotation matrix.
    static glm::vec3 eulerYXZ(const glm::mat3& m) {
        // m = Ry(yaw) * Rx(pitch) * Rz(roll); glm indexes [column][row].
        float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
        float yaw = std::atan2(m[2][0], m[2][2]);
        float roll = std::atan2(m[0][1], m[1][1]);
        return glm::degrees(glm::vec3(pitch, yaw, roll));
    }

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
        createHud();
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
        if (name == HudQuadModel || name == HandModel || name == HammerModel) {
            // Generated meshes are cached by name, so this builds each one once.
            if (name == HudQuadModel) {
                Tomulo::Primitives::flatQuad(vertices, indices);
            } else if (name == HandModel) {
                Tomulo::Primitives::hand(vertices, indices);
            } else {
                Tomulo::Primitives::hammer(vertices, indices);
            }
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
            std::cout << "Third person camera. WASD: move, hold right mouse button: look around, Ctrl + wheel: zoom, V: first/third person, F: fly camera." << std::endl;
        } else {
            std::cout << "Fly camera. WASD/Space/Ctrl: move, hold right mouse button: look around." << std::endl;
        }
        std::cout << "Hotbar: 1-" << hotbar.size() << " or wheel select (";
        for (size_t i = 0; i < hotbar.size(); i++) {
            std::cout << (i > 0 ? ", " : "") << (i + 1) << " " << hotbar.slot(i).displayName;
        }
        std::cout << "). Left click: place / use, right click: pick up (hand) or knock down (hammer), X/Delete: remove, R / Shift+R: rotate 15 deg." << std::endl;
        updateTitle();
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
            handleHotbarKeys();
            bool following = net && cameraMode != CameraMode::Fly;

            // The camera is local view state, not part of the shared world, so it updates every frame
            // with the real frame time: lowest input latency and smooth mouse look at any refresh rate.
            // The cap avoids a big jump after a stall, e.g. while the window is resized.
            // Holding the right button looks around; a short right click is an item action (updateInteraction).
            cameraController->update(*camera, static_cast<float>(std::min(frameSeconds, 0.1)), !following);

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
            updateInteraction();
            updateHud(frameSeconds);
            renderer->drawFrame(*camera, *scene, simulation->interpolationAlpha());

            statsFrames++;
            double statsSeconds = std::chrono::duration<double>(currentTime - statsStart).count();
            if (statsSeconds >= 1.0) {
                if (net) {
                    net->takeInterpolationStats(interpolationSamplesSecond, interpolationHoldsSecond);
                    interpolationSamplesTotal += interpolationSamplesSecond;
                    interpolationHoldsTotal += interpolationHoldsSecond;
                }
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
        if (interpolationSamplesTotal > 0) {
            std::cout << "Interpolation summary: " << interpolationSamplesTotal << " samples of other players, " << interpolationHoldsTotal
                      << " held for lack of a newer snapshot" << std::endl;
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

    void Application::handleHotbarKeys() {
        double scroll = cameraController->takeScroll();
        bool control = cameraController->keyDown(GLFW_KEY_LEFT_CONTROL) || cameraController->keyDown(GLFW_KEY_RIGHT_CONTROL);
        bool changed = false;
        if (control) {
            // Ctrl + wheel zooms the third person camera.
            followDistance = std::clamp(followDistance - static_cast<float>(scroll) * 0.75f, 2.5f, 15.0f);
        } else if (std::round(scroll) != 0.0) {
            // Wheel up selects the previous slot, down the next one.
            changed = hotbar.cycle(-static_cast<int>(std::round(scroll))) || changed;
        }
        for (size_t i = 0; i < hotbar.size() && i < Tomulo::Items::Hotbar::MaxSlots; i++) {
            if (cameraController->keyPressed(GLFW_KEY_1 + static_cast<int>(i))) {
                changed = hotbar.select(i) || changed;
            }
        }
        if (cameraController->keyPressed(GLFW_KEY_R)) {
            bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
            placeYaw = Tomulo::Building::snapYaw(placeYaw + (shift ? -1.0f : 1.0f) * Tomulo::Building::RotationStep);
            changed = true;
        }
        if (changed) {
            updateTitle();
        }
    }

    bool Application::aimRay(glm::vec3& origin, glm::vec3& direction) {
        int width = 0, height = 0;
        glfwGetWindowSize(renderer->getWindow(), &width, &height);
        double x = width * 0.5, y = height * 0.5;
        if (config.demoBuild) {
            // The demo script never uses the mouse, so tests don't depend on where it happens to
            // be: it aims a little above the middle, past its own player in third person.
            y = height * 0.4;
        } else if (!cameraController->isLooking()) {
            // While looking around the cursor is hidden: aim with the middle of the screen.
            glfwGetCursorPos(renderer->getWindow(), &x, &y);
        }
        return rayThrough(x, y, origin, direction);
    }

    bool Application::rayThrough(double x, double y, glm::vec3& origin, glm::vec3& direction) {
        int width = 0, height = 0;
        glfwGetWindowSize(renderer->getWindow(), &width, &height);
        if (width <= 0 || height <= 0 || x < 0.0 || y < 0.0 || x >= width || y >= height) {
            return false;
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

    void Application::updateInteraction() {
        // Read the inputs every frame, so nothing pressed earlier counts later.
        bool leftPressed = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        double clickX = 0.0, clickY = 0.0;
        bool rightClicked = cameraController->takeLookClick(clickX, clickY);
        bool removeKey = cameraController->keyPressed(GLFW_KEY_X);
        removeKey = cameraController->keyPressed(GLFW_KEY_DELETE) || removeKey;
        const Tomulo::Items::Item& item = hotbar.selected();

        glm::vec3 origin, direction;
        Tomulo::Building::RayHit hit;
        bool aiming = aimRay(origin, direction);
        bool hasHit = aiming && Tomulo::Building::raycast(*scene, origin, direction, Tomulo::Building::MaxReach, hit, ghostSceneId);
        // Items that remove highlight what they would remove.
        bool removes = Tomulo::Items::removesWithLeftClick(item) || Tomulo::Items::removesWithRightClick(item);
        setHovered(hasHit && removes ? hit.sceneId : 0);

        const Tomulo::Building::Asset* asset = item.kind == Tomulo::Items::Kind::Placeable ? Tomulo::Building::findAsset(item.asset) : nullptr;
        glm::vec3 position;
        if (asset == nullptr || !hasHit || !Tomulo::Building::placementFor(hit, *asset, placeYaw, position)) {
            hideGhost();
        } else {
            // The server decides, but checking here too shows a red preview where it would say no.
            ghostValid = placed.canPlace(asset->id, position, placeYaw) == Tomulo::Building::Result::Ok;
            ghostPosition = position;
            Tomulo::GameObject* ghost = ghostSceneId != 0 ? scene->findById(ghostSceneId) : nullptr;
            if (ghost == nullptr) {
                ghost = &scene->addObject("preview", nullptr, nullptr);
                ghost->solid = false;
                ghostSceneId = ghost->id;
            }
            Tomulo::Assets* assets = renderer->getAssets();
            ghost->modelName = asset->model;
            ghost->model = resolveModel(asset->model);
            ghost->material = assets->loadMaterial(ghostValid ? GhostValidMaterial : GhostInvalidMaterial);
            ghost->transform = Tomulo::Building::transformFor(*asset, position, placeYaw);
            // A little bigger, so it doesn't flicker against what it touches.
            ghost->transform.scale *= 1.02f;
            ghost->snap();
            ghost->visible = true;
        }

        if (leftPressed && aiming && !cameraController->isLooking()) {
            useItem(origin, direction, false);
        }
        if (rightClicked) {
            glm::vec3 clickOrigin, clickDirection;
            if (config.demoBuild ? aimRay(clickOrigin, clickDirection) : rayThrough(clickX, clickY, clickOrigin, clickDirection)) {
                useItem(clickOrigin, clickDirection, true);
            }
        }
        if (removeKey && hasHit) {
            // Removes with any item in hand.
            if (const Tomulo::Building::PlacedObject* object = placed.findBySceneId(hit.sceneId)) {
                requestRemove(object->id);
            }
        }
    }

    void Application::useItem(const glm::vec3& origin, const glm::vec3& direction, bool secondary) {
        const Tomulo::Items::Item& item = hotbar.selected();
        Tomulo::Building::RayHit hit;
        if (!Tomulo::Building::raycast(*scene, origin, direction, Tomulo::Building::MaxReach, hit, ghostSceneId)) {
            return;
        }
        bool removes = secondary ? Tomulo::Items::removesWithRightClick(item) : Tomulo::Items::removesWithLeftClick(item);
        if (removes) {
            if (const Tomulo::Building::PlacedObject* object = placed.findBySceneId(hit.sceneId)) {
                requestRemove(object->id);
            }
            return;
        }
        const Tomulo::Building::Asset* asset = item.kind == Tomulo::Items::Kind::Placeable ? Tomulo::Building::findAsset(item.asset) : nullptr;
        glm::vec3 position;
        if (!secondary && asset != nullptr && Tomulo::Building::placementFor(hit, *asset, placeYaw, position)) {
            if (placed.canPlace(asset->id, position, placeYaw) == Tomulo::Building::Result::Ok) {
                requestPlace(asset->id, position, placeYaw);
            }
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
        // A fixed script for tests that plays like a player: select a hotbar slot, set the rotation,
        // then use the item on what a ray straight down at (x, z) hits (placing on top of it, or
        // knocking it down with the hammer). Movement and camera keep working meanwhile.
        struct Action {
            size_t slot;
            float x, z;
            float yaw;
        };
        // Hotbar: 1 hand, 2 crate, 3 tomulo cube, 4 pillar, 5 hammer. A row between the spawn
        // points and the built-in objects: a stack of three, a cube, a pillar, a crate that the
        // hammer knocks down again and a turned crate.
        static const Action actions[] = {
            {1, -6.0f, 0.5f, 0.0f},
            {1, -6.0f, 0.5f, 15.0f},
            {2, -4.5f, 0.5f, 45.0f},
            {3, -1.5f, 0.5f, 0.0f},
            {1, 1.5f, 0.5f, 0.0f},
            {4, 1.5f, 0.5f, 0.0f},
            {1, 3.5f, 0.5f, 30.0f},
            {2, -6.0f, 0.5f, 0.0f},
        };
        const size_t count = sizeof(actions) / sizeof(actions[0]);
        demoBuildTime += frameSeconds;
        // Start after a moment and leave time between actions for the server's answer.
        if (demoBuildStep >= count || demoBuildTime < 1.5 + 0.75 * static_cast<double>(demoBuildStep)) {
            return;
        }
        const Action& action = actions[demoBuildStep++];
        hotbar.select(action.slot);
        placeYaw = action.yaw;
        updateTitle();
        const Tomulo::Items::Item& item = hotbar.selected();
        std::cout << "Demo build: slot " << (action.slot + 1) << " (" << item.displayName << ") at (" << action.x << ", " << action.z << "), "
                  << action.yaw << " deg" << std::endl;
        useItem(glm::vec3(action.x, 30.0f, action.z), glm::vec3(0.0f, -1.0f, 0.0f), false);
        if (demoBuildStep == count) {
            // Hold a crate afterwards, so the preview shows where the screen middle aims.
            hotbar.select(1);
            placeYaw = 0.0f;
            updateTitle();
            std::cout << "Demo build: done" << std::endl;
        }
    }

    void Application::itemVisual(const Tomulo::Items::Item& item, std::string& model, std::string& material, glm::vec3& fitScale) {
        if (item.kind == Tomulo::Items::Kind::Placeable) {
            if (const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(item.asset)) {
                // The unit cube model scaled to the asset's size, the longest side fitted to 1 and a
                // little smaller, since a turned box is wider than its side.
                model = asset->model;
                material = asset->material;
                fitScale = 0.72f * asset->size / std::max({asset->size.x, asset->size.y, asset->size.z});
                return;
            }
        }
        // The hand and hammer models are about 0.36 units tall.
        model = item.kind == Tomulo::Items::Kind::Hammer ? HammerModel : HandModel;
        material = ItemsMaterial;
        fitScale = glm::vec3(1.0f / 0.36f);
    }

    void Application::createHud() {
        for (size_t i = 0; i < hotbar.size(); i++) {
            HudSlot slot;
            Tomulo::GameObject& frame = scene->addObject("hud:slot", nullptr, nullptr);
            frame.modelName = HudQuadModel;
            frame.materialName = HudSlotMaterial;
            frame.solid = false;
            bindRenderResources(frame);
            slot.frameId = frame.id;
            std::string model, material;
            itemVisual(hotbar.slot(i), model, material, slot.iconScale);
            Tomulo::GameObject& icon = scene->addObject("hud:" + hotbar.slot(i).id, nullptr, nullptr);
            icon.modelName = model;
            icon.materialName = material;
            icon.solid = false;
            bindRenderResources(icon);
            slot.iconId = icon.id;
            hudSlots.push_back(slot);
        }
    }

    void Application::updateHud(double frameSeconds) {
        hudTime += frameSeconds;
        int width = 0, height = 0;
        glfwGetWindowSize(renderer->getWindow(), &width, &height);
        if (width <= 0 || height <= 0) {
            return;
        }
        // A row of slots along the bottom of the screen, a little in front of the camera (just past
        // the near plane, so world objects rarely get in between).
        const float distance = 0.2f;
        float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
        float slotSize = 2.0f * halfHeight * 0.085f;
        float gap = slotSize * 0.12f;
        float total = static_cast<float>(hudSlots.size()) * (slotSize + gap) - gap;
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        // Local +Z of the HUD objects points back at the camera.
        glm::mat3 facing(right, up, -front);
        glm::vec3 center = camera->getPosition() + front * distance + up * (-halfHeight + slotSize * 0.5f + 2.0f * halfHeight * 0.03f);
        for (size_t i = 0; i < hudSlots.size(); i++) {
            bool selected = i == hotbar.getSelectedIndex();
            glm::vec3 slotCenter = center + right * (-total * 0.5f + slotSize * 0.5f + static_cast<float>(i) * (slotSize + gap));
            if (Tomulo::GameObject* frame = scene->findById(hudSlots[i].frameId)) {
                frame->transform = Tomulo::Transform(slotCenter, eulerYXZ(facing), glm::vec3(slotSize, slotSize, 1.0f));
                frame->material = renderer->getAssets()->loadMaterial(selected ? HudSelectedMaterial : HudSlotMaterial);
                frame->snap();
            }
            if (Tomulo::GameObject* icon = scene->findById(hudSlots[i].iconId)) {
                // Seen from a little above and turned; the selected item is bigger and turns slowly.
                float spin = selected ? static_cast<float>(std::fmod(hudTime * 60.0, 360.0)) : 0.0f;
                glm::mat3 tilt = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(20.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
                glm::mat3 turn = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(35.0f + spin), glm::vec3(0.0f, 1.0f, 0.0f)));
                float fit = slotSize * (selected ? 0.8f : 0.66f);
                // In front of the frame: slid towards the camera along the line of sight, and
                // shrunk to match, so it stays centered on its slot on screen.
                float closer = (distance - slotSize * 0.7f) / distance;
                glm::vec3 eye = camera->getPosition();
                icon->transform = Tomulo::Transform(eye + (slotCenter - eye) * closer, eulerYXZ(facing * tilt * turn), hudSlots[i].iconScale * fit * closer);
                icon->snap();
            }
        }
    }

    void Application::updateTitle() {
        // No text rendering yet, so the window title names the selected item.
        std::ostringstream title;
        const Tomulo::Items::Item& item = hotbar.selected();
        title << baseTitle << " | " << (hotbar.getSelectedIndex() + 1) << ": " << item.displayName;
        if (item.kind == Tomulo::Items::Kind::Placeable) {
            title << ", " << static_cast<int>(placeYaw) << " deg";
        }
        glfwSetWindowTitle(renderer->getWindow(), title.str().c_str());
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
            line << ", interpolation holds " << interpolationHoldsSecond << "/" << interpolationSamplesSecond;
        }
        line << ", placed objects " << placed.getObjects().size();
        std::cout << line.str() << std::endl;
    }
}

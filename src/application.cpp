#include "application.hpp"
#include "Audio/audio.hpp"
#include "Renderer/primitives.hpp"

#include <cctype>
#include <cmath>
#include <fstream>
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
    static const char* ShovelModel = "primitive:shovel";
    static const char* PickaxeModel = "primitive:pickaxe";
    static const char* AxeModel = "primitive:axe";
    static const char* BucketModel = "primitive:bucket";
    static const char* FullBucketModel = "primitive:bucket_full";
    static const char* DrumstickModel = "primitive:drumstick";
    static const char* FeatherModel = "primitive:feather";
    static const char* SteakModel = "primitive:steak";
    static const char* LeatherModel = "primitive:leather";
    // The picture of what an animal dropped (Terrain::lootItem(kind) as an item kind).
    static const char* lootModel(int kind) {
        switch (kind - Tomulo::Terrain::lootItem(0)) {
            case 1: return FeatherModel;
            case 2: return SteakModel;
            case 3: return LeatherModel;
            default: return DrumstickModel;
        }
    }
    // The planks texture of a kind of wood (Terrain::woodItem(kind) as an item kind, or the number of the wood).
    static std::string woodTexture(uint8_t kind) {
        const int wood = kind >= Tomulo::Terrain::MaterialCount ? kind - Tomulo::Terrain::MaterialCount : kind;
        return std::string("textures/wood_") + Tomulo::Terrain::woodName(wood) + ".png";
    }
    // The material of every player: white, the parts are tinted with the colours of the character (see Primitives::playerPart).
    static const char* PlayerMaterial = "textures/player_base.png";
    static const char* PlayerPartModels[6] = {"primitive:player_head", "primitive:player_torso", "primitive:player_arm", "primitive:player_arm", "primitive:player_leg", "primitive:player_leg"};
    static const char* SkyModel = "primitive:sky";
    static const char* SkyMaterial = "textures/sky.png";
    static const char* RainModel = "primitive:rain";
    // The sky dome follows the camera; its radius stays inside the far plane.
    static const float SkyRadius = 450.0f;
    static const char* DigitsMaterial = "textures/hud_digits.png";
    // Cells of textures/hud_digits.png: 0-9, then "L", then blank.
    static const int DigitCells = 12;
    // textures/hud_font.png: one cell per character, in this order (tools/generate_terrain_textures.py).
    static const char* FontMaterial = "textures/hud_font.png";
    // The same font with a transparent background and an outline, for names above players.
    static const char* NameFontMaterial = "textures/hud_font_name.png";
    static const std::string HudFontChars = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~" "\xC5\xC4\xD6\xE5\xE4\xF6";
    static const size_t HudMessageGlyphs = 64;
    static const size_t HudBagGlyphs = 64;
    static const size_t HudVitalsGlyphs = 40;
    static const size_t HudCoordGlyphs = 48;
    // Chat: lines kept on screen, characters per line (longer messages wrap), and seconds a line stays.
    static const size_t ChatLineCount = 8;
    static const size_t ChatLineGlyphs = 56;
    static const double ChatLineSeconds = 14.0;

    // ObjectAdded during the first second is the saved world arriving, not someone building.
    static double buildSoundsAt = 1.0e30;

    // centered: our own body. The third-person camera sits metres back, which would make those faint.
    static void playSound(Tomulo::Sfx sfx, const glm::vec3& position, bool centered, float volume, float pitch = 1.0f) {
        if (centered) {
            Tomulo::Audio::playUi(sfx, volume, pitch);
        } else {
            Tomulo::Audio::play(sfx, position, volume, pitch);
        }
    }

    // The terrain tool an item works with (shovel for anything else).
    static Tomulo::Terrain::Tool terrainTool(const Tomulo::Items::Item& item) {
        return item.kind == Tomulo::Items::Kind::Pickaxe ? Tomulo::Terrain::Tool::Pickaxe
             : item.kind == Tomulo::Items::Kind::Bucket ? Tomulo::Terrain::Tool::Bucket : Tomulo::Terrain::Tool::Shovel;
    }
    static Tomulo::Sfx digSound(uint8_t material) {
        if (material == Tomulo::Terrain::Clay) return Tomulo::Sfx::DigClay;
        if (material == Tomulo::Terrain::Rock || material >= Tomulo::Terrain::Gravel) return Tomulo::Sfx::DigRock;
        if (material == Tomulo::Terrain::Water) return Tomulo::Sfx::DigWater;
        return Tomulo::Sfx::DigSoil;
    }

    // Seconds on the wall clock (the day and night).
    static double unixSeconds() {
        return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    static constexpr double DayLengthSeconds = 1200.0;

    float Application::dayFraction() const {
        if (config.timeOfDay >= 0.0f) {
            return config.timeOfDay / 24.0f;
        }
        return static_cast<float>(std::fmod(unixSeconds(), DayLengthSeconds) / DayLengthSeconds);
    }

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
            baseTitle = "TerraForge";
            renderer = new Tomulo::Renderer(800, 600, baseTitle, false);
            if (!Tomulo::Audio::start()) {
                std::cout << "No audio device: the game will be silent." << std::endl;
            }
            // Optionally print extensions.
            renderer->printExtensions();
            camera = new Tomulo::Camera(glm::vec3(4.0f, 2.5f, 6.0f));
            camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
            cameraController = new Tomulo::CameraController(renderer->getWindow());
            scene = new Tomulo::Scene();
            // Who plays: given on the command line (--connect with a password, or for tests), else the login screen
            // asks. The game is always played on a server.
            if (!this->config.connectHost.empty() && (!this->config.password.empty() || config.demoInput)) {
                std::string error;
                std::string server = this->config.connectHost + ":" + std::to_string(this->config.connectPort);
                if (!connectToServer(server, this->config.playerName, this->config.password, this->config.registerAccount, error)) {
                    throw std::runtime_error(error);
                }
            } else {
                runLogin();
                if (quitRequested) {
                    return;
                }
            }
            // Keys pressed on the login screen (the letters of the name) are still "pressed" for the sticky keys: read them
            // once now, so they do nothing in the game (an I in the name opened the inventory).
            for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; key++) {
                cameraController->keyPressed(key);
            }
            for (int button = 0; button <= GLFW_MOUSE_BUTTON_LAST; button++) {
                cameraController->mousePressed(button);
            }
            cameraController->takeTypedText();
            cameraController->takeScroll();
            net->simulateNetwork(config.simLatencyMs, config.simJitterMs, config.simLossPercent);
            if (config.simLatencyMs > 0.0 || config.simJitterMs > 0.0 || config.simLossPercent > 0.0) {
                std::cout << "Simulating network: +" << config.simLatencyMs << " ms round trip, jitter " << config.simJitterMs
                          << " ms, loss " << config.simLossPercent << "%" << std::endl;
            }
            baseTitle = "TerraForge - " + this->config.playerName;
            createScene();
            // The client steps at the server's rate: one step = one input = one server tick.
            simulation = new Tomulo::Simulation(scene, net->getTickRate(), config.maxStepsPerFrame);
            simulation->setStepCallback([this](float deltaTime) {
                predictStep(deltaTime);
            });
        } catch (...) {
            cleanup();
            throw;
        }
    }

    Application::~Application() {
        cleanup();
    }

    void Application::cleanup() {
        if (bagDirty) {
            saveBag();
            bagDirty = false;
        }
        Tomulo::Audio::stop();
        if (net) {
            net->disconnect();
        }
        delete net;
        net = nullptr;
        delete simulation;
        simulation = nullptr;
        delete digEffects;
        digEffects = nullptr;
        delete chickenView;
        chickenView = nullptr;
        delete terrainView;
        terrainView = nullptr;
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
        // The terrain: generated from the server's seed (its changes arrive as edits).
        terrain.generate(net->getTerrainSeed());
        placed.setTerrain(&terrain);
        terrain.setTreeClock(glfwGetTime());
        // New trees do not grow within 8 m of anything players placed.
        terrain.setTreeBlocker([this](int32_t xMm, int32_t zMm) {
            const float x = static_cast<float>(xMm) * 0.001f;
            const float z = static_cast<float>(zMm) * 0.001f;
            for (const auto& entry : placed.getObjects()) {
                float dx = entry.second.position.x - x;
                float dz = entry.second.position.z - z;
                if (dx * dx + dz * dz < 64.0f) {
                    return true;
                }
            }
            return false;
        });
        terrainView = new Tomulo::TerrainView(renderer->getAssets(), scene);
        terrainView->create();
        digEffects = new Tomulo::DigEffects(renderer->getAssets(), scene);
        chickenView = new Tomulo::ChickenView(renderer->getAssets(), scene);
        {
            Tomulo::GameObject& sky = scene->addObject("sky", nullptr, nullptr);
            sky.modelName = SkyModel;
            sky.materialName = SkyMaterial;
            sky.solid = false;
            skyId = sky.id;
            // The rain: drops placed by the vertex shader around the camera (drawn with the transparent things).
            Tomulo::GameObject& rainObject = scene->addObject("rain", nullptr, nullptr);
            rainObject.modelName = RainModel;
            rainObject.materialName = SkyMaterial;
            rainObject.solid = false;
            rainObject.transparent = true;
            rainObject.visible = false;
            rainId = rainObject.id;
        }
        bindRenderResources();
        auto start = std::chrono::steady_clock::now();
        // The first view around the spawn area is built before the first frame; the rest streams
        // in as the camera moves.
        terrainView->rebuild(terrain, glm::vec3(0.0f, terrain.groundHeight(0.0f, 7.0f, 20.0f), 7.0f), -1.0);
        terrainView->resetStats();
        std::cout << std::fixed << std::setprecision(1) << "Terrain meshed: " << terrainView->loadedChunks() << " chunks around spawn in "
                  << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms" << std::endl;
        std::cout.unsetf(std::ios::floatfield);
        std::cout.precision(6);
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
        const std::string glyphPrefix = "primitive:glyph_";
        if (name.compare(0, glyphPrefix.size(), glyphPrefix) == 0) {
            int cells = static_cast<int>(HudFontChars.size());
            int cell = std::clamp(std::atoi(name.c_str() + glyphPrefix.size()), 0, cells - 1);
            Tomulo::Primitives::flatQuadCell(cell, cells, vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        const std::string digitPrefix = "primitive:digit_";
        if (name.compare(0, digitPrefix.size(), digitPrefix) == 0) {
            int cell = std::clamp(std::atoi(name.c_str() + digitPrefix.size()), 0, DigitCells - 1);
            Tomulo::Primitives::flatQuadCell(cell, DigitCells, vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        if (name == Tomulo::World::PlayerModel) {
            Tomulo::Primitives::humanoid(vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        for (int part = 0; part < 4; part++) {
            // One mesh per kind of part, shared by the arms and by the legs.
            // A part is named "primitive:player_head#<look code>": the character it is made for.
            const std::string partName = PlayerPartModels[part == 3 ? 4 : part];
            if (name.compare(0, partName.size(), partName) == 0 && (name.size() == partName.size() || name[partName.size()] == '#')) {
                Tomulo::Appearance::Look look = Tomulo::Appearance::defaultLook(0);
                if (name.size() > partName.size() + 1) {
                    look = Tomulo::Appearance::unpack(static_cast<uint32_t>(std::strtoul(name.c_str() + partName.size() + 1, nullptr, 16)));
                    if (!Tomulo::Appearance::valid(look)) {
                        look = Tomulo::Appearance::defaultLook(0);
                    }
                }
                Tomulo::Primitives::playerPart(static_cast<Tomulo::Primitives::PlayerPart>(part == 3 ? 3 : part), look, vertices, indices);
                return assets->createModel(name, vertices, indices);
            }
        }
        if (name == RainModel) {
            Tomulo::Primitives::rainDrops(vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        if (name == SkyModel) {
            Tomulo::Primitives::skyDome(vertices, indices);
            return assets->createModel(name, vertices, indices);
        }
        if (name == HudQuadModel || name == HandModel || name == HammerModel || name == ShovelModel || name == PickaxeModel || name == AxeModel
            || name == BucketModel || name == FullBucketModel || name == DrumstickModel || name == FeatherModel || name == SteakModel || name == LeatherModel) {
            // Generated meshes are cached by name, so this builds each one once.
            if (name == HudQuadModel) {
                Tomulo::Primitives::flatQuad(vertices, indices);
            } else if (name == HandModel) {
                Tomulo::Primitives::hand(vertices, indices);
            } else if (name == HammerModel) {
                Tomulo::Primitives::hammer(vertices, indices);
            } else if (name == AxeModel) {
                Tomulo::Primitives::axe(vertices, indices);
            } else if (name == ShovelModel) {
                Tomulo::Primitives::shovel(vertices, indices);
            } else if (name == DrumstickModel) {
                Tomulo::Primitives::drumstick(vertices, indices);
            } else if (name == FeatherModel) {
                Tomulo::Primitives::feather(vertices, indices);
            } else if (name == SteakModel) {
                Tomulo::Primitives::steak(vertices, indices);
            } else if (name == LeatherModel) {
                Tomulo::Primitives::leather(vertices, indices);
            } else if (name == BucketModel || name == FullBucketModel) {
                Tomulo::Primitives::bucket(vertices, indices, name == FullBucketModel);
            } else {
                Tomulo::Primitives::pickaxe(vertices, indices);
            }
            return assets->createModel(name, vertices, indices);
        }
        return assets->loadModel(name);
    }

    bool Application::connectToServer(const std::string& server, const std::string& name, const std::string& password, bool registerAccount, std::string& error) {
        std::string host;
        uint16_t port = Tomulo::Net::DefaultPort;
        if (!Tomulo::Net::parseHostPort(server, host, port) || host.empty()) {
            error = "Bad server address";
            return false;
        }
        std::string playerName = Tomulo::Net::sanitizeName(name);
        Tomulo::NetClient* client = new Tomulo::NetClient();
        try {
            client->connect(host, port, playerName, password, registerAccount);
        } catch (const std::exception& e) {
            delete client;
            error = e.what();
            return false;
        }
        net = client;
        config.connectHost = host;
        config.connectPort = port;
        config.playerName = playerName;
        return true;
    }

    void Application::run() {
        if (quitRequested) {
            return;
        }
        using Clock = std::chrono::steady_clock;
        auto lastTime = Clock::now();
        auto statsStart = lastTime;
        uint32_t statsFrames = 0;
        uint64_t statsTick = simulation->getTick();
        uint64_t statsDropped = simulation->getDroppedSteps();
        std::cout << "Third person camera. WASD: move, hold right mouse button: look around, Ctrl + wheel: zoom, V: first/third person, M: mute." << std::endl;
        buildSoundsAt = glfwGetTime() + 1.0;
        std::cout << "Hotbar: 1-" << hotbar.size() << " or wheel select, I: inventory (";
        for (size_t i = 0; i < hotbar.size(); i++) {
            std::cout << (i > 0 ? ", " : "") << (i + 1) << " " << hotbar.slot(i).displayName;
        }
        std::cout << "). Left click: place / use, right click: pick up (hand) or knock down (hammer), X/Delete: remove, R / T / Y (Shift: back): turn / pitch / roll 15 deg, Backspace: reset rotation." << std::endl;
        std::cout << "Shovel: hold left button to dig soil and clay, Pickaxe: hold left button to break rock (or anything). Bucket: hold left button to scoop water. Put a stack of material on the hotbar (move it there in the inventory, I) and select it: left click (hold to keep going) puts some down, right click (or hold the right button still) dumps a pile, Z / C make the G pile smaller / larger. You carry up to "
                  << Tomulo::Terrain::unitsToLiters(Tomulo::Terrain::CarryCapacity) << " liters." << std::endl;
        updateTitle();
        while(!renderer->shouldClose()) {
            glfwPollEvents();

            auto currentTime = Clock::now();
            double frameSeconds = std::chrono::duration<double>(currentTime - lastTime).count();
            lastTime = currentTime;

            net->service();
            if (!net->isConnected()) {
                // The game is played on the server: without it there is nothing to do.
                std::cout << "Lost the connection (" << net->getDisconnectReason() << "), closing." << std::endl;
                break;
            }
            // Before the simulation steps, so they continue from the corrected prediction.
            processWorldEvents();
            reconcile();
            handleChatKeys();
            // V: first/third person.
            if (cameraController->keyPressed(GLFW_KEY_V)) {
                cameraMode = cameraMode == CameraMode::ThirdPerson ? CameraMode::FirstPerson : CameraMode::ThirdPerson;
                std::cout << (cameraMode == CameraMode::FirstPerson ? "Camera: first person" : "Camera: third person") << std::endl;
            }
            if (cameraController->keyPressed(GLFW_KEY_M)) {
                Tomulo::Audio::setMuted(!Tomulo::Audio::muted());
                showMessage(Tomulo::Audio::muted() ? "Sound off" : "Sound on");
            }
            if (!chatOpen) {
                handleMenuKeys();
            }
            if (!chatOpen && !menuOpen) {
                handleHotbarKeys();
            }

            // The camera is local view state, not part of the shared world, so it updates every frame
            // with the real frame time: lowest input latency and smooth mouse look at any refresh rate.
            // The cap avoids a big jump after a stall, e.g. while the window is resized.
            // Holding the right button looks around; a short right click is an item action (updateInteraction).
            cameraController->update(*camera, static_cast<float>(std::min(frameSeconds, 0.1)), false, (inventoryOpen || tradeOpen || menuOpen) ? GLFW_MOUSE_BUTTON_8 : GLFW_MOUSE_BUTTON_RIGHT);

            // The world advances in fixed steps (our player's prediction included), then is drawn
            // interpolated between the last two.
            simulation->advance(frameSeconds);
            updateNetwork(frameSeconds);
            updatePlayerCamera();
            updateInteraction();
            // Edits from the server, our own digs and slumping all just marked chunks; rebuild them
            // once per frame.
            // Until the ground around you is there (just started, or teleported) meshing gets more time.
            bool arriving = terrainView->waitingChunks() > 60 || (terrainView->waitingChunks() > 0 && terrainView->loadedChunks() < 150);
            terrainView->rebuild(terrain, camera->getPosition(), arriving ? 60.0 : Tomulo::TerrainView::FrameBudgetMs);
            terrainView->update(static_cast<float>(std::min(frameSeconds, 0.1)));
            terrain.setTreeClock(glfwGetTime());
            updateTreeGrowth(static_cast<float>(std::min(frameSeconds, 0.1)));
            // The shake moves the camera for this frame only; the HUD is placed after it, so it
            // stays steady on screen.
            glm::vec3 shake = updateFeel(frameSeconds);
            glm::vec3 cameraPosition = camera->getPosition();
            camera->setPosition(cameraPosition + shake);
            Tomulo::Audio::setListener(camera->getPosition(), camera->getFront(), camera->getRight());
            if (Tomulo::GameObject* sky = scene->findById(skyId)) {
                // Centered on the camera, so it never gets closer: no parallax, always at the horizon.
                sky->transform = Tomulo::Transform(camera->getPosition(), glm::vec3(0.0f), glm::vec3(SkyRadius));
                sky->snap();
            }
            updateRigs(frameSeconds);
            updateChickens(frameSeconds);
            updateHud(frameSeconds);
            updateInventory();
            updateTrade();
            updateMenu();
            updateTooltip();
            renderer->setTimeOfDay(dayFraction());
            {
                // The waves move with the clock; under water (the camera below the surface of a lake) everything is murky.
                const glm::vec3 eye = camera->getPosition();
                const bool underwater = eye.y < terrain.waterLevelAt(eye.x, eye.z);
                rain += (rainTarget - rain) * std::min(1.0f, static_cast<float>(frameSeconds) * 0.8f);
                Tomulo::Audio::setAmbient(rain, underwater);
                renderer->setWater(static_cast<float>(std::fmod(glfwGetTime(), 3600.0)), underwater ? 1.0f : 0.0f, rain);
                if (Tomulo::GameObject* rainObject = scene->findById(rainId)) {
                    rainObject->visible = rain > 0.01f;
                }
            }
            {
                // Is there ground over the camera? Then it is dark (the light comes in through holes only).
                // Any ground straight up within 40 m (also when the camera itself is in the ground, close to a ceiling:
                // a raycast from there would see the sky).
                const glm::vec3 eye = camera->getPosition();
                bool roofed = false;
                for (float t = 0.0f; t <= 40.0f && !roofed; t += 0.25f) {
                    roofed = terrain.sample(eye + glm::vec3(0.0f, t, 0.0f)) >= 0.5f;
                }
                const float target = roofed ? 1.0f : 0.0f;
                // Like eyes getting used to the dark (slowly, about 2 s) and to the light (about 1 s).
                const float step = static_cast<float>(std::min(frameSeconds, 0.1)) * (target > undergroundAmount ? 0.45f : 0.9f);
                undergroundAmount += std::clamp(target - undergroundAmount, -step, step);
                renderer->setUnderground(undergroundAmount);
            }
            renderer->drawFrame(*camera, *scene, simulation->interpolationAlpha());
            camera->setPosition(cameraPosition);

            statsFrames++;
            double statsSeconds = std::chrono::duration<double>(currentTime - statsStart).count();
            if (statsSeconds >= 1.0) {
                net->takeInterpolationStats(interpolationSamplesSecond, interpolationHoldsSecond);
                interpolationSamplesTotal += interpolationSamplesSecond;
                interpolationHoldsTotal += interpolationHoldsSecond;
                if (config.printStats) {
                    printStats(statsSeconds, statsFrames, simulation->getTick() - statsTick, simulation->getDroppedSteps() - statsDropped);
                }
                predictionSecond = PredictionStats();
                terrainTotal.add(terrainSecond);
                terrainSecond = TerrainStats();
                terrainView->takeSecondStats();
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
        terrainTotal.add(terrainSecond);
        terrainSecond = TerrainStats();
        terrainView->takeSecondStats();
        const Tomulo::TerrainView::Stats& mesh = terrainView->getTotalStats();
        std::cout << std::fixed << std::setprecision(2) << "Terrain summary: " << terrainTotal.localEdits << " digs/places by us";
        if (net) {
            std::cout << " (" << terrainTotal.confirmed << " confirmed";
            if (terrainTotal.confirmed > 0) {
                std::cout << " after avg " << terrainTotal.confirmMsSum / terrainTotal.confirmed << " ms, max " << terrainTotal.confirmMsMax << " ms";
            }
            std::cout << ", " << terrainTotal.rejected << " rejected), " << terrainTotal.editsReceived << " edits received (" << terrainTotal.slumpEdits
                      << " slumping), " << terrainTotal.bytesReceived << " bytes";
            if (terrainTotal.confirmed > 0) {
                std::cout << ", our edits avg " << static_cast<double>(terrainTotal.ownEditBytes) / terrainTotal.confirmed << " bytes";
            }
        }
        std::cout << "; remesh " << mesh.rebuilds << " times, " << mesh.chunks << " chunks";
        if (mesh.rebuilds > 0) {
            std::cout << ", avg " << mesh.msSum / mesh.rebuilds << " ms (mesh " << mesh.meshMsSum / mesh.rebuilds << " + upload "
                      << mesh.uploadMsSum / mesh.rebuilds << "), max " << mesh.msMax << " ms, avg " << static_cast<double>(mesh.chunks) / mesh.rebuilds
                      << " chunks per rebuild";
        }
        Tomulo::Terrain::Inventory carrying = carried();
        std::cout << "; carrying soil " << Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Soil]) << " L, clay "
                  << Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Clay]) << " L, stone "
                  << Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Rock]) << " L" << std::endl;
        std::cout.unsetf(std::ios::floatfield);
        std::cout.precision(6);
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
                    object.rotation = event.object.rotation;
                    object.owner = event.object.owner;
                    placed.remove(*scene, object.id);
                    Tomulo::Building::PlacedObject& added = placed.add(*scene, object);
                    Tomulo::GameObject* sceneObject = scene->findById(added.sceneId);
                    if (sceneObject != nullptr) {
                        bindRenderResources(*sceneObject);
                    }
                    // Our own place already sounded when we asked. The first second is the saved world arriving.
                    if (object.owner != config.playerName && glfwGetTime() >= buildSoundsAt) {
                        Tomulo::Audio::play(Tomulo::Sfx::Build, object.position, 0.8f);
                    }
                    std::cout << "Object added: " << object.asset << " (object " << object.id << ") by " << object.owner
                              << ", " << placed.getObjects().size() << " placed" << std::endl;
                    break;
                }
                case Tomulo::NetClient::WorldEvent::Type::ObjectRemoved:
                    if (event.objectId == hoveredId) {
                        setHovered(0);
                    }
                    if (const Tomulo::Building::PlacedObject* object = placed.find(event.objectId)) {
                        if (object->owner != config.playerName && glfwGetTime() >= buildSoundsAt) {
                            Tomulo::Audio::play(Tomulo::Sfx::Remove, object->position, 0.75f);
                        }
                    }
                    if (placed.remove(*scene, event.objectId)) {
                        std::cout << "Object removed: " << event.objectId << ", " << placed.getObjects().size() << " placed" << std::endl;
                    }
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Rejected: {
                    auto found = std::find_if(pendingTerrain.begin(), pendingTerrain.end(), [&](const PendingTerrainEdit& pending) { return pending.requestId == event.requestId; });
                    if (found != pendingTerrain.end()) {
                        // The server said no: take the prediction back.
                        undoPendingTerrain();
                        pendingTerrain.erase(found);
                        redoPendingTerrain();
                        terrainSecond.rejected++;
                        updateTitle();
                        std::cout << "Terrain request " << event.requestId << " rejected: "
                                  << Tomulo::Building::resultText(static_cast<Tomulo::Building::Result>(event.result)) << std::endl;
                    } else {
                        std::cout << "Build request " << event.requestId << " rejected: "
                                  << Tomulo::Building::resultText(static_cast<Tomulo::Building::Result>(event.result)) << std::endl;
                    }
                    showMessage(std::string("Server: ") + Tomulo::Building::resultText(static_cast<Tomulo::Building::Result>(event.result)));
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                    break;
                }
                case Tomulo::NetClient::WorldEvent::Type::TerrainEdit:
                    applyTerrainEdit(event);
                    break;
                case Tomulo::NetClient::WorldEvent::Type::TreeFelled:
                    applyFelledTrees(event.trees);
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Inventory:
                    {
                        // What was added to the bag from an animal.
                        std::ostringstream text;
                        bool gained = false;
                        for (int kind = 0; kind < Tomulo::Terrain::LootKinds && inventoryReceived; kind++) {
                            const size_t k = static_cast<size_t>(kind);
                            if (event.inventory.loot[k] > inventory.loot[k]) {
                                text << (gained ? ", " : "Looted: ") << (event.inventory.loot[k] - inventory.loot[k]) << " " << Tomulo::Terrain::lootName(kind);
                                gained = true;
                            }
                        }
                        if (gained) {
                            showMessage(text.str(), 3.0);
                            Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.6f);
                        }
                    }
                    inventory = event.inventory;
                    if (!inventoryReceived) {
                        inventoryReceived = true;
                        loadBag();
                    }
                    updateTitle();
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Swing: {
                    auto swinging = rigs.find(event.swing.id);
                    if (swinging != rigs.end() && net != nullptr && event.swing.id != net->getPlayerId()) {
                        swinging->second.swingAge = 0.0f;
                    }
                    break;
                }
                case Tomulo::NetClient::WorldEvent::Type::Chat:
                    addChatLine(event.chat.name + ": " + event.chat.text);
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Held:
                    heldKinds[event.held.id] = event.held.kind;
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Kills:
                    killCounts[event.kills.id] = event.kills.kills;
                    if (net != nullptr && event.kills.id == net->getPlayerId() && event.kills.victim != 0) {
                        auto victim = net->getEntities().find(event.kills.victim);
                        showMessage("You killed " + (victim != net->getEntities().end() ? victim->second.name : std::string("a player")) + "! Kills: " + std::to_string(event.kills.kills), 4.0);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.8f);
                    }
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Trade:
                    applyTradeState(event.trade);
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Weather:
                    rainTarget = static_cast<float>(event.weather.rain) / 255.0f;
                    terrain.setLakeLevel(event.weather.lakeLevel);
                    if (std::abs(event.weather.lakeLevel - builtLakeLevel) >= 0.08f && terrainView != nullptr) {
                        builtLakeLevel = event.weather.lakeLevel;
                        terrainView->refreshLakes(terrain);
                    }
                    break;
                case Tomulo::NetClient::WorldEvent::Type::Vitals:
                    breath = static_cast<float>(event.vitals.breath) / 255.0f;
                    health = static_cast<float>(event.vitals.health) / 255.0f;
                    if (event.vitals.event == 1) {
                        showMessage("You drowned! You respawn at the middle of the world (0, 0)", 5.0);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Splash, 0.9f);
                    } else if (event.vitals.event == 2) {
                        showMessage("You fell to your death! You respawn at the middle of the world (0, 0)", 5.0);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.9f);
                    } else if (event.vitals.event == 4) {
                        showMessage("Ouch! Buried by the ground", 2.5);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.8f);
                        shakeAge = 0.0;
                        shakeStrength = 1.4f;
                    } else if (event.vitals.event == 5) {
                        showMessage("You were crushed by the ground! You respawn at the middle of the world (0, 0)", 5.0);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.9f);
                    } else if (event.vitals.event == 6) {
                        showMessage("Ouch! You were hit", 1.5);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.8f);
                        shakeAge = 0.0;
                        shakeStrength = 1.0f;
                    } else if (event.vitals.event == 8) {
                        showMessage("A cow rammed you!", 1.5);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Ram, 1.0f);
                        shakeAge = 0.0;
                        shakeStrength = 1.8f;
                    } else if (event.vitals.event == 7) {
                        showMessage("You were killed! You respawn at the middle of the world (0, 0)", 5.0);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.9f);
                    } else if (event.vitals.event == 3) {
                        showMessage("Ouch! A hard landing", 2.5);
                        Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.8f);
                        shakeAge = 0.0;
                        shakeStrength = 1.4f;
                    }
                    break;
            }
        }
        placed.clearDirty();
    }

    void Application::updateChickens(double frameSeconds) {
        if (net == nullptr || chickenView == nullptr) {
            return;
        }
        chickenView->update(net->getChickens(), static_cast<float>(frameSeconds));
        for (const glm::vec3& spot : chickenView->takeDeaths()) {
            playSound(Tomulo::Sfx::Dull, spot, false, 0.6f);
        }
        for (const Tomulo::ChickenView::Call& call : chickenView->takeCalls()) {
            const bool cow = call.species == Tomulo::Net::Species::Cow;
            const bool hurt = call.kind == Tomulo::ChickenView::Call::Kind::Hurt;
            // (A cow's voice is lower than a chicken's.)
            playSound(cow ? (hurt ? Tomulo::Sfx::Bellow : Tomulo::Sfx::Moo) : (hurt ? Tomulo::Sfx::Squawk : Tomulo::Sfx::Cluck), call.position, false,
                      cow ? (hurt ? 1.0f : 0.8f) : (hurt ? 0.7f : 0.45f), call.voice);
        }
        // Standing by a dead chicken: say how to take what it dropped.
        const Tomulo::GameObject* self = ownPlayerObject();
        const double now = glfwGetTime();
        if (self != nullptr && now - lootHintTime > 6.0 && chickenView->deadNear(self->transform.position) != 0) {
            lootHintTime = now;
            showMessage("Press F to loot", 3.0);
        }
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
                added.materialName = PlayerMaterial;
                bindRenderResources(added);
                netObjects[entity.id] = added.id;
                object = &added;
                if (own) {
                    // Our player: predicted locally from here on, starting at the spawn point.
                    predicted = entity.spawnTransform;
                    predictedVerticalSpeed = 0.0f;
                    predictedPush = glm::vec3(0.0f);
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
            // The body is drawn by its rig (updateRigs); this object only carries the position.
            object->visible = false;
        }
    }

    void Application::updateRigs(double frameSeconds) {
        const float dt = static_cast<float>(std::clamp(frameSeconds, 0.0001, 0.1));
        const float pi = 3.14159265f;
        ownHandValid = false;
        // Rigs of players that left.
        for (auto it = rigs.begin(); it != rigs.end();) {
            if (netObjects.count(it->first) == 0) {
                for (Tomulo::GameObject* part : it->second.parts) {
                    if (part != nullptr) {
                        scene->removeObject(part->id);
                    }
                }
                for (Tomulo::GameObject* glyph : it->second.nameGlyphs) {
                    scene->removeObject(glyph->id);
                }
                if (it->second.heldToolId != 0) {
                    scene->removeObject(it->second.heldToolId);
                }
                heldKinds.erase(it->first);
                it = rigs.erase(it);
            } else {
                ++it;
            }
        }
        const uint32_t ownId = net ? net->getPlayerId() : 0;
        const std::vector<Tomulo::World::Box> colliders = Tomulo::World::collectColliders(*scene);
        // Water around our own body. Written once, after the loop, so the wash does not pump.
        float swimWash = 0.0f;
        for (const auto& entry : netObjects) {
            Tomulo::GameObject* root = scene->findById(entry.second);
            if (root == nullptr) {
                continue;
            }
            PlayerRig& rig = rigs[entry.first];
            // The character: what the player made (it can change while playing).
            std::string lookCode = Tomulo::Appearance::code(Tomulo::Appearance::defaultLook(0));
            {
                const auto& entities = net->getEntities();
                auto entity = entities.find(entry.first);
                if (entity != entities.end()) {
                    lookCode = Tomulo::Appearance::code(entity->second.look);
                }
            }
            if (rig.parts[0] == nullptr) {
                for (int i = 0; i < 6; i++) {
                    Tomulo::GameObject& part = scene->addObject("rig", nullptr, nullptr);
                    part.modelName = std::string(PlayerPartModels[i]) + "#" + lookCode;
                    part.materialName = PlayerMaterial;
                    part.solid = false;
                    bindRenderResources(part);
                    rig.parts[i] = &part;
                }
                rig.lookCode = lookCode;
            } else if (rig.lookCode != lookCode) {
                for (int i = 0; i < 6; i++) {
                    rig.parts[i]->modelName = std::string(PlayerPartModels[i]) + "#" + lookCode;
                    rig.parts[i]->model = resolveModel(rig.parts[i]->modelName);
                }
                rig.lookCode = lookCode;
            }
            const bool own = entry.first == ownId;
            if (!own && rig.nameGlyphs.empty()) {
                // The name (the object is called "player:" + name), in the HUD font (capitals, digits and a few
                // marks; other characters stay blank).
                std::string name = root->name.size() > 7 ? root->name.substr(7) : std::string();
                for (char c : name) {
                    size_t cell = HudFontChars.find(c);
                    Tomulo::GameObject& glyph = scene->addObject("nameplate", nullptr, nullptr);
                    glyph.modelName = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                    glyph.materialName = NameFontMaterial;
                    glyph.solid = false;
                    bindRenderResources(glyph);
                    rig.nameGlyphs.push_back(&glyph);
                }
            }
            // The name gets redder with every kill (until the player dies).
            if (!own && !rig.nameGlyphs.empty()) {
                auto kills = killCounts.find(entry.first);
                const uint16_t count = kills != killCounts.end() ? kills->second : 0;
                const int level = count == 0 ? 0 : count == 1 ? 1 : count <= 3 ? 2 : count <= 6 ? 3 : 4;
                const std::string font = level == 0 ? std::string(NameFontMaterial) : "textures/hud_font_name_r" + std::to_string(level) + ".png";
                for (Tomulo::GameObject* glyph : rig.nameGlyphs) {
                    if (glyph->materialName != font) {
                        glyph->materialName = font;
                        glyph->material = renderer->getAssets()->loadMaterial(font);
                    }
                }
            }
            // Where the body is drawn: interpolated between simulation steps (others are already
            // interpolated between snapshots, so previous equals the current there).
            glm::vec3 position = glm::mix(root->previous.position, root->transform.position, simulation->interpolationAlpha());
            float yaw = root->transform.rotation.y;
            if (own) {
                // Our body follows where we look, every frame: the player object only turns once per
                // simulation step, which shows as a stutter while turning.
                glm::vec3 front = camera->getFront();
                yaw = -glm::degrees(std::atan2(front.z, front.x));
            } else {
                // Others (and us when flying) turn smoothly between the last two steps, the short way round.
                float from = root->previous.rotation.y;
                float diff = std::fmod(root->transform.rotation.y - from + 540.0f, 360.0f) - 180.0f;
                yaw = from + diff * simulation->interpolationAlpha();
            }
            if (own) {
                ownYaw = yaw;
            }

            // How it moves, from how far it got since the last frame.
            float vertical = 0.0f;
            if (rig.hasLast) {
                glm::vec3 delta = position - rig.lastPosition;
                if (glm::length(delta) > 3.0f) {
                    // Teleported: don't run there.
                    rig.speed = 0.0f;
                } else {
                    float horizontal = glm::length(glm::vec2(delta.x, delta.z)) / dt;
                    vertical = delta.y / dt;
                    rig.speed += (horizontal - rig.speed) * std::min(1.0f, dt * 10.0f);
                    // Steps up and down are single jumps in height: smoothed, they read as climbing.
                    rig.climb += (vertical - rig.climb) * std::min(1.0f, dt * 6.0f);
                }
            }
            rig.lastPosition = position;
            rig.hasLast = true;
            rig.time += dt;
            // One stride (both legs) every 2.4 m.
            rig.phase += dt * rig.speed * (2.0f * pi / 2.4f);
            if (rig.phase > 2000.0f * pi) {
                rig.phase = std::fmod(rig.phase, 2.0f * pi);
            }
            const float walk = std::clamp(rig.speed / 3.5f, 0.0f, 1.0f);

            // In the air only when there is no ground below (not when stepping up a ledge), for a
            // moment, so a step down doesn't flicker into a fall. Hard landings crouch.
            if (Tomulo::World::onGround(terrain, &colliders, position)) {
                if (rig.airTime > 0.15f && rig.fallSpeed > 3.0f) {
                    rig.landTimer = 0.22f * std::min(1.0f, rig.fallSpeed / 12.0f);
                    playSound(Tomulo::Sfx::Land, position, own, std::clamp(rig.fallSpeed / 11.0f, 0.35f, 1.0f));
                }
                rig.airTime = 0.0f;
                rig.fallSpeed = 0.0f;
            } else {
                if (rig.airTime == 0.0f && rig.climb > 0.8f) {
                    playSound(Tomulo::Sfx::Jump, position, own, 0.45f);
                }
                rig.airTime += dt;
                rig.fallSpeed = std::max(rig.fallSpeed, -vertical);
            }
            rig.landTimer = std::max(0.0f, rig.landTimer - dt);
            const float air = std::clamp((rig.airTime - 0.07f) / 0.06f, 0.0f, 1.0f);
            const bool rising = rig.climb > 0.3f;
            const float crouch = std::clamp(rig.landTimer / 0.12f, 0.0f, 1.0f);
            // Walking up or down a slope or steps (on the ground, moving).
            const float up = std::clamp((rig.climb - 0.6f) / 2.0f, 0.0f, 1.0f) * walk * (1.0f - air);
            const float down = std::clamp((-rig.climb - 0.6f) / 2.0f, 0.0f, 1.0f) * walk * (1.0f - air);

            // Swimming: deep enough that the player floats (the same rule as World::applyInput). It lies down in the
            // water, the arms crawl and the legs kick.
            const float waterTop = terrain.waterTopAt(position.x, position.y + 0.1f, position.z);
            const bool swimming = waterTop - position.y > Tomulo::World::SwimDepth;
            rig.swim += ((swimming ? 1.0f : 0.0f) - rig.swim) * std::min(1.0f, dt * 3.0f);
            if (rig.swim < 0.001f) {
                rig.swim = 0.0f;
            }
            const float swimming01 = rig.swim;
            // Splashes: a big one when it goes into the water, small ones from the kicking legs while the head is above
            // the water (nothing splashes under water).
            {
                const bool wet = waterTop > -1.0e8f && waterTop - position.y > 0.15f;
                const bool headUnder = waterTop > -1.0e8f && waterTop > position.y + Tomulo::World::PlayerEyeHeight;
                if (wet && !rig.wasWet && digEffects != nullptr && !headUnder) {
                    // The harder it fell, the bigger: a crown of droplets and a second burst higher up.
                    const float force = std::min(rig.fallSpeed / 8.0f, 1.0f);
                    const glm::vec3 spot(position.x, waterTop, position.z);
                    digEffects->burst(spot, glm::vec3(0.0f, 1.0f, 0.0f), Tomulo::Terrain::Water, 90, 1.3f + 1.2f * force);
                    digEffects->burst(spot + glm::vec3(0.0f, 0.1f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), Tomulo::Terrain::Water, 40, 2.0f + 1.6f * force);
                    playSound(Tomulo::Sfx::Splash, spot, own, 0.45f + 0.55f * force);
                }
                rig.wasWet = wet;
                rig.splashTimer -= dt;
                if (swimming && !headUnder && rig.splashTimer <= 0.0f && digEffects != nullptr) {
                    // Behind the body, where the feet kick at the surface, one leg then the other.
                    const float yawRadians = glm::radians(yaw);
                    const glm::vec3 ahead(std::cos(yawRadians), 0.0f, -std::sin(yawRadians));
                    const glm::vec3 side(-ahead.z, 0.0f, ahead.x);
                    const float kick = std::sin(rig.swimPhase * 3.0f) >= 0.0f ? 1.0f : -1.0f;
                    const glm::vec3 spot = glm::vec3(position.x, waterTop, position.z) - ahead * 0.85f + side * (0.11f * kick);
                    const float effort = std::clamp(rig.speed / 1.6f, 0.0f, 1.0f);
                    digEffects->burst(spot, glm::vec3(0.0f, 1.0f, 0.0f), Tomulo::Terrain::Water, effort > 0.3f ? 6 : 3, 0.3f + 0.4f * effort);
                    rig.splashTimer = effort > 0.3f ? 0.14f : 0.45f;
                }
            }
            // The stroke: how much it swims along (as against floating still, smoothed) and the turn of the stroke.
            rig.swimMove += (std::clamp(rig.speed / 1.4f, 0.0f, 1.0f) - rig.swimMove) * std::min(1.0f, dt * 2.5f);
            rig.swimPhase += dt * 2.0f * pi * (0.3f + 0.45f * rig.swimMove) * (swimming ? 1.0f : 0.0f);
            if (rig.swimPhase > 2000.0f * pi) {
                rig.swimPhase = std::fmod(rig.swimPhase, 2.0f * pi);
            }
            // The ears. Under the surface the underwater filter takes over, so there is no wash on top.
            const bool earsUnder = waterTop > -1.0e8f && waterTop > position.y + Tomulo::World::PlayerEyeHeight;
            if (own && swimming01 > 0.25f && !earsUnder) {
                swimWash = swimming01 * (0.4f + 0.6f * rig.swimMove);
            }
            // One swish each time an arm pulls (half a turn of swimPhase). Kicks stay visual:
            // a sound on every kick was a tick several times a second.
            if (swimming && !earsUnder && swimming01 > 0.45f && rig.swimMove > 0.2f) {
                const float spin = dt * 2.0f * pi * (0.3f + 0.45f * rig.swimMove);
                if (std::floor(rig.swimPhase / pi) != std::floor((rig.swimPhase - spin) / pi)) {
                    const float volume = 0.28f + 0.40f * rig.swimMove;
                    const bool leftArm = (static_cast<int>(std::floor(rig.swimPhase / pi)) & 1) == 0;
                    if (own) {
                        Tomulo::Audio::playUi(Tomulo::Sfx::Stroke, volume, 1.0f, leftArm ? -0.22f : 0.22f);
                    } else {
                        playSound(Tomulo::Sfx::Stroke, position, false, volume);
                    }
                }
            }
            // A foot lands at the front of its swing (phase Ï€/2, then 3Ï€/2), not when the legs pass
            // each other. The legs use sin(phase), so the plant is a quarter turn after a zero crossing.
            if (!swimming && air < 0.25f && rig.speed > 0.8f) {
                const float advanced = dt * rig.speed * (2.0f * pi / 2.4f);
                const float plant = rig.phase - pi * 0.5f;
                if (std::floor(plant / pi) != std::floor((plant - advanced) / pi)) {
                    const float volume = 0.22f + 0.08f * walk;
                    const bool wading = waterTop > -1.0e8f && waterTop - position.y > 0.15f;
                    if (wading) {
                        playSound(Tomulo::Sfx::Stroke, position, own, volume * 0.45f);
                    } else {
                        const uint8_t ground = terrain.materialAt(position, glm::vec3(0.0f, 1.0f, 0.0f));
                        // The band, not a note. Rock is a short bright crunch, clay a longer dull one.
                        float pitch = ground == Tomulo::Terrain::Rock ? 1.48f : ground == Tomulo::Terrain::Clay ? 0.70f : 1.0f;
                        const bool leftFoot = (static_cast<int>(std::floor(plant / pi)) & 1) == 0;
                        if (own) {
                            Tomulo::Audio::playUi(Tomulo::Sfx::Footstep, volume, pitch, leftFoot ? -0.18f : 0.18f);
                        } else {
                            Tomulo::Audio::play(Tomulo::Sfx::Footstep, position, volume * 0.85f, pitch);
                        }
                    }
                }
            }
            const float stride = std::sin(rig.phase);
            const float breath = std::sin(rig.time * 2.2f);
            const float idle = 1.0f - walk;
            // Swing angles (degrees, positive = forward) of left arm, right arm, left leg, right leg.
            // Climbing lifts the knees higher; going down takes shorter steps.
            const float legReach = 42.0f * (1.0f + 0.5f * up - 0.25f * down);
            float legL = legReach * walk * stride + 14.0f * up * walk;
            float legR = -legReach * walk * stride + 14.0f * up * walk;
            float armL = -34.0f * walk * stride + 3.0f * idle * std::sin(rig.time * 1.3f);
            float armR = 34.0f * walk * stride + 3.0f * idle * std::sin(rig.time * 1.3f + 1.7f);
            // Air: a jump (rising) throws the arms up and tucks a leg; a fall flails the arms and
            // pedals the legs.
            const float flail = std::sin(rig.time * 16.0f);
            float armLAir = rising ? 105.0f : 62.0f + 24.0f * flail;
            float armRAir = rising ? 100.0f : 62.0f - 24.0f * flail;
            float legLAir = rising ? 34.0f : 22.0f + 16.0f * std::sin(rig.time * 14.0f);
            float legRAir = rising ? -12.0f : -22.0f - 16.0f * std::sin(rig.time * 14.0f);
            armL = glm::mix(armL, armLAir, air);
            armR = glm::mix(armR, armRAir, air);
            legL = glm::mix(legL, legLAir, air);
            legR = glm::mix(legR, legRAir, air);
            // Swimming (front crawl): the arms turn over one after the other, the legs flutter behind; standing
            // still in the water they paddle slowly.
            const float swimDegrees = glm::degrees(rig.swimPhase);
            auto wrap = [](float degrees) { return std::fmod(degrees + 540.0f, 360.0f) - 180.0f; };
            // Along: forward and into the water, down, back, then up and over (the arm turns against the sign of the
            // swing), the other arm half a turn behind. Floating still: a slow paddle, not a turn. (Angles are wrapped
            // to -180..180, so blending in and out of the pose never spins the arms through many turns.)
            float armLStroke = wrap(-swimDegrees + 20.0f);
            float armRStroke = wrap(-swimDegrees + 200.0f);
            float armLPaddle = 28.0f * std::sin(rig.swimPhase * 1.6f);
            float armRPaddle = 28.0f * std::sin(rig.swimPhase * 1.6f + pi);
            // The full stroke only once the body is in the water pose: no big sweep while it lies down or gets up.
            const float strokeAmount = rig.swimMove * swimming01 * swimming01;
            float armLSwim = glm::mix(armLPaddle, armLStroke, strokeAmount);
            float armRSwim = glm::mix(armRPaddle, armRStroke, strokeAmount);
            float legLSwim = 20.0f * std::sin(rig.swimPhase * 3.0f);
            float legRSwim = -20.0f * std::sin(rig.swimPhase * 3.0f);
            armL = glm::mix(armL, armLSwim, swimming01);
            armR = glm::mix(armR, armRSwim, swimming01);
            legL = glm::mix(legL, legLSwim, swimming01);
            legR = glm::mix(legR, legRSwim, swimming01);
            // Using a tool: the right arm swings over.
            if (!own) {
                rig.swingAge += dt;
            }
            const float armSwingAge = own ? static_cast<float>(swingAge) : rig.swingAge;
            if (armSwingAge < 0.35f && swimming01 < 0.5f) {
                float t = armSwingAge / 0.35f;
                armR = 115.0f * std::sin(pi * t);
            }
            // The upper body leans into a climb, back on the way down, and forward into a landing; it
            // bobs with each step, breathes at rest and sinks when landing hard.
            // In the water the whole body lies almost flat, face down, and the hips ride a little higher so the back is at the
            // surface.
            const float swimTilt = -78.0f * swimming01;
            const float lean = glm::mix(-(7.0f * walk + 10.0f * up - 6.0f * down + 14.0f * crouch + 10.0f * air * (rising ? 0.0f : 0.5f)), swimTilt, swimming01);
            const float bob = glm::mix(std::fabs(stride) * 0.03f * walk * (1.0f - air) - 0.09f * crouch, 0.03f * std::sin(rig.time * 2.0f), swimming01);
            const float lift = 0.45f * swimming01;
            const float chest = 1.0f + 0.012f * breath * idle;

            const bool visible = !(own && cameraMode == CameraMode::FirstPerson);
            const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
            // Upper parts hang off the hips, which the lean turns around.
            const glm::vec3 hips(0.0f, 0.76f + bob, 0.0f);
            const float leanRadians = glm::radians(lean);
            const float cosLean = std::cos(leanRadians), sinLean = std::sin(leanRadians);
            glm::vec3 otherHand(0.0f);
            bool otherHandValid = false;
            auto place = [&](int index, glm::vec3 pivot, float swing, glm::vec3 scale, bool upper) {
                Tomulo::GameObject* part = rig.parts[index];
                if (upper) {
                    glm::vec3 relative = pivot - glm::vec3(0.0f, 0.76f, 0.0f);
                    pivot = hips + glm::vec3(relative.x * cosLean - relative.y * sinLean, relative.x * sinLean + relative.y * cosLean, relative.z);
                    swing += lean;
                }
                glm::vec3 world = position + glm::vec3(turn * glm::vec4(pivot, 0.0f)) + glm::vec3(0.0f, lift, 0.0f);
                if (index == 3 && own && visible) {
                    // The right hand: the end of the arm, which hangs 0.62 below the shoulder.
                    float phi = glm::radians(swing);
                    glm::vec3 handLocal = pivot + glm::vec3(0.62f * std::sin(phi), -0.62f * std::cos(phi), 0.0f);
                    ownHandWorld = position + glm::vec3(turn * glm::vec4(handLocal, 0.0f)) + glm::vec3(0.0f, lift, 0.0f);
                    ownHandValid = true;
                } else if (index == 3 && !own) {
                    float phi = glm::radians(swing);
                    glm::vec3 handLocal = pivot + glm::vec3(0.62f * std::sin(phi), -0.62f * std::cos(phi), 0.0f);
                    otherHand = position + glm::vec3(turn * glm::vec4(handLocal, 0.0f)) + glm::vec3(0.0f, lift, 0.0f);
                    otherHandValid = true;
                }
                part->transform = Tomulo::Transform(world, glm::vec3(0.0f, yaw, swing), scale);
                part->visible = visible;
                part->snap();
            };
            const glm::vec3 one(1.0f);
            // (The head looks up from the water.)
            place(0, glm::vec3(0.0f, 1.40f + 0.012f * breath * idle, 0.0f), 52.0f * swimming01, one, true);
            place(1, glm::vec3(0.0f, 0.76f, 0.0f), 0.0f, glm::vec3(1.0f, chest, 1.0f), true);
            place(2, glm::vec3(0.0f, 1.30f, -0.30f), armL, one, true);
            place(3, glm::vec3(0.0f, 1.30f, 0.30f), armR, one, true);
            place(4, glm::vec3(0.0f, 0.76f, -0.115f), legL + swimTilt, one, false);
            place(5, glm::vec3(0.0f, 0.76f, 0.115f), legR + swimTilt, one, false);

            // The tool in the hand of another player (ours is drawn by updateFeel, with its swing).
            if (!own) {
                Tomulo::GameObject* tool = rig.heldToolId != 0 ? scene->findById(rig.heldToolId) : nullptr;
                if (tool == nullptr) {
                    tool = &scene->addObject("held tool", nullptr, renderer->getAssets()->loadMaterial(ItemsMaterial));
                    tool->solid = false;
                    rig.heldToolId = tool->id;
                }
                tool->visible = false;
                auto held = heldKinds.find(entry.first);
                const Tomulo::Items::Kind kind = held != heldKinds.end() ? static_cast<Tomulo::Items::Kind>(held->second) : Tomulo::Items::Kind::Hand;
                const bool bucket = kind == Tomulo::Items::Kind::Bucket;
                const bool shovel = kind == Tomulo::Items::Kind::Shovel;
                const bool known = shovel || bucket || kind == Tomulo::Items::Kind::Pickaxe || kind == Tomulo::Items::Kind::Axe || kind == Tomulo::Items::Kind::Hammer;
                if (known && otherHandValid && swimming01 < 0.5f) {
                    const std::string model = bucket ? BucketModel : shovel ? ShovelModel : kind == Tomulo::Items::Kind::Pickaxe ? PickaxeModel : kind == Tomulo::Items::Kind::Axe ? AxeModel : HammerModel;
                    if (tool->modelName != model) {
                        tool->modelName = model;
                        tool->model = resolveModel(model);
                    }
                    // The same pose and swing as our own tool (updateFeel).
                    const float rest = bucket ? 0.0f : shovel ? 30.0f : -55.0f;
                    float angle = rest;
                    if (rig.swingAge < 0.35f) {
                        const float t = rig.swingAge / 0.35f;
                        if (bucket) {
                            angle = t < 0.4f ? glm::mix(rest, 85.0f, t / 0.4f) : t < 0.6f ? 85.0f : glm::mix(85.0f, rest, (t - 0.6f) / 0.4f);
                        } else if (!shovel) {
                            angle = t < 0.3f ? glm::mix(rest, 5.0f, t / 0.3f) : t < 0.55f ? glm::mix(5.0f, -125.0f, (t - 0.3f) / 0.25f) : glm::mix(-125.0f, rest, (t - 0.55f) / 0.45f);
                        } else {
                            angle = t < 0.3f ? glm::mix(rest, 8.0f, t / 0.3f) : t < 0.6f ? glm::mix(8.0f, 80.0f, (t - 0.3f) / 0.3f) : glm::mix(80.0f, rest, (t - 0.6f) / 0.4f);
                        }
                    }
                    const float scale = bucket ? 1.35f : shovel ? 3.0f : kind == Tomulo::Items::Kind::Pickaxe ? 2.6f : kind == Tomulo::Items::Kind::Axe ? 2.4f : 1.6f;
                    const glm::vec3 grip(0.0f, bucket ? 0.15f : shovel ? 0.1f : -0.12f, 0.0f);
                    const glm::mat4 toolTurn = glm::rotate(glm::mat4(1.0f), glm::radians(angle), glm::vec3(0.0f, 0.0f, 1.0f));
                    const glm::vec3 offset = glm::vec3(turn * glm::vec4(glm::vec3(toolTurn * glm::vec4(-grip * scale, 0.0f)), 0.0f));
                    tool->transform = Tomulo::Transform(otherHand + offset, glm::vec3(0.0f, yaw, angle), glm::vec3(scale));
                    tool->snap();
                    tool->visible = true;
                }
            }

            // The name floats above the head, facing the camera, at a fixed size in the world.
            if (!rig.nameGlyphs.empty()) {
                glm::vec3 front = camera->getFront();
                glm::vec3 right = camera->getRight();
                glm::vec3 up = glm::normalize(glm::cross(right, front));
                glm::mat3 facing(right, up, -front);
                glm::vec3 anchor = position + glm::vec3(0.0f, glm::mix(2.3f, 1.75f, swimming01) + bob, 0.0f);
                float distance = glm::distance(camera->getPosition(), anchor);
                float size = 0.2f;
                float width = size * 0.75f;
                float count = static_cast<float>(rig.nameGlyphs.size());
                for (size_t g = 0; g < rig.nameGlyphs.size(); g++) {
                    Tomulo::GameObject* glyph = rig.nameGlyphs[g];
                    glm::vec3 center = anchor + right * ((static_cast<float>(g) + 0.5f - count * 0.5f) * width);
                    glyph->transform = Tomulo::Transform(center, eulerYXZ(facing), glm::vec3(width, size, 1.0f));
                    glyph->visible = distance < 120.0f;
                    glyph->snap();
                }
            }
        }
        Tomulo::Audio::setSwim(swimWash);
    }

    void Application::removeNetObjects() {
        for (const auto& entry : netObjects) {
            scene->removeObject(entry.second);
        }
        netObjects.clear();
    }

    std::vector<glm::vec3> Application::remotePositions() {
        std::vector<glm::vec3> positions;
        if (net == nullptr) {
            return positions;
        }
        for (const auto& entry : net->getEntities()) {
            Tomulo::Transform transform;
            if (entry.first != net->getPlayerId() && net->sample(entry.first, transform)) {
                positions.push_back(transform.position);
            }
        }
        return positions;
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
        beginConfirmedTerrain();
        std::vector<Tomulo::World::Box> colliders = Tomulo::World::collectColliders(*scene);
        const std::vector<glm::vec3> others = remotePositions();
        const std::vector<Tomulo::World::Body> animals = chickenView != nullptr ? chickenView->solidBodies() : std::vector<Tomulo::World::Body>();
        Tomulo::World::applyInput(predicted, predictedVerticalSpeed, input, deltaTime, &terrain, &colliders, &others, &predictedPush, &animals);
        endConfirmedTerrain();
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
        float serverVerticalSpeed = 0.0f;
        glm::vec3 serverPush(0.0f);
        if (!predicting || !net->takeOwnState(inputAck, server, serverVerticalSpeed, serverPush)) {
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
        float replayedVerticalSpeed = serverVerticalSpeed;
        glm::vec3 replayedPush = serverPush;
        const std::vector<glm::vec3> others = remotePositions();
        const std::vector<Tomulo::World::Body> animals = chickenView != nullptr ? chickenView->solidBodies() : std::vector<Tomulo::World::Body>();
        float stepSeconds = static_cast<float>(simulation->getStepSeconds());
        beginConfirmedTerrain();
        std::vector<Tomulo::World::Box> colliders = Tomulo::World::collectColliders(*scene);
        for (const PendingInput& pending : pendingInputs) {
            Tomulo::World::applyInput(replayed, replayedVerticalSpeed, pending.input, stepSeconds, &terrain, &colliders, &others, &replayedPush, &animals);
        }
        endConfirmedTerrain();
        glm::vec3 error = predicted.position - replayed.position;
        double distance = glm::length(error);
        bool snap = distance > SnapDistance || glm::length(correctionOffset + error) > SnapDistance;
        // Small errors: keep showing the old position and let the offset fade (predictStep).
        // Big ones (e.g. teleport): jump.
        correctionOffset = snap ? glm::vec3(0.0f) : correctionOffset + error;
        predictionSecond.record(distance, snap);
        predictionTotal.record(distance, snap);
        predicted = replayed;
        predictedVerticalSpeed = replayedVerticalSpeed;
        predictedPush = replayedPush;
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
        if (chatOpen || menuOpen) {
            return input;
        }
        if (cameraController->keyDown(GLFW_KEY_W)) input.buttons |= Tomulo::PlayerInput::Forward;
        if (cameraController->keyDown(GLFW_KEY_S)) input.buttons |= Tomulo::PlayerInput::Back;
        if (cameraController->keyDown(GLFW_KEY_A)) input.buttons |= Tomulo::PlayerInput::Left;
        if (cameraController->keyDown(GLFW_KEY_D)) input.buttons |= Tomulo::PlayerInput::Right;
        if (cameraController->keyDown(GLFW_KEY_SPACE)) input.buttons |= Tomulo::PlayerInput::Jump;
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
        glm::vec3 eye = target - camera->getFront() * followDistance;
        // Keep it out of hills, walls, tunnel ceilings and placed items: in front of whatever is
        // between the player's head and the camera.
        glm::vec3 toEye = eye - target;
        float wanted = glm::length(toEye);
        if (wanted > 0.01f) {
            glm::vec3 direction = toEye / wanted;
            glm::vec3 hitPoint, hitNormal;
            float hitDistance = 0.0f;
            float nearest = wanted;
            bool blocked = false;
            if (terrain.raycast(target, direction, wanted + 0.4f, hitPoint, hitNormal, hitDistance)) {
                nearest = std::min(nearest, hitDistance - 0.4f);
                blocked = true;
            }
            if (Tomulo::World::raycastBoxes(Tomulo::World::collectColliders(*scene), target, direction, wanted + 0.4f, hitDistance)) {
                nearest = std::min(nearest, hitDistance - 0.4f);
                blocked = true;
            }
            if (blocked) {
                eye = target + direction * std::max(0.2f, nearest);
            }
        }
        // Also not against a wall seen at a slant (the beside of a crevice): a surface closer than the near plane or
        // the corners of the view cuts away and the sky shows through. Pushed out of everything within 0.45 m.
        {
            static const glm::vec3 around[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            for (int pass = 0; pass < 2; pass++) {
                for (const glm::vec3& side : around) {
                    glm::vec3 hitPoint, hitNormal;
                    float hitDistance = 0.0f;
                    if (terrain.raycast(eye, side, 0.45f, hitPoint, hitNormal, hitDistance)) {
                        const float away = hitDistance * std::max(0.0f, -glm::dot(side, hitNormal));
                        if (away < 0.45f) {
                            eye += hitNormal * (0.45f - away);
                        }
                    }
                }
            }
        }
        camera->setPosition(eye);
    }

    void Application::addChatLine(const std::string& text) {
        std::cout << "Chat: " << text << std::endl;
        // Long messages wrap onto more lines.
        const std::string& upper = text;
        const double until = glfwGetTime() + ChatLineSeconds;
        for (size_t at = 0; at < upper.size(); at += ChatLineGlyphs) {
            chatLines.push_back({upper.substr(at, ChatLineGlyphs), until});
        }
        while (chatLines.size() > ChatLineCount) {
            chatLines.pop_front();
        }
    }

    void Application::handleChatKeys() {
        // Esc belongs to the menu (handleMenuKeys); the window closes from its QUIT button.
        cameraController->setEscapeBlocked(true);
        if (net == nullptr) {
            return;
        }
        if (!chatOpen) {
            if (cameraController->keyPressed(GLFW_KEY_ENTER) && !tradeOpen) {
                chatOpen = true;
                chatInput.clear();
                // Keys typed before are not part of the message.
                cameraController->takeTypedText();
                Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
            }
            return;
        }
        const bool send = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
        const bool cancel = cameraController->keyPressed(GLFW_KEY_ESCAPE);
        if (cameraController->keyPressed(GLFW_KEY_BACKSPACE) && !chatInput.empty()) {
            chatInput.pop_back();
        }
        chatInput += cameraController->takeTypedText();
        if (chatInput.size() > Tomulo::Net::MaxChatLength) {
            chatInput.resize(Tomulo::Net::MaxChatLength);
        }
        // Everything else pressed while typing (the letters) must do nothing in the game afterwards.
        for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; key++) {
            cameraController->keyPressed(key);
        }
        if (send || cancel) {
            if (send && !Tomulo::Net::sanitizeChat(chatInput).empty()) {
                net->sendChat(chatInput);
            }
            chatOpen = false;
            chatInput.clear();
        }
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
        // I opens and closes the inventory.
        handleTradeKeys();
        if (cameraController->keyPressed(GLFW_KEY_I) && !tradeOpen) {
            inventoryOpen = !inventoryOpen;
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
        }
        // F takes what a dead chicken near us dropped.
        if (cameraController->keyPressed(GLFW_KEY_F) && !tradeOpen && net != nullptr && chickenView != nullptr) {
            const Tomulo::GameObject* self = ownPlayerObject();
            const uint32_t corpse = self != nullptr ? chickenView->deadNear(self->transform.position) : 0;
            if (corpse != 0) {
                net->sendLoot(corpse);
            } else {
                showMessage("Nothing to loot within reach");
            }
        }
        // R turns around the vertical axis, T pitches and Y rolls (like Transform: yaw, then pitch, then roll).
        bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
        const std::pair<int, int> rotationKeys[] = {{GLFW_KEY_T, 0}, {GLFW_KEY_R, 1}, {GLFW_KEY_Y, 2}};
        for (const auto& key : rotationKeys) {
            if (cameraController->keyPressed(key.first)) {
                placeRotation[key.second] = Tomulo::Building::snapYaw(placeRotation[key.second] + (shift ? -1.0f : 1.0f) * Tomulo::Building::RotationStep);
                changed = true;
            }
        }
        // Z and C make the G dump pile smaller and larger.
        {
            int tenths = dumpTenths;
            if (cameraController->keyPressed(GLFW_KEY_Z)) {
                tenths -= Tomulo::Terrain::DumpTenthsStep;
            }
            if (cameraController->keyPressed(GLFW_KEY_C)) {
                tenths += Tomulo::Terrain::DumpTenthsStep;
            }
            tenths = std::clamp<int>(tenths, Tomulo::Terrain::MinDumpTenths, Tomulo::Terrain::MaxDumpTenths);
            if (tenths != dumpTenths) {
                dumpTenths = static_cast<uint8_t>(tenths);
                std::ostringstream text;
                text << "Dump size: " << std::fixed << std::setprecision(1) << Tomulo::Terrain::dumpRadius(dumpTenths) << " m radius";
                showMessage(text.str());
            }
        }
        if (cameraController->keyPressed(GLFW_KEY_BACKSPACE)) {
            placeRotation = glm::vec3(0.0f);
            changed = true;
        }
        if (changed) {
            updateTitle();
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.22f);
        }
    }

    bool Application::aimRay(glm::vec3& origin, glm::vec3& direction) {
        int width = 0, height = 0;
        glfwGetWindowSize(renderer->getWindow(), &width, &height);
        double x = width * 0.5, y = height * 0.5;
        if (!cameraController->isLooking()) {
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
        if (inventoryOpen || tradeOpen || chatOpen || menuOpen) {
            // The mouse works the inventory (updateInventory).
            setHovered(0);
            hideGhost();
            return;
        }
        // Read the inputs every frame, so nothing pressed earlier counts later.
        bool leftPressed = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        // A click on a hotbar slot selects it (and is not a dig).
        bool overHotbar = false;
        if (!cameraController->isLooking() && !hudSlotCenters.empty()) {
            int windowWidth = 0, windowHeight = 0;
            glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
            double mouseX = 0.0, mouseY = 0.0;
            glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
            if (windowWidth > 0 && windowHeight > 0) {
                const float half = hudDistance * std::tan(glm::radians(camera->getFov()) * 0.5f);
                const float u = static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) * half * static_cast<float>(windowWidth) / static_cast<float>(windowHeight);
                const float v = static_cast<float>(1.0 - mouseY / windowHeight * 2.0) * half;
                const glm::vec3 right = camera->getRight();
                const glm::vec3 up = glm::normalize(glm::cross(right, camera->getFront()));
                const glm::vec3 point = camera->getPosition() + camera->getFront() * hudDistance + right * u + up * v;
                for (size_t i = 0; i < hudSlotCenters.size(); i++) {
                    const glm::vec3 d = point - hudSlotCenters[i];
                    if (std::fabs(glm::dot(d, right)) <= hudSlotSize * 0.5f && std::fabs(glm::dot(d, up)) <= hudSlotSize * 0.5f) {
                        overHotbar = true;
                        if (leftPressed && hotbar.select(i)) {
                            updateTitle();
                            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.22f);
                        }
                        break;
                    }
                }
            }
        }
        if (overHotbar) {
            leftPressed = false;
        }
        double clickX = 0.0, clickY = 0.0;
        bool rightClicked = cameraController->takeLookClick(clickX, clickY);
        bool removeKey = cameraController->keyPressed(GLFW_KEY_X);
        removeKey = cameraController->keyPressed(GLFW_KEY_DELETE) || removeKey;
        const Tomulo::Items::Item& item = hotbar.selected();

        glm::vec3 origin, direction;
        Tomulo::Building::RayHit hit;
        bool aiming = aimRay(origin, direction);
        bool hasHit = aiming && toolRaycast(origin, direction, Tomulo::Building::MaxReach, hit, item.kind == Tomulo::Items::Kind::Bucket);
        // Items that remove highlight what they would remove.
        bool removes = Tomulo::Items::removesWithLeftClick(item) || Tomulo::Items::removesWithRightClick(item);
        setHovered(hasHit && removes ? hit.sceneId : 0);

        const Tomulo::Building::Asset* asset = item.kind == Tomulo::Items::Kind::Placeable ? Tomulo::Building::findAsset(item.asset) : nullptr;
        glm::vec3 position;
        if (asset == nullptr || !hasHit || !Tomulo::Building::placementFor(hit, *asset, placeRotation, position)) {
            hideGhost();
        } else {
            // The server decides, but checking here too shows a red preview where it would say no.
            ghostValid = placed.canPlace(asset->id, position, placeRotation) == Tomulo::Building::Result::Ok && carried().totalWood() >= Tomulo::Building::woodCostOf(asset->id);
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
            ghost->transform = Tomulo::Building::transformFor(*asset, position, placeRotation);
            // A little bigger, so it doesn't flicker against what it touches.
            ghost->transform.scale *= 1.02f;
            ghost->snap();
            ghost->visible = true;
        }

        // Tools and the fist strike a player in reach under the cursor instead of digging.
        uint8_t weapon = 255;
        switch (item.kind) {
            case Tomulo::Items::Kind::Hand: weapon = static_cast<uint8_t>(Net::Weapon::Fist); break;
            case Tomulo::Items::Kind::Hammer: weapon = static_cast<uint8_t>(Net::Weapon::Hammer); break;
            case Tomulo::Items::Kind::Shovel: weapon = static_cast<uint8_t>(Net::Weapon::Shovel); break;
            case Tomulo::Items::Kind::Pickaxe: weapon = static_cast<uint8_t>(Net::Weapon::Pickaxe); break;
            case Tomulo::Items::Kind::Axe: weapon = static_cast<uint8_t>(Net::Weapon::Axe); break;
            default: break;
        }
        uint32_t strikeTarget = (weapon != 255 && aiming && net != nullptr && !overHotbar)
            ? playerUnderRay(origin, direction, hasHit ? hit.distance : 1.0e9f) : 0;
        if (strikeTarget == 0 && weapon != 255 && aiming && net != nullptr && !overHotbar && chickenView != nullptr) {
            // No player there: a chicken, maybe.
            if (const Tomulo::GameObject* self = ownPlayerObject()) {
                strikeTarget = chickenView->aliveUnderRay(origin, direction, self->transform.position, hasHit ? hit.distance : 1.0e9f);
            }
        }

        // Shovel and pickaxe: a marker where they would work, green when they can, red when out of
        // reach, the wrong material or the bag is full. Holding the left button keeps digging.
        // (Nothing is dug or put down while the inventory is open.)
        bool digging = Tomulo::Items::digs(item) && !inventoryOpen && !tradeOpen && strikeTarget == 0;
        // A stack of material selected on the hotbar is put down with the right button (G dumps a pile).
        const uint8_t placingMat = placingMaterial();
        const bool placing = placingMat != 0;
        Tomulo::GameObject* marker = markerId != 0 ? scene->findById(markerId) : nullptr;
        if (marker == nullptr) {
            marker = &scene->addObject("dig marker", nullptr, nullptr);
            marker->modelName = "models/cube.obj";
            marker->solid = false;
            bindRenderResources(*marker);
            markerId = marker->id;
        }
        marker->visible = false;
        if (placing && hasHit && hit.terrain) {
            bool inReach = glm::distance(reachOrigin(), hit.point) <= Tomulo::Terrain::Reach;
            marker->material = renderer->getAssets()->loadMaterial(inReach ? GhostValidMaterial : GhostInvalidMaterial);
            marker->transform = Tomulo::Transform(hit.point, glm::vec3(0.0f, 45.0f, 0.0f), glm::vec3(inReach ? 0.14f : 0.09f));
            marker->snap();
            marker->visible = true;
        } else if (digging && hasHit && hit.terrain) {
            Tomulo::Terrain::Tool tool = terrainTool(item);
            bool inReach = glm::distance(reachOrigin(), hit.point) <= Tomulo::Terrain::Reach;
            bool works = (hit.water ? tool == Tomulo::Terrain::Tool::Bucket : Tomulo::Terrain::toolWorks(tool, terrain.materialAt(hit.point, hit.normal))) && carried().roomAny() > 0;
            marker->material = renderer->getAssets()->loadMaterial(inReach && works ? GhostValidMaterial : GhostInvalidMaterial);
            marker->transform = Tomulo::Transform(hit.point, glm::vec3(0.0f, 45.0f, 0.0f), glm::vec3(inReach ? 0.14f : 0.09f));
            marker->snap();
            marker->visible = true;
        }
        // Shovel and pickaxe work at their own pace: holding the left button digs, a right click or
        // holding the right button still puts material down, holding G dumps small piles, and a
        // click while the tool is still busy is done as soon as it's ready. Refused tries wait
        // too, so they don't repeat every frame.
        double now = glfwGetTime();
        bool leftHeld = cameraController->mouseDown(GLFW_MOUSE_BUTTON_LEFT) && !overHotbar;
        if (strikeTarget != 0 && (leftPressed || leftHeld)) {
            if (now >= attackReadyTime) {
                net->sendAttack(strikeTarget, weapon);
                attackReadyTime = now + Net::MeleeSeconds;
                swingAge = 0.0;
                Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.6f);
            }
            leftPressed = false;
        }
        // With a stack selected the left button puts a small mound down, the right button dumps a pile.
        double stillX = 0.0, stillY = 0.0;
        bool dumpHeld = placing && cameraController->lookHeldStill(stillX, stillY);
        if (!digging && !placing) {
            toolQueued = false;
            toolQueuedPut = false;
        } else if (leftPressed) {
            toolQueued = true;
        } else if (placing && rightClicked) {
            toolQueuedPut = true;
            rightClicked = false;
        }
        bool wantDig = digging && (leftHeld || toolQueued);
        bool wantPut = placing && (leftHeld || toolQueued);
        bool wantDump = dumpHeld || toolQueuedPut;
        if ((digging || placing) && (wantDig || wantPut || wantDump) && now >= toolReadyTime) {
            toolQueued = false;
            toolQueuedPut = false;
            Tomulo::Building::RayHit useHit = hit;
            bool useHasHit = hasHit && aiming;
            if (dumpHeld && !wantDig && !wantPut) {
                // Holding the right button still: the view is captured, aim where it went down.
                glm::vec3 holdOrigin, holdDirection;
                useHasHit = rayThrough(stillX, stillY, holdOrigin, holdDirection)
                            && toolRaycast(holdOrigin, holdDirection, Tomulo::Building::MaxReach, useHit, item.kind == Tomulo::Items::Kind::Bucket);
            }
            uint8_t action = wantDig ? Net::TerrainRequestMessage::Dig : wantPut ? Net::TerrainRequestMessage::Place : Net::TerrainRequestMessage::Dump;
            if (action == Net::TerrainRequestMessage::Dump && !(useHasHit && useHit.terrain)) {
                // Dumping without aiming at the ground: on the ground 2 m in front of the player.
                glm::vec3 base = reachOrigin();
                glm::vec3 forward = camera->getFront();
                forward.y = 0.0f;
                forward = glm::length(forward) > 0.01f ? glm::normalize(forward) : glm::vec3(0.0f, 0.0f, -1.0f);
                glm::vec3 spot = base + forward * 2.0f;
                float ground = terrain.groundHeight(spot.x, spot.z, base.y + 1.0f);
                useHit = Tomulo::Building::RayHit();
                useHit.terrain = true;
                useHit.point = glm::vec3(spot.x, ground, spot.z);
                useHit.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                useHasHit = ground > -1000.0f;
            }
            if (useHasHit) {
                if (useHit.terrain) {
                    useTerrainTool(useHit, action);
                } else {
                    showMessage(wantDig ? "Aim at the ground to dig" : "Aim at the ground to put it down");
                }
                toolReadyTime = now + (action == Net::TerrainRequestMessage::Dig ? (item.kind == Tomulo::Items::Kind::Pickaxe ? Tomulo::Terrain::PickaxeSeconds : item.kind == Tomulo::Items::Kind::Bucket ? Tomulo::Terrain::BucketSeconds : Tomulo::Terrain::ShovelSeconds)
                                       : action == Net::TerrainRequestMessage::Place ? Tomulo::Terrain::PlaceSeconds : Tomulo::Terrain::DumpSeconds);
            }
        } else if (!digging && leftPressed && aiming) {
            useItem(origin, direction, false);
        }
        if (rightClicked) {
            glm::vec3 clickOrigin, clickDirection;
            if (rayThrough(clickX, clickY, clickOrigin, clickDirection)) {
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

    uint32_t Application::playerUnderRay(const glm::vec3& origin, const glm::vec3& direction, float blockedAt) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (net == nullptr || self == nullptr) {
            return 0;
        }
        uint32_t best = 0;
        float bestAlong = 1.0e9f;
        for (const auto& entry : net->getEntities()) {
            Tomulo::Transform transform;
            if (entry.first == net->getPlayerId() || !net->sample(entry.first, transform)) {
                continue;
            }
            if (glm::distance(transform.position, self->transform.position) > Net::MeleeReach) {
                continue;
            }
            // The player is a capsule: points from the feet to the head, the closest one to the ray.
            float t = 0.0f;
            float distance = 1.0e9f;
            for (int k = 0; k <= 8; k++) {
                const glm::vec3 point = transform.position + glm::vec3(0.0f, 0.15f + 1.45f * static_cast<float>(k) / 8.0f, 0.0f);
                const float along = glm::dot(point - origin, direction);
                if (along < 0.0f) {
                    continue;
                }
                const float off = glm::length(origin + direction * along - point);
                if (off < distance) {
                    distance = off;
                    t = along;
                }
            }
            if (distance <= 0.5f && t < blockedAt + 0.5f && t < bestAlong) {
                bestAlong = t;
                best = entry.first;
            }
        }
        return best;
    }

    bool Application::toolRaycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, Tomulo::Building::RayHit& hit, bool digging) {
        bool found = Tomulo::Building::raycast(*scene, origin, direction, maxDistance, hit, ghostSceneId, &terrain);
        if (!digging || terrain.waterTopAt(origin.x, origin.y, origin.z) > -1.0e8f) {
            return found;
        }
        // March until the ray enters water before it reaches the ground (or an object).
        const float limit = found ? hit.distance : maxDistance;
        for (float t = 0.15f; t < limit; t += 0.15f) {
            glm::vec3 p = origin + direction * t;
            float top = terrain.waterTopAt(p.x, p.y, p.z);
            if (top > -1.0e8f && p.y < top) {
                // The surface where the ray went in (it came from above, or from the side of poured water).
                glm::vec3 point = p;
                if (direction.y < -1e-4f) {
                    float entry = (top - origin.y) / direction.y;
                    if (entry > 0.0f && entry <= t) {
                        point = origin + direction * entry;
                    }
                }
                point.y = top;
                hit = Tomulo::Building::RayHit{0, true, point, glm::vec3(0.0f, 1.0f, 0.0f), glm::distance(origin, point), true};
                return true;
            }
        }
        return found;
    }

    void Application::useItem(const glm::vec3& origin, const glm::vec3& direction, bool secondary) {
        const Tomulo::Items::Item& item = hotbar.selected();
        if (Tomulo::Items::chops(item)) {
            if (!secondary) {
                chopTree(origin, direction);
            }
            return;
        }
        Tomulo::Building::RayHit hit;
        if (!toolRaycast(origin, direction, Tomulo::Building::MaxReach, hit, item.kind == Tomulo::Items::Kind::Bucket)) {
            return;
        }
        if (Tomulo::Items::digs(item)) {
            if (!secondary) {
                useTerrainTool(hit, Net::TerrainRequestMessage::Dig);
            }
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
        if (!secondary && asset != nullptr && Tomulo::Building::placementFor(hit, *asset, placeRotation, position)) {
            if (placed.canPlace(asset->id, position, placeRotation) == Tomulo::Building::Result::Ok) {
                uint32_t cost = Tomulo::Building::woodCostOf(asset->id);
                if (carried().totalWood() < cost) {
                    showMessage("Need " + std::to_string(cost) + " wood: chop trees with the axe (8)");
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.35f);
                    return;
                }
                requestPlace(asset->id, position, placeRotation);
            }
        }
    }

    void Application::requestPlace(const std::string& asset, const glm::vec3& position, const glm::vec3& rotation) {
        Tomulo::Audio::play(Tomulo::Sfx::Build, position, 0.8f);
        net->sendPlace(asset, position, rotation);
    }
    void Application::requestRemove(uint32_t id) {
        if (const Tomulo::Building::PlacedObject* object = placed.find(id)) {
            Tomulo::Audio::play(Tomulo::Sfx::Remove, object->position, 0.8f);
        }
        net->sendRemove(id);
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
        // The hand, hammer, shovel and pickaxe models are about 0.36 units tall.
        switch (item.kind) {
            case Tomulo::Items::Kind::Hammer: model = HammerModel; break;
            case Tomulo::Items::Kind::Shovel: model = ShovelModel; break;
            case Tomulo::Items::Kind::Pickaxe: model = PickaxeModel; break;
            case Tomulo::Items::Kind::Axe: model = AxeModel; break;
            case Tomulo::Items::Kind::Bucket: model = BucketModel; break;
            default: model = HandModel; break;
        }
        material = ItemsMaterial;
        fitScale = glm::vec3(1.0f / 0.36f);
    }

    void Application::createInventory() {
        using Tomulo::Terrain::InventorySlots;
        const char* slotMaterial = HudSlotMaterial;
        Tomulo::GameObject& panel = scene->addObject("inventory:panel", nullptr, nullptr);
        panel.modelName = HudQuadModel;
        panel.materialName = "textures/ui_panel.png";
        panel.solid = false;
        panel.visible = false;
        bindRenderResources(panel);
        inventoryPanelId = panel.id;
        for (uint32_t i = 0; i < InventorySlots; i++) {
            InventorySlotObjects slot;
            Tomulo::GameObject& frame = scene->addObject("inventory:slot", nullptr, nullptr);
            frame.modelName = HudQuadModel;
            frame.materialName = slotMaterial;
            frame.solid = false;
            frame.visible = false;
            bindRenderResources(frame);
            slot.frameId = frame.id;
            Tomulo::GameObject& icon = scene->addObject("inventory:icon", nullptr, nullptr);
            icon.modelName = "models/cube.obj";
            icon.materialName = Tomulo::DigEffects::materialTexture(Tomulo::Terrain::Soil);
            icon.solid = false;
            icon.visible = false;
            bindRenderResources(icon);
            slot.iconId = icon.id;
            for (int d = 0; d < 3; d++) {
                Tomulo::GameObject& digit = scene->addObject("inventory:digit", nullptr, nullptr);
                digit.modelName = "primitive:digit_0";
                digit.materialName = DigitsMaterial;
                digit.solid = false;
                digit.visible = false;
                bindRenderResources(digit);
                slot.digitIds.push_back(digit.id);
            }
            inventorySlots.push_back(slot);
        }
        for (int i = 0; i < 128; i++) {
            Tomulo::GameObject& glyph = scene->addObject("inventory:glyph", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            inventoryGlyphIds.push_back(glyph.id);
        }
        // The stack on the mouse.
        {
            Tomulo::GameObject& icon = scene->addObject("inventory:held", nullptr, nullptr);
            icon.modelName = "models/cube.obj";
            icon.materialName = Tomulo::DigEffects::materialTexture(Tomulo::Terrain::Soil);
            icon.solid = false;
            icon.visible = false;
            bindRenderResources(icon);
            heldIconId = icon.id;
            for (int d = 0; d < 3; d++) {
                Tomulo::GameObject& digit = scene->addObject("inventory:helddigit", nullptr, nullptr);
                digit.modelName = "primitive:digit_0";
                digit.materialName = DigitsMaterial;
                digit.solid = false;
                digit.visible = false;
                bindRenderResources(digit);
                heldDigitIds.push_back(digit.id);
            }
        }
    }

    // Where the layout of the inventory and hotbar is kept, per player (the amounts are the server's).
    static std::string bagFile(const std::string& player) {
        return "terraforge-inventory-" + player + ".txt";
    }

    uint8_t Application::placingMaterial() const {
        const size_t at = hotbar.getSelectedIndex();
        if (inventoryOpen || at >= barCells.size() || barCells[at].type != 2 || barCells[at].count == 0) {
            return 0;
        }
        return barCells[at].material;
    }

    void Application::saveBag() const {
        std::ofstream file(bagFile(config.playerName), std::ios::trunc);
        if (!file) {
            return;
        }
        file << "hotbar";
        for (size_t i = 0; i < hotbar.size(); i++) {
            file << " " << hotbar.slot(i).id;
        }
        file << "\n";
        for (size_t i = 0; i < barCells.size(); i++) {
            if (barCells[i].type >= 2) {
                file << "bar " << i << " " << static_cast<int>(barCells[i].type) << " " << static_cast<int>(barCells[i].material) << " " << barCells[i].count << "\n";
            }
        }
        for (size_t i = 0; i < bagCells.size(); i++) {
            const BagCell& cell = bagCells[i];
            if (cell.type != 0) {
                file << "bag " << i << " " << static_cast<int>(cell.type) << " " << (cell.tool.empty() ? "-" : cell.tool) << " " << static_cast<int>(cell.material) << " " << cell.count << "\n";
            }
        }
    }

    void Application::loadBag() {
        bagCells.assign(Tomulo::Terrain::InventorySlots, BagCell());
        barCells.assign(hotbar.size(), BagCell());
        std::ifstream file(bagFile(config.playerName));
        std::string word;
        while (file >> word) {
            if (word == "hotbar") {
                std::vector<std::string> ids;
                std::string rest;
                std::getline(file, rest);
                std::istringstream line(rest);
                std::string id;
                while (line >> id) {
                    ids.push_back(id);
                }
                // Only tools that exist; the number of slots stays.
                for (size_t i = 0; i < ids.size() && i < hotbar.size(); i++) {
                    if (Tomulo::Items::find(ids[i]) == nullptr) {
                        ids[i] = "hand";
                    }
                }
                ids.resize(hotbar.size(), "hand");
                hotbar.setSlots(ids);
            } else if (word == "bar" || word == "bag") {
                size_t index = 0;
                int type = 0, material = 0;
                std::string tool;
                uint32_t count = 0;
                file >> index >> type;
                if (word == "bag") {
                    file >> tool;
                }
                file >> material >> count;
                BagCell cell;
                cell.type = static_cast<uint8_t>(type);
                cell.tool = tool == "-" ? std::string() : tool;
                cell.material = static_cast<uint8_t>(material);
                if (type == 3 && (material < Tomulo::Terrain::MaterialCount || material >= Tomulo::Terrain::MaterialCount + Tomulo::Terrain::WoodKinds)) {
                    // Saved before there were kinds of wood: it was oak.
                    cell.material = Tomulo::Terrain::woodItem(0);
                }
                cell.count = count;
                if (type == 4 && (material < Tomulo::Terrain::lootItem(0) || material >= Tomulo::Terrain::lootItem(0) + Tomulo::Terrain::LootKinds)) {
                    type = 0;
                }
                const bool valid = file && type >= 1 && type <= 4 && (type != 1 || Tomulo::Items::find(cell.tool) != nullptr)
                    && (type != 2 || (material > 0 && material < Tomulo::Terrain::MaterialCount)) && count > 0 && count <= Tomulo::Terrain::StackSize;
                if (valid && word == "bar" && index < barCells.size() && type >= 2) {
                    barCells[index] = cell;
                } else if (valid && word == "bag" && index < bagCells.size()) {
                    bagCells[index] = cell;
                }
            } else {
                std::string rest;
                std::getline(file, rest);
            }
        }
    }

    void Application::syncBag(const Tomulo::Terrain::Inventory& carrying) {
        using Tomulo::Terrain::StackSize;
        bagCells.resize(Tomulo::Terrain::InventorySlots);
        barCells.resize(hotbar.size());
        std::vector<uint8_t> kinds;
        for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
            kinds.push_back(static_cast<uint8_t>(m));
        }
        for (int wood = 0; wood < Tomulo::Terrain::WoodKinds; wood++) {
            kinds.push_back(Tomulo::Terrain::woodItem(wood));
        }
        for (int loot = 0; loot < Tomulo::Terrain::LootKinds; loot++) {
            kinds.push_back(Tomulo::Terrain::lootItem(loot));
        }
        for (uint8_t kind : kinds) {
            const uint8_t type = kind >= Tomulo::Terrain::lootItem(0) ? 4 : kind >= Tomulo::Terrain::MaterialCount ? 3 : 2;
            const uint32_t wanted = carrying.items(kind);
            auto matches = [&](const BagCell& c) { return c.type == type && c.material == kind; };
            uint32_t have = 0;
            for (const BagCell& c : bagCells) {
                if (matches(c)) have += c.count;
            }
            for (const BagCell& c : barCells) {
                if (matches(c)) have += c.count;
            }
            if (matches(heldCell)) have += heldCell.count;
            // Less than we have (put down, used): the held stack and the last slots give.
            if (have > wanted && matches(heldCell)) {
                const uint32_t take = std::min(heldCell.count, have - wanted);
                heldCell.count -= take;
                have -= take;
                if (heldCell.count == 0) heldCell = BagCell();
            }
            for (size_t n = bagCells.size(); n-- > 0 && have > wanted;) {
                if (!matches(bagCells[n])) continue;
                const uint32_t take = std::min(bagCells[n].count, have - wanted);
                bagCells[n].count -= take;
                have -= take;
                if (bagCells[n].count == 0) bagCells[n] = BagCell();
            }
            for (size_t n = barCells.size(); n-- > 0 && have > wanted;) {
                if (!matches(barCells[n])) continue;
                const uint32_t take = std::min(barCells[n].count, have - wanted);
                barCells[n].count -= take;
                have -= take;
                if (barCells[n].count == 0) barCells[n] = BagCell();
            }
            // More (dug, chopped): fill the part full stacks, then the empty slots.
            for (int pass = 0; pass < 2 && have < wanted; pass++) {
                for (BagCell& c : bagCells) {
                    if (have >= wanted) break;
                    if (pass == 0 ? (!matches(c) || c.count >= StackSize) : c.type != 0) continue;
                    if (pass == 1) {
                        c.type = type;
                        c.material = kind;
                        c.count = 0;
                    }
                    const uint32_t add = std::min(StackSize - c.count, wanted - have);
                    c.count += add;
                    have += add;
                }
            }
        }
    }

    static std::string upperCase(std::string text) {
        for (char& c : text) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return text;
    }

    std::string Application::cellName(const BagCell& cell) const {
        if (cell.type == 1) {
            const Tomulo::Items::Item* item = Tomulo::Items::find(cell.tool);
            return item != nullptr ? upperCase(item->displayName) : std::string();
        }
        if (cell.type == 2) {
            std::string name = upperCase(Tomulo::Terrain::carriedName(cell.material));
            // A part used item counts as one in the slot; the exact amount is on the last stack of the material.
            const Tomulo::Terrain::Inventory carrying = carried();
            const float exact = static_cast<float>(carrying.units[cell.material]) / static_cast<float>(Tomulo::Terrain::itemUnits(cell.material));
            const float partial = static_cast<float>(carrying.items(cell.material)) - exact;
            const BagCell* last = nullptr;
            for (const BagCell& c : bagCells) {
                if (c.type == 2 && c.material == cell.material) last = &c;
            }
            if (last == nullptr) {
                for (const BagCell& c : barCells) {
                    if (c.type == 2 && c.material == cell.material) last = &c;
                }
            }
            const float shown = static_cast<float>(cell.count) - (&cell == last ? partial : 0.0f);
            std::ostringstream text;
            text << name << " " << std::fixed << std::setprecision(1) << std::max(0.0f, shown);
            return text.str();
        }
        if (cell.type == 4) {
            return upperCase(Tomulo::Terrain::lootName(cell.material - Tomulo::Terrain::lootItem(0)));
        }
        return cell.type == 3 ? upperCase(Tomulo::Terrain::woodName(cell.material - Tomulo::Terrain::MaterialCount)) + " WOOD" : std::string();
    }

    std::string Application::hotbarName(size_t slot) const {
        if (slot >= hotbar.size() || hotbar.slot(slot).kind == Tomulo::Items::Kind::Hand) {
            return std::string();
        }
        return upperCase(hotbar.slot(slot).displayName);
    }

    void Application::updateTooltip() {
        std::string text = tooltipText;
        tooltipText.clear();
        int width = 0, height = 0;
        glfwGetWindowSize(renderer->getWindow(), &width, &height);
        double mouseX = 0.0, mouseY = 0.0;
        glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
        const float distance = 0.1f;
        const float half = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
        const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
        const float ndcX = width > 0 ? static_cast<float>(mouseX / width * 2.0 - 1.0) : 0.0f;
        const float ndcY = height > 0 ? static_cast<float>(1.0 - mouseY / height * 2.0) : 0.0f;
        const glm::vec3 front = camera->getFront();
        const glm::vec3 right = camera->getRight();
        const glm::vec3 up = glm::normalize(glm::cross(right, front));
        if (!inventoryOpen && !tradeOpen && !menuOpen && !cameraController->isLooking() && width > 0 && height > 0) {
            // The hotbar slot under the mouse.
            const float hudHalf = hudDistance * std::tan(glm::radians(camera->getFov()) * 0.5f);
            const glm::vec3 point = camera->getPosition() + front * hudDistance + right * (ndcX * hudHalf * aspect) + up * (ndcY * hudHalf);
            for (size_t i = 0; i < hudSlotCenters.size(); i++) {
                const glm::vec3 d = point - hudSlotCenters[i];
                if (std::fabs(glm::dot(d, right)) <= hudSlotSize * 0.5f && std::fabs(glm::dot(d, up)) <= hudSlotSize * 0.5f) {
                    text = i < barCells.size() && barCells[i].type >= 2 ? cellName(barCells[i]) : hotbarName(i);
                    break;
                }
            }
        }
        const float glyphHeight = half * 0.075f;
        const float glyphWidth = glyphHeight * (24.0f / 32.0f);
        const size_t length = std::min(text.size(), tooltipGlyphIds.size());
        // Below and to the right of the pointer, kept on screen.
        const float textWidth = glyphWidth * static_cast<float>(length);
        float x = ndcX * half * aspect + glyphHeight * 0.8f;
        x = std::min(x, half * aspect - textWidth - glyphHeight * 0.3f);
        const float y = std::max(ndcY * half - glyphHeight * 1.2f, -half + glyphHeight);
        const glm::vec3 origin = camera->getPosition() + front * distance;
        const glm::mat3 facing(right, up, -front);
        for (size_t g = 0; g < tooltipGlyphIds.size(); g++) {
            Tomulo::GameObject* glyph = scene->findById(tooltipGlyphIds[g]);
            if (glyph == nullptr) {
                continue;
            }
            glyph->visible = g < length;
            if (g >= length) {
                continue;
            }
            const size_t cell = HudFontChars.find(text[g]);
            const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
            if (glyph->modelName != model) {
                glyph->modelName = model;
                glyph->model = resolveModel(model);
            }
            glyph->transform = Tomulo::Transform(origin + right * (x + (static_cast<float>(g) + 0.5f) * glyphWidth) + up * y, eulerYXZ(facing), glm::vec3(glyphWidth, glyphHeight, 1.0f));
            glyph->snap();
        }
    }

    void Application::updateInventory() {
        if (inventoryPanelId == 0 || !inventoryReceived) {
            return;
        }
        if (!inventoryOpen) {
            // Closed with a stack on the mouse: a tool goes to the first free slot, material back to the bag (syncBag).
            if (heldCell.type == 1) {
                for (BagCell& cell : bagCells) {
                    if (cell.type == 0) {
                        cell = heldCell;
                        bagDirty = true;
                        break;
                    }
                }
            }
            heldCell = BagCell();
            if (wasInventoryOpen && bagDirty) {
                saveBag();
                bagDirty = false;
            }
        }
        wasInventoryOpen = inventoryOpen;
        const Tomulo::Terrain::Inventory carrying = carried();
        syncBag(carrying);
        auto show = [&](uint32_t id, bool on) {
            if (Tomulo::GameObject* object = scene->findById(id)) {
                object->visible = on;
            }
        };
        if (!inventoryOpen) {
            show(inventoryPanelId, false);
            for (const InventorySlotObjects& slot : inventorySlots) {
                show(slot.frameId, false);
                show(slot.iconId, false);
                for (uint32_t id : slot.digitIds) show(id, false);
            }
            for (uint32_t id : inventoryGlyphIds) show(id, false);
            show(heldIconId, false);
            for (uint32_t id : heldDigitIds) show(id, false);
            return;
        }
        // The panel: a grid of 8 x 5 in the middle of the screen, in front of the HUD.
        const float distance = 0.15f;
        const float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
        const float screen = 2.0f * halfHeight;
        const int columns = 8;
        const int rows = static_cast<int>((inventorySlots.size() + columns - 1) / columns);
        const float slotSize = screen * 0.1f;
        const float gap = slotSize * 0.12f;
        const float gridWidth = columns * slotSize + (columns - 1) * gap;
        const float gridHeight = rows * slotSize + (rows - 1) * gap;
        const float panelWidth = gridWidth + slotSize * 1.0f;
        const float panelHeight = gridHeight + slotSize * 2.1f;
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        glm::mat3 facing(right, up, -front);
        const glm::vec3 eye = camera->getPosition();
        const glm::vec3 center = eye + front * distance;
        // Something drawn at the plane of the panel, `forward` meters nearer to the camera (scaled to look the same size).
        auto put = [&](uint32_t id, const glm::vec3& point, float forward, float w, float h) {
            Tomulo::GameObject* object = scene->findById(id);
            if (object == nullptr) {
                return;
            }
            const float closer = (distance - forward) / distance;
            object->transform = Tomulo::Transform(eye + (point - eye) * closer, eulerYXZ(facing), glm::vec3(w * closer, h * closer, 1.0f));
            object->snap();
            object->visible = true;
        };
        put(inventoryPanelId, center, -0.004f, panelWidth, panelHeight);

        // The mouse on the plane at a distance from the camera.
        int windowWidth = 0, windowHeight = 0;
        glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
        double mouseX = 0.0, mouseY = 0.0;
        glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
        const float ndcX = windowWidth > 0 ? static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) : 0.0f;
        const float ndcY = windowHeight > 0 ? static_cast<float>(1.0 - mouseY / windowHeight * 2.0) : 0.0f;
        const float aspect = windowHeight > 0 ? static_cast<float>(windowWidth) / static_cast<float>(windowHeight) : 1.0f;
        auto mouseAt = [&](float planeDistance) {
            const float half = planeDistance * std::tan(glm::radians(camera->getFov()) * 0.5f);
            return eye + front * planeDistance + right * (ndcX * half * aspect) + up * (ndcY * half);
        };
        auto inside = [&](const glm::vec3& point, const glm::vec3& slotCenter, float size) {
            const glm::vec3 d = point - slotCenter;
            return std::fabs(glm::dot(d, right)) <= size * 0.5f && std::fabs(glm::dot(d, up)) <= size * 0.5f;
        };

        const glm::vec3 gridTop = center + up * (gridHeight * 0.5f - slotSize * 0.5f - slotSize * 0.15f) - right * (gridWidth * 0.5f - slotSize * 0.5f);
        const glm::vec3 mouseOnPanel = mouseAt(distance);
        int hoverBag = -1;
        std::vector<glm::vec3> spots(inventorySlots.size());
        for (size_t i = 0; i < inventorySlots.size(); i++) {
            spots[i] = gridTop + right * (static_cast<float>(i % columns) * (slotSize + gap)) - up * (static_cast<float>(i / columns) * (slotSize + gap));
            if (inside(mouseOnPanel, spots[i], slotSize)) {
                hoverBag = static_cast<int>(i);
            }
        }
        int hoverBar = -1;
        const glm::vec3 mouseOnBar = mouseAt(hudDistance);
        for (size_t i = 0; i < hudSlotCenters.size(); i++) {
            if (inside(mouseOnBar, hudSlotCenters[i], hudSlotSize)) {
                hoverBar = static_cast<int>(i);
            }
        }

        // Clicks: left picks a stack up and puts it down (the same material joins, another is swapped), right takes half
        // and puts one down. Only tools go on the hotbar.
        const bool leftClick = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        const bool rightClick = cameraController->mousePressed(GLFW_MOUSE_BUTTON_RIGHT);
        if ((leftClick || rightClick) && (hoverBag >= 0 || hoverBar >= 0)) {
            const bool bar = hoverBar >= 0;
            const size_t at = static_cast<size_t>(bar ? hoverBar : hoverBag);
            auto getCell = [&]() {
                if (!bar) {
                    return bagCells[at];
                }
                if (barCells[at].type >= 2) {
                    return barCells[at];
                }
                BagCell cell;
                const Tomulo::Items::Item& item = hotbar.slot(at);
                if (item.kind != Tomulo::Items::Kind::Hand) {
                    cell.type = 1;
                    cell.tool = item.id;
                    cell.count = 1;
                }
                return cell;
            };
            auto setCell = [&](const BagCell& cell) {
                bagDirty = true;
                if (!bar) {
                    bagCells[at] = cell;
                    return;
                }
                // A stack of material on the hotbar leaves the slot's tool the empty hand.
                barCells[at] = cell.type >= 2 ? cell : BagCell();
                std::vector<std::string> ids;
                for (size_t n = 0; n < hotbar.size(); n++) {
                    ids.push_back(n == at ? (cell.type == 1 ? cell.tool : std::string("hand")) : hotbar.slot(n).id);
                }
                hotbar.setSlots(ids);
            };
            auto sameKind = [](const BagCell& a, const BagCell& b) {
                return a.type == b.type && (a.type == 1 ? a.tool == b.tool : a.material == b.material);
            };
            BagCell target = getCell();
            const uint32_t stack = Tomulo::Terrain::StackSize;
            bool done = true;
            if (heldCell.type == 0) {
                if (target.type == 0) {
                    done = false;
                } else {
                    BagCell taken = target;
                    if (rightClick && target.type >= 2 && target.count > 1) {
                        taken.count = (target.count + 1) / 2;
                        target.count -= taken.count;
                    } else {
                        target = BagCell();
                    }
                    heldCell = taken;
                    setCell(target);
                }
            } else if (rightClick && heldCell.type >= 2 && (target.type == 0 || sameKind(target, heldCell)) && target.count < stack) {
                if (target.type == 0) {
                    target = heldCell;
                    target.count = 0;
                }
                target.count++;
                heldCell.count--;
                if (heldCell.count == 0) heldCell = BagCell();
                setCell(target);
            } else if (heldCell.type >= 2 && sameKind(target, heldCell)) {
                const uint32_t move = std::min(stack - target.count, heldCell.count);
                target.count += move;
                heldCell.count -= move;
                if (heldCell.count == 0) heldCell = BagCell();
                setCell(target);
            } else {
                setCell(heldCell);
                heldCell = target;
            }
            if (done) {
                Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.25f);
            }
        }

        // The name of what is under the mouse (nothing while a stack is carried).
        tooltipText.clear();
        if (heldCell.type == 0) {
            const BagCell* hovered = hoverBag >= 0 ? &bagCells[static_cast<size_t>(hoverBag)] : nullptr;
            if (hoverBar >= 0) {
                hovered = static_cast<size_t>(hoverBar) < barCells.size() ? &barCells[static_cast<size_t>(hoverBar)] : nullptr;
                tooltipText = hovered != nullptr && hovered->type >= 2 ? cellName(*hovered) : hotbarName(static_cast<size_t>(hoverBar));
            } else if (hovered != nullptr) {
                tooltipText = cellName(*hovered);
            }
        }

        const float digitWidth = slotSize * 0.2f;
        const float digitHeight = slotSize * 0.32f;
        // A stack in a slot (or on the mouse, `lift` meters nearer): the icon and the count.
        auto drawCell = [&](const BagCell& cell, uint32_t iconId, const std::vector<uint32_t>& digitIds, const glm::vec3& spot, float lift) {
            const bool filled = cell.type != 0;
            if (Tomulo::GameObject* icon = scene->findById(iconId)) {
                icon->visible = filled;
                if (filled) {
                    std::string model = "models/cube.obj";
                    std::string material;
                    glm::vec3 fit(slotSize * 0.46f);
                    float lower = slotSize * 0.1f;
                    if (cell.type == 1) {
                        glm::vec3 itemScale(1.0f);
                        const Tomulo::Items::Item* item = Tomulo::Items::find(cell.tool);
                        if (item != nullptr) {
                            itemVisual(*item, model, material, itemScale);
                            fit = itemScale * (slotSize * 0.66f);
                            lower = 0.0f;
                        }
                    } else if (cell.type == 4) {
                        // A drumstick or a feather, upright like the tools.
                        model = lootModel(cell.material);
                        material = PlayerMaterial;
                        fit = glm::vec3(slotSize * 0.62f / 0.36f);
                        lower = 0.0f;
                    } else {
                        material = cell.type == 3 ? woodTexture(cell.material) : Tomulo::DigEffects::materialTexture(cell.material);
                    }
                    if (icon->modelName != model) {
                        icon->modelName = model;
                        icon->model = resolveModel(model);
                    }
                    if (icon->materialName != material) {
                        icon->materialName = material;
                        icon->material = renderer->getAssets()->loadMaterial(material);
                    }
                    glm::mat3 tilt = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(25.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
                    glm::mat3 turn = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(40.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
                    const float closer = (distance - slotSize * 0.5f - lift) / distance;
                    const glm::vec3 iconCenter = spot + up * lower;
                    icon->transform = Tomulo::Transform(eye + (iconCenter - eye) * closer, eulerYXZ(facing * tilt * turn), fit * closer);
                    icon->snap();
                }
            }
            const std::string text = cell.type >= 2 ? std::to_string(std::min<uint32_t>(cell.count, 999)) : std::string();
            for (size_t d = 0; d < digitIds.size(); d++) {
                Tomulo::GameObject* digit = scene->findById(digitIds[d]);
                if (digit == nullptr) {
                    continue;
                }
                // Right aligned in the lower part of the slot.
                const int index = static_cast<int>(d) - (3 - static_cast<int>(text.size()));
                const bool on = !text.empty() && index >= 0;
                digit->visible = on;
                if (!on) {
                    continue;
                }
                const std::string model = "primitive:digit_" + std::to_string(text[static_cast<size_t>(index)] - '0');
                if (digit->modelName != model) {
                    digit->modelName = model;
                    digit->model = resolveModel(model);
                }
                const glm::vec3 where = spot + right * (slotSize * 0.5f - slotSize * 0.1f - (2.5f - static_cast<float>(d)) * digitWidth) - up * (slotSize * 0.5f - slotSize * 0.2f);
                put(digitIds[d], where, 0.002f + lift, digitWidth, digitHeight);
            }
        };
        for (size_t i = 0; i < inventorySlots.size(); i++) {
            const InventorySlotObjects& slot = inventorySlots[i];
            const BagCell& cell = bagCells[i];
            put(slot.frameId, spots[i], -0.002f, slotSize, slotSize);
            if (Tomulo::GameObject* frame = scene->findById(slot.frameId)) {
                // The hovered slot, and the stacks of the material that is put down (right click, G), are marked.
                const bool marked = static_cast<int>(i) == hoverBag || (cell.type == 2 && cell.material == selectedMaterial);
                frame->material = renderer->getAssets()->loadMaterial(marked ? HudSelectedMaterial : HudSlotMaterial);
            }
            drawCell(cell, slot.iconId, slot.digitIds, spots[i], 0.0f);
        }
        drawCell(heldCell, heldIconId, heldDigitIds, mouseOnPanel, 0.012f);
        // The title and the hint.
        auto line = [&](size_t first, const std::string& text, float y, float height) {
            const float width = height * 0.75f;
            for (size_t g = 0; g < 64 && first + g < inventoryGlyphIds.size(); g++) {
                if (g >= text.size()) {
                    show(inventoryGlyphIds[first + g], false);
                    continue;
                }
                const size_t cell = HudFontChars.find(text[g]);
                Tomulo::GameObject* glyph = scene->findById(inventoryGlyphIds[first + g]);
                if (glyph == nullptr) {
                    continue;
                }
                const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
                const float left = -width * static_cast<float>(text.size()) * 0.5f;
                put(inventoryGlyphIds[first + g], center + right * (left + width * (static_cast<float>(g) + 0.5f)) + up * y, 0.002f, width, height);
            }
        };
        std::ostringstream title;
        title << "INVENTORY   " << carrying.slotsUsed() << " / " << Tomulo::Terrain::InventorySlots << " SLOTS";
        line(0, title.str(), gridHeight * 0.5f + slotSize * 0.6f, slotSize * 0.34f);
        line(64, "LEFT: TAKE OR PUT   RIGHT: HALF OR ONE   I: CLOSE", -(gridHeight * 0.5f + slotSize * 0.55f), slotSize * 0.24f);
    }


    // ---- Trading ----
    // Kinds in a trade: the materials 1 to 10 and the kinds of wood (woodItem), as in Net::TradeOffer.
    static const size_t TradeKinds = static_cast<size_t>(Tomulo::Terrain::MaterialCount - 1 + Tomulo::Terrain::WoodKinds);
    static const size_t TradeLineGlyphs = 64;

    static std::string tradeKindName(uint8_t kind) {
        return kind >= Tomulo::Terrain::MaterialCount ? upperCase(Tomulo::Terrain::woodName(kind - Tomulo::Terrain::MaterialCount)) + " WOOD" : upperCase(Tomulo::Terrain::carriedName(kind));
    }

    void Application::createTrade() {
        Tomulo::GameObject& panel = scene->addObject("trade:panel", nullptr, nullptr);
        panel.modelName = HudQuadModel;
        panel.materialName = "textures/ui_panel.png";
        panel.solid = false;
        panel.visible = false;
        bindRenderResources(panel);
        tradePanelId = panel.id;
        for (size_t i = 0; i < 3 * TradeKinds; i++) {
            TradeSlotObjects slot;
            Tomulo::GameObject& frame = scene->addObject("trade:slot", nullptr, nullptr);
            frame.modelName = HudQuadModel;
            frame.materialName = HudSlotMaterial;
            frame.solid = false;
            frame.visible = false;
            bindRenderResources(frame);
            slot.frameId = frame.id;
            Tomulo::GameObject& icon = scene->addObject("trade:icon", nullptr, nullptr);
            icon.modelName = "models/cube.obj";
            icon.materialName = Tomulo::DigEffects::materialTexture(Tomulo::Terrain::Soil);
            icon.solid = false;
            icon.visible = false;
            bindRenderResources(icon);
            slot.iconId = icon.id;
            for (int d = 0; d < 3; d++) {
                Tomulo::GameObject& digit = scene->addObject("trade:digit", nullptr, nullptr);
                digit.modelName = "primitive:digit_0";
                digit.materialName = DigitsMaterial;
                digit.solid = false;
                digit.visible = false;
                bindRenderResources(digit);
                slot.digitIds.push_back(digit.id);
            }
            tradeSlots.push_back(slot);
        }
        for (size_t i = 0; i < 6 * TradeLineGlyphs; i++) {
            Tomulo::GameObject& glyph = scene->addObject("trade:glyph", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            tradeGlyphIds.push_back(glyph.id);
        }
    }

    void Application::applyTradeState(const Net::TradeStateMessage& state) {
        const bool wasOpen = tradeOpen;
        const uint8_t before = tradeState.state;
        tradeState = state;
        tradeOpen = state.state == Net::TradeStateMessage::Open;
        tradeMine.clear();
        for (const Net::TradeOffer& entry : state.yourOffer) {
            tradeMine[entry.kind] = entry.items;
        }
        if (tradeOpen && !wasOpen) {
            // The window takes the place of the inventory.
            inventoryOpen = false;
            showMessage("Trade with " + state.partnerName + ": click your items to offer them, Enter confirms, B cancels", 6.0);
        }
        if (state.state == Net::TradeStateMessage::InvitedByPartner && before != state.state) {
            showMessage(state.partnerName + " wants to trade: B accepts, N declines", 10.0);
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.5f);
        } else if (state.state == Net::TradeStateMessage::InviteSent && before != state.state) {
            showMessage("Trade request sent to " + state.partnerName + " (B cancels)", 6.0);
        }
        switch (state.event) {
            case Net::TradeStateMessage::EventDone:
                showMessage("Trade done", 3.0);
                Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.6f);
                break;
            case Net::TradeStateMessage::EventPartnerCancelled:
                showMessage("Trade cancelled", 3.0);
                break;
            case Net::TradeStateMessage::EventFailed:
                showMessage("Trade failed: the items changed, or there is no room in a bag. Nothing moved", 5.0);
                break;
            case Net::TradeStateMessage::EventTooFar:
                showMessage("Too far away to trade: get closer", 3.0);
                break;
            case Net::TradeStateMessage::EventBusy:
                showMessage("Already trading", 3.0);
                break;
            default:
                break;
        }
    }

    void Application::handleTradeKeys() {
        if (net == nullptr) {
            return;
        }
        if (cameraController->keyPressed(GLFW_KEY_N) && tradeState.state == Net::TradeStateMessage::InvitedByPartner) {
            net->sendTrade(Net::TradeRequestMessage::Cancel, tradeState.partner);
        }
        if (cameraController->keyPressed(GLFW_KEY_ENTER) && tradeOpen) {
            net->sendTrade(tradeState.youConfirmed ? Net::TradeRequestMessage::Unconfirm : Net::TradeRequestMessage::Confirm, tradeState.partner);
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
        }
        if (!cameraController->keyPressed(GLFW_KEY_B)) {
            return;
        }
        if (tradeState.state == Net::TradeStateMessage::InvitedByPartner) {
            net->sendTrade(Net::TradeRequestMessage::Accept, tradeState.partner);
        } else if (tradeState.state != Net::TradeStateMessage::None) {
            net->sendTrade(Net::TradeRequestMessage::Cancel, tradeState.partner);
        } else {
            // The nearest other player within reach.
            const Tomulo::GameObject* self = ownPlayerObject();
            if (self == nullptr) {
                return;
            }
            uint32_t nearest = 0;
            float best = Net::TradeRange - 1.0f;
            for (const auto& entry : net->getEntities()) {
                Tomulo::Transform transform;
                if (entry.first == net->getPlayerId() || !net->sample(entry.first, transform)) {
                    continue;
                }
                const float distance = glm::distance(transform.position, self->transform.position);
                if (distance < best) {
                    best = distance;
                    nearest = entry.first;
                }
            }
            if (nearest == 0) {
                showMessage("Nobody close enough to trade with");
            } else {
                net->sendTrade(Net::TradeRequestMessage::Invite, nearest);
            }
        }
    }

    void Application::updateTrade() {
        if (tradePanelId == 0) {
            return;
        }
        auto show = [&](uint32_t id, bool on) {
            if (Tomulo::GameObject* object = scene->findById(id)) {
                object->visible = on;
            }
        };
        if (!tradeOpen) {
            if (tradeShown) {
                show(tradePanelId, false);
                for (const TradeSlotObjects& slot : tradeSlots) {
                    show(slot.frameId, false);
                    show(slot.iconId, false);
                    for (uint32_t id : slot.digitIds) show(id, false);
                }
                for (uint32_t id : tradeGlyphIds) show(id, false);
                tradeShown = false;
            }
            return;
        }
        tradeShown = true;
        const Tomulo::Terrain::Inventory carrying = carried();
        const float distance = 0.15f;
        const float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
        const float screen = 2.0f * halfHeight;
        const float slotSize = screen * 0.075f * 11.0f / static_cast<float>(TradeKinds);
        const float gap = slotSize * 0.12f;
        const int columns = static_cast<int>(TradeKinds);
        const float gridWidth = columns * slotSize + (columns - 1) * gap;
        const float rowStep = slotSize * 1.9f;
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        glm::mat3 facing(right, up, -front);
        const glm::vec3 eye = camera->getPosition();
        const glm::vec3 center = eye + front * distance;
        auto put = [&](uint32_t id, const glm::vec3& point, float forward, float w, float h) {
            Tomulo::GameObject* object = scene->findById(id);
            if (object == nullptr) {
                return;
            }
            const float closer = (distance - forward) / distance;
            object->transform = Tomulo::Transform(eye + (point - eye) * closer, eulerYXZ(facing), glm::vec3(w * closer, h * closer, 1.0f));
            object->snap();
            object->visible = true;
        };
        put(tradePanelId, center, -0.004f, gridWidth + slotSize * 1.2f, slotSize * 7.4f);

        int windowWidth = 0, windowHeight = 0;
        glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
        double mouseX = 0.0, mouseY = 0.0;
        glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
        const float ndcX = windowWidth > 0 ? static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) : 0.0f;
        const float ndcY = windowHeight > 0 ? static_cast<float>(1.0 - mouseY / windowHeight * 2.0) : 0.0f;
        const float aspect = windowHeight > 0 ? static_cast<float>(windowWidth) / static_cast<float>(windowHeight) : 1.0f;
        const glm::vec3 mouse = eye + front * distance + right * (ndcX * halfHeight * aspect) + up * (ndcY * halfHeight);

        // What each row shows, per kind: their offer, our offer, and what we carry that is not offered yet.
        auto heldOf = [&](uint8_t kind) { return carrying.items(kind); };
        std::map<uint8_t, uint32_t> theirs;
        for (const Net::TradeOffer& entry : tradeState.partnerOffer) {
            theirs[entry.kind] = entry.items;
        }
        auto amount = [&](int row, uint8_t kind) -> uint32_t {
            if (row == 0) {
                auto found = theirs.find(kind);
                return found != theirs.end() ? found->second : 0;
            }
            auto mineFound = tradeMine.find(kind);
            const uint32_t mine = mineFound != tradeMine.end() ? mineFound->second : 0;
            return row == 1 ? mine : (heldOf(kind) > mine ? heldOf(kind) - mine : 0);
        };
        auto spotOf = [&](int row, int column) {
            return center + up * (rowStep * static_cast<float>(1 - row)) + right * ((static_cast<float>(column) - (columns - 1) * 0.5f) * (slotSize + gap));
        };
        int hoverRow = -1, hoverColumn = -1;
        for (int row = 0; row < 3; row++) {
            for (int column = 0; column < columns; column++) {
                const glm::vec3 d = mouse - spotOf(row, column);
                if (std::fabs(glm::dot(d, right)) <= slotSize * 0.5f && std::fabs(glm::dot(d, up)) <= slotSize * 0.5f) {
                    hoverRow = row;
                    hoverColumn = column;
                }
            }
        }
        // Clicks: left one, right ten, shift all. In the lower row they move items into the offer, in the middle one back.
        const bool leftClick = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        const bool rightClick = cameraController->mousePressed(GLFW_MOUSE_BUTTON_RIGHT);
        const bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
        if ((leftClick || rightClick) && hoverRow >= 1 && net != nullptr) {
            const uint8_t kind = static_cast<uint8_t>(hoverColumn + 1);
            const uint32_t step = rightClick ? 10 : 1;
            uint32_t mine = tradeMine.count(kind) != 0 ? tradeMine[kind] : 0;
            if (hoverRow == 2) {
                mine = std::min(heldOf(kind), shift ? heldOf(kind) : mine + step);
            } else {
                mine = shift || mine <= step ? 0 : mine - step;
            }
            if (mine == 0) {
                tradeMine.erase(kind);
            } else {
                tradeMine[kind] = mine;
            }
            std::vector<Net::TradeOffer> offer;
            for (const auto& entry : tradeMine) {
                offer.push_back({entry.first, entry.second});
            }
            net->sendTrade(Net::TradeRequestMessage::Offer, tradeState.partner, offer);
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.25f);
        }

        tooltipText.clear();
        const float digitWidth = slotSize * 0.2f;
        const float digitHeight = slotSize * 0.32f;
        for (int row = 0; row < 3; row++) {
            for (int column = 0; column < columns; column++) {
                const uint8_t kind = static_cast<uint8_t>(column + 1);
                const uint32_t count = amount(row, kind);
                const TradeSlotObjects& slot = tradeSlots[static_cast<size_t>(row) * TradeKinds + static_cast<size_t>(column)];
                const glm::vec3 spot = spotOf(row, column);
                const bool hovered = row == hoverRow && column == hoverColumn;
                put(slot.frameId, spot, -0.002f, slotSize, slotSize);
                if (Tomulo::GameObject* frame = scene->findById(slot.frameId)) {
                    frame->material = renderer->getAssets()->loadMaterial(hovered && row >= 1 ? HudSelectedMaterial : HudSlotMaterial);
                }
                if (Tomulo::GameObject* icon = scene->findById(slot.iconId)) {
                    icon->visible = count > 0;
                    if (count > 0) {
                        const std::string material = kind >= Tomulo::Terrain::MaterialCount ? woodTexture(kind) : std::string(Tomulo::DigEffects::materialTexture(kind));
                        if (icon->materialName != material) {
                            icon->materialName = material;
                            icon->material = renderer->getAssets()->loadMaterial(material);
                        }
                        glm::mat3 tilt = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(25.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
                        glm::mat3 turn = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(40.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
                        const float closer = (distance - slotSize * 0.5f) / distance;
                        icon->transform = Tomulo::Transform(eye + ((spot + up * (slotSize * 0.1f)) - eye) * closer, eulerYXZ(facing * tilt * turn), glm::vec3(slotSize * 0.46f) * closer);
                        icon->snap();
                    }
                }
                const std::string text = count > 0 ? std::to_string(std::min<uint32_t>(count, 999)) : std::string();
                for (size_t d = 0; d < slot.digitIds.size(); d++) {
                    Tomulo::GameObject* digit = scene->findById(slot.digitIds[d]);
                    if (digit == nullptr) {
                        continue;
                    }
                    const int index = static_cast<int>(d) - (3 - static_cast<int>(text.size()));
                    const bool on = !text.empty() && index >= 0;
                    digit->visible = on;
                    if (!on) {
                        continue;
                    }
                    const std::string model = "primitive:digit_" + std::to_string(text[static_cast<size_t>(index)] - '0');
                    if (digit->modelName != model) {
                        digit->modelName = model;
                        digit->model = resolveModel(model);
                    }
                    const glm::vec3 where = spot + right * (slotSize * 0.5f - slotSize * 0.1f - (2.5f - static_cast<float>(d)) * digitWidth) - up * (slotSize * 0.5f - slotSize * 0.2f);
                    put(slot.digitIds[d], where, 0.002f, digitWidth, digitHeight);
                }
                if (hovered && count > 0) {
                    tooltipText = tradeKindName(kind) + " " + std::to_string(count);
                }
            }
        }

        // Text: title, a label over each row, who is ready, and the keys. Line n uses the glyphs from n * TradeLineGlyphs.
        auto line = [&](size_t n, const std::string& text, const glm::vec3& at, float height, bool leftAligned) {
            const float width = height * 0.75f;
            for (size_t g = 0; g < TradeLineGlyphs; g++) {
                const uint32_t id = tradeGlyphIds[n * TradeLineGlyphs + g];
                if (g >= text.size()) {
                    show(id, false);
                    continue;
                }
                Tomulo::GameObject* glyph = scene->findById(id);
                if (glyph == nullptr) {
                    continue;
                }
                const size_t cell = HudFontChars.find(text[g]);
                const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
                const float left = leftAligned ? 0.0f : -width * static_cast<float>(text.size()) * 0.5f;
                put(id, at + right * (left + width * (static_cast<float>(g) + 0.5f)), 0.002f, width, height);
            }
        };
        const glm::vec3 gridLeft = center - right * (gridWidth * 0.5f);
        const float labelHeight = slotSize * 0.26f;
        const float labelOffset = slotSize * 0.5f + gap + labelHeight * 0.5f;
        line(0, "TRADE WITH " + upperCase(tradeState.partnerName), center + up * (slotSize * 3.3f), slotSize * 0.34f, false);
        line(1, upperCase(tradeState.partnerName) + " OFFERS", gridLeft + up * (rowStep + labelOffset), labelHeight, true);
        line(2, "YOU OFFER", gridLeft + up * (labelOffset), labelHeight, true);
        line(3, "YOU CARRY", gridLeft + up * (-rowStep + labelOffset), labelHeight, true);
        line(4, std::string("YOU: ") + (tradeState.youConfirmed ? "READY" : "NOT READY") + "    " + (tradeState.partnerConfirmed ? "THEY ARE READY" : "THEY ARE NOT READY"),
             center + up * (-slotSize * 2.85f), slotSize * 0.26f, false);
        line(5, "CLICK: 1  RIGHT: 10  SHIFT: ALL   ENTER: CONFIRM   B: CANCEL", center + up * (-slotSize * 3.3f), slotSize * 0.2f, false);
    }

    namespace {
        // The menu is laid out in screen units like the login screen: y from -1 to 1 (up), x reaching the aspect ratio.
        constexpr size_t MenuQuads = 24;
        constexpr size_t MenuGlyphs = 300;
        const Tomulo::Appearance::Part MenuParts[Tomulo::Appearance::PartCount] = {
            Tomulo::Appearance::Part::Skin, Tomulo::Appearance::Part::HairStyle, Tomulo::Appearance::Part::Hair,
            Tomulo::Appearance::Part::Shirt, Tomulo::Appearance::Part::Trousers};
    }

    void Application::createMenu() {
        Tomulo::GameObject& panel = scene->addObject("menu:panel", nullptr, nullptr);
        panel.modelName = HudQuadModel;
        panel.materialName = "textures/ui_panel.png";
        panel.solid = false;
        panel.visible = false;
        bindRenderResources(panel);
        menuPanelId = panel.id;
        for (size_t i = 0; i < MenuQuads; i++) {
            Tomulo::GameObject& quad = scene->addObject("menu:quad", nullptr, nullptr);
            quad.modelName = HudQuadModel;
            quad.materialName = "textures/ui_button.png";
            quad.solid = false;
            quad.visible = false;
            bindRenderResources(quad);
            menuQuadIds.push_back(quad.id);
        }
        for (size_t i = 0; i < MenuGlyphs; i++) {
            Tomulo::GameObject& glyph = scene->addObject("menu:glyph", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            menuGlyphIds.push_back(glyph.id);
        }
    }

    void Application::handleMenuKeys() {
        if (!cameraController->keyPressed(GLFW_KEY_ESCAPE)) {
            return;
        }
        if (menuOpen) {
            if (menuPage == 1) {
                menuPage = 0;
            } else {
                menuOpen = false;
            }
        } else if (inventoryOpen) {
            inventoryOpen = false;
        } else if (tradeOpen) {
            net->sendTrade(Net::TradeRequestMessage::Cancel, tradeState.partner);
        } else {
            menuOpen = true;
            menuPage = 0;
        }
        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
    }

    void Application::updateMenu() {
        auto show = [&](uint32_t id, bool on) {
            if (Tomulo::GameObject* object = scene->findById(id)) {
                object->visible = on;
            }
        };
        if (!menuOpen) {
            if (menuPanelId != 0 && scene->findById(menuPanelId) != nullptr && scene->findById(menuPanelId)->visible) {
                show(menuPanelId, false);
                for (uint32_t id : menuQuadIds) show(id, false);
                for (uint32_t id : menuGlyphIds) show(id, false);
            }
            return;
        }
        // Keys typed or pressed while the menu is open do nothing in the game.
        cameraController->takeTypedText();

        const float distance = 0.15f;
        const float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        glm::mat3 facing(right, up, -front);
        const glm::vec3 eye = camera->getPosition();
        auto put = [&](uint32_t id, float x, float y, float w, float h, float forward) {
            Tomulo::GameObject* object = scene->findById(id);
            if (object == nullptr) {
                return;
            }
            const glm::vec3 point = eye + front * distance + right * (x * halfHeight) + up * (y * halfHeight);
            const float closer = (distance - forward) / distance;
            object->transform = Tomulo::Transform(eye + (point - eye) * closer, eulerYXZ(facing), glm::vec3(w * halfHeight * closer, h * halfHeight * closer, 1.0f));
            object->snap();
            object->visible = true;
        };

        int windowWidth = 0, windowHeight = 0;
        glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
        double mouseX = 0.0, mouseY = 0.0;
        glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
        const float aspect = windowHeight > 0 ? static_cast<float>(windowWidth) / static_cast<float>(windowHeight) : 1.0f;
        const float pointerX = windowWidth > 0 ? static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) * aspect : 0.0f;
        const float pointerY = windowHeight > 0 ? static_cast<float>(1.0 - mouseY / windowHeight * 2.0) : 0.0f;
        const bool clicked = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);

        size_t quads = 0, glyphs = 0;
        auto over = [&](float x, float y, float w, float h) {
            return std::fabs(pointerX - x) <= w * 0.5f && std::fabs(pointerY - y) <= h * 0.5f;
        };
        // A button or a field: returns true when it was clicked.
        auto quad = [&](float x, float y, float w, float h, const char* material) {
            if (quads >= menuQuadIds.size()) {
                return;
            }
            const uint32_t id = menuQuadIds[quads++];
            if (Tomulo::GameObject* object = scene->findById(id)) {
                if (object->materialName != material) {
                    object->materialName = material;
                    object->material = renderer->getAssets()->loadMaterial(material);
                }
            }
            put(id, x, y, w, h, -0.002f);
        };
        auto button = [&](float x, float y, float w, float h, const std::string& label, float textHeight) {
            const bool hot = over(x, y, w, h);
            quad(x, y, w, h, hot ? "textures/ui_button_hot.png" : "textures/ui_button.png");
            const std::string line = upperCase(label);
            const float glyphWidth = textHeight * 0.75f;
            for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
                const uint32_t id = menuGlyphIds[glyphs++];
                if (Tomulo::GameObject* glyph = scene->findById(id)) {
                    const size_t cell = HudFontChars.find(line[g]);
                    const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                }
                put(id, x + glyphWidth * (static_cast<float>(g) + 0.5f - static_cast<float>(line.size()) * 0.5f), y, glyphWidth, textHeight, 0.002f);
            }
            return hot && clicked;
        };
        auto label = [&](float x, float y, float textHeight, const std::string& text, bool centered) {
            const std::string line = upperCase(text);
            const float glyphWidth = textHeight * 0.75f;
            for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
                const uint32_t id = menuGlyphIds[glyphs++];
                if (Tomulo::GameObject* glyph = scene->findById(id)) {
                    const size_t cell = HudFontChars.find(line[g]);
                    const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                }
                const float left = centered ? -glyphWidth * static_cast<float>(line.size()) * 0.5f : 0.0f;
                put(id, x + left + glyphWidth * (static_cast<float>(g) + 0.5f), y, glyphWidth, textHeight, 0.002f);
            }
        };

        bool opened = false;
        if (menuPage == 0) {
            put(menuPanelId, 0.0f, 0.0f, 1.1f, 1.2f, -0.004f);
            label(0.0f, 0.46f, 0.12f, "MENU", true);
            if (button(0.0f, 0.22f, 0.8f, 0.12f, "RESUME", 0.06f)) {
                menuOpen = false;
            }
            if (button(0.0f, 0.05f, 0.8f, 0.12f, "CHARACTER", 0.06f)) {
                const auto& entities = net->getEntities();
                auto self = entities.find(net->getPlayerId());
                menuLook = self != entities.end() ? self->second.look : Tomulo::Appearance::defaultLook(0);
                menuPage = 1;
                menuRow = 0;
                opened = true;
            }
            if (button(0.0f, -0.12f, 0.8f, 0.12f, Tomulo::Audio::muted() ? "SOUND: OFF" : "SOUND: ON", 0.06f)) {
                Tomulo::Audio::setMuted(!Tomulo::Audio::muted());
            }
            if (button(0.0f, -0.29f, 0.8f, 0.12f, "QUIT GAME", 0.06f)) {
                glfwSetWindowShouldClose(renderer->getWindow(), GLFW_TRUE);
            }
            label(0.0f, -0.46f, 0.032f, "ESC: BACK TO THE GAME", true);
        } else {
            put(menuPanelId, 0.0f, 0.0f, 1.5f, 1.5f, -0.004f);
            label(0.0f, 0.6f, 0.08f, "YOUR CHARACTER", true);
            const float rowY[Tomulo::Appearance::PartCount] = {0.4f, 0.26f, 0.12f, -0.02f, -0.16f};
            for (int i = 0; i < Tomulo::Appearance::PartCount; i++) {
                const Tomulo::Appearance::Part part = MenuParts[i];
                label(-0.62f, rowY[i], 0.042f, Tomulo::Appearance::partName(part), false);
                if (button(0.1f, rowY[i], 0.085f, 0.085f, "-", 0.07f)) {
                    menuRow = i;
                    Tomulo::Appearance::set(menuLook, part, Tomulo::Appearance::get(menuLook, part) - 1);
                }
                quad(0.4f, rowY[i], 0.42f, 0.085f, i == menuRow ? "textures/ui_field_focus.png" : "textures/ui_field.png");
                label(0.4f, rowY[i], 0.05f, Tomulo::Appearance::choiceName(part, Tomulo::Appearance::get(menuLook, part)), true);
                if (clicked && over(0.4f, rowY[i], 0.42f, 0.085f)) {
                    menuRow = i;
                }
                if (button(0.7f, rowY[i], 0.085f, 0.085f, ">", 0.07f)) {
                    menuRow = i;
                    Tomulo::Appearance::set(menuLook, part, Tomulo::Appearance::get(menuLook, part) + 1);
                }
            }
            // Keys: up and down choose the row, left and right change it.
            if (cameraController->keyPressed(GLFW_KEY_DOWN)) {
                menuRow = (menuRow + 1) % Tomulo::Appearance::PartCount;
            }
            if (cameraController->keyPressed(GLFW_KEY_UP)) {
                menuRow = (menuRow + Tomulo::Appearance::PartCount - 1) % Tomulo::Appearance::PartCount;
            }
            const bool leftKey = cameraController->keyPressed(GLFW_KEY_LEFT), rightKey = cameraController->keyPressed(GLFW_KEY_RIGHT);
            if (leftKey || rightKey) {
                Tomulo::Appearance::set(menuLook, MenuParts[menuRow], Tomulo::Appearance::get(menuLook, MenuParts[menuRow]) + (rightKey ? 1 : -1));
            }
            bool apply = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
            if (button(-0.5f, -0.4f, 0.42f, 0.1f, "RANDOM", 0.05f)) {
                menuLook = Tomulo::Appearance::randomLook(static_cast<uint32_t>(glfwGetTime() * 1000.0));
            }
            if (button(0.0f, -0.4f, 0.42f, 0.1f, "APPLY", 0.05f)) {
                apply = true;
            }
            if (button(0.5f, -0.4f, 0.42f, 0.1f, "BACK", 0.05f)) {
                menuPage = 0;
            }
            if (apply) {
                net->sendLook(menuLook);
                showMessage("Character changed");
                menuPage = 0;
            }
            label(0.0f, -0.58f, 0.028f, "UP DOWN: CHOOSE   LEFT RIGHT: CHANGE   ENTER: APPLY", true);
            label(0.0f, -0.65f, 0.028f, "ESC: BACK", true);
        }
        if (clicked || opened) {
            Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
        }
        // Pages use different numbers of shapes and letters: hide the rest.
        for (size_t i = quads; i < menuQuadIds.size(); i++) show(menuQuadIds[i], false);
        for (size_t i = glyphs; i < menuGlyphIds.size(); i++) show(menuGlyphIds[i], false);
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
            for (int d = 0; d < 3; d++) {
                Tomulo::GameObject& digit = scene->addObject("hud:slotdigit", nullptr, nullptr);
                digit.modelName = "primitive:digit_0";
                digit.materialName = DigitsMaterial;
                digit.solid = false;
                digit.visible = false;
                bindRenderResources(digit);
                slot.digitIds.push_back(digit.id);
            }
            hudSlots.push_back(slot);
        }
        // Text lines (how full the bag is, messages): one quad per character, hidden when unused.
        for (size_t i = 0; i < HudMessageGlyphs + HudBagGlyphs + HudVitalsGlyphs; i++) {
            Tomulo::GameObject& glyph = scene->addObject("hud:glyph", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            (i < HudMessageGlyphs ? glyphIds : i < HudMessageGlyphs + HudBagGlyphs ? bagGlyphIds : vitalsGlyphIds).push_back(glyph.id);
        }
        for (size_t i = 0; i < HudCoordGlyphs; i++) {
            Tomulo::GameObject& glyph = scene->addObject("hud:coord", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            coordGlyphIds.push_back(glyph.id);
        }
        // The name of the item under the mouse.
        for (size_t i = 0; i < 24; i++) {
            Tomulo::GameObject& glyph = scene->addObject("hud:tooltip", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            tooltipGlyphIds.push_back(glyph.id);
        }
        // The chat lines and the one being typed.
        auto addGlyphs = [&](std::vector<uint32_t>& ids) {
            for (size_t i = 0; i < ChatLineGlyphs; i++) {
                Tomulo::GameObject& glyph = scene->addObject("hud:chat", nullptr, nullptr);
                glyph.modelName = "primitive:glyph_0";
                glyph.materialName = FontMaterial;
                glyph.solid = false;
                glyph.visible = false;
                bindRenderResources(glyph);
                ids.push_back(glyph.id);
            }
        };
        chatLineGlyphIds.resize(ChatLineCount);
        for (std::vector<uint32_t>& ids : chatLineGlyphIds) {
            addGlyphs(ids);
        }
        addGlyphs(chatInputGlyphIds);
        createInventory();
        createTrade();
        createMenu();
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
        // Text lines above the hotbar, centered: what is put down, then the message.
        {
            float digitWidth = slotSize * 0.26f;
            float digitHeight = slotSize * 0.42f;
            Tomulo::Terrain::Inventory carrying = carried();
            double now = glfwGetTime();
            bool blinkOff = now < counterBlinkUntil && std::fmod(now, 0.3) < 0.15;
            selectedMaterial = placingMaterial();
            if (!hudMessage.empty() && now >= hudMessageUntil) {
                hudMessage.clear();
                updateTitle();
            }
            float glyphWidth = digitWidth * 0.8f;
            float glyphHeight = glyphWidth * (32.0f / 24.0f);
            auto layoutLine = [&](const std::vector<uint32_t>& ids, const std::string& text, float height) {
                size_t length = std::min(text.size(), ids.size());
                glm::vec3 lineLeft = center + up * height - right * (glyphWidth * static_cast<float>(length) * 0.5f);
                for (size_t g = 0; g < ids.size(); g++) {
                    Tomulo::GameObject* glyph = scene->findById(ids[g]);
                    if (glyph == nullptr) {
                        continue;
                    }
                    glyph->visible = g < length && !(blinkOff && &ids == &bagGlyphIds);
                    if (g >= length) {
                        continue;
                    }
                    size_t cell = HudFontChars.find(text[g]);
                    std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                    glyph->transform = Tomulo::Transform(lineLeft + right * ((static_cast<float>(g) + 0.5f) * glyphWidth), eulerYXZ(facing), glm::vec3(glyphWidth, glyphHeight, 1.0f));
                    glyph->snap();
                }
            };
            float bagHeight = slotSize * 0.5f + gap + digitHeight + slotSize * 0.14f + glyphHeight * 0.5f;
            std::ostringstream bag;
            if (selectedMaterial != 0) {
                std::string name = Tomulo::Terrain::materialName(selectedMaterial);
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
                bag << "LEFT CLICK: PUT DOWN " << name << "   RIGHT CLICK: DUMP   ";
            }
            bag << "PILE " << std::fixed << std::setprecision(1) << Tomulo::Terrain::dumpRadius(dumpTenths) << " M   I: INVENTORY";
            // The inventory covers this part of the screen: its own hint is there instead.
            layoutLine(bagGlyphIds, (inventoryOpen || tradeOpen) ? std::string() : bag.str(), bagHeight);
            layoutLine(glyphIds, (inventoryOpen || tradeOpen) ? std::string() : hudMessage, bagHeight + glyphHeight * 1.25f);
            // Breath (bubbles) and health, only when not full.
            std::string vitals;
            if (net && breath < 0.995f) {
                vitals += "AIR " + std::string(static_cast<size_t>(std::ceil(breath * 10.0f)), '*');
            }
            if (net && health < 0.995f) {
                vitals += std::string(vitals.empty() ? "" : "   ") + "HEALTH " + std::to_string(static_cast<int>(std::lround(health * 100.0f))) + "%";
            }
            layoutLine(vitalsGlyphIds, vitals, bagHeight + glyphHeight * 2.6f);
        }
        // Where you are (X east, Z south, in meters from the spawn point), right aligned in the top right corner.
        {
            float glyphWidth = slotSize * 0.26f * 0.8f;
            float glyphHeight = glyphWidth * (32.0f / 24.0f);
            float halfWidth = halfHeight * static_cast<float>(width) / static_cast<float>(height);
            float margin = 2.0f * halfHeight * 0.025f;
            // The player's own position (the camera orbits around it in third person).
            glm::vec3 position = camera->getPosition();
            if (const Tomulo::GameObject* player = ownPlayerObject()) {
                position = player->transform.position;
            }
            std::ostringstream text;
            text << "X " << std::lround(std::floor(position.x)) << "  Y " << std::lround(std::floor(position.y)) << "  Z " << std::lround(std::floor(position.z));
            // The way to the nearest dungeon entrance (X is east, Z south).
            float entranceX = 0.0f, entranceZ = 0.0f;
            if (terrain.nearestDungeon(position.x, position.z, entranceX, entranceZ)) {
                float east = entranceX - position.x, south = entranceZ - position.z;
                static const char* const names[8] = {"E", "SE", "S", "SW", "W", "NW", "N", "NE"};
                int sector = static_cast<int>(std::lround(std::atan2(south, east) / (3.14159265f / 4.0f))) & 7;
                text << "  DUNGEON " << std::lround(std::sqrt(east * east + south * south)) << " M " << names[sector];
            }
            std::string line = text.str();
            size_t length = std::min(line.size(), coordGlyphIds.size());
            glm::vec3 topRight = camera->getPosition() + front * distance + up * (halfHeight - margin - glyphHeight * 0.5f) + right * (halfWidth - margin);
            for (size_t g = 0; g < coordGlyphIds.size(); g++) {
                Tomulo::GameObject* glyph = scene->findById(coordGlyphIds[g]);
                if (glyph == nullptr) {
                    continue;
                }
                glyph->visible = g < length;
                if (g >= length) {
                    continue;
                }
                size_t cell = HudFontChars.find(line[g]);
                std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
                glyph->transform = Tomulo::Transform(topRight - right * (glyphWidth * (static_cast<float>(length - g) - 0.5f)), eulerYXZ(facing), glm::vec3(glyphWidth, glyphHeight, 1.0f));
                glyph->snap();
            }
        }
        // What players near us said, in the top left corner (oldest first, the line being typed under them).
        {
            const float glyphWidth = slotSize * 0.26f * 0.8f;
            const float glyphHeight = glyphWidth * (32.0f / 24.0f);
            const float halfWidth = halfHeight * static_cast<float>(width) / static_cast<float>(height);
            const float margin = 2.0f * halfHeight * 0.025f;
            const glm::vec3 topLeft = camera->getPosition() + front * distance + up * (halfHeight - margin - glyphHeight * 0.5f) + right * (-halfWidth + margin);
            const double now = glfwGetTime();
            auto layout = [&](const std::vector<uint32_t>& ids, const std::string& line, int row) {
                const size_t length = std::min(line.size(), ids.size());
                for (size_t g = 0; g < ids.size(); g++) {
                    Tomulo::GameObject* glyph = scene->findById(ids[g]);
                    if (glyph == nullptr) {
                        continue;
                    }
                    glyph->visible = g < length;
                    if (g >= length) {
                        continue;
                    }
                    const size_t cell = HudFontChars.find(line[g]);
                    const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                    glyph->transform = Tomulo::Transform(topLeft - up * (glyphHeight * 1.25f * static_cast<float>(row)) + right * ((static_cast<float>(g) + 0.5f) * glyphWidth),
                                                         eulerYXZ(facing), glm::vec3(glyphWidth, glyphHeight, 1.0f));
                    glyph->snap();
                }
            };
            // The lines still showing (all of them while typing; they fade after a while), oldest first, from the top.
            std::vector<const std::string*> shown;
            for (const ChatLine& entry : chatLines) {
                if (chatOpen || now < entry.until) {
                    shown.push_back(&entry.text);
                }
            }
            for (size_t i = 0; i < chatLineGlyphIds.size(); i++) {
                layout(chatLineGlyphIds[i], i < shown.size() ? *shown[i] : std::string(), static_cast<int>(i));
            }
            std::string typing;
            if (chatOpen) {
                typing = "> " + chatInput;
                if (std::fmod(now, 1.0) < 0.5) {
                    typing += '_';
                }
                // The end of a long line, so what is typed stays in view.
                if (typing.size() > ChatLineGlyphs) {
                    typing = typing.substr(typing.size() - ChatLineGlyphs);
                }
            }
            layout(chatInputGlyphIds, typing, static_cast<int>(shown.size()));
        }
        for (size_t i = 0; i < hudSlots.size(); i++) {
            bool selected = i == hotbar.getSelectedIndex();
            glm::vec3 slotCenter = center + right * (-total * 0.5f + slotSize * 0.5f + static_cast<float>(i) * (slotSize + gap));
            if (Tomulo::GameObject* frame = scene->findById(hudSlots[i].frameId)) {
                frame->transform = Tomulo::Transform(slotCenter, eulerYXZ(facing), glm::vec3(slotSize, slotSize, 1.0f));
                frame->material = renderer->getAssets()->loadMaterial(selected ? HudSelectedMaterial : HudSlotMaterial);
                frame->snap();
            }
            hudSlotCenters.resize(hudSlots.size());
            hudSlotCenters[i] = slotCenter;
            hudSlotSize = slotSize;
            hudDistance = distance;
            if (Tomulo::GameObject* icon = scene->findById(hudSlots[i].iconId)) {
                // What the slot holds can change (the inventory moves items).
                const BagCell stack = i < barCells.size() ? barCells[i] : BagCell();
                {
                    std::string model, material;
                    if (stack.type == 4) {
                        model = lootModel(stack.material);
                        material = PlayerMaterial;
                        hudSlots[i].iconScale = glm::vec3(0.62f / 0.36f);
                    } else if (stack.type >= 2) {
                        model = "models/cube.obj";
                        material = stack.type == 3 ? woodTexture(stack.material) : Tomulo::DigEffects::materialTexture(stack.material);
                        hudSlots[i].iconScale = glm::vec3(0.6f);
                    } else {
                        itemVisual(hotbar.slot(i), model, material, hudSlots[i].iconScale);
                    }
                    if (icon->modelName != model) {
                        icon->modelName = model;
                        icon->model = resolveModel(model);
                    }
                    if (icon->materialName != material) {
                        icon->materialName = material;
                        icon->material = renderer->getAssets()->loadMaterial(material);
                    }
                }
                // Seen from a little above and turned; the selected item is bigger and turns slowly.
                float spin = selected ? static_cast<float>(std::fmod(hudTime * 60.0, 360.0)) : 0.0f;
                // Using a tool swings its icon.
                float swing = selected && swingAge < 0.3 ? 55.0f * static_cast<float>(std::sin(3.14159265 * swingAge / 0.3)) : 0.0f;
                glm::mat3 tilt = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(20.0f + swing), glm::vec3(1.0f, 0.0f, 0.0f)));
                glm::mat3 turn = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(35.0f + spin), glm::vec3(0.0f, 1.0f, 0.0f)));
                float fit = slotSize * (selected ? 0.8f : 0.66f);
                // In front of the frame: slid towards the camera along the line of sight, and
                // shrunk to match, so it stays centered on its slot on screen.
                float closer = (distance - slotSize * 0.7f) / distance;
                glm::vec3 eye = camera->getPosition();
                icon->transform = Tomulo::Transform(eye + (slotCenter - eye) * closer, eulerYXZ(facing * tilt * turn), hudSlots[i].iconScale * fit * closer);
                icon->snap();
                // The count of a stack, in the lower right corner of the slot.
                const std::string text = stack.type >= 2 ? std::to_string(std::min<uint32_t>(stack.count, 999)) : std::string();
                const float digitWidth = slotSize * 0.2f;
                const float digitHeight = slotSize * 0.32f;
                const float nearer = (distance - 0.002f) / distance;
                for (size_t d = 0; d < hudSlots[i].digitIds.size(); d++) {
                    Tomulo::GameObject* digit = scene->findById(hudSlots[i].digitIds[d]);
                    if (digit == nullptr) {
                        continue;
                    }
                    const int index = static_cast<int>(d) - (3 - static_cast<int>(text.size()));
                    digit->visible = !text.empty() && index >= 0;
                    if (!digit->visible) {
                        continue;
                    }
                    const std::string digitModel = "primitive:digit_" + std::to_string(text[static_cast<size_t>(index)] - '0');
                    if (digit->modelName != digitModel) {
                        digit->modelName = digitModel;
                        digit->model = resolveModel(digitModel);
                    }
                    const glm::vec3 where = slotCenter + right * (slotSize * 0.5f - slotSize * 0.1f - (2.5f - static_cast<float>(d)) * digitWidth) - up * (slotSize * 0.5f - slotSize * 0.2f);
                    digit->transform = Tomulo::Transform(eye + (where - eye) * nearer, eulerYXZ(facing), glm::vec3(digitWidth * nearer, digitHeight * nearer, 1.0f));
                    digit->snap();
                }
                // The material of the selected stack is what right click and G put down.
                if (selected && stack.type == 2) {
                    selectedMaterial = stack.material;
                }
            }
        }
    }

    void Application::updateTitle() {
        // No text rendering yet, so the window title names the selected item.
        std::ostringstream title;
        const Tomulo::Items::Item& item = hotbar.selected();
        title << baseTitle << " | " << (hotbar.getSelectedIndex() + 1) << ": " << item.displayName;
        if (item.kind == Tomulo::Items::Kind::Placeable) {
            title << ", turn " << static_cast<int>(placeRotation.y) << ", pitch " << static_cast<int>(placeRotation.x) << ", roll " << static_cast<int>(placeRotation.z) << " deg";
        }
        Tomulo::Terrain::Inventory carrying = carried();
        title << " | soil " << std::lround(Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Soil]))
              << " L, clay " << std::lround(Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Clay]))
              << " L, stone " << std::lround(Tomulo::Terrain::unitsToLiters(carrying.units[Tomulo::Terrain::Rock])) << " L";
        if (!hudMessage.empty()) {
            title << " | " << hudMessage;
        }
        glfwSetWindowTitle(renderer->getWindow(), title.str().c_str());
    }

    void Application::showMessage(const std::string& text, double seconds) {
        // The HUD font has capitals only.
        std::string upper = text;
        for (char& c : upper) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        double now = glfwGetTime();
        bool same = upper == hudMessage && now < hudMessageUntil;
        hudMessage = upper;
        hudMessageUntil = now + seconds;
        if (!same) {
            std::cout << "Message: " << upper << std::endl;
            updateTitle();
        }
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
        const Tomulo::TerrainView::Stats mesh = terrainView->takeSecondStats();
        line << ", terrain: remesh " << mesh.rebuilds;
        if (mesh.rebuilds > 0) {
            line << " (" << mesh.chunks << " chunks, avg " << mesh.msSum / mesh.rebuilds << " ms = mesh " << mesh.meshMsSum / mesh.rebuilds << " + upload "
                 << mesh.uploadMsSum / mesh.rebuilds << ", max " << mesh.msMax << " ms)";
        }
        if (net) {
            line << ", edits in " << terrainSecond.editsReceived << " (" << terrainSecond.bytesReceived << " B), pending " << pendingTerrain.size();
        }
        std::cout << line.str() << std::endl;
    }

    void Application::TerrainStats::add(const TerrainStats& other) {
        localEdits += other.localEdits;
        confirmed += other.confirmed;
        rejected += other.rejected;
        editsReceived += other.editsReceived;
        bytesReceived += other.bytesReceived;
        ownEditBytes += other.ownEditBytes;
        slumpEdits += other.slumpEdits;
        confirmMsSum += other.confirmMsSum;
        confirmMsMax = std::max(confirmMsMax, other.confirmMsMax);
    }

    Tomulo::Terrain::Inventory Application::carried() const {
        Tomulo::Terrain::Inventory result = inventory;
        for (const PendingTerrainEdit& pending : pendingTerrain) {
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                int64_t value = static_cast<int64_t>(result.units[m]) + pending.edit.units[m];
                result.units[m] = static_cast<uint32_t>(std::max<int64_t>(0, value));
            }
        }
        return result;
    }

    glm::vec3 Application::reachOrigin() {
        if (Tomulo::GameObject* player = ownPlayerObject()) {
            return player->transform.position + glm::vec3(0.0f, Tomulo::World::PlayerEyeHeight, 0.0f);
        }
        return camera->getPosition();
    }

    bool Application::useTerrainTool(const Tomulo::Building::RayHit& hit, uint8_t requestAction) {
        const Tomulo::Items::Item& item = hotbar.selected();
        const uint8_t placingMat = placingMaterial();
        const bool digRequest = requestAction == Net::TerrainRequestMessage::Dig;
        if (!hit.terrain || (digRequest ? !Tomulo::Items::digs(item) : placingMat == 0)) {
            return false;
        }
        // Putting down is not done with a tool; the server wants the tool that fits the material (the bucket for water).
        Tomulo::Terrain::Tool tool = digRequest ? terrainTool(item) : placingMat == Tomulo::Terrain::Water ? Tomulo::Terrain::Tool::Bucket : Tomulo::Terrain::Tool::Shovel;
        if (glm::distance(reachOrigin(), hit.point) > Tomulo::Terrain::Reach) {
            showMessage("Too far away: get closer");
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.3f);
            return false;
        }
        Tomulo::Terrain::Inventory carrying = carried();
        Tomulo::Terrain::Edit edit;
        uint8_t action = requestAction;
        uint8_t material = 0;
        if (action == Net::TerrainRequestMessage::Dig) {
            uint32_t capacityLeft = tool == Tomulo::Terrain::Tool::Bucket ? carrying.roomFor(Tomulo::Terrain::Water) : carrying.roomAny();
            if (capacityLeft == 0 || !terrain.dig(tool, hit.point, hit.normal, carrying, edit)) {
                // A dull knock: the bag is full or the tool can't work this material.
                shakeAge = 0.0;
                shakeStrength = 0.35f;
                swingAge = 0.0;
                Tomulo::Audio::play(Tomulo::Sfx::Dull, hit.point, 0.5f);
                if (capacityLeft == 0) {
                    counterBlinkUntil = glfwGetTime() + 1.5;
                    showMessage("Bag full (" + std::to_string(std::lround(Tomulo::Terrain::unitsToLiters(Tomulo::Terrain::CarryCapacity)))
                                + " L): put some down with a stack on the hotbar (left or right click)");
                } else if (tool == Tomulo::Terrain::Tool::Shovel && terrain.materialAt(hit.point, hit.normal) == Tomulo::Terrain::Rock) {
                    showMessage("Rock is too hard for the shovel: use the pickaxe (7)");
                } else if (tool == Tomulo::Terrain::Tool::Bucket) {
                    showMessage("No water here to scoop: aim at a lake or a pool");
                } else {
                    showMessage("Nothing to dig here");
                }
                return false;
            }
        } else {
            bool dump = action == Net::TerrainRequestMessage::Dump;
            // The material of the stack selected on the hotbar.
            material = placingMat;
            uint32_t available = carrying.units[material];
            if (available == 0) {
                showMessage(std::string("No ") + Tomulo::Terrain::carriedName(material) + " to put down");
                Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.32f);
                return false;
            }
            if (!terrain.place(material, dump ? Tomulo::Terrain::dumpRadius(dumpTenths) : Tomulo::Terrain::PlaceRadius, hit.point, hit.normal, available, edit)) {
                showMessage("No room to put it here");
                Tomulo::Audio::play(Tomulo::Sfx::Dull, hit.point, 0.45f);
                return false;
            }
        }
        terrainView->markVoxels(edit.changes);
        terrainView->markWater(terrain, edit.water);
        // Shown right away; the server's answer replaces it (applyTerrainEdit) or takes it back.
        PendingTerrainEdit pending;
        pending.requestId = net->sendTerrain(action, tool, material, hit.point, hit.normal, dumpTenths);
        pending.action = action;
        pending.tool = tool;
        pending.material = material;
        pending.dumpTenths = dumpTenths;
        pending.point = hit.point;
        pending.normal = hit.normal;
        pending.edit = edit;
        pending.sentAt = glfwGetTime();
        pendingTerrain.push_back(pending);
        terrainSecond.localEdits++;
        // Feel: debris flies, the camera dips, the tool swings.
        bool dig = action == Net::TerrainRequestMessage::Dig;
        digEffects->burst(hit.point, hit.normal, edit.material, dig ? 12 : 7, dig ? 1.0f : 0.6f);
        {
            Tomulo::Sfx sfx = dig ? digSound(edit.material) : action == Net::TerrainRequestMessage::Dump ? Tomulo::Sfx::Dump : Tomulo::Sfx::Place;
            float pitch = 1.0f;
            float volume = dig ? 1.0f : 0.85f;
            if (!dig && material == Tomulo::Terrain::Rock) {
                pitch = 1.28f;
            } else if (!dig && material == Tomulo::Terrain::Clay) {
                pitch = 0.86f;
            } else if (!dig && material == Tomulo::Terrain::Water) {
                sfx = Tomulo::Sfx::DigWater;
            }
            Tomulo::Audio::play(sfx, hit.point, volume, pitch);
        }
        shakeAge = 0.0;
        shakeStrength = dig ? (edit.material == Tomulo::Terrain::Rock ? 1.4f : 1.0f) : 0.6f;
        swingAge = 0.0;
        updateTitle();
        return true;
    }

    void Application::beginConfirmedTerrain() {
        for (auto it = pendingTerrain.rbegin(); it != pendingTerrain.rend(); ++it) {
            terrain.undo(it->edit);
        }
    }

    void Application::endConfirmedTerrain() {
        for (const PendingTerrainEdit& pending : pendingTerrain) {
            terrain.apply(pending.edit.changes);
            terrain.applyWater(pending.edit.water);
        }
    }

    void Application::undoPendingTerrain() {
        for (auto it = pendingTerrain.rbegin(); it != pendingTerrain.rend(); ++it) {
            terrain.undo(it->edit);
            terrainView->markVoxels(it->edit.previous);
            terrainView->markWater(terrain, it->edit.waterPrevious);
        }
    }

    void Application::redoPendingTerrain() {
        // Re-run each pending dig or place on the updated terrain, oldest first, exactly as the
        // server will when it gets to them.
        Tomulo::Terrain::Inventory carrying = inventory;
        for (PendingTerrainEdit& pending : pendingTerrain) {
            if (pending.action == Net::TerrainRequestMessage::Dig) {
                terrain.dig(pending.tool, pending.point, pending.normal, carrying, pending.edit);
            } else {
                terrain.place(pending.material, pending.action == Net::TerrainRequestMessage::Dump ? Tomulo::Terrain::dumpRadius(pending.dumpTenths) : Tomulo::Terrain::PlaceRadius, pending.point, pending.normal, carrying.units[pending.material], pending.edit);
            }
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                carrying.units[m] = static_cast<uint32_t>(std::max<int64_t>(0, static_cast<int64_t>(carrying.units[m]) + pending.edit.units[m]));
            }
            terrainView->markVoxels(pending.edit.changes);
            terrainView->markWater(terrain, pending.edit.water);
        }
    }

    void Application::applyTerrainEdit(const Tomulo::NetClient::WorldEvent& event) {
        const Net::TerrainEditMessage& message = event.terrain;
        bool ours = message.requestId != 0 && message.playerId == net->getPlayerId();
        undoPendingTerrain();
        terrain.apply(message.changes);
        if (message.kind == static_cast<uint8_t>(Tomulo::Terrain::EditKind::Flow) && digEffects != nullptr && !message.water.empty()) {
            // Running water throws up a few drops where a good lump of it arrives, near us.
            static size_t rotation = 0;
            const glm::vec3 eye = camera->getPosition();
            int splashes = 0;
            const size_t count = message.water.size();
            for (size_t n = 0, i = (rotation++ * 131) % count; n < std::min<size_t>(count, 64) && splashes < 3; n++, i = (i + 37) % count) {
                const Tomulo::Terrain::WaterChange& change = message.water[i];
                const int x = static_cast<int>(change.column % Tomulo::Terrain::SizeX);
                const int z = static_cast<int>(change.column / Tomulo::Terrain::SizeX);
                const int arrived = static_cast<int>(change.depth) - static_cast<int>(terrain.waterDepth(x, z));
                if (arrived < Tomulo::Terrain::FlowMinSpread / 2) {
                    continue;
                }
                const glm::vec3 spot(Tomulo::Terrain::OriginX + (static_cast<float>(x) + 0.5f) * Tomulo::Terrain::VoxelSize,
                                     terrain.columnGround(x, z) + static_cast<float>(change.depth) / (Tomulo::Terrain::FullFill * Tomulo::Terrain::WaterFine) * Tomulo::Terrain::VoxelSize,
                                     Tomulo::Terrain::OriginZ + (static_cast<float>(z) + 0.5f) * Tomulo::Terrain::VoxelSize);
                if (glm::distance(spot, eye) < 30.0f) {
                    digEffects->burst(spot, glm::vec3(0.0f, 1.0f, 0.0f), Tomulo::Terrain::Water, 3, 0.35f);
                    splashes++;
                }
            }
        }
        terrain.applyWater(message.water);
        terrainView->markVoxels(message.changes);
        terrainView->markWater(terrain, message.water);
        if (ours) {
            auto found = std::find_if(pendingTerrain.begin(), pendingTerrain.end(), [&](const PendingTerrainEdit& pending) { return pending.requestId == message.requestId; });
            if (found != pendingTerrain.end()) {
                double ms = 1000.0 * (glfwGetTime() - found->sentAt);
                terrainSecond.confirmed++;
                terrainSecond.confirmMsSum += ms;
                terrainSecond.confirmMsMax = std::max(terrainSecond.confirmMsMax, ms);
                terrainSecond.ownEditBytes += event.bytes;
                pendingTerrain.erase(found);
            }
        }
        redoPendingTerrain();
        terrainSecond.editsReceived++;
        terrainSecond.bytesReceived += event.bytes;
        Tomulo::Terrain::EditKind kind = static_cast<Tomulo::Terrain::EditKind>(message.kind);
        if (kind == Tomulo::Terrain::EditKind::Slump) {
            terrainSecond.slumpEdits++;
            // A trickle of crumbs where loose material slides: only near us and a few a second, so
            // ground that keeps settling does not keep them coming forever.
            double now = glfwGetTime();
            if (!message.changes.empty() && now - lastSlumpCrumb > 0.4 && glm::distance(message.center, camera->getPosition()) < 25.0f) {
                lastSlumpCrumb = now;
                digEffects->burst(message.center, glm::vec3(0.0f, 1.0f, 0.0f), message.material, 1, 0.15f);
            }
        } else if (!ours && (kind == Tomulo::Terrain::EditKind::Dig || kind == Tomulo::Terrain::EditKind::Place) && message.playerId != net->getPlayerId()) {
            // Someone else dug: the same debris, without the camera shake.
            digEffects->burst(message.center, glm::vec3(0.0f, 1.0f, 0.0f), message.material, kind == Tomulo::Terrain::EditKind::Dig ? 10 : 6, 0.8f);
            Tomulo::Sfx sfx = kind == Tomulo::Terrain::EditKind::Dig ? digSound(message.material) : Tomulo::Sfx::Place;
            float pitch = 1.0f;
            if (kind != Tomulo::Terrain::EditKind::Dig && message.material == Tomulo::Terrain::Rock) {
                pitch = 1.28f;
            } else if (kind != Tomulo::Terrain::EditKind::Dig && message.material == Tomulo::Terrain::Clay) {
                pitch = 0.86f;
            }
            Tomulo::Audio::play(sfx, message.center, kind == Tomulo::Terrain::EditKind::Dig ? 0.85f : 0.7f, pitch);
        }
    }

    void Application::chopTree(const glm::vec3& origin, const glm::vec3& direction) {
        Tomulo::Terrain::Trees::Tree tree;
        float distance = 0.0f;
        swingAge = 0.0;
        if (!Tomulo::Terrain::Trees::raycast(terrain, origin, direction, Tomulo::Building::MaxReach, tree, distance)) {
            showMessage("No tree there: aim at a trunk");
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.28f);
            return;
        }
        // The ground or a placed object in front of the tree is in the way.
        Tomulo::Building::RayHit hit;
        if (Tomulo::Building::raycast(*scene, origin, direction, distance, hit, ghostSceneId, &terrain)) {
            showMessage("No tree there: aim at a trunk");
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.28f);
            return;
        }
        glm::vec3 point = origin + direction * distance;
        if (glm::distance(reachOrigin(), point) > Tomulo::Terrain::Reach) {
            showMessage("Too far away: get closer");
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.3f);
            return;
        }
        // Wood chips fly and the camera gives a little jolt.
        digEffects->burst(point, -direction, Tomulo::Terrain::Soil, 8, 0.8f, "textures/wood_planks.png");
        Tomulo::Audio::play(Tomulo::Sfx::Chop, point, 0.85f);
        shakeAge = 0.0;
        shakeStrength = 0.5f;
        net->sendChop(tree.xMm, tree.zMm);
    }

    void Application::applyFelledTrees(const Net::TreeFelledMessage& message) {
        for (const Net::TreeFelledMessage::Entry& entry : message.trees) {
            // The tree as it stands (not yet fallen here), to animate it.
            std::vector<Tomulo::Terrain::Trees::Tree> found = Tomulo::Terrain::Trees::inRect(terrain, entry.xMm, entry.zMm, entry.xMm + 1, entry.zMm + 1);
            terrain.fellTree(Tomulo::Terrain::Trees::keyOf(entry.xMm, entry.zMm), static_cast<double>(entry.age));
            if (!found.empty() && message.animate != 0) {
                terrainView->fall(terrain, found.front(), entry.direction);
                const Tomulo::Terrain::Trees::Tree& felled = found.front();
                Tomulo::Audio::play(Tomulo::Sfx::FallTree, glm::vec3(felled.xMm * 0.001f, felled.baseMm * 0.001f, felled.zMm * 0.001f), 0.9f);
            } else {
                terrainView->refreshTrees(entry.xMm, entry.zMm);
            }
        }
    }

    void Application::updateTreeGrowth(float deltaTime) {
        treeGrowthTimer += deltaTime;
        if (treeGrowthTimer < 4.0f) {
            return;
        }
        treeGrowthTimer = 0.0f;
        for (const auto& entry : terrain.getFelledTrees()) {
            double age = terrain.treeAge(entry.first);
            if (age > Tomulo::Terrain::Trees::FullGrownSeconds + 60.0) {
                // Grown: nothing changes any more.
                treeStages.erase(entry.first);
                continue;
            }
            int stage = Tomulo::Terrain::Trees::stageOf(age);
            auto found = treeStages.find(entry.first);
            if (found == treeStages.end()) {
                treeStages[entry.first] = stage;
            } else if (found->second != stage) {
                found->second = stage;
                // The new tree stands within 6.5 m of the old one: the meshes around it are built again.
                const int32_t x = Tomulo::Terrain::Trees::keyX(entry.first);
                const int32_t z = Tomulo::Terrain::Trees::keyZ(entry.first);
                for (int32_t dz = -7000; dz <= 7000; dz += 7000) {
                    for (int32_t dx = -7000; dx <= 7000; dx += 7000) {
                        terrainView->refreshTrees(x + dx, z + dz);
                    }
                }
            }
        }
    }

    glm::vec3 Application::updateFeel(double frameSeconds) {
        float deltaTime = static_cast<float>(std::min(frameSeconds, 0.1));
        shakeAge += deltaTime;
        swingAge += deltaTime;
        if (net != nullptr && swingAge < lastSwingAge) {
            net->sendSwing();
        }
        lastSwingAge = swingAge;
        digEffects->update(terrain, deltaTime);

        // The tool in our player's right hand (third person), swinging when used.
        const Tomulo::Items::Item& item = hotbar.selected();
        // Others see what we hold.
        if (net != nullptr && sentHeldKind != static_cast<int>(item.kind)) {
            sentHeldKind = static_cast<int>(item.kind);
            net->sendHeld(static_cast<uint8_t>(item.kind));
        }
        Tomulo::GameObject* player = ownPlayerObject();
        bool holds = item.kind == Tomulo::Items::Kind::Shovel || item.kind == Tomulo::Items::Kind::Pickaxe || item.kind == Tomulo::Items::Kind::Hammer || item.kind == Tomulo::Items::Kind::Axe
                     || item.kind == Tomulo::Items::Kind::Bucket;
        Tomulo::GameObject* held = heldToolId != 0 ? scene->findById(heldToolId) : nullptr;
        if (held == nullptr) {
            held = &scene->addObject("held tool", nullptr, renderer->getAssets()->loadMaterial(ItemsMaterial));
            held->solid = false;
            heldToolId = held->id;
        }
        held->visible = false;
        if (holds && player != nullptr && ownHandValid) {
            const bool bucket = item.kind == Tomulo::Items::Kind::Bucket;
            std::string model = bucket ? (carried().units[Tomulo::Terrain::Water] > 0 ? FullBucketModel : BucketModel)
                              : item.kind == Tomulo::Items::Kind::Shovel ? ShovelModel : item.kind == Tomulo::Items::Kind::Pickaxe ? PickaxeModel : item.kind == Tomulo::Items::Kind::Axe ? AxeModel : HammerModel;
            if (held->modelName != model) {
                held->modelName = model;
                held->model = resolveModel(model);
            }
            // Angle around the body's side axis (local Z): positive tips the top backwards.
            // Shovel: blade forward and down, a stab then a scoop. Pickaxe: raised, then a strike.
            // Bucket: hangs from the hand, tips forward to scoop or pour and swings back.
            bool pickaxe = item.kind != Tomulo::Items::Kind::Shovel && !bucket;
            float rest = bucket ? 0.0f : pickaxe ? -55.0f : 30.0f;
            float angle = rest;
            if (swingAge < 0.35) {
                float t = static_cast<float>(swingAge / 0.35);
                if (bucket) {
                    angle = t < 0.4f ? glm::mix(rest, 85.0f, t / 0.4f) : t < 0.6f ? 85.0f : glm::mix(85.0f, rest, (t - 0.6f) / 0.4f);
                } else if (pickaxe) {
                    angle = t < 0.3f ? glm::mix(rest, 5.0f, t / 0.3f) : t < 0.55f ? glm::mix(5.0f, -125.0f, (t - 0.3f) / 0.25f) : glm::mix(-125.0f, rest, (t - 0.55f) / 0.45f);
                } else {
                    angle = t < 0.3f ? glm::mix(rest, 8.0f, t / 0.3f) : t < 0.6f ? glm::mix(8.0f, 80.0f, (t - 0.3f) / 0.3f) : glm::mix(80.0f, rest, (t - 0.6f) / 0.4f);
                }
            }
            float scale = bucket ? 1.35f : item.kind == Tomulo::Items::Kind::Shovel ? 3.0f : item.kind == Tomulo::Items::Kind::Pickaxe ? 2.6f : item.kind == Tomulo::Items::Kind::Axe ? 2.4f : 1.6f;
            // Where the hand grips the model (model units); the hand itself is the end of the animated right arm.
            glm::vec3 grip(0.0f, bucket ? 0.15f : pickaxe ? -0.12f : 0.1f, 0.0f);
            float yaw = ownYaw;
            glm::mat4 body = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
            glm::mat4 tool = glm::rotate(glm::mat4(1.0f), glm::radians(angle), glm::vec3(0.0f, 0.0f, 1.0f));
            glm::vec3 offset = glm::vec3(body * glm::vec4(glm::vec3(tool * glm::vec4(-grip * scale, 0.0f)), 0.0f));
            held->transform = Tomulo::Transform(ownHandWorld + offset, glm::vec3(0.0f, yaw, angle), glm::vec3(scale));
            held->snap();
            held->visible = true;
        }

        // Camera: a quick dip and a little sideways jolt after each dig.
        const double shakeSeconds = 0.2;
        if (shakeAge >= shakeSeconds || shakeStrength <= 0.0f) {
            return glm::vec3(0.0f);
        }
        float t = static_cast<float>(shakeAge / shakeSeconds);
        glm::vec3 front = camera->getFront();
        glm::vec3 right = camera->getRight();
        glm::vec3 up = glm::normalize(glm::cross(right, front));
        float dip = -0.07f * shakeStrength * std::sin(3.14159265f * t);
        float jolt = 0.025f * shakeStrength * std::sin(t * 31.0f) * (1.0f - t);
        return up * dip + right * jolt;
    }
}

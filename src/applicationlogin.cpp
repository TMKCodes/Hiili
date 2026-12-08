#include "openurl.hpp"
#include "application.hpp"
#include "Audio/audio.hpp"
#include "Renderer/primitives.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace Tomulo {
    namespace {
        // The same font as the HUD (see application.cpp), kept in sync by hand: here the one with a
        // transparent background and an outline, so the text sits right on the glass.
        const std::string FontChars = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~" "\xC5\xC4\xD6\xE5\xE4\xF6";
        const char* FontMaterial = "textures/hud_font_name.png";
        const char* QuadModel = "primitive:hud_quad";
        const char* LoginFile = "hiili-login.txt";
        constexpr size_t GlyphPool = 420;
        // Characters of a field that are shown (a longer text scrolls: the end is shown).
        constexpr size_t VisibleChars = 20;

        // Where the server and name were last time (the password is never stored).
        void loadDefaults(std::string& server, std::string& name, int& terms) {
            std::ifstream file(LoginFile);
            std::string key, value;
            while (file >> key && std::getline(file, value)) {
                size_t start = value.find_first_not_of(' ');
                value = start == std::string::npos ? std::string() : value.substr(start);
                if (key == "server" && server.empty()) server = value;
                if (key == "name" && name.empty()) name = value;
                if (key == "terms") terms = std::atoi(value.c_str());
            }
        }
        void saveDefaults(const std::string& server, const std::string& name) {
            std::ofstream file(LoginFile, std::ios::trunc);
            // (Only saved after a login, which takes accepting the Terms.)
            file << "server " << server << "\nname " << name << "\nterms " << Tomulo::Net::TermsVersion << "\n";
        }
        std::string upper(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            return text;
        }
        // The text in lines of at most width characters, broken at spaces.
        std::vector<std::string> wrap(const std::string& text, size_t width) {
            std::vector<std::string> lines;
            std::string line;
            size_t start = 0;
            while (start < text.size()) {
                size_t end = text.find(' ', start);
                std::string word = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
                start = end == std::string::npos ? text.size() : end + 1;
                if (!line.empty() && line.size() + 1 + word.size() > width) {
                    lines.push_back(line);
                    line.clear();
                }
                line += (line.empty() ? "" : " ") + word;
            }
            if (!line.empty()) {
                lines.push_back(line);
            }
            return lines;
        }
        // The last chars that fit.
        std::string tail(const std::string& text) {
            return text.size() > VisibleChars ? text.substr(text.size() - VisibleChars) : text;
        }
    }

    void Application::runLogin() {
        std::string server = config.connectHost.empty() ? std::string() : config.connectHost + (config.connectPort != Tomulo::Net::DefaultPort ? ":" + std::to_string(config.connectPort) : std::string());
        std::string name = config.playerName == "player" ? std::string() : config.playerName;
        std::string password = config.password;
        // The Terms of Service are accepted once per version on this computer: until then, a box to tick before going in.
        int acceptedTerms = 0;
        bool termsTicked = false;
        loadDefaults(server, name, acceptedTerms);
        const bool needTerms = acceptedTerms != Tomulo::Net::TermsVersion;
        // (A login file from before the server moved still names its old address: that goes to the new one too.)
        if (server.empty() || server == "89.166.118.104") {
            server = "87.95.242.9";
        }
        bool registerAccount = config.registerAccount;
        // A lost password: the fourth field takes the code e-mailed to the account's address (the third, the new password).
        bool forgot = false;
        // A new account's date of birth, typed as digits DDMMYYYY (shown DD.MM.YYYY): the server keeps it, and the KAS
        // wallet opens from age 18.
        std::string birthDigits;
        std::string status;
        // 0 server, 1 name, 2 password, 3 date of birth (only when registering).
        int field = name.empty() ? 1 : 2;

        // The background is the real world: the sky, and the terrain around the spawn point (with its trees),
        // seen from above while the camera turns slowly. The form floats in front of it.
        terrain.generate(Tomulo::Terrain::DefaultSeed);
        terrain.setTreeClock(0.0);
        terrainView = new Tomulo::TerrainView(renderer->getAssets(), scene);
        terrainView->create();
        GameObject& sky = scene->addObject("login:sky", nullptr, nullptr);
        sky.modelName = "primitive:sky";
        sky.materialName = "textures/sky.png";
        sky.solid = false;
        bindRenderResources(sky);
        const float height = terrain.groundHeight(0.0f, 0.0f, 30.0f) + 22.0f;
        camera->setPosition(glm::dvec3(0.0, height, 0.0));
        camera->lookAt(glm::dvec3(30.0, height - 5.0f, 12.0));

        // The form is flat shapes and text in a plane in front of the camera, like the HUD. Positions are in
        // screen units: y from -1 to 1 (up), x reaching the aspect ratio sideways.
        struct Shape {
            GameObject* object;
            float x, y, w, h;
        };
        auto makeQuad = [&](const char* material) {
            GameObject& quad = scene->addObject("login:quad", nullptr, nullptr);
            quad.modelName = QuadModel;
            quad.materialName = material;
            quad.solid = false;
            bindRenderResources(quad);
            return &quad;
        };
        Shape panel{makeQuad("textures/ui_panel.png"), 0.0f, -0.05f, 1.5f, 1.46f};
        Shape boxes[4] = {{makeQuad("textures/ui_field.png"), 0.0f, 0.25f, 1.22f, 0.105f}, {makeQuad("textures/ui_field.png"), 0.0f, 0.08f, 1.22f, 0.105f},
                          {makeQuad("textures/ui_field.png"), 0.0f, -0.09f, 1.22f, 0.105f}, {makeQuad("textures/ui_field.png"), 0.0f, -0.26f, 1.22f, 0.105f}};
        Shape check{makeQuad("textures/ui_check.png"), -0.55f, -0.365f, 0.075f, 0.075f};
        // The whole row of the checkbox can be clicked.
        Shape checkRow{nullptr, 0.0f, -0.365f, 1.22f, 0.075f};
        // On the line of the password's label, at the right: "FORGOT PASSWORD?" (or "BACK TO LOG IN" while it is open).
        Shape forgotLink{nullptr, 0.36f, 0.0f, 0.5f, 0.05f};
        Shape termsCheck{makeQuad("textures/ui_check.png"), -0.55f, -0.44f, 0.075f, 0.075f};
        Shape termsRow{nullptr, 0.0f, -0.44f, 1.22f, 0.075f};
        Shape termsLink{nullptr, 0.0f, -0.735f, 1.4f, 0.05f};
        Shape loginButton{makeQuad("textures/ui_button.png"), 0.0f, -0.535f, 1.22f, 0.115f};
        std::vector<GameObject*> glyphs;
        for (size_t i = 0; i < GlyphPool; i++) {
            GameObject& glyph = scene->addObject("login:glyph", nullptr, nullptr);
            glyph.modelName = "primitive:glyph_0";
            glyph.materialName = FontMaterial;
            glyph.solid = false;
            glyph.visible = false;
            bindRenderResources(glyph);
            glyphs.push_back(&glyph);
        }
        // Character creation: the second part of the screen, after the login (when the server has no character for
        // this player yet). The player turns slowly in front of the form; six rows change how it looks.
        bool creating = false;
        Tomulo::Appearance::Look look;
        int row = 0;
        // Per row: the field behind the value, and the two arrows.
        std::vector<Shape> rowFields, arrowsLeft, arrowsRight;
        Shape startButton{nullptr, 0.27f, -0.47f, 0.9f, 0.11f};
        Shape randomButton{nullptr, -0.47f, -0.63f, 0.42f, 0.085f};
        std::vector<GameObject*> bodyParts;
        std::string bodyLook;
        uint32_t randomSeed = 1;
        const float rowY[Tomulo::Appearance::PartCount] = {0.3f, 0.18f, 0.06f, -0.06f, -0.18f, -0.3f};
        auto createCreator = [&]() {
            for (int i = 0; i < Tomulo::Appearance::PartCount; i++) {
                rowFields.push_back(Shape{makeQuad("textures/ui_field.png"), 0.43f, rowY[i], 0.36f, 0.085f});
                arrowsLeft.push_back(Shape{makeQuad("textures/ui_button.png"), 0.20f, rowY[i], 0.085f, 0.085f});
                arrowsRight.push_back(Shape{makeQuad("textures/ui_button.png"), 0.66f, rowY[i], 0.085f, 0.085f});
            }
            startButton.object = makeQuad("textures/ui_button.png");
            randomButton.object = makeQuad("textures/ui_button.png");
            static const char* partModels[10] = {"primitive:player_head", "primitive:player_torso", "primitive:player_arm", "primitive:player_arm", "primitive:player_leg", "primitive:player_leg",
                                                         "primitive:player_forearm", "primitive:player_forearm", "primitive:player_shin", "primitive:player_shin"};
            for (int i = 0; i < 10; i++) {
                GameObject& part = scene->addObject("login:body", nullptr, nullptr);
                part.modelName = partModels[i];
                part.materialName = "textures/player_base.png";
                part.solid = false;
                bindRenderResources(part);
                bodyParts.push_back(&part);
            }
            bodyLook.clear();
        };
        auto showCreator = [&](bool on) {
            for (std::vector<Shape>* shapes : {&rowFields, &arrowsLeft, &arrowsRight}) {
                for (Shape& shape : *shapes) {
                    shape.object->visible = on;
                }
            }
            if (startButton.object != nullptr) startButton.object->visible = on;
            if (randomButton.object != nullptr) randomButton.object->visible = on;
            for (GameObject* part : bodyParts) {
                part->visible = on;
            }
            for (Shape* form : {&boxes[0], &boxes[1], &boxes[2], &boxes[3], &check, &termsCheck, &loginButton}) {
                form->object->visible = !on;
            }
        };

        auto cleanup = [&]() {
            for (GameObject* object : {panel.object, boxes[0].object, boxes[1].object, boxes[2].object, boxes[3].object, check.object, termsCheck.object, loginButton.object, &sky}) {
                scene->removeObject(object->id);
            }
            for (GameObject* glyph : glyphs) {
                scene->removeObject(glyph->id);
            }
            for (std::vector<Shape>* shapes : {&rowFields, &arrowsLeft, &arrowsRight}) {
                for (Shape& shape : *shapes) {
                    scene->removeObject(shape.object->id);
                }
            }
            for (GameObject* object : {startButton.object, randomButton.object}) {
                if (object != nullptr) scene->removeObject(object->id);
            }
            for (GameObject* part : bodyParts) {
                scene->removeObject(part->id);
            }
            // The world of the game is made from scratch (with the server's seed when online).
            terrainView->clear();
            delete terrainView;
            terrainView = nullptr;
            camera->setPosition(glm::dvec3(4.0, 2.5, 6.0));
            camera->lookAt(glm::dvec3(0.0));
        };

        // Keys pressed before the screen was up do not count.
        cameraController->takeTypedText();
        double backspaceHeld = 0.0;
        double backspaceRepeat = 0.0;
        bool connectNow = false;
        double lastTime = glfwGetTime();

        while (!renderer->shouldClose()) {
            glfwPollEvents();
            renderer->setTimeOfDay(dayFraction());
            // A newer Hiili out (Net::UpdateCheck, started with the game): said under the form, the hint's line its link.
            Tomulo::Net::UpdateInfo update;
            const bool updateOut = updateCheck.newer(update);
            const double now = glfwGetTime();
            const float deltaTime = static_cast<float>(std::min(now - lastTime, 0.1));
            lastTime = now;
            int width = 0, windowHeight = 0;
            glfwGetWindowSize(renderer->getWindow(), &width, &windowHeight);
            if (width <= 0 || windowHeight <= 0) {
                renderer->drawFrame(*camera, *scene, 0.0f);
                continue;
            }
            const float aspect = static_cast<float>(width) / static_cast<float>(windowHeight);
            double cursorX = 0.0, cursorY = 0.0;
            glfwGetCursorPos(renderer->getWindow(), &cursorX, &cursorY);
            const float pointerX = (static_cast<float>(cursorX) / static_cast<float>(width) * 2.0f - 1.0f) * aspect;
            const float pointerY = 1.0f - static_cast<float>(cursorY) / static_cast<float>(windowHeight) * 2.0f;
            auto over = [&](const Shape& shape) {
                return std::fabs(pointerX - shape.x) <= shape.w * 0.5f && std::fabs(pointerY - shape.y) <= shape.h * 0.5f;
            };
            const bool clicked = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);

            // The camera turns slowly; the world around it streams in.
            camera->rotate(2.5f * deltaTime, 0.0f);
            terrainView->rebuild(terrain, camera->getPosition(), 40.0);
            terrainView->update(deltaTime);
            renderer->setCloudDrift(cloudDrift());
            renderer->setViewRange(terrainView->getViewDistance(), terrainView->getViewFloor());

            std::string* texts[4] = {&server, &name, &password, &birthDigits};
            const int fields = registerAccount || forgot ? 4 : 3;
            if (field >= fields) {
                field = 2;
            }
            // The form: only until the login worked (then the character is made).
            if (!creating) {
            // Clicks.
            if (clicked) {
                for (int i = 0; i < fields; i++) {
                    if (over(boxes[i])) {
                        field = i;
                        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                    }
                }
                if (over(checkRow)) {
                    registerAccount = !registerAccount;
                    if (registerAccount && forgot) {
                        forgot = false;
                        birthDigits.clear();
                    }
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (over(forgotLink)) {
                    forgot = !forgot;
                    registerAccount = false;
                    birthDigits.clear();
                    status.clear();
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (needTerms && over(termsRow)) {
                    termsTicked = !termsTicked;
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (!newerServer.empty() && over(termsLink)) {
                    Tomulo::openUrl(Tomulo::Net::DownloadUrl);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (needTerms && over(termsLink)) {
                    Tomulo::openUrl(Tomulo::Net::LegalUrl);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (updateOut && over(termsLink)) {
                    Tomulo::openUrl(Tomulo::Net::DownloadUrl);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                } else if (over(loginButton)) {
                    connectNow = true;
                }
            }
            // Typing: into the field that has the focus.
            for (char c : cameraController->takeTypedText()) {
                std::string& text = *texts[field];
                bool allowed = field == 0 ? (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == ':' || c == '-' || c == '_') && text.size() < 40
                               : field == 1 ? c != ' ' && static_cast<unsigned char>(c) < 0x80 && text.size() < Tomulo::Net::MaxNameLength
                               : field == 3 ? std::isdigit(static_cast<unsigned char>(c)) && text.size() < 8
                                            : text.size() < 64;
                if (allowed) {
                    text += c;
                }
            }
            // Backspace, held it repeats.
            if (cameraController->keyDown(GLFW_KEY_BACKSPACE)) {
                if (backspaceHeld == 0.0) {
                    backspaceHeld = now;
                    backspaceRepeat = now + 0.4;
                    if (!texts[field]->empty()) texts[field]->pop_back();
                } else if (now >= backspaceRepeat) {
                    backspaceRepeat = now + 0.04;
                    if (!texts[field]->empty()) texts[field]->pop_back();
                }
            } else {
                backspaceHeld = 0.0;
            }
            const bool shift = cameraController->keyDown(GLFW_KEY_LEFT_SHIFT) || cameraController->keyDown(GLFW_KEY_RIGHT_SHIFT);
            if (cameraController->keyPressed(GLFW_KEY_TAB) || cameraController->keyPressed(GLFW_KEY_DOWN)) {
                field = (field + (shift ? fields - 1 : 1)) % fields;
            }
            if (cameraController->keyPressed(GLFW_KEY_UP)) {
                field = (field + fields - 1) % fields;
            }
            if (cameraController->keyPressed(GLFW_KEY_F2)) {
                registerAccount = !registerAccount;
                if (registerAccount && forgot) {
                    forgot = false;
                    birthDigits.clear();
                }
            }
            if (cameraController->keyPressed(GLFW_KEY_F3)) {
                forgot = !forgot;
                registerAccount = false;
                birthDigits.clear();
                status.clear();
            }
            if (cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER)) {
                connectNow = true;
            }
            }

            // Layout: the shapes and the text, in front of the camera.
            const float halfHeight = std::tan(glm::radians(camera->getFov()) * 0.5f);
            glm::vec3 front = camera->getFront();
            glm::vec3 right = camera->getRight();
            glm::vec3 up = glm::normalize(glm::cross(right, front));
            glm::mat3 facing(right, up, -front);
            const float pitch = std::asin(std::clamp(-facing[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(facing[2][0], facing[2][2]);
            const float roll = std::atan2(facing[0][1], facing[1][1]);
            const glm::vec3 turn = glm::degrees(glm::vec3(pitch, yaw, roll));
            auto place = [&](GameObject* object, float x, float y, float w, float h, float depth) {
                // A point of the form lies at distance depth along the view; sizes grow with it to keep the same size on screen.
                const glm::dvec3 center = camera->getPosition() + glm::dvec3(front * depth + right * (x * halfHeight * depth) + up * (y * halfHeight * depth));
                object->transform = Transform(center, turn, glm::vec3(w * halfHeight * depth, h * halfHeight * depth, 1.0f));
                object->snap();
            };
            auto shape = [&](const Shape& s, const char* material, float depth) {
                s.object->material = renderer->getAssets()->loadMaterial(material);
                place(s.object, s.x, s.y, s.w, s.h, depth);
            };
            // The sky stays around the camera.
            sky.transform = Transform(camera->getPosition(), glm::vec3(0.0f), glm::vec3(450.0f));
            sky.snap();
            size_t used = 0;
            // Text: the left edge at x, the middle of the line at y, h tall; centered if asked.
            auto text = [&](std::string line, float x, float y, float h, bool centered) {
                line = upper(line);
                const float w = h * 0.75f;
                if (centered) {
                    x -= w * static_cast<float>(line.size()) * 0.5f;
                }
                for (size_t i = 0; i < line.size() && used < glyphs.size(); i++) {
                    size_t cell = FontChars.find(line[i]);
                    GameObject* glyph = glyphs[used++];
                    const std::string& model = glyphModelName(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                    place(glyph, x + w * (static_cast<float>(i) + 0.5f), y, w, h, 0.95f);
                    glyph->visible = true;
                }
            };
            for (GameObject* glyph : glyphs) {
                glyph->visible = false;
            }
            if (creating) {
                net->service();
                if (!net->isConnected()) {
                    // The server went away while the character was made: back to the form.
                    status = "Lost the connection: " + net->getDisconnectReason();
                    delete net;
                    net = nullptr;
                    creating = false;
                    showCreator(false);
                    continue;
                }
                const Tomulo::Appearance::Part parts[Tomulo::Appearance::PartCount] = {
                    Tomulo::Appearance::Part::Body, Tomulo::Appearance::Part::Skin, Tomulo::Appearance::Part::HairStyle, Tomulo::Appearance::Part::Hair,
                    Tomulo::Appearance::Part::Shirt, Tomulo::Appearance::Part::Trousers};
                bool confirm = false;
                // Mouse: an arrow changes its row, a click on a row picks it, the buttons.
                for (int i = 0; i < Tomulo::Appearance::PartCount; i++) {
                    if (clicked && (over(arrowsLeft[i]) || over(arrowsRight[i]))) {
                        row = i;
                        Tomulo::Appearance::set(look, parts[i], Tomulo::Appearance::get(look, parts[i]) + (over(arrowsRight[i]) ? 1 : -1));
                        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                    } else if (clicked && over(rowFields[i])) {
                        row = i;
                    }
                }
                if (clicked && over(randomButton)) {
                    look = Tomulo::Appearance::randomLook(randomSeed++ * 2654435761u + static_cast<uint32_t>(now * 1000.0));
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                }
                if (clicked && over(startButton)) {
                    confirm = true;
                }
                // Keys.
                if (cameraController->keyPressed(GLFW_KEY_DOWN) || cameraController->keyPressed(GLFW_KEY_TAB)) {
                    row = (row + 1) % Tomulo::Appearance::PartCount;
                }
                if (cameraController->keyPressed(GLFW_KEY_UP)) {
                    row = (row + Tomulo::Appearance::PartCount - 1) % Tomulo::Appearance::PartCount;
                }
                const bool leftKey = cameraController->keyPressed(GLFW_KEY_LEFT), rightKey = cameraController->keyPressed(GLFW_KEY_RIGHT);
                if (leftKey || rightKey) {
                    Tomulo::Appearance::set(look, parts[row], Tomulo::Appearance::get(look, parts[row]) + (rightKey ? 1 : -1));
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                }
                if (cameraController->keyPressed(GLFW_KEY_R)) {
                    look = Tomulo::Appearance::randomLook(randomSeed++ * 2654435761u + static_cast<uint32_t>(now * 1000.0));
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
                }
                if (cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER)) {
                    confirm = true;
                }
                cameraController->takeTypedText();

                showCreator(true);
                shape(panel, "textures/ui_panel.png", 1.02f);
                text("CREATE YOUR CHARACTER", 0.0f, 0.5f, 0.075f, true);
                text(name, 0.0f, 0.4f, 0.05f, true);
                for (int i = 0; i < Tomulo::Appearance::PartCount; i++) {
                    shape(rowFields[i], i == row ? "textures/ui_field_focus.png" : "textures/ui_field.png", 1.0f);
                    shape(arrowsLeft[i], over(arrowsLeft[i]) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
                    shape(arrowsRight[i], over(arrowsRight[i]) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
                    text(Tomulo::Appearance::partName(parts[i]), -0.18f, rowY[i], 0.042f, false);
                    text(Tomulo::Appearance::choiceName(parts[i], Tomulo::Appearance::get(look, parts[i])), rowFields[i].x, rowY[i], 0.05f, true);
                    text("-", arrowsLeft[i].x, rowY[i], 0.07f, true);
                    text(">", arrowsRight[i].x, rowY[i], 0.07f, true);
                }
                shape(randomButton, over(randomButton) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
                text("RANDOM", randomButton.x, randomButton.y, 0.05f, true);
                shape(startButton, over(startButton) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
                text("START", startButton.x, startButton.y, 0.065f, true);
                text("UP DOWN: CHOOSE   LEFT RIGHT: CHANGE   R: RANDOM   ENTER: START", 0.0f, -0.735f, 0.03f, true);

                // The player, small and in front of the form, turning a little to each side. Sizes in meters, scaled so
                // that 1.9 m are about 0.95 screen units (the form is 1 m from the camera; the player stands in front).
                {
                    static const char* partModels[10] = {"primitive:player_head", "primitive:player_torso", "primitive:player_arm", "primitive:player_arm", "primitive:player_leg", "primitive:player_leg",
                                                         "primitive:player_forearm", "primitive:player_forearm", "primitive:player_shin", "primitive:player_shin"};
                    const std::string code = Tomulo::Appearance::code(look);
                    if (code != bodyLook) {
                        for (size_t i = 0; i < 10; i++) {
                            bodyParts[i]->modelName = std::string(partModels[i]) + "#" + code;
                            bodyParts[i]->model = resolveModel(bodyParts[i]->modelName);
                        }
                        bodyLook = code;
                    }
                    const float depth = 0.9f;
                    const float unit = halfHeight * depth;
                    const float k = unit * 0.43f;
                    const glm::dvec3 feet = camera->getPosition() + glm::dvec3(front * depth + right * (-0.47f * unit) + up * (-0.52f * unit));
                    glm::vec2 toCamera(-front.x, -front.z);
                    toCamera = glm::length(toCamera) > 1e-4f ? glm::normalize(toCamera) : glm::vec2(1.0f, 0.0f);
                    const float bodyYaw = glm::degrees(std::atan2(-toCamera.y, toCamera.x)) + 38.0f * std::sin(static_cast<float>(now) * 0.9f);
                    const glm::mat4 turnBody = glm::rotate(glm::mat4(1.0f), glm::radians(bodyYaw), glm::vec3(0.0f, 1.0f, 0.0f));
                    const float shoulder = Primitives::playerShoulder(look);
                    // (The arms hang loosely, a little bent at the elbows.)
                    const float elbowBend = 14.0f;
                    const glm::vec3 pivots[10] = {{0.0f, 1.40f, 0.0f}, {0.0f, 0.76f, 0.0f}, {0.0f, 1.30f, -shoulder}, {0.0f, 1.30f, shoulder}, {0.0f, 0.76f, -0.115f}, {0.0f, 0.76f, 0.115f},
                                                  {0.0f, 1.30f - Primitives::UpperArmLength, -shoulder}, {0.0f, 1.30f - Primitives::UpperArmLength, shoulder},
                                                  {0.0f, 0.76f - Primitives::ThighLength, -0.115f}, {0.0f, 0.76f - Primitives::ThighLength, 0.115f}};
                    for (size_t i = 0; i < 10; i++) {
                        const float bend = i == 6 || i == 7 ? elbowBend : 0.0f;
                        bodyParts[i]->transform = Transform(feet + glm::dvec3(glm::vec3(turnBody * glm::vec4(pivots[i] * k, 0.0f))), glm::vec3(0.0f, bodyYaw, bend), glm::vec3(k));
                        bodyParts[i]->snap();
                    }
                }
                if (confirm) {
                    net->sendLook(look);
                    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.35f);
                    saveDefaults(server, name);
                    cleanup();
                    return;
                }
                renderer->drawFrame(*camera, *scene, 0.0f);
                continue;
            }
            shape(panel, "textures/ui_panel.png", 1.02f);
            text("HIILI", 0.0f, 0.5f, 0.15f, true);
            text("DIG  BUILD  CHOP  EXPLORE", 0.0f, 0.385f, 0.04f, true);
            const bool cursorOn = std::fmod(now, 1.0) < 0.55;
            const char* labels[4] = {"SERVER", "NAME", forgot ? "NEW PASSWORD" : "PASSWORD", forgot ? "CODE FROM THE E-MAIL" : "DATE OF BIRTH  DD.MM.YYYY"};
            boxes[3].object->visible = registerAccount || forgot;
            for (int i = 0; i < fields; i++) {
                shape(boxes[i], field == i ? "textures/ui_field_focus.png" : "textures/ui_field.png", 1.0f);
                text(labels[i], boxes[i].x - boxes[i].w * 0.5f + 0.01f, boxes[i].y + 0.092f, 0.042f, false);
                std::string shown = i == 2 ? std::string(std::min(password.size(), VisibleChars), '*') : i == 3 ? (forgot ? birthDigits : birthShown(birthDigits)) : tail(*texts[i]);
                if (field == i && cursorOn) {
                    shown += '_';
                }
                text(shown, boxes[i].x - boxes[i].w * 0.5f + 0.035f, boxes[i].y, 0.07f, false);
            }
            shape(check, registerAccount ? "textures/ui_check_on.png" : "textures/ui_check.png", 1.0f);
            text("CREATE A NEW ACCOUNT", check.x + 0.065f, check.y, 0.05f, false);
            termsCheck.object->visible = needTerms;
            if (needTerms) {
                shape(termsCheck, termsTicked ? "textures/ui_check_on.png" : "textures/ui_check.png", 1.0f);
                text("I AM 13+ AND ACCEPT THE TERMS", termsCheck.x + 0.065f, termsCheck.y, 0.042f, false);
            }
            shape(loginButton, over(loginButton) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
            text(forgot ? (birthDigits.empty() ? "E-MAIL ME A CODE" : "SET NEW PASSWORD") : registerAccount ? "REGISTER" : "LOG IN", loginButton.x, loginButton.y, 0.065f, true);
            {
                const std::string linkText = forgot ? "BACK TO LOG IN" : "FORGOT PASSWORD?";
                text(linkText, 0.61f - 0.0315f * static_cast<float>(linkText.size()), boxes[2].y + 0.092f, 0.042f, false);
            }
            // The message (what went wrong), in lines that fit; the hint makes room for a second line.
            // (With nothing else to say: a newer Hiili, if one is out.)
            const std::string said = status.empty() && newerServer.empty() && updateOut
                                         ? "Hiili " + update.version + " is out" + (update.security ? ", with a security fix" : std::string())
                                         : status;
            std::vector<std::string> lines = wrap(said, 36);
            for (size_t line = 0; line < lines.size() && line < 2; line++) {
                text(lines[line], 0.0f, -0.635f - 0.05f * static_cast<float>(line), 0.045f, true);
            }
            if (!newerServer.empty()) {
                // (In the Terms link's place: they can't be accepted on this server before the update.)
                text("CLICK HERE TO DOWNLOAD HIILI " + newerServer, 0.0f, -0.735f, 0.032f, true);
            } else if (lines.size() < 2) {
                // (The Terms first: the game says the update again in the chat.)
                text(needTerms ? "CLICK HERE TO READ THE TERMS AND PRIVACY POLICY"
                     : updateOut ? "CLICK HERE TO DOWNLOAD HIILI " + update.version
                                 : "TAB: NEXT FIELD     ENTER: GO",
                     0.0f, -0.735f, 0.032f, true);
            }

            if (connectNow) {
                connectNow = false;
                Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.35f);
                if (name.empty()) {
                    status = "Type your name first";
                    field = 1;
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                } else if (forgot) {
                    // Without a code typed: the server e-mails one. With it: the password is changed.
                    const bool sendCode = birthDigits.empty();
                    std::string host;
                    uint16_t port = Tomulo::Net::DefaultPort;
                    if (!Tomulo::Net::parseHostPort(server, host, port) || host.empty()) {
                        status = "Bad server address";
                        field = 0;
                        Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                    } else if (!sendCode && birthDigits.size() != 8) {
                        status = "The code has 8 digits";
                        field = 3;
                        Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                    } else if (!sendCode && password.size() < 4) {
                        status = "New password: 4 or more characters";
                        field = 2;
                        Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                    } else {
                        status = "Connecting...";
                        for (GameObject* glyph : glyphs) {
                            glyph->visible = false;
                        }
                        used = 0;
                        text(status, 0.0f, 0.0f, 0.08f, true);
                        renderer->drawFrame(*camera, *scene, 0.0f);
                        Tomulo::NetClient resetter;
                        resetter.setKnownServers("hiili-known-servers.txt");
                        resetter.setVerbose(false);
                        std::string answer;
                        const bool worked = resetter.resetPassword(host, port, Tomulo::Net::sanitizeName(name), sendCode ? 0u : static_cast<uint32_t>(std::stoul(birthDigits)),
                                                                   sendCode ? std::string() : password, answer);
                        status = answer;
                        newerServer = resetter.needsUpdate() ? resetter.getServerVersion() : std::string();
                        if (!newerServer.empty()) {
                            status = "This Hiili is out of date";
                        }
                        if (worked && !sendCode) {
                            // Changed: back to the log in, with the new password still typed.
                            forgot = false;
                            birthDigits.clear();
                            field = 2;
                        } else if (worked) {
                            field = 3;
                        }
                        Tomulo::Audio::playUi(worked ? Tomulo::Sfx::Ui : Tomulo::Sfx::Deny, 0.4f);
                    }
                } else if (password.size() < 4) {
                    status = "Password: 4 or more characters";
                    field = 2;
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                } else if (needTerms && !termsTicked) {
                    status = "Tick the box to accept the Terms";
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                } else if (registerAccount && birthValue(birthDigits) == 0) {
                    status = "Date of birth: day, month and year (DD.MM.YYYY)";
                    field = 3;
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.4f);
                } else {
                    // Show it, then connect (the window waits for the answer).
                    status = "Connecting...";
                    for (GameObject* glyph : glyphs) {
                        glyph->visible = false;
                    }
                    used = 0;
                    text(status, 0.0f, 0.0f, 0.08f, true);
                    renderer->drawFrame(*camera, *scene, 0.0f);
                    std::string error;
                    if (connectToServer(server, name, password, registerAccount, registerAccount ? birthValue(birthDigits) : 0, error)) {
                        if (net->needsLook()) {
                            // A new player (the server has no character for the name): make one before playing.
                            if (bodyParts.empty()) {
                                createCreator();
                            }
                            look = Tomulo::Appearance::randomLook(static_cast<uint32_t>(glfwGetTime() * 1000.0));
                            row = 0;
                            creating = true;
                            status.clear();
                            continue;
                        }
                        saveDefaults(server, name);
                        cleanup();
                        return;
                    }
                    // Just the reason: "Server refused the connection: wrong password" -> "wrong password".
                    size_t colon = error.rfind(": ");
                    status = colon == std::string::npos ? error : error.substr(colon + 2);
                    if (!newerServer.empty()) {
                        // (One line: the download link goes under it.)
                        status = "This Hiili is out of date";
                    }
                    Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.45f);
                    if (!status.empty()) {
                        status[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(status[0])));
                    }
                }
            }
            renderer->drawFrame(*camera, *scene, 0.0f);
        }
        // The window was closed without logging in.
        cleanup();
        quitRequested = true;
    }

    void Application::loadGround() {
        // The first view is built before the first frame. Doing it in one go takes longer than the
        // server waits for an answer (the ground around you is several hundred chunks), and it then
        // drops the connection. Mesh a slice at a time and keep the socket alive. Once the server
        // has said where we stand, aim the slices there instead of at the middle of the world.
        // Meanwhile the loading screen shows: the name of the game and how far the ground is.
        glfwSetWindowTitle(renderer->getWindow(), "Hiili - loading the ground");
        auto start = std::chrono::steady_clock::now();

        // The screen is flat shapes and text in front of the camera, like the login. The camera waits high above
        // the world, so no ground comes between it and the screen.
        const glm::dvec3 cameraWas = camera->getPosition();
        camera->setPosition(cameraWas + glm::dvec3(0.0, 3000.0, 0.0));
        auto makeObject = [&](const char* model, const char* material) {
            GameObject& object = scene->addObject("loading", nullptr, nullptr);
            object.modelName = model;
            object.materialName = material;
            object.solid = false;
            bindRenderResources(object);
            return &object;
        };
        GameObject* backdrop = makeObject(QuadModel, "textures/ui_loading.png");
        GameObject* barTrack = makeObject(QuadModel, "textures/ui_field.png");
        GameObject* barFill = makeObject(QuadModel, "textures/ui_button.png");
        std::vector<GameObject*> glyphs;
        for (size_t i = 0; i < 64; i++) {
            glyphs.push_back(makeObject("primitive:glyph_0", FontMaterial));
        }
        const float barWidth = 0.9f, barHeight = 0.05f, barY = -0.32f;
        float progress = 0.0f;

        auto drawScreen = [&]() {
            int width = 0, windowHeight = 0;
            glfwGetWindowSize(renderer->getWindow(), &width, &windowHeight);
            const float aspect = width > 0 && windowHeight > 0 ? static_cast<float>(width) / static_cast<float>(windowHeight) : 1.0f;
            const float halfHeight = std::tan(glm::radians(camera->getFov()) * 0.5f);
            glm::vec3 front = camera->getFront();
            glm::vec3 right = camera->getRight();
            glm::vec3 up = glm::normalize(glm::cross(right, front));
            glm::mat3 facing(right, up, -front);
            const float pitch = std::asin(std::clamp(-facing[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(facing[2][0], facing[2][2]);
            const float roll = std::atan2(facing[0][1], facing[1][1]);
            const glm::vec3 turn = glm::degrees(glm::vec3(pitch, yaw, roll));
            // Screen units: y from -1 to 1 (up), x reaching the aspect ratio sideways; depth along the view.
            auto place = [&](GameObject* object, float x, float y, float w, float h, float depth) {
                const glm::dvec3 center = camera->getPosition() + glm::dvec3(front * depth + right * (x * halfHeight * depth) + up * (y * halfHeight * depth));
                object->transform = Transform(center, turn, glm::vec3(w * halfHeight * depth, h * halfHeight * depth, 1.0f));
                object->snap();
            };
            size_t used = 0;
            auto text = [&](const std::string& line, float y, float h) {
                const float w = h * 0.75f;
                const float x = -w * static_cast<float>(line.size()) * 0.5f;
                for (size_t i = 0; i < line.size() && used < glyphs.size(); i++) {
                    size_t cell = FontChars.find(line[i]);
                    GameObject* glyph = glyphs[used++];
                    const std::string& model = glyphModelName(cell == std::string::npos ? 0 : cell);
                    if (glyph->modelName != model) {
                        glyph->modelName = model;
                        glyph->model = resolveModel(model);
                    }
                    place(glyph, x + w * (static_cast<float>(i) + 0.5f), y, w, h, 0.95f);
                    glyph->visible = true;
                }
            };
            for (GameObject* glyph : glyphs) {
                glyph->visible = false;
            }
            // The backdrop covers the whole window (a little more, so no edge shows).
            place(backdrop, 0.0f, 0.0f, aspect * 2.2f, 2.2f, 1.1f);
            text("HIILI", 0.22f, 0.32f);
            text("DIG  BUILD  CHOP  EXPLORE", 0.0f, 0.045f);
            place(barTrack, 0.0f, barY, barWidth, barHeight, 1.0f);
            // The fill grows from the left end of the track, inside its border.
            const float fillWidth = std::max(progress * (barWidth - 0.02f), 0.001f);
            place(barFill, -(barWidth - 0.02f) * 0.5f + fillWidth * 0.5f, barY, fillWidth, barHeight - 0.016f, 0.98f);
            // The dots count up; the line keeps its place as they do.
            const int dots = static_cast<int>(glfwGetTime() * 2.0) % 4;
            text("LOADING THE WORLD" + std::string(dots, '.') + std::string(3 - dots, ' '), barY - 0.1f, 0.045f);
            renderer->drawFrame(*camera, *scene, 0.0f);
        };

        glm::dvec3 around(0.0, terrain.groundHeight(0.0, 7.0, 20.0f), 7.0);
        // Until the server has said where we stand, and the whole view there is built: the chunks, then each column's
        // trees, grass and lake sheet (made after the chunks: leaving with only the chunks showed bare lake beds with the
        // fish over them) and the rings of detail (TerrainView::settled).
        // The ground near us waits for the server's word on its area (the area gate, Application::createScene), so the areas
        // that come are put in while the screen shows, and the gate measures from where we stand, not from the camera up here.
        // Before this the areas were left for the game's frames and the gate measured from the camera: the screen ended with
        // a quarter of the view built, and the rest (and the town's pieces) came in over the game's first twenty seconds.
        bool located = false;
        loadingGround = true;
        loadingAround = around;
        terrainView->setLoading(true);
        auto lastLoop = std::chrono::steady_clock::now();
        double farReadyMs = -1.0;
        while (net->isConnected() && !renderer->shouldClose()) {
            glfwPollEvents();
            drawScreen();
            net->service();
            const auto& entities = net->getEntities();
            auto me = entities.find(net->getPlayerId());
            if (me != entities.end()) {
                around = me->second.spawnTransform.position;
                loadingAround = around;
                located = true;
            }
            // (Some tens of milliseconds a loop at most: the town's areas are some each, and the screen keeps moving.)
            applyLoadingAreas(0.03);
            // (Asks the gate again each second, which lets an area go that the server is slow to tell of.)
            const auto now = std::chrono::steady_clock::now();
            terrainView->update(static_cast<float>(std::min(std::chrono::duration<double>(now - lastLoop).count(), 0.1)));
            lastLoop = now;
            if (!located) {
                // (Nothing is built before we know where: the middle of the world, built first, was mostly thrown away.)
                if (std::chrono::steady_clock::now() - start > std::chrono::seconds(90)) {
                    break;
                }
                continue;
            }
            const int built = terrainView->rebuild(terrain, around, 200.0);
            // The land far off too, as far as it is drawn: else the game began with the sky past the edge of the voxels' view
            // and in the gaps of what was still coming, until its squares were made one by one (a thread of their own).
            bool farReady = true;
            if (farGroundView != nullptr && farViewOn) {
                for (const Net::FarEditsMessage& tile : net->takeFarEdits()) {
                    farGroundView->setEdits(tile);
                }
                farGroundView->update(terrain.getSeed(), around, *renderer);
                farReady = farGroundView->covers(around, Tomulo::FarGroundView::ShownReach);
                if (farReady && farReadyMs < 0.0) {
                    farReadyMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                }
            }
            // Never backwards (more comes in view when the server moves us, and the columns come with the chunks).
            progress = std::max(progress, std::min(terrainView->buildProgress(), 0.99f));
            if (located && built == 0 && terrainView->settled() && farReady) {
                break;
            }
            // The rest streams in once the frame loop is running. Don't sit here forever.
            if (std::chrono::steady_clock::now() - start > std::chrono::seconds(90)) {
                break;
            }
        }
        terrainView->setLoading(false);
        // Full, for a moment, before the game. This frame also puts what the last rebuild made on the GPU (Assets::recordUploads),
        // so the game's first frame has all of it.
        progress = 1.0f;
        if (!renderer->shouldClose()) {
            drawScreen();
        }

        for (GameObject* object : {backdrop, barTrack, barFill}) {
            scene->removeObject(object->id);
        }
        for (GameObject* glyph : glyphs) {
            scene->removeObject(glyph->id);
        }
        camera->setPosition(cameraWas);
        // From here the gate measures from the camera again (it follows us from the first frame).
        loadingGround = false;
        terrainView->requestScan();
        terrainView->resetStats();
        std::cout << std::fixed << std::setprecision(1) << "Terrain meshed: " << terrainView->loadedChunks() << " chunks in view in "
                  << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << syncedAreas.size() << " areas from the server" << ", the land far off in " << farReadyMs << " ms" << std::endl;
        std::cout.unsetf(std::ios::floatfield);
        std::cout.precision(6);
    }
}

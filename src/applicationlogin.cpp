#include "application.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>

namespace Tomulo {
    namespace {
        // The same font as the HUD (see application.cpp), kept in sync by hand: here the one with a
        // transparent background and an outline, so the text sits right on the glass.
        const std::string FontChars = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>";
        const char* FontMaterial = "textures/hud_font_name.png";
        const char* QuadModel = "primitive:hud_quad";
        const char* LoginFile = "terraforge-login.txt";
        constexpr size_t GlyphPool = 420;
        // Characters of a field that are shown (a longer text scrolls: the end is shown).
        constexpr size_t VisibleChars = 20;

        // Where the server and name were last time (the password is never stored).
        void loadDefaults(std::string& server, std::string& name) {
            std::ifstream file(LoginFile);
            std::string key, value;
            while (file >> key && std::getline(file, value)) {
                size_t start = value.find_first_not_of(' ');
                value = start == std::string::npos ? std::string() : value.substr(start);
                if (key == "server" && server.empty()) server = value;
                if (key == "name" && name.empty()) name = value;
            }
        }
        void saveDefaults(const std::string& server, const std::string& name) {
            std::ofstream file(LoginFile, std::ios::trunc);
            file << "server " << server << "\nname " << name << "\n";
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
        loadDefaults(server, name);
        if (server.empty()) {
            server = "127.0.0.1";
        }
        bool registerAccount = config.registerAccount;
        std::string status;
        // 0 server, 1 name, 2 password.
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
        camera->setPosition(glm::vec3(0.0f, height, 0.0f));
        camera->lookAt(glm::vec3(30.0f, height - 5.0f, 12.0f));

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
        Shape boxes[3] = {{makeQuad("textures/ui_field.png"), 0.0f, 0.2f, 1.22f, 0.105f}, {makeQuad("textures/ui_field.png"), 0.0f, 0.0f, 1.22f, 0.105f}, {makeQuad("textures/ui_field.png"), 0.0f, -0.2f, 1.22f, 0.105f}};
        Shape check{makeQuad("textures/ui_check.png"), -0.55f, -0.36f, 0.075f, 0.075f};
        // The whole row of the checkbox can be clicked.
        Shape checkRow{nullptr, 0.0f, -0.36f, 1.22f, 0.1f};
        Shape loginButton{makeQuad("textures/ui_button.png"), -0.31f, -0.52f, 0.6f, 0.115f};
        Shape offlineButton{makeQuad("textures/ui_button2.png"), 0.31f, -0.52f, 0.6f, 0.115f};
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
        auto cleanup = [&]() {
            for (GameObject* object : {panel.object, boxes[0].object, boxes[1].object, boxes[2].object, check.object, loginButton.object, offlineButton.object, &sky}) {
                scene->removeObject(object->id);
            }
            for (GameObject* glyph : glyphs) {
                scene->removeObject(glyph->id);
            }
            // The world of the game is made from scratch (with the server's seed when online).
            terrainView->clear();
            delete terrainView;
            terrainView = nullptr;
            camera->setPosition(glm::vec3(4.0f, 2.5f, 6.0f));
            camera->lookAt(glm::vec3(0.0f, 0.0f, 0.0f));
        };

        // Keys pressed before the screen was up do not count.
        cameraController->takeTypedText();
        double backspaceHeld = 0.0;
        double backspaceRepeat = 0.0;
        bool choseOffline = false;
        bool connectNow = false;
        double lastTime = glfwGetTime();
        while (!renderer->shouldClose() && !choseOffline) {
            glfwPollEvents();
            renderer->setTimeOfDay(dayFraction());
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

            // Clicks.
            if (clicked) {
                for (int i = 0; i < 3; i++) {
                    if (over(boxes[i])) {
                        field = i;
                    }
                }
                if (over(checkRow)) {
                    registerAccount = !registerAccount;
                } else if (over(loginButton)) {
                    connectNow = true;
                } else if (over(offlineButton)) {
                    choseOffline = true;
                }
            }
            // Typing: into the field that has the focus.
            std::string* texts[3] = {&server, &name, &password};
            for (char c : cameraController->takeTypedText()) {
                std::string& text = *texts[field];
                bool allowed = field == 0 ? (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == ':' || c == '-' || c == '_') && text.size() < 40
                               : field == 1 ? c != ' ' && text.size() < Tomulo::Net::MaxNameLength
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
                field = (field + (shift ? 2 : 1)) % 3;
            }
            if (cameraController->keyPressed(GLFW_KEY_UP)) {
                field = (field + 2) % 3;
            }
            if (cameraController->keyPressed(GLFW_KEY_F2)) {
                registerAccount = !registerAccount;
            }
            if (cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER)) {
                connectNow = true;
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
                glm::vec3 center = camera->getPosition() + front * depth + right * (x * halfHeight * depth) + up * (y * halfHeight * depth);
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
                    std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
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
            shape(panel, "textures/ui_panel.png", 1.02f);
            text("TERRAFORGE", 0.0f, 0.5f, 0.15f, true);
            text("DIG  BUILD  CHOP  EXPLORE", 0.0f, 0.385f, 0.04f, true);
            const bool cursorOn = std::fmod(now, 1.0) < 0.55;
            const char* labels[3] = {"SERVER", "NAME", "PASSWORD"};
            for (int i = 0; i < 3; i++) {
                shape(boxes[i], field == i ? "textures/ui_field_focus.png" : "textures/ui_field.png", 1.0f);
                text(labels[i], boxes[i].x - boxes[i].w * 0.5f + 0.01f, boxes[i].y + 0.092f, 0.042f, false);
                std::string shown = i == 2 ? std::string(std::min(password.size(), VisibleChars), '*') : tail(*texts[i]);
                if (field == i && cursorOn) {
                    shown += '_';
                }
                text(shown, boxes[i].x - boxes[i].w * 0.5f + 0.035f, boxes[i].y, 0.07f, false);
            }
            shape(check, registerAccount ? "textures/ui_check_on.png" : "textures/ui_check.png", 1.0f);
            text("CREATE A NEW ACCOUNT", check.x + 0.065f, check.y, 0.05f, false);
            shape(loginButton, over(loginButton) ? "textures/ui_button_hot.png" : "textures/ui_button.png", 1.0f);
            text(registerAccount ? "REGISTER" : "LOG IN", loginButton.x, loginButton.y, 0.065f, true);
            shape(offlineButton, over(offlineButton) ? "textures/ui_button2_hot.png" : "textures/ui_button2.png", 1.0f);
            text("PLAY OFFLINE", offlineButton.x, offlineButton.y, 0.055f, true);
            // The message (what went wrong), in lines that fit; the hint makes room for a second line.
            std::vector<std::string> lines = wrap(status, 36);
            for (size_t line = 0; line < lines.size() && line < 2; line++) {
                text(lines[line], 0.0f, -0.635f - 0.05f * static_cast<float>(line), 0.045f, true);
            }
            if (lines.size() < 2) {
                text("TAB: NEXT FIELD     ENTER: GO", 0.0f, -0.735f, 0.032f, true);
            }

            if (connectNow) {
                connectNow = false;
                if (name.empty()) {
                    status = "Type your name first";
                    field = 1;
                } else if (password.size() < 4) {
                    status = "Password: 4 or more characters";
                    field = 2;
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
                    if (connectToServer(server, name, password, registerAccount, error)) {
                        saveDefaults(server, name);
                        cleanup();
                        return;
                    }
                    // Just the reason: "Server refused the connection: wrong password" -> "wrong password".
                    size_t colon = error.rfind(": ");
                    status = colon == std::string::npos ? error : error.substr(colon + 2);
                    if (!status.empty()) {
                        status[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(status[0])));
                    }
                }
            }
            renderer->drawFrame(*camera, *scene, 0.0f);
        }
        cleanup();
        if (!choseOffline) {
            quitRequested = true;
        }
    }
}

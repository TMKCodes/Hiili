#include "application.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>

namespace Tomulo {
    namespace {
        // The same font and flat quad as the HUD (see application.cpp), kept in sync by hand.
        const std::string FontChars = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>";
        const char* FontMaterial = "textures/hud_font.png";
        const char* QuadModel = "primitive:hud_quad";
        const char* BoxMaterial = "textures/hud_slot.png";
        const char* HotMaterial = "textures/hud_selected.png";
        const char* LoginFile = "terraforge-login.txt";
        constexpr size_t GlyphPool = 420;
        // Characters of a field that are shown (a longer text scrolls: the end is shown).
        constexpr size_t VisibleChars = 19;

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

        // The form is flat shapes and text in a plane in front of the camera, like the HUD. Positions are in
        // screen units: x and y from -1 to 1 vertically (x reaches the aspect ratio sideways), y up.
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
        Shape panel{makeQuad(BoxMaterial), 0.0f, -0.05f, 1.75f, 1.75f};
        Shape boxes[3] = {{makeQuad(BoxMaterial), 0.2f, 0.28f, 1.1f, 0.12f}, {makeQuad(BoxMaterial), 0.2f, 0.08f, 1.1f, 0.12f}, {makeQuad(BoxMaterial), 0.2f, -0.12f, 1.1f, 0.12f}};
        Shape toggle{makeQuad(BoxMaterial), 0.0f, -0.3f, 1.4f, 0.11f};
        Shape loginButton{makeQuad(BoxMaterial), -0.42f, -0.5f, 0.75f, 0.13f};
        Shape offlineButton{makeQuad(BoxMaterial), 0.42f, -0.5f, 0.75f, 0.13f};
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
            for (GameObject* object : {panel.object, boxes[0].object, boxes[1].object, boxes[2].object, toggle.object, loginButton.object, offlineButton.object}) {
                scene->removeObject(object->id);
            }
            for (GameObject* glyph : glyphs) {
                scene->removeObject(glyph->id);
            }
        };

        // Keys pressed before the screen was up do not count.
        cameraController->takeTypedText();
        double backspaceHeld = 0.0;
        double backspaceRepeat = 0.0;
        bool choseOffline = false;
        bool connectNow = false;
        while (!renderer->shouldClose() && !choseOffline) {
            glfwPollEvents();
            int width = 0, height = 0;
            glfwGetWindowSize(renderer->getWindow(), &width, &height);
            if (width <= 0 || height <= 0) {
                renderer->drawFrame(*camera, *scene, 0.0f);
                continue;
            }
            const float aspect = static_cast<float>(width) / static_cast<float>(height);
            double cursorX = 0.0, cursorY = 0.0;
            glfwGetCursorPos(renderer->getWindow(), &cursorX, &cursorY);
            const float pointerX = (static_cast<float>(cursorX) / static_cast<float>(width) * 2.0f - 1.0f) * aspect;
            const float pointerY = 1.0f - static_cast<float>(cursorY) / static_cast<float>(height) * 2.0f;
            auto over = [&](const Shape& shape) {
                return std::fabs(pointerX - shape.x) <= shape.w * 0.5f && std::fabs(pointerY - shape.y) <= shape.h * 0.5f;
            };
            const bool clicked = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);

            // Clicks.
            if (clicked) {
                for (int i = 0; i < 3; i++) {
                    if (over(boxes[i])) {
                        field = i;
                    }
                }
                if (over(toggle)) {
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
                double now = glfwGetTime();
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
            auto place = [&](GameObject* object, float x, float y, float w, float h, float depth) {
                // A point of the form lies at distance depth along the view; sizes grow with it to keep the same size on screen.
                glm::vec3 center = camera->getPosition() + front * depth + right * (x * halfHeight * depth) + up * (y * halfHeight * depth);
                float pitch = std::asin(std::clamp(-facing[2][1], -1.0f, 1.0f));
                float yaw = std::atan2(facing[2][0], facing[2][2]);
                float roll = std::atan2(facing[0][1], facing[1][1]);
                object->transform = Transform(center, glm::degrees(glm::vec3(pitch, yaw, roll)), glm::vec3(w * halfHeight * depth, h * halfHeight * depth, 1.0f));
                object->snap();
            };
            auto shape = [&](const Shape& s, bool hot, float depth) {
                s.object->material = renderer->getAssets()->loadMaterial(hot ? HotMaterial : BoxMaterial);
                place(s.object, s.x, s.y, s.w, s.h, depth);
            };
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
                    place(glyph, x + w * (static_cast<float>(i) + 0.5f), y, w, h, 0.97f);
                    glyph->visible = true;
                }
            };
            for (GameObject* glyph : glyphs) {
                glyph->visible = false;
            }
            shape(panel, false, 1.03f);
            const bool cursorOn = std::fmod(glfwGetTime(), 1.0) < 0.55;
            const char* labels[3] = {"SERVER", "NAME", "PASSWORD"};
            for (int i = 0; i < 3; i++) {
                shape(boxes[i], field == i || over(boxes[i]), 1.01f);
                text(labels[i], -0.78f, boxes[i].y, 0.07f, false);
                std::string shown = i == 2 ? std::string(std::min(password.size(), VisibleChars), '*') : tail(*texts[i]);
                if (field == i && cursorOn) {
                    shown += '_';
                }
                text(shown, boxes[i].x - boxes[i].w * 0.5f + 0.03f, boxes[i].y, 0.07f, false);
            }
            shape(toggle, over(toggle), 1.01f);
            text(registerAccount ? "NEW ACCOUNT: YES (CLICK TO CHANGE)" : "NEW ACCOUNT: NO (CLICK TO CHANGE)", toggle.x, toggle.y, 0.05f, true);
            shape(loginButton, over(loginButton), 1.01f);
            text(registerAccount ? "REGISTER" : "LOG IN", loginButton.x, loginButton.y, 0.07f, true);
            shape(offlineButton, over(offlineButton), 1.01f);
            text("PLAY OFFLINE", offlineButton.x, offlineButton.y, 0.06f, true);
            text("TERRAFORGE", 0.0f, 0.55f, 0.14f, true);
            text("TAB: NEXT FIELD    ENTER: GO", 0.0f, -0.82f, 0.04f, true);
            // The message (what went wrong), in lines that fit.
            for (size_t line = 0; line * 34 < status.size() && line < 2; line++) {
                text(status.substr(line * 34, 34), 0.0f, -0.68f - 0.06f * static_cast<float>(line), 0.05f, true);
            }

            if (connectNow) {
                connectNow = false;
                if (name.empty()) {
                    status = "Type your name first";
                    field = 1;
                } else if (password.size() < 4) {
                    status = "The password needs 4 or more characters";
                    field = 2;
                } else {
                    // Show it, then connect (the window waits for the answer).
                    status = "Connecting...";
                    for (GameObject* glyph : glyphs) {
                        glyph->visible = false;
                    }
                    used = 0;
                    text(status, 0.0f, -0.68f, 0.05f, true);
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

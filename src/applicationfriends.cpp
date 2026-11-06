// The FRIENDS pages of the menu (Esc, FRIENDS): our friends, who of them is online, a field to add one by name; a friend clicked
// opens SEND MESSAGE (the chat line opens with "/msg name "), REMOVE FRIEND and BLOCK; and the players we blocked, to unblock
// them or block another by name. The lists are the server's (Net::FriendsMessage, Server/serverfriends.cpp), kept on our
// account; the buttons send the same chat commands a player can type (/friend add|remove, /block, /unblock), and the server
// sends the lists again when they change.
#include "application.hpp"
#include "Audio/audio.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace Tomulo {
namespace {

const std::string FriendsFontChars =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~"
    "\xC5\xC4\xD6\xE5\xE4\xF6";
const char* PlainFont = "textures/hud_font_name.png";
// Online friends in the colour of private messages.
const char* OnlineFont = "textures/hud_font_name_w.png";
// Rows of the friends list and of the blocked list shown at once.
constexpr int FriendRows = 8;

std::string friendsUpper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

std::string friendsLower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

glm::vec3 friendsEuler(const glm::mat3& m) {
    const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
    const float yaw = std::atan2(m[2][0], m[2][2]);
    const float roll = std::atan2(m[0][1], m[1][1]);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

} // namespace

void Application::openChatWith(const std::string& text) {
    menuOpen = false;
    chatOpen = true;
    chatInput = text;
    // Keys typed before are not part of the message.
    cameraController->takeTypedText();
    Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
}

void Application::updateFriendsMenu() {
    auto show = [&](uint32_t id, bool on) {
        if (Tomulo::GameObject* object = scene->findById(id)) object->visible = on;
    };
    const std::string typed = cameraController->takeTypedText();

    const float distance = 0.15f;
    const float halfHeight = distance * std::tan(glm::radians(camera->getFov()) * 0.5f);
    const glm::vec3 front = camera->getFront();
    const glm::vec3 right = camera->getRight();
    const glm::vec3 up = glm::normalize(glm::cross(right, front));
    const glm::mat3 facing(right, up, -front);
    const glm::vec3 eye = glm::vec3(0.0f);
    auto put = [&](uint32_t id, float x, float y, float w, float h, float forward) {
        Tomulo::GameObject* object = scene->findById(id);
        if (object == nullptr) return;
        const glm::vec3 point = eye + front * distance + right * (x * halfHeight) + up * (y * halfHeight);
        const float closer = (distance - forward) / distance;
        object->transform = Tomulo::Transform(eye + (point - eye) * closer, friendsEuler(facing), glm::vec3(w * halfHeight * closer, h * halfHeight * closer, 1.0f));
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
    auto quad = [&](float x, float y, float w, float h, const char* material) {
        if (quads >= menuQuadIds.size()) return;
        const uint32_t id = menuQuadIds[quads++];
        if (Tomulo::GameObject* object = scene->findById(id)) {
            if (object->materialName != material) {
                object->materialName = material;
                object->material = renderer->getAssets()->loadMaterial(material);
            }
        }
        put(id, x, y, w, h, -0.01f);
    };
    // Text as it is (names keep their capitals), in a font (its colour), centered on x or starting at it.
    auto text = [&](float x, float y, float textHeight, const std::string& line, bool centered, const char* font) {
        const float glyphWidth = textHeight * 0.75f;
        for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
            const uint32_t id = menuGlyphIds[glyphs++];
            if (Tomulo::GameObject* glyph = scene->findById(id)) {
                const size_t cell = FriendsFontChars.find(line[g]);
                const std::string model = "primitive:glyph_" + std::to_string(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
                if (glyph->materialName != font) {
                    glyph->materialName = font;
                    glyph->material = renderer->getAssets()->loadMaterial(font);
                    if (font != PlainFont) menuGlyphsTinted = true;
                }
            }
            const float left = centered ? -glyphWidth * static_cast<float>(line.size()) * 0.5f : 0.0f;
            put(id, x + left + glyphWidth * (static_cast<float>(g) + 0.5f), y, glyphWidth, textHeight, 0.01f);
        }
    };
    auto label = [&](float x, float y, float textHeight, const std::string& line, bool centered) {
        text(x, y, textHeight, friendsUpper(line), centered, PlainFont);
    };
    auto button = [&](float x, float y, float w, float h, const std::string& line, float textHeight) {
        const bool hot = over(x, y, w, h);
        quad(x, y, w, h, hot ? "textures/ui_button_hot.png" : "textures/ui_button.png");
        label(x, y, textHeight, line, true);
        return hot && clicked;
    };

    bool acted = clicked;
    // The name field (pages 14 and 16): letters typed go into it; Enter does what its button does.
    bool submit = false;
    if (menuPage == 14 || menuPage == 16) {
        for (char c : typed) {
            if (c > 0x20 && c < 0x7F && friendTyped.size() < Net::MaxNameLength) friendTyped.push_back(c);
        }
        if (cameraController->keyPressed(GLFW_KEY_BACKSPACE) && !friendTyped.empty()) friendTyped.pop_back();
        submit = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
    }
    auto nameField = [&](const char* hint, const char* action) {
        quad(-0.17f, 0.47f, 0.86f, 0.095f, "textures/ui_field_focus.png");
        if (friendTyped.empty()) {
            label(-0.56f, 0.47f, 0.04f, hint, false);
        } else {
            text(-0.56f, 0.47f, 0.05f, friendTyped + (std::fmod(glfwGetTime(), 1.0) < 0.5 ? "_" : ""), false, PlainFont);
        }
        if (button(0.5f, 0.47f, 0.32f, 0.095f, action, 0.045f)) submit = true;
        return submit && !friendTyped.empty();
    };
    // Up and down when a list is longer than its rows (the keys too).
    auto scroller = [&](int count) {
        const int most = std::max(0, count - FriendRows);
        if (count > FriendRows) {
            if (button(0.66f, 0.33f, 0.09f, 0.085f, "^", 0.05f) || cameraController->keyPressed(GLFW_KEY_UP)) friendScroll--;
            if (button(0.66f, 0.33f - 0.1f * (FriendRows - 1), 0.09f, 0.085f, "V", 0.05f) || cameraController->keyPressed(GLFW_KEY_DOWN)) friendScroll++;
        }
        friendScroll = std::clamp(friendScroll, 0, most);
    };

    if (menuPage == 14) {
        put(menuPanelId, 0.0f, -0.02f, 1.5f, 1.62f, -0.02f);
        label(0.0f, 0.64f, 0.08f, "FRIENDS", true);
        if (nameField("TYPE A FRIEND'S NAME", "ADD")) {
            net->sendChat("/friend add " + friendTyped);
            friendTyped.clear();
        }
        // Online first, then by name.
        std::vector<const Net::FriendsMessage::Friend*> order;
        for (const Net::FriendsMessage::Friend& entry : friendsList.friends) order.push_back(&entry);
        std::stable_sort(order.begin(), order.end(), [](const Net::FriendsMessage::Friend* a, const Net::FriendsMessage::Friend* b) {
            if (a->online != b->online) return a->online;
            return friendsLower(a->name) < friendsLower(b->name);
        });
        scroller(static_cast<int>(order.size()));
        if (!friendsKnown) {
            label(0.0f, 0.1f, 0.04f, "THIS SERVER KEEPS NO FRIENDS LIST", true);
        } else if (order.empty()) {
            label(0.0f, 0.18f, 0.04f, "NO FRIENDS YET", true);
            label(0.0f, 0.09f, 0.032f, "TYPE A NAME ABOVE AND PRESS ADD", true);
        }
        for (int row = 0; row < FriendRows && friendScroll + row < static_cast<int>(order.size()); row++) {
            const Net::FriendsMessage::Friend& entry = *order[static_cast<size_t>(friendScroll + row)];
            const float y = 0.33f - 0.1f * static_cast<float>(row);
            const bool hot = over(-0.05f, y, 1.2f, 0.085f);
            quad(-0.05f, y, 1.2f, 0.085f, hot ? "textures/ui_button_hot.png" : "textures/ui_button.png");
            text(-0.6f, y, 0.045f, entry.name, false, entry.online ? OnlineFont : PlainFont);
            text(0.4f, y, 0.036f, entry.online ? "ONLINE" : "OFFLINE", true, entry.online ? OnlineFont : PlainFont);
            if (hot && clicked) {
                friendChosen = entry.name;
                menuPage = 15;
            }
        }
        if (button(-0.3f, -0.55f, 0.52f, 0.095f, "BLOCKED (" + std::to_string(friendsList.blocked.size()) + ")", 0.045f)) {
            menuPage = 16;
            friendTyped.clear();
            friendScroll = 0;
        }
        if (button(0.3f, -0.55f, 0.4f, 0.095f, "BACK", 0.045f)) {
            menuPage = 0;
        }
        label(0.0f, -0.68f, 0.028f, "CLICK A FRIEND TO MESSAGE THEM   ESC: BACK", true);
    } else if (menuPage == 15) {
        put(menuPanelId, 0.0f, 0.0f, 1.2f, 1.3f, -0.02f);
        bool online = false, still = false;
        for (const Net::FriendsMessage::Friend& entry : friendsList.friends) {
            if (friendsLower(entry.name) == friendsLower(friendChosen)) {
                online = entry.online;
                still = true;
            }
        }
        text(0.0f, 0.48f, 0.075f, friendChosen, true, online ? OnlineFont : PlainFont);
        label(0.0f, 0.36f, 0.036f, !still ? "NOT ON YOUR LIST" : online ? "ONLINE" : "OFFLINE", true);
        if (button(0.0f, 0.18f, 0.8f, 0.1f, "SEND MESSAGE", 0.05f)) {
            openChatWith("/msg " + friendChosen + " ");
            return;
        }
        if (still && button(0.0f, 0.04f, 0.8f, 0.1f, "REMOVE FRIEND", 0.05f)) {
            net->sendChat("/friend remove " + friendChosen);
            menuPage = 14;
        }
        if (button(0.0f, -0.1f, 0.8f, 0.1f, "BLOCK", 0.05f)) {
            net->sendChat("/block " + friendChosen);
            menuPage = 14;
        }
        if (button(0.0f, -0.3f, 0.5f, 0.1f, "BACK", 0.05f)) {
            menuPage = 14;
        }
        label(0.0f, -0.45f, 0.028f, "BLOCKED: NO MESSAGES OR CHAT FROM THEM", true);
        label(0.0f, -0.52f, 0.028f, "ESC: BACK", true);
    } else {
        put(menuPanelId, 0.0f, -0.02f, 1.5f, 1.62f, -0.02f);
        label(0.0f, 0.64f, 0.08f, "BLOCKED", true);
        if (nameField("TYPE A NAME TO BLOCK", "BLOCK")) {
            net->sendChat("/block " + friendTyped);
            friendTyped.clear();
        }
        const int count = static_cast<int>(friendsList.blocked.size());
        scroller(count);
        if (count == 0) {
            label(0.0f, 0.18f, 0.04f, "YOU HAVE NOT BLOCKED ANYONE", true);
            label(0.0f, 0.09f, 0.032f, "THEIR MESSAGES AND CHAT DO NOT REACH YOU", true);
        }
        for (int row = 0; row < FriendRows && friendScroll + row < count; row++) {
            const std::string& name = friendsList.blocked[static_cast<size_t>(friendScroll + row)];
            const float y = 0.33f - 0.1f * static_cast<float>(row);
            quad(-0.2f, y, 0.9f, 0.085f, "textures/ui_field.png");
            text(-0.6f, y, 0.045f, name, false, PlainFont);
            if (button(0.42f, y, 0.3f, 0.085f, "UNBLOCK", 0.04f)) {
                net->sendChat("/unblock " + name);
            }
        }
        if (button(0.0f, -0.55f, 0.4f, 0.095f, "BACK", 0.045f)) {
            menuPage = 14;
            friendTyped.clear();
            friendScroll = 0;
        }
        label(0.0f, -0.68f, 0.028f, "ESC: BACK", true);
    }
    if (acted) Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
    for (size_t i = quads; i < menuQuadIds.size(); i++) show(menuQuadIds[i], false);
    for (size_t i = glyphs; i < menuGlyphIds.size(); i++) show(menuGlyphIds[i], false);
}

} // namespace Tomulo

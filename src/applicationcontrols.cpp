// The CONTROLS page of the menu (Esc, CONTROLS, menu page 17): every action of Input/keybinds.hpp under its heading, with
// its two keys. Click a key and press the key or mouse button it should be (Esc: leave it as it was); right click a key to
// empty it. A key two actions share is red, and the line under the list says which. RESET TO DEFAULTS puts every key back.
// Every change is saved to hiili-keys.txt at once, and the hints on screen read the keys from there.
#include "application.hpp"
#include "Audio/audio.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace Tomulo {
namespace {

const std::string ControlsFontChars =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~"
    "\xC5\xC4\xD6\xE5\xE4\xF6";
const char* PlainFont = "textures/hud_font_name.png";
// A key two actions share.
const char* ClashFont = "textures/hud_font_name_r2.png";
// The key waiting to be pressed.
const char* WaitFont = "textures/hud_font_name_w.png";
// Rows of the list shown at once (headings count as rows).
constexpr int ControlRows = 13;

// Capitals, Å Ä Ö too (Latin-1, as the HUD font has them).
std::string controlsUpper(std::string text) {
    for (char& c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x80) c = static_cast<char>(std::toupper(u));
        else if (u == 0xE4 || u == 0xE5 || u == 0xF6) c = static_cast<char>(u - 0x20);
    }
    return text;
}

glm::vec3 controlsEuler(const glm::mat3& m) {
    const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
    const float yaw = std::atan2(m[2][0], m[2][2]);
    const float roll = std::atan2(m[0][1], m[1][1]);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

// The list: a heading before each group's first action (action -1 with the group's name).
struct ControlRow {
    int action;
    const char* heading;
};
std::vector<ControlRow> controlRows() {
    std::vector<ControlRow> rows;
    const char* group = nullptr;
    for (int a = 0; a < Keys::Count; a++) {
        const Keys::ActionInfo& info = Keys::info(static_cast<Keys::Action>(a));
        if (group == nullptr || std::string(group) != info.group) {
            group = info.group;
            rows.push_back({-1, group});
        }
        rows.push_back({a, nullptr});
    }
    return rows;
}

std::string clashText(Keys::Action action, int slot) {
    const std::vector<Keys::Action> with = Keys::conflicts(action, slot);
    if (with.empty()) return "";
    std::string text = Keys::keyName(Keys::code(action, slot)) + " is also ";
    for (size_t i = 0; i < with.size(); i++) {
        text += (i == 0 ? "" : i + 1 == with.size() ? " and " : ", ") + std::string(Keys::info(with[i]).name);
    }
    return text;
}

} // namespace

void Application::updateControlsMenu() {
    auto show = [&](uint32_t id, bool on) {
        if (Tomulo::GameObject* object = scene->findById(id)) object->visible = on;
    };
    // Letters typed here do nothing in the game.
    cameraController->takeTypedText();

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
        object->transform = Tomulo::Transform(eye + (point - eye) * closer, controlsEuler(facing), glm::vec3(w * halfHeight * closer, h * halfHeight * closer, 1.0f));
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
    // (Read every frame, so a click that binds a key is not also a click on a button after it.)
    bool clicked = cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT);
    bool rightClicked = cameraController->mousePressed(GLFW_MOUSE_BUTTON_RIGHT);
    const double scroll = cameraController->takeScroll();

    // Waiting for a key: the first key or button pressed is it (Esc is the menu's: handleMenuKeys stops the wait).
    bool acted = false;
    if (controlsAction >= 0) {
        const int pressed = cameraController->takeAnyPress();
        if (pressed != Keys::None) {
            const Keys::Action action = static_cast<Keys::Action>(controlsAction);
            if (Keys::bindable(pressed)) {
                Keys::bind(action, controlsSlot, pressed);
                Keys::save(KeysFile);
                const std::string clash = clashText(action, controlsSlot);
                controlsNote = clash.empty() ? std::string(Keys::info(action).name) + ": " + Keys::label(action) : clash;
                controlsNoteClash = !clash.empty();
                Tomulo::Audio::playUi(clash.empty() ? Tomulo::Sfx::Ui : Tomulo::Sfx::Deny, 0.3f);
            }
            controlsAction = -1;
        }
        // A press while waiting is the key, not a click on the page as well.
        clicked = false;
        rightClicked = false;
    }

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
    auto text = [&](float x, float y, float textHeight, const std::string& line, bool centered, const char* font) {
        const float glyphWidth = textHeight * 0.75f;
        for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
            const uint32_t id = menuGlyphIds[glyphs++];
            if (Tomulo::GameObject* glyph = scene->findById(id)) {
                const size_t cell = ControlsFontChars.find(line[g]);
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
    auto label = [&](float x, float y, float textHeight, const std::string& line, bool centered, const char* font = PlainFont) {
        text(x, y, textHeight, controlsUpper(line), centered, font);
    };
    auto button = [&](float x, float y, float w, float h, const std::string& line, float textHeight, const char* font = PlainFont) {
        const bool hot = over(x, y, w, h);
        quad(x, y, w, h, hot ? "textures/ui_button_hot.png" : "textures/ui_button.png");
        label(x, y, textHeight, line, true, font);
        return hot && clicked;
    };

    const std::vector<ControlRow> rows = controlRows();
    const int most = std::max(0, static_cast<int>(rows.size()) - ControlRows);
    put(menuPanelId, 0.0f, -0.03f, 1.98f, 1.78f, -0.02f);
    label(0.0f, 0.74f, 0.075f, "CONTROLS", true);

    // Scrolling: the wheel, the arrow buttons, and (not while a key is waiting) the arrow and page keys.
    const float topY = 0.6f, rowStep = 0.086f;
    const float scrollX = 0.915f;
    if (button(scrollX, topY, 0.09f, 0.078f, "^", 0.045f)) controlsScroll -= 3;
    if (button(scrollX, topY - rowStep * (ControlRows - 1), 0.09f, 0.078f, "V", 0.045f)) controlsScroll += 3;
    if (controlsAction < 0) {
        if (cameraController->keyPressed(GLFW_KEY_UP)) controlsScroll--;
        if (cameraController->keyPressed(GLFW_KEY_DOWN)) controlsScroll++;
        if (cameraController->keyPressed(GLFW_KEY_PAGE_UP)) controlsScroll -= ControlRows - 1;
        if (cameraController->keyPressed(GLFW_KEY_PAGE_DOWN)) controlsScroll += ControlRows - 1;
        controlsScroll -= static_cast<int>(std::round(scroll * 2.0));
    }
    controlsScroll = std::clamp(controlsScroll, 0, most);

    // The rows: the action's name, then its two keys.
    const float nameX = -0.9f, firstX = 0.29f, secondX = 0.67f, keyW = 0.36f, keyH = 0.074f;
    std::string hoverNote;
    for (int r = 0; r < ControlRows && controlsScroll + r < static_cast<int>(rows.size()); r++) {
        const ControlRow& row = rows[static_cast<size_t>(controlsScroll + r)];
        const float y = topY - rowStep * static_cast<float>(r);
        if (row.action < 0) {
            label(nameX, y - 0.01f, 0.036f, row.heading, false);
            continue;
        }
        const Keys::Action action = static_cast<Keys::Action>(row.action);
        label(nameX + 0.03f, y, 0.029f, Keys::info(action).name, false);
        for (int slot = 0; slot < Keys::Slots; slot++) {
            const float x = slot == 0 ? firstX : secondX;
            const bool waiting = controlsAction == row.action && controlsSlot == slot;
            const int code = Keys::code(action, slot);
            const bool clash = !Keys::conflicts(action, slot).empty();
            const std::string shown = waiting ? "PRESS A KEY" : code == Keys::None ? "-" : Keys::keyName(code);
            if (button(x, y, keyW, keyH, shown, 0.028f, waiting ? WaitFont : clash ? ClashFont : PlainFont)) {
                // Wait for the key; the press that clicked here is taken as already seen.
                controlsAction = row.action;
                controlsSlot = slot;
                controlsNote.clear();
                cameraController->takeAnyPress();
                acted = true;
            } else if (rightClicked && over(x, y, keyW, keyH) && code != Keys::None) {
                Keys::bind(action, slot, Keys::None);
                Keys::save(KeysFile);
                controlsNote = std::string(Keys::info(action).name) + ": " + Keys::label(action);
                controlsNoteClash = false;
                acted = true;
            }
            if (clash && over(x, y, keyW, keyH)) hoverNote = clashText(action, slot);
        }
    }

    // What happened, or what clashes.
    std::string note;
    const char* noteFont = PlainFont;
    if (controlsAction >= 0) {
        note = std::string("Press the key or mouse button for ") + Keys::info(static_cast<Keys::Action>(controlsAction)).name + "   Esc: as it was";
        noteFont = WaitFont;
    } else if (!hoverNote.empty()) {
        note = hoverNote;
        noteFont = ClashFont;
    } else if (!controlsNote.empty()) {
        note = controlsNote;
        noteFont = controlsNoteClash ? ClashFont : PlainFont;
    } else if (Keys::anyConflict()) {
        note = "Keys in red do two things: point at one to see what";
        noteFont = ClashFont;
    }
    if (!note.empty()) {
        label(0.0f, topY - rowStep * ControlRows - 0.02f, 0.027f, note, true, noteFont);
    }

    const float buttonsY = topY - rowStep * ControlRows - 0.12f;
    if (button(-0.3f, buttonsY, 0.6f, 0.09f, "RESET TO DEFAULTS", 0.04f) && controlsAction < 0) {
        Keys::resetDefaults();
        Keys::save(KeysFile);
        controlsNote = "Every key is as it was at first";
        controlsNoteClash = false;
        acted = true;
    }
    if (button(0.3f, buttonsY, 0.4f, 0.09f, "BACK", 0.045f)) {
        menuPage = 0;
        controlsAction = -1;
        acted = true;
    }
    label(0.0f, buttonsY - 0.1f, 0.025f, "CLICK A KEY TO CHANGE IT   RIGHT CLICK: EMPTY IT   WHEEL: SCROLL   ESC: BACK", true);

    if (acted) Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
    for (size_t i = quads; i < menuQuadIds.size(); i++) show(menuQuadIds[i], false);
    for (size_t i = glyphs; i < menuGlyphIds.size(); i++) show(menuGlyphIds[i], false);
}

} // namespace Tomulo

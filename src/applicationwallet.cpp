#include "application.hpp"
#include "Audio/audio.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace Tomulo {
namespace {

const std::string WalletFontChars =
    " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~"
    "\xC5\xC4\xD6\xE5\xE4\xF6";
const char* Bech32Chars = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";

std::string walletUpper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

glm::vec3 walletEuler(const glm::mat3& m) {
    const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
    const float yaw = std::atan2(m[2][0], m[2][2]);
    const float roll = std::atan2(m[0][1], m[1][1]);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

void wipeSecret(std::string& text) {
    if (!text.empty()) {
        volatile char* bytes = &text[0];
        for (size_t i = 0; i < text.size(); i++) bytes[i] = 0;
    }
    text.clear();
}

std::string clipStatus(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    if (text.size() > 70) text.resize(70);
    return text;
}

// Page 2 is the wallet home, 3 the new password, 4 the new phrase, 5 import, 6 send.
bool allowWalletChar(int page, int field, char c, const std::string& text) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (page == 6 && field == 1) {
        if (text.size() >= 20) return false;
        if (c >= '0' && c <= '9') return text.find_first_of("aAlL") == std::string::npos;
        if (c == '.' && text.find('.') == std::string::npos && text.find_first_of("aAlL") == std::string::npos) return true;
        const char lower = static_cast<char>(std::tolower(u));
        if (lower == 'a' || lower == 'l') {
            std::string next;
            for (char ch : text) next.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
            next.push_back(lower);
            return next == "a" || next == "al" || next == "all";
        }
        return false;
    }
    if (page == 6 && field == 0) {
        if (text.size() >= 90) return false;
        if (c == ':') return true;
        return std::strchr(Bech32Chars, static_cast<char>(std::tolower(u))) != nullptr;
    }
    if (page == 5 && field == 0) {
        return (std::isalpha(u) || c == ' ') && text.size() < 400;
    }
    return u >= 32 && u < 127 && text.size() < 64;
}

std::vector<std::string> phraseLines(const std::string& phrase) {
    std::vector<std::string> words;
    std::string word;
    for (char c : phrase) {
        if (c == ' ') {
            if (!word.empty()) {
                words.push_back(word);
                word.clear();
            }
        } else {
            word.push_back(c);
        }
    }
    if (!word.empty()) words.push_back(word);
    std::vector<std::string> lines;
    for (size_t i = 0; i < words.size(); i += 4) {
        std::string line;
        for (size_t j = i; j < words.size() && j < i + 4; j++) {
            if (!line.empty()) line.push_back(' ');
            line += words[j];
        }
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> wrapTail(const std::string& text, size_t width, size_t maxLines) {
    std::vector<std::string> lines;
    if (text.empty()) {
        lines.emplace_back();
        return lines;
    }
    for (size_t i = 0; i < text.size(); i += width) lines.push_back(text.substr(i, width));
    if (lines.size() > maxLines) lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(maxLines));
    return lines;
}

std::string meters(float value) {
    const long whole = std::lround(value);
    if (std::fabs(value - static_cast<float>(whole)) < 0.01f) return std::to_string(whole);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f", static_cast<double>(value));
    return buffer;
}

void splitHalf(const std::string& text, std::string& first, std::string& second) {
    if (text.size() <= 36) {
        first = text;
        second.clear();
        return;
    }
    const size_t mid = text.size() / 2;
    first = text.substr(0, mid);
    second = text.substr(mid);
}

} // namespace

void Application::wipeWalletEntry() {
    wipeSecret(walletPassword);
    wipeSecret(walletPassword2);
    wipeSecret(walletWords);
}

void Application::noteWallet(const std::string& text, bool error, bool toast) {
    walletStatus = clipStatus(text);
    walletStatusError = error;
    if (toast && !walletStatus.empty()) showMessage(walletStatus);
}

void Application::walletTick() {
    const double now = glfwGetTime();
    const KasWallet::Event event = kasWallet.tick();
    parcelWalletEvent(event);
    if (event == KasWallet::Failed) {
        noteWallet(kasWallet.status().empty() ? "the wallet could not finish" : kasWallet.status(), true, !walletQuietRefresh);
        if (walletSendState == 1) {
            walletSendState = 3;
            walletSendAt = now;
            walletSendNote = walletStatus;
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.35f);
        }
        walletQuietRefresh = false;
        walletNextRefresh = now + 20.0;
    } else if (event == KasWallet::Saved) {
        wipeWalletEntry();
        menuPage = 2;
        walletField = 0;
        walletStatus = "saved on this computer";
        walletStatusError = false;
        walletQuietRefresh = false;
        showMessage("Wallet saved on this computer");
        if (kasWallet.startRefresh().empty()) walletNextRefresh = now + 15.0;
    } else if (event == KasWallet::Unlocked) {
        wipeWalletEntry();
        menuPage = 2;
        walletField = 0;
        walletStatus = "unlocked";
        walletStatusError = false;
        walletQuietRefresh = false;
        showMessage("Wallet unlocked");
        if (kasWallet.startRefresh().empty()) walletNextRefresh = now + 15.0;
    } else if (event == KasWallet::Refreshed) {
        walletQuietRefresh = false;
        if (walletStatusError) {
            walletStatus.clear();
            walletStatusError = false;
        }
        walletNextRefresh = now + 15.0;
    } else if (event == KasWallet::Sent) {
        walletAmount.clear();
        walletStatus = "sent";
        if (!kasWallet.txid().empty()) {
            std::string id = kasWallet.txid();
            if (id.size() > 18) id.resize(18);
            walletStatus = "sent " + id;
        }
        walletStatusError = false;
        walletSendState = 2;
        walletSendAt = now;
        walletSendNote = walletStatus;
        Tomulo::Audio::playUi(Tomulo::Sfx::Place, 0.5f, 1.3f);
        walletQuietRefresh = false;
        showMessage("KAS sent");
        if (kasWallet.startRefresh().empty()) {
            walletQuietRefresh = true;
            walletNextRefresh = now + 15.0;
        }
    }
    if (kasWallet.unlocked() && !kasWallet.busy() && now >= walletNextRefresh) {
        if (kasWallet.startRefresh().empty()) {
            walletQuietRefresh = true;
            walletNextRefresh = now + 15.0;
        } else {
            walletNextRefresh = now + 5.0;
        }
    }
}

void Application::updateWalletMenu() {
    auto show = [&](uint32_t id, bool on) {
        if (Tomulo::GameObject* object = scene->findById(id)) object->visible = on;
    };
    // Typed keys belong to the wallet fields. Pages 0 and 1 discard them instead.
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
        object->transform = Tomulo::Transform(eye + (point - eye) * closer, walletEuler(facing), glm::vec3(w * halfHeight * closer, h * halfHeight * closer, 1.0f));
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
    auto button = [&](float x, float y, float w, float h, const std::string& text, float textHeight) {
        const bool hot = over(x, y, w, h);
        quad(x, y, w, h, hot ? "textures/ui_button_hot.png" : "textures/ui_button.png");
        const std::string line = walletUpper(text);
        const float glyphWidth = textHeight * 0.75f;
        for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
            const uint32_t id = menuGlyphIds[glyphs++];
            if (Tomulo::GameObject* glyph = scene->findById(id)) {
                const size_t cell = WalletFontChars.find(line[g]);
                const std::string& model = glyphModelName(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
            }
            put(id, x + glyphWidth * (static_cast<float>(g) + 0.5f - static_cast<float>(line.size()) * 0.5f), y, glyphWidth, textHeight, 0.01f);
        }
        return hot && clicked;
    };
    auto label = [&](float x, float y, float textHeight, const std::string& text, bool centered) {
        const std::string line = walletUpper(text);
        const float glyphWidth = textHeight * 0.75f;
        for (size_t g = 0; g < line.size() && glyphs < menuGlyphIds.size(); g++) {
            const uint32_t id = menuGlyphIds[glyphs++];
            if (Tomulo::GameObject* glyph = scene->findById(id)) {
                const size_t cell = WalletFontChars.find(line[g]);
                const std::string& model = glyphModelName(cell == std::string::npos ? 0 : cell);
                if (glyph->modelName != model) {
                    glyph->modelName = model;
                    glyph->model = resolveModel(model);
                }
            }
            const float left = centered ? -glyphWidth * static_cast<float>(line.size()) * 0.5f : 0.0f;
            put(id, x + left + glyphWidth * (static_cast<float>(g) + 0.5f), y, glyphWidth, textHeight, 0.01f);
        }
    };

    // 250000 -> 250,000 (like Parcels::formatKas writes KAS).
    auto grouped = [](const std::string& number) {
        const size_t end = std::min(number.find('.'), number.size());
        std::string out;
        for (size_t i = 0; i < number.size(); i++) {
            if (i > 0 && i < end && (end - i) % 3 == 0) out += ',';
            out += number[i];
        }
        return out;
    };

    // The server says this account may not use the wallet (under 18, or no date of birth given yet): every wallet page is
    // this one instead (the server refuses the wallet's requests anyway).
    const bool walletBlocked = parcelOfferKnown && parcelOffer.walletAge != Net::WalletAllowed && ((menuPage >= 2 && menuPage <= 8) || menuPage == 12);
    const bool askBirth = walletBlocked && parcelOffer.walletAge == Net::WalletNeedsBirth;
    std::string* field = nullptr;
    if (askBirth) field = &walletBirth;
    else if (walletBlocked) field = nullptr;
    else if (menuPage == 2 && kasWallet.fileExists() && !kasWallet.unlocked()) field = &walletPassword;
    else if (menuPage == 3) field = walletField == 0 ? &walletPassword : &walletPassword2;
    else if (menuPage == 5) field = walletField == 0 ? &walletWords : &walletPassword;
    else if (menuPage == 6) field = walletField == 0 ? &walletTo : &walletAmount;

    if (field != nullptr) {
        for (char c : typed) {
            if (askBirth) {
                if (std::isdigit(static_cast<unsigned char>(c)) && field->size() < 8) field->push_back(c);
                continue;
            }
            if (!allowWalletChar(menuPage, walletField, c, *field)) continue;
            if (menuPage == 6 && walletField == 0) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            field->push_back(c);
        }
    }
    const double now = glfwGetTime();
    if (field != nullptr && cameraController->keyDown(GLFW_KEY_BACKSPACE)) {
        if (walletBackspaceHeld == 0.0) {
            walletBackspaceHeld = now;
            walletBackspaceNext = now + 0.4;
            if (!field->empty()) field->pop_back();
        } else if (now >= walletBackspaceNext) {
            walletBackspaceNext = now + 0.04;
            if (!field->empty()) field->pop_back();
        }
    } else {
        walletBackspaceHeld = 0.0;
    }

    auto focusField = [&](int index, float x, float y, float w, float h) {
        quad(x, y, w, h, walletField == index ? "textures/ui_field_focus.png" : "textures/ui_field.png");
        if (clicked && over(x, y, w, h)) walletField = index;
        return clicked && over(x, y, w, h);
    };
    auto pasteInto = [&](std::string& dest) {
        const char* clip = glfwGetClipboardString(renderer->getWindow());
        if (clip == nullptr || clip[0] == '\0') {
            noteWallet("the clipboard is empty", true, false);
            return;
        }
        for (const char* p = clip; *p != '\0'; p++) {
            char c = *p;
            if (c == '\n' || c == '\r' || c == '\t') c = ' ';
            if (!allowWalletChar(menuPage, walletField, c, dest)) continue;
            if (menuPage == 6 && walletField == 0) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            dest.push_back(c);
        }
    };

    auto beginSave = [&](const std::string& words) {
        if (kasWallet.busy()) {
            walletStatus = "still working";
            return;
        }
        if (menuPage == 3 && walletPassword != walletPassword2) {
            noteWallet("the passwords do not match", true, true);
            return;
        }
        std::string phrase = words;
        const std::string err = kasWallet.startSave(phrase, walletPassword);
        wipeSecret(phrase);
        if (!err.empty()) noteWallet(err, true, true);
        else {
            walletStatus = "checking password";
            walletStatusError = false;
        }
    };
    auto beginUnlock = [&]() {
        if (kasWallet.busy()) {
            walletStatus = "still working";
            return;
        }
        const std::string err = kasWallet.startUnlock(walletPassword);
        if (!err.empty()) noteWallet(err, true, true);
        else {
            walletStatus = "checking password";
            walletStatusError = false;
        }
    };
    auto beginSend = [&](bool everything) {
        if (walletSendState == 1) return; // already on its way: the page shows it
        if (everything) walletAmount = "all";
        if (kasWallet.busy()) {
            noteWallet("still working", true, true);
            return;
        }
        const std::string err = kasWallet.send(walletTo, walletAmount);
        walletSendAt = now;
        if (!err.empty()) {
            noteWallet(err, true, true);
            walletSendState = 3;
            walletSendNote = walletStatus;
            Tomulo::Audio::playUi(Tomulo::Sfx::Deny, 0.35f);
        } else {
            walletStatus = "sending";
            walletStatusError = false;
            walletSendState = 1;
            walletSendNote.clear();
        }
    };

    bool mouseActed = false;
    put(menuPanelId, 0.0f, 0.0f, 1.7f, 1.7f, -0.02f);
    auto sendBirth = [&]() {
        const uint32_t birth = birthValue(walletBirth);
        if (birth == 0) {
            noteWallet("type your date of birth: DD.MM.YYYY", true, true);
        } else if (net != nullptr) {
            net->sendBirthDate(birth);
            walletStatus = "sent";
            walletStatusError = false;
        }
    };

    if (walletBlocked) {
        label(0.0f, 0.72f, 0.06f, "KASPA WALLET", true);
        if (askBirth) {
            label(0.0f, 0.54f, 0.032f, "THE WALLET IS AVAILABLE FROM AGE 18", true);
            label(0.0f, 0.46f, 0.028f, "YOUR ACCOUNT HAS NO DATE OF BIRTH YET. IT CAN'T BE CHANGED LATER", true);
            label(0.0f, 0.30f, 0.04f, "DATE OF BIRTH  DD.MM.YYYY", true);
            if (focusField(0, 0.0f, 0.16f, 1.1f, 0.1f)) mouseActed = true;
            label(0.0f, 0.16f, 0.045f, birthShown(walletBirth) + (std::fmod(now, 1.0) < 0.55 ? "_" : ""), true);
            if (button(0.0f, -0.02f, 0.7f, 0.1f, "SAVE", 0.05f)) {
                mouseActed = true;
                sendBirth();
            }
        } else {
            label(0.0f, 0.40f, 0.045f, "THE WALLET IS AVAILABLE FROM AGE 18", true);
            label(0.0f, 0.28f, 0.028f, "YOUR COINS AND LAND STAY YOURS, AND MONSTERS STILL DROP COINS", true);
        }
        if (button(0.0f, -0.44f, 0.6f, 0.09f, "BACK", 0.045f)) {
            mouseActed = true;
            menuPage = 0;
        }
        label(0.0f, -0.58f, 0.028f, "ESC: BACK TO THE MENU", true);
    } else if (menuPage == 4) {
        label(0.0f, 0.72f, 0.055f, "WRITE THESE 24 WORDS DOWN", true);
        label(0.0f, 0.62f, 0.03f, "THEY OPEN THE WALLET. THIS SCREEN SHOWS THEM ONCE.", true);
        const std::vector<std::string> lines = phraseLines(kasWallet.mnemonic());
        for (size_t i = 0; i < lines.size() && i < 6; i++) {
            label(0.0f, 0.46f - 0.11f * static_cast<float>(i), 0.04f, lines[i], true);
        }
        if (button(0.0f, -0.32f, 0.7f, 0.1f, "NEXT", 0.05f)) {
            mouseActed = true;
            menuPage = 3;
            walletField = 0;
            walletStatus = "choose a password of at least 8 characters";
            walletStatusError = false;
        }
        label(0.0f, -0.58f, 0.028f, "ESC: BACK, AND THE PHRASE IS DISCARDED", true);
    } else if (menuPage == 3) {
        label(0.0f, 0.68f, 0.06f, "CHOOSE A PASSWORD", true);
        label(0.0f, 0.52f, 0.03f, "IT STAYS ON THIS COMPUTER WITH THE PHRASE", true);
        label(-0.62f, 0.32f, 0.035f, "PASSWORD", false);
        if (focusField(0, 0.15f, 0.32f, 0.95f, 0.09f)) mouseActed = true;
        label(0.15f, 0.32f, 0.04f, std::string(std::min(walletPassword.size(), size_t{28}), '*'), true);
        label(-0.62f, 0.12f, 0.035f, "CONFIRM", false);
        if (focusField(1, 0.15f, 0.12f, 0.95f, 0.09f)) mouseActed = true;
        label(0.15f, 0.12f, 0.04f, std::string(std::min(walletPassword2.size(), size_t{28}), '*'), true);
        if (button(0.0f, -0.16f, 0.7f, 0.1f, "SAVE", 0.05f)) {
            mouseActed = true;
            beginSave(kasWallet.mnemonic());
        }
        if (button(0.0f, -0.34f, 0.7f, 0.1f, "BACK", 0.05f)) {
            mouseActed = true;
            menuPage = kasWallet.mnemonic().empty() ? 2 : 4;
        }
        label(0.0f, -0.58f, 0.028f, "ESC: BACK TO THE WORDS", true);
    } else if (menuPage == 5) {
        label(0.0f, 0.72f, 0.06f, "IMPORT A PHRASE", true);
        label(-0.72f, 0.56f, 0.032f, "24 WORDS", false);
        if (focusField(0, 0.0f, 0.28f, 1.45f, 0.42f)) mouseActed = true;
        const std::vector<std::string> lines = wrapTail(walletWords, 36, 5);
        for (size_t i = 0; i < lines.size(); i++) {
            label(0.0f, 0.42f - 0.07f * static_cast<float>(i), 0.032f, lines[i], true);
        }
        if (button(0.55f, 0.56f, 0.4f, 0.08f, "PASTE", 0.04f)) {
            mouseActed = true;
            walletField = 0;
            pasteInto(walletWords);
        }
        label(-0.72f, -0.02f, 0.032f, "PASSWORD", false);
        if (focusField(1, 0.15f, -0.02f, 0.95f, 0.09f)) mouseActed = true;
        label(0.15f, -0.02f, 0.04f, std::string(std::min(walletPassword.size(), size_t{28}), '*'), true);
        if (button(0.0f, -0.24f, 0.7f, 0.1f, "IMPORT", 0.05f)) {
            mouseActed = true;
            beginSave(walletWords);
        }
        if (button(0.0f, -0.42f, 0.7f, 0.1f, "BACK", 0.05f)) {
            mouseActed = true;
            wipeWalletEntry();
            menuPage = 2;
        }
        label(0.0f, -0.62f, 0.028f, "ESC: BACK", true);
    } else if (menuPage == 7) {
        label(0.0f, 0.74f, 0.06f, "LAND PARCELS", true);
        label(0.0f, 0.65f, 0.026f, "ONLY YOU DIG AND BUILD IN YOUR PARCEL. NOBODY FIGHTS THERE", true);
        float y = 0.53f;
        if (!parcelOfferKnown) {
            label(0.0f, y, 0.032f, "WAITING FOR THE SERVER", true);
            y -= 0.12f;
        } else if (!parcelOffer.enabled) {
            label(0.0f, y, 0.03f, parcelOffer.reason.empty() ? "PARCELS ARE NOT SOLD HERE" : parcelOffer.reason, true);
            y -= 0.12f;
        } else {
            std::string perSquareMeter = Tomulo::Parcels::formatKas(parcelOffer.sompiPerSquareMeter) + " KAS PER M2";
            if (parcelOffer.usdMicroPerSquareMeter > 0) {
                char usd[32];
                std::snprintf(usd, sizeof(usd), "$%.4g", parcelOffer.usdMicroPerSquareMeter * 1.0e-6);
                perSquareMeter = std::string(usd) + " PER M2 (" + Tomulo::Parcels::formatKas(parcelOffer.sompiPerSquareMeter) + " KAS NOW)";
            }
            label(0.0f, y + 0.035f, 0.024f, perSquareMeter + ", PAID FROM THIS WALLET", true);
            y -= 0.04f;
            for (size_t i = 0; i < parcelOffer.tiers.size(); i++) {
                const Net::ParcelTierInfo& tier = parcelOffer.tiers[i];
                const std::string text = "RADIUS " + meters(tier.radius) + " M, " + std::to_string(std::lround(Tomulo::Parcels::area(tier.radius)))
                                         + " M2: " + Tomulo::Parcels::formatKas(tier.price) + " KAS"
                                         + (parcelOffer.usdPicoPerKas > 0 ? " (" + Tomulo::Parcels::usdText(tier.price, parcelOffer.usdPicoPerKas) + ")" : std::string());
                if (button(0.0f, y, 1.45f, 0.095f, text, 0.032f)) {
                    mouseActed = true;
                    if (!kasWallet.unlocked()) noteParcel("unlock the wallet first", true, true);
                    else {
                        parcelChoice = static_cast<int>(i);
                        menuPage = 8;
                    }
                }
                y -= 0.115f;
            }
        }
        if (parcelOfferKnown && parcelOffer.enabled && !kasWallet.unlocked()) {
            label(0.0f, y + 0.03f, 0.024f, "UNLOCK THE WALLET TO BUY", true);
            y -= 0.04f;
        }
        double land = 0.0;
        bool anyActive = false, anyUnused = false;
        for (const Net::OwnedParcel& parcel : ownedParcels) {
            if (parcel.active) land += Tomulo::Parcels::area(parcel.radius);
            anyActive = anyActive || parcel.active;
            anyUnused = anyUnused || !parcel.active;
        }
        label(0.0f, y, 0.032f, ownedParcels.empty() ? "YOU OWN NO PARCEL YET"
                                : anyActive    ? "YOUR PARCELS: " + std::to_string(std::lround(land)) + " M2 IN USE"
                                               : "YOUR PARCELS",
              true);
        y -= 0.1f;
        // An unused parcel either becomes a new circle where we stand (it joins our land if it overlaps it) or grows the
        // parcel we stand in or next to.
        const Tomulo::Parcels::Parcel* growing = parcelToExtend();
        if (anyUnused && anyActive) {
            label(0.0f, y + 0.035f, 0.022f, growing != nullptr ? "EXTEND: ADD ITS AREA TO THE PARCEL YOU STAND IN (IT GROWS AROUND ITS MIDDLE)"
                                                               : "STAND IN YOUR PARCEL TO EXTEND IT, OR ACTIVATE NEXT TO IT",
                  true);
            y -= 0.04f;
        }
        size_t shown = 0;
        for (const Net::OwnedParcel& parcel : ownedParcels) {
            if (y < -0.36f) break;
            const std::string areaText = std::to_string(std::lround(Tomulo::Parcels::area(parcel.radius))) + " M2";
            const std::string size = "RADIUS " + meters(parcel.radius) + " M (" + areaText + ")";
            if (parcel.active) {
                label(0.0f, y, 0.028f, size + " AT " + std::to_string(std::lround(parcel.x)) + ", " + std::to_string(std::lround(parcel.z)), true);
            } else if (growing != nullptr) {
                if (button(-0.375f, y, 0.72f, 0.09f, "ACTIVATE HERE: R " + meters(parcel.radius) + " M", 0.026f)) {
                    mouseActed = true;
                    activateParcel(parcel.id);
                }
                const float grown = Tomulo::Parcels::grownRadius(growing->radius, parcel.radius);
                if (button(0.375f, y, 0.72f, 0.09f, "EXTEND MY PARCEL: R " + meters(growing->radius) + " TO " + meters(grown) + " M", 0.026f)) {
                    mouseActed = true;
                    extendParcel(parcel.id);
                }
            } else if (button(0.0f, y, 1.45f, 0.09f, "ACTIVATE HERE: " + size, 0.03f)) {
                mouseActed = true;
                activateParcel(parcel.id);
            }
            y -= 0.105f;
            shown++;
        }
        if (anyUnused) label(0.0f, -0.415f, 0.024f, "ACTIVATING A PARCEL ASKS FOR IT AT ONCE AND ENDS YOUR 14-DAY RIGHT TO CANCEL", true);
        if (shown < ownedParcels.size()) label(0.0f, y + 0.04f, 0.024f, "+" + std::to_string(ownedParcels.size() - shown) + " MORE", true);
        if (button(0.0f, -0.48f, 0.5f, 0.08f, "BACK", 0.04f)) {
            mouseActed = true;
            menuPage = 2;
        }
        label(0.0f, -0.60f, 0.026f, "ESC: BACK", true);
    } else if (menuPage == 12) {
        // Coins (the game's money; beasts and monsters drop them too), bought with KAS on their own page: it works where
        // parcels are not sold too.
        label(0.0f, 0.74f, 0.06f, "BUY COINS", true);
        label(0.0f, 0.65f, 0.026f, "COINS FOR YOUR PURSE. BEASTS AND MONSTERS DROP THEM TOO", true);
        float y = 0.50f;
        if (!parcelOfferKnown) {
            label(0.0f, y, 0.032f, "WAITING FOR THE SERVER", true);
            y -= 0.12f;
        } else if (parcelOffer.coinPacks.empty()) {
            label(0.0f, y, 0.03f, "COINS ARE NOT SOLD HERE", true);
            y -= 0.12f;
        } else {
            label(0.0f, y + 0.035f, 0.024f, "PAID FROM THIS WALLET. BUYING COINS IS OPTIONAL", true);
            y -= 0.05f;
            for (size_t i = 0; i < parcelOffer.coinPacks.size(); i++) {
                const Net::CoinPackInfo& pack = parcelOffer.coinPacks[i];
                const std::string text = grouped(std::to_string(pack.coins)) + " COINS: " + Tomulo::Parcels::formatKas(pack.price) + " KAS"
                                         + (parcelOffer.usdPicoPerKas > 0 ? " (" + Tomulo::Parcels::usdText(pack.price, parcelOffer.usdPicoPerKas) + ")" : std::string());
                if (button(0.0f, y, 1.45f, 0.095f, text, 0.032f)) {
                    mouseActed = true;
                    if (!kasWallet.unlocked()) noteParcel("unlock the wallet first", true, true);
                    else {
                        parcelChoice = static_cast<int>(Net::CoinTierBase) + static_cast<int>(i);
                        menuPage = 8;
                    }
                }
                y -= 0.115f;
            }
            if (!kasWallet.unlocked()) {
                label(0.0f, y + 0.03f, 0.024f, "UNLOCK THE WALLET TO BUY", true);
                y -= 0.04f;
            }
        }
        if (button(0.0f, -0.48f, 0.5f, 0.08f, "BACK", 0.04f)) {
            mouseActed = true;
            menuPage = 2;
        }
        label(0.0f, -0.60f, 0.026f, "ESC: BACK", true);
    } else if (menuPage == 8 && parcelChoice >= static_cast<int>(Net::CoinTierBase)) {
        const size_t index = static_cast<size_t>(parcelChoice - static_cast<int>(Net::CoinTierBase));
        if (index >= parcelOffer.coinPacks.size()) {
            menuPage = 12;
        } else {
            const Net::CoinPackInfo& pack = parcelOffer.coinPacks[index];
            label(0.0f, 0.72f, 0.06f, "BUY COINS", true);
            label(0.0f, 0.56f, 0.04f, grouped(std::to_string(pack.coins)) + " COINS", true);
            label(0.0f, 0.42f, 0.06f, Tomulo::Parcels::formatKas(pack.price) + " KAS", true);
            if (parcelOffer.usdPicoPerKas > 0) {
                char rate[48];
                std::snprintf(rate, sizeof(rate), "1 KAS = $%.3g", parcelOffer.usdPicoPerKas * 1.0e-12);
                label(0.0f, 0.355f, 0.024f, "ABOUT " + Tomulo::Parcels::usdText(pack.price, parcelOffer.usdPicoPerKas).substr(1) + " (" + rate + ", THE PRICE HOLDS WHILE YOU PAY)", true);
            }
            label(0.0f, 0.30f, 0.028f, "PAID FROM THIS WALLET TO", true);
            std::string first, second;
            splitHalf(parcelOffer.address, first, second);
            label(0.0f, 0.22f, 0.028f, first, true);
            label(0.0f, 0.15f, 0.028f, second, true);
            label(0.0f, 0.04f, 0.032f, kasWallet.balanceKnown() ? "BALANCE " + kasWallet.balanceText() + " KAS" : "BALANCE ...", true);
            label(0.0f, -0.06f, 0.024f, "THE COINS GO INTO YOUR PURSE WHEN THE PAYMENT IS " + std::to_string(parcelOffer.confirmations) + " DAA DEEP", true);
            label(0.0f, -0.12f, 0.024f, "(THE PURSE TAKES NO BAG SLOT: A FULL BAG IS FINE)", true);
            label(0.0f, -0.165f, 0.024f, "PAY NOW ASKS FOR THEM AT ONCE: ONCE THEY ARE IN YOUR PURSE,", true);
            label(0.0f, -0.2f, 0.024f, "YOU LOSE YOUR 14-DAY RIGHT TO CANCEL", true);
            if (button(-0.38f, -0.28f, 0.6f, 0.1f, "PAY NOW", 0.05f)) {
                mouseActed = true;
                buyParcel(parcelChoice);
                menuPage = 12;
            }
            if (button(0.38f, -0.28f, 0.6f, 0.1f, "CANCEL", 0.045f)) {
                mouseActed = true;
                menuPage = 12;
            }
            label(0.0f, -0.58f, 0.026f, "ESC: BACK", true);
        }
    } else if (menuPage == 8) {
        if (parcelChoice < 0 || parcelChoice >= static_cast<int>(parcelOffer.tiers.size())) {
            menuPage = 7;
        } else {
            const Net::ParcelTierInfo& tier = parcelOffer.tiers[static_cast<size_t>(parcelChoice)];
            label(0.0f, 0.72f, 0.06f, "BUY A PARCEL", true);
            label(0.0f, 0.56f, 0.04f, "RADIUS " + meters(tier.radius) + " M, " + std::to_string(std::lround(Tomulo::Parcels::area(tier.radius))) + " M2", true);
            label(0.0f, 0.42f, 0.06f, Tomulo::Parcels::formatKas(tier.price) + " KAS", true);
            if (parcelOffer.usdPicoPerKas > 0) {
                char rate[48];
                std::snprintf(rate, sizeof(rate), "1 KAS = $%.3g", parcelOffer.usdPicoPerKas * 1.0e-12);
                label(0.0f, 0.355f, 0.024f, "ABOUT " + Tomulo::Parcels::usdText(tier.price, parcelOffer.usdPicoPerKas).substr(1) + " (" + rate + ", THE PRICE HOLDS WHILE YOU PAY)", true);
            }
            label(0.0f, 0.30f, 0.028f, "PAID FROM THIS WALLET TO", true);
            std::string first, second;
            splitHalf(parcelOffer.address, first, second);
            label(0.0f, 0.22f, 0.028f, first, true);
            label(0.0f, 0.15f, 0.028f, second, true);
            label(0.0f, 0.04f, 0.032f, kasWallet.balanceKnown() ? "BALANCE " + kasWallet.balanceText() + " KAS" : "BALANCE ...", true);
            label(0.0f, -0.06f, 0.024f, "YOURS WHEN THE PAYMENT IS " + std::to_string(parcelOffer.confirmations) + " DAA DEEP. THEN ACTIVATE IT", true);
            label(0.0f, -0.12f, 0.024f, "WHERE YOU STAND. IT CAN'T BE MOVED AFTER THAT", true);
            label(0.0f, -0.18f, 0.024f, "ACTIVATING IT ENDS YOUR 14-DAY RIGHT TO CANCEL", true);
            if (button(-0.38f, -0.28f, 0.6f, 0.1f, "PAY NOW", 0.05f)) {
                mouseActed = true;
                buyParcel(parcelChoice);
                menuPage = 7;
            }
            if (button(0.38f, -0.28f, 0.6f, 0.1f, "CANCEL", 0.045f)) {
                mouseActed = true;
                menuPage = 7;
            }
            label(0.0f, -0.58f, 0.026f, "ESC: BACK", true);
        }
    } else if (menuPage == 6) {
        label(0.0f, 0.72f, 0.06f, "SEND KAS", true);
        const std::string balance = kasWallet.balanceKnown() ? "BALANCE " + kasWallet.balanceText() : "BALANCE ...";
        label(0.0f, 0.58f, 0.04f, balance, true);
        label(-0.72f, 0.42f, 0.032f, "TO", false);
        if (focusField(0, 0.0f, 0.24f, 1.45f, 0.2f)) mouseActed = true;
        std::string first, second;
        splitHalf(walletTo, first, second);
        label(0.0f, 0.28f, 0.03f, first, true);
        label(0.0f, 0.20f, 0.03f, second, true);
        if (button(0.0f, 0.06f, 0.45f, 0.08f, "PASTE", 0.04f)) {
            mouseActed = true;
            walletField = 0;
            pasteInto(walletTo);
        }
        label(-0.72f, -0.10f, 0.032f, "AMOUNT", false);
        if (focusField(1, 0.15f, -0.10f, 0.7f, 0.09f)) mouseActed = true;
        label(0.15f, -0.10f, 0.04f, walletAmount, true);
        if (walletSendState == 1) {
            // On its way: one lit bar with moving dots in place of both buttons, which take no clicks meanwhile.
            const int dots = static_cast<int>((now - walletSendAt) * 3.0) % 4;
            quad(0.0f, -0.30f, 1.36f, 0.1f, "textures/ui_button_hot.png");
            label(0.0f, -0.30f, 0.05f, "SENDING" + std::string(static_cast<size_t>(dots), '.') + std::string(static_cast<size_t>(3 - dots), ' '),
                  true);
        } else {
            if (button(-0.38f, -0.30f, 0.6f, 0.1f, "SEND", 0.05f)) {
                mouseActed = true;
                beginSend(false);
            }
            // Only fills in the amount; SEND sends it.
            if (button(0.38f, -0.30f, 0.6f, 0.1f, "SEND ALL", 0.045f)) {
                mouseActed = true;
                walletAmount = "all";
                walletField = 1;
            }
        }
        // The answer, right above the buttons: sent (with the start of the transaction id) or why it was refused.
        if ((walletSendState == 2 || walletSendState == 3) && now - walletSendAt < 12.0 && !walletSendNote.empty()) {
            std::string note = walletSendState == 2 ? "OK! " + walletSendNote : "NOT SENT: " + walletSendNote;
            if (note.size() > 60) note.resize(60);
            label(0.0f, -0.20f, walletSendState == 2 ? 0.034f : 0.026f, note, true);
        }
        if (button(0.0f, -0.46f, 0.5f, 0.09f, "BACK", 0.045f)) {
            mouseActed = true;
            menuPage = 2;
        }
        label(0.0f, -0.64f, 0.028f, "ESC: BACK", true);
    } else {
        label(0.0f, 0.72f, 0.06f, "KASPA WALLET", true);
        label(0.0f, 0.60f, 0.028f, "KEYS STAY ON THIS COMPUTER", true);
        label(0.0f, 0.54f, 0.028f, "THE GAME NEVER HOLDS YOUR KAS", true);
        if (kasWallet.unlocked()) {
            const std::string balance = kasWallet.balanceKnown() ? kasWallet.balanceText() + " KAS" : "KAS ...";
            label(0.0f, 0.38f, 0.07f, balance, true);
            std::string first, second;
            splitHalf(kasWallet.address(), first, second);
            label(0.0f, 0.22f, 0.03f, first, true);
            label(0.0f, 0.14f, 0.03f, second, true);
            if (button(-0.38f, -0.02f, 0.55f, 0.09f, "COPY", 0.045f)) {
                mouseActed = true;
                if (!kasWallet.address().empty()) {
                    glfwSetClipboardString(renderer->getWindow(), kasWallet.address().c_str());
                    walletStatus = "address copied";
                    walletStatusError = false;
                }
            }
            if (button(0.38f, -0.02f, 0.55f, 0.09f, "SEND", 0.045f)) {
                mouseActed = true;
                menuPage = 6;
                walletField = 0;
            }
            if (button(-0.38f, -0.18f, 0.55f, 0.09f, "REFRESH", 0.04f)) {
                mouseActed = true;
                const std::string err = kasWallet.startRefresh();
                if (!err.empty()) noteWallet(err, true, true);
                else {
                    walletQuietRefresh = false;
                    walletStatus = "checking the balance";
                    walletStatusError = false;
                    walletNextRefresh = now + 15.0;
                }
            }
            if (button(-0.38f, -0.30f, 0.55f, 0.09f, "LAND PARCELS", 0.034f)) {
                mouseActed = true;
                menuPage = 7;
            }
            if (button(0.38f, -0.30f, 0.55f, 0.09f, "COINS", 0.042f)) {
                mouseActed = true;
                menuPage = 12;
            }
            if (button(0.38f, -0.18f, 0.55f, 0.09f, "LOCK", 0.045f)) {
                mouseActed = true;
                if (kasWallet.busy()) walletStatus = "still working";
                else {
                    kasWallet.lock();
                    wipeWalletEntry();
                    walletField = 0;
                    walletStatus = "locked";
                    walletStatusError = false;
                }
            }
        } else if (kasWallet.fileExists()) {
            label(0.0f, 0.34f, 0.04f, "PASSWORD", true);
            if (focusField(0, 0.0f, 0.18f, 1.1f, 0.1f)) mouseActed = true;
            label(0.0f, 0.18f, 0.045f, std::string(std::min(walletPassword.size(), size_t{32}), '*'), true);
            if (button(0.0f, -0.02f, 0.7f, 0.1f, "UNLOCK", 0.05f)) {
                mouseActed = true;
                beginUnlock();
            }
            if (button(-0.38f, -0.18f, 0.55f, 0.09f, "LAND PARCELS", 0.034f)) {
                mouseActed = true;
                menuPage = 7;
            }
            if (button(0.38f, -0.18f, 0.55f, 0.09f, "COINS", 0.042f)) {
                mouseActed = true;
                menuPage = 12;
            }
        } else {
            if (button(0.0f, 0.22f, 0.9f, 0.11f, "CREATE WALLET", 0.05f)) {
                mouseActed = true;
                std::string made = kasWallet.makeMnemonic();
                if (made.empty()) noteWallet(kasWallet.status().empty() ? "could not make a phrase" : kasWallet.status(), true, true);
                else {
                    wipeSecret(made);
                    wipeWalletEntry();
                    menuPage = 4;
                    walletField = 0;
                    walletStatus = "write the words down";
                    walletStatusError = false;
                }
            }
            if (button(0.0f, 0.04f, 0.9f, 0.11f, "IMPORT PHRASE", 0.05f)) {
                mouseActed = true;
                wipeWalletEntry();
                menuPage = 5;
                walletField = 0;
                walletStatus.clear();
                walletStatusError = false;
            }
            if (button(-0.38f, -0.14f, 0.55f, 0.09f, "LAND PARCELS", 0.034f)) {
                mouseActed = true;
                menuPage = 7;
            }
            if (button(0.38f, -0.14f, 0.55f, 0.09f, "COINS", 0.042f)) {
                mouseActed = true;
                menuPage = 12;
            }
        }
        if (button(0.0f, -0.44f, 0.6f, 0.09f, "BACK", 0.045f)) {
            mouseActed = true;
            wipeWalletEntry();
            menuPage = 0;
        }
        label(0.0f, -0.58f, 0.028f, "ESC: BACK TO THE MENU", true);
    }
    if (menuPage >= 7) {
        if (!parcelStatus.empty()) label(0.0f, -0.70f, 0.026f, parcelStatus, true);
    } else if (!walletStatus.empty()) {
        label(0.0f, -0.70f, 0.026f, walletStatus, true);
    }

    const bool twoFields = menuPage == 3 || menuPage == 5 || menuPage == 6;
    const bool enter = cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER);
    const bool tab = cameraController->keyPressed(GLFW_KEY_TAB);
    if (!mouseActed && tab && twoFields && !walletBlocked) walletField = walletField == 0 ? 1 : 0;
    if (!mouseActed && enter && walletBlocked) {
        if (askBirth) sendBirth();
    } else if (!mouseActed && enter) {
        if (menuPage == 4) {
            menuPage = 3;
            walletField = 0;
            walletStatus = "choose a password of at least 8 characters";
            walletStatusError = false;
        } else if (menuPage == 3) beginSave(kasWallet.mnemonic());
        else if (menuPage == 5) beginSave(walletWords);
        else if (menuPage == 6) beginSend(false);
        else if (menuPage == 2 && kasWallet.fileExists() && !kasWallet.unlocked()) beginUnlock();
    }
    if (mouseActed) Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);

    for (size_t i = quads; i < menuQuadIds.size(); i++) show(menuQuadIds[i], false);
    for (size_t i = glyphs; i < menuGlyphIds.size(); i++) show(menuGlyphIds[i], false);
}

} // namespace Tomulo

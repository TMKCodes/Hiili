#include "application.hpp"
#include "Audio/audio.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

// Reporting a player on the client: with the chat line open (Enter) the mouse is free of the game, and a click on a player or on a
// line they said opens a small menu with their name and REPORT, then the reasons. What is chosen goes to the server as the chat
// command /report <name> <reason> (Server/servermoderation.cpp), which keeps the report with what that player said lately and
// where they were, and says in the chat that it has it. OTHER puts the command on the chat line for the player to say what happened.
namespace Tomulo {
    namespace {
        std::string upper(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            return text;
        }
        std::string lower(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }
        // The reasons, as the server's /report takes them, and what each is for.
        struct Reason {
            const char* word;
            const char* label;
        };
        const Reason Reasons[] = {
            {"chat", "CHAT: WHAT THEY SAID"},
            {"griefing", "GRIEFING: BREAKING OR TAKING WHAT IS NOT THEIRS"},
            {"cheating", "CHEATING"},
            {"name", "NAME: THEIR NAME"},
            {"other", "OTHER: SAY WHAT HAPPENED"},
        };
        constexpr int ReasonCount = static_cast<int>(sizeof(Reasons) / sizeof(Reasons[0]));
        // The panel: the title, a gap, then the rows to choose from, a gap and the keys.
        constexpr size_t Columns = 52;
        constexpr size_t Rows = 10;
        constexpr int FirstRow = 2;
        int rowsOf(int step) { return step == 0 ? 2 : ReasonCount + 1; }
    }

    void Application::clickToReport() {
        if (net == nullptr) {
            return;
        }
        int windowWidth = 0, windowHeight = 0;
        glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
        double mouseX = 0.0, mouseY = 0.0;
        glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
        if (windowWidth <= 0 || windowHeight <= 0) {
            return;
        }
        const float ndcX = static_cast<float>(mouseX / windowWidth * 2.0 - 1.0);
        const float ndcY = static_cast<float>(1.0 - mouseY / windowHeight * 2.0);
        std::string name;
        // A line in the chat.
        for (const ChatRowArea& area : chatRowAreas) {
            if (ndcX >= area.left && ndcX <= area.right && ndcY <= area.top && ndcY >= area.bottom) {
                name = area.speaker;
                if (name.empty()) {
                    return;
                }
                break;
            }
        }
        // A player under the cursor, not behind the ground, as far as they are drawn.
        if (name.empty()) {
            glm::dvec3 origin;
            glm::vec3 direction;
            if (!rayThrough(mouseX, mouseY, origin, direction)) {
                return;
            }
            glm::dvec3 point;
            glm::vec3 normal;
            float distance = 0.0f;
            const float reach = 80.0f;
            const float blocked = terrain.raycast(origin, direction, reach, point, normal, distance) ? distance : reach;
            const uint32_t someone = playerUnderRay(origin, direction, blocked, reach);
            const auto& entities = net->getEntities();
            const auto found = entities.find(someone);
            if (someone == 0 || found == entities.end()) {
                return;
            }
            name = found->second.name;
        }
        if (name.empty() || lower(name) == lower(config.playerName)) {
            return;
        }
        openReport(name);
    }

    void Application::openReport(const std::string& name) {
        // The chat line closes (what was typed with it), so the keys are the menu's.
        chatOpen = false;
        chatInput.clear();
        reportOpen = true;
        reportName = name;
        reportStep = 0;
        reportSelected = 0;
        reportHovered = -1;
        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
    }

    void Application::chooseReport(int row) {
        if (net == nullptr) {
            reportOpen = false;
            return;
        }
        Tomulo::Audio::playUi(Tomulo::Sfx::Ui, 0.3f);
        if (reportStep == 0) {
            if (row == 0) {
                reportStep = 1;
                reportSelected = 0;
                reportHovered = -1;
            } else {
                reportOpen = false;
            }
            return;
        }
        if (row >= ReasonCount) {
            reportStep = 0;
            reportSelected = 0;
            reportHovered = -1;
            return;
        }
        reportOpen = false;
        const std::string command = "/report " + reportName + " " + Reasons[row].word;
        if (std::string(Reasons[row].word) == "other") {
            // The player says what happened on the chat line, and Enter sends it.
            chatOpen = true;
            chatInput = command + " ";
            cameraController->takeTypedText();
            showMessage("Say what happened, then press Enter to send the report (Esc: don't send)", 4.0);
            return;
        }
        net->sendChat(command);
    }

    void Application::handleReportKeys() {
        if (cameraController->keyPressed(GLFW_KEY_ESCAPE)) {
            reportOpen = false;
            return;
        }
        const int count = rowsOf(reportStep);
        if (cameraController->keyPressed(GLFW_KEY_DOWN)) {
            reportSelected = (reportSelected + 1) % count;
        }
        if (cameraController->keyPressed(GLFW_KEY_UP)) {
            reportSelected = (reportSelected + count - 1) % count;
        }
        reportSelected = std::clamp(reportSelected, 0, count - 1);
        // 1 to 6 choose a row too (and do not change the hotbar meanwhile).
        for (int i = 0; i < count; i++) {
            if (cameraController->keyPressed(GLFW_KEY_1 + i)) {
                chooseReport(i);
                return;
            }
        }
        // Enter is eaten here, so it does not open the chat as well.
        if (cameraController->keyPressed(GLFW_KEY_ENTER) || cameraController->keyPressed(GLFW_KEY_KP_ENTER)) {
            chooseReport(reportSelected);
        }
    }

    void Application::updateReportPanel(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight) {
        std::vector<std::string> lines;
        const bool shown = reportOpen && !menuOpen && !chatOpen;
        if (shown) {
            const int count = rowsOf(reportStep);
            // The row under the mouse (the HUD's camera is at the origin; the panel faces it), as layoutTextPanel lays them.
            const float lineHeight = glyphWidth * (32.0f / 24.0f) * 1.3f;
            const glm::vec3 topLeft = center - right * (glyphWidth * static_cast<float>(Columns) * 0.5f) + up * (lineHeight * static_cast<float>(Rows - 1) * 0.5f);
            int hovered = -1;
            {
                int windowWidth = 0, windowHeight = 0;
                glfwGetWindowSize(renderer->getWindow(), &windowWidth, &windowHeight);
                double mouseX = 0.0, mouseY = 0.0;
                glfwGetCursorPos(renderer->getWindow(), &mouseX, &mouseY);
                const float aspect = windowHeight > 0 ? static_cast<float>(windowWidth) / static_cast<float>(windowHeight) : 1.0f;
                const float ndcX = windowWidth > 0 ? static_cast<float>(mouseX / windowWidth * 2.0 - 1.0) : 0.0f;
                const float ndcY = windowHeight > 0 ? static_cast<float>(1.0 - mouseY / windowHeight * 2.0) : 0.0f;
                const glm::vec3 mouse = front * glm::dot(center, front) + right * (ndcX * halfHeight * aspect) + up * (ndcY * halfHeight);
                const float across = glm::dot(mouse - topLeft, right);
                const int row = static_cast<int>(std::floor(glm::dot(topLeft - mouse, up) / lineHeight + 0.5f));
                if (across >= 0.0f && across <= glyphWidth * static_cast<float>(Columns) && row >= FirstRow && row < FirstRow + count) {
                    hovered = row - FirstRow;
                }
            }
            // The mouse moving onto a row chooses it, as the arrow keys do; a click takes it.
            if (hovered >= 0 && hovered != reportHovered) {
                reportSelected = hovered;
            }
            reportHovered = hovered;
            if (cameraController->mousePressed(GLFW_MOUSE_BUTTON_LEFT) && hovered >= 0) {
                chooseReport(hovered);
            }
        }
        if (reportOpen && !menuOpen && !chatOpen) {
            const int count = rowsOf(reportStep);
            auto row = [&](int index, const std::string& text) { return std::string(reportSelected == index ? "> " : "  ") + std::to_string(index + 1) + " " + text; };
            if (reportStep == 0) {
                lines.push_back(upper(reportName));
                lines.push_back("");
                lines.push_back(row(0, "REPORT"));
                lines.push_back(row(1, "CANCEL"));
            } else {
                lines.push_back("REPORT " + upper(reportName) + " FOR");
                lines.push_back("");
                for (int i = 0; i < ReasonCount; i++) {
                    lines.push_back(row(i, Reasons[i].label));
                }
                lines.push_back(row(ReasonCount, "BACK"));
            }
            while (lines.size() < static_cast<size_t>(FirstRow + count + 1)) {
                lines.push_back("");
            }
            lines.push_back(reportStep == 0 ? "CLICK OR ENTER: CHOOSE   ESC: CLOSE" : "CLICK OR ENTER: SEND TO THE ADMINS   ESC: CANCEL");
        }
        layoutTextPanel(reportPanelId, reportGlyphIds, "report", lines, Columns, Rows, center, right, up, front, glyphWidth);
    }
}

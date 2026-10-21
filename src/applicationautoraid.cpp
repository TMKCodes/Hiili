#include "application.hpp"

#include <cmath>
#include <iostream>
#include <queue>
#include <sstream>

#include "Game/combat.hpp"
#include "Game/cooking.hpp"

// The raid autopilot (/autoraid): an admin's showcase run through the nearest dungeon raid. It holds the keys and the mouse
// button a player would (CameraController::setSyntheticKey) and turns the camera smoothly, so the client sends the usual
// inputs and the server decides everything as it does for anyone. The server must first answer that the player is an admin.
namespace Tomulo {
    namespace {
        constexpr double StageAsking = 6.0;
        constexpr double StageSettle = 3.0;
        constexpr double StageRoom = 150.0;
        constexpr double StageLair = 300.0;
        constexpr double StageBoss = 600.0;
        constexpr double StageChest = 60.0;
        constexpr double RunLimit = 45.0 * 60.0;
        constexpr float Cell = 0.5f;
        constexpr int MaxExpanded = 60000;
        

        const char* stageName(int stage) {
            static const char* names[] = {"off", "asking", "travel", "settle", "rooms", "lair", "boss", "chest", "done"};
            return stage >= 0 && stage < 9 ? names[stage] : "?";
        }
        float wrapDegrees(float degrees) {
            while (degrees > 180.0f) degrees -= 360.0f;
            while (degrees < -180.0f) degrees += 360.0f;
            return degrees;
        }
        bool insideRoom(const Terrain::DungeonRoom& room, const glm::dvec3& at, float margin) {
            return std::fabs(at.x - room.center.x) <= room.half.x + margin && std::fabs(at.z - room.center.y) <= room.half.y + margin
                   && at.y > room.floor - 2.0f && at.y < room.floor + room.height + 1.0f;
        }
    }

    void Application::autoRaidStage(AutoRaid::Stage stage, const std::string& log) {
        autoRaid.stage = stage;
        autoRaid.stageStart = glfwGetTime();
        autoRaid.hasPath = false;
        autoRaid.failures = 0;
        autoRaid.target = 0;
        std::cout << "[autoraid] " << stageName(static_cast<int>(stage)) << (log.empty() ? "" : ": " + log) << std::endl;
    }

    void Application::startAutoRaid(bool record) {
        if (net == nullptr) {
            showMessage("/autoraid needs a server");
            return;
        }
        autoRaid = AutoRaid();
        autoRaid.record = record;
        autoRaid.runStart = glfwGetTime();
        // The server says if we may (admins only); nothing moves before it does.
        net->sendChat("/autoraid");
        cameraController->realInputPressed();
        autoRaidStage(AutoRaid::Stage::Asking, record ? "asking the server (and recording)" : "asking the server");
    }

    void Application::autoRaidGranted() {
        Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) {
            stopAutoRaid("not in a world");
            return;
        }
        const glm::dvec3 at = self->transform.position;
        Terrain::Lair lair;
        if (!terrain.nearestLair(at.x, at.z, 16000.0f, lair) || !terrain.dungeonRooms(lair.key, autoRaid.rooms) || autoRaid.rooms.empty()) {
            stopAutoRaid("no dungeon found");
            return;
        }
        autoRaid.key = lair.key;
        // The order: from the first room on, always the nearest room not yet visited (another level counts as 40 m farther).
        size_t entry = 0;
        autoRaid.boxLow = autoRaid.boxHigh = autoRaid.rooms[0].center;
        autoRaid.top = -1.0e9f;
        for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
            const Terrain::DungeonRoom& room = autoRaid.rooms[i];
            if (room.entry) entry = i;
            if (room.lair) autoRaid.lair = i;
            autoRaid.boxLow = glm::min(autoRaid.boxLow, room.center - glm::dvec2(room.half));
            autoRaid.boxHigh = glm::max(autoRaid.boxHigh, room.center + glm::dvec2(room.half));
            autoRaid.top = std::max(autoRaid.top, room.floor + room.height + 1.0f);
        }
        std::vector<bool> done(autoRaid.rooms.size(), false);
        done[autoRaid.lair] = true;
        size_t current = entry;
        if (current != autoRaid.lair) {
            autoRaid.order.push_back(current);
            done[current] = true;
        }
        for (;;) {
            size_t next = autoRaid.rooms.size();
            double best = 1.0e18;
            for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
                if (done[i]) continue;
                const double cost = glm::distance(autoRaid.rooms[i].center, autoRaid.rooms[current].center) + 40.0 * std::abs(autoRaid.rooms[i].level - autoRaid.rooms[current].level);
                if (cost < best) {
                    best = cost;
                    next = i;
                }
            }
            if (next == autoRaid.rooms.size()) break;
            done[next] = true;
            autoRaid.order.push_back(next);
            current = next;
        }
        // Third person, a little closer than usual: the run is filmed from just behind.
        cameraMode = CameraMode::ThirdPerson;
        autoRaid.savedFollow = followDistance;
        followDistance = 4.5f;
        const Terrain::DungeonRoom& first = autoRaid.rooms[entry];
        std::ostringstream tp;
        tp << "/tp " << first.center.x << " " << first.floor + 0.3f << " " << first.center.y;
        net->sendChat(tp.str());
        autoRaid.waitUntil = glfwGetTime() + 3.5;
        std::cout << "[autoraid] dungeon with " << autoRaid.rooms.size() << " rooms, lair at (" << static_cast<int>(lair.center.x) << ", " << static_cast<int>(lair.center.y)
                  << "); " << tp.str() << std::endl;
        autoRaidStage(AutoRaid::Stage::Travel, "to the first room");
    }

    void Application::stopAutoRaid(const std::string& why, bool finished) {
        if (autoRaid.stage == AutoRaid::Stage::Off) {
            return;
        }
        cameraController->clearSynthetic();
        if (autoRaid.savedFollow > 0.0f) {
            followDistance = autoRaid.savedFollow;
        }
        if (autoRaid.recordingOurs && videoRecorder.isRecording()) {
            stopRecording(finished ? std::string() : "autoraid stopped");
        }
        const double took = glfwGetTime() - autoRaid.runStart;
        std::cout << "[autoraid] " << (finished ? "finished" : "stopped") << " after " << static_cast<int>(took) << " s: " << why << std::endl;
        showMessage(std::string(finished ? "Autoraid finished: " : "Autoraid stopped: ") + why, 4.0);
        autoRaid.stage = AutoRaid::Stage::Off;
    }

    bool Application::autoRaidBlocked(double x, float y, double z) const {
        for (const auto& box : autoRaid.obstacles) {
            const glm::dvec3& c = box.first;
            const glm::vec4& h = box.second;
            if (y + 1.8f < c.y - h.y || y + 0.2f > c.y + h.y) continue;
            const double r = glm::radians(static_cast<double>(h.w));
            const double dx = x - c.x, dz = z - c.z;
            const double lx = std::cos(r) * dx - std::sin(r) * dz;
            const double lz = std::sin(r) * dx + std::cos(r) * dz;
            if (std::fabs(lx) < h.x + 0.3 && std::fabs(lz) < h.z + 0.3) return true;
        }
        return false;
    }

    bool Application::autoRaidFloor(double x, double z, float nearY, float& floor) const {
        auto solid = [&](float y) { return terrain.sample(glm::dvec3(x, y, z)) >= 0.5f; };
        for (float y = nearY + 1.1f; y >= nearY - 2.6f; y -= 0.1f) {
            if (!solid(y + 0.05f) && solid(y - 0.05f)) {
                if (solid(y + 0.5f) || solid(y + 1.2f) || solid(y + 1.75f) || autoRaidBlocked(x, y, z)) {
                    return false;
                }
                floor = y;
                return true;
            }
        }
        return false;
    }

    bool Application::autoRaidPlan(const glm::dvec3& goal, float radius) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) return false;
        autoRaid.goal = goal;
        autoRaid.goalRadius = radius;
        autoRaid.planAt = glfwGetTime();
        // The placed boxes in the way (walls on the lair's doorways, crates, chests, cages; not what hangs overhead).
        autoRaid.obstacles.clear();
        const glm::dvec3 from = self->transform.position;
        const double reach = glm::distance(glm::dvec2(from.x, from.z), glm::dvec2(goal.x, goal.z)) + 30.0;
        for (const auto& entry : placed.getObjects()) {
            const Tomulo::Building::PlacedObject& object = entry.second;
            if (glm::distance(glm::dvec2(object.position.x, object.position.z), glm::dvec2(from.x, from.z)) > reach) continue;
            const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(object.asset);
            if (asset == nullptr || asset->size.y < 0.3f || std::max(asset->size.x, asset->size.z) < 0.35f) continue;
            autoRaid.obstacles.push_back({object.position, glm::vec4(asset->size * 0.5f, object.rotation.y)});
        }
        struct Node {
            int ix, iz;
            float y, g;
            int parent;
        };
        std::vector<Node> nodes;
        std::unordered_map<uint64_t, int> seen;
        std::unordered_map<uint64_t, float> floors;
        auto keyOf = [](int ix, int iz, float y) {
            return (static_cast<uint64_t>(ix + (1 << 20)) << 40) | (static_cast<uint64_t>(iz + (1 << 20)) << 20) | static_cast<uint64_t>(std::lround(y * 2.0f) + (1 << 19));
        };
        auto center = [](int i) { return (static_cast<double>(i) + 0.5) * Cell; };
        auto floorOf = [&](int ix, int iz, float nearY, float& out) {
            const uint64_t key = keyOf(ix, iz, nearY);
            auto known = floors.find(key);
            if (known != floors.end()) {
                out = known->second;
                return !std::isnan(out);
            }
            float found = 0.0f;
            const bool ok = autoRaidFloor(center(ix), center(iz), nearY, found);
            floors[key] = ok ? found : std::nanf("");
            out = found;
            return ok;
        };
        const int sx = static_cast<int>(std::floor(from.x / Cell)), sz = static_cast<int>(std::floor(from.z / Cell));
        float sy = static_cast<float>(from.y);
        nodes.push_back({sx, sz, sy, 0.0f, -1});
        seen[keyOf(sx, sz, sy)] = 0;
        using Open = std::pair<float, int>;
        std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
        auto heuristic = [&](int ix, int iz, float y) {
            return static_cast<float>(glm::distance(glm::dvec2(center(ix), center(iz)), glm::dvec2(goal.x, goal.z))) + std::fabs(y - static_cast<float>(goal.y));
        };
        open.push({heuristic(sx, sz, sy), 0});
        int found = -1, expanded = 0;
        static const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
        static const int dz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
        while (!open.empty() && expanded < MaxExpanded) {
            const int at = open.top().second;
            open.pop();
            const Node node = nodes[static_cast<size_t>(at)];
            expanded++;
            if (glm::distance(glm::dvec2(center(node.ix), center(node.iz)), glm::dvec2(goal.x, goal.z)) <= radius && std::fabs(node.y - static_cast<float>(goal.y)) < 1.6f) {
                found = at;
                break;
            }
            for (int d = 0; d < 8; d++) {
                const int nx = node.ix + dx[d], nz = node.iz + dz[d];
                float ny = 0.0f;
                if (!floorOf(nx, nz, node.y, ny)) continue;
                if (ny - node.y > 1.05f || node.y - ny > 2.5f) continue;
                if (d >= 4) {
                    float a = 0.0f, b = 0.0f;
                    if (!floorOf(node.ix + dx[d], node.iz, node.y, a) || !floorOf(node.ix, node.iz + dz[d], node.y, b)) continue;
                }
                const float step = (d >= 4 ? 1.414f : 1.0f) * Cell + std::max(0.0f, ny - node.y) * 0.6f;
                const float g = node.g + step;
                const uint64_t key = keyOf(nx, nz, ny);
                auto old = seen.find(key);
                if (old != seen.end() && nodes[static_cast<size_t>(old->second)].g <= g) continue;
                const int index = static_cast<int>(nodes.size());
                nodes.push_back({nx, nz, ny, g, at});
                seen[key] = index;
                open.push({g + heuristic(nx, nz, ny), index});
            }
        }
        autoRaid.path.clear();
        autoRaid.pathAt = 0;
        if (found < 0) {
            autoRaid.hasPath = false;
            std::cout << "[autoraid] no way found to (" << static_cast<int>(goal.x) << ", " << static_cast<int>(goal.y) << ", " << static_cast<int>(goal.z) << ") after "
                      << expanded << " steps" << std::endl;
            return false;
        }
        for (int at = found; at >= 0; at = nodes[static_cast<size_t>(at)].parent) {
            const Node& node = nodes[static_cast<size_t>(at)];
            autoRaid.path.push_back(glm::dvec3(center(node.ix), node.y, center(node.iz)));
        }
        std::reverse(autoRaid.path.begin(), autoRaid.path.end());
        autoRaid.hasPath = true;
        autoRaid.lastMoved = glfwGetTime();
        autoRaid.lastSpot = from;
        return true;
    }

    void Application::autoRaidFace(const glm::dvec3& point, double frameSeconds) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) return;
        // The way: from the player (so the walk goes there); the tilt: from the camera, so the crosshair's ray meets it.
        const glm::dvec3 feet = self->transform.position;
        const glm::dvec3 eye = camera->getPosition();
        const float wantYaw = glm::degrees(static_cast<float>(std::atan2(point.z - feet.z, point.x - feet.x)));
        const double flat = glm::distance(glm::dvec2(eye.x, eye.z), glm::dvec2(point.x, point.z));
        const float wantPitch = std::clamp(glm::degrees(static_cast<float>(std::atan2(point.y - eye.y, std::max(flat, 0.5)))), -35.0f, 15.0f);
        const glm::vec3 front = camera->getFront();
        const float yaw = glm::degrees(std::atan2(front.z, front.x));
        const float pitch = glm::degrees(std::asin(std::clamp(front.y, -1.0f, 1.0f)));
        // Eased, and no faster than a steady hand: no jumps, no jitter close to the aim.
        const float ease = 1.0f - static_cast<float>(std::exp(-frameSeconds * 4.0));
        const float most = static_cast<float>(frameSeconds) * 160.0f;
        float turn = wrapDegrees(wantYaw - yaw);
        if (std::fabs(turn) < 0.4f) turn = 0.0f;
        const float yawStep = std::clamp(turn * ease, -most, most);
        const float pitchStep = std::clamp((wantPitch - pitch) * ease, -most * 0.5f, most * 0.5f);
        camera->rotate(yawStep, pitchStep);
    }

    bool Application::autoRaidHold(Tomulo::Terrain::ItemKind kind, size_t slot) {
        if (kind == 0) return false;
        for (size_t i = 0; i < barCells.size(); i++) {
            if (barCells[i].count > 0 && barCells[i].type == 4 && barCells[i].material == kind) {
                if (hotbar.getSelectedIndex() != i && hotbar.select(i)) updateTitle();
                return true;
            }
        }
        if (slot >= barCells.size()) return false;
        for (BagCell& cell : bagCells) {
            if (cell.count > 0 && cell.type == 4 && cell.material == kind) {
                std::swap(cell, barCells[slot]);
                if (hotbar.select(slot)) updateTitle();
                return true;
            }
        }
        return false;
    }

    bool Application::autoRaidWalk(double frameSeconds, glm::dvec3& lookAt) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr || !autoRaid.hasPath || autoRaid.path.empty()) return false;
        const glm::dvec3 at = self->transform.position;
        const double now = glfwGetTime();
        auto flat = [](const glm::dvec3& a, const glm::dvec3& b) { return glm::distance(glm::dvec2(a.x, a.z), glm::dvec2(b.x, b.z)); };
        // Nodes passed (or closest) are done.
        size_t best = autoRaid.pathAt;
        for (size_t i = autoRaid.pathAt; i < autoRaid.path.size() && i < autoRaid.pathAt + 12; i++) {
            if (flat(at, autoRaid.path[i]) < flat(at, autoRaid.path[best]) && std::fabs(autoRaid.path[i].y - at.y) < 1.2) best = i;
        }
        autoRaid.pathAt = best;
        while (autoRaid.pathAt + 1 < autoRaid.path.size() && flat(at, autoRaid.path[autoRaid.pathAt]) < 0.6) autoRaid.pathAt++;
        const glm::dvec3 last = autoRaid.path.back();
        if (flat(at, autoRaid.goal) <= autoRaid.goalRadius + 0.2 && std::fabs(at.y - autoRaid.goal.y) < 2.0) {
            return true;
        }
        if (autoRaid.pathAt + 1 >= autoRaid.path.size() && flat(at, last) < 0.5) {
            return true;
        }
        // Aim a little ahead along the way (smoother than node to node).
        size_t ahead = autoRaid.pathAt;
        while (ahead + 1 < autoRaid.path.size() && ahead < autoRaid.pathAt + 5 && flat(at, autoRaid.path[ahead + 1]) < 2.5
               && std::fabs(autoRaid.path[ahead + 1].y - at.y) < 0.6) {
            ahead++;
        }
        lookAt = autoRaid.path[ahead] + glm::dvec3(0.0, 1.3, 0.0);
        autoRaidFace(lookAt, frameSeconds);
        const glm::vec3 front = camera->getFront();
        const float facing = glm::degrees(std::atan2(front.z, front.x));
        const float want = glm::degrees(static_cast<float>(std::atan2(lookAt.z - at.z, lookAt.x - at.x)));
        const bool aligned = std::fabs(wrapDegrees(want - facing)) < 70.0f;
        double left = 0.0;
        for (size_t i = autoRaid.pathAt; i + 1 < autoRaid.path.size(); i++) left += glm::distance(autoRaid.path[i], autoRaid.path[i + 1]);
        cameraController->setSyntheticKey(GLFW_KEY_W, aligned);
        cameraController->setSyntheticKey(GLFW_KEY_LEFT_SHIFT, aligned && left > 10.0);
        // Up a step, or caught on something: jump.
        if (glm::distance(at, autoRaid.lastSpot) > 0.35) {
            autoRaid.lastSpot = at;
            autoRaid.lastMoved = now;
        }
        const bool stepUp = autoRaid.path[std::min(autoRaid.pathAt + 1, autoRaid.path.size() - 1)].y > at.y + 0.45;
        cameraController->setSyntheticKey(GLFW_KEY_SPACE, aligned && (stepUp || now - autoRaid.lastMoved > 0.8));
        if (now - autoRaid.lastMoved > 4.0) {
            autoRaid.failures++;
            std::cout << "[autoraid] stuck at (" << static_cast<int>(at.x) << ", " << static_cast<int>(at.y) << ", " << static_cast<int>(at.z) << "), try " << autoRaid.failures << std::endl;
            autoRaid.hasPath = false;
            autoRaid.lastMoved = now;
        }
        return false;
    }

    void Application::updateAutoRaid(double frameSeconds) {
        if (autoRaid.stage == AutoRaid::Stage::Off) {
            return;
        }
        const double now = glfwGetTime();
        if (chatOpen || menuOpen) {
            cameraController->clearSynthetic();
            return;
        }
        if (autoRaid.stage != AutoRaid::Stage::Asking && cameraController->realInputPressed()) {
            stopAutoRaid("a key was pressed");
            return;
        }
        if (now - autoRaid.runStart > RunLimit) {
            stopAutoRaid("took too long");
            return;
        }
        Tomulo::GameObject* self = ownPlayerObject();
        if (net == nullptr || self == nullptr) {
            stopAutoRaid("not in a world");
            return;
        }
        if (autoRaid.stage != AutoRaid::Stage::Asking && health <= 0.0f) {
            stopAutoRaid("died");
            return;
        }
        const glm::dvec3 at = self->transform.position;
        const double inStage = now - autoRaid.stageStart;
        auto releaseAll = [&]() {
            cameraController->setSyntheticKey(GLFW_KEY_W, false);
            cameraController->setSyntheticKey(GLFW_KEY_LEFT_SHIFT, false);
            cameraController->setSyntheticKey(GLFW_KEY_SPACE, false);
            cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, false);
        };
        if (now - autoRaid.lastLog > 10.0 && autoRaid.stage != AutoRaid::Stage::Asking) {
            autoRaid.lastLog = now;
            std::cout << "[autoraid] " << stageName(static_cast<int>(autoRaid.stage)) << " at (" << static_cast<int>(at.x) << ", " << static_cast<int>(at.y) << ", "
                      << static_cast<int>(at.z) << "), health " << static_cast<int>(health * 100.0f) << "%" << std::endl;
        }

        // The best weapon and food carried.
        Tomulo::Terrain::ItemKind weapon = 0, food = 0;
        float bestDamage = -1.0f, bestHeal = 0.0f;
        auto consider = [&](const BagCell& cell) {
            if (cell.count == 0 || cell.type != 4) return;
            int type = 0, material = 0;
            if (Tomulo::Combat::weaponOf(cell.material, type, material) && skills.level(Tomulo::Skills::Attack) >= Tomulo::Combat::weaponLevel(material)) {
                const float damage = Tomulo::Combat::weaponDamage(type, material);
                if (damage > bestDamage) {
                    bestDamage = damage;
                    weapon = cell.material;
                }
            }
            if (Tomulo::Cooking::edible(cell.material)) {
                const float heal = Tomulo::Cooking::healthOf(static_cast<int>(cell.material) - static_cast<int>(Tomulo::Terrain::lootItem(0)));
                if (heal > bestHeal) {
                    bestHeal = heal;
                    food = cell.material;
                }
            }
        };
        for (const BagCell& cell : barCells) consider(cell);
        for (const BagCell& cell : bagCells) consider(cell);

        switch (autoRaid.stage) {
            case AutoRaid::Stage::Asking: {
                if (inStage > StageAsking) {
                    stopAutoRaid("the server did not allow it (admins only)");
                }
                return;
            }
            case AutoRaid::Stage::Travel: {
                if (now >= autoRaid.waitUntil) {
                    autoRaidStage(AutoRaid::Stage::Settle, "in the first room");
                }
                return;
            }
            case AutoRaid::Stage::Settle: {
                releaseAll();
                autoRaidHold(weapon, 0);
                const Terrain::DungeonRoom& first = autoRaid.rooms[autoRaid.order.empty() ? 0 : autoRaid.order[0]];
                autoRaidFace(glm::dvec3(first.center.x, first.floor + 1.3, first.center.y) + glm::dvec3(first.half.x, 0.0, 0.0), frameSeconds);
                if (inStage > StageSettle) {
                    if (autoRaid.record && !videoRecorder.isRecording()) {
                        startRecording();
                        autoRaid.recordingOurs = videoRecorder.isRecording();
                        std::cout << "[autoraid] recording " << (autoRaid.recordingOurs ? "started" : "could not start") << std::endl;
                    }
                    autoRaid.roomAt = 0;
                    autoRaid.roomStart = now;
                    autoRaidStage(AutoRaid::Stage::Rooms, std::to_string(autoRaid.order.size()) + " rooms to clear");
                }
                return;
            }
            default: break;
        }
        if (autoRaid.stage == AutoRaid::Stage::Done) {
            releaseAll();
            if (now - autoRaid.chestOpened > 4.0) {
                stopAutoRaid("the raid chest is open", true);
            }
            return;
        }

        // Eating: below half health, the best food for a moment, then the weapon again.
        if (autoRaid.eatUntil > 0.0) {
            releaseAll();
            cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, true);
            if (now >= autoRaid.eatUntil) {
                autoRaid.eatUntil = 0.0;
                autoRaid.eatNext = now + 0.6;
                cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, false);
                autoRaidHold(weapon, 0);
            }
            return;
        }
        if (health < 0.5f && now >= autoRaid.eatNext && food != 0 && autoRaidHold(food, 1)) {
            std::cout << "[autoraid] eating at " << static_cast<int>(health * 100.0f) << "% health" << std::endl;
            autoRaid.eatUntil = now + Tomulo::Cooking::EatSeconds + 0.25;
            return;
        }
        autoRaidHold(weapon, 0);

        const Terrain::DungeonRoom& lairRoom = autoRaid.rooms[autoRaid.lair];
        auto inDungeon = [&](const glm::dvec3& p) {
            return p.x > autoRaid.boxLow.x - 3.0 && p.x < autoRaid.boxHigh.x + 3.0 && p.z > autoRaid.boxLow.y - 3.0 && p.z < autoRaid.boxHigh.y + 3.0 && p.y < autoRaid.top;
        };
        // Fights the target: up to it, faced, the button held while it is in reach. False when there is none any more.
        auto fight = [&](double limit) {
            if (autoRaid.target == 0 || chickenView == nullptr || !chickenView->alive(autoRaid.target)) {
                autoRaid.target = 0;
                return false;
            }
            if (now - autoRaid.targetStart > limit) {
                std::cout << "[autoraid] giving up on target " << autoRaid.target << std::endl;
                autoRaid.skipUntil[autoRaid.target] = now + 30.0;
                autoRaid.target = 0;
                return false;
            }
            glm::dvec3 aim, feet;
            if (!chickenView->aimPoint(autoRaid.target, aim)) return false;
            feet = aim;
            for (const auto& living : chickenView->living()) {
                if (living.id == autoRaid.target) feet = living.position;
            }
            const double distance = glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(feet.x, feet.z));
            const float reach = Net::weaponReach(heldWeapon());
            autoRaidFace(aim, frameSeconds);
            if (distance > reach * 0.75) {
                cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, false);
                const bool straight = distance < 9.0 && std::fabs(feet.y - at.y) < 1.2;
                if (straight) {
                    autoRaid.path = {feet};
                    autoRaid.pathAt = 0;
                    autoRaid.goal = feet;
                    autoRaid.goalRadius = reach * 0.6f;
                    if (!autoRaid.hasPath) {
                        autoRaid.lastMoved = now;
                        autoRaid.lastSpot = at;
                    }
                    autoRaid.hasPath = true;
                } else if (!autoRaid.hasPath || now - autoRaid.planAt > 2.5 || glm::distance(autoRaid.goal, feet) > 3.0) {
                    autoRaidPlan(feet, reach * 0.6f);
                }
                glm::dvec3 lookAt;
                autoRaidWalk(frameSeconds, lookAt);
                autoRaidFace(aim, frameSeconds);
            } else {
                releaseAll();
                const glm::vec3 front = camera->getFront();
                const float facing = glm::degrees(std::atan2(front.z, front.x));
                const float want = glm::degrees(static_cast<float>(std::atan2(aim.z - at.z, aim.x - at.x)));
                cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, std::fabs(wrapDegrees(want - facing)) < 20.0f);
            }
            return true;
        };
        // The nearest living beast (not the boss unless boss) that counts: in the room (when given), or close by in the dungeon.
        auto pickTarget = [&](const Terrain::DungeonRoom* room, bool boss, float near) {
            if (chickenView == nullptr) return;
            uint32_t best = 0;
            double bestDistance = 1.0e9;
            for (const auto& living : chickenView->living()) {
                auto skipped = autoRaid.skipUntil.find(living.id);
                if (skipped != autoRaid.skipUntil.end() && skipped->second > now) continue;
                const bool isBoss = living.species == Net::Species::Krikkenkakkelkookel;
                if (isBoss != boss && boss) continue;
                if (isBoss && !boss) continue;
                if (!inDungeon(living.position)) continue;
                const double distance = glm::distance(living.position, at);
                const bool counts = (room != nullptr && insideRoom(*room, living.position, 1.5f)) || (distance < near && std::fabs(living.position.y - at.y) < 3.0);
                if (counts && distance < bestDistance) {
                    bestDistance = distance;
                    best = living.id;
                }
            }
            if (best != 0 && best != autoRaid.target) {
                autoRaid.target = best;
                autoRaid.targetStart = now;
                autoRaid.hasPath = false;
                std::cout << "[autoraid] target " << best << " (" << static_cast<int>(bestDistance) << " m)" << std::endl;
            }
        };
        auto walkTo = [&](const glm::dvec3& goal, float radius) {
            if (!autoRaid.hasPath || glm::distance(autoRaid.goal, goal) > 0.5) {
                cameraController->setSyntheticButton(GLFW_MOUSE_BUTTON_LEFT, false);
                if (!autoRaidPlan(goal, radius)) {
                    autoRaid.failures++;
                }
            }
            if (autoRaid.failures >= 4) {
                // No way there on foot (dug, or a placed box in the way): straight there, as an admin.
                std::ostringstream tp;
                tp << "/tp " << goal.x << " " << goal.y + 0.3 << " " << goal.z;
                std::cout << "[autoraid] no way on foot: " << tp.str() << std::endl;
                net->sendChat(tp.str());
                autoRaid.failures = 0;
                autoRaid.hasPath = false;
                releaseAll();
                return false;
            }
            glm::dvec3 lookAt;
            return autoRaidWalk(frameSeconds, lookAt);
        };

        if (autoRaid.stage == AutoRaid::Stage::Rooms) {
            if (autoRaid.roomAt >= autoRaid.order.size()) {
                autoRaidStage(AutoRaid::Stage::Lair, "every room visited, to the lair");
                return;
            }
            const Terrain::DungeonRoom& room = autoRaid.rooms[autoRaid.order[autoRaid.roomAt]];
            if (now - autoRaid.roomStart > StageRoom) {
                std::cout << "[autoraid] room " << autoRaid.roomAt << " took too long, on to the next" << std::endl;
                autoRaid.roomAt++;
                autoRaid.roomStart = now;
                autoRaid.hasPath = false;
                autoRaid.failures = 0;
                return;
            }
            if (autoRaid.target == 0) pickTarget(&room, false, 7.0f);
            if (fight(60.0)) return;
            const glm::dvec3 middle(room.center.x, room.floor, room.center.y);
            if (walkTo(middle, 2.0f)) {
                pickTarget(&room, false, 9.0f);
                if (autoRaid.target == 0) {
                    std::cout << "[autoraid] room " << autoRaid.roomAt + 1 << "/" << autoRaid.order.size() << " clear" << std::endl;
                    autoRaid.roomAt++;
                    autoRaid.roomStart = now;
                    autoRaid.hasPath = false;
                    autoRaid.failures = 0;
                }
            }
            return;
        }
        if (autoRaid.stage == AutoRaid::Stage::Lair) {
            if (inStage > StageLair) {
                stopAutoRaid("the lair did not open in time");
                return;
            }
            if (insideRoom(lairRoom, at, -0.5f)) {
                autoRaidStage(AutoRaid::Stage::Boss, "in the lair");
                return;
            }
            if (autoRaid.target == 0) pickTarget(nullptr, false, 8.0f);
            if (fight(60.0)) return;
            const glm::dvec3 middle(lairRoom.center.x, lairRoom.floor, lairRoom.center.y);
            if (!autoRaid.hasPath && now - autoRaid.planAt > 3.0) {
                if (!autoRaidPlan(middle, 3.0f)) {
                    // The gate is shut: a gatekeeper (or a pack) still lives somewhere; go and find it.
                    pickTarget(nullptr, false, 1.0e6f);
                    return;
                }
            }
            if (autoRaid.hasPath) {
                glm::dvec3 lookAt;
                autoRaidWalk(frameSeconds, lookAt);
            } else {
                releaseAll();
            }
            return;
        }
        if (autoRaid.stage == AutoRaid::Stage::Boss) {
            if (inStage > StageBoss) {
                stopAutoRaid("the boss fight took too long");
                return;
            }
            if (autoRaid.target == 0) pickTarget(&lairRoom, true, 30.0f);
            if (autoRaid.target == 0) pickTarget(&lairRoom, false, 12.0f);
            if (fight(StageBoss)) return;
            bool bossLeft = false;
            if (chickenView != nullptr) {
                for (const auto& living : chickenView->living()) {
                    if (living.species == Net::Species::Krikkenkakkelkookel && insideRoom(lairRoom, living.position, 2.0f)) bossLeft = true;
                }
            }
            if (!bossLeft && inStage > 3.0) {
                autoRaidStage(AutoRaid::Stage::Chest, "Krikkenkakkelkookel is down, to the raid chest");
            } else {
                releaseAll();
                autoRaidFace(glm::dvec3(lairRoom.center.x, lairRoom.floor + 2.0, lairRoom.center.y), frameSeconds);
            }
            return;
        }
        if (autoRaid.stage == AutoRaid::Stage::Chest) {
            if (inStage > StageChest) {
                stopAutoRaid("could not reach the raid chest (the reward is in the bag if there is none)");
                return;
            }
            if (autoRaid.chest == 0) {
                double nearest = 1.0e9;
                for (const auto& entry : placed.getObjects()) {
                    if (entry.second.asset != Tomulo::Building::RaidChestAsset) continue;
                    const double distance = glm::distance(entry.second.position, glm::dvec3(lairRoom.center.x, lairRoom.floor, lairRoom.center.y));
                    if (distance < nearest && distance < 40.0) {
                        nearest = distance;
                        autoRaid.chest = entry.first;
                    }
                }
                if (autoRaid.chest == 0) {
                    stopAutoRaid("no raid chest here: the reward went into the bag", true);
                    return;
                }
            }
            const Tomulo::Building::PlacedObject* chest = placed.find(autoRaid.chest);
            if (chest == nullptr) {
                stopAutoRaid("the raid chest is gone");
                return;
            }
            const glm::dvec3 spot(chest->position.x, chest->position.y - 0.55, chest->position.z);
            if (walkTo(spot, 1.9f) || glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(spot.x, spot.z)) < 2.0) {
                releaseAll();
                autoRaidFace(chest->position, frameSeconds);
                if (inStage > 1.0 && !storageOpen) {
                    openChest(autoRaid.chest);
                    autoRaid.chestOpened = now;
                    autoRaidStage(AutoRaid::Stage::Done, "the raid chest is open");
                }
            }
            return;
        }
    }
}

#include "application.hpp"

#include <chrono>
#include <cmath>
#include <iostream>
#include <sstream>

#include "Audio/audio.hpp"
#include "Game/chickens.hpp"
#include "Game/combat.hpp"
#include "Game/cooking.hpp"

// The raid autopilot (/autoraid): an admin's showcase run through the nearest dungeon raid. It holds the keys a player would
// (CameraController::setSyntheticKey), turns the camera smoothly and strikes with the same attack request a click sends, so
// the server decides everything as it does for anyone. The server must first answer that the player is an admin. It ends
// only when the player dies, when the raid chest has been opened, on /autoraid stop, or when the game is closed; the stage
// timeouts only log and move on (or, as an admin, go straight there).
namespace Tomulo {
    namespace {
        constexpr double StageAsking = 6.0;
        constexpr double StageSettle = 3.0;
        constexpr double StageRoom = 150.0;
        constexpr double StageLair = 300.0;
        constexpr double StageBoss = 600.0;
        constexpr double StageChest = 60.0;
        constexpr double RunLimit = 45.0 * 60.0;
        // No headway for this long while walking: stuck.
        constexpr double StuckSeconds = 1.0;
        constexpr int StuckTries = 5;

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
        double flat(const glm::dvec3& a, const glm::dvec3& b) {
            return glm::distance(glm::dvec2(a.x, a.z), glm::dvec2(b.x, b.z));
        }
        std::string where(const glm::dvec3& at) {
            std::ostringstream text;
            text << "(" << static_cast<int>(std::lround(at.x)) << ", " << static_cast<int>(std::lround(at.y)) << ", " << static_cast<int>(std::lround(at.z)) << ")";
            return text.str();
        }
    }

    void Application::autoRaidStage(AutoRaid::Stage stage, const std::string& log) {
        autoRaid.stage = stage;
        autoRaid.stageStart = glfwGetTime();
        autoRaid.hasPath = false;
        autoRaid.failures = 0;
        autoRaid.avoid.clear();
        autoRaid.target = 0;
        autoRaid.timeoutLogged = false;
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
        // Which rooms join which on foot (the ground as generated; the gate walls count only when walking).
        const auto started = std::chrono::steady_clock::now();
        RaidPath::roomGraph(terrain, autoRaid.rooms, entry, autoRaid.graph);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        int reachable = 0;
        for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
            if (autoRaid.graph.reachable[i]) {
                reachable++;
            } else {
                std::cout << "[autoraid] room " << i << " " << where(glm::dvec3(autoRaid.rooms[i].center.x, autoRaid.rooms[i].floor, autoRaid.rooms[i].center.y))
                          << " has no way in on foot: left out" << std::endl;
            }
        }
        if (!autoRaid.graph.hasSpot[entry]) {
            stopAutoRaid("the first room has no floor to stand on");
            return;
        }
        // The order: from the first room, always the nearest one along the ways not yet visited; the lair last.
        std::vector<bool> done(autoRaid.rooms.size(), false);
        done[autoRaid.lair] = true;
        int current = static_cast<int>(entry);
        done[entry] = true;
        autoRaid.order.push_back(entry);
        std::vector<int> hops;
        for (;;) {
            int next = -1;
            float best = 1.0e30f;
            for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
                float length = 0.0f;
                if (!done[i] && autoRaid.graph.reachable[i] && RaidPath::roomRoute(autoRaid.graph, current, static_cast<int>(i), hops, &length) && length < best) {
                    best = length;
                    next = static_cast<int>(i);
                }
            }
            if (next < 0) break;
            done[static_cast<size_t>(next)] = true;
            autoRaid.order.push_back(static_cast<size_t>(next));
            current = next;
        }
        cameraMode = CameraMode::ThirdPerson;
        autoRaid.savedFollow = followDistance;
        followDistance = 4.5f;
        const glm::dvec3 spot = autoRaid.graph.spots[entry];
        std::ostringstream tp;
        tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
        net->sendChat(tp.str());
        autoRaid.room = static_cast<int>(entry);
        autoRaid.waitUntil = glfwGetTime() + 3.5;
        std::cout << "[autoraid] dungeon with " << autoRaid.rooms.size() << " rooms (" << reachable << " on foot from the first, ways found in " << static_cast<int>(took * 1000.0)
                  << " ms), lair " << where(glm::dvec3(lair.center.x, lair.floor, lair.center.y)) << (autoRaid.graph.reachable[autoRaid.lair] ? "" : " (no way found into it)")
                  << "; " << tp.str() << std::endl;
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
        const double took = glfwGetTime() - autoRaid.runStart;
        std::cout << "[autoraid] " << (finished ? "finished" : "stopped") << " after " << static_cast<int>(took) << " s: " << why << std::endl;
        if (autoRaid.recordingOurs && videoRecorder.isRecording()) {
            std::cout << "[autoraid] stopping the recording: " << why << std::endl;
            stopRecording(finished ? std::string() : "autoraid stopped: " + why);
        }
        showMessage(std::string(finished ? "Autoraid finished: " : "Autoraid stopped: ") + why, 4.0);
        autoRaid.stage = AutoRaid::Stage::Off;
    }

    bool Application::autoRaidBlocked(double x, float y, double z) const {
        for (const auto& box : autoRaid.obstacles) {
            const glm::dvec3& c = box.first;
            const glm::vec4& h = box.second;
            if (y + Tomulo::World::PlayerHeight < c.y - h.y || y + 0.2f > c.y + h.y) continue;
            const double r = glm::radians(static_cast<double>(h.w));
            const double dx = x - c.x, dz = z - c.z;
            const double lx = std::cos(r) * dx - std::sin(r) * dz;
            const double lz = std::sin(r) * dx + std::cos(r) * dz;
            const double pad = Tomulo::World::PlayerRadius + RaidPath::Margin;
            if (std::fabs(lx) < h.x + pad && std::fabs(lz) < h.z + pad) return true;
        }
        return false;
    }

    void Application::autoRaidObstacles(const glm::dvec3& around, double reach) {
        // The placed boxes in the way: the walls on the lair's doorways, crates, chests and cages (what hangs overhead is
        // left out by its height, in autoRaidBlocked).
        autoRaid.obstacles.clear();
        for (const auto& entry : placed.getObjects()) {
            const Tomulo::Building::PlacedObject& object = entry.second;
            if (flat(object.position, around) > reach) continue;
            const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(object.asset);
            if (asset == nullptr || asset->size.y < 0.3f || std::max(asset->size.x, asset->size.z) < 0.35f) continue;
            autoRaid.obstacles.push_back({object.position, glm::vec4(asset->size * 0.5f, object.rotation.y)});
        }
    }

    bool Application::autoRaidPlan(const glm::dvec3& goal, float radius) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) return false;
        const glm::dvec3 from = self->transform.position;
        if (glm::distance(goal, autoRaid.goal) > 1.0) {
            // A new goal: the squares found stuck on the way to the last one may be fine on this way.
            autoRaid.avoid.clear();
            autoRaid.failures = 0;
        }
        autoRaid.goal = goal;
        autoRaid.goalRadius = radius;
        autoRaid.planAt = glfwGetTime();
        autoRaidObstacles(from, flat(from, goal) + 30.0);
        const RaidPath::Blocked blocked = [this](double x, float y, double z) { return autoRaidBlocked(x, y, z); };
        int expanded = 0;
        const bool ok = RaidPath::find(terrain, blocked, from, goal, radius, &autoRaid.avoid, autoRaid.path, &expanded);
        autoRaid.pathAt = 0;
        autoRaid.hasPath = ok;
        autoRaid.lastMoved = glfwGetTime();
        autoRaid.lastSpot = from;
        if (!ok) {
            std::cout << "[autoraid] no way from " << where(from) << " to " << where(goal) << " (" << expanded << " squares tried)" << std::endl;
        }
        return ok;
    }

    void Application::autoRaidFace(const glm::dvec3& point, double frameSeconds, bool fromBody) {
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) return;
        // The way to turn: from the body (where the player walks and strikes from), not from the camera behind it. The tilt:
        // from the eyes, gently down when the camera is behind.
        const glm::dvec3 feet = self->transform.position;
        const glm::dvec3 eye = fromBody ? feet + glm::dvec3(0.0, Tomulo::World::PlayerEyeHeight, 0.0) : camera->getPosition();
        const float wantYaw = glm::degrees(static_cast<float>(std::atan2(point.z - feet.z, point.x - feet.x)));
        const double across = flat(eye, point);
        const float wantPitch = std::clamp(glm::degrees(static_cast<float>(std::atan2(point.y - eye.y, std::max(across, 1.0)))) - (fromBody ? 8.0f : 0.0f), -35.0f, 15.0f);
        const glm::vec3 front = camera->getFront();
        const float yaw = glm::degrees(std::atan2(front.z, front.x));
        const float pitch = glm::degrees(std::asin(std::clamp(front.y, -1.0f, 1.0f)));
        // Eased, and no faster than a steady hand: no jumps, no jitter close to the aim.
        const float ease = 1.0f - static_cast<float>(std::exp(-frameSeconds * 5.0));
        const float most = static_cast<float>(frameSeconds) * 200.0f;
        float turn = wrapDegrees(wantYaw - yaw);
        if (std::fabs(turn) < 0.3f) turn = 0.0f;
        camera->rotate(std::clamp(turn * ease, -most, most), std::clamp((wantPitch - pitch) * ease, -most * 0.5f, most * 0.5f));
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

    bool Application::autoRaidWalk(double frameSeconds) {
        const Tomulo::GameObject* self = ownPlayerObject();
        auto release = [&]() {
            cameraController->setSyntheticKey(GLFW_KEY_W, false);
            cameraController->setSyntheticKey(GLFW_KEY_S, false);
            cameraController->setSyntheticKey(GLFW_KEY_A, false);
            cameraController->setSyntheticKey(GLFW_KEY_D, false);
            cameraController->setSyntheticKey(GLFW_KEY_LEFT_SHIFT, false);
            cameraController->setSyntheticKey(GLFW_KEY_SPACE, false);
        };
        if (self == nullptr || !autoRaid.hasPath || autoRaid.path.empty()) {
            release();
            return false;
        }
        const glm::dvec3 at = self->transform.position;
        const double now = glfwGetTime();
        const RaidPath::Blocked blocked = [this](double x, float y, double z) { return autoRaidBlocked(x, y, z); };
        if (flat(at, autoRaid.goal) <= autoRaid.goalRadius && std::fabs(at.y - autoRaid.goal.y) < 1.6) {
            release();
            return true;
        }
        // Getting loose after being stuck: back off and to a side, jumping, then a new way.
        if (now < autoRaid.unstickUntil) {
            release();
            const bool backing = autoRaid.unstickUntil - now > 0.35;
            cameraController->setSyntheticKey(GLFW_KEY_S, backing);
            cameraController->setSyntheticKey(autoRaid.unstickSide > 0 ? GLFW_KEY_D : GLFW_KEY_A, true);
            cameraController->setSyntheticKey(GLFW_KEY_SPACE, !backing);
            if (autoRaid.unstickUntil - now < frameSeconds * 1.5) {
                autoRaidPlan(autoRaid.goal, autoRaid.goalRadius);
            }
            return false;
        }
        // The nearest node on (the body may have been pushed off the way), then past those it stands on.
        size_t best = autoRaid.pathAt;
        for (size_t i = autoRaid.pathAt; i < autoRaid.path.size() && i < autoRaid.pathAt + 16; i++) {
            if (flat(at, autoRaid.path[i]) < flat(at, autoRaid.path[best]) && std::fabs(autoRaid.path[i].y - at.y) < 1.2) best = i;
        }
        autoRaid.pathAt = best;
        while (autoRaid.pathAt + 1 < autoRaid.path.size() && flat(at, autoRaid.path[autoRaid.pathAt]) < 0.35) autoRaid.pathAt++;
        if (autoRaid.pathAt + 1 >= autoRaid.path.size() && flat(at, autoRaid.path.back()) < 0.35) {
            release();
            return true;
        }
        // Steer for the farthest node (up to 4 m on) the box reaches in a straight line: smooth, and never cutting a corner
        // into a wall (RaidPath::clearLine checks the whole box along the line).
        size_t ahead = std::min(autoRaid.pathAt + 1, autoRaid.path.size() - 1);
        for (size_t i = ahead + 1; i < autoRaid.path.size() && i <= autoRaid.pathAt + 8; i++) {
            if (flat(at, autoRaid.path[i]) > 4.0 || std::fabs(autoRaid.path[i].y - at.y) > 0.45) break;
            if (!RaidPath::clearLine(terrain, blocked, at, autoRaid.path[i])) break;
            ahead = i;
        }
        const glm::dvec3 steer = autoRaid.path[ahead];
        autoRaidFace(steer + glm::dvec3(0.0, 1.2, 0.0), frameSeconds);
        const glm::vec3 front = camera->getFront();
        const float facing = glm::degrees(std::atan2(front.z, front.x));
        const float want = glm::degrees(static_cast<float>(std::atan2(steer.z - at.z, steer.x - at.x)));
        const float off = std::fabs(wrapDegrees(want - facing));
        double left = flat(at, steer);
        for (size_t i = ahead; i + 1 < autoRaid.path.size(); i++) left += glm::distance(autoRaid.path[i], autoRaid.path[i + 1]);
        release();
        // Walk only roughly facing the way (turning on the spot first in tight places), sprint on long straight runs.
        cameraController->setSyntheticKey(GLFW_KEY_W, off < 45.0f);
        cameraController->setSyntheticKey(GLFW_KEY_LEFT_SHIFT, off < 15.0f && left > 10.0);
        const glm::dvec3 next = autoRaid.path[std::min(autoRaid.pathAt + 1, autoRaid.path.size() - 1)];
        const bool stepUp = next.y > at.y + Tomulo::World::MaxStepUp - 0.05 && flat(at, next) < 1.3;
        cameraController->setSyntheticKey(GLFW_KEY_SPACE, off < 45.0f && stepUp);
        // Stuck: no headway for StuckSeconds while walking.
        if (glm::distance(at, autoRaid.lastSpot) > 0.25) {
            autoRaid.lastSpot = at;
            autoRaid.lastMoved = now;
        } else if (off >= 45.0f) {
            autoRaid.lastMoved = now;
        }
        if (now - autoRaid.lastMoved > StuckSeconds) {
            autoRaid.failures++;
            // The squares just ahead are kept off by the next way.
            const glm::dvec3 heading = glm::normalize(glm::dvec3(steer.x - at.x, 0.0, steer.z - at.z) + glm::dvec3(1.0e-6, 0.0, 0.0));
            for (double d : {0.5, 0.9}) {
                const glm::dvec3 p = at + heading * d;
                autoRaid.avoid.insert(RaidPath::cellKey(RaidPath::cellOf(p.x), RaidPath::cellOf(p.z)));
            }
            autoRaid.unstickSide = -autoRaid.unstickSide;
            autoRaid.unstickUntil = now + 0.7;
            autoRaid.lastMoved = now;
            std::cout << "[autoraid] stuck at " << where(at) << " heading for " << where(steer) << ", try " << autoRaid.failures << " of " << StuckTries << std::endl;
            if (autoRaid.failures >= StuckTries) {
                // Nothing helps: as an admin, straight to where the way was going.
                std::ostringstream tp;
                tp << "/tp " << autoRaid.goal.x << " " << autoRaid.goal.y + 0.2 << " " << autoRaid.goal.z;
                std::cout << "[autoraid] still stuck, repositioning: " << tp.str() << std::endl;
                net->sendChat(tp.str());
                autoRaid.failures = 0;
                autoRaid.avoid.clear();
                autoRaid.unstickUntil = 0.0;
                autoRaid.hasPath = false;
                release();
            }
        }
        return false;
    }

    void Application::updateAutoRaid(double frameSeconds) {
        if (autoRaid.stage == AutoRaid::Stage::Off) {
            return;
        }
        const double now = glfwGetTime();
        Tomulo::GameObject* self = ownPlayerObject();
        if (net == nullptr || self == nullptr) {
            stopAutoRaid("not in a world");
            return;
        }
        if (autoRaid.stage != AutoRaid::Stage::Asking && health <= 0.0f) {
            stopAutoRaid("the player died");
            return;
        }
        if (chatOpen || menuOpen) {
            // (Keys held for us would type into the chat.) The run goes on when it is closed.
            cameraController->clearSynthetic();
            return;
        }
        const glm::dvec3 at = self->transform.position;
        const double inStage = now - autoRaid.stageStart;
        auto releaseAll = [&]() {
            cameraController->clearSynthetic();
        };
        auto timedOut = [&](double limit, const char* what) {
            if (inStage <= limit || autoRaid.timeoutLogged) return inStage > limit;
            autoRaid.timeoutLogged = true;
            std::cout << "[autoraid] timeout: " << what << " (" << static_cast<int>(limit) << " s)" << std::endl;
            return true;
        };
        if (now - autoRaid.runStart > RunLimit && now - autoRaid.lastLog > 60.0) {
            std::cout << "[autoraid] the run has taken over " << static_cast<int>(RunLimit / 60.0) << " min" << std::endl;
        }
        if (now - autoRaid.lastLog > 10.0 && autoRaid.stage != AutoRaid::Stage::Asking) {
            autoRaid.lastLog = now;
            std::cout << "[autoraid] " << stageName(static_cast<int>(autoRaid.stage)) << " at " << where(at) << ", health " << static_cast<int>(health * 100.0f) << "%"
                      << (autoRaid.target != 0 ? ", fighting " + std::to_string(autoRaid.target) : std::string()) << std::endl;
        }
        // Which room we are in (the route goes on from there).
        for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
            if (autoRaid.graph.reachable.size() > i && autoRaid.graph.reachable[i] && insideRoom(autoRaid.rooms[i], at, -0.5f)) autoRaid.room = static_cast<int>(i);
        }

        // The best weapon (one the Attack level wields) and food carried.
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
            case AutoRaid::Stage::Asking:
                if (inStage > StageAsking) {
                    stopAutoRaid("the server did not allow it (admins only)");
                }
                return;
            case AutoRaid::Stage::Travel:
                if (now >= autoRaid.waitUntil) {
                    autoRaidStage(AutoRaid::Stage::Settle, "in the first room");
                }
                return;
            case AutoRaid::Stage::Settle: {
                releaseAll();
                autoRaidHold(weapon, 0);
                if (autoRaid.order.size() > 1) {
                    const glm::dvec3 next = autoRaid.graph.spots[autoRaid.order[1]];
                    autoRaidFace(next + glm::dvec3(0.0, 1.3, 0.0), frameSeconds);
                }
                if (inStage > StageSettle) {
                    if (autoRaid.record && !videoRecorder.isRecording()) {
                        startRecording();
                        autoRaid.recordingOurs = videoRecorder.isRecording();
                        std::cout << "[autoraid] recording " << (autoRaid.recordingOurs ? "started" : "could not start") << std::endl;
                    }
                    autoRaid.roomAt = 1;
                    autoRaid.roomStart = now;
                    autoRaidStage(AutoRaid::Stage::Rooms, std::to_string(autoRaid.order.size()) + " rooms to clear");
                }
                return;
            }
            case AutoRaid::Stage::Done:
                releaseAll();
                if (now - autoRaid.chestOpened > 4.0) {
                    stopAutoRaid("the raid chest is open", true);
                }
                return;
            default:
                break;
        }

        // Eating: below half health, the best food (held down as a player does), then the weapon again.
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
        // Fights the target: closes in until it is well inside the server's reach (the distance between the feet, at most
        // the weapon's reach + 1 m + the beast's body + Net::MeleeSlack: Server::handleChickenAttack), faces it from the
        // body, and strikes with the attack a click sends, as often as the weapon allows. False when there is none any more.
        auto fight = [&](double limit) {
            if (autoRaid.target == 0 || chickenView == nullptr || !chickenView->alive(autoRaid.target)) {
                autoRaid.target = 0;
                return false;
            }
            if (now - autoRaid.targetStart > limit) {
                std::cout << "[autoraid] timeout: target " << autoRaid.target << " (" << static_cast<int>(limit) << " s), on to another" << std::endl;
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
            const uint8_t held = heldWeapon();
            const uint8_t species = chickenView->speciesOf(autoRaid.target);
            const float serverReach = Net::weaponReach(held) + 1.0f + Tomulo::Chickens::bodyRadius(species) + Net::MeleeSlack;
            const double distance = glm::distance(at, feet);
            autoRaidFace(aim, frameSeconds, true);
            const glm::vec3 front = camera->getFront();
            const float off = std::fabs(wrapDegrees(glm::degrees(static_cast<float>(std::atan2(aim.z - at.z, aim.x - at.x))) - glm::degrees(std::atan2(front.z, front.x))));
            if (distance > serverReach * 0.7) {
                // Closer: straight at it when the box can go straight there, else along a way (again as it moves).
                const float stop = static_cast<float>(std::max(0.8, serverReach * 0.6 - std::fabs(feet.y - at.y)));
                const RaidPath::Blocked blocked = [this](double x, float y, double z) { return autoRaidBlocked(x, y, z); };
                if (distance < 10.0 && std::fabs(feet.y - at.y) < 0.5 && RaidPath::clearLine(terrain, blocked, at, feet)) {
                    if (!autoRaid.hasPath || autoRaid.path.size() != 2 || glm::distance(autoRaid.path.back(), feet) > 0.5) {
                        autoRaid.path = {at, feet};
                        autoRaid.pathAt = 0;
                        autoRaid.goal = feet;
                        autoRaid.goalRadius = stop;
                        autoRaid.hasPath = true;
                        autoRaid.lastMoved = now;
                        autoRaid.lastSpot = at;
                    }
                } else if (!autoRaid.hasPath || now - autoRaid.planAt > 2.0 || glm::distance(autoRaid.goal, feet) > 2.0) {
                    autoRaidPlan(feet, stop);
                }
                autoRaidWalk(frameSeconds);
                autoRaidFace(aim, frameSeconds, true);
            } else {
                // In reach: stand (no walking into it) and keep facing it.
                cameraController->clearSynthetic();
                autoRaid.hasPath = false;
            }
            // Strike only in reach and facing it, at the weapon's pace (the server takes no more).
            if (distance <= serverReach * 0.85 && off < 25.0f && now >= attackReadyTime) {
                net->sendAttack(autoRaid.target, held, combatStyle);
                attackReadyTime = now + Net::weaponSeconds(held);
                swingAge = 0.0;
                Tomulo::Audio::playUi(Tomulo::Sfx::Dull, 0.6f);
            }
            return true;
        };
        // The nearest living beast that counts (the boss only when boss): in the room (when given), or close by.
        auto pickTarget = [&](const Terrain::DungeonRoom* room, bool boss, float near) {
            if (chickenView == nullptr) return;
            uint32_t best = 0;
            double bestDistance = 1.0e9;
            for (const auto& living : chickenView->living()) {
                auto skipped = autoRaid.skipUntil.find(living.id);
                if (skipped != autoRaid.skipUntil.end() && skipped->second > now) continue;
                const bool isBoss = living.species == Net::Species::Krikkenkakkelkookel;
                if (isBoss != boss || !inDungeon(living.position)) continue;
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
        // Towards a room, room by room along the graph (each leg a short way). True once in it, near its middle.
        auto goToRoom = [&](size_t index) {
            const glm::dvec3 spot = autoRaid.graph.spots[index];
            const float radius = RaidPath::roomRadius(autoRaid.rooms[index]);
            if (flat(at, spot) <= radius && std::fabs(at.y - spot.y) < 1.6) {
                releaseAll();
                return true;
            }
            int hop = static_cast<int>(index);
            std::vector<int> hops;
            if (autoRaid.room >= 0 && RaidPath::roomRoute(autoRaid.graph, autoRaid.room, static_cast<int>(index), hops) && hops.size() > 1) {
                hop = hops[1];
            }
            const glm::dvec3 legGoal = autoRaid.graph.spots[static_cast<size_t>(hop)];
            const float legRadius = static_cast<size_t>(hop) == index ? radius : std::min(2.5f, RaidPath::roomRadius(autoRaid.rooms[static_cast<size_t>(hop)]));
            if (!autoRaid.hasPath || glm::distance(autoRaid.goal, legGoal) > 0.5) {
                if (!autoRaidPlan(legGoal, legRadius)) {
                    // Straight there over the whole dungeon then (slower to find).
                    if (!autoRaidPlan(spot, radius)) {
                        releaseAll();
                        return false;
                    }
                }
            }
            if (autoRaidWalk(frameSeconds)) {
                autoRaid.room = hop;
                autoRaid.hasPath = false;
            }
            return false;
        };

        if (autoRaid.stage == AutoRaid::Stage::Rooms) {
            if (autoRaid.roomAt >= autoRaid.order.size()) {
                autoRaidStage(AutoRaid::Stage::Lair, "every room visited, to the lair");
                return;
            }
            const size_t index = autoRaid.order[autoRaid.roomAt];
            const Terrain::DungeonRoom& room = autoRaid.rooms[index];
            if (now - autoRaid.roomStart > StageRoom) {
                std::cout << "[autoraid] timeout: room " << index << " (" << static_cast<int>(StageRoom) << " s), on to the next" << std::endl;
                autoRaid.roomAt++;
                autoRaid.roomStart = now;
                autoRaid.hasPath = false;
                return;
            }
            if (autoRaid.target == 0) pickTarget(&room, false, 7.0f);
            if (fight(60.0)) return;
            if (goToRoom(index)) {
                pickTarget(&room, false, 9.0f);
                if (autoRaid.target == 0) {
                    std::cout << "[autoraid] room " << autoRaid.roomAt + 1 << "/" << autoRaid.order.size() << " (" << index << ") clear" << std::endl;
                    autoRaid.roomAt++;
                    autoRaid.roomStart = now;
                    autoRaid.hasPath = false;
                }
            }
            return;
        }
        if (autoRaid.stage == AutoRaid::Stage::Lair) {
            if (insideRoom(lairRoom, at, -0.5f)) {
                autoRaidStage(AutoRaid::Stage::Boss, "in the lair");
                return;
            }
            if (timedOut(StageLair, "the lair did not open")) {
                // The safety net: as an admin, into the lair.
                const glm::dvec3 spot = autoRaid.graph.spots[autoRaid.lair];
                std::ostringstream tp;
                tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
                std::cout << "[autoraid] " << tp.str() << std::endl;
                net->sendChat(tp.str());
                autoRaid.stageStart = now;
                autoRaid.timeoutLogged = false;
                return;
            }
            if (autoRaid.target == 0) pickTarget(nullptr, false, 8.0f);
            if (fight(60.0)) return;
            if (!goToRoom(autoRaid.lair) && !autoRaid.hasPath) {
                // The gate is shut: a gatekeeper (or a pack) still lives somewhere; go and find it.
                pickTarget(nullptr, false, 1.0e6f);
            }
            return;
        }
        if (autoRaid.stage == AutoRaid::Stage::Boss) {
            timedOut(StageBoss, "the boss fight goes on");
            if (autoRaid.target == 0) pickTarget(&lairRoom, true, 40.0f);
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
                stopAutoRaid("the raid chest is gone", true);
                return;
            }
            // In front of it (it faces into the room), its middle in reach.
            const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(chest->asset);
            const float depth = asset != nullptr ? asset->size.z * 0.5f : 0.5f;
            const double r = glm::radians(static_cast<double>(chest->rotation.y));
            glm::dvec3 front(std::sin(r), 0.0, std::cos(r));
            if (glm::dot(front, glm::dvec3(lairRoom.center.x - chest->position.x, 0.0, lairRoom.center.y - chest->position.z)) < 0.0) front = -front;
            const glm::dvec3 spot = glm::dvec3(chest->position.x, chest->position.y - (asset != nullptr ? asset->size.y * 0.5f : 0.5f), chest->position.z) + front * (depth + 1.0);
            if (timedOut(StageChest, "the raid chest is out of reach")) {
                std::ostringstream tp;
                tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
                std::cout << "[autoraid] " << tp.str() << std::endl;
                net->sendChat(tp.str());
                autoRaid.stageStart = now;
                autoRaid.timeoutLogged = false;
                return;
            }
            const bool there = flat(at, spot) < 0.8 || glm::distance(at, chest->position) < 2.2;
            if (!there) {
                if (!autoRaid.hasPath || glm::distance(autoRaid.goal, spot) > 0.5) autoRaidPlan(spot, 0.6f);
                autoRaidWalk(frameSeconds);
                return;
            }
            releaseAll();
            autoRaidFace(chest->position, frameSeconds, true);
            if (inStage > 1.0 && !storageOpen) {
                openChest(autoRaid.chest);
                autoRaid.chestOpened = now;
                autoRaidStage(AutoRaid::Stage::Done, "the raid chest is open");
            }
            return;
        }
    }
}

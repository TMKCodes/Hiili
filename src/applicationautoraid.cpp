#include "application.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <cmath>
#include <iostream>
#include <sstream>

#include "Audio/audio.hpp"
#include "Game/chickens.hpp"
#include "Game/combat.hpp"
#include "Game/cooking.hpp"
#include "Game/herblore.hpp"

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
        // A line of the log: the console and autoraid.log (next to the game, appended, with the time), so a run can be
        // looked into afterwards.
        void writeLog(const std::string& line) {
            std::cout << "[autoraid] " << line << std::endl;
            const std::time_t now = std::time(nullptr);
            char stamp[32] = {};
            std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
            if (std::FILE* file = std::fopen("autoraid.log", "a")) {
                std::fprintf(file, "%s %s\n", stamp, line.c_str());
                std::fclose(file);
            }
        }
        struct AutoLog {
            std::ostringstream text;
            template <typename T>
            AutoLog& operator<<(const T& value) {
                text << value;
                return *this;
            }
            ~AutoLog() {
                writeLog(text.str());
            }
        };
        std::string where(const glm::dvec3& at) {
            std::ostringstream text;
            text << "(" << static_cast<int>(std::lround(at.x)) << ", " << static_cast<int>(std::lround(at.y)) << ", " << static_cast<int>(std::lround(at.z)) << ")";
            return text.str();
        }
    }

    void Application::autoRaidLog(const std::string& line) {
        writeLog(line);
    }

    void Application::autoRaidStage(AutoRaid::Stage stage, const std::string& log) {
        autoRaid.stage = stage;
        autoRaid.stageStart = glfwGetTime();
        autoRaid.hasPath = false;
        autoRaid.failures = 0;
        autoRaid.avoid.clear();
        autoRaid.target = 0;
        autoRaid.timeoutLogged = false;
        AutoLog() << stageName(static_cast<int>(stage)) << (log.empty() ? "" : ": " + log);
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
                AutoLog() << "room " << i << " " << where(glm::dvec3(autoRaid.rooms[i].center.x, autoRaid.rooms[i].floor, autoRaid.rooms[i].center.y))
                          << " has no way in on foot: left out";
            }
        }
        // Start in the first room if corridors lead on from it, else in the room with the most ways on.
        if (!autoRaid.graph.hasSpot[entry] || autoRaid.graph.edges[entry].empty()) {
            size_t best = autoRaid.rooms.size();
            for (size_t i = 0; i < autoRaid.rooms.size(); i++) {
                if (i != autoRaid.lair && autoRaid.graph.hasSpot[i] && (best == autoRaid.rooms.size() || autoRaid.graph.edges[i].size() > autoRaid.graph.edges[best].size())) best = i;
            }
            if (best == autoRaid.rooms.size() || autoRaid.graph.edges[best].empty()) {
                stopAutoRaid("no room of this dungeon has a way on");
                return;
            }
            AutoLog() << "the first room " << entry << " has no way on: starting in room " << best;
            entry = best;
            RaidPath::roomGraph(terrain, autoRaid.rooms, entry, autoRaid.graph);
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
        // Filmed through the player's own eyes; the camera mode is put back when the run ends.
        autoRaid.savedCamera = cameraMode == CameraMode::FirstPerson ? 1 : 0;
        cameraMode = CameraMode::FirstPerson;
        const glm::dvec3 spot = autoRaid.graph.spots[entry];
        std::ostringstream tp;
        tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
        net->sendChat(tp.str());
        autoRaid.room = static_cast<int>(entry);
        autoRaid.waitUntil = glfwGetTime() + 3.5;
        AutoLog() << "dungeon with " << autoRaid.rooms.size() << " rooms (" << reachable << " on foot from the first, ways found in " << static_cast<int>(took * 1000.0)
                  << " ms), lair " << where(glm::dvec3(lair.center.x, lair.floor, lair.center.y)) << (autoRaid.graph.reachable[autoRaid.lair] ? "" : " (no way found into it)")
                  << "; " << tp.str();
        autoRaidStage(AutoRaid::Stage::Travel, "to the first room");
    }

    void Application::stopAutoRaid(const std::string& why, bool finished) {
        if (autoRaid.stage == AutoRaid::Stage::Off) {
            return;
        }
        cameraController->clearSynthetic();
        if (autoRaid.savedCamera >= 0) {
            cameraMode = autoRaid.savedCamera == 1 ? CameraMode::FirstPerson : CameraMode::ThirdPerson;
        }
        const double took = glfwGetTime() - autoRaid.runStart;
        AutoLog() << (finished ? "finished" : "stopped") << " after " << static_cast<int>(took) << " s: " << why;
        if (autoRaid.recordingOurs && videoRecorder.isRecording()) {
            AutoLog() << "stopping the recording: " << why;
            stopRecording(finished ? std::string() : "autoraid stopped: " + why);
        }
        showMessage(std::string(finished ? "Autoraid finished: " : "Autoraid stopped: ") + why, 4.0);
        autoRaid.stage = AutoRaid::Stage::Off;
    }

    namespace {
        // Whether the player's box at feet (x, y, z) is inside one of the placed boxes (all, or only the walls).
        bool blockedBy(const std::vector<std::pair<glm::dvec3, glm::vec4>>& obstacles, const std::vector<bool>& isWall, bool onlyWalls, double x, float y, double z) {
            for (size_t i = 0; i < obstacles.size(); i++) {
                if (onlyWalls && !isWall[i]) continue;
                const glm::dvec3& c = obstacles[i].first;
                const glm::vec4& h = obstacles[i].second;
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
    }

    bool Application::autoRaidBlocked(double x, float y, double z) const {
        return blockedBy(autoRaid.obstacles, autoRaid.obstacleIsWall, autoRaid.onlyWalls, x, y, z);
    }

    void Application::autoRaidObstacles(const glm::dvec3& around, double reach) {
        // The placed boxes in the way: the walls on the lair's doorways, crates, chests and cages (what hangs overhead is
        // left out by its height, in autoRaidBlocked).
        autoRaid.obstacles.clear();
        autoRaid.obstacleIsWall.clear();
        for (const auto& entry : placed.getObjects()) {
            const Tomulo::Building::PlacedObject& object = entry.second;
            if (flat(object.position, around) > reach) continue;
            const Tomulo::Building::Asset* asset = Tomulo::Building::findAsset(object.asset);
            if (asset == nullptr || asset->size.y < 0.3f || std::max(asset->size.x, asset->size.z) < 0.35f) continue;
            autoRaid.obstacles.push_back({object.position, glm::vec4(asset->size * 0.5f, object.rotation.y)});
            autoRaid.obstacleIsWall.push_back(object.asset.find("wall") != std::string::npos);
        }
    }

    bool Application::autoRaidPlan(const glm::dvec3& goal, float radius, int maxExpanded) {
        // The search runs on a worker thread, so the game (and its recording) never waits for it: false until it is done (the
        // caller goes on meanwhile; planBusy says one is under way).
        const Tomulo::GameObject* self = ownPlayerObject();
        if (self == nullptr) return false;
        const double now = glfwGetTime();
        if (autoRaid.planBusy) {
            if (autoRaid.planJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            AutoRaid::Plan plan = autoRaid.planJob.get();
            autoRaid.planBusy = false;
            // (One found for another goal is taken too, as long as it found a way: the caller sees where it leads.)
            if (glm::distance(plan.goal, goal) < 1.0 || plan.ok) {
                if (glm::distance(plan.goal, autoRaid.goal) > 1.0) {
                    // A new goal: the squares found stuck on the way to the last one may be fine on this way.
                    autoRaid.avoid.clear();
                    autoRaid.failures = 0;
                }
                autoRaid.goal = plan.goal;
                autoRaid.goalRadius = plan.radius;
                autoRaid.planAt = now;
                autoRaid.onlyWalls = plan.onlyWalls;
                autoRaid.path = std::move(plan.path);
                autoRaid.pathAt = 0;
                autoRaid.hasPath = plan.ok;
                autoRaid.lastMoved = now;
                autoRaid.lastSpot = self->transform.position;
                if (plan.ok && plan.onlyWalls) AutoLog() << "a way to " << where(goal) << " only past the furnishings (" << static_cast<int>(plan.took) << " ms)";
                if (!plan.ok) {
                    autoRaid.planFailedAt = now;
                    autoRaid.failedGoal = goal;
                    AutoLog() << "no way from " << where(plan.from) << " to " << where(goal) << " (" << plan.expanded << " squares tried, " << static_cast<int>(plan.took) << " ms)";
                }
                return plan.ok && glm::distance(plan.goal, goal) < 1.0;
            }
            // (For another goal, finding none: it is dropped.)
        }
        if (now - autoRaid.planFailedAt < 2.0 && glm::distance(goal, autoRaid.failedGoal) < 1.0) {
            // Failed just now: not again at once, the caller moves on meanwhile.
            return false;
        }
        const glm::dvec3 from = self->transform.position;
        autoRaidObstacles(from, flat(from, goal) + 30.0);
        auto obstacles = autoRaid.obstacles;
        auto isWall = autoRaid.obstacleIsWall;
        auto avoid = autoRaid.avoid;
        const Tomulo::Terrain::Field* field = &terrain;
        autoRaid.planBusy = true;
        autoRaid.planJob = std::async(std::launch::async, [=, avoid = std::move(avoid), obstacles = std::move(obstacles), isWall = std::move(isWall)]() {
            AutoRaid::Plan plan;
            plan.from = from;
            plan.goal = goal;
            plan.radius = radius;
            const auto start = std::chrono::steady_clock::now();
            for (bool walls : {false, true}) {
                // Past the furnishings then (crates, bones, cages: the stuck handling gets round them), only walls in the way.
                const RaidPath::Blocked blocked = [&](double x, float y, double z) { return blockedBy(obstacles, isWall, walls, x, y, z); };
                plan.onlyWalls = walls;
                plan.ok = RaidPath::find(*field, blocked, from, goal, radius, &avoid, plan.path, &plan.expanded, maxExpanded);
                if (plan.ok) break;
            }
            plan.took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            return plan;
        });
        return false;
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
            AutoLog() << "stuck at " << where(at) << " heading for " << where(steer) << ", try " << autoRaid.failures << " of " << StuckTries;
            if (autoRaid.failures >= StuckTries) {
                // Nothing helps: as an admin, straight to where the way was going.
                std::ostringstream tp;
                tp << "/tp " << autoRaid.goal.x << " " << autoRaid.goal.y + 0.2 << " " << autoRaid.goal.z;
                AutoLog() << "still stuck, repositioning: " << tp.str();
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
        if (autoRaid.stage != AutoRaid::Stage::Asking && (health <= 0.0f || autoRaid.died)) {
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
            AutoLog() << "timeout: " << what << " (" << static_cast<int>(limit) << " s)";
            return true;
        };
        if (now - autoRaid.runStart > RunLimit && now - autoRaid.lastLog > 60.0) {
            AutoLog() << "the run has taken over " << static_cast<int>(RunLimit / 60.0) << " min";
        }
        autoRaid.frames++;
        autoRaid.frameSum += frameSeconds;
        autoRaid.frameWorst = std::max(autoRaid.frameWorst, frameSeconds);
        if (frameSeconds > 0.05) autoRaid.frameSlow++;
        if (now - autoRaid.lastLog > 10.0 && autoRaid.stage != AutoRaid::Stage::Asking) {
            autoRaid.lastLog = now;
            if (autoRaid.frames > 0) {
                const uint64_t dropped = videoRecorder.isRecording() ? videoRecorder.droppedSoFar() : 0;
                AutoLog() << "frames: " << static_cast<int>(autoRaid.frames / std::max(1e-3, autoRaid.frameSum)) << " fps, worst " << static_cast<int>(autoRaid.frameWorst * 1000.0)
                          << " ms, " << autoRaid.frameSlow << " over 50 ms" << (videoRecorder.isRecording() ? ", video frames repeated (encoder behind) " + std::to_string(dropped - std::min(dropped, autoRaid.droppedSeen)) : std::string());
                autoRaid.droppedSeen = dropped;
            }
            autoRaid.frames = 0;
            autoRaid.frameSum = 0.0;
            autoRaid.frameWorst = 0.0;
            autoRaid.frameSlow = 0;
            AutoLog() << stageName(static_cast<int>(autoRaid.stage)) << " at " << where(at) << ", health " << static_cast<int>(health * 100.0f) << "%"
                      << (autoRaid.target != 0 ? ", fighting " + std::to_string(autoRaid.target) : std::string());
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
                        AutoLog() << "recording " << (autoRaid.recordingOurs ? "started" : "could not start");
                    }
                    autoRaid.roomAt = 1;
                    autoRaid.roomStart = now;
                    autoRaid.busyAt = now;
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

        // Health first: under 35% the strongest healing potion (the elixir of life, super healing, ...), under 55% the best
        // food, each held a moment as a player does and then eaten or drunk (Net eat, which drinks a potion too). Before
        // striking anything. With nothing left to heal with, it backs off to the start of the dungeon (the beasts go home).
        if (autoRaid.eatUntil > 0.0) {
            releaseAll();
            if (now >= autoRaid.eatUntil) {
                autoRaid.eatUntil = 0.0;
                autoRaid.eatNext = now + 0.15;
                const Tomulo::Terrain::ItemKind held = heldFood();
                const bool potion = held != 0 && Tomulo::Herblore::drinkable(held);
                if (held != 0) {
                    net->sendEat(held);
                    AutoLog() << (potion ? "drank " : "ate ") << Tomulo::Terrain::lootName(Tomulo::Terrain::lootOf(held)) << " at " << static_cast<int>(health * 100.0f) << "% health";
                } else {
                    AutoLog() << "eat: nothing to eat in hand (the hotbar did not take it)";
                }
                autoRaidHold(weapon, 0);
            }
            return;
        }
        Tomulo::Terrain::ItemKind heal = 0, boost = 0, stoneskin = 0;
        float healBest = 0.0f;
        auto considerPotion = [&](const BagCell& cell) {
            if (cell.count == 0 || cell.type != 4 || !Tomulo::Herblore::drinkable(cell.material)) return;
            const int potion = Tomulo::Herblore::potionOfItem(cell.material);
            const Tomulo::Herblore::Effects effects = Tomulo::Herblore::effectsOf(potion);
            for (const Tomulo::Herblore::Effect& e : effects.list) {
                if (e.potion == Tomulo::Herblore::HealingPotion && Tomulo::Herblore::healingAmount(e.tier) > healBest) {
                    healBest = Tomulo::Herblore::healingAmount(e.tier);
                    heal = cell.material;
                }
            }
            if (potion == Tomulo::Herblore::WarlordsDraught || (boost == 0 && potion == Tomulo::Herblore::SuperBattleBrew)) boost = cell.material;
            if (potion == Tomulo::Herblore::SuperStoneskinPotion) stoneskin = cell.material;
        };
        for (const BagCell& cell : barCells) considerPotion(cell);
        for (const BagCell& cell : bagCells) considerPotion(cell);
        auto take = [&](Tomulo::Terrain::ItemKind kind, double seconds, const char* why) {
            if (!autoRaidHold(kind, 1)) {
                AutoLog() << why << ": could not put it in hand (no hotbar slot)";
                autoRaid.eatNext = now + 2.0;
                return false;
            }
            autoRaid.eatUntil = now + seconds;
            return true;
        };
        if (now >= autoRaid.eatNext && health < 0.55f) {
            if (health < 0.35f && heal != 0 && take(heal, Tomulo::Herblore::DrinkSeconds + 0.15, "healing potion")) return;
            if (food != 0 && take(food, Tomulo::Cooking::EatSeconds + 0.15, "food")) return;
            if (heal != 0 && take(heal, Tomulo::Herblore::DrinkSeconds + 0.15, "healing potion")) return;
            if (now - autoRaid.foodLogged > 5.0) {
                autoRaid.foodLogged = now;
                AutoLog() << "at " << static_cast<int>(health * 100.0f) << "% health with no food and no healing potion";
            }
            if (health < 0.35f && now >= autoRaid.retreatUntil && !autoRaid.rooms.empty()) {
                // Out of the beasts' reach (they go home and heal; this one waits by the start for the health to come back, or not).
                const glm::dvec3 spot = autoRaid.graph.spots[autoRaid.order.empty() ? 0 : static_cast<size_t>(autoRaid.order.front())];
                std::ostringstream tp;
                tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
                AutoLog() << "backing off to the first room: " << tp.str();
                net->sendChat(tp.str());
                autoRaid.target = 0;
                autoRaid.hasPath = false;
                autoRaid.retreatUntil = now + 20.0;
            }
        }
        // The fighting boosts, kept up while fighting (gatekeepers and the boss included): again when they run out.
        if (autoRaid.target != 0 && now >= autoRaid.eatNext && now >= autoRaid.drinkNext) {
            if (boost != 0 && now >= autoRaid.boostUntil && take(boost, Tomulo::Herblore::DrinkSeconds + 0.15, "fighting boost")) {
                autoRaid.boostUntil = now + 295.0;
                autoRaid.drinkNext = now + 0.5;
                return;
            }
            if (stoneskin != 0 && now >= autoRaid.stoneskinUntil && take(stoneskin, Tomulo::Herblore::DrinkSeconds + 0.15, "stoneskin")) {
                autoRaid.stoneskinUntil = now + 175.0;
                autoRaid.drinkNext = now + 0.5;
                return;
            }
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
                AutoLog() << "timeout: target " << autoRaid.target << " (" << static_cast<int>(limit) << " s), on to another";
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
            autoRaid.busyAt = now;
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
                AutoLog() << "target " << best << " (" << static_cast<int>(bestDistance) << " m)";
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
            if (!autoRaid.hasPath || (glm::distance(autoRaid.goal, legGoal) > 0.5 && glm::distance(autoRaid.goal, spot) > 0.5)) {
                if (!autoRaidPlan(legGoal, legRadius)) {
                    // Straight there over the whole dungeon then (slower to find).
                    if (autoRaid.planBusy || !autoRaidPlan(spot, radius, 40000)) {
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

        // Never just standing: idle (nothing held, nothing struck) for 3 s, it moves on, and says why.
        if (cameraController->anySynthetic() || autoRaid.target != 0 || autoRaid.planBusy) {
            autoRaid.busyAt = now;
        } else if (now - autoRaid.busyAt > 3.0) {
            autoRaid.busyAt = now;
            autoRaid.hasPath = false;
            autoRaid.planFailedAt = -100.0;
            if (autoRaid.stage == AutoRaid::Stage::Rooms && autoRaid.roomAt < autoRaid.order.size()) {
                AutoLog() << "idle 3 s on the way to room " << autoRaid.order[autoRaid.roomAt] << " (no way found, or nothing to fight): on to the next room";
                autoRaid.roomAt++;
                autoRaid.roomStart = now;
            } else if (autoRaid.stage == AutoRaid::Stage::Lair) {
                const glm::dvec3 spot = autoRaid.graph.spots[autoRaid.lair];
                std::ostringstream tp;
                tp << "/tp " << spot.x << " " << spot.y + 0.2 << " " << spot.z;
                AutoLog() << "idle 3 s outside the lair (no way in, no beast left to hunt): " << tp.str();
                net->sendChat(tp.str());
            } else if (autoRaid.stage == AutoRaid::Stage::Boss) {
                AutoLog() << "idle 3 s in the lair: looking for the boss anywhere";
                pickTarget(nullptr, true, 1.0e6f);
            } else if (autoRaid.stage == AutoRaid::Stage::Chest) {
                autoRaid.stageStart = now - StageChest - 1.0;
                AutoLog() << "idle 3 s by the raid chest: going straight to it";
            }
            return;
        }

        if (autoRaid.stage == AutoRaid::Stage::Rooms) {
            if (autoRaid.roomAt >= autoRaid.order.size()) {
                autoRaidStage(AutoRaid::Stage::Lair, "every room visited, to the lair");
                return;
            }
            const size_t index = autoRaid.order[autoRaid.roomAt];
            const Terrain::DungeonRoom& room = autoRaid.rooms[index];
            if (now - autoRaid.roomStart > StageRoom) {
                AutoLog() << "timeout: room " << index << " (" << static_cast<int>(StageRoom) << " s), on to the next";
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
                    AutoLog() << "room " << autoRaid.roomAt + 1 << "/" << autoRaid.order.size() << " (" << index << ") clear";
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
                AutoLog() << tp.str();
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
                AutoLog() << tp.str();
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

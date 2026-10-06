#include "building.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace Tomulo {
    namespace Building {
        static const char* CubeModel = "models/cube.obj";

        const std::vector<Asset>& palette() {
            static const std::vector<Asset> assets = {
                {"crate", "crate", CubeModel, "textures/crate.png", glm::vec3(1.0f), 4},
                {"tomulo_cube", "tomulo cube", CubeModel, "textures/wood_planks.png", glm::vec3(1.0f), 4},
                {"pillar", "pillar", CubeModel, "textures/wood_beam.png", glm::vec3(0.5f, 3.0f, 0.5f), 3},
            };
            return assets;
        }
        const Asset* findAsset(const std::string& id) {
            for (const Asset& asset : palette()) {
                if (asset.id == id) {
                    return &asset;
                }
            }
            return nullptr;
        }
        uint32_t woodCostOf(const std::string& id) {
            const Asset* asset = findAsset(id);
            return asset != nullptr ? asset->woodCost : 0;
        }
        bool validAssetId(const std::string& id) {
            if (id.empty() || id.size() > 48) {
                return false;
            }
            for (char c : id) {
                bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':';
                if (!ok) {
                    return false;
                }
            }
            return true;
        }
        Tomulo::Transform transformFor(const Asset& asset, const glm::vec3& position, const glm::vec3& rotation) {
            return Tomulo::Transform(position, rotation, asset.size);
        }
        glm::vec3 snapRotation(const glm::vec3& rotation) {
            return glm::vec3(snapYaw(rotation.x), snapYaw(rotation.y), snapYaw(rotation.z));
        }
        // How far the asset reaches from its center along a direction (a unit vector), turned by rotation.
        static float extentAlong(const Asset& asset, const glm::vec3& rotation, const glm::vec3& direction) {
            glm::mat3 axes = glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), rotation).orientation());
            float extent = 0.0f;
            for (int i = 0; i < 3; i++) {
                extent += std::fabs(glm::dot(direction, axes[i])) * asset.size[i] * 0.5f;
            }
            return extent;
        }
        float snapYaw(float yaw) {
            float snapped = std::round(yaw / RotationStep) * RotationStep;
            snapped = std::fmod(snapped, 360.0f);
            if (snapped < 0.0f) snapped += 360.0f;
            if (snapped >= 360.0f) snapped = 0.0f;
            return snapped;
        }
        static float snapGrid(float value) {
            return std::round(value / GridSize) * GridSize;
        }
        // Positions sit on the grid horizontally; heights stay free so objects can stack on anything.
        static glm::vec3 snapPosition(const glm::vec3& position) {
            return glm::vec3(snapGrid(position.x), position.y, snapGrid(position.z));
        }

        const char* resultText(Result result) {
            switch (result) {
                case Result::Ok: return "ok";
                case Result::UnknownAsset: return "unknown asset";
                case Result::OutOfBounds: return "outside the build area";
                case Result::TooManyObjects: return "too many objects in the world";
                case Result::Occupied: return "something is already there";
                case Result::RateLimited: return "too fast, slow down";
                case Result::NotRemovable: return "that object can't be removed";
                case Result::BadRequest: return "bad request";
                case Result::InsideTerrain: return "inside the ground";
                case Result::OutOfReach: return "out of reach";
                case Result::WrongTool: return "nothing this tool can dig there";
                case Result::InventoryFull: return "can't carry more";
                case Result::NothingToPlace: return "nothing to place (or no room)";
                case Result::NoTree: return "no tree there";
                case Result::NeedWood: return "not enough wood (chop trees with the axe)";
            }
            return "unknown";
        }

        PlacedObjects::PlacedObjects(size_t maxObjects) : maxObjects{maxObjects} {
        }
        void PlacedObjects::setTerrain(const Tomulo::Terrain::Field* field) {
            terrain = field;
        }

        Result PlacedObjects::canPlace(const std::string& assetId, const glm::vec3& rawPosition, const glm::vec3& rotation) const {
            const Asset* asset = findAsset(assetId);
            if (asset == nullptr) {
                return Result::UnknownAsset;
            }
            if (!std::isfinite(rawPosition.x) || !std::isfinite(rawPosition.y) || !std::isfinite(rawPosition.z) || !std::isfinite(rotation.x) || !std::isfinite(rotation.y) || !std::isfinite(rotation.z)) {
                return Result::BadRequest;
            }
            glm::vec3 position = snapPosition(rawPosition);
            float halfHeight = extentAlong(*asset, snapRotation(rotation), glm::vec3(0.0f, 1.0f, 0.0f));
            float bottom = position.y - halfHeight;
            float top = position.y + halfHeight;
            float lowest = terrain != nullptr ? Tomulo::Terrain::OriginY + Tomulo::Terrain::VoxelSize : GroundHeight - 0.01f;
            if (std::fabs(position.x) > AreaHalfSize || std::fabs(position.z) > AreaHalfSize || bottom < lowest || top > MaxHeight) {
                return Result::OutOfBounds;
            }
            if (terrain != nullptr && terrain->sample(position) >= 0.5f) {
                return Result::InsideTerrain;
            }
            if (objects.size() >= maxObjects) {
                return Result::TooManyObjects;
            }
            for (const auto& entry : objects) {
                if (glm::distance(entry.second.position, position) < 0.05f) {
                    return Result::Occupied;
                }
            }
            return Result::Ok;
        }

        Result PlacedObjects::place(Tomulo::Scene& scene, const std::string& asset, const glm::vec3& position, const glm::vec3& rotation, const std::string& owner, PlacedObject* placed) {
            Result result = canPlace(asset, position, rotation);
            if (result != Result::Ok) {
                return result;
            }
            PlacedObject object;
            object.asset = asset;
            object.position = snapPosition(position);
            object.rotation = snapRotation(rotation);
            object.owner = owner;
            const PlacedObject& added = add(scene, object);
            if (placed != nullptr) {
                *placed = added;
            }
            return Result::Ok;
        }

        PlacedObject& PlacedObjects::add(Tomulo::Scene& scene, const PlacedObject& source) {
            const Asset* asset = findAsset(source.asset);
            Tomulo::Transform transform = asset != nullptr ? transformFor(*asset, source.position, source.rotation) : Tomulo::Transform(source.position);
            Tomulo::GameObject& sceneObject = scene.addObject("placed:" + source.asset, nullptr, nullptr, transform);
            sceneObject.modelName = asset != nullptr ? asset->model : CubeModel;
            sceneObject.materialName = asset != nullptr ? asset->material : "textures/tomulo.png";
            PlacedObject object = source;
            object.sceneId = sceneObject.id;
            if (object.id == 0) {
                object.id = sceneObject.id;
            }
            if (object.uid == 0) {
                object.uid = nextUid;
            }
            nextUid = std::max(nextUid, object.uid + 1);
            dirty = true;
            PlacedObject& stored = objects[object.id];
            stored = object;
            return stored;
        }

        bool PlacedObjects::remove(Tomulo::Scene& scene, uint32_t id) {
            auto it = objects.find(id);
            if (it == objects.end()) {
                return false;
            }
            scene.removeObject(it->second.sceneId);
            objects.erase(it);
            dirty = true;
            return true;
        }
        void PlacedObjects::clear(Tomulo::Scene& scene) {
            for (const auto& entry : objects) {
                scene.removeObject(entry.second.sceneId);
            }
            objects.clear();
            dirty = true;
        }
        const PlacedObject* PlacedObjects::find(uint32_t id) const {
            auto it = objects.find(id);
            return it != objects.end() ? &it->second : nullptr;
        }
        const PlacedObject* PlacedObjects::findBySceneId(uint32_t sceneId) const {
            for (const auto& entry : objects) {
                if (entry.second.sceneId == sceneId) {
                    return &entry.second;
                }
            }
            return nullptr;
        }
        const std::map<uint32_t, PlacedObject>& PlacedObjects::getObjects() const {
            return objects;
        }
        size_t PlacedObjects::getMaxObjects() const {
            return maxObjects;
        }
        Tomulo::Terrain::Inventory PlacedObjects::getInventory(const std::string& name) const {
            auto found = inventories.find(name);
            return found != inventories.end() ? found->second : Tomulo::Terrain::Inventory();
        }
        void PlacedObjects::setInventory(const std::string& name, const Tomulo::Terrain::Inventory& inventory) {
            inventories[name] = inventory;
            dirty = true;
        }
        bool PlacedObjects::hasLook(const std::string& name) const {
            return looks.count(name) != 0;
        }
        Tomulo::Appearance::Look PlacedObjects::getLook(const std::string& name) const {
            auto found = looks.find(name);
            return found != looks.end() ? found->second : Tomulo::Appearance::Look();
        }
        void PlacedObjects::setLook(const std::string& name, const Tomulo::Appearance::Look& look) {
            looks[name] = look;
            dirty = true;
        }
        bool PlacedObjects::getPlayerPosition(const std::string& name, glm::vec3& position) const {
            auto found = positions.find(name);
            if (found == positions.end()) {
                return false;
            }
            position = found->second;
            return true;
        }
        void PlacedObjects::setPlayerPosition(const std::string& name, const glm::vec3& position, bool markDirty) {
            positions[name] = position;
            dirty = dirty || markDirty;
        }
        bool PlacedObjects::isDirty() const {
            return dirty;
        }
        void PlacedObjects::clearDirty() {
            dirty = false;
        }

        // World file format (text, UTF-8, '#' starts a comment line):
        //   tomulo-world 5
        //   next-uid <n>
        //   object <uid> <asset id> <x> <y> <z> <yaw> <pitch> <roll> <owner, rest of the line>  (degrees)
        //   inventory <soil> <clay> <stone> <oak wood> <player name, rest of the line>  (no wood before version 5)
        //   wood <kind 1 to 5> <pieces> <player name>  (the other kinds of wood: pine, birch, maple, cherry, willow)
        //   player <x> <y> <z> <player name, rest of the line>  (where they were last)
        //   look <skin> <hair style> <hair> <shirt> <trousers> <player name, rest of the line>  (the character they made)
        // Older versions (1: no inventories, 2: yaw only, 3: no player positions) load too. The terrain is in its own file.
        bool PlacedObjects::load(const std::string& path, Tomulo::Scene& scene, std::string& error, std::vector<std::string>* warnings) {
            std::ifstream file(path);
            if (!file) {
                std::ifstream probe(path, std::ios::binary);
                if (probe.good()) {
                    error = "cannot read " + path;
                    return false;
                }
                return true;
            }
            std::string line;
            int lineNumber = 0;
            bool headerSeen = false;
            int fileVersion = 0;
            while (std::getline(file, line)) {
                lineNumber++;
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty() || line[0] == '#') {
                    continue;
                }
                std::istringstream in(line);
                in.imbue(std::locale::classic());
                std::string keyword;
                in >> keyword;
                if (!headerSeen) {
                    int version = 0;
                    in >> version;
                    if (keyword != "tomulo-world" || version < 1 || version > 6) {
                        error = path + " is not a Tomulo world file (version 1 to 5)";
                        return false;
                    }
                    fileVersion = version;
                    headerSeen = true;
                } else if (keyword == "next-uid") {
                    uint64_t uid = 0;
                    if (in >> uid) {
                        nextUid = std::max(nextUid, uid);
                    }
                } else if (keyword == "object") {
                    PlacedObject object;
                    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
                    in >> object.uid >> object.asset >> object.position.x >> object.position.y >> object.position.z >> yaw;
                    if (fileVersion >= 3) {
                        in >> pitch >> roll;
                    }
                    object.rotation = glm::vec3(pitch, yaw, roll);
                    std::string owner;
                    std::getline(in, owner);
                    size_t start = owner.find_first_not_of(" \t");
                    object.owner = start == std::string::npos ? std::string() : owner.substr(start);
                    Result result = in.fail() || object.uid == 0 ? Result::BadRequest : canPlace(object.asset, object.position, object.rotation);
                    if (result != Result::Ok) {
                        if (warnings != nullptr) {
                            warnings->push_back("line " + std::to_string(lineNumber) + " skipped: " + resultText(result));
                        }
                        continue;
                    }
                    object.position = snapPosition(object.position);
                    object.rotation = snapRotation(object.rotation);
                    add(scene, object);
                } else if (keyword == "inventory") {
                    Tomulo::Terrain::Inventory inventory;
                    in >> inventory.units[Tomulo::Terrain::Soil] >> inventory.units[Tomulo::Terrain::Clay] >> inventory.units[Tomulo::Terrain::Rock];
                    if (fileVersion >= 5) {
                        in >> inventory.woods[0];
                    }
                    if (fileVersion < 6) {
                        // Older files count the material in units of fill, not in items.
                        for (uint32_t& value : inventory.units) {
                            value *= Tomulo::Terrain::ItemsPerFill;
                        }
                    }
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty()) {
                        if (warnings != nullptr) {
                            warnings->push_back("line " + std::to_string(lineNumber) + " skipped: bad inventory");
                        }
                        continue;
                    }
                    inventories[name] = inventory;
                } else if (keyword == "water") {
                    // Water a player carries (a line of its own, so older files and programs read the rest).
                    uint32_t units = 0;
                    in >> units;
                    if (fileVersion < 6) {
                        units *= Tomulo::Terrain::ItemsPerFill;
                    }
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty()) {
                        continue;
                    }
                    Tomulo::Terrain::Inventory& inventory = inventories[name];
                    Tomulo::Terrain::Inventory withWater = inventory;
                    withWater.units[Tomulo::Terrain::Water] = units;
                    if (withWater.slotsUsed() <= Tomulo::Terrain::InventorySlots) {
                        inventory = withWater;
                    }
                } else if (keyword == "wood") {
                    int kind = 0;
                    uint32_t pieces = 0;
                    in >> kind >> pieces;
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty() || kind < 1 || kind >= Tomulo::Terrain::WoodKinds) {
                        continue;
                    }
                    inventories[name].woods[static_cast<size_t>(kind)] = pieces;
                } else if (keyword == "loot") {
                    // What animals dropped: loot <kind> <pieces> <name>.
                    int kind = 0;
                    uint32_t pieces = 0;
                    in >> kind >> pieces;
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty() || kind < 0 || kind >= Tomulo::Terrain::LootKinds) {
                        continue;
                    }
                    inventories[name].loot[static_cast<size_t>(kind)] = pieces;
                } else if (keyword == "stash") {
                    // Another material a player carries (sand, gravel, ores): stash <material id> <items units> <name>.
                    int material = 0;
                    uint32_t units = 0;
                    in >> material >> units;
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty() || material <= Tomulo::Terrain::Water || material >= Tomulo::Terrain::MaterialCount) {
                        continue;
                    }
                    inventories[name].units[static_cast<size_t>(material)] = units;
                } else if (keyword == "look") {
                    int skin = 0, style = 0, hair = 0, shirt = 0, trousers = 0;
                    in >> skin >> style >> hair >> shirt >> trousers;
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    Tomulo::Appearance::Look look;
                    look.skin = static_cast<uint8_t>(skin);
                    look.hairStyle = static_cast<uint8_t>(style);
                    look.hair = static_cast<uint8_t>(hair);
                    look.shirt = static_cast<uint8_t>(shirt);
                    look.trousers = static_cast<uint8_t>(trousers);
                    if (in.fail() || name.empty() || skin < 0 || style < 0 || hair < 0 || shirt < 0 || trousers < 0 || !Tomulo::Appearance::valid(look)) {
                        if (warnings != nullptr) {
                            warnings->push_back("line " + std::to_string(lineNumber) + " skipped: bad look");
                        }
                        continue;
                    }
                    looks[name] = look;
                } else if (keyword == "player") {
                    glm::vec3 position;
                    in >> position.x >> position.y >> position.z;
                    std::string name;
                    std::getline(in, name);
                    size_t start = name.find_first_not_of(" \t");
                    name = start == std::string::npos ? std::string() : name.substr(start);
                    if (in.fail() || name.empty() || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
                        if (warnings != nullptr) {
                            warnings->push_back("line " + std::to_string(lineNumber) + " skipped: bad player position");
                        }
                        continue;
                    }
                    positions[name] = position;
                } else if (warnings != nullptr) {
                    warnings->push_back("line " + std::to_string(lineNumber) + " skipped: unknown keyword " + keyword);
                }
            }
            dirty = false;
            return true;
        }

        bool PlacedObjects::save(const std::string& path, std::string& error) const {
            std::string temporary = path + ".tmp";
            {
                std::ofstream file(temporary, std::ios::trunc);
                if (!file) {
                    error = "cannot write " + temporary;
                    return false;
                }
                file.imbue(std::locale::classic());
                std::vector<const PlacedObject*> sorted;
                for (const auto& entry : objects) {
                    sorted.push_back(&entry.second);
                }
                std::sort(sorted.begin(), sorted.end(), [](const PlacedObject* a, const PlacedObject* b) { return a->uid < b->uid; });
                file << "tomulo-world 6\n"
                     << "# Objects placed by players. One per line:\n"
                     << "# object <uid> <asset id> <x> <y> <z> <yaw> <pitch> <roll> <owner>\n"
                     << "# Material players carry (items, 3060 = one voxel = 125 liters; wood in pieces):\n"
                     << "# inventory <soil> <clay> <stone> <wood> <player name>\n"
                     << "# player <x> <y> <z> <player name>   (where they were last)\n"
                     << "next-uid " << nextUid << "\n";
                // 9 significant digits round-trip every float exactly.
                file << std::setprecision(9);
                for (const PlacedObject* object : sorted) {
                    file << "object " << object->uid << " " << object->asset << " " << object->position.x << " " << object->position.y << " "
                         << object->position.z << " " << object->rotation.y << " " << object->rotation.x << " " << object->rotation.z << " " << object->owner << "\n";
                }
                for (const auto& entry : inventories) {
                    const Tomulo::Terrain::Inventory& inventory = entry.second;
                    if (inventory.total() > 0 || inventory.totalWood() > 0 || inventory.totalLoot() > 0) {
                        file << "inventory " << inventory.units[Tomulo::Terrain::Soil] << " " << inventory.units[Tomulo::Terrain::Clay] << " "
                             << inventory.units[Tomulo::Terrain::Rock] << " " << inventory.woods[0] << " " << entry.first << "\n";
                        for (int k = 1; k < Tomulo::Terrain::WoodKinds; k++) {
                            if (inventory.woods[static_cast<size_t>(k)] > 0) {
                                file << "wood " << k << " " << inventory.woods[static_cast<size_t>(k)] << " " << entry.first << "\n";
                            }
                        }
                        for (int k = 0; k < Tomulo::Terrain::LootKinds; k++) {
                            if (inventory.loot[static_cast<size_t>(k)] > 0) {
                                file << "loot " << k << " " << inventory.loot[static_cast<size_t>(k)] << " " << entry.first << "\n";
                            }
                        }
                        if (inventory.units[Tomulo::Terrain::Water] > 0) {
                            file << "water " << inventory.units[Tomulo::Terrain::Water] << " " << entry.first << "\n";
                        }
                        for (int m = Tomulo::Terrain::Water + 1; m < Tomulo::Terrain::MaterialCount; m++) {
                            if (inventory.units[static_cast<size_t>(m)] > 0) {
                                file << "stash " << m << " " << inventory.units[static_cast<size_t>(m)] << " " << entry.first << "\n";
                            }
                        }
                    }
                }
                for (const auto& entry : looks) {
                    file << "look " << static_cast<int>(entry.second.skin) << " " << static_cast<int>(entry.second.hairStyle) << " " << static_cast<int>(entry.second.hair)
                         << " " << static_cast<int>(entry.second.shirt) << " " << static_cast<int>(entry.second.trousers) << " " << entry.first << "\n";
                }
                for (const auto& entry : positions) {
                    file << "player " << entry.second.x << " " << entry.second.y << " " << entry.second.z << " " << entry.first << "\n";
                }
                file.flush();
                if (!file) {
                    error = "failed writing " + temporary;
                    return false;
                }
            }
#ifdef _WIN32
            if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
#else
            if (std::rename(temporary.c_str(), path.c_str()) != 0) {
                error = "cannot replace " + path;
                return false;
            }
#endif
            return true;
        }

        static bool isBox(const Tomulo::GameObject& object) {
            return object.modelName == CubeModel;
        }

        bool raycast(Tomulo::Scene& scene, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit, uint32_t ignoreSceneId, const Tomulo::Terrain::Field* terrain) {
            bool found = false;
            float best = maxDistance;
            if (terrain != nullptr) {
                glm::vec3 point, normal;
                float distance = 0.0f;
                if (terrain->raycast(origin, direction, maxDistance, point, normal, distance)) {
                    best = distance;
                    hit = RayHit{0, true, point, normal, distance};
                    found = true;
                }
            } else if (direction.y < -1e-6f) {
                // Ground plane: 30 x 30 at y = GroundHeight.
                float t = (GroundHeight - origin.y) / direction.y;
                glm::vec3 point = origin + direction * t;
                if (t > 0.0f && t < best && std::fabs(point.x) <= 15.0f && std::fabs(point.z) <= 15.0f) {
                    best = t;
                    hit = RayHit{0, false, point, glm::vec3(0.0f, 1.0f, 0.0f), t};
                    found = true;
                }
            }
            // Boxes: intersect the unit cube in the object's local space (slab test), which
            // handles any position, rotation and scale.
            for (auto& object : scene.getObjects()) {
                if (!object.visible || !object.solid || object.id == ignoreSceneId || !isBox(object)) {
                    continue;
                }
                glm::mat4 inverse = glm::inverse(object.transform.matrix());
                glm::vec3 localOrigin = glm::vec3(inverse * glm::vec4(origin, 1.0f));
                glm::vec3 localDirection = glm::vec3(inverse * glm::vec4(direction, 0.0f));
                float tMin = -std::numeric_limits<float>::infinity();
                float tMax = std::numeric_limits<float>::infinity();
                int entryAxis = -1;
                bool miss = false;
                for (int axis = 0; axis < 3 && !miss; axis++) {
                    if (std::fabs(localDirection[axis]) < 1e-8f) {
                        miss = localOrigin[axis] < -0.5f || localOrigin[axis] > 0.5f;
                        continue;
                    }
                    float t1 = (-0.5f - localOrigin[axis]) / localDirection[axis];
                    float t2 = (0.5f - localOrigin[axis]) / localDirection[axis];
                    if (t1 > t2) std::swap(t1, t2);
                    if (t1 > tMin) {
                        tMin = t1;
                        entryAxis = axis;
                    }
                    tMax = std::min(tMax, t2);
                    miss = tMin > tMax;
                }
                // tMin <= 0 means the ray starts inside the box: ignore it.
                if (miss || entryAxis < 0 || tMin <= 0.0f || tMin >= best) {
                    continue;
                }
                glm::vec3 localNormal(0.0f);
                localNormal[entryAxis] = localDirection[entryAxis] > 0.0f ? -1.0f : 1.0f;
                glm::vec3 normal = glm::normalize(glm::mat3(object.transform.normalMatrix()) * localNormal);
                best = tMin;
                hit = RayHit{object.id, false, origin + direction * tMin, normal, tMin};
                found = true;
            }
            return found;
        }

        bool placementFor(const RayHit& hit, const Asset& asset, const glm::vec3& rotation, glm::vec3& position) {
            float base;
            // Resting on a surface: the asset's own turned shape decides how far its center sits from it.
            glm::vec3 point = hit.point;
            float halfHeight = extentAlong(asset, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
            if (hit.normal.y > 0.7f) {
                // On top of the ground or an object.
                base = hit.point.y;
                point.x = snapGrid(point.x);
                point.z = snapGrid(point.z);
            } else if (hit.normal.y < -0.7f) {
                return false;
            } else {
                // Next to a side: move out by half the asset's footprint along the normal, snap away
                // from the surface so it doesn't overlap, and stand on the grid level below the hit.
                glm::vec2 normal = glm::normalize(glm::vec2(hit.normal.x, hit.normal.z));
                float halfExtent = extentAlong(asset, rotation, glm::vec3(normal.x, 0.0f, normal.y));
                point.x += normal.x * halfExtent;
                point.z += normal.y * halfExtent;
                point.x = std::fabs(normal.x) > 0.5f ? (normal.x > 0.0f ? std::ceil(point.x / GridSize - 1e-3f) : std::floor(point.x / GridSize + 1e-3f)) * GridSize : snapGrid(point.x);
                point.z = std::fabs(normal.y) > 0.5f ? (normal.y > 0.0f ? std::ceil(point.z / GridSize - 1e-3f) : std::floor(point.z / GridSize + 1e-3f)) * GridSize : snapGrid(point.z);
                base = GroundHeight + std::floor(hit.point.y - GroundHeight + 1e-3f);
            }
            position = glm::vec3(point.x, base + halfHeight, point.z);
            return true;
        }
    }
}

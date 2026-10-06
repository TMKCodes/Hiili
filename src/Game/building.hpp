#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Game/appearance.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Runtime world editing shared by the server (authoritative) and the client (placement
    // preview, offline building). No rendering or networking code.
    namespace Building {
        // Something players can place. Assets are referred to by id everywhere (network, world
        // file), never by file path, so the catalog can change how an asset is drawn. Ids are
        // short names for now; once players import their own models (glTF) an id can be a content
        // hash of the asset ("sha256:..."), which every client can verify and fetch.
        struct Asset {
            std::string id;
            std::string displayName;
            std::string model;
            std::string material;
            // Size in world units. All current assets are the unit cube model scaled to this size.
            glm::vec3 size = glm::vec3(1.0f);
            // Pieces of wood it costs to place (an axe gets wood from trees).
            uint32_t woodCost = 0;
        };

        // Building parts snap to a 0.25 m grid and rotate in 15 degree steps (docs/TERRAFORGE_DESIGN.md).
        constexpr float GridSize = 0.25f;
        constexpr float RotationStep = 15.0f;
        // Ground level of the flat spawn area; side placement stands on grid levels counted from it.
        constexpr float GroundHeight = -0.5f;
        // Placed objects stay inside the terrain area (16 x 16 km, up to a meter under the top of the grid), not inside the ground.
        constexpr float AreaHalfSize = -Tomulo::Terrain::OriginX - 1.0f;
        constexpr float MaxHeight = Tomulo::Terrain::OriginY + Tomulo::Terrain::SizeY * Tomulo::Terrain::VoxelSize - 1.0f;
        constexpr size_t DefaultMaxObjects = 4096;
        constexpr float MaxReach = 40.0f;

        // Placeable assets. Players place them with hotbar items (see Items::catalog in items.hpp).
        const std::vector<Asset>& palette();
        // Null for an unknown id.
        const Asset* findAsset(const std::string& id);
        // Wood a placeable asset costs (0 for an unknown id).
        uint32_t woodCostOf(const std::string& id);
        // Ids: 1-48 characters of a-z, 0-9 and _ - . : (no spaces, so they fit the world file).
        bool validAssetId(const std::string& id);
        // Object transform for an asset at a position (its center) and rotation: Euler angles in
        // degrees, x = pitch, y = yaw, z = roll, applied in Transform order (yaw, pitch, roll).
        Tomulo::Transform transformFor(const Asset& asset, const glm::vec3& position, const glm::vec3& rotation);
        // An angle rounded to RotationStep and wrapped to [0, 360).
        float snapYaw(float yaw);
        // Each angle of a rotation snapped like that.
        glm::vec3 snapRotation(const glm::vec3& rotation);

        enum class Result : uint8_t {
            Ok = 0,
            UnknownAsset = 1,
            OutOfBounds = 2,
            TooManyObjects = 3,
            Occupied = 4,
            RateLimited = 5,
            NotRemovable = 6,
            BadRequest = 7,
            // Terrain results (also used for dig and place requests).
            InsideTerrain = 8,
            OutOfReach = 9,
            WrongTool = 10,
            InventoryFull = 11,
            NothingToPlace = 12,
            // Chopping: no tree there, and not enough wood to place something.
            NoTree = 13,
            NeedWood = 14
        };
        const char* resultText(Result result);

        struct PlacedObject {
            // Network id (on the server also the scene object id).
            uint32_t id = 0;
            // Id of the object in the local scene; equals id except in a client mirroring a server.
            uint32_t sceneId = 0;
            // Stable id in the world file, survives server restarts.
            uint64_t uid = 0;
            std::string asset;
            glm::vec3 position = glm::vec3(0.0f);
            // Euler angles in degrees (pitch, yaw, roll), snapped to RotationStep.
            glm::vec3 rotation = glm::vec3(0.0f);
            // Name of the player who placed it (later e.g. a wallet address).
            std::string owner;
        };

        // The editable part of the world: objects players placed, on top of the static world from
        // World::build. Keeps the scene objects in sync and loads/saves the world file.
        class PlacedObjects {
            public:
                PlacedObjects(size_t maxObjects = DefaultMaxObjects);
                // With terrain, objects can't be placed with their center inside the ground.
                void setTerrain(const Tomulo::Terrain::Field* terrain);
                // Checks an asset, position and yaw without changing anything.
                Result canPlace(const std::string& asset, const glm::vec3& position, const glm::vec3& rotation) const;
                // Validates, then adds the object to the scene. id 0 = use the new scene object's id.
                Result place(Tomulo::Scene& scene, const std::string& asset, const glm::vec3& position, const glm::vec3& rotation, const std::string& owner, PlacedObject* placed = nullptr);
                // Adds an object as is (already validated elsewhere, e.g. by the server).
                PlacedObject& add(Tomulo::Scene& scene, const PlacedObject& object);
                // Removes the placed object with this network id, false if there is none.
                bool remove(Tomulo::Scene& scene, uint32_t id);
                // Removes everything (e.g. when a client goes offline).
                void clear(Tomulo::Scene& scene);
                const PlacedObject* find(uint32_t id) const;
                const PlacedObject* findBySceneId(uint32_t sceneId) const;
                const std::map<uint32_t, PlacedObject>& getObjects() const;
                size_t getMaxObjects() const;

                // World file: a text file, one object or inventory per line (see save()). Load adds the objects
                // to the scene and skips invalid lines with a warning. Both return false and set
                // error on failure; a missing file loads as an empty world.
                bool load(const std::string& path, Tomulo::Scene& scene, std::string& error, std::vector<std::string>* warnings = nullptr);
                // Writes to path + ".tmp" first, then replaces the file, so a crash never leaves a
                // half written world.
                bool save(const std::string& path, std::string& error) const;
                // Material each player carries, by player name (saved in the world file).
                Tomulo::Terrain::Inventory getInventory(const std::string& name) const;
                void setInventory(const std::string& name, const Tomulo::Terrain::Inventory& inventory);
                // The character each player made (by name, saved in the world file). hasLook is false until they have.
                bool hasLook(const std::string& name) const;
                Tomulo::Appearance::Look getLook(const std::string& name) const;
                void setLook(const std::string& name, const Tomulo::Appearance::Look& look);
                // Where each player was last (by name, saved in the world file): they come back there.
                // Not marked dirty by default, so moving around does not rewrite the file; it is saved
                // with the next save anyway.
                bool getPlayerPosition(const std::string& name, glm::vec3& position) const;
                void setPlayerPosition(const std::string& name, const glm::vec3& position, bool markDirty = false);
                bool isDirty() const;
                void clearDirty();
            private:
                size_t maxObjects;
                uint64_t nextUid = 1;
                bool dirty = false;
                const Tomulo::Terrain::Field* terrain = nullptr;
                std::map<uint32_t, PlacedObject> objects;
                std::map<std::string, Tomulo::Terrain::Inventory> inventories;
                std::map<std::string, Tomulo::Appearance::Look> looks;
                std::map<std::string, glm::vec3> positions;
        };

        struct RayHit {
            // Scene id of the object hit, 0 for the ground.
            uint32_t sceneId = 0;
            // True if the terrain was hit (then sceneId is 0).
            bool terrain = false;
            glm::vec3 point = glm::vec3(0.0f);
            glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
            float distance = 0.0f;
            // The hit is the surface of water (a lake or poured water): terrain is also true, for the digging tools.
            bool water = false;
        };
        // Casts a ray against the terrain (or without one, a ground plane at GroundHeight) and every
        // box shaped object (the cube model), skipping ignoreSceneId (e.g. the build preview) and
        // invisible objects. direction must be normalized.
        bool raycast(Tomulo::Scene& scene, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit, uint32_t ignoreSceneId = 0, const Tomulo::Terrain::Field* terrain = nullptr);
        // Where an asset goes when placed at a ray hit: on top of what was hit, or next to it for a
        // side, snapped to the grid. Returns false for surfaces you can't build on (undersides).
        bool placementFor(const RayHit& hit, const Asset& asset, const glm::vec3& rotation, glm::vec3& position);
    }
}

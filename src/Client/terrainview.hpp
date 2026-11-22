#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Client/terrainworkers.hpp"
#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    // Draws the voxel terrain: one scene object per chunk (surface nets, see
    // Terrain::buildChunkMesh), only for the chunks around the camera. Chunks stream in as the
    // camera moves (nearest first, meshed on other threads by TerrainWorkers and put on the GPU a few
    // milliseconds' worth per frame) and out again behind it; a chunk's mesh is rebuilt when voxels
    // in or next to it change. Client only.
    class TerrainView {
        public:
            using ChunkIndex = Tomulo::Terrain::ChunkIndex;
            using TileIndex = Tomulo::Terrain::TileIndex;
            struct Stats {
                // Frames that rebuilt at least one chunk, and the chunks rebuilt.
                uint64_t rebuilds = 0;
                uint64_t chunks = 0;
                // Per rebuild: CPU meshing (on the mesher's threads) plus GPU upload, in milliseconds.
                double msSum = 0.0;
                double msMax = 0.0;
                double meshMsSum = 0.0;
                double uploadMsSum = 0.0;
                void add(const Stats& other);
            };
            static constexpr const char* Material = "textures/terrain.png";
            // Trees: bark and leaves atlas (tools/generate_tree_texture.py).
            static constexpr const char* TreeMaterial = "textures/tree.png";
            // How far around the camera chunks are drawn, in chunks (16 m each), unless changed by setViewChunks.
            static constexpr int DefaultViewChunks = 10;
            // Levels of detail, in rings of chunks (Chebyshev distance) around the detail centre: out to the full ring the
            // ground is meshed whole (0.5 m cells) and the columns have their grass and everything lying about; out to the
            // half ring the cells are 1 m and only the bigger things lie about; past that 2 m, and the trees are plainer
            // (Terrain::buildCoarseChunkMesh). The centre follows the camera's chunk once that is two chunks from it, so
            // walking to and fro over a border builds nothing again; the full ring then still reaches 16 m less than its
            // radius from the camera. These are the defaults (setDetailRings: the options menu's terrain detail).
            static constexpr int LodFullChunks = 5;
            static constexpr int LodHalfChunks = 10;
            // Time per frame for handing what the rings moved over to the workers, in milliseconds (a column's grass is
            // asked about here, on the frame's thread): the centre moving brings hundreds of chunks and columns at once.
            static constexpr double RedetailBudgetMs = 1.0;
            // How long a mesh takes to fade into the one that replaces it at another level of detail, seconds (dithered,
            // GameObject::fade). An edit's new mesh shows at once.
            static constexpr float FadeSeconds = 0.6f;
            // Time per frame for putting finished meshes on the GPU once the first view is built, in milliseconds: little,
            // for a frame at 180 Hz has 5.5 ms in all (at least one goes up each frame, so 180 a second or more).
            static constexpr double FrameBudgetMs = 1.0;

            TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~TerrainView();
            // Loads the terrain material.
            void create();
            // Rebuilds every loaded chunk and looks again at which ones to load.
            void markAll();
            void markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes);
            // Water voxels changed (poured water running): only the water of the chunks around them is built again.
            // Water columns changed: the water of the chunks that draw them (and their neighbours, whose corners meet
            // them) is built again (those chunks are looked for in rebuild, a few thousand columns a frame).
            // before: the same columns' water as it was (its chunks are drawn again too).
            void markWater(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::WaterChange>& changes,
                           const std::vector<Tomulo::Terrain::WaterChange>& before = {});
            // Streams chunks around center: has changed ones meshed again, missing ones meshed nearest
            // first, and unloads the far ones. The meshes finished since the last call are put on the
            // GPU until budgetMs is used up (at least one if there are any); a negative budget puts them
            // all. Returns how many chunks were put on the GPU.
            int rebuild(const Tomulo::Terrain::Field& field, const glm::dvec3& center, double budgetMs = FrameBudgetMs);
            // Chunks with a mesh on screen now, and chunks still waiting for one (to be meshed, being meshed, or
            // meshed and not on the GPU yet).
            size_t loadedChunks() const;
            size_t waitingChunks() const;
            // Everything in the view around the last rebuild's centre is drawn: every chunk with a surface has its mesh on the
            // GPU, every column its trees, grass and lake sheet, and the rings of detail have caught up. (Edits and running
            // water still being built again over what is drawn do not count.) Not while the area gate holds chunks in view back,
            // nor while what was made waits to be shown (all at once: held). The loading screen waits for it.
            bool settled() const;
            // How much of that is done, 0 to 1 (it can go back as what comes into view brings more with it).
            float buildProgress() const;
            // A tree fell (Terrain::Trees::fellAfterEdit, or a message from the server): it is taken out
            // of the static trees and falls over (animate), lies a moment and is gone.
            void fall(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, float directionDegrees);
            // A tree that burnt through (Game/fire.hpp): black, it settles into itself and thins away where it stood. And one
            // still burning goes black; what was burnt is forgotten with the world.
            void crumble(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree);
            void charTree(int32_t xMm, int32_t zMm);
            void forgetCharred();
            // The static trees around a position are built again (a tree there is gone).
            void refreshTrees(int32_t xMm, int32_t zMm);
            // Takes everything it drew out of the scene (the terrain is about to be made again).
            void clear();
            // Moves the falling trees.
            void update(float deltaTime);
            Stats takeSecondStats();
            // The tiles the mesh threads copied from the game's field and made themselves since the last call (stats).
            void takeWorkerTileStats(uint64_t& copied, uint64_t& made);
            // Forgets all statistics (after the first full build, so they show the edits only).
            void resetStats();
            // While the loading screen shows, the meshing has nearly all the machine (no frame to leave room for): the first
            // view of a far, detailed render distance is thousands of chunks, some 14 ms each at full detail.
            void setLoading(bool loading);
            // Whether the land far off is drawn all round the view (FarGroundView::covers), so what comes into view can wait
            // for the rest of it and show all at once (held): where a chunk is not drawn yet the land far off is. Without it
            // (just started or teleported, or the far view is off) that would be a hole to the sky: each shows as it comes.
            void setStandIn(bool on);
            // The mesh threads while the game runs.
            static int usualThreads();
            // The lakes rose or fell: their sheets are built again at the new level (a few a frame, nearest first).
            void refreshLakes(const Tomulo::Terrain::Field& field);
            // Drained lakes (Field::setLakeRegions) changed from before to after: the sheets and water over those lakes again
            // (a lake that only went down a little keeps its sheets: LakeRedrawMm).
            void lakesChanged(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::LakeRegion>& before,
                              const std::vector<Tomulo::Terrain::LakeRegion>& after);
            const Stats& getTotalStats() const;
            // The graphics options' render distance (the options menu's presets), in chunks around the camera.
            int getViewChunks() const;
            // Changes the render distance; chunks outside the new radius unload and missing ones inside it
            // load on the next rebuild, same as walking across the old radius's border would.
            void setViewChunks(int chunks);
            // Which areas (Terrain::AreaChunks chunks square, x and z along the grid) may be drawn yet: false while the server has not
            // told what players changed there (the ground would show as the seed makes it, and then change). Asked again once a
            // second while any chunk waits, and at once by requestScan.
            void setAreaGate(std::function<bool(int, int)> gate) { areaGate = std::move(gate); rescan = true; }
            void requestScan() { rescan = true; }
            // The rings of detail (chunks; full <= half, both at least 1): what lies across a changed ring is built again,
            // nearest first, the old meshes shown until then. A ring past the render distance draws everything at full detail.
            int getDetailFull() const;
            int getDetailHalf() const;
            void setDetailRings(int full, int half);
            // How much of the view a pixel is (radians, across the middle of the screen: the options' field of view over the
            // picture's height in pixels). A ring of detail ends no further than where its voxels come to two pixels: past
            // that, finer detail draws a triangle or more for every pixel or two (with a wide view, most of the view's chunks
            // at FULL were that far; a pixel a voxel was 0.33 ms more in the big town). Whichever ring is nearer, this or
            // the options', is the one drawn.
            void setPixelAngle(float radians);
            // How far the grass goes, as a share of its 60 m (Renderer::setGrassReach), and 0 for none: the options menu.
            void setGrassReach(float reach);
            // The columns of chunks (16 m) around the camera's, HoleSide a side with the camera's in the middle, that are in the
            // view but have no ground drawn yet: none of their chunks has a mesh on the GPU (being meshed, or its area not told
            // by the server yet). A bit each, row by row from the corner (column x + HoleSide * z is bit i % 32 of word i / 32).
            // corner: the first column's corner (world x, z). The shaders draw the land far off there (Renderer::setTerrainHoles),
            // so what is still loading shows the land as it is far off, not a hole to the sky. Made again only when chunks come
            // or go or the camera goes into another column.
            static constexpr int HoleSide = 64;
            const std::vector<uint32_t>& holeMask(glm::dvec2& corner);
            // How far the drawn ground reaches around the camera, meters (the fog ends there: shaders/shader.frag).
            float getViewDistance() const;
            // The bottom of the view, meters: high over the ground the view reaches down to it (the chunks around the line from
            // the camera down to the ground are drawn, not only those in a sphere around the camera), else the camera's height.
            float getViewFloor() const;
        private:
            struct Loaded {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                bool dirty = true;
                // The poured water of the chunk (a separate, transparent object), and whether it must be built again (since
                // when, steady clock seconds: markWaterDirty).
                uint32_t waterObjectId = 0;
                Tomulo::Model* waterModel = nullptr;
                bool waterDirty = true;
                double waterSince = 0.0;
                // When its water was last built (steady clock seconds): far off, running water is built again only so often.
                double waterBuilt = 0.0;
                // The detail (detailOf) of the newest mesh asked for.
                int detail = 0;
                // The step (1, 2, 4) of the mesh drawn now (0: none yet).
                int drawnStep = 0;
                // And the skirts it has (Terrain::SkirtLowX...).
                int drawnSkirts = 0;
            };
            // The detail centre (a chunk column; -1 before the first rebuild), see LodFullChunks.
            int lodCx = -1;
            int lodCz = -1;
            int lodFull = LodFullChunks;
            int lodHalf = LodHalfChunks;
            // setPixelAngle's rings (1000: none yet).
            int capFull = 1000;
            int capHalf = 1000;
            // The cell size, in voxels, of the ring a column is in: 1, 2 or 4.
            int stepOf(int cx, int cz) const;
            // A chunk's step, whether its mesh reaches on under a finer neighbour on its +x side (16) and its +z side (32), and
            // its skirts (Terrain::SkirtLowX..., shifted up by 6): the sides where the neighbour is at another step.
            int detailOf(ChunkIndex chunk) const;
            // Chunks and tree columns to build again at a new detail (the centre moved), farthest first: the old mesh stays
            // until then.
            struct Redetail {
                // A chunk, or a column of chunks (column): its trees, or (grass) its blades.
                int64_t id = 0;
                bool column = false;
                bool grass = false;
            };
            std::vector<Redetail> redetail;
            // Finds what is to be built again since the centre moved.
            void queueRedetail();
            // Chunks whose water is to be built again (rebuild works through them, a few a frame).
            std::unordered_set<ChunkIndex> waterPending;
            void markWaterDirty(ChunkIndex chunk, Loaded& entry);
            // Water columns that changed (markWater), up to waterColumnsDone already looked at: the chunks that draw columns
            // begin to end of them, and of the wet columns around them, have their water built again.
            std::vector<Tomulo::Terrain::ColumnIndex> waterColumns;
            size_t waterColumnsDone = 0;
            void findWaterChunks(const Tomulo::Terrain::Field& field, size_t begin, size_t end);
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* material = nullptr;
            Tomulo::Material* treeMaterial = nullptr;
            // The trees of a 16 x 16 m column of chunks are one mesh, loaded with the first chunk of the
            // column that is drawn and dropped with the last one.
            struct TreeColumn {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                // The sheet of water over the lakes in the column (a mesh of 2 m squares), if there is any, and the step
                // (stepOf) of the ground it was built under (0: not built yet): under the coarse ground of the far rings it
                // is laid wider and does not fade at the shore (buildWaterColumn), and is built again when the ring moves.
                uint32_t waterObjectId = 0;
                Tomulo::Model* waterModel = nullptr;
                int lakeStep = 0;
                // Its blades of grass, if there are any, and which it asked for last (bladesOf; -1: none yet).
                uint32_t grassObjectId = 0;
                Tomulo::Model* grassModel = nullptr;
                int grassDetail = -1;
                // The step (stepOf) its newest trees were asked for at, and whether any of its trees came yet (applyTrees).
                int detail = 0;
                bool planted = false;
            };
            std::unordered_map<TileIndex, TreeColumn> treeColumns;
            std::unordered_map<TileIndex, int> columnChunks;
            // Columns whose trees are to be made: new in view, or changed (a tree fell or grew, the ground under them
            // changed; their old mesh stays until the new one is there).
            std::vector<TileIndex> treeQueue;
            // Columns whose blades are to be made: new in view, or the ground under them changed. Not when a tree does: the
            // blades do not care, and a tree growing asks for nine columns.
            std::vector<TileIndex> grassQueue;
            float grassReach = 1.0f;
            // Which of its blades a column has: 0 none, 1 those of the first ranks (farther off they are all that is drawn:
            // BladesFarShare), 2 all. It has them before they can come into the view: the detail centre is up to a chunk and a
            // half from the camera. Follows the rings of chunks around the detail centre.
            int bladesOf(int cx, int cz) const;
            void plantTrees(const Tomulo::Terrain::Field& field, TileIndex column, bool urgent, bool detailOnly = false);
            // A column's blades, on the workers (none: gone at once). Its trees are not touched, nor the blades by plantTrees.
            void plantGrass(const Tomulo::Terrain::Field& field, TileIndex column, bool urgent);
            // The blades of a column drawn are model from now on (null: none).
            void setBlades(TileIndex column, TreeColumn& entry, Tomulo::Model* model);
            // The edited chunks whose voxels the ground at a spot of a column can read.
            static std::vector<ChunkIndex> editedChunksAround(const Tomulo::Terrain::Field& field, int columnX, int columnZ);
            void buildWaterColumn(const Tomulo::Terrain::Field& field, TileIndex column, TreeColumn& entry);
            // The lake's sheet of a column built again (the old one dropped).
            void rebuildLake(const Tomulo::Terrain::Field& field, TileIndex column, TreeColumn& entry);
            // Columns whose lake's sheet is to be built again (rebuild works through them, nearest first, a few a frame): the
            // ground was edited (a bank dug down under the level is left out of it), or the lake rose, fell or drained.
            std::unordered_set<TileIndex> lakeDirty;
            // The level (Terrain::LakeRegion::dropMm) each drained lake's sheets were last built at: they are built again
            // once it has gone LakeRedrawMm from there.
            static constexpr int32_t LakeRedrawMm = 5;
            std::unordered_map<uint32_t, int32_t> drawnDrops;
            void dropTreeColumn(TileIndex column);
            struct FallingTree {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                glm::dvec3 base = glm::dvec3(0.0);
                float yaw = 0.0f;
                float age = 0.0f;
                // How far it tips (degrees from upright): until its trunk lies on the ground.
                float endAngle = 90.0f;
                // It does not tip: it burnt through and crumbles.
                bool crumbles = false;
            };
            std::vector<FallingTree> falling;
            std::unordered_set<uint64_t> charredTrees;
            std::unordered_map<ChunkIndex, Loaded> loaded;
            // The chunks marked dirty (Loaded::dirty), in the order marked; some may be gone or done since (rebuild passes them).
            std::vector<ChunkIndex> dirtyChunks;
            // Chunks to load, farthest first (the nearest is taken from the back).
            std::vector<ChunkIndex> waiting;
            int viewChunks = DefaultViewChunks;
            // Chunks past viewChunks that load too (setLoading).
            int loadMargin = 0;
            ChunkIndex centerChunk = -1;
            // holeMask's: the camera's column at the last rebuild, the mask and the column it was made around.
            int viewCx = -1;
            int viewCz = -1;
            bool holesDirty = true;
            int holeCx = -1;
            int holeCz = -1;
            std::vector<uint32_t> holeBits;
            // The chunk layer of the ground under the camera, and the bottom of the view in meters (getViewFloor).
            int centerFloor = -1;
            float viewFloor = 0.0f;
            bool rescan = true;
            std::function<bool(int, int)> areaGate;
            bool gateHeld = false;
            // The columns of chunks in view the gate held back at the last scan (buildProgress counts what they will bring).
            size_t heldColumns = 0;
            float gateClock = 0.0f;
            std::vector<ChunkIndex> touched;
            std::unique_ptr<Tomulo::TerrainWorkers> workers;
            // What the workers make: a chunk's mesh, a column's trees and things lying about, or its blades, already in a model of
            // its own (Assets::makeModel; null when there is nothing to draw). One that never goes into the view is freed
            // with it, by whichever holds it last.
            struct Made {
                Tomulo::Model* model = nullptr;
                Tomulo::Model::PendingUpload upload;
                // A chunk's lava (the ground vertices Terrain::groundUv marks so): the middle of it, from the chunk's corner,
                // and how far the glow of it reaches (0: none). The chunk's object lights its surroundings from there
                // (GameObject::lightRadius), orange, as a torch does.
                glm::vec3 lavaAt = glm::vec3(0.0f);
                float lavaRadius = 0.0f;
                double ms = 0.0;
                Made() = default;
                Made(const Made&) = delete;
                Made& operator=(const Made&) = delete;
                ~Made();
                // The model, now the caller's (adopted by assets), or null.
                Tomulo::Model* adopt(Tomulo::Assets* assets);
            };
            struct Work {
                // The chunk meshed, or (-1) the column whose trees were made, or (grass) its blades.
                ChunkIndex chunk = -1;
                TileIndex column = -1;
                bool grass = false;
                // The chunk's detail (detailOf) it was meshed at, and whether only that changed (its water stays as it is).
                int detail = 0;
                bool detailOnly = false;
                std::shared_ptr<Made> made;
                // The skirts the mesh has (Terrain::SkirtLowX...), and (waiting in coarser) its stamp and since when.
                int skirts = 0;
                uint64_t stamp = 0;
                double since = 0.0;
            };
            // A chunk's mesh coarser than the one it has (the rings of detail moved away) waits here until its finer neighbours
            // have a skirt toward it (they are meshed again for that), or CoarserWaitSeconds: shown before them, the sky showed
            // through the seam where their edge stood over its. Two going coarser side by side go together. (Still in meshing.)
            std::unordered_map<ChunkIndex, Work> coarser;
            static constexpr double CoarserWaitSeconds = 2.0;
            // Whether every neighbour of chunk drawn finer than step has a skirt toward it, or is in going (shown with it).
            bool finerSkirted(ChunkIndex chunk, int step, const std::unordered_set<ChunkIndex>& going) const;
            void applyCoarser(const Tomulo::Terrain::Field& field, double& uploadMs, int& built);
            // Handed to the workers and not back yet, by stamp.
            std::unordered_map<uint64_t, Work> work;
            uint64_t nextStamp = 0;
            // Chunks being meshed and columns whose trees or blades are being made, with the stamp of the work they wait for:
            // work with another stamp is old (the chunk changed since, or went out of view) and is dropped.
            std::unordered_map<ChunkIndex, uint64_t> meshing;
            std::unordered_map<TileIndex, uint64_t> planting;
            std::unordered_map<TileIndex, uint64_t> plantingGrass;
            // Work back from the workers, not on the GPU yet.
            std::vector<uint64_t> finished;
            Stats second;
            Stats total;
            void scan(const Tomulo::Terrain::Field& field, int centerCx, int centerCy, int centerCz, int floorCy);
            void submit(const Tomulo::Terrain::Field& field, ChunkIndex chunk, bool urgent, bool detailOnly = false);
            void apply(const Tomulo::Terrain::Field& field, ChunkIndex chunk, Made& made, int detail, bool detailOnly, double& uploadMs);
            void applyTrees(TileIndex column, Made& made, bool detailOnly);
            // A mesh being replaced by one at another level of detail: the old one in an object of its own, fading out, while
            // the new one (in the chunk's or the column's object) fades in. By the id of that object.
            struct Fade {
                uint32_t outgoingId = 0;
                Tomulo::Model* outgoing = nullptr;
                float age = 0.0f;
            };
            std::unordered_map<uint32_t, Fade> fades;
            // What comes into view is shown all at once, not chunk by chunk as the meshes come: the new objects (a chunk's
            // ground and poured water, a new column's trees, blades and lake sheet) wait hidden, on the GPU already, until
            // nothing new is still being made, or RevealHoldSeconds have gone since the first of them. Until then the land far
            // off is drawn there (holeMask); only while it is drawn all round the view (setStandIn).
            static constexpr double RevealHoldSeconds = 1.5;
            std::unordered_set<uint32_t> held;
            // The columns that came into view since the last reveal: their objects are held.
            std::unordered_set<TileIndex> newColumns;
            double holdSince = 0.0;
            bool standIn = false;
            void hold(Tomulo::GameObject& object);
            bool isHeld(uint32_t objectId) const { return !held.empty() && held.count(objectId) != 0; }
            // Something new for the view is still waiting or being made (edits and changes of detail do not count).
            bool makingNew() const;
            void reveal();
            // object now draws its new mesh: old fades out under it (a fade already going on it is ended first).
            void startFade(Tomulo::GameObject& object, Tomulo::Model* old);
            // The old mesh gone and the new one whole.
            void endFade(uint32_t objectId);
            // A replaced mesh: faded out when only the detail changed and both have something to draw, else gone at once.
            void replaceMesh(Tomulo::GameObject& object, Tomulo::Model* old, bool detailOnly);
            // After a ground mesh's object changed: fixed in the scene's ground squares (Scene::FixedGround), and those told,
            // unless it is fading.
            void settle(Tomulo::GameObject& object);
            void unload(std::unordered_map<ChunkIndex, Loaded>::iterator it);
            void buildWater(const Tomulo::Terrain::Field& field, ChunkIndex chunk, Loaded& entry);
    };
}

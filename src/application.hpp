#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <string>
#include <array>
#include <chrono>
#include <algorithm>
#include <deque>
#include <future>
#include <iomanip>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include "Renderer/renderer.hpp"
#include "Renderer/camera.hpp"
#include "Input/cameracontroller.hpp"
#include "Scene/scene.hpp"
#include "Simulation/simulation.hpp"
#include "Game/world.hpp"
#include "Server/workers.hpp"
#include "Game/building.hpp"
#include "Game/items.hpp"
#include "Game/crafting.hpp"
#include "Game/skills.hpp"
#include "Game/sorcery.hpp"
#include "Game/raidpath.hpp"
#include "Net/netclient.hpp"
#include "Net/updatecheck.hpp"
#include "Terrain/terrain.hpp"
#include "Client/terrainview.hpp"
#include "Client/framepacer.hpp"
#include "Client/digeffects.hpp"
#include "Client/fireview.hpp"
#include "Client/stormview.hpp"
#include "Client/skyislandview.hpp"
#include "Client/fargroundview.hpp"
#include "Client/chickenview.hpp"
#include "Client/waterlife.hpp"
#include "Client/videorecorder.hpp"
#include "Wallet/wallet.hpp"
#include "Server/pricefeed.hpp"
#include "Game/parcels.hpp"

namespace Tomulo {
    // "primitive:glyph_<cell>", the model of a font cell: made once, as the HUD and the menus ask for it for every letter every
    // frame (building the name each time was a good part of the HUD's cost).
    inline const std::string& glyphModelName(size_t cell) {
        static const std::vector<std::string> names = [] {
            std::vector<std::string> made;
            for (size_t i = 0; i < 256; i++) {
                made.push_back("primitive:glyph_" + std::to_string(i));
            }
            return made;
        }();
        return cell < names.size() ? names[cell] : names[0];
    }
    // The player's key bindings (Input/keybinds.hpp), in the working directory as hiili-options.txt is.
    inline const char* KeysFile = "hiili-keys.txt";
    // The player's keys as the hints name them: keyOf in a sentence ("E", "left click"), keyStart to begin one ("Left click"),
    // keyUp in the HUD's capitals ("LEFT CLICK").
    inline std::string keyOf(Keys::Action action) { return Keys::first(action); }
    inline std::string keyUp(Keys::Action action) { return Keys::first(action, true); }
    inline std::string keyStart(Keys::Action action) {
        std::string text = Keys::first(action);
        if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = static_cast<char>(text[0] - 'a' + 'A');
        return text;
    }
    // The four moving keys, "W, A, S, D".
    inline std::string moveKeys() {
        return keyOf(Keys::Forward) + ", " + keyOf(Keys::Left) + ", " + keyOf(Keys::Back) + ", " + keyOf(Keys::Right);
    }
    // The hotbar's keys, "1 to 9" (upper: "1 TO 9").
    inline std::string hotbarKeys(bool upper) {
        return Keys::first(Keys::Hotbar1, upper) + (upper ? " TO " : " to ") + Keys::first(Keys::Hotbar9, upper);
    }

    struct ApplicationConfig {
        // Most simulation steps run in one frame before excess time is dropped.
        int maxStepsPerFrame = 5;
        // Print simulation and render rates once per second (--stats).
        bool printStats = false;
        // Server to join (--connect host:port). Empty: the login screen asks.
        std::string connectHost;
        uint16_t connectPort = Net::DefaultPort;
        // Player name shown to others (--name NAME).
        std::string playerName = "player";
        // The account's password (--password, or typed when asked) and whether to create the account if
        // the server has none for this name (--register). Online only.
        std::string password;
        bool registerAccount = false;
        // Date of birth for --register (--birth YYYY-MM-DD), as YYYYMMDD.
        uint32_t birth = 0;
        // Fixed hour of the day (--time 0..24), for looking at the day or the night; -1 follows the clock.
        float timeOfDay = -1.0f;
        // Drive the player with generated input instead of the keyboard (--demo-input), for tests.
        bool demoInput = false;
        // Testing aids (--sim-latency MS, --sim-jitter MS, --sim-loss PERCENT): extra round trip
        // time, random extra delay and dropped unreliable packets on this client's connection.
        double simLatencyMs = 0.0;
        double simJitterMs = 0.0;
        double simLossPercent = 0.0;
        // Look for a newer Hiili when starting (off with --no-update-check for this run; the CREDITS page turns it off for good).
        bool updateCheck = true;
    };

    // A date of birth typed as digits DDMMYYYY (up to 8): shown as DD.MM.YYYY, and as YYYYMMDD (0 until all 8 digits are
    // there). The server checks that it is a real day.
    inline std::string birthShown(const std::string& digits) {
        std::string shown;
        for (size_t i = 0; i < digits.size(); i++) {
            if (i == 2 || i == 4) shown += '.';
            shown += digits[i];
        }
        return shown;
    }
    inline uint32_t birthValue(const std::string& digits) {
        if (digits.size() != 8) return 0;
        const uint32_t day = static_cast<uint32_t>(std::stoul(digits.substr(0, 2))), month = static_cast<uint32_t>(std::stoul(digits.substr(2, 2)));
        return static_cast<uint32_t>(std::stoul(digits.substr(4, 4))) * 10000 + month * 100 + day;
    }

    class Application {
        public:
            // Our player's predicted position is corrected smoothly: the error fades over about
            // CorrectionSeconds, unless it is bigger than SnapDistance, then it jumps.
            static constexpr float CorrectionSeconds = 0.1f;
            static constexpr float SnapDistance = 2.0f;
            // How far around a point the boxes are gathered (World::collidersNear): for what stands there (a rig's feet), and
            // for a step of our own body (a fast mount goes a meter or two a step).
            static constexpr float NearBoxReach = 4.0f;
            static constexpr float StepBoxReach = 16.0f;

            Application(const ApplicationConfig& config = ApplicationConfig());
            ~Application();

            void run();
            // The time of day as a fraction of a day (0 midnight, 0.5 noon). The day is 20 minutes of the wall
            // clock, the same for every player.
            float dayFraction() const;
            // How far the wind has carried the clouds (meters), from the wall clock: every player sees the same sky.
            float cloudDrift() const;
            // Smoothed 0..1: how far under a roof the camera is (for the lighting).
            float undergroundAmount = 0.0f;
            // Whether there is ground straight over the camera, looked for every other frame (run), and the frames counted
            // for that.
            bool cameraRoofed = false;
            uint32_t roofProbeFrame = 0;
            // The tile the camera was in, how far round it tiles were asked for and when (run: the tiles ahead of the
            // view are asked for again only when the camera comes into another tile, the reach changes, or a while has
            // passed; asking every frame looked up every tile of the view each time).
            int64_t preparedTile = std::numeric_limits<int64_t>::min();
            float preparedReach = 0.0f;
            double preparedAt = -1.0e9;
            // How hard it rains now (eased towards what the server says), and the lake level the sheets were built at.
            float rain = 0.0f;
            float rainTarget = 0.0f;
            // How hard it storms now, eased in the same way (Game/storm.hpp), and what a storm looks and sounds like.
            float storm = 0.0f;
            float stormTarget = 0.0f;
            Tomulo::StormView* stormView = nullptr;
            // Christmas (Game/christmas.hpp, the server's Net::SeasonMessage): the snow on the ground comes and goes over a
            // minute (snowCover, eased toward 1 or 0), and the rain falls as snow; a few flakes drift down always.
            bool christmas = false;
            float snowCover = 0.0f;
            // The sky islands from afar, their nests, and the ones the shaders shade the land by (Client/skyislandview.hpp).
            Tomulo::SkyIslandView* skyIslandView = nullptr;
            // The land past the drawn terrain, out to a few kilometers (Client/fargroundview.hpp).
            Tomulo::FarGroundView* farGroundView = nullptr;
            // The options menu's far view (hiili-options.txt: farView).
            bool farViewOn = true;
            float builtLakeLevel = Tomulo::Terrain::LakeRestMm * 0.001f;
            uint32_t rainId = 0;
            // The login screen before the game starts (src/applicationlogin.cpp): server, name and password,
            // log in or register. Sets net on success (quitRequested if the window was closed instead).
            void runLogin();
            // The loading screen after the login (also src/applicationlogin.cpp): the name of the game while the
            // ground around us is meshed, before the first frame of the game.
            void loadGround();
            // Connects as an account; false and an error text if the server says no.
            bool connectToServer(const std::string& server, const std::string& name, const std::string& password, bool registerAccount, uint32_t birth,
                                 std::string& error);
            // The version of the last server that refused us for being newer than this client (empty: none did); the login screen
            // offers the download page (Net::DownloadUrl).
            std::string newerServer;
            bool quitRequested = false;
            // The player chose LOG OUT in the menu: run() has returned, and main starts the game again at the login screen.
            bool logoutRequested = false;
        private:
            // ThirdPerson: orbit behind our player. FirstPerson: from our player's eyes (own body hidden).
            enum class CameraMode { ThirdPerson, FirstPerson };

            struct PendingInput {
                uint32_t sequence = 0;
                Tomulo::PlayerInput input;
            };
            struct PredictionStats {
                uint64_t reconciles = 0;
                // Reconciles where the prediction was off by more than a millimeter.
                uint64_t corrections = 0;
                uint64_t snaps = 0;
                double errorSum = 0.0;
                double errorMax = 0.0;
                void record(double error, bool snapped);
            };

            Tomulo::ApplicationConfig config;
            Tomulo::NetClient* net = nullptr;
            Tomulo::Renderer* renderer = nullptr;
            Tomulo::Camera* camera = nullptr;
            Tomulo::CameraController* cameraController = nullptr;
            Tomulo::Scene* scene = nullptr;
            Tomulo::Simulation* simulation = nullptr;
            CameraMode cameraMode = CameraMode::ThirdPerson;
            bool followCameraPlaced = false;
            float followDistance = 7.0f;
            std::string baseTitle;
            // Server entity id -> id of the object mirroring it in our scene.
            std::map<uint32_t, uint32_t> netObjects;
            // The boats players are rowing (Net::EntityState::Boat), drawn under them: the hull of its kind and its oars that
            // sweep while it moves (the stroke's phase; a longship's six as its crew pulls), a sloop's sail turned for the wind
            // (sailTurn, degrees about the mast from straight aft), by player id.
            struct BoatView {
                uint32_t hull = 0;
                // What is built on a ship sailed (shipPieceLists), drawn on it.
                std::vector<uint32_t> pieces;
                std::vector<uint32_t> oars;
                uint32_t sail = 0;
                std::vector<uint32_t> sails;
                uint8_t kind = 0;
                float stroke = 0.0f;
                float sailTurn = 0.0f;
                glm::dvec3 last = glm::dvec3(0.0);
                // The wind pennant at the masthead of a sloop or a ship: streaming the way the wind blows (its yaw,
                // degrees, coming round to it smoothly), and its flutter.
                uint32_t pennant = 0;
                float pennantYaw = 0.0f;
                bool pennantSet = false;
            };
            std::map<uint32_t, BoatView> boatViews;
            // What is built on each ship sailed, by its helmsman's id (Net::ShipPiecesMessage), and taking it in (the pieces
            // drawn on it again).
            std::map<uint32_t, std::vector<Net::ShipPiecesMessage::Piece>> shipPieceLists;
            void applyShipPieces(const Net::ShipPiecesMessage& message);
            double boatClock = 0.0;
            void updateBoats();
            // The tool in our own hand (third person), at this frame's hand.
            void updateHeldTool();
            // The player rowing a boat whose middle is within reach of us, with a passenger's seat free (0: none).
            uint32_t rowedBoatNear();
            // Our own boat as the server moves it (World::rowBoat): its speed under oars (boatRowSpeed, with the crew the
            // snapshot says pull), its sail's (boatSailSpeed), and the wind now (World::wind of the clock and the storm we were told).
            float ownBoatRowSpeed() const;
            float ownBoatSailSpeed() const;
            glm::vec2 windNow() const;
            // The wind told last while sailing (World::windFrom and windStrength) and when (glfw seconds), to tell of it again
            // when it changes (not more often than every half a minute).
            std::string toldWind;
            double toldWindAt = -1.0e9;
            // The kind of boat of the rower nearest us (sitting in their boat as a passenger), Rowboat for none near.
            Tomulo::World::BoatKind passengerBoatKind();
            // Which boat we sit in as a passenger, of what kind, and on which of its seats (World::boatSeat: the one nearest us); and
            // the rower of it alone (0: none).
            bool passengerSeat(uint32_t& rower, Tomulo::World::BoatKind& kind, int& seat);
            uint32_t passengerRower();
            // E aboard a ship: over onto another boat alongside with a place free, else to the next free place on ours. False when we
            // are on no ship (E gets us off as from any boat).
            bool shipPassengerUse();
            // E at a place of a ship (World::boatSeat: a cannon, a place on its deck; or its wheel): the one nearest the aim, of a
            // ship sailing within reach (ours, or one to board), there (Net::ShipPlaceMessage). False when we aim at no place
            // or at our own (E does what it did). mooredShipPlaceUse: of a moored ship aimed at (its placed object), false for
            // its wheel (E takes it as at any boat).
            bool shipPlaceUse();
            bool mooredShipPlaceUse(uint32_t piece);
            // A ship's helmsman (id; the boat heading yaw) at one of its cannons instead of the wheel (World::packHelm): from where
            // the snapshots have them (the boat's own point, Server::boatOrigin) to that place, where they are (drawn, looking out,
            // aimed at and struck there; nothing at the wheel).
            glm::vec3 helmShift(uint32_t id, float yaw);
            // The hulls of the other boats about our own (at: where we row it from), that it runs into as the server has it
            // (Server::boatHullsNear): the others' boats where we see them, and those lying moored.
            std::vector<Tomulo::World::BoatHull> boatHullsNear(const glm::dvec3& at) const;
            // A boat aimed at is in reach for E when where the aim meets it is (along the water), not its middle.
            bool boatInReach(const glm::dvec3& feet, const glm::dvec3& point) const;
            // At a ship's cannon: firing it where the view aims (Net::CannonRequestMessage), when it has reloaded (cannonReadyAt,
            // glfw seconds) and we carry shot; and what the server says of a hull we are aboard or struck.
            void fireCannon(const glm::vec3& aim);
            double cannonReadyAt = 0.0;
            // A cannon is aimed as a bow is drawn: held (cannonAimStart, glfw seconds; negative: not aiming) the view zooms in,
            // the mouse turns it (the crosshair in the middle), and dots show the ball's flight from the muzzle to where it
            // lands (showBowArc); let go, it fires (updateCannon). mannedCannon: whether we are at one (a gunner, or our ship's
            // helmsman gone to one), with its side (World::boatCannon), the ship's heading and the muzzle. cannonAimAt: the way
            // the ball goes from there toward what the view's ray meets, the cannon turned and tipped no further than it goes.
            double cannonAimStart = -1.0;
            bool mannedCannon(int& side, float& yaw, glm::dvec3& muzzle);
            void updateCannon(bool leftPressed, int side, float yaw, const glm::dvec3& muzzle);
            glm::vec3 cannonAimAt(const glm::dvec3& origin, const glm::vec3& direction, int side, float yaw, const glm::dvec3& muzzle);
            float cannonLoaded() const;
            void applyHull(const Net::HullMessage& message);
            double demoTime = 0.0;

            // Client-side prediction of our own player: the inputs the server has not confirmed
            // yet, the predicted transform (pure simulation state) and the visual correction offset.
            bool predicting = false;
            Tomulo::Transform predicted;
            float predictedVerticalSpeed = 0.0f;
            bool predictedCrouched = false;
            // Destroying items: the stack asked about (kind and count) and until when a second Delete (or X) confirms it.
            Tomulo::Terrain::ItemKind destroyKind = 0;
            uint32_t destroyCount = 0;
            double destroyUntil = 0.0;
            std::string destroyText;
            double destroyTextUntil = 0.0;
            // Sculpting (Game/sculpt.hpp): the block over each sculpting table, by the table's object id, with the mesh drawn for it.
            struct SculptView {
                Tomulo::Sculpt::Block block;
                Tomulo::Sculpt::State state;
                // How far it has spun (degrees), while it spins, and how far a statue has swung open (0 to Building::StatueSwing).
                float spin = 0.0f;
                float swing = 0.0f;
                // How high (metres) it is bobbing now (Sculpt::AlwaysBob), 0 while still.
                float bob = 0.0f;
                uint32_t sceneId = 0;
                Tomulo::Model* model = nullptr;
                bool dirty = true;
                // Counts the changes the server sent (the brush preview is built again after one).
                uint32_t revision = 0;
            };
            std::map<uint32_t, SculptView> sculpts;
            // When the chisel may strike again while a button is held, and what it adds: the last material stack picked on
            // the hotbar (0: what the bag holds most of).
            double chiselReadyTime = 0.0;
            uint8_t sculptMaterial = 0;
            // The chisel's brush (size, shape, mirroring) and what the left button does with it (Sculpt::Tool): kept in the
            // options file.
            Tomulo::Sculpt::Brush chiselBrush;
            uint8_t chiselTool = Tomulo::Sculpt::ToolAdd;
            // The tables (object ids) of our last strokes, newest last, as the server keeps them to undo (Sculpt::UndoDepth).
            std::deque<uint32_t> chiselStrokes;
            void rememberStroke(uint32_t table);
            // The cells the next stroke changes, drawn over the block in the ghost's colours (green adding, red carving,
            // the target's painting or smoothing); its mesh is built again only when its key (the aim, the brush, the
            // block's cells) changes.
            uint32_t brushPreviewId = 0;
            Tomulo::Model* brushPreviewModel = nullptr;
            std::string brushPreviewKey;
            // How many cells it changes (for the chisel's panel), and whether it is shown this frame (updateInteraction hides
            // it first thing, updateChisel shows it again).
            int brushPreviewCells = 0;
            bool brushPreviewShown = false;
            // The stroke would carve a standing statue's last cell away (and the statue with it).
            bool brushPreviewEmpties = false;
            // A statue standing in the world (not a sculpting table's block).
            bool standingStatue(uint32_t id) const;
            // Our Sculpting level lets the chisel shape statues where they stand.
            bool freeChisel() const;
            // The sculptures we carry that can be put down (not their blueprints).
            int carriedSculptures() const;
            // Without changes: the mesh already built for key, placed on the table again.
            void showBrushPreview(uint32_t table, const std::vector<Tomulo::Sculpt::Change>* changes, const std::string& key, const char* material);
            // The same over a block that is not there yet (a sculpture started on the ground), its frame and turn given.
            void showBrushPreview(const Tomulo::Sculpt::Frame& frame, const glm::vec3& rotation, const std::vector<Tomulo::Sculpt::Change>* changes,
                                  const std::string& key, const char* material);
            // Where a sculpture would be started on the ground under the crosshair (Sculpt::FreeChiselLevel): the new
            // statue's place and turn, and the cell on its block's floor the first stroke starts from. valid: it can stand
            // there.
            struct GroundSpot {
                bool found = false;
                bool valid = false;
                glm::dvec3 position = glm::dvec3(0.0);
                glm::vec3 rotation = glm::vec3(0.0f);
                Tomulo::Sculpt::Frame frame;
                int cell = -1;
            };
            GroundSpot groundSpot(const glm::dvec3& origin, const glm::vec3& direction);
            // A sculpture started on the ground waits for its statue to arrive (ObjectAdded, ours) to keep the stroke for
            // undo; until this time.
            double groundStrokeUntil = 0.0;
            // The chisel aims at ground a sculpture can be started on (for its panel).
            bool chiselGround = false;
            void hideBrushPreview();
            // What the left button does now with the chisel at this aim: the stroke's action and the cells it changes.
            Tomulo::Sculpt::Action chiselAction(bool carving) const;
            // The chisel's panel at the right of the view while the chisel is in the hand (what it does, its brush, its
            // material and the keys), with a square of the material's colour.
            uint32_t chiselHudPanelId = 0;
            std::vector<uint32_t> chiselHudGlyphIds;
            // At a sloop's or a ship's helm: where the wind is from the bow, how well the sails draw and which way to steer.
            uint32_t sailHudPanelId = 0;
            std::vector<uint32_t> sailHudGlyphIds;
            void updateSailHud(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight, float halfWidth);
            uint32_t chiselSwatchId = 0;
            void updateChiselHud(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth,
                                 float halfHeight, float halfWidth);
            // Tab with the chisel: its window, worked with the mouse. Tool, shape, size and mirroring, the material from
            // what we carry, and for the table aimed at when it opened: its sculpture's two behaviours, filling, clearing
            // and lifting it off.
            bool chiselOpen = false;
            uint32_t chiselWindowTable = 0;
            uint32_t chiselWindowPanelId = 0;
            std::vector<uint32_t> chiselWindowGlyphIds;
            // Bars behind the choice under the mouse and the ones chosen.
            uint32_t chiselHoverId = 0;
            std::vector<uint32_t> chiselMarkIds;
            void updateChiselWindow(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight);
            void openChiselWindow(bool open);
            // Clearing a whole block takes a second press (or click) within a moment, at the same table: true when this one
            // clears (the request is sent), false when it only asked.
            bool clearBlockPressed(uint32_t table);
            // The block's other actions at a table (0: says to aim at one): filled with the material (whole layers, as many as
            // we carry), our last stroke there undone, its sculpture lifted off to carry, a behaviour slot (0, 1) set.
            void fillBlock(uint32_t table);
            void undoStroke(uint32_t table);
            void liftSculpture(uint32_t table);
            void setBehaviour(uint32_t table, int slot, uint8_t behaviour);
            void applySculpt(const Net::SculptMessage& message);
            // Someone sitting on a statue that spins or bobs is drawn going round and up and down with it (both are only
            // drawn, so the server does not move them): the body's drawn feet and yaw, moved as the statue under them is.
            void rideStatue(glm::dvec3& feet, float& yaw) const;
            // Builds the meshes of changed blocks and keeps them on their tables; drops the ones whose table is gone.
            void updateSculpts(double frameSeconds);
            // The chisel in the hand: aims at the nearest block within reach, adds (left button) or carves (X or Delete).
            void updateChisel(const glm::dvec3& origin, const glm::vec3& direction, bool leftPressed, bool carvePressed);
            uint8_t chiselMaterial() const;
            // The nearest sculpting table's block under the crosshair within reach (0 if none), and the cell hit (and the
            // empty one before it), as Sculpt::raycast gives them.
            uint32_t sculptAimed(const glm::dvec3& origin, const glm::vec3& direction, int& filled, int& empty, bool statuesToo = false);
            // How many sculptures we carry (the server says), to put down as statues with L.
            uint16_t carriedStatues = 0;
            // Our pose when we last looked (Building::SeatPose), to say how to get up when we sit or lie down.
            uint8_t shownPose = 0;
            // In first person on a statue that spins: how far round it had us at the last frame (rideStatue), so the view
            // turns with it; seatSpinKnown false when we were not on one.
            float seatSpinYaw = 0.0f;
            bool seatSpinKnown = false;
            // While the server holds us on a seat there is nothing to predict: the body is where it says.
            void holdOnSeat(Tomulo::GameObject& object);
            // The shove a hit gave us (the server's word, in every snapshot), fading.
            glm::vec3 predictedPush = glm::vec3(0.0f);
            // Where the other players are (interpolated), for the collision with them in the prediction.
            std::vector<glm::dvec3> remotePositions();
            glm::vec3 correctionOffset = glm::vec3(0.0f);
            std::deque<PendingInput> pendingInputs;
            PredictionStats predictionSecond;
            PredictionStats predictionTotal;
            // How often others had to be held still for lack of a newer snapshot (see NetClient).
            uint32_t interpolationSamplesSecond = 0;
            uint32_t interpolationHoldsSecond = 0;
            uint64_t interpolationSamplesTotal = 0;
            uint64_t interpolationHoldsTotal = 0;

            // Objects placed at runtime: a mirror of the server's.
            Tomulo::Building::PlacedObjects placed;
            // The terrain: the server's, plus our own digs shown right away (predicted) until the server confirms
            // or rejects them.
            Tomulo::Terrain::Field terrain;
            // Threads that make the generated ground of the chunks an area's edits go into (Field::setParallelRunner), with
            // the frame's own: a town's area brings tens of chunks, each 32768 voxels to make.
            std::unique_ptr<Tomulo::Workers> terrainWorkers;
            Tomulo::TerrainView* terrainView = nullptr;
            Tomulo::DigEffects* digEffects = nullptr;
            // The chickens of the world, and when the hint about looting one was last shown (glfw seconds).
            Tomulo::ChickenView* chickenView = nullptr;
            // Over every living animal near the camera: its name and level, and its health as a bar with the hit points on it
            // (a player's whole health is 100). Glyph and bar object ids, by animal id; the text they show now.
            struct MobLabel {
                std::vector<uint32_t> name;
                std::vector<uint32_t> hp;
                std::vector<uint32_t> bar;
                std::string nameText;
                std::string hpText;
            };
            std::unordered_map<uint32_t, MobLabel> mobLabels;
            // Over ships (updateMobLabels): one sailing by its helmsman's id, one moored by its placed object's (with bit 32).
            std::unordered_map<uint64_t, MobLabel> shipLabels;
            std::vector<uint32_t> mooredShipsNear;
            double mooredShipsAt = 0.0;
            // The ships lying moored about the camera (their placed objects' ids; looked for again twice a second).
            const std::vector<uint32_t>& mooredShips();
            // Tells the renderer where the holds of the ships near are (Renderer::setShipHolds): no water drawn in them.
            void updateShipHolds();
            // Hit numbers (Net::HitSplatMessage): the hit points a blow, an arrow or a spell took fly off the one struck in an
            // arc, to one side and the next to the other, marked by what struck (a blade's slash, an arrow's chevron, a
            // spell's motes in its gem's colour; a plain 0 for a hit that took nothing), and are gone after a moment.
            struct Splat {
                glm::dvec3 position = glm::dvec3(0.0);
                uint16_t amount = 0;
                uint8_t kind = 0;
                float age = 0.0f;
                // The side it flies off to: -1 or 1.
                float side = 1.0f;
                // How far it is drawn toward the camera from where it was struck: a big body (the bosses, a whale) would hide one
                // at its middle.
                float pull = 0.0f;
                // The mark's pieces: their place (times the number's height, from its middle), size, turn (degrees) and spin
                // (degrees a second, about the number's middle).
                struct Piece {
                    uint32_t id = 0;
                    glm::vec2 at{0.0f};
                    glm::vec2 size{1.0f};
                    float angle = 0.0f;
                    float orbit = 0.0f;
                    int layer = 0;
                };
                std::vector<Piece> mark;
                std::vector<uint32_t> digits;
            };
            std::vector<Splat> splats;
            uint32_t splatCount = 0;
            void addSplat(const Net::HitSplatMessage& message);
            void updateSplats(float deltaTime);
            void updateMobLabels();
            void removeMobLabel(MobLabel& label);
            // Fish, lily pads and reeds in the water around us (only for the eyes).
            Tomulo::WaterLife* waterLife = nullptr;
            double lootHintTime = -100.0;
            double lastSlumpCrumb = 0.0;
            struct PendingTerrainEdit {
                uint32_t requestId = 0;
                uint8_t action = 0;
                Tomulo::Terrain::Tool tool = Tomulo::Terrain::Tool::Shovel;
                uint8_t material = 0;
                uint8_t dumpTenths = Tomulo::Terrain::DefaultDumpTenths;
                glm::dvec3 point = glm::dvec3(0.0);
                glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
                Tomulo::Terrain::Edit edit;
                double sentAt = 0.0;
            };
            std::deque<PendingTerrainEdit> pendingTerrain;
            // Material we carry: the server's numbers (pending digs are added on top for the display).
            Tomulo::Terrain::Inventory inventory;
            // Our experience in every skill (Game/skills.hpp), as the server last told us (right after Welcome, and
            // again whenever one changes). skillsKnown: whether we have heard that skill's starting xp yet (so the
            // first word of it, on joining, never shows as a level up).
            Tomulo::Skills::Experience skills;
            std::array<bool, Tomulo::Skills::Count> skillsKnown{};
            // glfwGetTime() when a held shovel or pickaxe digs again; a click during the wait is
            // kept and done then.
            double toolReadyTime = 0.0;
            // The leveller: the height it flattens toward, locked when the left button went down on the ground.
            float levelLock = 0.0f;
            bool toolQueued = false;
            bool toolQueuedPut = false;
            // A short message above the hotbar (and in the window title), e.g. why a tool did
            // nothing or what the server refused; glfwGetTime() until it shows.
            std::string hudMessage;
            double hudMessageUntil = 0.0;
            std::vector<uint32_t> glyphIds;
            std::vector<uint32_t> bagGlyphIds;
            // Health and breath, drawn as filled GUI bars (not text): health always, breath only while short of full.
            std::vector<uint32_t> healthBarIds;
            std::vector<uint32_t> breathBarIds;
            std::vector<uint32_t> manaBarIds;
            float breath = 1.0f;
            float health = 1.0f;
            // For Sorcery's spells (Game/sorcery.hpp), as the server last said.
            float mana = 1.0f;
            // The Hitpoints level, as the server last said (health is a share of what it gives: Skills::maxHitpoints).
            int maxHitpoints = Tomulo::Skills::StartingHitpoints;
            // The hit points health is, for what the game says (shown ten times OSRS's: Skills::HitpointScale).
            std::string hitpointsText() const {
                const int whole = Tomulo::Skills::maxHitpoints(maxHitpoints);
                return std::to_string(static_cast<int>(std::ceil(health * static_cast<float>(whole) - 0.01f))) + "/" + std::to_string(whole) + " HP";
            }
            // Chat (Enter opens the line, Enter sends, Esc cancels): what the players near us said, oldest first, with the
            // glfwGetTime() they fade at, the line being typed, and the glyphs of the lines (bottom left corner).
            struct ChatLine {
                std::string text;
                double until = 0.0;
                // The player who said it (empty: the server, a skill, the boss).
                std::string speaker;
                // The font it is drawn in (its colour): null for the plain one; a private message's (/msg) is its own.
                const char* font = nullptr;
            };
            // Where each chat line was drawn last frame (in normalized device coordinates, y up) and who said it, for a click on it.
            struct ChatRowArea {
                float left = 0.0f, right = 0.0f, top = 0.0f, bottom = 0.0f;
                std::string speaker;
            };
            std::vector<ChatRowArea> chatRowAreas;
            // Reporting a player (the server's /report, Server/servermoderation.cpp): with the chat line open, a click on a player or
            // on a line they said opens a menu of their name with REPORT, then the reasons. reportStep 0 is the menu, 1 the reasons.
            bool reportOpen = false;
            std::string reportName;
            int reportStep = 0;
            int reportSelected = 0;
            int reportHovered = -1;
            uint32_t reportPanelId = 0;
            std::vector<uint32_t> reportGlyphIds;
            void clickToReport();
            void openReport(const std::string& name);
            void handleReportKeys();
            void chooseReport(int row);
            void updateReportPanel(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight);
            std::deque<ChatLine> chatLines;
            bool chatOpen = false;
            std::string chatInput;
            // The animal E with a wooden tag was pressed at: the chat line's /tag names it (Game/breeding.hpp).
            uint32_t tagTarget = 0;
            std::vector<std::vector<uint32_t>> chatLineGlyphIds;
            std::vector<uint32_t> chatInputGlyphIds;
            // Position readout in the top right corner.
            std::vector<uint32_t> coordGlyphIds;
            // Frames per second, top left corner (the options menu's Show FPS). Updated once a second,
            // from the same frame count the --stats console printout uses (see printStats).
            std::vector<uint32_t> fpsGlyphIds;
            bool showFps = false;
            // CHECK FOR UPDATES on the CREDITS page (hiili-options.txt "updateCheck"), the check itself, and whether the game has said
            // what it found (once, in the chat).
            bool updateCheckOn = true;
            Tomulo::Net::UpdateCheck updateCheck;
            bool updateTold = false;
            void startUpdateCheck();
            double displayFps = 0.0;
            // The options' MAX FPS: frames a second at most, 0 for no limit, -1 (the default) the display's refresh rate.
            int fpsLimit = -1;
            Tomulo::FramePacer framePacer;
            // The display's refresh rate (Hz, 0 unknown) and when it was last asked (glfwGetTime).
            double displayHz = 0.0;
            double displayHzAsked = -1.0e9;
            // The frame rate run() holds to now (0: none): fpsLimit, the display's rate for -1 (none with vsync on: it
            // holds to that already).
            double frameRateLimit();
            // The boss's name and state (text) and its health (a GUI bar) while it is awake near us (over the hotbar's lines).
            std::vector<uint32_t> bossGlyphIds;
            std::vector<uint32_t> bossBarIds;
            // The material right click and G put down (Tab changes it): soil, clay or rock.
            uint8_t selectedMaterial = Tomulo::Terrain::Soil;
            // Radius of a G dump pile in tenths of a meter (Z smaller, C larger).
            uint8_t dumpTenths = Tomulo::Terrain::DefaultDumpTenths;
            // Frame behind the selected carried-material counter.
            // The animated body of a player (parts follow the player object, see updateRigs).
            struct PlayerRig {
                // Head, torso, left arm, right arm, left leg, right leg, then the left and right forearm and the left and right
                // shin, then the left and right foot (turning at the ankle). Those six are made when the body first comes near (Application::PlayerFarMeshAt): far off the limbs are
                // one piece each, which is what lets a crowd cost what it did.
                Tomulo::GameObject* parts[12] = {};
                // The armour over each part (Combat: from the snapshots), whether there is any on it, and what was worn when
                // the plates were made.
                Tomulo::GameObject* armour[12] = {};
                bool armourShown[12] = {};
                int armourWorn = -1;
                bool armourFar = false;
                // A hand closed round what it holds (the forearm's model): left, right. What the right hand's tool is turned to
                // in a strike (Client/strikes.hpp), and a skill shown (Combat::Skill, -1 none) and for how long.
                bool grips[2] = {};
                float toolAngle = 0.0f;
                int skill = -1;
                float skillAge = 0.0f;
                // The ring (on the left hand) and the necklace (round the neck) worn (Jewellery::pack, from the snapshots),
                // null when none, and what was worn when they were made.
                Tomulo::GameObject* jewellery[2] = {};
                int jewelleryWorn = -1;
                // The look the parts were made for (Appearance::code, with "~" for the far meshes), the head's apart (it can
                // differ under a helmet), and whether the far meshes are on.
                std::string lookCode;
                std::string headCode;
                bool farMesh = false;
                // The name above the head of other players, one quad per character.
                std::vector<Tomulo::GameObject*> nameGlyphs;
                // The combat level the name was made with (-1: none yet; 0: not told), to make it again when it changes.
                int nameLevel = -1;
                glm::dvec3 lastPosition = glm::dvec3(0.0);
                bool hasLast = false;
                // The tool in the hand of another player.
                uint32_t heldToolId = 0;
                // The shield on the left arm (any player's, ours too).
                uint32_t shieldId = 0;
                // Seconds since this (other) player started a swing of its tool, and a whirlwind's spin.
                float swingAge = 10.0f;
                float spinAge = 10.0f;
                float phase = 0.0f;
                float speed = 0.0f;
                // Seconds in the air (0 on the ground), the fastest fall of this jump, and a timer
                // for the crouch after landing hard.
                float airTime = 0.0f;
                float fallSpeed = 0.0f;
                float landTimer = 0.0f;
                // Smoothed vertical speed.
                float climb = 0.0f;
                float time = 0.0f;
                // Swimming: how far into the swimming pose (0 standing, 1 lying in the water) and the stroke.
                float swim = 0.0f;
                float swimPhase = 0.0f;
                float swimMove = 0.0f;
                // On a ladder or a rope (World::climbing): how far into the climbing pose, and the hands and feet going up it.
                float ladder = 0.0f;
                float ladderPhase = 0.0f;
                // Wet (in water to the knees) last frame, and the time to the next splash while swimming.
                bool wasWet = false;
                float splashTimer = 0.0f;
                // On a seat: the pose now (Building::SeatPose, from the snapshots) and how far into sitting and lying (0 to 1).
                uint8_t pose = 0;
                float sit = 0.0f;
                float lie = 0.0f;
                // 0 on foot to 1 on horseback (World::ride): the rider sits astride high up, the legs down the flanks.
                float ride = 0.0f;
                // A roll, a leap or a slide: the one it is in, which it last began and how long ago, how far the body is in a leap's pose
                // (0 to 1) and how far it turned from its yaw toward where the move takes it (degrees).
                uint8_t quick = 0;
                uint8_t quickKind = 0;
                float quickAge = 10.0f;
                float leapWeight = 0.0f;
                float quickTurn = 0.0f;
                // On fire (standing in lava): 1 while in it, dying down for a second after stepping out.
                float burn = 0.0f;
                // Pouring water from a bucket (the server's edits say so): until when, where the stream lands, how far the
                // bucket is tipped (0 to 1), and the low point of its rim this frame, where the water leaves it.
                double pourUntil = 0.0;
                glm::dvec3 pourTo = glm::dvec3(0.0);
                float pourTip = 0.0f;
                glm::dvec3 bucketLip = glm::dvec3(0.0);
                bool bucketLipValid = false;
            };
            std::unordered_map<uint32_t, PlayerRig> rigs;
            // When steam last hissed (water boiling on lava keeps sending edits: one hiss a moment is enough).
            double lastHiss = 0.0;
            // The animals ridden this frame, under their riders as updateRigs drew them (ChickenView::updateRidden).
            std::vector<Tomulo::ChickenView::Ridden> riddenThisFrame;
            // What we rode in the last snapshot we told about (World::packMount), for the message on getting on.
            uint8_t shownMount = 0;
            // Where our right hand is this frame (third person only), for the tool it holds.
            // The strike our own body is in (Strikes::Style, -1 none) and how far through (updateRigs), for the arm in first person.
            int ownStrikeStyle = -1;
            float ownStrikeThrough = 0.0f;
            glm::dvec3 ownHandWorld = glm::dvec3(0.0);
            // How far our chest is turned against our hips (degrees, updateRigs), for the tool in the hand.
            float ownTwist = 0.0f;
            // How far our upper body leans (degrees, forward negative) and whether it is drawn in first person (updateRigs): the
            // eyes go with the neck and tip forward over the chest looking down (updatePlayerCamera).
            float ownLean = 0.0f;
            bool ownBodyShown = false;
            // How far back our body is drawn in first person where the head would be out past the body's edge (meters, world,
            // updatePlayerCamera).
            glm::vec3 ownBodyBack = glm::vec3(0.0f);
            // How far our body is turned head over heels (degrees, updateRigs), for the tool in the hand, and how far a roll has
            // taken the eyes down (meters, first person).
            float ownTumble = 0.0f;
            float ownRollEye = 0.0f;
            bool ownHandValid = false;
            // Which way our body faces this frame (degrees around Y).
            float ownYaw = 0.0f;
            void updateRigs(double frameSeconds);
            // The sky dome around the camera.
            uint32_t skyId = 0;
            // The carried counters blink while the bag is full and we try to dig.
            double counterBlinkUntil = 0.0;
            // Dig feel: camera shake, tool swing, held tool, aim marker, HUD counters.
            double shakeAge = 10.0;
            float shakeStrength = 0.0f;
            double swingAge = 10.0;
            uint32_t heldToolId = 0;
            // First person: our right arm and what it holds, low on the right of the view. They are "hud:" objects, drawn
            // after the depth buffer is cleared, so they never cut into a wall or the ground. The selected hotbar icon
            // (updateHud) says what the hand holds when it is not a tool.
            uint32_t handArmId = 0;
            uint32_t handItemId = 0;
            // The shield in first person: strapped on the left forearm, or raised in front of the view.
            uint32_t handShieldId = 0;
            // The left arm in first person (the same model as the right one, mirrored in place): bare and at ease, or
            // carrying the shield; handShieldRaise eases between the two (0 strapped, 1 raised).
            uint32_t handLeftArmId = 0;
            // The closed fists, apart from the arms: right, left (they turn round what they hold, Primitives::firstPersonFist).
            uint32_t handFistId = 0;
            uint32_t handLeftFistId = 0;
            float handShieldRaise = 0.0f;
            std::string handIconModel;
            std::string handIconMaterial;
            glm::vec3 handIconScale = glm::vec3(1.0f);
            glm::dvec3 handLastPosition = glm::dvec3(0.0);
            float handWalk = 0.0f;
            double handBobPhase = 0.0;
            uint32_t markerId = 0;
            // Fishing (Game/fishing.hpp): 0 nothing out, 1 cast (the float flies, the server has not answered yet), 2 the
            // float lies on the water (a fish bites at fishBiteAt, glfwGetTime seconds; it may nibble before), 3 struck at
            // the bite (waiting for the server), 4 the fight (Fishing::Fight), 5 landed (waiting for the server).
            int fishState = 0;
            int fightKind = 0;
            // The fight: how tight the line is (1 snaps), how far the fish is reeled in (1 landed), whether it is making a
            // run and for how much longer, and how long the line has been slack.
            float fightTension = 0.0f;
            float fightProgress = 0.0f;
            bool fightRun = false;
            float fightRunLeft = 0.0f;
            float fightSlack = 0.0f;
            double fishLastTime = 0.0;
            // The reel turning (radians, while the button is held in the fight), and the fight's gauges on the HUD.
            float reelPhase = 0.0f;
            bool fightReeling = false;
            std::vector<uint32_t> meterIds;
            void updateFishMeters(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float slotSize);
            // One flat-coloured rectangle of a HUD bar (layoutHudBar): hex colour "RRGGBB", centre and size in
            // metres along right/up from the bar's centre, and a layer (later layers drawn nearer the eye, on top).
            struct HudBarPiece {
                std::string colour;
                glm::vec2 middle;
                glm::vec2 size;
                float layer = 0.0f;
            };
            // Lays out a GUI bar (frame, track, coloured fill - whatever pieces are passed) as a pool of flat quads,
            // growing the pool as needed and hiding the rest. Used for health, breath, boss health and the bow draw.
            void layoutHudBar(std::vector<uint32_t>& ids, const std::vector<HudBarPiece>& pieces, const glm::vec3& center,
                               const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, const char* debugName);
            // The bow's draw strength, under the crosshair while drawing.
            std::vector<uint32_t> drawBarIds;
            double nibbleAt = 1.0e18;
            uint32_t fishRandom = 1;
            float fishUnit();
            glm::dvec3 fishBobber = glm::dvec3(0.0);
            glm::dvec3 fishFrom = glm::dvec3(0.0);
            glm::dvec3 fishFloat = glm::dvec3(0.0);
            double fishCastTime = 0.0;
            double fishBiteAt = 1.0e18;
            double fishReadyTime = 0.0;
            bool fishBiteShown = false;
            uint32_t bobberId = 0;
            std::vector<uint32_t> fishLineIds;
            // The tip of the rod in our hand (world), where the line starts.
            glm::dvec3 rodTip = glm::dvec3(0.0);
            bool rodTipValid = false;
            // Our bucket's stream: until when it runs (each pour keeps it going), where it lands, how far the bucket is
            // tipped (0 to 1), and the low point of its rim this frame (updateHeldTool, or updateHands in first person).
            double pourUntil = 0.0;
            glm::dvec3 pourTo = glm::dvec3(0.0);
            float pourTip = 0.0f;
            glm::dvec3 bucketLip = glm::dvec3(0.0);
            bool bucketLipValid = false;
            // The streams pouring from buckets, ours and other players': chains of strands from the rim to the ground.
            std::vector<uint32_t> pourStreamIds;
            void updatePourStreams();
            void castOrReel(const glm::dvec3& origin, const glm::vec3& direction);
            void reelIn(bool tellServer);
            void updateFishing();
            // Wild herb plants (Game/herbplants.hpp): shown near the camera, picked with a left click.
            void updateHerbPlants();
            bool herbPlantAimed(const glm::dvec3& origin, const glm::vec3& direction, int32_t& cellX, int32_t& cellZ);
            glm::dvec3 herbPlantSpot(int32_t cellX, int32_t cellZ) const;
            struct HerbPlantView {
                uint32_t id = 0;
                int herb = 0;
                bool picked = false;
                glm::dvec3 position = glm::dvec3(0.0);
            };
            // By Plants::keyOf their cell: the plants shown, and the picked ones (glfwGetTime when they grow back).
            std::map<uint64_t, HerbPlantView> herbPlants;
            std::map<uint64_t, double> herbPickedUntil;
            glm::dvec3 herbScanCenter = glm::dvec3(1.0e9);
            bool herbPlantsDirty = true;
            double herbScanAt = 0.0;
            // Farming (Game/farming.hpp): the seeds planted about (as the server tells, Net::FarmMessage), by Trees::keyOf
            // their spot, drawn as small sprouts that get bigger as they grow; and the growth stage of each tree grown from a
            // seed (its meshes are built again when it changes, like the trees that come up after a fall).
            struct FarmSeedView {
                int seed = 0;
                int32_t xMm = 0;
                int32_t zMm = 0;
                float water = 0.0f;
                // glfwGetTime when it grows, -1 while it waits for water.
                double readyAt = -1.0;
                uint32_t id = 0;
            };
            std::map<uint64_t, FarmSeedView> farmSeeds;
            std::map<uint64_t, int> plantedTreeStages;
            double farmScanAt = 0.0;
            void applyFarm(const Tomulo::Net::FarmMessage& message);
            void updateFarmSeeds();
            void removeFarmSeed(uint64_t key);
            // The seed selected on the hotbar (its item kind), 0 for none. A left click on soil within reach plants it.
            Tomulo::Terrain::ItemKind heldSeed() const;
            // The cut gem or staff held on the hotbar (its item kind, 0 for none), its own spell (its gem's bolt) and the spell
            // a left click casts with it (Game/sorcery.hpp; -1 for none: a gem its own bolt, a staff the one chosen in the
            // spell book) toward where the view aims (castHeld), at most every Sorcery::CastSeconds (castReadyTime). A cast
            // from a gem uses that gem up, one from a staff does not.
            Tomulo::Terrain::ItemKind heldFocus() const;
            int heldGem() const;
            int heldSpell() const;
            void castHeld(const glm::dvec3& origin, const glm::vec3& direction);
            double castReadyTime = 0.0;
            // When each spell can be cast again (its cooldown, from the server's word that we cast it: a SpellEffect).
            std::array<double, Tomulo::Sorcery::SpellCount> spellReadyAt{};
            // The last spell we asked to cast and when: an effect the server starts for it (a ward) is told as the spell's.
            int castingSpell = -1;
            double castingAt = -1.0e9;
            // The spell book (G): every spell by level, clicked to choose the one a staff casts (bookSpell, -1: the staff's
            // own bolt). Drawn as a panel of text like the skills panel, a row a spell (updateSpellbook).
            bool spellbookOpen = false;
            int bookSpell = -1;
            uint32_t spellbookPanelId = 0;
            std::vector<uint32_t> spellbookGlyphIds;
            // Behind the row under the mouse, and behind the row chosen.
            uint32_t spellbookHoverId = 0;
            uint32_t spellbookChosenId = 0;
            void updateSpellbook(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight);
            void openSpellbook(bool open);
            // A spell seen near (Net::SpellEffectMessage): its flash, its sound, and for our own cast its cooldown.
            void applySpellEffect(const Net::SpellEffectMessage& message);
            // A flash of a spell, as its look has it (SpellLooks in application.cpp): motes of its gem flying out where it
            // burst, along the ground, round the caster, up a teleport's column or along a leap of lightning, and its light,
            // flames and frost; gone after life seconds.
            struct SpellFlash {
                int spell = 0;
                // SpellLooks::Flash; a teleport's arrival (its column comes down).
                int style = 0;
                bool arrive = false;
                glm::dvec3 position{0.0};
                // Where a leap or a teleport came from; under a burst, the ground its flames stand on.
                glm::dvec3 from{0.0};
                float radius = 1.0f;
                float age = 0.0f;
                float life = 0.7f;
                // Frost puffs owed (fractions carry over), and the first key of its flames (DigEffects::flames).
                float due = 0.0f;
                uint32_t key = 0;
                // A meteor has come down (its stone falls first).
                bool landed = false;
                std::vector<uint32_t> motes;
            };
            std::vector<SpellFlash> spellFlashes;
            uint32_t nextFlashKey = 0;
            // The ones a fire spell struck burn (each tick of the burn keeps the flames going), the ones a frost spell
            // struck give off frost while chilled, following them as they move; by their id.
            struct SpellMark {
                bool fire = false;
                double until = 0.0;
                float due = 0.0f;
                glm::dvec3 last{0.0};
            };
            std::map<uint32_t, SpellMark> spellMarks;
            void updateSpellFlashes(float deltaTime);
            void plantHeld(const glm::dvec3& origin, const glm::vec3& direction);
            void applyFish(const Tomulo::Net::FishMessage& message);
            // The small box where a tool aims (green within reach and where it works, red otherwise).
            Tomulo::GameObject* aimMarker();
            void showAimMarker(const glm::dvec3& point, bool valid, bool inReach);
            bool inventoryOpen = false;
            // The menu (Esc): resume, character, wallet, sound, options, credits, quit.
            // Page 0 is the menu, page 1 the character, pages 2-6 the Kaspa wallet, 7-8 its land parcels, 9 the options, 13 the credits,
            // 14-16 the friends, 17 the controls.
            bool menuOpen = false;
            int menuPage = 0;
            int menuRow = 0;
            // The FRIENDS page of the menu (applicationfriends.cpp): page 14 the friends list with a field to add one by name,
            // 15 a friend chosen from it (SEND MESSAGE puts "/msg name " on the chat line), 16 the players we blocked. The lists
            // are the server's (Net::FriendsMessage); the buttons send /friend, /block and /unblock.
            Net::FriendsMessage friendsList;
            bool friendsKnown = false;
            // The name typed on page 14 (to add) or 16 (to block), the friend chosen (page 15), the first row shown, and whether
            // menu letters were coloured (online friends): put back to the plain font when another page shows.
            std::string friendTyped;
            std::string friendChosen;
            int friendScroll = 0;
            bool menuGlyphsTinted = false;
            void updateFriendsMenu();
            // The CONTROLS page of the menu (page 17, applicationcontrols.cpp): every action of Keys with its two keys. A key
            // clicked waits for the next key or mouse button pressed and binds it (Esc: as it was); a right click empties it.
            // Keys that clash are in red, and what they clash with is said under the list. Every change is saved to
            // hiili-keys.txt (KeysFile); RESET puts the defaults back.
            int controlsScroll = 0;
            // The action and slot waiting for a key (-1: none), and the line under the list (what the last change did; Clash: it
            // made two actions share a key).
            int controlsAction = -1;
            int controlsSlot = 0;
            std::string controlsNote;
            bool controlsNoteClash = false;
            void updateControlsMenu();
            // Opens the chat line with this already typed.
            void openChatWith(const std::string& text);
            Tomulo::Appearance::Look menuLook;
            uint32_t menuPanelId = 0;
            std::vector<uint32_t> menuQuadIds;
            std::vector<uint32_t> menuGlyphIds;
            void createMenu();
            // Esc opens and closes it (and closes the inventory first, or steps back a page).
            void handleMenuKeys();
            void updateMenu();
            // Graphics (menu page 9) and display (page 10) options. Click a setting to cycle it; every
            // click re-saves hiili-options.txt.
            void updateOptionsMenu();
            // Applied as soon as the objects they need exist: loadOptions (called right after the renderer
            // is constructed) sets everything renderer-owned directly, but the terrain view doesn't exist
            // yet, so render distance waits here for createScene to apply it once it does.
            void loadOptions();
            void saveOptions();
            // Video recording (the menu's RECORD VIDEO, Client/videorecorder.hpp), into recordings/ in the working directory.
            // It pauses while the menu is open, so the menu never shows in the video. The HUD is in the video, unless the
            // display options' HUD IN VIDEO is off: then the video has no HUD (nor the inventory and other windows) while the
            // screen still does.
            // applicationrecording.cpp.
            Tomulo::VideoRecorder videoRecorder;
            bool hudInVideo = true;
            // Seconds recorded (pauses don't count), and how many of the video's frames have been asked of the renderer.
            double recordSeconds = 0.0;
            uint64_t recordFramesAsked = 0;
            // Frames still left out after a pause: the frame a menu closes on still shows it.
            int recordHoldFrames = 0;
            // The game's sound for the video (Audio::setCapture), waiting to be written in step with the picture's clock.
            std::vector<int16_t> recordAudio;
            void writeRecordedAudio(bool last);
            bool recordPaused = false;
            // A buffer passed back and forth between the renderer and the recorder (Renderer::takeCapturedFrame).
            std::vector<uint8_t> recordPixels;
            // The raid autopilot (/autoraid, Client/autoraid.cpp): for an admin's showcase video it plays the nearest dungeon
            // raid with the keys and the mouse the player would use (held for them, CameraController::setSyntheticKey), so the
            // server judges everything as usual. Any real key or button stops it.
            struct AutoRaid {
                enum class Stage { Off, Asking, Travel, Settle, Rooms, Lair, Boss, Chest, Done };
                Stage stage = Stage::Off;
                bool record = false;
                // Which dungeon: the nearest of either kind (0), a solo dungeon (1) or a raid (2); and whether it is solo.
                int kind = 0;
                bool solo = false;
                bool recordingOurs = false;
                double stageStart = 0.0;
                double runStart = 0.0;
                double waitUntil = 0.0;
                bool timeoutLogged = false;
                std::vector<Tomulo::Terrain::DungeonRoom> rooms;
                Tomulo::RaidPath::RoomGraph graph;
                std::vector<size_t> order;
                size_t roomAt = 0;
                double roomStart = 0.0;
                glm::dvec2 boxLow = glm::dvec2(0.0), boxHigh = glm::dvec2(0.0);
                float top = 0.0f;
                size_t lair = 0;
                // The room last stood in (the route goes on from there, room by room: RaidPath::roomRoute).
                int room = -1;
                // The way being walked, and to where.
                std::vector<glm::dvec3> path;
                size_t pathAt = 0;
                glm::dvec3 goal = glm::dvec3(0.0);
                float goalRadius = 1.0f;
                bool hasPath = false;
                int failures = 0;
                double planAt = 0.0;
                // Squares where the body got stuck: the next ways keep off them (for this goal).
                std::unordered_set<uint64_t> avoid;
                // Getting loose: until when, and which way (back, then to a side, jumping).
                double unstickUntil = 0.0;
                int unstickSide = 1;
                uint32_t target = 0;
                double targetStart = 0.0;
                glm::dvec3 lastSpot = glm::dvec3(0.0);
                double lastMoved = 0.0;
                double eatUntil = 0.0;
                double eatNext = 0.0;
                double lastLog = 0.0;
                uint32_t chest = 0;
                double chestOpened = 0.0;
                float savedFollow = 0.0f;
                int savedCamera = -1;
                // Last time it did something (walked, struck, ate): idle for long, it moves on (never just stands).
                double busyAt = 0.0;
                // A way not found: not again for a moment (a failed search is the slowest kind).
                double planFailedAt = -100.0;
                // Placed boxes counted: all, or only walls (the lair's gates), when a way past the furnishings is not found.
                bool onlyWalls = false;
                std::unordered_map<uint32_t, double> skipUntil;
                // Placed boxes near the dungeon that stand in the way: middle, and half size x, y, z and yaw (degrees).
                std::vector<std::pair<glm::dvec3, glm::vec4>> obstacles;
                std::vector<bool> obstacleIsWall;
                // A way being searched for on a worker thread (the game does not wait for it): its result, and the goal and
                // time of the last that found none.
                struct Plan {
                    bool ok = false;
                    bool onlyWalls = false;
                    int expanded = 0;
                    double took = 0.0;
                    glm::dvec3 from = glm::dvec3(0.0);
                    glm::dvec3 goal = glm::dvec3(0.0);
                    float radius = 0.0f;
                    std::vector<glm::dvec3> path;
                };
                std::future<Plan> planJob;
                // Walking the way (RaidPath::walk): the movement it asks for this frame (readPlayerInput takes it as is: the
                // movement follows the way whatever the camera, which only eases after it).
                RaidPath::Walker walker;
                bool moveActive = false;
                uint8_t moveButtons = 0;
                float moveYaw = 0.0f;
                bool planBusy = false;
                glm::dvec3 failedGoal = glm::dvec3(1.0e9);
                // Died (the server's vitals say so; the health shown is full again at once, at the respawn).
                bool died = false;
                // Potions: when the fighting boosts run out (they are drunk again then), and the next drink allowed.
                double boostUntil = 0.0;
                double stoneskinUntil = 0.0;
                double drinkNext = 0.0;
                double foodLogged = -100.0;
                double retreatUntil = 0.0;
                // Frame times since the last report (for autoraid.log): frames, their sum, the worst, and those over 50 ms.
                int frames = 0;
                double frameSum = 0.0;
                double frameWorst = 0.0;
                int frameSlow = 0;
                uint64_t droppedSeen = 0;
            };
            AutoRaid autoRaid;
            void startAutoRaid(bool record, int kind = 0);
            void stopAutoRaid(const std::string& why, bool finished = false);
            void autoRaidGranted();
            void updateAutoRaid(double frameSeconds);
            void autoRaidStage(AutoRaid::Stage stage, const std::string& log);
            bool autoRaidPlan(const glm::dvec3& goal, float radius, int maxExpanded = 20000);
            void autoRaidLog(const std::string& line);
            bool autoRaidWalk(double frameSeconds);
            void autoRaidFace(const glm::dvec3& point, double frameSeconds, bool fromBody = false);
            bool autoRaidHold(Tomulo::Terrain::ItemKind kind, size_t slot);
            void autoRaidObstacles(const glm::dvec3& around, double reach);
            bool autoRaidBlocked(double x, float y, double z) const;
            void startRecording();
            // reason: why it stopped by itself, for the message (empty: the player stopped it).
            void stopRecording(const std::string& reason = std::string());
            // Quitting while recording: stops it and waits until the file is complete.
            void finishRecording();
            // Each frame before drawing: pauses, asks the renderer for this frame's picture when the video needs one, and
            // tells when a stopped recording's file is finished.
            void updateRecording(double frameSeconds);
            // Each frame after drawing: hands the pictures the GPU has finished to the recorder.
            void collectRecordedFrames();
            // "1:05" for the window title and the menu.
            std::string recordingClock() const;
            int pendingRenderDistanceChunks = -1;
            // The terrain detail option (TerrainView::setDetailRings) as loaded, until the terrain view is made.
            int pendingDetailFull = -1;
            int pendingDetailHalf = -1;
            // The grass options, and what they come to in the renderer and the terrain view.
            bool grassOn = true;
            int grassDistanceLevel = 1;
            void applyGrass();
            // The monitor's actual video modes (Renderer::getSupportedResolutions), cached the first time
            // the display options page asks for it: picking one of these is what makes a fullscreen
            // resolution change actually take effect, rather than silently keeping the current mode.
            std::vector<std::pair<int, int>> resolutionOptions;
            // The player's own Kaspa wallet. Keys stay in this process.
            KasWallet kasWallet;
            int walletField = 0;
            std::string walletPassword;
            std::string walletPassword2;
            std::string walletWords;
            std::string walletTo;
            std::string walletAmount;
            std::string walletStatus;
            bool walletStatusError = false;
            // How the send page answers SEND: 0 nothing yet, 1 sending, 2 sent, 3 refused; walletSendAt is when it changed.
            int walletSendState = 0;
            double walletSendAt = 0.0;
            std::string walletSendNote;
            double walletBackspaceHeld = 0.0;
            double walletBackspaceNext = 0.0;
            double walletNextRefresh = 0.0;
            // A balance refresh started by the timer. A failure of that one stays off the toast.
            bool walletQuietRefresh = false;
            std::vector<uint32_t> kasGlyphIds;
            void updateWalletMenu();
            void walletTick();
            void wipeWalletEntry();
            void noteWallet(const std::string& text, bool error, bool toast);
            // Land parcels (Game/parcels.hpp, applicationparcels.cpp): what the server sells and where the parcels are, the
            // wallet's PARCELS pages (7: the sizes and the parcels we own, 8: confirming a purchase), buying (link the wallet,
            // invoice, claim the signed payment, then the wallet sends it), the walls, and refusing what the server would refuse.
            enum class ParcelStep { Idle, Invoice, Claim, Sending, Watching };
            Tomulo::Parcels::Map parcelMap;
            Net::ParcelOfferMessage parcelOffer;
            bool parcelOfferKnown = false;
            std::vector<Net::OwnedParcel> ownedParcels;
            // The wallet address the server has linked to us, and link attempts for the current offer.
            std::string parcelLinked;
            std::string parcelLinkAddress;
            int parcelLinkTries = 0;
            bool parcelLinkWaiting = false;
            // The size being confirmed on page 8, the price we agreed to and where a purchase is.
            int parcelChoice = -1;
            // The date of birth being typed in the wallet (an older account without one: Net::WalletNeedsBirth), digits.
            std::string walletBirth;
            uint64_t parcelAgreedPrice = 0;
            ParcelStep parcelStep = ParcelStep::Idle;
            uint32_t parcelInvoiceId = 0;
            double parcelStepSince = 0.0;
            std::string parcelStatus;
            bool parcelStatusError = false;
            // The parcel we stand in (for the "Entering" message).
            uint32_t parcelInside = 0;
            // Parcels near enough for a wall at the last rebuild (some of them may need none: inside the owner's other parcels).
            size_t parcelWallsNear = 0;
            struct ParcelWall {
                uint32_t parcel = 0;
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
            };
            std::vector<ParcelWall> parcelWalls;
            uint64_t parcelWallRevision = ~0ull;
            bool parcelWallsDirty = false;
            // Where the ground changed since the walls were last looked at (world x, z: low corner, high corner): the walls
            // whose rings pass by are made again (refreshParcelWalls), not all of them. A wall's ground is the drawn ground,
            // worked out again for each of its posts (some 30 us each), and edits come all the time somewhere.
            std::vector<glm::dvec4> parcelGroundChanged;
            void noteParcelGround(double lowX, double lowZ, double highX, double highZ);
            void refreshParcelWalls();
            // A parcel's wall (false: none of its rim is outside the owner's other parcels).
            bool makeParcelWall(const Tomulo::Parcels::Parcel& parcel, ParcelWall& wall);
            void dropParcelWall(const ParcelWall& wall);
            void handleParcelEvent(const Tomulo::NetClient::WorldEvent& event);
            void parcelWalletEvent(KasWallet::Event event);
            void parcelTick();
            void rebuildParcelWalls();
            // Someone else's parcel at the point (with some reach): says so and returns true.
            bool parcelRefuses(const glm::dvec3& point, float reach = 0.0f);
            // We or the player we strike stand in a parcel (nobody fights there).
            bool parcelPeace(uint32_t target);
            void noteParcel(const std::string& text, bool error, bool toast);
            void buyParcel(int tier);
            void activateParcel(uint32_t id);
            // Adds unused parcel id's area to the own active parcel we stand in or next to (Parcels::extendTarget).
            void extendParcel(uint32_t id);
            // That parcel (null: none near).
            const Tomulo::Parcels::Parcel* parcelToExtend();
            // Trading with another player (the server keeps the state; see Net::TradeStateMessage). The window is open
            // while the trade is; what we offer is kept here too, so clicks show at once.
            struct TradeSlotObjects {
                uint32_t frameId = 0;
                uint32_t iconId = 0;
                std::vector<uint32_t> digitIds;
            };
            bool tradeOpen = false;
            bool tradeShown = false;
            Net::TradeStateMessage tradeState;
            std::map<Tomulo::Terrain::ItemKind, uint32_t> tradeMine;
            std::vector<TradeSlotObjects> tradeSlots;
            uint32_t tradePanelId = 0;
            std::vector<uint32_t> tradeGlyphIds;
            // The player under the cursor within reach of a strike (0 if none), not behind something nearer than `blockedAt`.
            uint32_t playerUnderRay(const glm::dvec3& origin, const glm::vec3& direction, float blockedAt, float reach = Net::MeleeReach);
            double attackReadyTime = 0.0;
            // Kills of every player (the server's word): the more, the redder the name above the head.
            std::map<uint32_t, uint16_t> killCounts;
            // Every other player's combat level (the server's word; none from a server before it), shown by the name.
            std::map<uint32_t, uint8_t> combatLevels;
            // What every other player holds (Items::Kind), and what we last told the server we hold.
            std::map<uint32_t, uint16_t> heldKinds;
            int sentHeldKind = -1;
            double lastSwingAge = 10.0;
            void createTrade();
            void updateTrade();
            // Crafting: E near a crafting table (a placed object, Crafting::TableAsset) opens a window of recipes; clicking a
            // recipe asks the server to make it from the bag. It closes with E or Esc, or when we walk away from the table.
            bool craftOpen = false;
            // The inventory that arrives after a craft is "Crafted", not a torch picked back up.
            bool craftAwaiting = false;
            // What we last asked to eat (Game/cooking.hpp), for the message when the server says we ate it. Holding the right
            // button with cooked food eats one piece: since when (glfwGetTime seconds, -1 when not eating), the last frame it
            // was held, and whether one was eaten in this press (the next takes letting go and pressing again).
            std::string eatenName;
            // Potions on (Game/herblore.hpp, told by the server): glfwGetTime when each ends (0: not on), and the levels it adds.
            std::array<double, Tomulo::Herblore::EffectKinds> potionEndsAt{};
            std::array<int, Tomulo::Herblore::EffectKinds> potionBoosts{};
            double eatStart = -1.0;
            double eatSeen = -1.0;
            bool eatWaitRelease = false;
            // Pieces of meat on campfires, by the player cooking them (Net::CookMessage): the fire, the raw kind, when it went on
            // and when it is done (glfwGetTime seconds), and the object drawn turning over the fire. Ours also counts down.
            struct CookView {
                uint32_t fire = 0;
                Tomulo::Terrain::ItemKind kind = 0;
                double start = 0.0;
                double end = 0.0;
                uint32_t objectId = 0;
            };
            std::map<uint32_t, CookView> cookViews;
            int cookShownSeconds = -1;
            void applyCook(const Net::CookMessage& message);
            void updateCooking();
            void removeCookView(uint32_t cook);
            // Items dropped on the ground (Game/drops.hpp): placed objects "dropped:<kind>", drawn as the item itself turning
            // slowly over the spot (dressDrop, when one comes; updateDrops forgets the ones gone). F picks up the nearest
            // within reach (dropNear), and coming within reach of one says so.
            std::unordered_set<uint32_t> dropIds;
            uint32_t dropHinted = 0;
            void dressDrop(const Tomulo::Building::PlacedObject& object);
            // A placed piece that stands still (not a drop, a boat, a light) and is drawn as the lit pieces are, is fixed in
            // the scene (Scene::setFixed): walks over every object leave it out. Call once its render resources are bound.
            void fixPlaced(const Tomulo::Building::PlacedObject& object);
            // The boxes near a point (World::collidersNear, NearBoxReach), in a buffer the next call refills.
            const std::vector<Tomulo::World::Box>& nearBoxes(const glm::dvec3& at);
            std::vector<Tomulo::World::Box> nearBoxBuffer;
            void updateDrops();
            uint32_t dropNear();
            // What we last asked to pick up and how many of it we had then (the Inventory after says how many came), and
            // until when a drop we asked for is on its way (a second click meanwhile would drop more of the bag's stacks).
            Tomulo::Terrain::ItemKind pickUpKind = 0;
            uint32_t pickUpHad = 0;
            double dropAwaitUntil = 0.0;
            bool craftShown = false;
            uint32_t craftPanelId = 0;
            // What is in the cells of the grid (Crafting::Grid), and the kind of item picked below it to put in them (0: none).
            Tomulo::Crafting::Grid craftGrid{};
            Tomulo::Terrain::ItemKind craftPick = 0;
            std::vector<uint32_t> craftQuadIds;
            std::vector<uint32_t> craftIconIds;
            // Three digits of the count for each slot of what we carry, like the trade window.
            std::vector<uint32_t> craftDigitIds;
            std::vector<uint32_t> craftGlyphIds;
            void createCraft();
            void updateCraft();
            // Network id of the crafting table nearest to our player within Crafting::TableReach, 0 if there is none.
            uint32_t tableNear();
            // Storage chests (Game/storage.hpp): E at a chest opens it, and the inventory shows with the chest's slots above it.
            // The server keeps what is in it and tells us (Storage events) while it is open; clicks ask it to move items.
            bool storageOpen = false;
            uint32_t storageId = 0;
            // What the server last said the open chest holds (storageReceived: it has said something since we opened it).
            Tomulo::Terrain::Inventory storageContents;
            bool storageReceived = false;
            // The chest we aim at within Storage::ChestReach, else the nearest one within it; 0 if there is none.
            uint32_t chestNear();
            void openChest(uint32_t id);
            void closeChest();
            // Doors (Building::isDoor): drawn as the frame plus a leaf object that swings to the open state the server told
            // us (placed.setDoorOpen), in about a quarter of a second. Keyed by the door's network id.
            struct DoorView {
                uint32_t leafId = 0;
                float angle = 0.0f;
                // The leaf stands where it belongs for this frame (scene id) and this open: it is fixed in the scene
                // (Scene::setFixed) and left alone until either changes.
                uint32_t settledFrame = 0;
                bool settledOpen = false;
                uint8_t settledJoin = 0;
            };
            std::map<uint32_t, DoorView> doorViews;
            // placed.getRevision() last time the door list was collected. The swing runs while a leaf moves.
            uint64_t doorRevision = ~uint64_t{0};
            // Every leaf at rest (fixed) as of the last updateDoors, with doorRevision unchanged since.
            bool doorsSettled = false;
            void updateDoors(float deltaTime);
            // Windows (Building::isWindow): the frame is the placed object, the glass a see-through pane object over it
            // (Primitives::windowGlass). Window's network id to the pane's scene id.
            std::map<uint32_t, uint32_t> windowPanes;
            uint64_t windowRevision = ~uint64_t{0};
            void updateWindows();
            // What E works on: the nearest chest, crafting table or door under the crosshair (or the cursor), all alike by
            // their distance along the ray; an open door's swung leaf counts as the door. id is its network id.
            enum class Aimed { Nothing, Chest, Table, Door, Seat, Board, Stall, Campfire, Cloner, Dismantler, Sign };
            Aimed interactAimed(uint32_t& id);
            // The same, worked out (interactAimed keeps it for the rest of the frame while the ray stays: the hotbar keys,
            // the hint line and a click each asked, a raycast over the town each).
            Aimed interactAimedNow(uint32_t& id);
            struct AimedMemo {
                uint64_t frame = ~0ull;
                bool aiming = false;
                glm::dvec3 origin{0.0};
                glm::vec3 direction{0.0f};
                Aimed kind = Aimed::Nothing;
                uint32_t id = 0;
            };
            AimedMemo aimedMemo;
            // Frames drawn so far (what keeps a result for one frame).
            uint64_t frameNumber = 0;
            // Building::raycast over the scene and the ground (the preview left out), its last answer kept for the rest of the
            // frame: the tool's aim and what E works on look along the same ray each frame (a walk over the town each), to
            // different lengths. The nearest hit answers any length; no hit answers a shorter one.
            bool sceneRaycast(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, Tomulo::Building::RayHit& hit);
            struct RayMemo {
                uint64_t frame = ~0ull;
                glm::dvec3 origin{0.0};
                glm::vec3 direction{0.0f};
                uint32_t ignore = 0;
                float maxDistance = 0.0f;
                bool found = false;
                Tomulo::Building::RayHit hit;
            };
            RayMemo rayMemo;
            // How far interactAimed looked last (the camera can be far behind the player): sceneRaycast looks at least as
            // far, so that one is answered by the tool's raycast before it.
            float interactRayLength = 0.0f;
            // B starts, accepts and ends a trade, N turns an invitation down, Enter confirms.
            void handleTradeKeys();
            // Notice boards (Game/notices.hpp): the one we have open, its notices as the server last told, the one chosen,
            // and a notice being written (the kind wanted, from noticeKinds, how many, and how many of the selected hotbar
            // stack it pays). Drawn as a panel of text over the middle of the view (updateNoticeBoard).
            bool noticeOpen = false;
            uint32_t noticeBoardId = 0;
            std::vector<Tomulo::Notices::Notice> boardNotices;
            int noticeSelected = 0;
            bool noticeComposing = false;
            // Typing a note (T): what is typed so far.
            bool noticeTyping = false;
            std::string noticeText;
            void handleNoticeTyping();
            // Where each notice is shown: the trades, then the notes (indices into boardNotices).
            std::vector<size_t> noticeOrder() const;
            size_t composeWant = 0;
            uint32_t composeWantCount = 1;
            uint32_t composePayCount = 1;
            uint32_t noticePanelId = 0;
            std::vector<uint32_t> noticeGlyphIds;
            void openBoard(uint32_t id);
            void closeBoard();
            void handleNoticeKeys();
            // The kind of the selected hotbar stack when it can pay for a notice, 0 otherwise.
            Tomulo::Terrain::ItemKind noticePayKind() const;
            void updateNoticeBoard(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth);
            // Market stalls (Game/market.hpp, applicationmarket.cpp): shown on the notice board's panel, so noticeOpen and
            // noticeBoardId (the stall), noticeSelected and noticeTyping (the price) are in use while stallOpen. What the server
            // last said is on the stall, a new lot being put together (how many of the selected hotbar stack, at what price),
            // whether the buyer is looking at what a purchase will pay, and the address they agreed to pay.
            bool stallOpen = false;
            // Sales we made on a stall wait for the price of KAS, then go to hiili-sales-<player>.csv (applicationsales.cpp).
            struct PendingSale {
                std::string what;
                uint64_t sompi = 0;
                int64_t time = 0;
                double asked = 0.0;
            };
            std::vector<PendingSale> pendingSales;
            size_t salesCovered = 0;
            std::unique_ptr<Tomulo::Prices::Worker> salesPrices;
            void noteSale(const Net::MarketSoldMessage& sold);
            void writeSales(size_t count, double usdPerKas, int64_t rateAt, const char* source);
            void updateSales();
            std::string stallOwner;
            std::string stallPayTo;
            std::vector<Tomulo::Market::Lot> stallLots;
            bool stallComposing = false;
            uint32_t stallCount = 1;
            uint64_t stallPrice = 0;
            bool stallConfirming = false;
            std::string stallAgreedAddress;
            void openStall(uint32_t id);
            void handleStallKeys();
            void handleStallTyping();
            void buyLot(const Tomulo::Market::Lot& lot);
            void stallPanel(std::vector<std::string>& lines, size_t rows) const;
            // Signs (Terrain::PieceSign): E aimed at one (Aimed::Sign, within Building::SignReach) starts writing on it;
            // Enter sends it (Net::SignMessage) and stops, Shift+Enter starts a new line (up to Building::SignTextLines),
            // Escape cancels. Every sign's current text (or, for the one we are writing, what is typed so far) is drawn
            // on its board in the world (updateSigns), not a panel over the view like a notice board's.
            bool signTyping = false;
            uint32_t signTypingId = 0;
            std::string signTypingText;
            void handleSignTyping();
            // The glyphs drawn on each sign's board, by its network id; rebuilt when its text (shown or being typed)
            // changes. Cleared for a sign no longer placed.
            std::map<uint32_t, std::vector<uint32_t>> signGlyphIds;
            std::map<uint32_t, std::string> signShownText;
            void updateSigns();
            // The people (Game/npc.hpp): a wandering trader, a villager. E next to one opens its trades (npcPerson: its animal id;
            // who it is, so the panel and the answers know its deals, are kept with it).
            bool npcOpen = false;
            int npcSelected = 0;
            uint32_t npcPerson = 0;
            uint8_t npcSpecies = 0;
            Tomulo::Npc::Person npcWho;
            // What an elf told us (Net::NpcMessage::Pointed: where, and whether that is Santa or the next elf), and what Santa
            // said of his presents (the panel's last line).
            bool npcPointed = false;
            double npcPointX = 0.0;
            double npcPointZ = 0.0;
            bool npcPointSanta = false;
            std::string npcGiftLine;
            uint32_t npcPanelId = 0;
            std::vector<uint32_t> npcGlyphIds;
            void openPerson(uint32_t id);
            void closeNpc();
            void handleNpcKeys();
            void updateNpcPanel(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth);
            // The people the server tells about (ChickenView::people), drawn as the players are, by their ids. A dead one lies
            // on its side.
            struct PersonFigure {
                uint8_t species = 0;
                Tomulo::Npc::Person person;
                bool live = false;
                // The ten body parts, then an elf's or Santa's hat and Santa's beard (Christmas's: 0 for the others).
                std::array<uint32_t, 12> parts{};
            };
            std::unordered_map<uint32_t, PersonFigure> personFigures;
            std::vector<Tomulo::ChickenView::Figure> peopleThisFrame;
            void updatePeople(double frameSeconds);
            // Santa's sled behind him and his reindeer harnessed to it (Christmas's), drawn by this client alone while his figure
            // is: the sled a scene object (Primitives::santaSled), the reindeer ChickenView's (Ridden, unsaddled, under ids
            // from SantaReindeerIds). Laid out once for where he stands, facing the spawn as he does (Christmas::Map::santaAt).
            static constexpr uint32_t SantaReindeerIds = 0xFFFFFF00u;
            uint32_t santaSledId = 0;
            uint32_t santaCampFor = 0;
            glm::dvec2 santaCampAt = glm::dvec2(0.0);
            glm::dvec3 santaSledAt = glm::dvec3(0.0);
            float santaSledYaw = 0.0f;
            // (Two to a pair: Primitives::SantaSledPairs pairs.)
            std::array<glm::dvec3, 4> reindeerAt{};
            void updateSantaSled();
            // The nearest wanderer to a point (the top right corner's "WANDERER 340 M W"): where we see it, else where its walk
            // has it now (Npc::traderAt; the walks by square, made once). False if none of the squares round it has one.
            std::unordered_map<int64_t, Tomulo::Npc::Route> wandererRoutes;
            bool nearestWanderer(const glm::dvec3& from, glm::dvec2& found);
            // Quests (Game/quests.hpp): ours as the server last told them and the one tracked (the map's waypoint is put on it:
            // waypointQuest), and the quest the open trader offers (questOfferHas false while it is asked for, or it has none).
            // O opens the list of ours (questsOpen): Up and Down choose, Enter tracks, X drops one.
            std::vector<Tomulo::Quests::Quest> quests;
            uint32_t trackedQuest = 0;
            uint32_t waypointQuest = 0;
            // The tracked quest and its place as last put on the waypoint (trackQuestWaypoint).
            uint32_t appliedQuest = 0;
            double appliedQuestX = 0.0;
            double appliedQuestZ = 0.0;
            // The player asked for a quest (tracked one in the list, took one from a wanderer): when it comes back tracked,
            // it takes the waypoint even from one of the player's own.
            bool questTrackAsked = false;
            bool questOfferHas = false;
            Tomulo::Quests::Quest questOffer;
            // How many more times the open wanderer's offer may be skipped now (Quests::Skips).
            int questOfferSkips = 0;
            bool questsOpen = false;
            int questSelected = 0;
            // X on a step of the first steps skips the whole chain: it is pressed twice, the second time before this
            // (glfwGetTime).
            double skipFirstStepsUntil = 0.0;
            uint32_t questPanelId = 0;
            std::vector<uint32_t> questGlyphIds;
            void handleQuestKeys();
            void updateQuestPanel(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth);
            // The waypoint put on the tracked quest's place (or taken off it when none is tracked).
            void trackQuestWaypoint();
            // "1.2 KM NORTHEAST" from us to a place.
            std::string directionTo(double x, double z);
            // A panel of lines of text over the middle of the view (the NPC's, the quests'): made the first time, then kept.
            // (poolRows: letters for that many rows are made, for a panel whose rows change with what it says; the rows past
            // rows are hidden.)
            void layoutTextPanel(uint32_t& panelId, std::vector<uint32_t>& glyphIds, const std::string& name, const std::vector<std::string>& lines, size_t columns, size_t rows,
                                 const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, size_t poolRows = 0);
            // A closed panel of text (the notice board, the skills, the spell book, the NPC's, the quests', a report): true when
            // it is not shown, after hiding its panel, letters and the rest (extra) the first frame it is not. Its caller then
            // lays nothing out: a closed panel's thousands of letters were hidden one by one every frame.
            bool panelStaysHidden(uint32_t panelId, const std::vector<uint32_t>& glyphIds, const std::vector<uint32_t>& extra, bool shown);
            // The panels whose letters are all hidden now.
            std::unordered_set<uint32_t> hiddenPanels;
            // A village near: told once where the nearest lies, and when one is come to.
            bool townWasNear = false;
            bool townHinted = false;
            void updateTowns();
            // U opens and closes the skills panel: our level and xp in every skill (Game/skills.hpp), drawn as a panel
            // of text over the middle of the view, like a notice board's (updateSkillsPanel).
            bool skillsOpen = false;
            // The melee combat style (Combat::Style): H changes it; what a landed melee hit trains (sent with every attack).
            uint8_t combatStyle = 0;
            uint32_t skillsPanelId = 0;
            std::vector<uint32_t> skillsGlyphIds;
            // The skill guide (click a skill in the panel): which skill (-1: the panel), how far down it is scrolled, the wheel
            // turned since the last frame, and the row bars (hover on the panel; unlocked or locked in the guide).
            int skillGuide = -1;
            int skillGuideScroll = 0;
            double skillGuideWheel = 0.0;
            std::vector<uint32_t> skillsBarIds;
            void updateSkillsPanel(const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, const glm::vec3& front, float glyphWidth, float halfHeight);
            void applyTradeState(const Net::TradeStateMessage& state);
            struct InventorySlotObjects {
                uint32_t frameId = 0;
                uint32_t iconId = 0;
                std::vector<uint32_t> digitIds;
            };
            std::vector<InventorySlotObjects> inventorySlots;
            // The chest's panel, slots and title (shown with the inventory while a chest is open).
            uint32_t chestPanelId = 0;
            std::vector<InventorySlotObjects> chestSlots;
            // The armour slots beside the bag (helmet, chestplate, leggings, boots: Combat::Piece; then the shield's, and the
            // ring's and the necklace's: Jewellery::RingSlot, NecklaceSlot), and their panels (the jewellery's beside).
            std::vector<InventorySlotObjects> armourSlots;
            uint32_t armourPanelId = 0;
            uint32_t jewelleryPanelId = 0;
            std::vector<uint32_t> chestGlyphIds;
            uint32_t inventoryPanelId = 0;
            std::vector<uint32_t> inventoryGlyphIds;
            // What each slot of the inventory holds, and the stack picked up with the mouse (like in Minecraft). The counts
            // of materials follow what the server says we carry (syncBag); tools can be moved between the bag and the hotbar.
            struct BagCell {
                // 0 empty, 1 tool (tool = item id; the bucket), 2 material (material), 3 wood,
                // 4 loot, 5 a tool item (shovel, pickaxe or axe), 6 the one crafting table,
                // 7 a crafted wood piece (material = Terrain::woodPieceItem), 8 a sculpture (material = Terrain::StatueItemBase + its place).
                uint8_t type = 0;
                std::string tool;
                // The item kind.
                Tomulo::Terrain::ItemKind material = 0;
                uint32_t count = 0;
                // Where a sculpture's cell is (Net::StatueInfoMessage source): 0 our bag, 1 the open chest.
                uint8_t source = 0;
            };
            std::vector<BagCell> bagCells;
            // Stacks in hotbar slots (material, wood, loot, a tool or the crafting table). The slot's tool is then the empty hand.
            std::vector<BagCell> barCells;
            // The server told us what we carry (the layout is loaded then), and the layout changed since it was saved.
            bool inventoryReceived = false;
            bool bagDirty = false;
            // The bag file already had a place for the tools or the crafting table, so a new character's layout is not applied.
            bool bagHadGear = false;
            bool wasInventoryOpen = false;
            void loadBag();
            // A new character: the crafting table, shovel, pickaxe and axe go on hotbar slots 2, 6, 7 and 8 when those are empty hands.
            void layStarterBar();
            // The material of the stack selected on the hotbar (what right click and G put down), 0 if the slot is not one.
            uint8_t placingMaterial() const;
            // What a right click with the bucket in hand pours: lava when we carry some (it needs an iron bucket; useTerrainTool
            // says so), else water, 0 when the bucket is empty.
            uint8_t bucketContents() const;
            // What the selected slot places as an object: a placeable item, or a stack of torches, crates or pillars. Null for none.
            const Tomulo::Building::Asset* placeableAsset(const Tomulo::Items::Item& item) const;
            // The item the selected slot acts as: a tool stack or the crafting table on the hotbar, otherwise the slot's tool.
            const Tomulo::Items::Item& heldItem() const;
            // Melee weapons (Game/combat.hpp): the one selected on the hotbar (Net::meleeWeapon of its kind and material; the
            // copper sword's when there is none), F1 to F4 (useSkills), and what the server says was used (applySkill):
            // glfwGetTime seconds when each skill is ready again, and the guard.
            uint8_t heldWeapon() const;
            // The bow on the hotbar slot in use (its item kind; 0 for none), and the name of its model drawn this far (in
            // BowDrawSteps).
            Tomulo::Terrain::ItemKind heldBow() const;
            std::string heldBowModel(int step) const;
            // The tier of the fishing rod on the hotbar slot in use (Fishing::rodTier), -1 for none.
            int heldRod() const;
            // The cooked food selected on the hotbar (its item kind), 0 for none. Holding the right button eats (eatHeld sends one).
            Tomulo::Terrain::ItemKind heldFood() const;
            void eatHeld();
            // The raw meat or fish selected on the hotbar (its item kind), 0 for none. A left click on a campfire puts one on it (cookAt).
            Tomulo::Terrain::ItemKind heldRaw() const;
            // The log (Terrain::woodItem) selected on the hotbar, 0 for none. A left click on a stove burns one into charcoal (cookAt).
            Tomulo::Terrain::ItemKind heldLog() const;
            void cookAt(uint32_t fire);
            // Fire (Game/fire.hpp): the flames as the server tells them, burnt grass (until when, by Fire::squareKey) and what
            // draws them. Changes to the burnt ground go to the terrain together, once a second
            // at most: each one means building the ground and the grass of its columns again.
            Tomulo::Fire::Flames fireFlames;
            Tomulo::FireView* fireView = nullptr;
            std::unordered_map<uint64_t, double> burntGround;
            std::vector<uint64_t> burntChanged;
            // The clock burntGround's times are on: faster in the rain, as the server's (Fire::RainHeal). And the stage last
            // given to the terrain, for those with ash on them.
            double healClock = 0.0;
            std::unordered_set<uint64_t> burntAsh;
            // The flames on trees, and when each tree goes black.
            std::unordered_map<uint32_t, double> treesCharring;
            double burntShared = 0.0;
            double burntSwept = 0.0;
            void applyFire(const Net::FireMessage& message);
            void updateFire(float deltaTime);
            void forgetFire();
            // The held torch, when one is selected on the hotbar. Crouched, a left click sets alight what it aims at.
            bool heldTorch() const;
            bool torchHintShown = false;
            // Left button down with the bucket: it was aimed at the ground, so this hold pours (not scoops).
            bool bucketPours = false;
            // A left click with the torch, crouched.
            void lightWithTorch(const glm::dvec3& origin, const glm::vec3& direction);
            // Water from the bucket at the flame the ray meets, if it is nearer than the ground it would otherwise land on. True
            // if it was thrown.
            bool douseAimed(const glm::dvec3& origin, const glm::vec3& direction, const Tomulo::Building::RayHit* hit);
            void useSkills();
            void applySkill(const Net::SkillMessage& message);
            double skillReadyAt[Tomulo::Combat::SkillCount] = {0.0, 0.0, 0.0, 0.0};
            double guardShownUntil = 0.0;
            // Archery (Game/combat.hpp's): the bow held is drawn while the left button is down (bowDrawStart, glfwGetTime
            // seconds; negative: not drawing) and looses an arrow when it comes up (updateBow). bowDraw: how far it is drawn
            // now (0 to 1). The arrows about (from the server's Arrow messages, and our own shots until the server's comes):
            // flown here the same way, drawn, stuck where they landed.
            void updateBow(const glm::dvec3& origin, const glm::vec3& direction, bool aiming, bool leftPressed, bool overHotbar);
            float bowDraw() const;
            // Where an arrow loosed now would go: from the eye toward what the view's ray (the cursor, or the middle of the
            // screen while looking around) meets. While drawing, the view zooms in (updateBowZoom) and dots show the arrow's
            // flight, the marker where it lands (showBowArc).
            bool bowAim(const glm::dvec3& origin, const glm::vec3& direction, glm::dvec3& eye, glm::vec3& aim);
            // (cannon: a cannon ball's flight from the muzzle, eye, instead: World::stepCannonBall, and it lands on the water too.)
            void showBowArc(bool show, const glm::dvec3& eye = glm::dvec3(0.0), const glm::vec3& aim = glm::vec3(1.0f, 0.0f, 0.0f), float draw = 0.0f, bool cannon = false);
            void updateBowZoom(float deltaTime);
            std::vector<uint32_t> bowArcIds;
            // A cross in the middle of the screen while looking around with a bow in hand (the aim is there then).
            uint32_t crosshairIds[2] = {0, 0};
            float bowZoom = 0.0f;
            // 0 to 1: how far the third-person camera has moved in over the right shoulder for a drawn bow.
            float bowShoulder = 0.0f;
            // The feel of speed: how fast our body is going (meters a second, eased, from where it was a frame ago), which
            // widens the view and brings up the air rushing past (Audio::setRush). A jump of place (a teleport, a respawn) is
            // not speed.
            float rushSpeed = 0.0f;
            glm::dvec3 rushFrom = glm::dvec3(0.0);
            bool rushKnown = false;
            // Something to cheer (a level gained, a kill): the fanfare, gold sparks round us (DigEffects::sparkle) and the view
            // swelling for a moment. strength 1 is a level.
            // banner: written large across the upper middle of the screen for three seconds, over a gold rule ("MINING
            // LEVEL 12"); none when empty.
            void celebrate(float strength, const std::string& banner = std::string());
            float cheerAge = 10.0f;
            float cheerStrength = 0.0f;
            std::string bannerText;
            double bannerAt = -100.0;
            std::vector<uint32_t> bannerGlyphIds;
            std::vector<uint32_t> bannerRuleIds;
            // Nearly dead: red closes in from the edges of the screen, beating with the heart (Audio::setPulse).
            std::vector<uint32_t> dangerIds;
            // The options menu's field of view: updateBowZoom narrows it from here while a bow is drawn.
            float baseFov = 60.0f;
            void applyArrow(const Net::ArrowMessage& message);
            void updateArrows(float deltaTime);
            double bowDrawStart = -1.0;
            // A shield worn and Q (or the middle mouse button) held: it is up (PlayerInput::Block; Game/combat.hpp's shields).
            bool wantsBlock();
            bool shieldUp = false;
            struct ShownArrow {
                uint32_t shooter = 0;
                // A spell's bolt: its Sorcery::SpellId + 1 (0: an arrow). It flies straight and shows as the gem it looks like
                // (Sorcery::Spell::colour), glowing.
                uint8_t spell = 0;
                glm::dvec3 position{0.0};
                glm::vec3 velocity{1.0f, 0.0f, 0.0f};
                bool flying = true;
                float age = 0.0f;
                uint32_t objectId = 0;
                // A spell's trail owed (frost puffs; fractions carry over).
                float trailDue = 0.0f;
            };
            std::map<uint32_t, ShownArrow> shownArrows;
            // Our own shots shown before the server's Arrow message for them arrives (keys from OwnArrowBase on).
            uint32_t nextOwnArrow = 0;
            // Pieces the player has of what an asset costs besides wood (true if there are enough).
            bool hasLootFor(const Tomulo::Building::Asset& asset) const;
            void saveBag() const;
            BagCell heldCell;
            uint32_t heldIconId = 0;
            std::vector<uint32_t> heldDigitIds;
            // Where the hotbar slots are this frame (camera space plane), for the mouse.
            std::vector<glm::vec3> hudSlotCenters;
            float hudSlotSize = 0.0f;
            float hudDistance = 0.2f;
            void syncBag(const Tomulo::Terrain::Inventory& carrying);
            struct TerrainStats {
                uint64_t localEdits = 0;
                uint64_t confirmed = 0;
                uint64_t rejected = 0;
                // Edits from the server: ours, other players', slumping, late join sync.
                uint64_t editsReceived = 0;
                uint64_t bytesReceived = 0;
                uint64_t ownEditBytes = 0;
                uint64_t slumpEdits = 0;
                double confirmMsSum = 0.0;
                double confirmMsMax = 0.0;
                void add(const TerrainStats& other);
            };
            TerrainStats terrainSecond;
            TerrainStats terrainTotal;
            // Building is part of normal play: the selected hotbar item decides what the mouse does.
            Tomulo::Items::Hotbar hotbar;
            // Rotation of what you place, degrees: x = pitch (T), y = yaw (R), z = roll (Y).
            glm::vec3 placeRotation = glm::vec3(0.0f);
            uint32_t ghostSceneId = 0;
            bool ghostValid = false;
            glm::dvec3 ghostPosition = glm::dvec3(0.0);
            // Placed object aimed at with an item that removes (network id) and its own material.
            uint32_t hoveredId = 0;
            uint32_t hoveredSceneId = 0;
            Tomulo::Material* hoveredMaterial = nullptr;
            // Hotbar drawn as small item models in front of the camera, one per slot.
            struct HudSlot {
                uint32_t frameId = 0;
                uint32_t iconId = 0;
                // Model scale that fits the item into a 1 unit slot.
                glm::vec3 iconScale = glm::vec3(1.0f);
                // The count when the slot holds a stack of material.
                std::vector<uint32_t> digitIds;
            };
            std::vector<HudSlot> hudSlots;
            double hudTime = 0.0;

            // Builds the world (see World::build in src/Game/world.cpp) and the terrain, and binds
            // render resources.
            void createScene();
            // Looks up the model and material of every object that only has their names.
            void bindRenderResources();
            void bindRenderResources(Tomulo::GameObject& object);
            // Model for a name: "primitive:player", "primitive:hud_quad", "primitive:digit_N",
            // "primitive:glyph_N" (HUD font),
            // "primitive:hand", "primitive:shovel", "primitive:pickaxe", "primitive:axe" or an OBJ
            // file path.
            Tomulo::Model* resolveModel(const std::string& name);
            void cleanup();
            // Network part of a frame: world edits, reconciliation, remote players.
            void updateNetwork(double frameSeconds);
            void processWorldEvents();
            // World events not applied yet: areas wait here for the next frame once a frame has spent AreaFrameBudget
            // seconds on them (processWorldEvents).
            std::deque<Tomulo::NetClient::WorldEvent> pendingWorldEvents;
            static constexpr double AreaFrameBudget = 0.008;
            void syncNetObjects();
            void removeNetObjects();
            Tomulo::GameObject* ownPlayerObject();
            // The sculpting table (or statue) the chisel aims at this frame, 0 for none: for the chisel's line on the HUD.
            uint32_t chiselTable = 0;
            // The clear key asks twice: the table its first press was at, and until when (glfwGetTime) a second clears it.
            uint32_t clearArmTable = 0;
            double clearArmUntil = 0.0;
            // E at a cloning machine: shows what the sculpture or blueprint on the hotbar takes, and asks the server.
            void useCloner(uint32_t machine);
            // E at a dismantler: shows what the item on the hotbar would come apart into, and asks the server.
            void useDismantler(uint32_t machine);
            // The item kind in the selected hotbar slot (0 for none, or a tool without an item kind).
            Tomulo::Terrain::ItemKind selectedKind() const;
            void updateChickens(double frameSeconds);
            // One simulation step of our player: read and send the input, predict the result.
            void predictStep(float deltaTime);
            // Compares the server's state for our player with the prediction and replays the
            // inputs it has not applied yet.
            void reconcile();
            // Whether the animal the player rides flies (World::ride's flying; Chickens::mountFlies).
            bool mountFlying(Tomulo::World::Mount mount) const;
            Tomulo::PlayerInput readPlayerInput();
            // A roll, a leap or a slide (Left Alt; Ctrl + Space with a movement key; Ctrl while sprinting) on our own feet: the move under
            // way (PlayerInput::moves), the keys and yaw it keeps, its inputs so far, the time till the next may begin, how long a press
            // in the air still waits for the ground and for which, whether a leap has still to take off, whether Space and Ctrl were
            // down. quickMoveInput starts and ends it and writes it into each input.
            struct QuickMove {
                uint8_t kind = 0;
                uint8_t keys = 0;
                float yaw = 0.0f;
                int steps = 0;
                float cooldown = 0.0f;
                float waiting = 0.0f;
                uint8_t waitingKind = 0;
                bool takeOff = false;
                bool spaceWas = false;
                bool crouchWas = false;
            };
            QuickMove quickMove;
            void quickMoveInput(Tomulo::PlayerInput& input, float deltaTime, bool canStart);
            void updatePlayerCamera();
            // Hotbar keys: 1-9 / wheel select, R rotates; Ctrl + wheel zooms the camera.
            void handleHotbarKeys();
            void handleChatKeys();
            void addChatLine(const std::string& text, const std::string& speaker = std::string(), const char* font = nullptr);
            // Preview, place and remove with the selected item, every frame alongside everything else.
            void updateInteraction();
            // Uses the selected item on what the ray hits (left = primary, right = secondary use).
            void useItem(const glm::dvec3& origin, const glm::vec3& direction, bool secondary);
            void requestPlace(const std::string& asset, const glm::dvec3& position, const glm::vec3& rotation);
            void requestRemove(uint32_t id);
            void setHovered(uint32_t sceneId);
            void hideGhost();
            // Ray from the camera through the mouse cursor (the screen middle while looking around).
            bool aimRay(glm::dvec3& origin, glm::vec3& direction);
            // Ray from the camera through a window position in pixels.
            bool rayThrough(double x, double y, glm::dvec3& origin, glm::vec3& direction);
            void createHud();
            // ---- The world map (M; Game/worldmap.hpp, applicationmap.cpp): tiles from the server drawn as one mesh of
            // coloured vertices over the screen, the player, dungeons, villages, own parcels and a waypoint on it. The
            // waypoint shows in the world as a beacon and on the HUD as its distance and which way to turn. ----
            struct MapTileData {
                std::vector<uint16_t> pixels;
                std::array<uint8_t, 32> explored{};
                bool fog = false;
            };
            bool mapOpen = false;
            double mapCenterX = 0.0;
            double mapCenterZ = 0.0;
            // Meters from the middle of the screen to its top edge.
            double mapHalf = 1500.0;
            std::unordered_map<uint64_t, MapTileData> mapTileCache;
            std::unordered_map<uint64_t, double> mapAsked;
            // Our tagged animals (Net::MapPets): asked for when the map opens and every few seconds while it is open.
            std::vector<Net::MapPet> mapPets;
            double mapPetsAskedAt = -1.0e9;
            uint32_t mapObjectId = 0;
            Tomulo::Model* mapModel = nullptr;
            double mapBuiltAt = -1.0e9;
            bool mapDirty = true;
            std::vector<uint32_t> mapGlyphIds;
            std::vector<uint32_t> waypointGlyphIds;
            bool mapDragging = false;
            bool mapDragMoved = false;
            float mapDragX = 0.0f;
            float mapDragY = 0.0f;
            double mapDragCenterX = 0.0;
            double mapDragCenterZ = 0.0;
            bool waypointOn = false;
            double waypointX = 0.0;
            double waypointZ = 0.0;
            uint32_t waypointBeaconId = 0;
            // Dungeon cells and village cells looked at for the map (found: the entrance or the plot).
            std::unordered_map<uint64_t, std::pair<bool, glm::dvec2>> mapDungeons;
            // Which of them are solo dungeons (green on the map; raids red).
            std::unordered_set<uint64_t> mapSoloDungeons;
            std::unordered_map<uint64_t, std::pair<bool, glm::dvec2>> mapTowns;
            void createWorldMap();
            void handleMapKeys();
            void updateWorldMap();
            void updateWaypointHud();
            // Smoke over the craters of the volcanoes within 40 km (the three nearest): puffs that rise from the lava lake,
            // swell and drift off with the wind, a column a kilometer and more tall. Unlit and past the fog (like the waypoint's
            // beacon), and drawn at most 850 m away, shrunk to look the same from there, so it shows from far off.
            struct SmokePlume {
                double x = 0.0, z = 0.0;
                float base = 0.0f, height = 0.0f;
                std::vector<uint32_t> puffIds;
            };
            std::vector<SmokePlume> smokePlumes;
            Tomulo::Model* smokeModels[4] = {nullptr, nullptr, nullptr, nullptr};
            double smokeLookedX = 1.0e18, smokeLookedZ = 1.0e18;
            void updateVolcanoSmoke();
            // The rain's shelter map around the camera (Renderer::setRainShelter): for each cell of the box the drops fall in
            // (shader.vert), the top of what keeps the rain off it: the ground, or the ground over it within 40 m of the
            // camera (a cave), or a placed piece (a roof, a floor above). Made again when the camera crosses a cell, or every
            // half second (things are built and dug).
            void updateRainShelter(const glm::dvec3& eye);
            glm::dvec2 shelterCorner = glm::dvec2(1.0e9);
            double shelterTime = -1.0;
            std::vector<float> shelterTops;
            // Map teleport (Sorcery::MapTeleport): Shift+click on the map casts it to that point with the best staff carried
            // that channels it (checked here first, then by the server). The range shows as a ring on the map.
            void castMapTeleport(double x, double z);
            bool canMapTeleport() const;
            // Why Map teleport cannot be cast now ("" when it can; staff: the one to cast it with).
            std::string mapTeleportProblem(Tomulo::Terrain::ItemKind& staff);
            // Opens the map in teleport mode (a plain click casts Map teleport), or says why it cannot be cast.
            void openMapTeleport();
            bool mapTeleportMode = false;
            // The left button as the map last saw it (its own edge, not CameraController::mousePressed's shared one), and
            // whether Shift was down at any time during the click.
            bool mapLeftWasDown = false;
            bool mapClickShift = false;
            // The inventory (I): the carried items in slots of stacks of at most Terrain::StackSize.
            void createInventory();
            void updateInventory();
            // The name of the item under the mouse (hotbar and inventory), drawn at the pointer.
            void updateTooltip();
            std::string cellName(const BagCell& cell) const;
            std::string hotbarName(size_t slot) const;
            std::string tooltipText;
            std::vector<uint32_t> tooltipGlyphIds;
            // Material carried, including our digs the server hasn't confirmed yet.
            Tomulo::Terrain::Inventory carried() const;
            // Digs (primary) or places (secondary) terrain with the selected shovel or pickaxe at a
            // ray hit. Returns true if something changed.
            // action: Net::TerrainRequestMessage::Dig, Place or Dump. pour: a material the bucket in hand pours (bucketContents)
            // instead of the stack selected on the hotbar.
            bool useTerrainTool(const Tomulo::Building::RayHit& hit, uint8_t action, uint8_t pour = 0);
            // Where reach is measured from: our player's eyes, or the camera without a player.
            glm::dvec3 reachOrigin();
            // Building::raycast, but with a digging tool the surface of water is hit too (to scoop and to pour).
            bool toolRaycast(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, Tomulo::Building::RayHit& hit, bool digging);
            // Server terrain edit: undo our predictions, apply it, redo the ones still pending.
            void applyTerrainEdit(const Tomulo::NetClient::WorldEvent& event);
            // An area of the world as the server has it (Net::AreaSyncMessage): its ground, water and objects in place of ours.
            void applyAreaSync(const Tomulo::NetClient::WorldEvent& event);
            // While the loading screen shows (loadGround): the areas that came, for up to budgetSeconds (at least one). The
            // ground there waits for them (the area gate), and is built while the screen still shows, not after it.
            void applyLoadingAreas(double budgetSeconds);
            // The loading screen shows, building the ground around loadingAround (the area gate measures from there).
            bool loadingGround = false;
            glm::dvec3 loadingAround = glm::dvec3(0.0);
            // The terrain's rings of detail end where a voxel comes to two pixels (TerrainView::setPixelAngle).
            void applyPixelAngle();
            // The areas the server has told of (TerrainView::setAreaGate), and when a not yet told one was first wanted (seconds).
            std::unordered_set<uint32_t> syncedAreas;
            std::unordered_map<uint32_t, double> areasWaited;
            // The objects of an area go (it is told again whole, or it was left far behind).
            void dropAreaObjects(uint32_t area);
            // Lets go of the areas far behind us (their objects; the server sends them whole again if we come back).
            void forgetFarAreas();
            uint32_t forgetAreaHere = ~0u;
            void undoPendingTerrain();
            // Player physics (prediction) runs on the terrain as the server has it: our digs the
            // server hasn't confirmed yet are only shown, since the server applies them later and
            // our prediction must follow its timeline. Takes them out of the field and back in,
            // without remeshing.
            void beginConfirmedTerrain();
            void endConfirmedTerrain();
            void redoPendingTerrain();
            // New trees grow back near trees that fell: the stage they are in shows in the meshes.
            void updateTreeGrowth(float deltaTime);
            float treeGrowthTimer = 0.0f;
            std::unordered_map<uint64_t, int> treeStages;
            // Axe: chops the tree aimed at (a request to the server).
            void chopTree(const glm::dvec3& origin, const glm::vec3& direction);
            // Trees that fell (the server says so): out of the static trees, falling over.
            void applyFelledTrees(const Net::TreeFelledMessage& message);
            // Particles, held tool, camera shake. Returns the camera offset for this frame.
            glm::vec3 updateFeel(double frameSeconds);
            // Places the hotbar icons in front of the camera; call after the camera moved.
            void updateHud(double frameSeconds);
            // The first-person arm and held item (see handArmId); call after updateHud.
            void updateHands(double frameSeconds);
            // Model and material names showing an item (its hotbar icon and preview).
            // fitScale: model scale that fits its longest side into 1 unit.
            static void itemVisual(const Tomulo::Items::Item& item, std::string& model, std::string& material, glm::vec3& fitScale);
            void updateTitle();
            // Shows a short message above the hotbar and in the window title (and prints it);
            // the same message again just stays longer.
            void showMessage(const std::string& text, double seconds = 2.5);
            void printStats(double seconds, uint32_t frames, double worstFrame, uint64_t steps, uint64_t dropped);
    };
}

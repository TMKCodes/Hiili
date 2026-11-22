#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Player input for one simulation step. Sent by clients, applied by the server.
    struct PlayerInput {
        static constexpr uint8_t Forward = 1 << 0;
        static constexpr uint8_t Back = 1 << 1;
        static constexpr uint8_t Left = 1 << 2;
        static constexpr uint8_t Right = 1 << 3;
        // Jump (Space): only works standing on the ground.
        static constexpr uint8_t Jump = 1 << 4;
        // Crouch (Left Ctrl): shorter body, slower walk, edge guard. Sprint (Shift while moving): faster forward only.
        static constexpr uint8_t Crouch = 1 << 5;
        static constexpr uint8_t Sprint = 1 << 6;
        // Block (Q or the middle mouse button, with a shield on): the shield up, a slower walk and no sprint (Game/combat.hpp).
        static constexpr uint8_t Block = 1 << 7;
        uint8_t buttons = 0;
        // A roll or a leap under way (Left Alt; a leap is Ctrl + Space with a movement key: World::RollSpeed), set on every input of it. It goes where the
        // movement keys in this input say, and the client keeps those and the yaw as they were when it began, so what the move is
        // travels with the inputs and needs no state of its own: predicting and replaying it are like walking. A leap takes off with
        // the Jump button, on its first input only. A slide (Ctrl while sprinting) slows as it goes: moveStep is how many inputs of the
        // move came before this one, which the client and the server each count (it is not sent).
        static constexpr uint8_t Roll = 1;
        static constexpr uint8_t Leap = 2;
        static constexpr uint8_t Slide = 3;
        uint8_t moves = 0;
        uint8_t moveStep = 0;
        // Direction the player's camera looks, in degrees around world Y. Same convention as
        // Tomulo::Camera: 0 = +X, -90 = -Z. Movement is relative to it.
        float yaw = -90.0f;
    };

    // Game rules and world content shared by the client and the server. No rendering or
    // networking code here, only scene objects referring to models and materials by name.
    namespace World {
        constexpr int PlayerColors = 4;
        constexpr float PlayerSpeed = 4.0f;
        // Players stay inside the terrain area, 1 m from its edges.
        constexpr double PlayerAreaHalfSize = -static_cast<double>(Tomulo::Terrain::OriginX) - 1.0;
        // The player collides with the terrain as a box: PlayerRadius to each side, PlayerHeight
        // tall (with placed boxes it is turned the way the box is, so a door at any angle is as wide). It walks up steps of at most MaxStepUp and follows the ground down at most
        // MaxStepDown while walking (more than that: it falls).
        constexpr float PlayerRadius = 0.3f;
        constexpr float PlayerHeight = 1.8f;
        // Crouched body and eye (fits under about 1.5 m); walk speed while crouched; sprint multiplier (forward only).
        constexpr float CrouchHeight = 1.4f;
        constexpr float CrouchEyeHeight = 1.25f;
        constexpr float CrouchSpeed = 0.45f;
        constexpr float SprintSpeed = 1.6f;
        // Walking with the shield up (Combat::BlockSpeed is the same).
        constexpr float BlockSpeed = 0.55f;
        // A roll: fast along the ground for a moment in the direction of the keys, the body as low as a crouch (it fits under
        // about 1.5 m) and no edge guard: 3.8 m. A leap: a low, long dive that way, for as long as it is in the air (about 5.5 m
        // and 0.6 m high), the movement fixed until it lands. Multiples of the walk, like a sprint: wading, swiftness and a chill
        // count too. Not in deep water, not riding. Once in QuickMoveCooldown: over and over it is about what a sprint is.
        constexpr float RollSpeed = 2.1f;
        constexpr float RollSeconds = 0.45f;
        constexpr float LeapSpeed = 2.75f;
        constexpr float LeapRise = 5.5f;
        constexpr float LeapSeconds = 0.7f;
        // A slide: out of a sprint, feet first along the ground, from a little over a sprint's speed down to less than a walk's, the
        // body as low as a crouch and no edge guard: about 4.7 m. It shares the cooldown.
        constexpr float SlideStart = 1.9f;
        constexpr float SlideEnd = 0.7f;
        constexpr float SlideSeconds = 0.9f;
        constexpr float QuickMoveCooldown = 1.8f;
        // How many inputs of deltaTime each a move takes at most.
        inline int quickMoveSteps(uint8_t move, float deltaTime) {
            return static_cast<int>(std::lround((move == PlayerInput::Leap ? LeapSeconds : move == PlayerInput::Slide ? SlideSeconds : RollSeconds) / deltaTime));
        }
        // A round solid body standing on the ground: the feet, the radius and the height (an animal).
        struct Body {
            glm::dvec3 feet = glm::dvec3(0.0);
            float radius = 0.3f;
            float height = 1.0f;
        };
        constexpr float MaxStepUp = 0.5f;
        constexpr float MaxStepDown = 0.5f;
        // Jumping and falling: gravity in m/s2, the take-off speed (about 1.2 m high, enough to
        // climb out of a 1 m hole) and the fastest fall.
        constexpr float Gravity = 20.0f;
        constexpr float JumpSpeed = 7.5f;
        constexpr float MaxFallSpeed = 30.0f;
        // Players are a generated blocky body (Primitives::humanoid on the client), 1.86 tall,
        // origin between the feet, facing local +X.
        constexpr const char* PlayerModel = "primitive:player";
        constexpr float PlayerEyeHeight = 1.65f;
        // Feet this deep in water (m): the player swims (floats, slower, jump key swims up) instead of walking.
        constexpr float SwimDepth = 0.9f;

        // Adds the static world (crates, cubes; the ground is the terrain). Server and client both call this, so the
        // objects get the same ids everywhere. Add new world objects here.
        void build(Tomulo::Scene& scene);
        // A box obstacle (a crate, a placed object): center, half size along its own axes, and the
        // axes themselves (columns of its rotation, local X, Y and Z in world space).
        struct Box {
            glm::dvec3 center;
            glm::vec3 half;
            glm::mat3 axes;
        };
        // The boxes players collide with: solid cube objects that don't spin (a spinning object
        // would differ between a client's prediction and the server). Server and
        // client build this from their scene, so both see the same obstacles.
        // A door (Building::isDoorModel) is not one box: its two posts and the header above the opening always, and the
        // leaf only while it is closed. Stairs are a box per step (stairBoxes).
        std::vector<Box> collectColliders(Tomulo::Scene& scene);
        // The same boxes, kept with the scene. A piece that has not moved, opened or changed model keeps its
        // boxes, and the vector is rebuilt only when one of them did. The next call may replace it, so the
        // reference lasts only until then. collectColliders returns a copy of this.
        // reuse returns that vector without walking the scene, and does not replace it. The client drops the
        // reused result once a frame (invalidateColliders) so the first query walks and the later ones share it.
        // The server does not reuse: nothing there invalidates, and a stale walk would stick.
        // Only the objects in Scene::getObjects: not the fixed ones (Scene::setFixed; a server fixes none). collidersNear has
        // both.
        const std::vector<Box>& collidersFor(Tomulo::Scene& scene, bool reuse = false);
        void invalidateColliders(Tomulo::Scene& scene);
        // The boxes that may be within radius meters of a point (out is cleared first): those of collidersFor (reused as
        // the frame has them) and those of the fixed objects in the squares around it, kept for each square while its
        // revision stays the same. A body moving about there, a ray of that length from there, meets no other box.
        void collidersNear(Tomulo::Scene& scene, const glm::dvec3& at, float radius, std::vector<Box>& out);
        // The boxes of one scene object, as collidersFor takes them (false: it is no obstacle: not solid, spinning, or no
        // box shape).
        bool objectColliders(const Tomulo::GameObject& object, std::vector<Box>& boxes);
        // The parts of a door (a scene object scaled to its size) players collide with, open or closed as given, joined to a
        // mate on that side (Building::DoorJoin: no post there).
        void doorBoxes(const Tomulo::Transform& door, bool open, uint8_t join, std::vector<Box>& boxes);
        // The steps of a stair piece (Building::isStairsModel) players collide with: one box per step, so they walk up.
        void stairBoxes(const Tomulo::Transform& stairs, std::vector<Box>& boxes);
        // The closed leaf of a door: what would hit a player standing in the doorway when it closes.
        Box doorLeafBox(const Tomulo::Transform& door, uint8_t join);
        // Do these feet stand on top of one of the boxes? (Off its edge too, as far as the body can be and still stand on it.)
        bool standsOnBox(const std::vector<Box>& boxes, const glm::dvec3& feet);
        // Distance along the ray (unit direction) to the nearest box within maxDistance; false if none is hit.
        // A ray that starts inside a box ignores that box. For keeping the camera out of objects.
        bool raycastBoxes(const std::vector<Box>& boxes, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, float& distance);
        // Is there ground (terrain or a box) within reach below the feet? For animation: whether a
        // body stands or is in the air.
        bool onGround(const Tomulo::Terrain::Field& terrain, const std::vector<Box>* boxes, const glm::dvec3& feet, float reach = 0.12f);
        // How far the ground would push a body standing at the feet out of it (material put onto the player): 0 if the body
        // is free. Terrain only. applyInput moves a buried player out; the server hurts it by this distance.
        // A body height other than a standing one's: a seated body is checked from its hips up (bottom at the hips).
        float buriedDistance(const Tomulo::Terrain::Field& terrain, const glm::dvec3& feet, float height = PlayerHeight);
        // Does a standing body fit at the feet (nothing of the terrain or the boxes in it)?
        bool bodyFits(const Tomulo::Terrain::Field& terrain, const std::vector<Box>& boxes, const glm::dvec3& feet);
        // The feet if the body fits there, else the nearest spot within 3 m where it does (the feet if there is none).
        glm::dvec3 freeSpotNear(const Tomulo::Terrain::Field& terrain, const std::vector<Box>& boxes, const glm::dvec3& feet);
        // Adds a player object (colored body) at the spawn point for the slot, on the terrain.
        Tomulo::GameObject& spawnPlayer(Tomulo::Scene& scene, const std::string& name, int colorIndex, int spawnSlot, const Tomulo::Terrain::Field* terrain);
        // Moves a player for one step on the terrain and turns its body to the input's look
        // direction. The server runs it for every input it receives and the client runs the very same
        // code to predict its own player, so both arrive at the same position for the same inputs
        // (and the same terrain). verticalSpeed (m/s, up is positive) is the rest of the player's
        // state: it carries jumps and falls from step to step. Without terrain the player moves in
        // its horizontal plane. boxes (collectColliders) are solid like the terrain: the player
        // walks into them, steps onto low ones, jumps onto higher ones and stands on top.
        //
        // animals: the living animals (chickens, cows), solid like the other players: a round body on the ground. The player is
        // pushed out of them (and the animals do not walk into the player: Chickens::Flock).
        //
        // others: the feet of the other players (also solid: a player cannot walk into another one, and is pushed out sideways
        // if they overlap). push: a shove (a hit throws the player away): a horizontal velocity in m/s that carries the player
        // along and fades; part of the player's state like verticalSpeed.
        // crouched, if given, is set to whether the body is crouched this step (key or ceiling too low to stand).
        // Potions (Game/herblore.hpp) on the body walked next (not riding): speed and jump take-off speed factors, 1 for
        // none. Set by the one stepping it (the server per player, the client for its own prediction) and put back after.
        void setWalkBoost(float speed, float jump);
        // A client's word for where one input on foot took it (Server: claims), checked without stepping it: on the ground
        // before (vertical speed 0, the caller's to know) and after, no jump, no water at either end; no farther than these
        // buttons go (speed, crouch, shield, sprint, the walk boost of setWalkBoost, the push) nor than the body is wide
        // (so no wall lies between); the body fits there, crouched as claimed and only so where standing does not fit, the
        // feet on something, room to have stepped up. True: applyInput can end there (where it does end is checked now
        // and then by stepping it). shove: how much farther sideways it may have been pushed out of other bodies (players,
        // animals), which the caller checks itself (0: none near).
        bool plausibleStep(const glm::dvec3& start, const PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field& terrain, const std::vector<Box>* boxes,
                           const glm::vec3& push, const glm::dvec3& claimed, bool claimedCrouched, float shove = 0.0f);
        void applyInput(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes = nullptr,
                        const std::vector<glm::dvec3>* others = nullptr, glm::vec3* push = nullptr, const std::vector<Body>* animals = nullptr,
                        bool* crouched = nullptr);
        void applyInput(Tomulo::GameObject& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes = nullptr,
                        const std::vector<glm::dvec3>* others = nullptr, glm::vec3* push = nullptr, const std::vector<Body>* animals = nullptr,
                        bool* crouched = nullptr);
        // Boats (the wood piece Terrain::PieceBoat): a player sitting in one rows it on lakes, ponds and rivers. The boat goes
        // where the movement keys say (as walking does, relative to the look), at BoatSpeed, turning to where it goes, and only
        // over water at least BoatMinDepth deep (its middle and its bow). Its bottom lies BoatDraft under the surface, the
        // rower's hips BoatSeat over it. Server and client run the same step, like applyInput.
        constexpr float BoatSpeed = 2.6f;
        constexpr float BoatTurnSpeed = 120.0f;
        constexpr float BoatMinDepth = 0.35f;
        constexpr float BoatDraft = 0.05f;
        constexpr float BoatSeat = 0.24f;
        constexpr float BoatHalfLength = 1.1f;
        // The rower sits this far behind the boat's middle (toward the stern), facing the bow, so the oars come out of
        // their oarlocks (at the middle) in front of the hands. boatCenter: the middle under a rower (its feet, Transform yaw).
        constexpr float BoatSeatBack = 0.35f;
        // A passenger sits this far in front of the boat's middle, toward the bow, facing it too: carried with the rower.
        constexpr float BoatPassengerAhead = 0.6f;
        inline glm::vec3 boatAhead(float yaw) {
            const float radians = glm::radians(yaw);
            return glm::vec3(std::cos(radians), 0.0f, -std::sin(radians));
        }
        // The player's origin over the surface while sitting in a boat (the hips on the seat; Building::HipHeight is 0.76).
        constexpr float BoatBodyOffset = BoatSeat - 0.76f;
        // Is there water for a boat at x, z (a lake, pond or river, deep enough, not frozen)? surface: the water's top.
        bool boatWater(const Tomulo::Terrain::Field& terrain, double x, double z, float& surface);
        // How much faster than BoatSpeed a boat goes, by its wood (Terrain::woodName) and the rower's Seafaring
        // (Skills::Sailing) level: the wood's own (pine and birch 1, oak 1.25, willow 1.45, cherry 1.55, maple 1.75, mahogany
        // 1.9, yew 2.1, aetherwood 2.4, giant cedar 2.7; boatWoodSpeed) times the level's (1 at level 1 to 2 at 99). The wood gives
        // all of its own only to a rower whose Seafaring reaches the level it takes to fell its tree (Trees::levelNeeded:
        // giant cedar 90), and that share of it below: a giant cedar boat at Seafaring 45 goes half its extra. Fastest, a giant cedar boat
        // at 99: 5.4 times BoatSpeed, 14 m/s.
        float boatWoodSpeed(int wood);
        float boatSpeed(int wood, int sailingLevel);
        // One step of a player rowing a boat (player: its transform, as the server holds it; facing: Transform yaw).
        // speedMultiplier scales BoatSpeed (boatSpeed of the boat's wood and the rower's Seafaring level), and BoatTurnSpeed
        // up to 1.5 times: the server and the client (predicting its own boat) must agree, so both pass the same boatSpeed.
        void rowBoat(Tomulo::Transform& player, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field& terrain, float speedMultiplier = 1.0f);
        // Riding an animal (Chickens::rideable: E at one gets on, E gets off). The rider's transform is the mount's: its
        // feet on the ground, its yaw the way the animal faces. The movement keys walk it relative to the look (as walking
        // does) at its speed, Shift gallops (forward only), Space jumps it; it turns toward where it goes at RideTurnSpeed.
        // It collides like a player body rideHeight tall (rider and all), or PlayerHeight where that does not fit (the
        // rider ducks); no crouching or shield in the saddle. Server and client run the same step, like applyInput.
        // (Only ever appended: the numbers go over the network.)
        enum class Mount : uint8_t {
            None = 0, Horse, Unicorn, Cow, Pig, Sheep, Wolf, Tarpan, Zebra, Reindeer, Camel, Moose, Elephant, Ostrich, Yak, BrownBear,
            PolarBear, MountainGoat, Tortoise, Rhinoceros, Griffin, Count
        };
        constexpr float GallopSpeed = 1.6f;
        constexpr float RideTurnSpeed = 300.0f;
        // How fast it walks, how high it jumps (take-off speed), and the rider's hips over its feet (on its back, a
        // hair over the top of its body: on a camel's hump). And how the rider sits (the client's rig): the legs
        // swung forward (degrees; on a low back stuck out in front, on a broad one laid along the top) and how far
        // apart the hips go round its body over a player's own stance.
        // A unicorn and an ostrich are the fastest, a mountain goat jumps the highest, a cow, a yak and an elephant
        // plod, and a giant tortoise is slower than walking.
        struct MountKind {
            float speed;
            float jump;
            float saddle;
            float astride;
            float straddle;
        };
        inline const MountKind& mountKind(Mount mount) {
            static constexpr MountKind kinds[] = {
                {6.0f, 8.5f, 1.45f, 24.0f, 0.21f},   // (None: as a horse, never asked)
                {6.0f, 8.5f, 1.45f, 24.0f, 0.21f},   // Horse
                {7.5f, 8.5f, 1.45f, 24.0f, 0.21f},   // Unicorn
                {4.0f, 7.0f, 1.33f, 30.0f, 0.26f},   // Cow
                {4.5f, 6.5f, 0.8f, 62.0f, 0.2f},     // Pig
                {4.0f, 6.5f, 0.97f, 40.0f, 0.22f},   // Sheep
                {6.5f, 8.5f, 0.76f, 58.0f, 0.13f},   // Wolf
                {6.5f, 8.5f, 1.32f, 24.0f, 0.17f},   // Tarpan
                {6.5f, 8.0f, 1.29f, 24.0f, 0.16f},   // Zebra
                {6.0f, 9.0f, 1.12f, 30.0f, 0.15f},   // Reindeer
                {5.5f, 6.5f, 1.97f, 22.0f, 0.17f},   // Camel
                {5.5f, 7.5f, 1.82f, 22.0f, 0.22f},   // Moose
                {4.5f, 5.0f, 2.72f, 86.0f, 0.3f},    // Elephant
                {7.5f, 7.5f, 1.52f, 20.0f, 0.26f},   // Ostrich
                {4.5f, 7.0f, 1.37f, 30.0f, 0.29f},   // Yak
                {5.5f, 7.5f, 1.32f, 30.0f, 0.31f},   // BrownBear
                {5.5f, 7.5f, 1.52f, 30.0f, 0.36f},   // PolarBear
                {5.0f, 10.0f, 0.95f, 34.0f, 0.14f},  // MountainGoat
                {3.0f, 4.0f, 1.0f, 80.0f, 0.25f},    // Tortoise
                {6.0f, 6.0f, 1.57f, 30.0f, 0.37f},   // Rhinoceros
                {8.0f, 8.5f, 1.12f, 30.0f, 0.2f}     // Griffin (flies; its back is at 1.04 m, the wings just above)
            };
            static_assert(sizeof(kinds) / sizeof(kinds[0]) == static_cast<size_t>(Mount::Count), "a MountKind for every Mount");
            return kinds[static_cast<size_t>(mount) < static_cast<size_t>(Mount::Count) ? static_cast<size_t>(mount) : 0];
        }
        inline float mountSpeed(Mount mount) { return mountKind(mount).speed; }
        inline float mountJump(Mount mount) { return mountKind(mount).jump; }
        inline float saddleHeight(Mount mount) { return mountKind(mount).saddle; }
        // The rider's eye, and the height it collides with (the rider's head over the saddle).
        inline float rideEyeHeight(Mount mount) { return saddleHeight(mount) + PlayerEyeHeight - 0.76f; }
        inline float rideHeight(Mount mount) { return saddleHeight(mount) + 1.05f; }
        // The kinds of coat a mount can have (by the animal's id: Chickens::coatOf), and the byte a snapshot carries for
        // a rider (Net::EntityState::mount): the mount in the low six bits, the coat over it; 0 on foot.
        constexpr int CoatKinds = 4;
        inline uint8_t packMount(Mount mount, int coat) {
            return mount == Mount::None ? 0 : static_cast<uint8_t>(static_cast<int>(mount) | ((coat & 3) << 6));
        }
        inline Mount mountOf(uint8_t packed) {
            const int kind = packed & 63;
            return kind >= 1 && kind < static_cast<int>(Mount::Count) ? static_cast<Mount>(kind) : Mount::None;
        }
        inline int coatOf(uint8_t packed) { return packed >> 6; }
        // A mount that flies (a griffin, or an animal with the wings of a flyer: Chickens::mountFlies) is not bound to the
        // ground: Space climbs, Ctrl (Crouch) dives, neither holds its height; it never swims. It climbs as high as the rider
        // likes, up to FlightCeiling, the top of the voxel grid (about 6080 m, less a body's height): nothing is there
        // above it, as nothing is past the world's sides. The rider can get off anywhere, also in the air (and falls); let go
        // up there, the animal comes down by itself.
        constexpr float FlyClimbSpeed = 6.0f;
        constexpr double FlightCeiling = Tomulo::Terrain::OriginY + Tomulo::Terrain::SizeY * static_cast<double>(Tomulo::Terrain::VoxelSize) - 4.0;
        void ride(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, Mount mount, const Tomulo::Terrain::Field* terrain,
                  const std::vector<Box>* boxes = nullptr, const std::vector<glm::dvec3>* others = nullptr, glm::vec3* push = nullptr,
                  const std::vector<Body>* animals = nullptr, bool flying = false);
        // How fast a shove fades (per second), and the fastest one.
        constexpr float PushDecay = 5.0f;
        constexpr float MaxPush = 14.0f;
        // Generated input that walks in a circle, for bots and the client's --demo-input.
        Tomulo::PlayerInput demoInput(double seconds, uint32_t seed);
        std::string playerMaterial(int colorIndex);
    }
}

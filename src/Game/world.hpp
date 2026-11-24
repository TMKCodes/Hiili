#pragma once

#include <algorithm>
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

    namespace Building {
        class PlacedObjects;
    }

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
        // dryAbove (0 for nearly every box): a ship's hold floor (Building::BoatBox::dryAbove), the room over it so high out of
        // the water round the hull: inHold. It is as solid as any other box.
        // climb: a ladder or a rope (Building::isClimbModel, a ship's Building::shipLadders), no obstacle at all (nothing
        // collides with it, stands on it or sees it in a ray) but the room a body in it climbs in: climbing.
        struct Box {
            glm::dvec3 center;
            glm::vec3 half;
            glm::mat3 axes;
            float dryAbove = 0.0f;
            bool climb = false;
        };
        // Climbing a ladder or a rope: a body (on foot, not riding) in one of the climb boxes holds on instead of falling. Up
        // at ClimbSpeed with Forward or Space, down with Ctrl (at ClimbSpeed, or ClimbSlide with Sprint too: sliding down),
        // else it hangs still; sideways and back it moves as walking does (slower: ClimbSideSpeed), and off the ladder it lets
        // go. Forward on a ladder only climbs: it takes the body no further than the ladder goes, but over its top (a step up
        // onto a floor, a deck, a mast's top) as walking would. Off the ground in one, a fall stops (no hurt from it).
        constexpr float ClimbSpeed = 2.4f;
        constexpr float ClimbSlide = 6.0f;
        constexpr float ClimbSideSpeed = 0.5f;
        // How far round a ladder or a rope a body still holds on to it (meters, beyond its box across the ground).
        constexpr float ClimbReach = 0.06f;
        // Is a body (feet, so tall) in a climb box? climbBox: the one (null for none).
        bool climbing(const std::vector<Box>& boxes, const glm::dvec3& feet, float height = PlayerHeight);
        const Box* climbBox(const std::vector<Box>& boxes, const glm::dvec3& feet, float height = PlayerHeight);
        // Does a body there going `forward` (across the ground) go toward the ladder (into its face) or the rope? Only then
        // does Forward climb it: walking away from one, or along past it, it walks.
        bool facesClimb(const Box& box, const glm::dvec3& feet, const glm::vec3& forward);
        // Are these feet in a ship's hold (over a box's top with room marked dry over it, and under that room's top)? The water
        // round the hull, higher than its floor, is not in it.
        bool inHold(const std::vector<Box>* boxes, const glm::dvec3& feet);
        // The top of the water at a body's feet (Terrain::Field::waterTopAt, `lift` over them: none, under -1e8), or none in a
        // ship's hold.
        float waterTopFor(const Tomulo::Terrain::Field& terrain, const std::vector<Box>* boxes, const glm::dvec3& feet, float lift);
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
        // Is there water for a boat at x, z (a lake, pond or river, at least minDepth deep, not frozen)? surface: the water's top.
        bool boatWater(const Tomulo::Terrain::Field& terrain, double x, double z, float& surface, float minDepth = BoatMinDepth);

        // The kinds of boat, each a wood piece of one wood made at a crafting table, the bigger ones out of a rowing boat
        // (Crafting::samePiece): the rowing boat; the fishing skiff, a rowing boat with a live well and rod holders, from which
        // bites come sooner and the rarer fish bite more often (SkiffBiteWait, SkiffFishingLevels); the sloop, a rowing boat
        // with a mast and a sail, which the wind drives (wind, sailPush) and the oars only help along; and the longship, built
        // round two rowing boats, which its helmsman steers and each of its crew (passengers holding Forward) pulls an oar
        // of (LongshipOar). Then the ships, big enough to fight in: the brigantine, two-masted, out of two sloops and a
        // longship, and the galleon, three-masted, out of two brigantines and a longship, each with a row of cannons along
        // either side (BoatSpec::cannons) that its crew fire (boatCannon), a deck high over the water (BoatSpec::seatHeight)
        // and a hull that takes many shots to sink (BoatSpec::hull). Each takes a Seafaring level to row, sail or steer
        // (BoatSpec::level); anyone can sit in one. Last the flying ship, a galleon on wings that sails the air (flies).
        // (Only ever appended: the numbers go over the network, packBoat.)
        enum class BoatKind : uint8_t { Rowboat = 0, Skiff, Sloop, Longship, Brigantine, Galleon, ManOfWar, FlyingShip, Count };
        struct BoatSpec {
            // Its Terrain::WoodPiece.
            int piece;
            // From the middle to the bow (meters): the middle and the bow must be over water minDepth deep.
            float halfLength;
            float minDepth;
            // The rower (a sloop's or a longship's helmsman, at the tiller) sits this far behind the middle, facing the bow.
            float seatBack;
            // How fast its hull goes under the rower's oars, times a rowing boat's (boatSpeed), and how fast it turns, times BoatTurnSpeed.
            float speed;
            float turn;
            // The Seafaring level it takes to row, sail or steer it.
            int level;
            // How many sit in it besides the rower (boatSeat).
            int seats;
            // How deep its bottom lies under the surface (meters), and how high over the surface the hips of whoever sits in it
            // are (on a ship's deck: its helmsman and crew all sit there).
            float draft;
            float seatHeight;
            // What its sails drive it at sailPush 1, times boatSpeed (0: no sail): boatSailSpeed.
            float sail;
            // How much its hull takes before it sinks (a cannon shot takes CannonHullDamage).
            float hull;
            // How many cannons it has along each side (its first 2 * cannons seats are theirs: boatCannon).
            int cannons;
        };
        const BoatSpec& boatSpec(BoatKind kind);
        // The kind of boat a Terrain::WoodPiece is (false: it is no boat).
        bool boatKindOf(int piece, BoatKind& kind);
        const char* boatKindName(BoatKind kind);
        // Where passenger seat `seat` is: x along the boat from its middle (meters, toward the bow), y across it (meters,
        // toward the boat's left: boatLeft). The rowing boat's and the skiff's one is in front of the rower, a sloop's two
        // before and behind the mast, a longship's six on three benches, one at each oar.
        glm::vec2 boatSeat(BoatKind kind, int seat);
        // Whether passenger seat `seat` mans a cannon, and which side it fires out of (1 toward the boat's left, -1 its
        // right; 0: no cannon there). A ship's first seats are its cannons, left and right in turn from the bow.
        int boatCannon(BoatKind kind, int seat);
        // The player's origin over the surface while sitting in a boat of this kind (its hips at BoatSpec::seatHeight).
        float boatBodyOffset(BoatKind kind);
        // A ship: big enough to walk about on its deck when it lies moored, and to have cannons.
        inline bool isShip(BoatKind kind) {
            return kind == BoatKind::Brigantine || kind == BoatKind::Galleon || kind == BoatKind::ManOfWar || kind == BoatKind::FlyingShip;
        }
        // The flying ship: a ship with a galleon's hull, deck, hold and cannons, on wings, that sails the air (rowBoat). Its
        // helmsman steers it as at sea (its sails take the wind up there too), Space climbs and Ctrl (Crouch) brings it down,
        // at FlyingShipClimb, up to FlightCeiling; it never goes into the ground (its keel stays over it under all of the hull,
        // flyingFloor) and it comes down on the water to float as a ship does, or on dry ground on its keel. E moors it
        // wherever it is, in the air too: lying moored it hangs there, a deck to walk on as a moored ship's (Building::airMooring).
        // Who goes over its side up there falls.
        inline bool flies(BoatKind kind) { return kind == BoatKind::FlyingShip; }
        constexpr float FlyingShipClimb = 4.0f;
        // Rising ground ahead lifts it this much at a step at most (it rides up a slope); a steeper rise stops it as a shore stops a ship.
        constexpr float FlyingShipStepUp = 0.6f;
        inline glm::vec3 boatLeft(float yaw) {
            const glm::vec3 ahead = boatAhead(yaw);
            return glm::vec3(-ahead.z, 0.0f, ahead.x);
        }
        // From a skiff (rowing it or sitting in it) a fish bites in this share of the time, and the angler fishes as if
        // this many Fishing levels higher (the rarer fish more often: Fishing::fishFor), up to 99.
        constexpr float SkiffBiteWait = 0.65f;
        constexpr int SkiffFishingLevels = 10;
        // Each of a longship's crew pulling an oar adds this much of a rowing boat's speed to its hull's.
        constexpr float LongshipOar = 0.3f;
        // No boat goes faster than this (m/s), however it is driven.
        constexpr float MaxBoatSpeed = 24.0f;
        // A snapshot's boat byte (Net::EntityState::boatWood): the wood in the low four bits, over it 0 for a rowing boat, 1 a
        // skiff, 2 a sloop, 3 + its crew pulling (0 to 6) for a longship, 10 a brigantine, 11 a galleon, 12 a man-of-war and 13 a flying ship. A rowing boat's
        // is its wood, as before there were kinds.
        inline uint8_t packBoat(BoatKind kind, int wood, int crew = 0) {
            const int code = kind == BoatKind::Longship ? 3 + std::clamp(crew, 0, 6)
                           : kind == BoatKind::Brigantine ? 10
                           : kind == BoatKind::Galleon    ? 11
                           : kind == BoatKind::ManOfWar   ? 12
                           : kind == BoatKind::FlyingShip ? 13
                                                          : static_cast<int>(kind);
            return static_cast<uint8_t>((code << 4) | (wood & 15));
        }
        inline int boatWoodOf(uint8_t packed) { return packed & 15; }
        inline BoatKind boatKindOfPacked(uint8_t packed) {
            const int code = packed >> 4;
            return code == 10 ? BoatKind::Brigantine : code == 11 ? BoatKind::Galleon : code == 12 ? BoatKind::ManOfWar : code == 13 ? BoatKind::FlyingShip
                 : code >= 3  ? BoatKind::Longship
                              : static_cast<BoatKind>(code);
        }
        inline int boatCrewOf(uint8_t packed) {
            const int code = packed >> 4;
            return code >= 3 && code <= 9 ? code - 3 : 0;
        }
        inline bool isShipPacked(uint8_t packed) { return (packed >> 4) >= 10; }

        // A ship's helmsman need not stay at the wheel: they may go to one of its cannons (to fire it, alone aboard), the
        // ship still theirs. The boat is where their body is (at the wheel) all the same; they are drawn, look out and fire
        // from that place (boatPlaceOffset). Away from the wheel nobody steers: the ship holds its course, under way if it was
        // when they left it, else lying still (helmInput). A snapshot carries it for a ship in a byte (Net::EntityState::helm):
        // the place + 1 in the low five bits (0 the wheel), bit 7 under way.
        inline uint8_t packHelm(int place, bool underWay) {
            return static_cast<uint8_t>((std::clamp(place + 1, 0, 31)) | (underWay ? 0x80 : 0));
        }
        inline int helmPlaceOf(uint8_t helm) { return (helm & 31) - 1; }
        inline bool helmUnderWayOf(uint8_t helm) { return (helm & 0x80) != 0; }
        // From the helmsman's body (the boat's own point, at the wheel) to place `place` of the boat (a seat, boatSeat; -1 the
        // wheel itself, nothing), the boat heading yaw.
        glm::vec3 boatPlaceOffset(BoatKind kind, float yaw, int place);
        // What steers the boat: the helmsman's own input at the wheel; away from it straight on the way the boat heads (yaw, as
        // its Transform's) if it was under way, else nothing (helm: packHelm); a flying ship holds its height.
        inline PlayerInput helmInput(const PlayerInput& input, float yaw, uint8_t helm) {
            if (helmPlaceOf(helm) < 0) {
                return input;
            }
            PlayerInput held = input;
            held.buttons = static_cast<uint8_t>(input.buttons & ~(PlayerInput::Forward | PlayerInput::Back | PlayerInput::Left | PlayerInput::Right | PlayerInput::Sprint
                                                                  | PlayerInput::Jump | PlayerInput::Crouch));
            if (helmUnderWayOf(helm)) {
                held.buttons |= PlayerInput::Forward;
                held.yaw = -yaw;
            }
            return held;
        }

        // Cannons (a ship's, BoatSpec::cannons a side): whoever sits at one fires it with the attack button toward where they
        // look, within CannonTurn degrees either way of straight out of its side and CannonLowest to CannonHighest degrees of
        // elevation, once every CannonReload seconds, a cannon shot (Terrain::CannonShotLoot) from the gunner's bag each time.
        // The ball flies at CannonSpeed under gravity: on a ship or a boat it takes CannonHullDamage off its hull, on a
        // player it strikes hard (CannonDamage times Skills::damageFactor of the gunner's Seafaring level), and those near
        // where it lands are struck by the splinters, less the further off (out to CannonSplash meters).
        constexpr float CannonTurn = 50.0f;
        constexpr float CannonLowest = -12.0f;
        constexpr float CannonHighest = 20.0f;
        constexpr double CannonReload = 5.0;
        constexpr float CannonSpeed = 70.0f;
        constexpr float CannonGravity = 9.81f;
        constexpr float CannonFlightSeconds = 8.0f;
        constexpr float CannonHullDamage = 30.0f;
        constexpr float CannonDamage = 0.9f;
        constexpr float CannonSplash = 2.5f;
        // The way a shot leaves a cannon out of this side (1 left, -1 right) of a boat heading yaw (Transform yaw), aimed at
        // `look` (any direction), turned and tipped no further than the cannon goes.
        glm::vec3 cannonAim(float yaw, int side, const glm::vec3& look);
        // Where a cannon's muzzle is (its shot starts there), from where its gunner sits (feet, as carried).
        glm::dvec3 cannonMuzzle(const glm::dvec3& gunnerFeet, float yaw, int side);
        // One step of a cannon ball's flight (the server's and the clients' alike).
        inline void stepCannonBall(glm::dvec3& position, glm::vec3& velocity, float deltaTime) {
            velocity.y -= CannonGravity * deltaTime;
            position += glm::dvec3(velocity * deltaTime);
        }
        // A boat's hull mends while it has gone this long unhit, HullMendPerSecond a second for each of the crew aboard (the
        // helmsman too), each HullMendPerWood of it taking a piece of wood (any) from the helmsman's bag; no wood, no mending.
        constexpr double HullMendAfter = 30.0;
        constexpr float HullMendPerSecond = 1.0f;
        constexpr float HullMendPerWood = 5.0f;

        // The wind over the whole world (as the rain is), the same on the server and every client from the wall clock and
        // the storm (0 to 1, as Net::StormMessage tells it): the way it blows toward (x, z), times how hard (about 0.25 to 1,
        // and up to 0.9 more in a storm). It veers all the way round in an hour and a half or so and freshens and drops off over
        // a quarter of an hour.
        glm::vec2 wind(double unixSeconds, float storm);
        // How hard the wind drives a sail on a boat heading this way (Transform yaw): nothing within 30 degrees of where it blows
        // from (in irons), the most with it across the boat (a beam reach, 1 times the wind), and 0.7 of that with it right
        // behind (running before it). Times the wind's strength.
        float sailPush(float yaw, const glm::vec2& wind);
        // A sloop's sail drives it this many times a rowing boat's speed at sailPush 1 (times boatSpeed, as the oars):
        // boatSailSpeed. (A ship's is its BoatSpec::sail.)
        constexpr float SailShare = 1.6f;
        // The wind's way as a word ("north", "southwest": where it blows from, as the HUD compass names it) and its strength ("light", "fresh", "a gale").
        std::string windFrom(const glm::vec2& wind);
        std::string windStrength(const glm::vec2& wind);
        // How much faster than BoatSpeed a boat goes, by its wood (Terrain::woodName) and the rower's Seafaring
        // (Skills::Sailing) level: the wood's own (pine and birch 1, oak 1.25, willow 1.45, cherry 1.55, maple 1.75, mahogany
        // 1.9, yew 2.1, aetherwood 2.4, giant cedar 2.7; boatWoodSpeed) times the level's (1 at level 1 to 2 at 99). The wood gives
        // all of its own only to a rower whose Seafaring reaches the level it takes to fell its tree (Trees::levelNeeded:
        // giant cedar 90), and that share of it below: a giant cedar boat at Seafaring 45 goes half its extra. Fastest, a giant cedar boat
        // at 99: 5.4 times BoatSpeed, 14 m/s.
        float boatWoodSpeed(int wood);
        float boatSpeed(int wood, int sailingLevel);
        // What a boat of this kind goes under oars, times BoatSpeed: boatSpeed of its wood and the rower's level, times its
        // hull's speed, and a longship LongshipOar more for each of its crew pulling (0 to its seats).
        float boatRowSpeed(BoatKind kind, int wood, int sailingLevel, int crew = 0);
        // What its sails add at sailPush 1, times BoatSpeed: its BoatSpec::sail (a sloop's SailShare) times boatSpeed (its wood
        // and the level), 0 for the boats with no sail.
        float boatSailSpeed(BoatKind kind, int wood, int sailingLevel);
        // A boat's hull seen from above, for boats to run into one another (rowBoat): its middle, the way it heads (Transform
        // yaw) and how far it reaches from the middle along it and across it (BoatSpec::halfLength, and half its box's breadth,
        // Building's asset). boatHull: one lying moored, from its middle; rowedHull: one rowed, from where its rower sits.
        // And from its keel to the top of its box (bottom, top): hulls one over the other (a flying ship over another boat) do
        // not meet.
        struct BoatHull {
            glm::dvec2 middle = glm::dvec2(0.0);
            float yaw = 0.0f;
            glm::vec2 half = glm::vec2(0.0f);
            double bottom = -1.0e9;
            double top = 1.0e9;
        };
        BoatHull boatHull(BoatKind kind, const glm::dvec3& middle, float yaw);
        // (Its keel and top: the middle's height is the middle of its box, as a placed boat's.)
        BoatHull rowedHull(BoatKind kind, const glm::dvec3& rower, float yaw);
        // How far two hulls go into each other (meters: the least push that parts them; 0 apart or touching).
        float hullOverlap(const BoatHull& a, const BoatHull& b);
        // How far around a rower (meters) another boat's middle may be and its hull still reach the hull of the boat rowed.
        float boatHullReach(BoatKind kind);
        // How low a flying ship's waterline (its rower's height less boatBodyOffset) may be with its rower at x, z heading yaw:
        // its keel over the ground under every part of its hull, and no lower than the water's surface where it is over
        // water (floating there as a ship does). Under `from` (a waterline): the ground looked for below it and its top.
        float flyingFloor(const Tomulo::Terrain::Field& terrain, BoatKind kind, const glm::dvec3& rower, float yaw, float from);
        // The hulls of the boats lying moored (placed boat objects) whose middles are within radius of x, z, added to found.
        void mooredHulls(const Tomulo::Building::PlacedObjects& placed, double x, double z, float radius, std::vector<BoatHull>& found);
        // One step of a player rowing a boat (player: its transform, as the server holds it; facing: Transform yaw).
        // speedMultiplier scales BoatSpeed (boatRowSpeed of the boat), and BoatTurnSpeed up to 1.5 times: the server and the
        // client (predicting its own boat) must agree, so both pass the same boatRowSpeed, boatSailSpeed and wind. kind: the
        // boat's (how long it is, how deep it goes, how it turns); while it goes, its sail (sailMultiplier, boatSailSpeed) adds
        // that much more of BoatSpeed times sailPush of the wind for the way it heads. Never over MaxBoatSpeed. A flying ship (flies)
        // goes over land and water alike, climbs and comes down with Jump and Crouch (FlyingShipClimb). The other boats
        // about it (hulls: rowed and moored alike) stop it: it neither goes nor turns further into one than it already is (so
        // one that finds itself in another can always get out), sliding along one it strikes at a slant.
        void rowBoat(Tomulo::Transform& player, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field& terrain, float speedMultiplier = 1.0f,
                     BoatKind kind = BoatKind::Rowboat, const glm::vec2& wind = glm::vec2(0.0f), float sailMultiplier = 0.0f,
                     const std::vector<BoatHull>* hulls = nullptr);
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

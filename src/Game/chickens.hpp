#pragma once

#include <atomic>

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Game/beasts.hpp"
#include "Game/breeding.hpp"
#include "Game/christmas.hpp"
#include "Game/fire.hpp"
#include "Game/npc.hpp"
#include "Game/world.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The animals of the world: chickens, cows and pigs, ducks and frogs. They live on the server only (no rendering code): they
    // wander on gentle ground near the players (ducks swim on the lakes, frogs hop at their shores), a chicken runs from whoever hits it, a cow charges at whoever hits it and rams it, and a dead
    // one lies there for a while so a player can loot it. They are not saved; new ones appear around the players, so the
    // world is never empty of them.
    // Sheep, wolves, horses and unicorns do not come everywhere: each lives in hotspots of its own (habitat), and when they
    // come depends on the day and the night (sheep and horses by day, wolves mostly at night and unicorns only then). They
    // come in herds and packs. A sheep and a horse run from a blow; a wolf fights back like a cow (its pack with it), and at
    // night it hunts the players that come near. A pig runs squealing from a blow. Crocodiles live at the water's edge
    // (where frogs do, in twos at most): they lie on the shore, wade and swim, and go for any player that comes close.
    // Deep lake water has its own life: pods of dolphins near the surface (they flee and leap), a shark cruising with its
    // fin out, a rare whale in the biggest, deepest water, and an octopus on the bottom. The shark, the whale and the
    // octopus go for players that come near; none of them can leave the water. A horse, a unicorn, a cow or a pig can
    // be ridden: the rider takes it out of the flock (takeMount) and it is carried as the rider's mount (World::ride)
    // until it is let go again (releaseMount).
    // Birds fly (stepBird): crows in flocks, eagles alone or in twos, higher and wider. A flock wheels round a point high
    // over the land, comes down together to peck in the open, and goes up again after a while, or at once when a player
    // comes near or one of them is hit. One shot dead in the air falls to the ground, where it can be looted.
    // The first boss, Krikkenkakkelkookel, is one of them too (Game/boss.cpp): it sleeps in the lair room of a dungeon
    // (Terrain::Lair) until a player comes in, fights there, and comes back a while after it was killed.
    // So are the people (Game/npc.hpp, Game/people.cpp): the wandering traders and the villagers, near the players only, on
    // their walks of the wall clock; a struck trader fights back, a villager runs.
    namespace Chickens {
        // The key of a square of a grid by its column and row, either of them below zero too (shifted as unsigned: a
        // negative number shifted left is undefined, and -O3 made of it a crash).
        inline int64_t squareKey(int64_t cx, int64_t cz) {
            return static_cast<int64_t>((static_cast<uint64_t>(cx) << 32) ^ static_cast<uint64_t>(static_cast<uint32_t>(cz)));
        }

        // Points (by index) in squares, made again each update without allocating (the vectors keep their room): the
        // squares that hold any in an open-addressed table of where their run of indices starts and ends, so a look is a
        // probe or two (most squares looked in are empty: one). Made in two passes, counting then filling, with no sort;
        // each square's indices in the order they were added. Only the slots used last time are cleared. (Hash maps of
        // vectors made again each tick were thousands of allocations a tick; a binary search for each of the squares round
        // every animal, and sorting the boxes' hundred thousand squares, were most of the time that saved.)
        struct SquareGrid {
            struct Slot {
                int64_t key = 0;
                uint32_t begin = 0, end = 0;
                bool used = false;
            };
            std::vector<std::pair<int64_t, uint32_t>> entries;
            std::vector<uint32_t> order;
            std::vector<Slot> slots;
            std::vector<uint32_t> usedSlots;
            uint32_t mask = 0;
            // (Looked in only once built: the slots are the last build's till then.)
            bool built = false;
            static uint32_t slotOf(int64_t key) { return static_cast<uint32_t>((static_cast<uint64_t>(key) * 0x9E3779B97F4A7C15ull) >> 40); }
            void clear() {
                entries.clear();
                built = false;
            }
            void add(int64_t key, uint32_t index) { entries.emplace_back(key, index); }
            uint32_t find(int64_t key) const {
                uint32_t at = slotOf(key) & mask;
                while (slots[at].used && slots[at].key != key) at = (at + 1) & mask;
                return at;
            }
            void build() {
                built = true;
                for (uint32_t at : usedSlots) slots[at] = Slot{};
                usedSlots.clear();
                if (slots.empty()) {
                    slots.assign(64, Slot{});
                    mask = 63;
                }
                // Counted (in end), the table doubled whenever over half full.
                for (const auto& entry : entries) {
                    uint32_t at = find(entry.first);
                    if (!slots[at].used) {
                        if ((usedSlots.size() + 1) * 2 > slots.size()) {
                            std::vector<Slot> kept;
                            kept.reserve(usedSlots.size());
                            for (uint32_t u : usedSlots) kept.push_back(slots[u]);
                            slots.assign(slots.size() * 2, Slot{});
                            mask = static_cast<uint32_t>(slots.size() - 1);
                            usedSlots.clear();
                            for (const Slot& slot : kept) {
                                const uint32_t to = find(slot.key);
                                slots[to] = slot;
                                usedSlots.push_back(to);
                            }
                            at = find(entry.first);
                        }
                        slots[at].used = true;
                        slots[at].key = entry.first;
                        usedSlots.push_back(at);
                    }
                    slots[at].end++;
                }
                uint32_t running = 0;
                for (uint32_t at : usedSlots) {
                    const uint32_t count = slots[at].end;
                    slots[at].begin = slots[at].end = running;
                    running += count;
                }
                order.resize(entries.size());
                for (const auto& entry : entries) {
                    order[slots[find(entry.first)].end++] = entry.second;
                }
            }
            template <typename Visit> void each(int64_t key, Visit&& visit) const {
                if (!built) return;
                const Slot& slot = slots[find(key)];
                if (!slot.used) return;
                for (uint32_t k = slot.begin; k < slot.end; k++) visit(order[k]);
            }
            bool empty() const { return !built || usedSlots.empty(); }
        };

        // Chicken::camp of one that came of no camp.
        constexpr int64_t NoCamp = INT64_MIN;

        struct Chicken {
            uint32_t id = 0;
            // Net::Species.
            uint8_t species = 0;
            glm::dvec3 position = glm::dvec3(0.0);
            // Degrees, the direction it faces (as Transform's yaw: forward is (cos, 0, -sin)).
            float yaw = 0.0f;
            float health = 0.0f;
            bool dead = false;
            // It burned to death in lava: its meat comes out cooked, its feathers and wool are gone (Flock::loot).
            bool burned = false;
            // Seconds until a dead one is gone.
            float deadTime = 0.0f;
            // Where it walks to (valid while walking), and how long it stands still before the next walk.
            bool walking = false;
            glm::dvec2 goal = glm::dvec2(0.0);
            float rest = 0.0f;
            // Seconds it keeps running away after a hit (a chicken).
            float panic = 0.0f;
            glm::dvec2 awayFrom = glm::dvec2(0.0);
            // A cow (or a wolf) that was hit or hunts: the player it charges at, for how many more seconds, and the seconds until it may ram (bite) again
            // (while it backs off for a moment after a ram).
            uint32_t target = 0;
            float rage = 0.0f;
            float ramCooldown = 0.0f;
            float backOff = 0.0f;
            // The boss: what it does (Net::BossState) and for how long it has, the seconds until its next attack, the last
            // attack (not the same one twice running), and whether it is enraged (under half its health: faster, and it leaps).
            uint8_t move = 0;
            float moveTime = 0.0f;
            float cooldown = 0.0f;
            uint8_t lastAttack = 0;
            bool enraged = false;
            // Seconds it keeps after its target before it picks the nearest again, and seconds nobody has been in its room.
            float aggro = 0.0f;
            float alone = 0.0f;
            // The way it charges (unit, x z), and where a leap starts and ends.
            glm::vec2 heading = glm::vec2(1.0f, 0.0f);
            glm::dvec3 leapFrom = glm::dvec3(0.0);
            glm::dvec3 leapTo = glm::dvec3(0.0);
            // The players the strike of this move already hit (each once), and the ones who took their share of its loot.
            std::vector<uint32_t> struck;
            std::vector<uint32_t> looted;
            Tomulo::Terrain::Lair lair;
            // A bird: how it flies (Flight), the middle of the circle its flock wheels round, how far from it it keeps and
            // which way round it goes (1 or -1), how high over the ground it soars, its flock (the id of the first of
            // them), the seconds until the flock does something else (wheels elsewhere, lands, takes off again), and
            // where it comes down. A bird that dies in the air falls: fall is its speed down.
            uint8_t flight = 0;
            glm::dvec2 circle = glm::dvec2(0.0);
            float circleRadius = 0.0f;
            float circleWay = 1.0f;
            float altitude = 0.0f;
            uint32_t band = 0;
            float flightTime = 0.0f;
            glm::dvec3 landAt = glm::dvec3(0.0);
            float fall = 0.0f;
            // Thrown back by a blow (Flock::shove): how fast it is sliding over the ground (meters a second, x and z), dying
            // away as a struck player's push does (World::PushDecay).
            glm::vec2 shove = glm::vec2(0.0f);
            // A wheeling bird's floor (the higher of under it and ahead, Flock::stepBird) as last looked for, and the seconds
            // until it looks again (a duck's or a sea animal's: until it keeps to the water's top again, Flock::update).
            float floorSeen = 0.0f;
            float floorClock = 0.0f;
            // Asleep this update (far from every player, Flock::update): it is not stepped, nor pushes others apart.
            bool asleep = false;
            // The terrain tile it was last on whose ground and the eight round it were found made, and the field's
            // Field::tilesDropped then (Flock::groundAround).
            int64_t madeTile = INT64_MIN;
            uint64_t madeDropped = 0;
            // A bird's seconds until its flock flies off (Flock::BirdStaySeconds).
            float leaveIn = 0.0f;
            // A predator after another animal: its id, and the seconds until it looks for prey again.
            uint32_t animalTarget = 0;
            float huntClock = 0.0f;
            // A griffin after a player it saw in the air (not one that struck it): it lets them be once they are down.
            bool huntsFlyer = false;
            // A griffin of a sky island's nest: where the nest is (on the island's top).
            bool nested = false;
            glm::dvec3 nest = glm::dvec3(0.0);
            // Getting nowhere: seconds since the anchor was taken, where it was, the seconds it stays calm after giving up a
            // chase it could not make (no new hunt), and which way it turns aside first (1 or -1) when something is in its way.
            float stuckClock = 0.0f;
            glm::dvec2 stuckAnchor = glm::dvec2(0.0);
            float calm = 0.0f;
            float sideBias = 1.0f;
            // Chilled by a frost spell (Game/sorcery.hpp): for this many more seconds it does everything at slow times its
            // pace (walks, turns, charges, waits between its attacks).
            float chill = 0.0f;
            float slow = 1.0f;
            // One of a dungeon raid's (Flock::Raid, by its lair's key; 0 for none): it keeps to its room (home, home half;
            // a step out of it is refused), is not left behind like the others (the raid clears it), and a gatekeeper must
            // die before the lair opens.
            uint64_t raid = 0;
            bool gatekeeper = false;
            // A solo dungeon's boss: a beast of the dungeon in its lair, MiniBossToughness times as hard to kill (each
            // blow counts that much less) and hitting MiniBossStrength times as hard; its death clears the dungeon.
            bool miniBoss = false;
            glm::dvec2 home = glm::dvec2(0.0);
            glm::vec2 homeHalf = glm::vec2(0.0f);
            // A raid's beast (not the lair's adds) chases a player out of its room through the corridors and stairs, along a
            // way found on foot (Game/raidpath.hpp), as long as the player stays within RaidLeash of its room; then it goes
            // home (homing) and heals up. Its way, where it was going, the seconds until it looks for a new one, and the
            // seconds it has got nowhere (unreached: past RaidUnreachedSeconds it gives up and heals rather than be shot at).
            bool roam = false;
            float homeFloor = 0.0f;
            bool homing = false;
            std::vector<glm::dvec3> way;
            glm::dvec3 wayGoal = glm::dvec3(0.0);
            float wayClock = 0.0f;
            float unreached = 0.0f;
            // Tagged with a wooden tag (Game/breeding.hpp; tag.pet 0: a wild one), and a young one's mother as the flock knows
            // her now (her id, found again by her number when she is not about).
            Tomulo::Breeding::Tag tag;
            uint32_t follow = 0;
            // The player leading it (Flock::lead; 0: nobody): it walks after them until they say stay, leave, or get away.
            uint32_t leader = 0;
            // Following (a leader, a mother): where the one it follows was at its last step, and how fast that one goes (m/s,
            // smoothed; below 0 not yet seen), so it keeps the same pace (Flock::paceOf).
            glm::dvec2 pacedFrom = glm::dvec2(0.0);
            float pace = -1.0f;
            // The beast camp it came of (Flock::Camp, by the key of its square; NoCamp: none). Cleared once it is dead, when
            // the camp's wait for its next herd starts.
            int64_t camp = NoCamp;
            // One of the people (Npc::person of its species): who it is, and whether its death was counted (its wait to come
            // back started, Flock::peopleStates).
            Tomulo::Npc::Person person;
            bool mourned = false;
            // One of Christmas's people with no place now (the season over, a grotto moved off its square): it goes.
            bool festiveGone = false;
            // Talked to (Flock::holdPerson): it stands still, facing that player, for this many more seconds.
            float hold = 0.0f;
            uint32_t heldBy = 0;
            // A foe of a Continuum encounter (Flock::summonFoe, the admins' /continuum run; its number, 0 for none): it goes
            // for players and never runs, is not left behind nor tagged, ridden or led.
            uint32_t encounter = 0;
        };
        inline bool tagged(const Chicken& chicken) { return chicken.tag.pet != 0; }

        // How a bird is flying (Chicken::flight): down on the ground, going up (after taking off, steeply), wheeling
        // round its flock's circle, or gliding down to where it lands.
        namespace Flight {
            constexpr uint8_t Grounded = 0;
            constexpr uint8_t Rising = 1;
            constexpr uint8_t Wheeling = 2;
            constexpr uint8_t Landing = 3;
        }

        // How big an animal is (by Net::Species): the radius of its round body (meters) and its height.
        inline float bodyRadius(uint8_t species) {
            static const float radii[] = {0.22f, 0.65f, 0.2f, 0.08f, 1.3f, 0.4f, 0.35f, 0.6f, 0.6f, 0.42f, 0.6f, 0.55f, 0.65f, 1.7f, 0.5f, 0.16f, 0.35f, 0.7f, 0.75f, 0.8f, 0.7f};
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                return beast->radius;
            }
            if (Tomulo::Npc::person(species)) {
                return 0.3f;
            }
            // (The Majestic Owl standing, its wings folded: Game/owl.cpp; and the owl, the bird.)
            if (species == Tomulo::Npc::VillagerSpecies + 1) {
                return 1.5f;
            }
            if (species == Tomulo::Npc::VillagerSpecies + 2) {
                return 0.14f;
            }
            if (species == Tomulo::Npc::VillagerSpecies + 3) {
                return 0.15f;
            }
            return species < 21 ? radii[species] : 0.22f;
        }
        inline float bodyHeight(uint8_t species) {
            // (A sea animal's position is the bottom of its body in the water, see Flock::seaSpot.)
            static const float heights[] = {0.65f, 1.45f, 0.35f, 0.12f, 2.6f, 1.0f, 0.85f, 1.75f, 1.9f, 0.85f, 0.45f, 0.5f, 0.6f, 1.6f, 0.7f, 0.4f, 0.85f, 1.3f, 1.4f, 0.8f, 1.2f};
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                return beast->height;
            }
            if (Tomulo::Npc::person(species)) {
                // (An elf is drawn smaller: Application::updatePeople.)
                return Tomulo::Npc::elf(species) ? 1.35f : 1.8f;
            }
            if (species == Tomulo::Npc::VillagerSpecies + 1) {
                return 4.0f;
            }
            if (species == Tomulo::Npc::VillagerSpecies + 2) {
                return 0.48f;
            }
            if (species == Tomulo::Npc::VillagerSpecies + 3) {
                return 0.12f;
            }
            return species < 21 ? heights[species] : 0.65f;
        }
        // What it is called (for the log and for what killed a player).
        inline const char* speciesName(uint8_t species) {
            static const char* const names[] = {"chicken", "cow", "duck", "frog", "Krikkenkakkelkookel", "sheep", "wolf", "horse", "unicorn", "pig", "crocodile",
                                                "dolphin", "shark", "whale", "octopus", "crow", "eagle", "chimera", "manticore", "Scylla", "griffin"};
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                return beast->name;
            }
            if (Tomulo::Npc::person(species)) {
                return Tomulo::Npc::name(species);
            }
            if (species == Tomulo::Npc::VillagerSpecies + 1) {
                return "the Majestic Owl";
            }
            if (species == Tomulo::Npc::VillagerSpecies + 2) {
                return "owl";
            }
            if (species == Tomulo::Npc::VillagerSpecies + 3) {
                return "koi";
            }
            return species < 21 ? names[species] : "animal";
        }
        // The birds (Net::Species::Crow and Eagle): they fly.
        inline bool bird(uint8_t species) { return species == 15 || species == 16 || species == Tomulo::Npc::VillagerSpecies + 2; }
        // The owl (Net::Species::Owl): a bird of the night that perches in the trees.
        inline bool owl(uint8_t species) { return species == Tomulo::Npc::VillagerSpecies + 2; }
        // The koi (Net::Species::Koi): a fish put back in a pond; it swims just under the top of the water (KoiDraft below it).
        inline bool koi(uint8_t species) { return species == Tomulo::Npc::VillagerSpecies + 3; }
        constexpr float KoiDraft = 0.3f;
        // The kinds of koi, as the fish-keepers know them: kohaku, sanke, showa, ogon, utsuri, asagi, tancho, benigoi, chagoi
        // and bekko. Each koi's kind and size come from its pet number (kept in the world file), in the byte the snapshot
        // calls its growth: the size in the high four bits (6 to 15 of 15, so 0.64 to 1 of full), the kind in the low four.
        constexpr int KoiKinds = 10;
        inline const char* koiKindName(int kind) {
            static const char* names[KoiKinds] = {"Kohaku", "Sanke", "Showa", "Ogon", "Utsuri", "Asagi", "Tancho", "Benigoi", "Chagoi", "Bekko"};
            return names[kind < 0 || kind >= KoiKinds ? 0 : kind];
        }
        inline uint8_t koiByte(uint64_t pet) {
            const uint32_t h = static_cast<uint32_t>((pet * 2654435761u) >> 7);
            const uint32_t kind = h % KoiKinds, level = 6 + (h / KoiKinds) % 10;
            return static_cast<uint8_t>(level * 16 + kind);
        }
        // A bird in the air: no blade reaches it there (only an arrow), and nobody bumps into it.
        inline bool flying(const Chicken& chicken) { return bird(chicken.species) && chicken.flight != Flight::Grounded && !chicken.dead; }
        // How close (meters, to the middle of its body) an arrow must pass to strike it: a flying bird's spread wings
        // make it a wider mark than its body (an eagle's are two meters across).
        inline float arrowRadius(const Chicken& chicken) { return flying(chicken) ? (chicken.species == 16 ? 1.0f : owl(chicken.species) ? 0.6f : 0.5f) : bodyRadius(chicken.species) + 0.1f; }
        // How a kind of bird lives: how many come near a player by day (none at night: those about come down and sit it
        // out), and only one try in odds finds any; how many fly together; their speed in the air, hopping on the ground,
        // climbing and turning (degrees a second); how high they wheel over the ground and how wide; how near a player may
        // come to them on the ground before they take off; how long they wheel round one spot (and sit on the ground)
        // before the flock does something else, and the chance it comes down then.
        struct BirdKind {
            size_t wanted;
            int odds;
            int flockSmallest;
            int flockLargest;
            float flySpeed;
            float hopSpeed;
            float climbSpeed;
            float turnSpeed;
            float lowest;
            float highest;
            float radiusSmallest;
            float radiusLargest;
            float wary;
            float wheelSeconds;
            float groundSeconds;
            float landOdds;
        };
        // (Crows for any species that is not a bird.)
        const BirdKind& birdKind(uint8_t species);
        // The animals of deep water (dolphins, sharks, whales, octopuses): they never leave it.
        inline bool seaAnimal(uint8_t species) { return (species >= 11 && species <= 14) || species == 19; }
        // How deep the water must be where one swims (meters), and where its middle is, under the surface (the octopus
        // sits on the bottom instead: its middle is a little over the ground).
        inline float seaDepth(uint8_t species) { return species == 13 ? 4.0f : species == 19 ? 3.0f : species == 12 ? 2.0f : 1.5f; }
        inline float seaDraft(uint8_t species) { return species == 13 ? 0.75f : species == 19 ? 0.5f : species == 12 ? 0.4f : 0.32f; }
        // An octopus keeps to water no deeper than this, where swimmers come.
        constexpr float OctopusMaxDepth = 4.0f;
        // What a player can ride on (Net::Species): a horse, a unicorn, a cow, a pig, a sheep, a wolf and the beasts with
        // a back to sit on, as the World::Mount it is, and back (Mount::None for the rest; Net::Species::Chicken for
        // Mount::None, never asked).
        inline uint8_t mountSpecies(Tomulo::World::Mount mount) {
            using Tomulo::Beasts::speciesNamed;
            static constexpr uint8_t species[] = {
                0, 7, 8, 1, 9, 5, 6, speciesNamed("tarpan"), speciesNamed("zebra"), speciesNamed("reindeer"), speciesNamed("camel"),
                speciesNamed("moose"), speciesNamed("elephant"), speciesNamed("ostrich"), speciesNamed("yak"), speciesNamed("brown bear"),
                speciesNamed("polar bear"), speciesNamed("mountain goat"), speciesNamed("giant tortoise"), speciesNamed("rhinoceros"), 20 /* Net::Species::Griffin */
            };
            static_assert(sizeof(species) == static_cast<size_t>(Tomulo::World::Mount::Count), "a species for every Mount");
            const size_t kind = static_cast<size_t>(mount);
            return kind < sizeof(species) ? species[kind] : 0;
        }
        inline Tomulo::World::Mount mountKind(uint8_t species) {
            for (int kind = 1; kind < static_cast<int>(Tomulo::World::Mount::Count); kind++) {
                if (mountSpecies(static_cast<Tomulo::World::Mount>(kind)) == species) return static_cast<Tomulo::World::Mount>(kind);
            }
            return Tomulo::World::Mount::None;
        }
        inline bool rideable(uint8_t species) { return mountKind(species) != Tomulo::World::Mount::None; }
        // Whether what a player rides flies (World::ride's flying): a griffin, or an animal bred with the wings of a flyer
        // (a horse with a griffin's, an eagle's or a drake's: not a chicken's, a duck's or an ostrich's, which cannot lift
        // anyone). wings: Breeding::Tag::wings (NoHead: its own).
        bool mountFlies(uint8_t species, uint8_t wings);
        // The coat of an animal (World::CoatKinds of them: a horse is bay, chestnut, black or grey), from its id, so the
        // server and every client agree without sending it. One sheep in sixteen is black.
        inline int coatOf(uint32_t id) { return static_cast<int>(((id * 2654435761u) >> 13) & 3u); }
        inline bool blackSheep(uint32_t id) { return ((id * 2246822519u) >> 20) % 16u == 0u; }
        // How much a place (meters) is a hotspot of a species that lives in them (sheep, wolves, horses, unicorns): 0 not
        // at all, up to 1 in the middle of one. Smooth over hundreds of meters and the same for a seed; 0 for the others.
        float habitat(uint8_t species, double x, double z, uint32_t seed);

        // The nearest point to (x, z) whose raw habitat noise for a species is over its threshold (the hotspot's shape
        // before the day/night and snow rules are applied), searched outward up to maxRadius meters. Returns false (and
        // leaves found untouched) if none is that near, or if the species has no habitat at all.
        bool nearestHotspot(uint8_t species, double x, double z, uint32_t seed, float maxRadius, glm::dvec2& found);

        // What a player gets from a dead animal, per kind of loot (Terrain::lootItem(kind) is its item).
        struct Loot {
            uint32_t pieces[Tomulo::Terrain::LootKinds] = {};
            // (Terrain::CoinLoot: coins, Flock::coinsFor.)
        };

        // A player the animals can see: where it stands, where it looks (degrees, as PlayerInput::yaw) and whether its feet
        // are on the ground. And a blow an animal struck a player with: a cow's ram, or one of the boss's attacks. It
        // takes damage of the player's health (before shields and armour) and throws it away from from (m/s), and up.
        // How high over the terrain (meters, from the feet) a player is in the air for a griffin (Target::aloft): above
        // the top of a jump (World::JumpSpeed, about 1.4 m), so standing 2 m up on anything counts.
        constexpr float AloftHeight = 1.75f;
        struct Target {
            uint32_t id = 0;
            glm::dvec3 position = glm::dvec3(0.0);
            float yaw = 0.0f;
            bool grounded = true;
            // In a parcel where nobody fights: the wolves do not hunt it.
            bool safe = false;
            // A player of another server of a cluster: the animals here see it (flee, hunt, stay near it), but it brings no
            // new ones (its own server does) and wakes no lair.
            bool remote = false;
            // More than AloftHeight over the terrain (or the water on it), however they got there: on a flying mount, on
            // something built, on a ledge of placed pieces. The only players a griffin goes for unprovoked. One of another
            // server's is taken to be on the ground.
            bool aloft = false;
            // Its combat level (Skills::combatLevel; 0 not known yet): an animal of a lower level does not go for it unprovoked
            // (fearsome, chickens.cpp), though it still fights back when struck.
            int combatLevel = 0;
            // Aboard a boat (rowing one or sitting in one), or standing well over the water (a moored ship's deck, a pier): what
            // lives in the water (a shark, a whale, an octopus, a crocodile) does not reach it.
            bool afloat = false;
        };
        struct Ram {
            uint32_t animal = 0;
            uint32_t player = 0;
            float damage = 0.2f;
            glm::dvec3 from = glm::dvec3(0.0);
            float throwSpeed = 14.0f;
            float lift = 4.5f;
        };
        // News of a boss for the players near: it woke, it is enraged, it called its kind in (the owl's griffins), or a player
        // killed it. species: which boss.
        struct Shout {
            enum class Kind : uint8_t { Wake, Enrage, Slain, Call };
            Kind kind = Kind::Wake;
            uint8_t species = 4;
            uint32_t animal = 0;
            uint32_t player = 0;
            glm::dvec3 position = glm::dvec3(0.0);
        };

        // A dungeon room's furnishings (Server::furnishDungeon puts them), laid out here so a probe sees the same: every
        // one that stands on the floor is flush with the walls (and the heaps flush with each other), so no gap a beast
        // could be put or pushed into is left behind them. role: 1 the raid (or solo) reward chest, 2 a loot chest.
        struct DungeonDecor {
            std::string asset;
            double x = 0.0, z = 0.0;
            float yaw = 0.0f, lift = 0.0f;
            int role = 0;
        };
        void dungeonDecor(const Tomulo::Terrain::DungeonRoom& room, const std::function<float(float, float)>& uniform, std::vector<DungeonDecor>& out);

        // The beasts of this level and over seldom drop the boss metals' arms and armour (Flock::loot), this likely a kill (%).
        constexpr int BossArmsLevel = 300;
        float bossArmsChance(int level);
        // A monster: a chimera beast (Beasts::Beast::chimera), the chimera, the manticore or the scylla. They drop three times
        // the coins (Flock::coinsFor) and, rarely, a land parcel.
        bool monster(uint8_t species);
        // The land parcel a looted monster or boss drops (Server::handleLoot gives it to the looter, unplaced, like /give
        // parcel): its radius in meters for roll (0 to 100), or 0 for none. A monster drops one 0.25 % of the time at level 1,
        // up to 1.5 % from level 500 on: radius 8 m, 12 m from level 200, 16 m from level 400. A boss gives each looter one
        // 10 % of the time, radius 16 m. Anything else never drops one.
        float parcelDrop(uint8_t species, float roll);

        class Flock {
            public:
                // Animals near a player (within NearRadius) the flock tries to keep, and the most there are in all.
                static constexpr size_t WantedChickens = 6;
                static constexpr size_t WantedCows = 2;
                // Where there is water near the player.
                static constexpr size_t WantedDucks = 3;
                static constexpr size_t WantedFrogs = 3;
                static constexpr size_t WantedPigs = 2;
                static constexpr float PigWalkSpeed = 0.6f;
                static constexpr float PigFleeSpeed = 3.8f;
                static constexpr size_t WantedCrocodiles = 2;
                // The chimera: how many near a player who is in the dark (under a roof), how fast it walks and charges, and how
                // far off it notices prey.
                static constexpr size_t WantedChimeras = 2;
                static constexpr float ChimeraWalkSpeed = 1.08f;
                static constexpr float ChimeraChargeSpeed = 5.85f;
                static constexpr float ChimeraSense = 16.0f;
                // The manticore: one near a player who is deep down (25 m of ground over him), slow to walk and fast to charge.
                static constexpr size_t WantedManticores = 1;
                static constexpr float ManticoreWalkSpeed = 0.9f;
                static constexpr float ManticoreChargeSpeed = 6.1f;
                static constexpr float ManticoreSense = 18.0f;
                // Scylla: one near a player at deep water, only one try in ScyllaOdds finds a place for it.
                static constexpr size_t WantedScyllas = 1;
                static constexpr int ScyllaOdds = 5;
                static constexpr float ScyllaSwimSpeed = 1.62f;
                // The griffin: one near a player on high ground (from GriffinMinGround meters up), by day and by night; and
                // WantedNestGriffins round a sky island's nest (Terrain::SkyIsland) within NestReach of a player (along x and z,
                // and NestRise up or down), circling over it: they keep to the island's height even off its edge.
                static constexpr size_t WantedGriffins = 1;
                static constexpr size_t WantedNestGriffins = 3;
                static constexpr float NestReach = 140.0f;
                static constexpr float NestRise = 120.0f;
                static constexpr float GriffinMinGround = 25.0f;
                static constexpr float GriffinCruiseSpeed = 7.2f;
                static constexpr float GriffinRetreatSpeed = 8.1f;
                static constexpr float GriffinDiveSpeed = 6.1f;
                static constexpr float GriffinSense = 35.0f;
                static constexpr float CrocodileWalkSpeed = 0.5f;
                static constexpr float CrocodileChargeSpeed = 5.0f;
                // A crocodile bites this close, then waits this long; it goes for a player this close (any time of day, not
                // one safe in a parcel) and gives up the chase sooner than a cow (it keeps near its water).
                static constexpr float CrocodileReach = 1.9f;
                static constexpr float CrocodilePause = 1.6f;
                static constexpr float CrocodileSense = 10.0f;
                static constexpr float CrocodileGiveUp = 25.0f;
                // Sea animals: how many near a player (where the water is deep enough for them), how they swim, and how they
                // go for a player (sense, give up, speed, reach and pause, as the crocodile).
                static constexpr size_t WantedDolphins = 3;
                static constexpr size_t WantedSharks = 1;
                static constexpr size_t WantedWhales = 1;
                static constexpr size_t WantedOctopuses = 1;
                // Only one try in this many finds a whale.
                static constexpr int WhaleOdds = 4;
                static constexpr float DolphinSwimSpeed = 2.0f;
                // Sea animals stay at most 90% of a boat's top speed (World::BoatSpeed 2.6 x Sailing 99's 1.5 = 3.9 m/s): 3.51.
                static constexpr float DolphinFleeSpeed = 3.51f;
                static constexpr float SharkSwimSpeed = 1.26f;
                static constexpr float WhaleSwimSpeed = 0.9f;
                static constexpr float OctopusCrawlSpeed = 0.27f;
                static constexpr float DuckSwimSpeed = 0.45f;
                static constexpr float KoiSwimSpeed = 0.3f;
                static constexpr float DuckFleeSpeed = 2.6f;
                static constexpr float FrogHopSpeed = 1.1f;
                static constexpr float FrogFleeSpeed = 2.2f;
                // The animals of the hotspots: how many may be near a player in the middle of one of theirs, by day and by
                // night (habitat scales it down toward a hotspot's edge), and how many come together (a herd, a pack).
                static constexpr size_t WantedSheepDay = 7;
                static constexpr size_t WantedWolvesDay = 1;
                static constexpr size_t WantedWolvesNight = 5;
                static constexpr size_t WantedHorsesDay = 5;
                static constexpr size_t WantedUnicornsNight = 1;
                // Only one try in this many at a night in a unicorn's hotspot finds one.
                static constexpr int UnicornOdds = 6;
                static constexpr float SheepWalkSpeed = 0.6f;
                static constexpr float SheepFleeSpeed = 3.6f;
                static constexpr float WolfWalkSpeed = 0.99f;
                static constexpr float WolfChargeSpeed = 6.1f;
                static constexpr float HorseWalkSpeed = 1.0f;
                static constexpr float HorseFleeSpeed = 7.0f;
                static constexpr float UnicornFleeSpeed = 9.0f;
                // A wolf bites this close, then waits this long; at night it hunts a player this close (one not in a safe
                // parcel). The wolves and beasts this close to one of their kind that is hit join the fight (a raid's beasts
                // within PackDistance, their room's), and a skittish beast's herd within PackDistance bolts with it.
                static constexpr float BiteReach = 1.5f;
                static constexpr float BitePause = 1.3f;
                static constexpr float HuntDistance = 16.0f;
                static constexpr float PackDistance = 25.0f;
                static constexpr float JoinDistance = 12.0f;
                // How far apart (meters, from the first one, more for a big one) the packs that fight come: the wolves and
                // the beasts that are not skittish. Close together they all went for a player at once.
                static constexpr float FightersApartLow = 10.0f;
                static constexpr float FightersApartHigh = 18.0f;
                // A new one (each of a herd) comes no closer than this (meters) to an animal of another kind; in a cave, in
                // the dark, this much (the spots there are few). Three kinds came on the same spot.
                static constexpr float KindsApart = 22.0f;
                static constexpr float CaveKindsApart = 10.0f;
                // The beasts out in the land (not the cave ones) come at camps (Flock::Camp): one at most in each square of
                // CampCell meters, at a spot in the middle CampJitter of it, of one of the kinds whose hotspots are there, the
                // same for a seed. A camp within CampReach of a place with players and no nearer than CampNearest to it gets
                // its herd when none of it is about, and each one of it killed again there CampRespawnSeconds after it died.
                // One with no room for its herd now is not tried again for CampRetrySeconds; one nobody came near for
                // CampForgetSeconds is forgotten (found again the same).
                static constexpr float CampCell = 48.0f;
                static constexpr float CampJitter = 0.5f;
                static constexpr float CampReach = 75.0f;
                static constexpr float CampNearest = 20.0f;
                static constexpr double CampRespawnSeconds = 30.0;
                static constexpr double CampRetrySeconds = 30.0;
                static constexpr double CampForgetSeconds = 600.0;
                // Each place with players gets a new animal this often (when some kind is short there), trying this many
                // kinds before it gives up till the next time.
                static constexpr float SpawnSeconds = 0.75f;
                // A place gets new animals only once the terrain's tiles this far round it are made (when the terrain makes
                // them ahead on other threads, Field::preparing: the server, Server::AnimalTilesRadius): a player new to a
                // place far from everyone had his animals' spots looked for on the tick, each making a tile there.
                static constexpr float GroundReadyRadius = 80.0f;
                static constexpr int SpawnTries = 4;
                // The animals' share of the time of the thread that updates them (Flock::update, the server's tick) at most
                // (budget): over it, fewer are wanted everywhere (density, down to MinDensity), under DensityRecover of it
                // more again, a second at a time. (Many players far apart, each with its own animals, took the whole tick.)
                static constexpr float DefaultBudget = 0.2f;
                // An update longer than this (seconds) is told on the log, part by part.
                static constexpr double SlowUpdateSeconds = 0.15;
                static constexpr double SlowLairsMs = 100.0;
                static constexpr float MinDensity = 0.1f;
                static constexpr float DensityRecover = 0.7f;
                // With fewer animals than this to step alone the runner is not called; nor for a room's open floor
                // (openFloorOf) of fewer squares than this.
                static constexpr size_t ParallelAnimals = 64;
                static constexpr int ParallelFloorSquares = 256;
                // The hunters' prey is looked for by squares of this (meters; a hunter looks 14 m round it at most).
                static constexpr float PreyCell = 16.0f;
                // Only one try in this many for a chicken, a sheep, a cow, a pig brings any (they would fill the turns the
                // beasts get: a player on the move saw several times as many as before SpawnSeconds was each place's).
                static constexpr int ChickenOdds = 10;
                static constexpr int SheepOdds = 12;
                static constexpr int CowOdds = 3;
                static constexpr int PigOdds = 3;
                // The forest beasts live where the woods are this thick too (Trees::woodsChance, per mille), not only in
                // the forest hotspots.
                static constexpr int32_t WoodsChance = 550;
                // The highest ground a land animal comes to (the hills of the world's land reach over 100 m: a limit of 90 m
                // kept a fifth of it empty).
                static constexpr float HighestGround = 400.0f;
                // The beasts (Game/beasts.hpp): at most this many of them near one place. An animal on the ground (a bird
                // too, not one in the air, nor a griffin or the boss) farther than SleepRadius from every player, and
                // neither fighting nor fleeing, sleeps: it is not moved until someone comes near again (only the beasts
                // did, and the rest looking at the ground round them every tick was most of the animals' time).
                // (14 left a player walking out to level with a dozen spread over the 90 m round him.) Each kind may be
                // BeastsWantedFactor times its herd near a player in the middle of its hotspot.
                static constexpr size_t MaxBeastsNear = 30;
                static constexpr size_t BeastsWantedFactor = 2;
                // Over it, room for the first herd of a kind none of which is about (the one of the hotspot a player came to).
                static constexpr size_t BeastsReserved = 12;
                static constexpr float SleepRadius = 64.0f;
                // A wheeling bird looks for the ground under it again this often (seconds; it scanned down from up there
                // three times a tick).
                static constexpr float BirdFloorSeconds = 0.5f;
                // An animal reacts to the players this close (meters) only: past every sense (35 m), chase (45 m) and leader
                // (60 m) there is.
                static constexpr float NearPlayers = 100.0f;
                // About how long a flock of birds stays round a player before it flies off (0.6 to 1.6 times this).
                static constexpr float BirdStaySeconds = 60.0f;
                // After a flock comes to a place, no other comes there for this long (seconds): birds now and then.
                static constexpr float BirdRestSeconds = 300.0f;
                // A duck or a sea animal that stays where it is keeps to the water's top (its depth) this often (seconds).
                static constexpr float WaterKeepSeconds = 1.0f;
                static constexpr float NearRadius = 90.0f;
                // Players this close together share the animals around them: only one of them has the new ones come near
                // it, so a crowd has as many about as one player alone.
                static constexpr float ShareRadius = 60.0f;
                // An animal this far from every player is dropped.
                static constexpr float DespawnRadius = 170.0f;
                static constexpr float CorpseSeconds = 90.0f;
                static constexpr float WalkSpeed = 0.9f;
                // Hunters' charge speeds are kept under a sprinting player's (World::PlayerSpeed * SprintSpeed = 6.4 m/s,
                // about 5% margin) so one can run from them; at sea, where nobody sprints, they were slowed by 10%.
                static constexpr float RunSpeed = 4.2f;
                static constexpr float CowWalkSpeed = 0.7f;
                static constexpr float CowChargeSpeed = 5.85f;
                // A cow rams a player this close, then waits this long before the next ram; it gives up after RageSeconds, or
                // when the player is more than GiveUpDistance away.
                static constexpr float RamReach = 1.9f;
                static constexpr float RamPause = 2.2f;
                static constexpr float RageSeconds = 14.0f;
                static constexpr float GiveUpDistance = 45.0f;
                // The boss: a player within LairReach of its room (and on its level) wakes the lair, it lies dead this long,
                // and its lair stays empty this long after it was killed.
                static constexpr float LairReach = 30.0f;
                static constexpr float BossCorpseSeconds = 300.0f;
                static constexpr float LairRespawnSeconds = 1800.0f;

                explicit Flock(const Tomulo::Terrain::Field& terrain);
                // Moves them, drops the far ones and adds new ones near the players. The cows that reached a player are added to rams.
                // others: the animals of the other servers of a cluster, counted with these when new ones are wanted (a place
                // where players of several servers meet has the animals of one).
                void update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams, const std::vector<Chicken>* others = nullptr);
                // Ids from Net::ChickenIdBase + base, the counter masked with mask (each server of a cluster has its own range).
                void setIdRange(uint32_t base, uint32_t mask);
                // Bosses come to their lairs (true by default): in a cluster on one server only, so a lair has one.
                void setLairs(bool on);
                // Runs job(i) for every i in [0, count) on several threads at once (the server's movers, the terrain set to be
                // read from them; each job steps one animal that moves only itself). Unset: one after another, here.
                using Runner = std::function<void(size_t, const std::function<void(size_t)>&)>;
                Runner runner;
                // The share of the time the animals may take (DefaultBudget), and how many of them are wanted now, 0 to 1 of
                // the full numbers (density: kept so by the budget).
                float budget = DefaultBudget;
                float density = 1.0f;
                // Set by the server for an update while its steps are catching up: what can wait (a raid's beasts put down,
                // the lairs looked at, new animals) waits for the next update on time.
                bool hurry = false;
                // The update's time by part since the server last took it (seconds): stepping the animals, keeping them
                // apart, the despawns, pets and lairs, the new ones.
                std::array<double, 4> partSeconds{};
                // The stepping's own (seconds): what comes before it, the animals stepped on the threads together, and those
                // stepped here one after another; how many were stepped together, and those in turn by species.
                std::array<double, 3> stepSplit{};
                uint64_t steppedTogether = 0;
                std::array<uint64_t, 256> inTurnSpecies{};
                // The new ones' own (for --stats): the time before the places' turns (seconds), and each kind's tries (the camps'
                // herds as kind 255): their time, how many, how many brought one.
                double spawnPlacesSeconds = 0.0;
                std::array<double, 256> spawnSeconds{};
                std::array<uint32_t, 256> spawnTries{};
                std::array<uint32_t, 256> spawnMade{};
                const std::vector<Chicken>& all() const;
                Chicken* find(uint32_t id);
                // A hit of this much health taken by this player (standing at from; an arrow or not); true if it killed the animal.
                bool hit(Chicken& chicken, float damage, const Target& by, bool arrow = false);
                // A melee blow throws it back from from, at speed (meters a second) for a body of a man's width: a wide one
                // less (a cow two thirds, the biggest beasts a quarter), a small one no more. Not a boss, a tagged animal, a
                // bird in the air, a griffin or a sea animal; it slides along the ground and stops at a wall, a drop or the
                // edge of its room (nudge).
                void shove(Chicken& chicken, const glm::dvec3& from, float speed);
                // What share of a blow's throw an animal takes, and the most it slides at (meters a second: about a metre).
                static constexpr float MeleeShoveShare = 0.3f;
                static constexpr float MostShove = 4.5f;
                // Removes a dead animal and says what it dropped. A dead boss stays: each player takes a share of it once.
                Loot loot(Chicken& chicken, uint32_t looter);
                // Coins one of this species drops (Terrain::CoinLoot), by its combat level; random.
                uint32_t coinsFor(uint8_t species);
                // The news since the last call.
                std::vector<Shout> takeShouts();
                // Day or night (Fishing::nightAt): which animals of the hotspots come, and whether the wolves hunt.
                void setNight(bool isNight);
                // The fire to keep off and to burn in (Game/fire.hpp).
                void setFlames(const Tomulo::Fire::Flames* burning) { flames = burning; }
                // Takes a living horse or unicorn out of the flock for a rider (false if there is none by that id, or it is
                // dead), and puts one back at a place, facing yaw, when the rider gets off (a tagged one is at home there).
                bool takeMount(uint32_t id, Chicken& taken);
                void releaseMount(Chicken animal, const glm::dvec3& at, float yaw);
                // ---- Tagged animals (Game/breeding.hpp). They are never dropped: one farther than DespawnRadius from every
                // player rests (out of the list, not moved, in squares of RestCell meters) until someone comes within
                // WakeRadius of it again. ----
                static constexpr float WakeRadius = 150.0f;
                static constexpr float RestCell = 128.0f;
                // The Unix time now (growth, cooldowns), given each update by the server.
                void setTime(int64_t unixSeconds);
                int64_t time() const { return unixNow; }
                // Puts a tag on a living animal by that id (its number, name and owner; home where it stands now), or a new
                // name on one that has a tag already (the rest of it kept). False if there is none, it is dead or a raid's.
                bool tagAnimal(uint32_t id, const Tomulo::Breeding::Tag& tag);
                // A new number for a tagged animal, and the numbers from where the world file's left off.
                uint64_t newPetNumber();
                void setNextPet(uint64_t next);
                // Every tagged animal the flock has, awake or resting (not the ridden ones: their riders have them).
                void pets(std::vector<Tomulo::Breeding::Pet>& out) const;
                // The world file's tagged animals, resting where they were (the flock's are replaced).
                void adoptPets(const std::vector<Tomulo::Breeding::Pet>& list);
                // One tagged animal more, awake where it is put (the admins' /breed). Its id.
                uint32_t addPet(const Tomulo::Breeding::Pet& pet);
                // Every tagged animal of this owner gone, awake or resting (a Continuum world's koi, /continuum clear). How many.
                int removePets(const std::string& owner);
                // ---- Continuum encounters (Game/continuumencounter.hpp, the admins' /continuum run). A foe is put down on the
                // ground within spread of at (dry, no lava; tried again elsewhere, else 0), facing at: it goes for the nearest
                // player within FoeSense (whatever their level, by day and by night, a duck on land too), never runs from a
                // blow, and keeps after one out to FoeGiveUp. A creature that does not fight in Hiili fights as a foe all the
                // same (its blow by its size). A boss is as a dungeon's mini-boss (MiniBossToughness, MiniBossStrength). Its id.
                uint32_t summonFoe(uint8_t species, const glm::dvec3& at, float spread, uint32_t encounter, bool boss);
                // Every living foe of that encounter gone (the dead lie as long as any, to be looted). How many.
                int dismissFoes(uint32_t encounter);
                // A foe that got stuck brought round: put down again within spread of at as summonFoe puts one (its health
                // kept), looking for a player afresh. False if it is no foe, is dead, or no ground was found.
                bool bringFoe(uint32_t id, const glm::dvec3& at, float spread);
                static constexpr float FoeSense = 60.0f;
                static constexpr float FoeGiveUp = 90.0f;
                // The tagged animals that died since the last call.
                std::vector<Tomulo::Breeding::Pet> takeLostPets();
                // The night is over: every pair of grown tagged animals within Breeding::PairDistance of each other (neither
                // bred lately, both owned; one of its own make-up first, else of another: a hybrid's young, Breeding) may breed, by Breeding::breedChance of the mother's owner's level (levelOf; the
                // father's owner too must have the level). room says whether an owner may have one more (it is asked once
                // per birth, so it can count them). A newborn lies by its mother, rests if she does, and follows her about; it is
                // nobody's and has no name until a wooden tag goes on it (Breeding::unowned), and grown up untagged it is a
                // wild animal (restPets), dropped as they are when left behind.
                struct Birth {
                    Tomulo::Breeding::Pet young;
                    Tomulo::Breeding::Pet mother;
                    Tomulo::Breeding::Pet father;
                };
                std::vector<Birth> breed(const std::function<int(const std::string&)>& levelOf, const std::function<bool(const std::string&)>& room);
                // A player leads its tagged animals (owner: its name) to another place: the ones within LeadRadius of it (at), or
                // only the one called name (any case, within WakeRadius), walk after it from now on. stay lets go of every one
                // the player leads: each keeps near where it stands then (its new home). Both say how many. One whose leader
                // is gone (left the game) or got farther than LeadLost away stays where it is too.
                static constexpr float LeadRadius = 30.0f;
                static constexpr float LeadLost = 60.0f;
                int lead(uint32_t player, const std::string& owner, const glm::dvec3& at, const std::string& name);
                int stay(uint32_t player);
                // A grown tagged animal a player leads fights for it, if it is a hybrid (Breeding::hybrid) or of a kind that
                // fights (fightingOf: a griffin, a wolf, a cow, a beast that is not skittish): when an animal or a monster
                // goes after the player (raging at them, a woken boss after them: before its first blow), strikes the player
                // (a Ram), or the player strikes one (struckByPlayer), the ones following it go for that one
                // (within DefendRange of the player, for DefendSeconds after the last blow, or until it is dead) and strike it, their blows the player's (it keeps fighting the player, a
                // raid counts the player in). The blow is the strongest of its kinds' (Fighting::damage, a plain
                // DefendDamage if none fights) grown by the highest of their levels as a monster's is
                // (Skills::monsterDamageFactor), every DefendPause seconds. The foe strikes back at it as it would at a player:
                // a hybrid can die defending (its owner is told). A hurt tagged one heals whole in TagHealSeconds out of a fight.
                static constexpr float DefendRange = 25.0f;
                static constexpr double DefendSeconds = 8.0;
                static constexpr float DefendDamage = 0.1f;
                static constexpr float DefendPause = 1.2f;
                static constexpr float TagHealSeconds = 120.0f;
                // A hybrid's blow, by the kinds of its body, head and tail (for the probes too).
                static float defendDamage(uint8_t body, uint8_t head, uint8_t tail);
                // The player struck this animal: the ones it leads go for it (defend).
                void struckByPlayer(uint32_t player, uint32_t animal);
                // A player lets its tagged animal of that name (any case, within WakeRadius of at) go: it is wild again, as any
                // other (it may be left behind and dropped, hurt and killed), but a young one keeps growing and a hybrid stays
                // one. False if the player has none of that name near it; released is the animal as it was.
                bool release(const std::string& owner, const glm::dvec3& at, const std::string& name, Tomulo::Breeding::Pet& released);
                // Every tagged animal of owner's goes wild so, wherever it is (a deleted account, Server::deleteAccount). How many.
                int releaseAll(const std::string& owner);
                // The solid boxes of the placed objects (the ones players bump into, World::collectColliders): the animals
                // walk round them and fly over them. Looked up by grid square; rebuilt only when revision changes.
                void setObstacles(const std::vector<Tomulo::World::Box>& boxes, uint64_t revision);
                // The lights of the placed objects (torches, lanterns, campfires: GameObject::lightRadius): no animal that
                // hunts comes into the world within one's reach. Gathered again only when revision changes.
                void setLights(const Tomulo::Scene& scene, uint64_t revision);
                // Where a beast (Game/beasts.hpp) of this species lives nearest a point: the nearest point of its hotspots, on
                // its kind of land and far enough out of spawn for its level (Flock::beastGround), searched outward up to
                // maxRadius meters; found is on the ground there. (A cave beast's: the ground over the hotspot, its caves are
                // under it.) False if there is none that near, or it is no beast. For the admins' /tp.
                bool beastHome(uint8_t species, const glm::dvec3& from, float maxRadius, glm::dvec3& found) const;
                // ---- The people (people.cpp, Game/npc.hpp). Each comes into the flock when a player is within PeopleReach of
                // where the clock puts it (and goes as the animals go, farther than DespawnRadius from every player), and one
                // that dies comes again traderRespawn (villagerRespawn) seconds after it died. The other servers' (others) are
                // not put here too. ----
                static constexpr float PeopleReach = 120.0f;
                static constexpr double TraderRespawnSeconds = 1200.0;
                static constexpr double VillagerRespawnSeconds = 600.0;
                // Looked at this often (seconds).
                static constexpr float PeopleSeconds = 0.5f;
                double traderRespawn = TraderRespawnSeconds;
                double villagerRespawn = VillagerRespawnSeconds;
                // The walk of the trader of a square (made once, kept: Npc::traderRoute).
                const Tomulo::Npc::Route& traderRoute(int cellX, int cellZ);
                // The nearest trader's square within maxRadius of a point, and where its walk has it now (on the ground of the
                // seed: the land may have been dug there). False if none.
                bool nearestTrader(const glm::dvec3& from, float maxRadius, Tomulo::Npc::Person& person, glm::dvec3& at);
                // Whether that one is dead (and not come back yet).
                bool personGone(uint8_t species, const Tomulo::Npc::Person& person) const;
                // A player opened one of the people's trades (or traded, or asked for a quest): it stands still facing them for
                // HoldSeconds more (until let go, or the player is farther than HoldReach), then hurries back onto its walk.
                // let go: the player closed its trades.
                static constexpr float HoldSeconds = 90.0f;
                static constexpr float HoldReach = 7.0f;
                void holdPerson(uint32_t id, uint32_t player);
                void letPersonGo(uint32_t id, uint32_t player);
                // Christmas (Game/christmas.hpp): while it is on (the server says, Server::christmasOn), an elf stands on every
                // village's green and by the spawn, and Santa and his two elves at the grotto of each square, near the players as
                // the other people are; off, they are gone. Nothing hurts them (Flock::hit).
                void setChristmas(bool on) { christmasOn = on; }
                bool christmas() const { return christmasOn; }
                // The grottoes and the villages of the squares (made for the seed, kept).
                Tomulo::Christmas::Map& christmasMap();
                // The beast camp of a CampCell square (by its column and row): where its spot is, on the ground of the seed, and
                // its kind. False if it has none there (no beast's hotspot, water). For the quests (Server/serverquests.cpp).
                bool campAt(int64_t cx, int64_t cz, glm::dvec3& at, uint8_t& species) const;
                // ---- The dungeon raid (Game/boss.cpp): a dungeon a player is down in fills with packs of its beasts (the
                // dungeon chimeras, Beasts::Land::Dungeon, stronger the deeper) in its rooms, never in the boss's, and one
                // gatekeeper on each level. The lair stays shut (the server walls its doorways) until every gatekeeper is
                // dead, and is shut again while the boss fights. Empty for RaidResetSeconds, it is cleared and comes back
                // whole on the next visit. ----
                static constexpr double RaidResetSeconds = 600.0;
                // (Beasts alive at once in one raid; a room whose pack is all dead, with nobody near, gets a new one after
                // RaidRefillSeconds, so a dungeon can be farmed.)
                static constexpr size_t RaidMobsMost = 120;
                static constexpr double RaidRefillSeconds = 180.0;
                static constexpr float RaidLeash = 40.0f;
                static constexpr float RaidUnreachedSeconds = 5.0f;
                static constexpr int RaidChaseSearch = 2500;
                // Ways searched for chasing beasts in one update at most (each a few ms, a failed one up to ~60 ms).
                static constexpr int RaidSearchesPerUpdate = 2;
                static constexpr float MiniBossToughness = 4.0f;
                static constexpr float MiniBossStrength = 1.5f;
                // (Taken from by the raids' beasts stepped on several threads at once.)
                std::atomic<int> raidSearchBudget{RaidSearchesPerUpdate};
                struct RaidState {
                    uint64_t key = 0;
                    bool open = false;
                    bool fight = false;
                    int gatekeepersLeft = 0;
                    // A new raid (just filled): the server furnishes the dungeon and fills its chests.
                    bool fresh = false;
                    // A solo dungeon (no gatekeepers, a mini-boss), not a group raid.
                    bool solo = false;
                };
                std::vector<RaidState> raidStates();
                // The boss of a raid was slain: who fought it (hit it, or stood in its room then), and where.
                struct RaidCleared {
                    uint64_t key = 0;
                    std::vector<uint32_t> fighters;
                    glm::dvec3 at = glm::dvec3(0.0);
                    bool solo = false;
                    // The sky raid's (the Majestic Owl's, key its arena's: Terrain::skyArena).
                    bool sky = false;
                };
                std::vector<RaidCleared> takeRaidClears();
            private:
                // The people: when each that died comes again (by Npc::key), the traders' walks by square, and the clock they
                // walk by (the wall clock's seconds).
                struct PersonState {
                    double back = 0.0;
                };
                std::unordered_map<uint64_t, PersonState> peopleStates;
                std::unordered_map<int64_t, Tomulo::Npc::Route> traderRoutes;
                // (Who is about, here or on another server: made again each visit, its room kept.)
                std::unordered_set<uint64_t> peopleAbout;
                float peopleClock = 0.0f;
                double wallSeconds = 0.0;
                // Puts the people due near the players in the flock.
                void visitPeople(const std::vector<Target>& players, const std::vector<Chicken>* others);
                // Where the clock has one of the people now (x z, its ground found from fromY), the way it faces and whether it
                // walks. False if it has no place (a square with no walk, a plot with no village).
                bool personPlace(uint8_t species, const Tomulo::Npc::Person& person, float fromY, glm::dvec3& at, float& yaw, bool& walking);
                // One of the people not fighting or running walks where the clock has it (back to it first, after a fight or a
                // flight). True if that took its step.
                bool stepPerson(Chicken& chicken, float deltaTime, const std::vector<Target>& players);
                bool christmasOn = false;
                std::unique_ptr<Tomulo::Christmas::Map> christmasMade;
                uint32_t christmasSeed = 0;
                // Christmas's people due near the players (visitPeople).
                void visitChristmas(const std::vector<Target>& players, const std::function<bool(double, double, float)>& ready,
                                    const std::function<void(uint8_t, const Tomulo::Npc::Person&, const glm::dvec3&, float)>& bring);
                bool night = false;
                int64_t unixNow = 0;
                uint64_t nextPet = 1;
                // The tagged animals resting, by RestCell square, and the ones lost since takeLostPets.
                std::unordered_map<int64_t, std::vector<Chicken>> resting;
                std::vector<Tomulo::Breeding::Pet> lostPets;
                float restClock = 0.0f;
                static int64_t restKey(const glm::dvec3& at);
                // Moves the tagged ones nobody is near into resting, and wakes the resting ones somebody came near.
                void restPets(const std::vector<Target>& players);
                // A young tagged one near its mother: walks after her (true when that took its step).
                bool followMother(Chicken& young, float deltaTime);
                // A led one walks after its leader (true when that took its step).
                bool followLeader(Chicken& chicken, float deltaTime, const std::vector<Target>& players);
                // A led one that fights goes for whatever is after its leader, struck it, or its leader struck, lately (true when that took its step).
                // attackedBy: the foe of each player (by player id) its defenders go for, and when it was last after them (the flock's clock).
                bool defend(Chicken& chicken, float deltaTime, const std::vector<Target>& players);
                std::unordered_map<uint32_t, std::pair<uint32_t, double>> attackedBy;
                // Walks a tagged one toward a spot it keeps up with: standing when within near of it, trotting, and running
                // when it is far behind; never slower than the one it follows goes (pace, m/s: Flock::paceOf) and a little
                // faster while behind, up to FollowTopSpeed. False if it got nowhere.
                bool keepUp(Chicken& chicken, const glm::dvec2& spot, float near, float deltaTime, float pace);
                // How fast the one it follows (a leader, a mother) goes, from where that one was the last step
                // (Chicken::pacedFrom), smoothed over about a fifth of a second.
                static float paceOf(Chicken& chicken, const glm::dvec2& followed, float deltaTime);
                // The fastest a follower goes to keep up (a led one behind a galloping rider, a potion of swiftness).
                static constexpr float FollowTopSpeed = 20.0f;
                static Tomulo::Breeding::Pet petOf(const Chicken& chicken);
                uint32_t idBase = 0;
                uint32_t idMask = 0x3fffffffu;
                bool lairs = true;
                uint32_t newId();
                // Puts one animal of a species down at x, z (a spot spawnNear found), true if it fits there.
                bool placeAnimal(uint8_t species, double x, double z, float fromY);
                // The rest of a herd of herd round the first one (at x, z, on ground), from nearest to farthest meters from it.
                void placeHerd(uint8_t species, double x, double z, float ground, int herd, float nearest, float farthest);
                // Whether one fits there (placeAnimal's checks: its ground near fromY, gentle, dry, no trunk, no camp light
                // for a hunter), and its ground; and puts one that fits in the flock.
                bool fits(uint8_t species, double x, double z, float fromY, float& ground) const;
                bool placeFitted(Chicken& animal);
                // How many of a species may be near a player there now (by its habitat and the time of day).
                size_t wantedNear(uint8_t species, const glm::dvec3& at) const;
                // Whether a beast's kind of land (Beasts::Land) is at x, z with its ground at that height, far enough out of spawn
                // for its level (Beasts::nearestFromSpawn).
                bool beastGround(const Tomulo::Beasts::Beast& beast, double x, double z, float ground) const;
                // A herd (a pack, a lone one) of a beast comes into its hotspot near a player, out of sight (a cave one: in the dark near him).
                bool spawnBeasts(const glm::dvec3& player, uint8_t species);
                // The rest of a beast's herd round the first one put down at x, z (spread out for a pack that fights).
                void placeBeastHerd(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float ground);
                // A beast camp: its spot (on the ground), its kind (none: no beast's hotspot or no ground for one there), its
                // share in [0, 1) (it is about while under density), till when it is not tried (no room), when a place last
                // looked at it, how big its herd came and how many of it are alive (counted in the spawn pass alivePass), and
                // when each of the killed ones is due again (CampRespawnSeconds after it died; a herd is never bigger).
                struct Camp {
                    glm::dvec3 at = glm::dvec3(0.0);
                    uint8_t species = 0;
                    bool found = false;
                    float share = 0.0f;
                    double failedUntil = 0.0;
                    double seen = 0.0;
                    uint8_t herd = 0;
                    uint8_t alive = 0;
                    uint64_t alivePass = 0;
                    std::array<double, 8> due{};
                    uint8_t dues = 0;
                };
                // The key, spot and share of the camp of square cx, cz; and its kind and ground (from the seed and the
                // terrain, the same each time).
                glm::dvec2 campSpot(int64_t cx, int64_t cz, float& share) const;
                void findCamp(int64_t cx, int64_t cz, Camp& camp) const;
                // Which kind a camp of square cx, cz at that spot with its ground there is (0: none).
                uint8_t campKind(int64_t cx, int64_t cz, const glm::dvec2& spot, float ground) const;
                // One camp near a place (player) with no herd about and due gets its herd. True if one came.
                bool spawnAtCamp(const glm::dvec3& player);
                std::unordered_map<int64_t, Camp> camps;
                // A camp's herd being put down (apartFromKinds).
                bool campSpawning = false;
                uint64_t spawnPass = 0;
                float campForgetClock = 0.0f;
                // Whether a beast's herd may come at x, z near a player standing at fromY (its hotspot, its land, not far up
                // or down from him), and the ground there.
                bool beastSpot(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float fromY, float& ground) const;
                // Whether a player standing there has enough of such spots round him for spawnBeasts to find (for beastHome).
                bool roomFor(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float ground) const;
                const Tomulo::Terrain::Field& terrain;
                std::vector<Chicken> chickens;
                std::mt19937 random{std::random_device{}()};
                uint32_t nextId = 0;
                // Seconds of spawning; how many places' turns are due (update takes them a share each tick) and whose turn is
                // next; and per place (by the id of the player it is) when each kind last found no spot there: it is not
                // tried there again for SpawnRetrySeconds.
                static constexpr float SpawnRetrySeconds = 6.0f;
                // (Starting past SpawnRetrySeconds: none failed yet.)
                float spawnTime = 100.0f;
                float spawnShare = 0.0f;
                size_t spawnTurn = 0;
                std::unordered_map<uint32_t, std::array<float, 256>> spawnFailed;
                bool beastsCrowded = false;
                // The players by squares of SleepRadius, DespawnRadius and NearPlayers (indices), made again each update.
                SquareGrid nearGrid, farGrid, playerGrid;
                // The animals by squares of NearRadius for the spawn turns, and those come in this pass (kept, not made again).
                SquareGrid spawnGrid;
                // (In spawnGrid this flock's animals by their index, the other servers' over OthersFrom: spawnOthers, set for
                // the spawn turns.)
                static constexpr uint32_t OthersFrom = static_cast<uint32_t>(1) << 31;
                const std::vector<Chicken>* spawnOthers = nullptr;
                // Whether at (a spot spawnNear found for one of species) no animal of another kind is within apart meters
                // (by spawnGrid and spawnedThisPass; a bird or a griffin in the air does not count).
                bool apartFromKinds(uint8_t species, const glm::dvec3& at, float apart) const;
                // The bodies on the ground by 2 m squares (separate), kept from update to update.
                SquareGrid bodyGrid;
                std::vector<uint32_t> spawnedThisPass;
                // The update's own time this second, and the second's seconds (for budget and density).
                double spentSeconds = 0.0;
                float budgetClock = 0.0f;
                // The animals by squares of PreyCell (indices), made once an update when a hunter first looks for prey.
                std::unordered_map<int64_t, std::vector<uint32_t>> preyGrid;
                bool preyGridMade = false;
                // A wanted number now (density; a beast at least one where it is wanted at all).
                size_t scaled(size_t wanted, bool beast) const;
                // A kind that hunts other animals (Flock::huntAnimals): stepped on its own, not with the rest at once.
                static bool huntsAnimals(uint8_t species);
                float uniform(float low, float high);
                // Takes a tagged animal's tag off (release, releaseAll).
                void setWild(Chicken& chicken);
                bool spawnNear(const glm::dvec3& player, uint8_t species);
                // Ground an animal can stand on at x, z (reached from height y): false for water, a cliff and so on.
                bool standable(double x, double z, float fromY, float& ground) const;
                // Where a duck can swim (lake water deep enough; height: its waterline), and a frog can be (the shore and
                // shallow water: on the ground, or floating at the top of shallow water).
                bool swimmable(double x, double z, float& height) const;
                bool frogSpot(double x, double z, float fromY, float& height) const;
                // Where a crocodile can be: dry ground, the bottom of shallow water, or swimming (its back at the surface).
                bool crocodileSpot(double x, double z, float fromY, float& height) const;
                // Where a sea animal can swim (deep enough water for its kind; height: where its position goes), and
                // whether there is room for it all round (a whale needs a lot).
                bool seaSpot(uint8_t species, double x, double z, float& height) const;
                bool seaRoom(uint8_t species, double x, double z) const;
                // Birds (chickens.cpp). What a bird flies over at x, z: the ground (searched for down from fromY), or the
                // water over it.
                float birdFloor(double x, double z, float fromY) const;
                // Where a flock can come down near a point: open, dry, gentle ground with no tree, and no player near (false
                // if none was found).
                bool birdLanding(const BirdKind& kind, const glm::dvec2& near, float spread, float fromY, const std::vector<Target>& players, glm::dvec3& spot);
                // An owl's perch: on a branch of a grown tree near (where its bare trunk ends, half a meter out from it), away from
                // the players; false if there is none.
                bool owlPerch(const BirdKind& kind, const glm::dvec2& near, float spread, const std::vector<Target>& players, glm::dvec3& spot);
                // A point kept inside the world, margin meters from its edge.
                glm::dvec2 insideWorld(const glm::dvec2& point, float margin) const;
                // Moves a bird one step: flying, or (false) it is on the ground and walks as the others do.
                // near: a player within SleepRadius (else it does not look at the ground).
                bool stepBird(Chicken& bird, float deltaTime, const std::vector<Target>& players, bool near);
                // The bird's whole flock (the living ones with its band) does something together: takes off away from a
                // point (scared) or anywhere (rested); wheels round a new circle; comes down near a spot.
                void birdsTakeOff(const Chicken& bird, bool scared, const glm::dvec2& from);
                void birdsWheel(const Chicken& bird, const glm::dvec2& middle);
                void birdsLand(const Chicken& bird, const glm::dvec3& spot);
                // A flock of birds of a species comes flying near a player (spawnNear).
                bool spawnBirds(const glm::dvec3& player, uint8_t species);
                // The ground made (Field::tilesReady) within reach of a spot a new one may come to: a spot whose tiles are not
                // made yet is passed over (the ground looked at there was made on the tick, some tens of ms a spawn). Only
                // while spawning near the players (a beast's home looked for far off makes the ground it looks at).
                bool groundMade(double x, double z, float reach) const;
                // The ground made on the tile an animal is on and the eight round it (all it reads in a step): one whose
                // ground is not made waits where it is (its steps made the tiles on the tick, some tens of ms each).
                bool groundAround(Chicken& chicken) const;
                // The terrain's tile at a spot made (what a flyer reads under it: over one not made yet it goes as over
                // no ground).
                bool tileMade(double x, double z) const;
                bool spawningNear = false;
                // A dead bird in the air falls to the ground (or onto the water).
                void fallDead(Chicken& bird, float deltaTime);
                // How an animal that fights goes about it (nullptr for one that runs): how close a player must come for it to
                // go for them unprovoked (0: only whoever hits it; a wolf only at night), how far it chases, how fast, how close
                // it strikes and stops, the pause between strikes and the moment it backs off, and the blow (Ram).
                struct Fighting {
                    float sense;
                    float giveUp;
                    float charge;
                    float reach;
                    float close;
                    float pause;
                    float backOff;
                    float damage;
                    float throwSpeed;
                    float lift;
                };
                static const Fighting* fightingOf(uint8_t species);
                // How this one fights: its kind's (fightingOf), or as an encounter's foe (summonFoe) when it is one.
                static const Fighting* fightingFor(const Chicken& chicken);
                // Dry ground with no lava within spread of at (no more than 6 m above or below it) for a foe: summonFoe, bringFoe.
                bool foeSpot(const glm::dvec3& at, float spread, glm::dvec3& spot);
                // Whether a point has ground over it (within 40 m): no light there.
                bool inDark(const glm::dvec3& at) const;
                // Whether there is ground over a point from 15 m up to 25 m: deep under the surface.
                bool inDeep(const glm::dvec3& at) const;
                // The placed lights (setLights): where each shines from and how far it reaches.
                struct Light {
                    glm::dvec3 at;
                    float radius;
                };
                std::vector<Light> lights;
                uint64_t lightRevision = ~0ull;
                // Whether a point is within the reach of a placed light.
                bool inLight(const glm::dvec3& at) const;
            public:
                // An animal that goes for players unprovoked (a wolf, a crocodile, the monsters of the dark and the water):
                // it does not come into the world in the light. (The server's first-hunter hint: Server/serverhints.cpp.)
                static bool hunter(uint8_t species);
            private:
                // A griffin flies: it circles high, dives on a player or a small animal near it, strikes and climbs away.
                void stepGriffin(Chicken& chicken, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                // Whether a predator goes after this animal.
                static bool preyOf(uint8_t predator, uint8_t other);
                // A predator with no player to chase goes for the nearest animal it hunts. True if it spent this step on that.
                bool huntAnimals(Chicken& chicken, float deltaTime, const std::vector<Target>& players);
                // Where the animal can be at x, z, by its kind.
                bool canBe(const Chicken& chicken, double x, double z, float& height) const;
                // Lava burns an animal standing in it (Terrain::LavaBurnPerSecond of its full health a second, as it burns a
                // player) and it runs for the nearest ground that is not lava. True if it is in lava (it did that this step,
                // or burned to death).
                bool burnInLava(Chicken& chicken, float deltaTime);
                // A fire does the same, more slowly (Fire::BurnPerSecond). Null: none are known.
                const Tomulo::Fire::Flames* flames = nullptr;
                bool inFlames(const glm::dvec3& feet) const { return flames != nullptr && flames->burningAt(feet); }
                // Moves along a direction (unit, x z), turning aside up to 90 degrees if something is in the way; false if stuck.
                bool raidWalk(Chicken& chicken, const glm::dvec3& goal, float radius, float distance, float deltaTime);
                bool move(Chicken& chicken, glm::vec2 direction, float distance);
                // ---- Bodies apart: no two animals on the ground stand in each other (Flock::separate, after each update's
                // steps). Overlapping pairs are pushed apart along the line between them, each its share, never into a wall,
                // an object, a lair or out of a raid beast's room (nudge: that spot or none). ----
                bool nudge(Chicken& chicken, const glm::dvec2& by);
                void separate(float deltaTime);
                bool separates(const Chicken& chicken) const;
                // Where no other animal's body is (a raid mob's spawn, a beast put back home).
                bool spotFree(const glm::dvec3& at, float radius, uint32_t except = 0) const;
                // A random piece of a boss metal's arms or armour (Flock::loot of the beasts of BossArmsLevel and over).
                Tomulo::Terrain::ItemKind bossArmsDrop(int metal);
                // ---- Open floor: a dungeon room's 0.5 m squares where a body of a radius stands clear of the rock and of the
                // objects, and that join the room's biggest open stretch on foot (its doorways and middle; not a pocket behind
                // a crate). Flooded once per room, radius and obstacle revision. Every raid mob is put down, back home or
                // after the furnishing only there. ----
                struct OpenFloor {
                    // (A fingerprint of the objects in the room when it was looked at, openFloorOf.)
                    uint64_t revision = ~0ull;
                    glm::dvec2 origin = glm::dvec2(0.0);
                    int nx = 0, nz = 0;
                    std::vector<uint8_t> open;
                };
                std::unordered_map<uint64_t, OpenFloor> openFloors;
                const OpenFloor& openFloorOf(const glm::dvec2& center, const glm::vec2& half, float floor, float radius);
                // Whether the terrain's tiles of a dungeon's rooms are made (always, where the terrain does not make them
                // ahead); asks for those that are not (urgent: ahead of the rest).
                bool roomsReady(uint64_t key, bool urgent);
                std::unordered_set<uint64_t> roomsMade;
                // When a dungeon's rooms not yet made were last looked at (visitLairs): again only after RoomsRecheckSeconds,
                // and no more of them than RoomsCheckMs a visit.
                std::unordered_map<uint64_t, double> roomsCheckedAt;
                static constexpr double RoomsRecheckSeconds = 5.0;
                static constexpr double RoomsCheckMs = 3.0;
            public:
                bool onOpenFloor(const glm::dvec2& center, const glm::vec2& half, float floor, float radius, double x, double z);
                // A spot of open floor in the room, free of other bodies (false: none found).
                bool openSpot(const glm::dvec2& center, const glm::vec2& half, float floor, float radius, uint32_t except, glm::dvec3& spot);
                // After the dungeon is furnished (the obstacles given anew): each of its beasts not on open floor is moved to some.
                int resettleRaid(uint64_t key);
            private:
                // A chaser's own side of its prey (by its id), so several surround it rather than stack.
                glm::dvec3 besideTarget(const Chicken& chicken, const glm::dvec3& target, float reach) const;
            public:
                // (The last separate(): pairs that overlapped, and its time in ms.)
                int separatedPairs = 0;
                double separateMs = 0.0;
            private:
                // The players the animals walk around (set by update).
                const std::vector<Target>* solidPlayers = nullptr;
                bool blockedByPlayer(const Chicken& chicken, const glm::dvec2& to) const;
                // Placed objects: the boxes (copied), the indices of those reaching into each ObstacleCell square, and the
                // revision they are of.
                static constexpr float ObstacleCell = 4.0f;
                std::vector<Tomulo::World::Box> obstacles;
                SquareGrid obstacleGrid;
                uint64_t obstacleRevision = ~0ull;
                // Would a body (radius, height) with its feet there be inside an object's box? A box that low (a step) does
                // not count for a walker.
                bool inObstacle(const glm::dvec3& feet, float radius, float height, float stepUp) const;
                // Does an object stop the animal going there? Tested along the way (no thin wall slips between two steps).
                // One it is already in does not hold it, but it only gets out of it: it may not go deeper in, so it cannot
                // walk through it either.
                bool blockedByObject(const Chicken& chicken, const glm::dvec3& to) const;
                // The top of the highest upright object box under (x, z) no higher than top (a floor, a roof, a crate: the
                // animals stand on them), or NoGroundBelow less a metre where there is none.
                float objectFloor(double x, double z, float top) const;
                void step(Chicken& chicken, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);

                // The boss (boss.cpp). Seconds on the flock's clock, when each lair (Lair::key) may have its boss again, and
                // the news to tell.
                double clock = 0.0;
                float lairClock = 0.0f;
                std::map<uint64_t, double> lairEmptyUntil;
                struct Raid {
                    std::vector<uint32_t> mobs;
                    bool spawned = false;
                    bool fresh = false;
                    double emptySince = -1.0;
                    std::vector<uint32_t> fighters;
                    // Players in the boss's room (its blows scale down with more of them), and the waves of adds it called.
                    int inside = 1;
                    int waves = 0;
                    // Each room's pack (none: 0) and its beast, and since when the pack has been all dead (-1: not).
                    std::vector<uint8_t> packs;
                    std::vector<uint8_t> packSpecies;
                    std::vector<double> clearedAt;
                    double refillClock = 0.0;
                    // A solo dungeon's: its mini-boss's beast and since when it has been dead (-1: alive).
                    bool solo = false;
                    uint8_t miniBossSpecies = 0;
                    double miniBossGoneAt = -1.0;
                    // The beasts of a raid just come, put down RaidSpawnSeconds of each update (placePendingRaids) in the
                    // order they were planned: all at once, every room's open floor worked out, held the tick a third of
                    // a second. Its rooms as they were then; the lair stays shut till they are all down.
                    struct Pending {
                        size_t room = 0;
                        uint8_t species = 0;
                        bool gatekeeper = false;
                        bool miniBoss = false;
                    };
                    std::deque<Pending> pending;
                    std::vector<Tomulo::Terrain::DungeonRoom> rooms;
                };
                std::map<uint64_t, Raid> raids;
                std::vector<RaidCleared> raidClears;
                // The lairs near players now: no beast but the boss (and its adds) steps into one.
                std::vector<Tomulo::Terrain::Lair> activeLairs;
                std::vector<uint8_t> dungeonSpecies() const;
                void spawnRaid(uint64_t key, Raid& raid);
                void placePendingRaids();
                static constexpr double RaidSpawnSeconds = 0.004;
                void refillRaid(uint64_t key, Raid& raid, const std::vector<Target>& players);
                void spawnSolo(uint64_t key, Raid& raid, const std::vector<Tomulo::Terrain::DungeonRoom>& rooms, const std::vector<uint8_t>& species);
                void spawnMiniBoss(uint64_t key, Raid& raid, const Tomulo::Terrain::DungeonRoom& lair);
                bool raidMob(Raid& raid, uint64_t key, uint8_t species, const Tomulo::Terrain::DungeonRoom& room, bool gatekeeper, bool lairAdd = false);
                void summonAdds(Chicken& boss, int count);
                bool intoLair(const Chicken& chicken, const glm::dvec3& to) const;
                std::vector<Shout> shouts;
                // Puts a sleeping boss in the lairs players have come near.
                void visitLairs(const std::vector<Target>& players);
                void stepBoss(Chicken& boss, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                // ---- The sky raid (owl.cpp): the Majestic Owl asleep on its roost (Terrain::SkyIsland::roost) when a player comes
                // within OwlReach of its arena, on the island or near it in the air; its arena's raid (the fighters, how many are
                // in it, the waves of griffins it called) by the arena's key. ----
                static constexpr float OwlReach = 120.0f;
                static constexpr float OwlRise = 140.0f;
                std::map<uint64_t, Raid> skyRaids;
                void visitRoosts(const std::vector<Target>& players);
                void stepOwl(Chicken& owl, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                // Its griffins (at two thirds and one third of its health): count of them for its prey, nested over the arena.
                void callGriffins(Chicken& owl, int count);
                // A boss's raid (a dungeon's, or a sky arena's), nullptr for none.
                Raid* bossRaid(const Chicken& boss);
            public:
                // In a boss's room or arena, margin meters past its walls (a doorway; the air round an arena) and on its level.
                static bool inLair(const Tomulo::Terrain::Lair& lair, const glm::dvec3& at, float margin);
            private:
                // Where the boss can stand in its room (clear of the walls and the pillars), and the floor there.
                bool bossFits(const Chicken& boss, const glm::dvec2& at) const;
                float bossFloor(const Chicken& boss, const glm::dvec2& at) const;
                // Moves the boss along a direction (unit), sliding along a wall; false if it got nowhere.
                bool bossMove(Chicken& boss, const glm::vec2& direction, float distance);
                // Starts one of its moves (Net::BossState).
                void bossBegin(Chicken& boss, uint8_t move);
                // Strikes the players in reach with damage, once each during this move: within range meters of the boss and
                // within halfAngle degrees of where it faces (or of its back), on the ground only for a quake.
                void bossStrike(Chicken& boss, const std::vector<Target>& players, std::vector<Ram>& rams, float range, float halfAngle, bool behind,
                                float damage, float throwSpeed, float lift, bool groundedOnly);
        };
    }
}

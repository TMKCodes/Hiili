#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

namespace Tomulo {
    // Breeding: a wooden tag (Terrain::WoodenTagLoot, made at a crafting table from wood and wool) put on an animal with E names
    // it (the chat line opens for the name: /tag <name>), and the animal is the tagger's from then on. A tagged animal never
    // goes away: it is not left behind when everyone walks off (the flock keeps it resting where it was, Flock::rest, and the
    // world file keeps it over a restart, "pet" lines), it keeps near where it was tagged (home), it no longer goes for players
    // or other animals unprovoked, and no player can hurt it (its owner neither). Two grown tagged animals of a kind that spend the
    // night near each other (PairDistance) may breed when the day comes (breedChance, by the owner's Breeding level): a young
    // one is born by the mother, follows her about, and grows to full size over GrowSeconds (three weeks of the game's days).
    // Each kind takes a Breeding level to tag and to breed (levelFor), and both give Breeding xp.
    // Two of different kinds may breed too, more seldom and at a higher level (crossLevel, HybridShare): their young is a
    // hybrid, a chimera of the two. It is its mother's kind (her body and legs: how it moves, what it can carry, how much it
    // takes to kill) with its father's head, tail and wings (Tag::head, tail, wings: the client puts his kind's on her body,
    // ChickenView; a pig with a chicken's wings has them, a chicken with a pig's has none), a name of its own made of the two
    // (kindName: a rabbit with an elephant's head is a "rabhant"), and some of his kind's loot.
    // A hybrid breeds too, with its own kind or any other: every animal has four kinds in it, its body's, its head's, its
    // tail's and its wings' (a plain one its own four times), and the young of a hybrid has the body of the one parent or
    // the other, and the head, the tail and the wings each of the one or the other, at random; now and then (StrayChance)
    // one of the four comes from any of the kinds in the two instead. So a rabhant and a pig may have a rabbit with a pig's
    // head and an elephant's tail, or a pig with a rabbit's tail, and its young others again. One in ShinyChance hybrids is
    // born shiny: its coat shimmers (the client draws it so), and a shiny parent's young are shiny more often. No rendering
    // or networking code.
    namespace Breeding {
        // No head of another kind: not a hybrid.
        constexpr uint8_t NoHead = 255;
        // A tagged animal's own things, carried with it in the flock (Chickens::Chicken::tag), when ridden, and in the world file.
        struct Tag {
            // Its number, the same over restarts (0: a wild animal, untagged).
            uint64_t pet = 0;
            std::string name;
            // The player who tagged it. Empty for a young one born to tagged parents and not tagged yet (its name empty too):
            // kept like a tagged one while it grows (it stays, rests, follows its mother, is saved, cannot be hurt) but nobody's
            // until a wooden tag goes on it (unowned; the owner of its mother or father may tag it, anyone once neither is
            // about: Server::handlePetTag). Grown up untagged it is a wild animal (Flock::restPets).
            std::string owner;
            // When it was born (Unix seconds; 0: grown when it was tagged), its mother's number (0: none, or she is gone), and
            // when it last bred.
            int64_t born = 0;
            uint64_t mother = 0;
            // Its father's number (0: none, or born before fathers were kept). A parent and its young never breed (parentOf).
            uint64_t father = 0;
            int64_t bredAt = 0;
            // Where it keeps near (x, z): where it was tagged, let go after a ride, or born.
            glm::dvec2 home = glm::dvec2(0.0);
            // A hybrid's kinds besides its body's (Net::Species, the animal's own): whose head it has (NoHead: its own), whose
            // tail (NoHead: its head's kind's, as every hybrid had before the tail was kept apart) and whose wings (NoHead: its
            // own, as before wings were kept), and whether it was born shiny (only a hybrid is). Kept the shortest way:
            // setMakeup.
            uint8_t head = NoHead;
            uint8_t tail = NoHead;
            uint8_t wings = NoHead;
            bool shiny = false;
        };
        inline bool hybrid(const Tag& tag) { return tag.head != NoHead || tag.tail != NoHead || tag.wings != NoHead; }
        // The kinds of its head, its tail and its wings, by its body's kind (species) and its make-up.
        inline uint8_t headKind(uint8_t species, uint8_t head) { return head == NoHead ? species : head; }
        inline uint8_t tailKind(uint8_t species, uint8_t head, uint8_t tail) { return tail == NoHead ? headKind(species, head) : tail; }
        inline uint8_t wingsKind(uint8_t species, uint8_t wings) { return wings == NoHead ? species : wings; }
        inline uint8_t headKind(uint8_t species, const Tag& tag) { return headKind(species, tag.head); }
        inline uint8_t tailKind(uint8_t species, const Tag& tag) { return tailKind(species, tag.head, tag.tail); }
        inline uint8_t wingsKind(uint8_t species, const Tag& tag) { return wingsKind(species, tag.wings); }
        // Gives it these kinds of head, tail and wings (a head or wings of its own kind NoHead, a tail of its head's kind
        // NoHead), shiny only when it is a hybrid.
        void setMakeup(Tag& tag, uint8_t species, uint8_t head, uint8_t tail, uint8_t wings, bool shiny);
        // The same four kinds: a pair that breeds true (two of a plain kind, or two alike hybrids).
        inline bool sameMakeup(uint8_t a, const Tag& at, uint8_t b, const Tag& bt) {
            return a == b && headKind(a, at) == headKind(b, bt) && tailKind(a, at) == tailKind(b, bt) && wingsKind(a, at) == wingsKind(b, bt);
        }
        // Whether a kind's look has wings (Client/hybrid.hpp finds them among its parts): for what the chat says a hybrid is.
        bool winged(uint8_t species);
        inline bool unowned(const Tag& tag) { return tag.pet != 0 && tag.owner.empty(); }
        // Whether one is the mother or the father of the other (either way round): such a pair never breeds.
        inline bool parentOf(const Tag& a, const Tag& b) {
            return (a.pet != 0 && (b.mother == a.pet || b.father == a.pet)) || (b.pet != 0 && (a.mother == b.pet || a.father == b.pet));
        }
        // A tagged animal as the world file keeps it.
        struct Pet {
            Tag tag;
            uint8_t species = 0;
            glm::dvec3 position = glm::dvec3(0.0);
            float yaw = 0.0f;
        };

        // The Breeding level a kind takes to tag and to breed (Net::Species), 0 for one that cannot be tagged at all: the boss,
        // the chimeras, the birds of the air, the frogs, the crocodiles, the animals of deep water and the beasts of the caves
        // and dungeons. The farm animals come first (a chicken 1, a cow 8, a horse 15, a unicorn 70); a beast by its combat
        // level (a rabbit 7, a tarpan 16, an elephant 56, the megatherium 98).
        int levelFor(uint8_t species);
        inline bool tameable(uint8_t species) { return levelFor(species) > 0; }
        // Breeding xp for tagging one (the first tag only, not a new name) and for a birth (to the owner of each parent).
        float tagXp(uint8_t species);
        float breedXp(uint8_t species);
        // Two of different make-ups bred together (one or both a hybrid, or two kinds): the Breeding level it takes (ten over
        // the highest of all the kinds in the two, at most 99) and the share of a same-kind pair's chance it has. The xp for a
        // hybrid born: the kinds in it together.
        int crossLevel(uint8_t a, const Tag& at, uint8_t b, const Tag& bt);
        constexpr float HybridShare = 0.5f;
        float hybridXp(uint8_t species, const Tag& tag);
        // A hybrid's young: the chance its body, head, tail or wings come from any of the eight kinds in its parents instead
        // of the one parent's or the other's, and the chance it is shiny (by how many of its parents are: none, one, both).
        constexpr float StrayChance = 0.125f;
        constexpr float ShinyChance = 1.0f / 2048.0f;
        constexpr float ShinyParentChance = 1.0f / 64.0f;
        constexpr float ShinyParentsChance = 0.5f;
        inline float shinyChance(int shinyParents) { return shinyParents >= 2 ? ShinyParentsChance : shinyParents == 1 ? ShinyParentChance : ShinyChance; }
        // What a kind is called (Chickens::speciesName), or a hybrid of a body and a head: the front of the one's name and the
        // end of the other's ("rabbit" and "elephant": "rabhant"). By a make-up: the body and the head, or the tail when the
        // head is its own ("rabbit" with a wolf's tail: "rablf"), or the wings when both are, and "shiny " before a shiny one.
        std::string kindName(uint8_t species, uint8_t head = NoHead);
        std::string kindName(uint8_t species, uint8_t head, uint8_t tail, uint8_t wings, bool shiny);
        inline std::string kindName(uint8_t species, const Tag& tag) { return kindName(species, tag.head, tag.tail, tag.wings, tag.shiny); }
        // What it is made of, for the chat, the parts of each other kind together: "pig with chicken head, tail and wings",
        // "rabbit with elephant head and tail", "rabbit with elephant head and wolf tail", "chicken with pig head and tail, no
        // wings"; a plain one's kind. (Wings only of a winged kind, or lost.)
        std::string makeup(uint8_t species, const Tag& tag);

        // A young one grows to full size over this many seconds: three weeks of the game's days (Fishing::DayLengthSeconds).
        constexpr double GrowSeconds = 21.0 * 1200.0;
        // 0 just born to 1 grown (always 1 for one that was grown when tagged).
        float growth(const Tag& tag, int64_t now);
        inline bool grown(const Tag& tag, int64_t now) { return growth(tag, now) >= 1.0f; }
        // How big it is drawn, by its growth: a newborn is this much of a grown one's size.
        constexpr float NewbornSize = 0.4f;
        inline float sizeFor(float growth) { return NewbornSize + (1.0f - NewbornSize) * growth; }

        // Two of a kind breed only this close (meters) to each other when the night ends, and each at most once in
        // BreedCooldownSeconds (three of the game's days).
        constexpr float PairDistance = 12.0f;
        constexpr double BreedCooldownSeconds = 3.0 * 1200.0;
        // The chance a pair breeds when the night ends, by the owner's Breeding level against what the kind takes: a third
        // at the level it takes, up to four in five at 99.
        float breedChance(int ownerLevel, int needed);
        // The most tagged animals one player may have (tagging one more, or a birth past it, is refused).
        constexpr int MaxPetsPerOwner = 30;
        // A tagged animal wanders no farther than this from its home (meters); a young one keeps this close to its mother.
        constexpr float HomeRange = 10.0f;
        constexpr float FollowDistance = 2.5f;

        // Names: letters, digits, spaces and a few marks, at most NameLength (Sculpt::cleanName's rules).
        constexpr size_t NameLength = 20;
        std::string cleanName(const std::string& name);
        // What its young are called ("lamb", "calf", "foal", "cub" ...).
        const char* youngWord(uint8_t species);
    }
}

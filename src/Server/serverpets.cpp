// Tagged animals (Game/breeding.hpp): a wooden tag put on an animal names it and makes it its tagger's; the flock never drops
// it, the world file keeps it, and when a night ends the pairs of them that spent it together may breed. The Breeding skill
// gates each kind and grows with every tag and every birth.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "server.hpp"
#include "Game/fishing.hpp"
#include "Net/mapprotocol.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <map>

namespace Tomulo {
    namespace {
        int64_t unixNow() {
            return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        }
        // How often the flock's tagged animals are written into the world (where they stand, which ones there are).
        constexpr double PetSyncSeconds = 5.0;
    }

    void Server::petChat(const Player& player, const std::string& text) {
        if (player.peer == nullptr) {
            return;
        }
        Net::ChatMessage chat;
        chat.name = "Breeding";
        chat.text = text;
        send(player.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
    }

    void Server::grantXpByName(const std::string& name, Skills::Skill skill, double amount) {
        if (Player* online = findPlayerByName(name)) {
            grantXp(*online, skill, amount);
            return;
        }
        // Not here: it is waiting in the world file when they come back.
        Skills::Experience experience = world.getExperience(name);
        int level = 0;
        Skills::add(experience, skill, amount, level);
        world.setExperience(name, experience);
    }

    void Server::syncPets() {
        std::vector<Breeding::Pet> list;
        flock.pets(list);
        // The ridden ones are their riders' (Server::mountAnimal), where the rider is.
        for (const auto& entry : players) {
            const Player& player = entry.second;
            if (!player.riding || !Tomulo::Chickens::tagged(player.mount) || player.remote()) {
                continue;
            }
            Breeding::Pet pet;
            pet.tag = player.mount.tag;
            pet.species = player.mount.species;
            if (const Tomulo::GameObject* body = scene.findById(player.id)) {
                pet.position = body->transform.position;
                pet.yaw = body->transform.rotation.y;
            } else {
                pet.position = player.mount.position;
                pet.yaw = player.mount.yaw;
            }
            list.push_back(pet);
        }
        world.setPets(list);
    }

    void Server::handlePetTag(Player& player, const Net::PetTagMessage& request) {
        const Tomulo::GameObject* self = scene.findById(player.id);
        Tomulo::Chickens::Chicken* animal = flock.find(request.animal);
        const std::string name = Breeding::cleanName(request.name);
        if (self == nullptr || animal == nullptr || animal->dead) {
            petChat(player, "There is no living animal there to tag");
            return;
        }
        // A little more reach than the client's (a big animal's middle is far from its side).
        if (glm::distance(self->transform.position, animal->position) > Net::MeleeReach + Tomulo::Chickens::bodyRadius(animal->species) + 2.0f) {
            petChat(player, "Too far away: go closer to put the tag on");
            return;
        }
        if (name.empty()) {
            petChat(player, "A tag needs a name: letters, digits and spaces (/tag <name>)");
            return;
        }
        const std::string species = Breeding::kindName(animal->species, animal->tag);
        const int needed = Breeding::levelFor(animal->species);
        if (needed <= 0 || animal->raid != 0) {
            petChat(player, "A " + species + " will not take a tag");
            return;
        }
        // A new name for one's own, or a young one born to tagged parents and nobody's yet (claimed: the tag makes it the
        // tagger's), or a wild one.
        const bool claiming = Breeding::unowned(animal->tag);
        const bool renaming = Tomulo::Chickens::tagged(*animal) && !claiming;
        if (renaming && animal->tag.owner != player.name) {
            petChat(player, animal->tag.name + " is " + animal->tag.owner + "'s");
            return;
        }
        if (claiming) {
            // Only the owner of its mother or its father may (no taking the young out of someone's pen); anyone once
            // neither of them is a tagged animal any more.
            std::vector<std::string> keepers;
            for (uint64_t parent : {animal->tag.mother, animal->tag.father}) {
                auto found = parent != 0 ? world.getPets().find(parent) : world.getPets().end();
                if (found != world.getPets().end() && !found->second.tag.owner.empty()) {
                    keepers.push_back(found->second.tag.owner);
                }
            }
            if (!keepers.empty() && std::find(keepers.begin(), keepers.end(), player.name) == keepers.end()) {
                petChat(player, "This young " + species + " is " + keepers.front() + "'s to tag (its parent is theirs)");
                return;
            }
        }
        if (player.experience.level(Skills::Breeding) < needed) {
            petChat(player, "You need Breeding level " + std::to_string(needed) + " to tag a " + species);
            return;
        }
        uint32_t& tags = player.inventory.loot[static_cast<size_t>(Terrain::WoodenTagLoot)];
        if (tags == 0) {
            petChat(player, "You need a wooden tag (made at a crafting table from wood and wool)");
            sendInventory(player);
            return;
        }
        if (!renaming) {
            int owned = 0;
            for (const auto& entry : world.getPets()) {
                owned += entry.second.tag.owner == player.name && entry.second.species != Net::Species::Koi ? 1 : 0;
            }
            if (owned >= Breeding::MaxPetsPerOwner) {
                petChat(player, "You have " + std::to_string(owned) + " tagged animals already, the most anyone may have");
                return;
            }
        }
        Breeding::Tag tag;
        tag.pet = renaming || claiming ? animal->tag.pet : flock.newPetNumber();
        tag.name = name;
        tag.owner = player.name;
        if (!flock.tagAnimal(animal->id, tag)) {
            petChat(player, "It will not take a tag");
            return;
        }
        tags -= 1;
        world.setInventory(player.name, player.inventory);
        sendInventory(player);
        // (Xp for the first tag only: a new name is not more husbandry.)
        if (!renaming) {
            grantXp(player, Skills::Breeding, Breeding::tagXp(animal->species));
        }
        syncPets();
        // Everyone who sees it learns its new name with the next snapshot.
        for (auto& entry : players) {
            entry.second.petNamesSent.erase(animal->id);
        }
        petChat(player, renaming ? "Your " + species + " is called " + name + " now" : "You tag the " + species + ": " + name + " is yours, and stays (/follow leads it, /stay leaves it)");
        std::cout << "[server] " << player.name << (renaming ? " renamed a " : " tagged a ") << species << " " << name << std::endl;
    }

    void Server::handleMapPets(Player& player, double now) {
        if (player.peer == nullptr || now - player.mapPetsAt < 1.0) {
            return;
        }
        player.mapPetsAt = now;
        // The world's list is at most PetSyncSeconds old: where each stood then, resting ones and all. Not the koi (they keep
        // to their pond) and not the one under the player.
        Net::MapPetsMessage list;
        for (const auto& entry : world.getPets()) {
            const Breeding::Pet& pet = entry.second;
            if (pet.tag.owner != player.name || pet.species == Net::Species::Koi) {
                continue;
            }
            if (player.riding && player.mount.tag.pet == pet.tag.pet) {
                continue;
            }
            if (list.pets.size() >= Net::MaxMapPets) {
                break;
            }
            Net::MapPet shown;
            shown.name = pet.tag.name;
            shown.kind = Breeding::kindName(pet.species, pet.tag);
            shown.x = pet.position.x;
            shown.z = pet.position.z;
            list.pets.push_back(std::move(shown));
        }
        send(player.peer, Net::encode(list), Net::ReliableChannel, true);
    }

    void Server::releaseKoi(Player& player, const glm::dvec3& point) {
        const Tomulo::GameObject* self = scene.findById(player.id);
        const Terrain::ItemKind koiItem = Terrain::lootItem(Terrain::KoiLoot);
        float surface = 0.0f;
        if (self == nullptr || player.inventory.items(koiItem) < 1) {
            return;
        }
        const glm::vec2 flat(point.x - self->transform.position.x, point.z - self->transform.position.z);
        // (At the point, or in the deep water right beside it: the rim of a pond is shallow, Fishing::koiSpotNear.)
        glm::dvec3 spot = point;
        if (glm::length(flat) > Fishing::CastReach + 2.0f || !Fishing::koiSpotNear(terrain, spot.x, spot.z, Fishing::KoiDepth, surface)) {
            tellPlayer(player, "A koi needs water at least " + std::to_string(static_cast<int>(Fishing::KoiDepth * 100.0f)) + " cm deep: a lake, a pond or a river");
            return;
        }
        int mine = 0;
        for (const auto& entry : world.getPets()) {
            mine += entry.second.species == Net::Species::Koi && entry.second.tag.owner == player.name ? 1 : 0;
        }
        if (mine >= Fishing::MaxKoi) {
            tellPlayer(player, "You have " + std::to_string(mine) + " koi in the water already, the most anyone may have");
            return;
        }
        // Tagged as a pet of its own (nothing hurts it, the flock keeps it, the world file saves it), called "koi", where it went in.
        Breeding::Pet pet;
        pet.species = Net::Species::Koi;
        pet.tag.pet = flock.newPetNumber();
        pet.tag.name = "koi";
        pet.tag.owner = player.name;
        pet.tag.home = glm::dvec2(spot.x, spot.z);
        pet.position = glm::dvec3(spot.x, surface - 0.04f - Tomulo::Chickens::KoiDraft, spot.z);
        pet.yaw = self->transform.rotation.y + 180.0f;
        flock.addPet(pet);
        player.inventory.loot[static_cast<size_t>(Terrain::KoiLoot)] -= 1;
        world.setInventory(player.name, player.inventory);
        sendInventory(player);
        syncPets();
        tellPlayer(player, "The koi slips into the water and swims off");
        std::cout << "[server] " << player.name << " let a koi go in the water" << std::endl;
    }

    void Server::adminBreed(Player& player, const std::vector<std::string>& args) {
        const Tomulo::GameObject* self = scene.findById(player.id);
        if (self == nullptr) {
            return;
        }
        // A kind by its name, any case, spaces and underscores left out ("brown bear", "brown_bear", "BrownBear"); -1 for none
        // (or one that takes no tag, unless it is a flyer: its wings can be given to another kind).
        auto squash = [](const std::string& text) {
            std::string out;
            for (char c : text) {
                if (c != ' ' && c != '_' && c != '-') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return out;
        };
        auto flyerWings = [](uint8_t species) { return Breeding::winged(species) && species != Net::Species::Chicken && species != Net::Species::Duck; };
        auto kindNamed = [&](const std::string& words) {
            const std::string wanted = squash(words);
            for (int species = 0; species < Net::Species::Count; species++) {
                if (squash(Tomulo::Chickens::speciesName(static_cast<uint8_t>(species))) == wanted && (Breeding::tameable(static_cast<uint8_t>(species)) || flyerWings(static_cast<uint8_t>(species)))) {
                    return species;
                }
            }
            return -1;
        };
        auto join = [&](size_t from, size_t to) {
            std::string words;
            for (size_t i = from; i < to; i++) words += (words.empty() ? "" : " ") + args[i];
            return words;
        };
        // "shiny" first makes it shiny (a hybrid only). The words split into two kinds wherever each part names one (names of
        // two words: "brown bear elephant"), else three (a tail too: "cow pig wolf"), else four (wings too: "pig cow cow
        // chicken"), else all one kind. The head's kind gives what is not named.
        const bool shiny = !args.empty() && squash(args[0]) == "shiny";
        const size_t first = shiny ? 1 : 0;
        std::vector<int> kinds;
        // (The words from `from` on, as `parts` kinds more: the first way that works, into kinds.)
        std::function<bool(size_t, size_t)> split = [&](size_t from, size_t parts) {
            if (parts == 1) {
                const int kind = from < args.size() ? kindNamed(join(from, args.size())) : -1;
                if (kind >= 0) kinds.push_back(kind);
                return kind >= 0;
            }
            for (size_t to = from + 1; to < args.size(); to++) {
                const int kind = kindNamed(join(from, to));
                if (kind < 0) continue;
                kinds.push_back(kind);
                if (split(to, parts - 1)) return true;
                kinds.pop_back();
            }
            return false;
        };
        for (size_t parts : {2, 3, 4, 1}) {
            if (kinds.empty()) split(first, parts);
        }
        if (kinds.empty()) {
            tellPlayer(player, "/breed [shiny] <body> [head] [tail] [wings]: kinds that take a tag, as /breed cow pig, /breed brown bear elephant, /breed shiny cow pig wolf, /breed pig pig pig chicken");
            return;
        }
        const int body = kinds[0], head = kinds.size() > 1 ? kinds[1] : body;
        const int tail = kinds.size() > 2 ? kinds[2] : head, wings = kinds.size() > 3 ? kinds[3] : head;
        // (A kind that takes no tag gives only its wings: /breed horse horse horse griffin.)
        if (!Breeding::tameable(static_cast<uint8_t>(body)) || !Breeding::tameable(static_cast<uint8_t>(head)) || !Breeding::tameable(static_cast<uint8_t>(tail))) {
            tellPlayer(player, "A kind that takes no tag (a griffin, an eagle, a drake) gives only its wings, the fourth kind: /breed horse horse horse griffin (or /fly horse griffin)");
            return;
        }
        // Grown, the admin's, called after its kind ("Coig"), a few meters in front of them on the ground there.
        Breeding::Pet pet;
        pet.species = static_cast<uint8_t>(body);
        pet.tag.pet = flock.newPetNumber();
        pet.tag.owner = player.name;
        Breeding::setMakeup(pet.tag, pet.species, static_cast<uint8_t>(head), static_cast<uint8_t>(tail), static_cast<uint8_t>(wings), shiny);
        std::string name = Breeding::kindName(pet.species, pet.tag.head, pet.tag.tail, pet.tag.wings, false);
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        pet.tag.name = Breeding::cleanName(name);
        const float yaw = self->transform.rotation.y;
        const glm::vec3 ahead = Tomulo::World::boatAhead(yaw);
        const double out = 2.5 + Tomulo::Chickens::bodyRadius(pet.species);
        glm::dvec3 at = self->transform.position + glm::dvec3(ahead) * out;
        const float ground = terrain.groundHeight(at.x, at.z, static_cast<float>(self->transform.position.y) + 2.0f);
        at.y = ground > Terrain::NoGroundBelow ? ground : self->transform.position.y;
        pet.position = at;
        // (Facing the admin.)
        pet.yaw = yaw + 180.0f;
        pet.tag.home = glm::dvec2(at.x, at.z);
        flock.addPet(pet);
        syncPets();
        const std::string kind = Breeding::hybrid(pet.tag) ? Breeding::kindName(pet.species, pet.tag) + " (" + Breeding::makeup(pet.species, pet.tag) + ")"
                                                           : std::string(Tomulo::Chickens::speciesName(pet.species));
        tellPlayer(player, "Bred a " + kind + ": " + pet.tag.name + ", yours (/release " + pet.tag.name + " lets it go)");
        std::cout << "[server] admin " << player.name << " bred a " << kind << std::endl;
    }

    void Server::adminFly(Player& player, const std::vector<std::string>& args) {
        Tomulo::GameObject* self = scene.findById(player.id);
        if (self == nullptr) {
            return;
        }
        if (player.riding || player.boatWood >= 0 || player.passengerOf != 0 || player.seat != 0) {
            tellPlayer(player, "Get off first ([E])");
            return;
        }
        auto squash = [](const std::string& text) {
            std::string out;
            for (char c : text) {
                if (c != ' ' && c != '_' && c != '-') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return out;
        };
        auto kindNamed = [&](const std::string& words) {
            const std::string wanted = squash(words);
            for (int species = 0; species < Net::Species::Count; species++) {
                if (squash(Tomulo::Chickens::speciesName(static_cast<uint8_t>(species))) == wanted) {
                    return species;
                }
            }
            return -1;
        };
        // No words: a griffin. Else the words are a body that can be ridden and the flyer whose wings it gets, split where each
        // part names a kind ("horse griffin", "brown bear eagle").
        int body = Net::Species::Griffin, wings = -1;
        if (!args.empty()) {
            body = -1;
            for (size_t to = 1; to <= args.size() && body < 0; to++) {
                std::string first, second;
                for (size_t i = 0; i < args.size(); i++) (i < to ? first : second) += (i == 0 || i == to ? "" : " ") + args[i];
                const int one = kindNamed(first);
                if (one >= 0 && to == args.size()) {
                    body = one;
                } else if (one >= 0 && kindNamed(second) >= 0) {
                    body = one;
                    wings = kindNamed(second);
                }
            }
        }
        if (body < 0 || !Tomulo::Chickens::rideable(static_cast<uint8_t>(body)) || !Tomulo::Chickens::mountFlies(static_cast<uint8_t>(body), wings >= 0 ? static_cast<uint8_t>(wings) : Breeding::NoHead)) {
            tellPlayer(player, "/fly puts you on a griffin; /fly <body> <wings> on a rideable animal with a flyer's wings: /fly horse griffin, /fly brown bear eagle, /fly unicorn vaultwyrm");
            return;
        }
        // Grown, and put under the admin's feet: a plain griffin is wild (it hunts once you are off), a hybrid is tagged theirs.
        Breeding::Pet pet;
        pet.species = static_cast<uint8_t>(body);
        pet.position = self->transform.position;
        pet.yaw = self->transform.rotation.y;
        if (wings >= 0) {
            pet.tag.pet = flock.newPetNumber();
            pet.tag.owner = player.name;
            Breeding::setMakeup(pet.tag, pet.species, pet.species, pet.species, static_cast<uint8_t>(wings), false);
            std::string name = Breeding::kindName(pet.species, pet.tag.head, pet.tag.tail, pet.tag.wings, false);
            name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
            pet.tag.name = Breeding::cleanName(name);
            pet.tag.home = glm::dvec2(pet.position.x, pet.position.z);
        }
        const uint32_t id = flock.addPet(pet);
        Tomulo::Chickens::Chicken taken;
        if (!flock.takeMount(id, taken)) {
            tellPlayer(player, "It would not carry you");
            return;
        }
        player.riding = true;
        player.mount = taken;
        self->transform.position = taken.position;
        self->transform.rotation = glm::vec3(0.0f, taken.yaw, 0.0f);
        self->snap();
        player.verticalSpeed = 0.0f;
        player.push = glm::vec3(0.0f);
        player.crouched = false;
        player.fallSpeed = 0.0f;
        syncPets();
        const std::string kind = wings >= 0 ? Breeding::kindName(taken.species, taken.tag) : std::string(Tomulo::Chickens::speciesName(taken.species));
        tellPlayer(player, "You are on a " + kind + ": Space climbs, Ctrl dives, E lands you (within 2 m of the ground)");
        std::cout << "[server] admin " << player.name << " got on a " << kind << " with /fly" << std::endl;
    }

    void Server::handlePetCommand(Player& player, const std::string& command, const std::string& name) {
        const Tomulo::GameObject* self = scene.findById(player.id);
        if (self == nullptr) {
            return;
        }
        if (command == "release") {
            Breeding::Pet released;
            if (name.empty()) {
                petChat(player, "/release <name>: which of your tagged animals to let go");
            } else if (!flock.release(player.name, self->transform.position, Breeding::cleanName(name), released)) {
                petChat(player, "You have no tagged animal called " + name + " near you");
            } else {
                syncPets();
                petChat(player, released.tag.name + " the " + Breeding::kindName(released.species, released.tag) + " is wild again");
                std::cout << "[server] breeding: " << player.name << " let " << released.tag.name << " go" << std::endl;
            }
            return;
        }
        if (command == "stay") {
            const int stopped = flock.stay(player.id);
            petChat(player, stopped == 0 ? "None of your animals is following you" : stopped == 1 ? "It stays here now" : std::to_string(stopped) + " of your animals stay here now");
            if (stopped > 0) {
                syncPets();
            }
            return;
        }
        const int led = flock.lead(player.id, player.name, self->transform.position, Breeding::cleanName(name));
        if (led == 0) {
            petChat(player, name.empty() ? "None of your tagged animals is within " + std::to_string(static_cast<int>(Tomulo::Chickens::Flock::LeadRadius)) + " m of you"
                                          : "You have no tagged animal called " + name + " near you");
            return;
        }
        petChat(player, (led == 1 ? std::string("It follows you") : std::to_string(led) + " of your animals follow you") + ": /stay where you want them to keep");
    }

    void Server::updatePets(float deltaTime) {
        const int64_t now = unixNow();
        // The tagged ones that died: their owners hear of it.
        bool changed = false;
        for (const Breeding::Pet& lost : flock.takeLostPets()) {
            changed = true;
            if (const Player* owner = findPlayerByName(lost.tag.owner)) {
                petChat(*owner, lost.tag.name + " the " + Breeding::kindName(lost.species, lost.tag) + " has died");
            }
            std::cout << "[server] breeding: " << lost.tag.owner << "'s " << Tomulo::Chickens::speciesName(lost.species) << " " << lost.tag.name << " died" << std::endl;
        }
        // The night is over: the pairs that spent it together may breed.
        const bool night = Fishing::nightAt(static_cast<double>(now));
        if (petNightKnown && petNight && !night) {
            // (A young one nobody tagged yet counts for its mother's owner while it grows: a full pen has no more.)
            std::map<std::string, int> owned;
            for (const auto& entry : world.getPets()) {
                const Breeding::Tag& tag = entry.second.tag;
                if (entry.second.species == Net::Species::Koi) {
                    // (A pond's koi are no pen: they do not count against the animals one may keep.)
                    continue;
                }
                if (!Breeding::unowned(tag)) {
                    owned[tag.owner]++;
                } else if (auto mother = world.getPets().find(tag.mother); mother != world.getPets().end() && !mother->second.tag.owner.empty()) {
                    owned[mother->second.tag.owner]++;
                }
            }
            auto levelOf = [&](const std::string& owner) { return world.getExperience(owner).level(Skills::Breeding); };
            auto room = [&](const std::string& owner) {
                int& count = owned[owner];
                if (count >= Breeding::MaxPetsPerOwner) {
                    return false;
                }
                count++;
                return true;
            };
            for (const Tomulo::Chickens::Flock::Birth& birth : flock.breed(levelOf, room)) {
                changed = true;
                const bool hybrid = Breeding::hybrid(birth.young.tag);
                // (A hybrid: "rabhant (rabbit with elephant head)", "shiny rabhant (rabbit with elephant head and wolf tail)".)
                const std::string species = hybrid ? Breeding::kindName(birth.young.species, birth.young.tag) + " (" + Breeding::makeup(birth.young.species, birth.young.tag) + ")"
                                                   : std::string(Tomulo::Chickens::speciesName(birth.young.species));
                const float xp = hybrid ? Breeding::hybridXp(birth.young.species, birth.young.tag) : Breeding::breedXp(birth.young.species);
                grantXpByName(birth.mother.tag.owner, Skills::Breeding, xp);
                if (birth.father.tag.owner != birth.mother.tag.owner) {
                    grantXpByName(birth.father.tag.owner, Skills::Breeding, xp);
                }
                for (const std::string& owner : {birth.mother.tag.owner, birth.father.tag.owner}) {
                    if (const Player* online = findPlayerByName(owner)) {
                        petChat(*online, birth.mother.tag.name + " and " + birth.father.tag.name + " had a " + Breeding::youngWord(birth.young.species) + " in the night, a young "
                                                 + species + (birth.young.tag.shiny ? ". It shines!" : ".") + " Tag it (E with a wooden tag) to keep it: untagged it goes wild when grown");
                    }
                    if (birth.father.tag.owner == birth.mother.tag.owner) {
                        break;
                    }
                }
                std::cout << "[server] breeding: " << birth.mother.tag.owner << "'s " << species << " " << birth.mother.tag.name << " had a young one" << std::endl;
            }
        }
        petNight = night;
        petNightKnown = true;
        petClock += deltaTime;
        if (changed || petClock >= PetSyncSeconds) {
            petClock = 0.0;
            syncPets();
        }
    }
}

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

#include <algorithm>
#include <chrono>
#include <cmath>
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
        const std::string species = Breeding::kindName(animal->species, animal->tag.head);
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
                owned += entry.second.tag.owner == player.name ? 1 : 0;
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
                petChat(player, released.tag.name + " the " + Breeding::kindName(released.species, released.tag.head) + " is wild again");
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
                petChat(*owner, lost.tag.name + " the " + Breeding::kindName(lost.species, lost.tag.head) + " has died");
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
                // (A hybrid: "rabhant (rabbit with elephant head)".)
                const std::string species = hybrid ? Breeding::kindName(birth.young.species, birth.young.tag.head) + " (" + Tomulo::Chickens::speciesName(birth.young.species)
                                                         + " with " + Tomulo::Chickens::speciesName(birth.young.tag.head) + " head)"
                                                   : std::string(Tomulo::Chickens::speciesName(birth.young.species));
                const float xp = hybrid ? Breeding::hybridXp(birth.young.species, birth.young.tag.head) : Breeding::breedXp(birth.young.species);
                grantXpByName(birth.mother.tag.owner, Skills::Breeding, xp);
                if (birth.father.tag.owner != birth.mother.tag.owner) {
                    grantXpByName(birth.father.tag.owner, Skills::Breeding, xp);
                }
                for (const std::string& owner : {birth.mother.tag.owner, birth.father.tag.owner}) {
                    if (const Player* online = findPlayerByName(owner)) {
                        petChat(*online, birth.mother.tag.name + " and " + birth.father.tag.name + " had a " + Breeding::youngWord(birth.young.species) + " in the night, a young "
                                                 + species + ". Tag it (E with a wooden tag) to keep it: untagged it goes wild when grown");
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

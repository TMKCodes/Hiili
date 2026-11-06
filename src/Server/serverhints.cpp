// The one-time hints: a line said once to an account (kept in the world: PlacedObjects::getHints), when the player first
// meets what it is about. The first night, the first animal that hunts the player, the first deep water, the first lava near,
// and the end of a parcel's safety: leaving a parcel, or (for one who has never stood on a parcel, as most new players, who
// start anywhere in the world) another player coming near with both outside the parcels.
//
// Each is a chat line from "Hint"; the client shows its first sentence over the hotbar too. Keys are named by their defaults in
// brackets, and the client puts the player's own keys in their place (Keys::fillDefaults). An old client shows the chat line.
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
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>

namespace Tomulo {
    namespace {
        namespace Hints {
            // Never renumber: the bits are kept on the accounts.
            enum Hint : int { Night = 0, Hunter = 1, Water = 2, Lava = 3, Parcel = 4, Count };
            constexpr uint32_t bit(int hint) {
                return 1u << hint;
            }
            constexpr uint32_t All = (1u << Count) - 1;
            // Not a hint: the account attacked a player and so gave up its new-player protection (newPlayerProtected).
            constexpr uint32_t ProtectionGivenUp = 1u << 31;
        }
        // Steady seconds between two hints (lava near and an animal after the player come at once all the same), and before the
        // first after a login (the first steps' lines come then).
        constexpr double HintGap = 15.0;
        constexpr double HintAfterJoin = 8.0;
        // Where lava is looked for round the feet: under them, 4 columns 2.5 m away and 8 at 5 m, each at the feet and a meter
        // lower (Field::lavaAt looks from 0.3 m under to 0.6 m over the point). A column of ground nobody dug is worked out from
        // the seed for each look (about 2.4 us), so it is a few columns, not every meter (81 columns were 0.4 ms a player); a
        // small pour between them is found when the player walks on, or steps in it.
        constexpr std::array<std::pair<double, double>, 13> LavaLook = {{{0.0, 0.0},    {2.5, 0.0},     {-2.5, 0.0},    {0.0, 2.5},     {0.0, -2.5},
                                                                         {5.0, 0.0},    {-5.0, 0.0},    {0.0, 5.0},     {0.0, -5.0},    {3.54, 3.54},
                                                                         {-3.54, 3.54}, {3.54, -3.54}, {-3.54, -3.54}}};
        // Another player this near (both outside the parcels) brings the parcel hint to one who never stood on a parcel; the
        // players outside the parcels are kept by cells of HintCell meters for it.
        constexpr double PlayerNear = 40.0;
        constexpr double HintCell = 64.0;
        int64_t hintCellKey(int cx, int cz) {
            return (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cz);
        }

        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        double unixSeconds() {
            return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        }

        const char* NightHint = "Night falls: wolves are out. They hunt whoever comes near, but nothing that hunts comes up in the light of a torch or a fire, and no animal goes for you on a land parcel.";
        const char* WaterHint = "Deep water: hold [Space] to swim up. With your head under water the breath bar runs down, and when it is empty you drown.";
        const char* LavaHint = "Lava: it burns you to death in seconds. Keep out of it, or get out at once; a fire resistance potion keeps it off.";
        const char* ParcelHint = "Outside land parcels other players can attack you. On a parcel nobody can fight.";
        // (The same for one still under the new-player protection.)
        const char* ProtectedParcelHint = "Outside land parcels other players can attack you once you reach combat level 10 or total level 200, or as soon as you "
                                          "attack one of them. Until then no player can hurt you, and on a parcel nobody can fight.";
        // A blow at a protected player in a few words, and the protection's end.
        constexpr double ProtectedTellGap = 10.0;
        const char* ProtectionOverAttack = "You attacked a player: your new-player protection is over. Outside land parcels other players can attack you now.";

        std::string hunterHint(uint8_t species) {
            const std::string name = Chickens::speciesName(species);
            // (Scylla is the one of her kind.)
            const std::string who = species == Net::Species::Scylla ? name : (std::strchr("aeiouAEIOU", name.empty() ? 'x' : name[0]) != nullptr ? "An " : "A ") + name;
            return who + " is after you! [left click] strikes back and [Q] raises the shield; get far enough away and it gives up.";
        }

    }

    void Server::giveHint(Player& player, int hint, const std::string& text) {
        player.hints |= Hints::bit(hint);
        player.hintAt = steadySeconds();
        world.markHints(player.name, Hints::bit(hint));
        if (player.peer != nullptr) {
            Net::ChatMessage chat;
            chat.name = "Hint";
            chat.text = text;
            send(player.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
        }
        std::cout << "[server] " << player.name << " is given hint " << hint << std::endl;
    }

    bool Server::wantsLavaLook(const Player& player) const {
        return (player.hints & Hints::bit(Hints::Lava)) == 0 && !player.bot && (simulation.getTick() + player.id) % 20 == 0;
    }

    bool Server::lavaNearFeet(const glm::dvec3& feet) const {
        for (const auto& [dx, dz] : LavaLook) {
            const glm::dvec3 at = feet + glm::dvec3(dx, 0.0, dz);
            if (terrain.lavaAt(at) || terrain.lavaAt(at - glm::dvec3(0.0, 1.0, 0.0))) return true;
        }
        return false;
    }

    void Server::noteHintProbe(Player& player, const Tomulo::GameObject& body, const VitalsProbe& probe) {
        if ((player.hints & Hints::All) == Hints::All) return;
        // (probe.lava is under the feet: not on a horse nor in a boat.)
        player.hintLava = player.hintLava || probe.lava || probe.lavaNear;
        // Deep water: the feet deeper than swimming starts, not rowing, a passenger, nor on a horse.
        if (probe.feetWet && !player.riding && player.boatWood < 0 && player.passengerOf == 0) {
            player.hintDeep = player.hintDeep || probe.waterTop - body.transform.position.y > World::SwimDepth;
        }
    }

    void Server::passHints(Player& player) {
        const uint32_t passed = Hints::All & ~Hints::bit(Hints::Parcel);
        player.hints |= passed;
        world.markHints(player.name, passed);
    }

    bool Server::newPlayerProtected(const Player& player) const {
        return (player.hints & Hints::ProtectionGivenUp) == 0 && Skills::combatLevel(player.experience) < Skills::ProtectedBelowCombat
               && player.experience.totalLevel() < Skills::ProtectedBelowTotal;
    }

    void Server::giveUpProtection(Player& player) {
        if (player.remote() || player.bot || !newPlayerProtected(player)) return;
        player.hints |= Hints::ProtectionGivenUp;
        world.markHints(player.name, Hints::ProtectionGivenUp);
        if (player.peer != nullptr) {
            Net::ChatMessage chat;
            chat.name = "Hint";
            chat.text = ProtectionOverAttack;
            send(player.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
        }
        std::cout << "[server] " << player.name << " gave up the new-player protection" << std::endl;
    }

    void Server::tellProtected(Player& striker, const Player& victim) {
        const double now = steadySeconds();
        if (striker.remote() || striker.peer == nullptr || now - striker.protectedToldAt < ProtectedTellGap) return;
        striker.protectedToldAt = now;
        Net::ChatMessage chat;
        chat.name = "Hint";
        chat.text = victim.name + " is new here: no player can hurt them before combat level " + std::to_string(Skills::ProtectedBelowCombat)
                    + ", unless they attack one first.";
        send(striker.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
    }

    void Server::noteProtectionLevels(Player& player, const Skills::Experience& before) {
        if ((player.hints & Hints::ProtectionGivenUp) != 0 || player.bot || player.peer == nullptr) return;
        const int combat = Skills::combatLevel(player.experience), total = player.experience.totalLevel();
        const bool wasSafe = Skills::combatLevel(before) < Skills::ProtectedBelowCombat && before.totalLevel() < Skills::ProtectedBelowTotal;
        if (!wasSafe || (combat < Skills::ProtectedBelowCombat && total < Skills::ProtectedBelowTotal)) return;
        Net::ChatMessage chat;
        chat.name = "Hint";
        chat.text = (combat >= Skills::ProtectedBelowCombat ? "You have reached combat level " + std::to_string(combat)
                                                            : "You have reached total level " + std::to_string(total))
                    + ": your new-player protection is over. Outside land parcels other players can attack you now.";
        send(player.peer, Net::encode(chat, Net::MessageType::Chat), Net::ReliableChannel, true);
        std::cout << "[server] " << player.name << "'s new-player protection ended at combat " << combat << ", total " << total << std::endl;
    }

    void Server::updateHints() {
        const double now = steadySeconds();
        // The players with hints left to see (most have none: then nothing else is looked at).
        hintsWaiting.clear();
        bool wantHunters = false;
        bool wantOthers = false;
        for (auto& entry : players) {
            Player& player = entry.second;
            if (player.bot || player.remote() || player.peer == nullptr || (player.hints & Hints::All) == Hints::All) continue;
            if (Tomulo::GameObject* body = scene.findById(player.id)) {
                hintsWaiting.emplace_back(&player, body);
                wantHunters = wantHunters || (player.hints & Hints::bit(Hints::Hunter)) == 0;
                wantOthers = wantOthers || (player.hints & Hints::bit(Hints::Parcel)) == 0;
            }
        }
        if (hintsWaiting.empty()) {
            return;
        }
        // Who the animals that hunt are after now (a cow or a trader that fights back the one who struck it does not count).
        huntedBy.clear();
        if (wantHunters) {
            for (const Chickens::Chicken& animal : flock.all()) {
                if (!animal.dead && animal.rage > 0.0f && animal.target != 0 && Chickens::Flock::hunter(animal.species)) {
                    huntedBy.emplace_back(animal.target, animal.species);
                }
            }
        }
        // Where the players outside the parcels are, by cell (any player: a bot or one of another server's is someone too). The
        // cells are emptied, not made anew, and the empty ones go now and then.
        const bool sweep = simulation.getTick() % 1200 == 3;
        for (auto it = hintOthers.begin(); it != hintOthers.end();) {
            if (sweep && it->second.empty()) {
                it = hintOthers.erase(it);
            } else {
                it->second.clear();
                ++it;
            }
        }
        if (wantOthers) {
            for (const auto& entry : players) {
                if (const Tomulo::GameObject* body = scene.findById(entry.first)) {
                    const glm::dvec3& at = body->transform.position;
                    if (!parcelMap.safe(at.x, at.z)) {
                        hintOthers[hintCellKey(static_cast<int>(std::floor(at.x / HintCell)), static_cast<int>(std::floor(at.z / HintCell)))].emplace_back(entry.first, glm::dvec2(at.x, at.z));
                    }
                }
            }
        }
        auto otherNear = [&](uint32_t id, const glm::dvec3& feet) {
            const int cx = static_cast<int>(std::floor(feet.x / HintCell)), cz = static_cast<int>(std::floor(feet.z / HintCell));
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    auto cell = hintOthers.find(hintCellKey(cx + dx, cz + dz));
                    if (cell == hintOthers.end()) continue;
                    for (const auto& [otherId, at] : cell->second) {
                        if (otherId != id && glm::distance(at, glm::dvec2(feet.x, feet.z)) < PlayerNear) return true;
                    }
                }
            }
            return false;
        };
        const bool night = Fishing::nightAt(unixSeconds());
        for (const auto& [playerPointer, body] : hintsWaiting) {
            Player& player = *playerPointer;
            const glm::dvec3 feet = body->transform.position;
            const bool safe = parcelMap.safe(feet.x, feet.z);
            const bool waiting = now - player.hintAt < HintGap;
            auto lacks = [&](int hint) { return (player.hints & Hints::bit(hint)) == 0; };
            const bool leftParcel = player.hintOnParcel && !safe;
            // (A parcel left is told when its hint comes, after another hint's gap too, while the player stays off parcels.)
            if (!leftParcel || !lacks(Hints::Parcel)) player.hintOnParcel = safe;
            // (What the vitals' look found since the last time: noteHintProbe.)
            const bool deep = player.hintDeep, lava = player.hintLava;
            player.hintDeep = false;
            player.hintLava = false;
            // The ones that cannot wait.
            if (lacks(Hints::Lava) && lava) {
                giveHint(player, Hints::Lava, LavaHint);
                continue;
            }
            if (lacks(Hints::Hunter)) {
                auto hunted = std::find_if(huntedBy.begin(), huntedBy.end(), [&](const std::pair<uint32_t, uint8_t>& h) { return h.first == player.id; });
                if (hunted != huntedBy.end()) {
                    giveHint(player, Hints::Hunter, hunterHint(hunted->second));
                    continue;
                }
            }
            if (waiting) continue;
            if (lacks(Hints::Parcel) && !safe && (leftParcel || otherNear(player.id, feet))) {
                player.hintOnParcel = false;
                giveHint(player, Hints::Parcel, newPlayerProtected(player) ? ProtectedParcelHint : ParcelHint);
                continue;
            }
            if (lacks(Hints::Water) && deep) {
                giveHint(player, Hints::Water, WaterHint);
                continue;
            }
            if (lacks(Hints::Night) && night) {
                giveHint(player, Hints::Night, NightHint);
                continue;
            }
        }
    }
}

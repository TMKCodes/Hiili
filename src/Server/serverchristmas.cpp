// Christmas (Game/christmas.hpp) on the server: whether it is on (the calendar, or an admin's /christmas), telling the flock and
// the players, what an elf says when talked to (the way to the next elf or to Santa) and Santa's presents.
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
#include "Game/christmas.hpp"
#include "Game/crafting.hpp"
#include "Game/notices.hpp"

#include <chrono>
#include <ctime>
#include <iostream>
#include <random>

namespace Tomulo {
    namespace {
        int64_t nowSeconds() {
            return static_cast<int64_t>(std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count());
        }
        // What a December's presents are kept under (PlacedObjects::getSantaYear): the year. One an admin gives outside December
        // (/christmas on) under the year and the month (202611), so it does not take the real December's.
        int giftKey(int64_t now) {
            const int year = Christmas::year(now);
            if (Christmas::season(now)) {
                return year;
            }
            const std::time_t t = static_cast<std::time_t>(now);
            std::tm day{};
#ifdef _WIN32
            gmtime_s(&day, &t);
#else
            gmtime_r(&t, &day);
#endif
            return year * 100 + day.tm_mon + 1;
        }
    }

    bool Server::christmasOn() const {
        return christmasMode > 0 || (christmasMode == 0 && Christmas::season(nowSeconds()));
    }

    void Server::updateSeason() {
        const bool on = christmasOn();
        flock.setChristmas(on);
        if (on == christmasSent) {
            return;
        }
        christmasSent = on;
        Net::SeasonMessage message;
        message.event = on ? Net::SeasonMessage::Christmas : Net::SeasonMessage::None;
        broadcast(Net::encode(message), Net::ReliableChannel, true);
        std::cout << "[server] " << (on ? "Christmas begins: snow, elves and Santa's grottoes" : "Christmas is over") << std::endl;
    }

    void Server::sendSeason(_ENetPeer* peer) {
        if (peer == nullptr) {
            return;
        }
        Net::SeasonMessage message;
        message.event = christmasOn() ? Net::SeasonMessage::Christmas : Net::SeasonMessage::None;
        send(peer, Net::encode(message), Net::ReliableChannel, true);
    }

    void Server::christmasTalk(Player& player, uint8_t species, const Npc::Person& person, const glm::dvec3& where, Net::NpcMessage& reply) {
        reply.event = Net::NpcMessage::Opened;
        if (christmasOn()) {
            const int64_t day = Christmas::day(nowSeconds());
            Christmas::Map& map = flock.christmasMap();
            if (Npc::santa(species)) {
                santaGives(player, reply);
            } else if (Christmas::helperElf(person)) {
                // Santa's own elves: he is right there.
                glm::dvec2 santa;
                float yaw = 0.0f;
                if (map.santaAt(Npc::Person{person.cellX, person.cellZ, 0}, day, santa, yaw)) {
                    reply.event = Net::NpcMessage::Pointed;
                    reply.x = santa.x;
                    reply.z = santa.y;
                    reply.toSanta = true;
                }
            } else {
                glm::dvec2 to;
                bool toSanta = false;
                if (map.next(glm::dvec2(where.x, where.z), day, to, toSanta)) {
                    reply.event = Net::NpcMessage::Pointed;
                    reply.x = to.x;
                    reply.z = to.y;
                    reply.toSanta = toSanta;
                }
            }
        }
        send(player.peer, Net::encode(reply), Net::ReliableChannel, true);
    }

    void Server::santaGives(Player& player, Net::NpcMessage& reply) {
        const int64_t now = nowSeconds();
        const int key = giftKey(now);
        if (world.getSantaYear(player.name) == key) {
            reply.event = Net::NpcMessage::GiftedBefore;
            return;
        }
        static std::mt19937 random{std::random_device{}()};
        const Christmas::Gift gift = Christmas::present(static_cast<uint32_t>(random()));
        // The hat and the present together, or neither (a full bag: come back with room).
        Terrain::Inventory bag = player.inventory;
        if (!Notices::give(bag, Christmas::hatItem(), 1) || !Notices::give(bag, gift.kind, gift.count)) {
            reply.event = Net::NpcMessage::BagFull;
            return;
        }
        player.inventory = bag;
        world.setInventory(player.name, player.inventory);
        world.setSantaYear(player.name, key);
        sendInventory(player);
        reply.event = Net::NpcMessage::Gifted;
        reply.gift = gift.kind;
        reply.giftCount = gift.count;
        std::cout << "[server] Santa gives " << player.name << " the Santa hat and " << gift.count << " " << Crafting::kindName(gift.kind) << std::endl;
    }
}

// hiili_clustertest: checks that two servers of a cluster (Server/cluster.hpp) play one world. Two players, alice on
// the first server and bob on the second, meet at the spawn points and check what each sees of the other: the other
// player, chat, a crafting table put down and taken away, ground dug, a hit, a new look; then alice goes over to
// bob's server and finds what she carries there.
//
//   HiiliServer --world w0.txt --no-accounts --fixed-spawn --port 7777 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 0 --cluster-key KEY
//   HiiliServer --world w1.txt --no-accounts --fixed-spawn --port 7778 --cluster 127.0.0.1:7777,127.0.0.1:7778 --node 1 --cluster-key KEY
//   hiili_clustertest --ports 7777,7778
//
// --leave-table: alice puts a crafting table down and leaves it (for a later run with --expect-table to find on the
// second server, after it was restarted and took the world from the first again).
#include "Net/netclient.hpp"
#include "Terrain/terrain.hpp"
#include "Game/world.hpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace Tomulo;

namespace {
    int failures = 0;
    void check(bool ok, const std::string& what) {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
        if (!ok) {
            failures++;
        }
    }

    struct Player {
        std::string name;
        NetClient net;
        std::vector<NetClient::WorldEvent> events;
    };

    // Services both for a while (inputs that stand still each tick), keeping their events.
    void pump(std::vector<Player*> players, double seconds) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < end) {
            for (Player* player : players) {
                player->net.service();
                player->net.advanceClock(0.05);
                PlayerInput input;
                player->net.sendInput(input);
                for (NetClient::WorldEvent& event : player->net.takeWorldEvents()) {
                    player->events.push_back(event);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    // Pumps until the player has an event the test accepts (at most seconds); returns it.
    // (Only the events from the from'th on: the ones before were looked at already.)
    bool waitFor(std::vector<Player*> players, Player& who, double seconds, const std::function<bool(const NetClient::WorldEvent&)>& accept, NetClient::WorldEvent* found = nullptr,
                 size_t from = 0) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        size_t looked = from;
        while (true) {
            for (; looked < who.events.size(); looked++) {
                if (accept(who.events[looked])) {
                    if (found != nullptr) {
                        *found = who.events[looked];
                    }
                    return true;
                }
            }
            if (std::chrono::steady_clock::now() >= end) {
                return false;
            }
            pump(players, 0.1);
        }
    }
    uint32_t entityNamed(const NetClient& net, const std::string& name) {
        for (const auto& entry : net.getEntities()) {
            if (entry.second.name == name) {
                return entry.first;
            }
        }
        return 0;
    }
    std::vector<uint16_t> parsePorts(const std::string& list) {
        std::vector<uint16_t> ports;
        for (size_t start = 0; start <= list.size();) {
            const size_t comma = list.find(',', start);
            ports.push_back(static_cast<uint16_t>(std::stoi(list.substr(start, comma == std::string::npos ? std::string::npos : comma - start))));
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
        return ports;
    }
}

int main(int argc, char* argv[]) {
    std::vector<uint16_t> ports = {7777, 7778};
    bool leaveTable = false, expectTable = false;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--ports" && i + 1 < argc) {
            ports = parsePorts(argv[++i]);
        } else if (arg == "--leave-table") {
            leaveTable = true;
        } else if (arg == "--expect-table") {
            expectTable = true;
        } else {
            std::cerr << "options: --ports A,B  --leave-table  --expect-table" << std::endl;
            return 2;
        }
    }
    if (ports.size() < 2) {
        std::cerr << "--ports needs two ports" << std::endl;
        return 2;
    }
    Net::initialize();
    try {
        Player alice, bob;
        alice.name = "alice";
        bob.name = "bob";
        alice.net.setVerbose(false);
        bob.net.setVerbose(false);
        alice.net.connect("127.0.0.1", ports[0], alice.name, "", true, 20000101, 10.0);
        bob.net.connect("127.0.0.1", ports[1], bob.name, "", true, 20000101, 10.0);
        std::vector<Player*> both = {&alice, &bob};
        pump(both, 2.0);
        Terrain::Field terrain(alice.net.getTerrainSeed());

        if (expectTable) {
            std::cout << "the table alice left (bob on the second server, after it took the world again):" << std::endl;
            check(waitFor(both, bob, 5.0, [](const NetClient::WorldEvent& event) {
                return event.type == NetClient::WorldEvent::Type::ObjectAdded && event.object.asset == "crafting_table" && event.object.owner == "alice";
            }), "bob's server has alice's crafting table");
        }

        std::cout << "players:" << std::endl;
        const uint32_t bobAsAliceSees = entityNamed(alice.net, "bob");
        const uint32_t aliceAsBobSees = entityNamed(bob.net, "alice");
        check(bobAsAliceSees != 0, "alice (server 0) knows bob (server 1)");
        check(aliceAsBobSees != 0, "bob (server 1) knows alice (server 0)");
        Transform seen;
        check(bobAsAliceSees != 0 && alice.net.sample(bobAsAliceSees, seen), "bob is in alice's snapshots");
        check(aliceAsBobSees != 0 && bob.net.sample(aliceAsBobSees, seen), "alice is in bob's snapshots");

        std::cout << "chat:" << std::endl;
        alice.net.sendChat("hello from server 0");
        NetClient::WorldEvent chat;
        const bool heard = waitFor(both, bob, 3.0, [](const NetClient::WorldEvent& event) {
            return event.type == NetClient::WorldEvent::Type::Chat && event.chat.text == "hello from server 0";
        }, &chat);
        check(heard, "bob hears alice");
        check(heard && chat.chat.name == "alice" && chat.chat.id == aliceAsBobSees, "as alice, with the id bob knows her by");

        // (alice has a crafting table: the first server's world file gives her one, and the second has it from there.)
        std::cout << "building:" << std::endl;
        const float groundY = terrain.groundHeight(1.0f, 8.0f, 100.0f);
        const glm::dvec3 spot(1.0, groundY + 0.45f, 8.0);
        const uint32_t placeRequest = expectTable ? 0 : alice.net.sendPlace("crafting_table", spot, glm::vec3(0.0f));
        NetClient::WorldEvent placed;
        const bool alicePlaced = waitFor(both, alice, 3.0, [&](const NetClient::WorldEvent& event) {
            return (event.type == NetClient::WorldEvent::Type::ObjectAdded && event.object.asset == "crafting_table")
                   || (event.type == NetClient::WorldEvent::Type::Rejected && event.requestId == placeRequest);
        }, &placed);
        if (expectTable) {
            // Taken away now, where she stands on the first server: gone on the second too.
            uint32_t aliceTable = 0, bobTable = 0;
            for (const NetClient::WorldEvent& event : alice.events) {
                if (event.type == NetClient::WorldEvent::Type::ObjectAdded && event.object.asset == "crafting_table") aliceTable = event.object.id;
            }
            for (const NetClient::WorldEvent& event : bob.events) {
                if (event.type == NetClient::WorldEvent::Type::ObjectAdded && event.object.asset == "crafting_table") bobTable = event.object.id;
            }
            alice.net.sendRemove(aliceTable);
            check(aliceTable != 0 && bobTable != 0 && waitFor(both, bob, 3.0, [&](const NetClient::WorldEvent& event) {
                return event.type == NetClient::WorldEvent::Type::ObjectRemoved && event.objectId == bobTable;
            }), "alice takes the table she left: gone for bob too");
        }
        if (!expectTable) {
            check(alicePlaced && placed.type == NetClient::WorldEvent::Type::ObjectAdded,
                  "alice puts a crafting table down" + std::string(placed.type == NetClient::WorldEvent::Type::Rejected ? " (rejected: " + std::to_string(placed.result) + ")" : ""));
            NetClient::WorldEvent bobSaw;
            const bool bobSees = waitFor(both, bob, 3.0, [](const NetClient::WorldEvent& event) {
                return event.type == NetClient::WorldEvent::Type::ObjectAdded && event.object.asset == "crafting_table" && event.object.owner == "alice";
            }, &bobSaw);
            check(bobSees, "bob sees it");
            check(bobSees && glm::distance(bobSaw.object.position, placed.object.position) < 1e-4f, "in the same place");
            if (!leaveTable && alicePlaced) {
                alice.net.sendRemove(placed.object.id);
                const uint32_t bobsId = bobSaw.object.id;
                check(waitFor(both, bob, 3.0, [&](const NetClient::WorldEvent& event) {
                    return event.type == NetClient::WorldEvent::Type::ObjectRemoved && event.objectId == bobsId;
                }), "alice takes it away: gone for bob too");
            }
        }

        std::cout << "terrain:" << std::endl;
        const glm::dvec3 dig(-1.0, terrain.groundHeight(-1.0, 6.0, 100.0f), 6.0);
        const uint32_t digRequest = bob.net.sendTerrain(Net::TerrainRequestMessage::Dig, Terrain::Tool::Shovel, 0, dig, glm::vec3(0.0f, 1.0f, 0.0f), Terrain::MinDumpTenths);
        NetClient::WorldEvent bobDug;
        const bool dug = waitFor(both, bob, 3.0, [&](const NetClient::WorldEvent& event) {
            return (event.type == NetClient::WorldEvent::Type::TerrainEdit && event.terrain.requestId == digRequest)
                   || (event.type == NetClient::WorldEvent::Type::Rejected && event.requestId == digRequest);
        }, &bobDug);
        check(dug && bobDug.type == NetClient::WorldEvent::Type::TerrainEdit, "bob digs (server 1)");
        NetClient::WorldEvent aliceSaw;
        const bool aliceSees = dug && waitFor(both, alice, 3.0, [&](const NetClient::WorldEvent& event) {
            return event.type == NetClient::WorldEvent::Type::TerrainEdit && event.terrain.kind == static_cast<uint8_t>(Terrain::EditKind::Dig)
                   && !event.terrain.changes.empty() && !bobDug.terrain.changes.empty() && event.terrain.changes[0].index == bobDug.terrain.changes[0].index;
        }, &aliceSaw);
        check(aliceSees, "alice sees the same voxels change");
        check(aliceSees && aliceSaw.terrain.playerId == bobAsAliceSees, "dug by bob, as alice knows him");

        std::cout << "fighting:" << std::endl;
        // (Her combat level, from her server, for her name.)
        check(waitFor(both, bob, 3.0, [&](const NetClient::WorldEvent& event) {
            return event.type == NetClient::WorldEvent::Type::CombatLevel && event.combatLevel.id == aliceAsBobSees && event.combatLevel.level >= 3;
        }), "bob is told alice's combat level");
        alice.net.sendAttack(bobAsAliceSees, 0, 0);
        NetClient::WorldEvent vitals;
        const size_t aliceSeen = alice.events.size();
        const bool hurt = waitFor(both, bob, 3.0, [](const NetClient::WorldEvent& event) {
            return event.type == NetClient::WorldEvent::Type::Vitals && event.vitals.health < 255;
        }, &vitals);
        if (hurt) {
            check(true, "alice's punch hurts bob (his server takes the blow)");
        } else {
            // New worlds: bob is a new player, whom nobody can hurt (his server turns the blow away), and alice gave up her own
            // protection striking him; his punch hurts her (Server::strikePlayer).
            std::cout << "        (bob is a new player: alice's punch does nothing)" << std::endl;
            bob.net.sendAttack(aliceAsBobSees, 0, 0);
            check(waitFor(both, alice, 3.0, [](const NetClient::WorldEvent& event) {
                return event.type == NetClient::WorldEvent::Type::Vitals && event.vitals.health < 255;
            }, nullptr, aliceSeen), "bob's punch hurts alice, who struck a player (her server takes the blow)");
        }

        std::cout << "looks:" << std::endl;
        Appearance::Look look;
        look.shirt = 3;
        look.hair = 2;
        alice.net.sendLook(look);
        pump(both, 1.0);
        auto found = bob.net.getEntities().find(aliceAsBobSees);
        check(found != bob.net.getEntities().end() && found->second.look.shirt == 3 && found->second.look.hair == 2, "bob sees alice's new look");

        std::cout << "going over to the other server:" << std::endl;
        Terrain::Inventory before;
        bool haveBefore = false;
        for (const NetClient::WorldEvent& event : alice.events) {
            if (event.type == NetClient::WorldEvent::Type::Inventory) {
                before = event.inventory;
                haveBefore = true;
            }
        }
        // Something she did not carry before: soil, dug at the other end of the spawn area.
        const glm::dvec3 dig2(-3.0, terrain.groundHeight(-3.0, 6.0, 100.0f), 6.0);
        const size_t sinceDig = alice.events.size();
        alice.net.sendTerrain(Net::TerrainRequestMessage::Dig, Terrain::Tool::Shovel, 0, dig2, glm::vec3(0.0f, 1.0f, 0.0f), Terrain::MinDumpTenths);
        NetClient::WorldEvent bag;
        haveBefore = waitFor(both, alice, 3.0, [](const NetClient::WorldEvent& event) { return event.type == NetClient::WorldEvent::Type::Inventory; }, &bag, sinceDig) || haveBefore;
        if (bag.type == NetClient::WorldEvent::Type::Inventory) {
            before = bag.inventory;
        }
        check(haveBefore, "alice knows what she carries");
        alice.net.disconnect();
        pump({&bob}, 1.0);
        check(entityNamed(bob.net, "alice") == 0 || !bob.net.sample(entityNamed(bob.net, "alice"), seen), "alice left: bob no longer sees her");
        Player alice2;
        alice2.name = "alice";
        alice2.net.setVerbose(false);
        alice2.net.connect("127.0.0.1", ports[1], "alice", "", true, 20000101, 10.0);
        std::vector<Player*> together = {&alice2, &bob};
        NetClient::WorldEvent after;
        const bool got = waitFor(together, alice2, 3.0, [](const NetClient::WorldEvent& event) { return event.type == NetClient::WorldEvent::Type::Inventory; }, &after);
        check(got && after.inventory.units == before.units && after.inventory.tools == before.tools && after.inventory.table == before.table,
              "on server 1 she carries what she had on server 0 (" + std::to_string(before.total()) + " units of ground, table " + std::to_string(before.table) + ")");
        alice2.net.disconnect();
        bob.net.disconnect();
    } catch (const std::exception& e) {
        std::cout << "  FAIL  " << e.what() << std::endl;
        failures++;
    }
    Net::shutdown();
    std::cout << (failures == 0 ? "all passed" : std::to_string(failures) + " failed") << std::endl;
    return failures == 0 ? 0 : 1;
}

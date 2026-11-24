// Ships at war (Game/world.hpp's cannons): a gunner at a ship's cannon fires a cannon shot from its bag, the ball flies under
// gravity, and where it lands it takes a share off a boat's hull (rowed or moored), strikes a player, and throws splinters
// among those near. A hull that has taken all it can sinks: its crew go into the water and the boat is gone. Out of the fight
// a while, a hull mends, its crew patching it with wood from the helmsman's bag.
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
#include "Game/herblore.hpp"
#include "Game/storage.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace Tomulo {
    namespace {
        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        // Where along the segment from a to b (0 to 1) it comes nearest the upright segment from lowest to height over it, and
        // how near (a ball meeting a body).
        float nearestUpright(const glm::dvec3& a, const glm::dvec3& b, const glm::dvec3& lowest, float height, float& distance) {
            float best = 0.0f;
            distance = 1.0e9f;
            const glm::vec3 step(b - a);
            const glm::vec3 low(lowest - a);
            // A ball goes some 3.5 m a tick: samples every 20 cm or so.
            constexpr int Samples = 18;
            for (int i = 0; i <= Samples; i++) {
                const float t = static_cast<float>(i) / Samples;
                const glm::vec3 p = step * t;
                const float y = std::clamp(p.y, low.y, low.y + height);
                const float d = glm::length(p - glm::vec3(low.x, y, low.z));
                if (d < distance) {
                    distance = d;
                    best = t;
                }
            }
            return best;
        }
        // The box of a boat's hull (from its bottom to the top of its sides, its whole length and beam), around its middle.
        Tomulo::World::Box hullBox(const glm::dvec3& middle, float bottom, float yaw, const Building::Asset& asset) {
            const float hull = Building::boatHullHeight(asset);
            const glm::mat3 axes = glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), glm::vec3(0.0f, yaw, 0.0f)).orientation());
            return {glm::dvec3(middle.x, bottom + hull * 0.5f, middle.z), glm::vec3(asset.size.x * 0.5f, hull * 0.5f, asset.size.z * 0.5f), axes};
        }
        const Building::Asset* boatAsset(Tomulo::World::BoatKind kind, int wood) {
            return Building::findAsset(std::string(Terrain::woodPieceName(Tomulo::World::boatSpec(kind).piece)) + "_" + Terrain::woodId(wood));
        }
    }

    float Server::boatDamageOf(const Building::PlacedObject& boat) {
        // (A boat's text is nothing but its damage, in whole points.)
        if (boat.text.empty()) {
            return 0.0f;
        }
        return std::max(0.0f, static_cast<float>(std::atof(boat.text.c_str())));
    }
    void Server::setBoatDamage(uint32_t object, float damage) {
        const int points = static_cast<int>(std::lround(std::max(0.0f, damage)));
        const std::string text = points > 0 ? std::to_string(points) : std::string();
        world.setSignText(object, text);
        // Told to those near, as a sign's text is (the hull left shows over a moored ship).
        if (const Building::PlacedObject* boat = world.find(object)) {
            Net::SignMessage state;
            state.sign = object;
            state.text = text;
            sendAt(boat->position, Net::encode(state));
        }
    }

    void Server::sendHull(const Player& rower, uint8_t cause, const Player* gunner) {
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(static_cast<Tomulo::World::BoatKind>(rower.boatKind));
        Net::HullMessage message;
        message.rower = rower.id;
        message.whole = static_cast<uint16_t>(spec.hull);
        message.left = static_cast<uint16_t>(std::clamp(std::lround(spec.hull - rower.boatDamage), 0L, static_cast<long>(message.whole)));
        message.cause = cause;
        const std::vector<uint8_t> bytes = Net::encode(message);
        if (rower.peer != nullptr) {
            send(rower.peer, bytes, Net::ReliableChannel, true);
        }
        for (const auto& entry : players) {
            if (entry.second.passengerOf == rower.id && entry.second.peer != nullptr && &entry.second != gunner) {
                send(entry.second.peer, bytes, Net::ReliableChannel, true);
            }
        }
        if (gunner != nullptr && gunner->peer != nullptr && gunner != &rower) {
            send(gunner->peer, bytes, Net::ReliableChannel, true);
        }
    }

    void Server::handleCannon(Player& player, const Net::CannonRequestMessage& request) {
        Tomulo::GameObject* self = scene.findById(player.id);
        // A gunner (a passenger at one of the ship's cannons), or its helmsman gone from the wheel to one (Player::helmPlace).
        const bool helmsman = player.boatWood >= 0;
        auto rower = players.find(helmsman ? player.id : player.passengerOf);
        const Tomulo::GameObject* ship = rower != players.end() ? scene.findById(rower->first) : nullptr;
        if (self == nullptr || ship == nullptr || rower->second.boatWood < 0 || player.health <= 0.0f) {
            return;
        }
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(rower->second.boatKind);
        const int seat = helmsman ? player.helmPlace : player.passengerSeat;
        const int side = Tomulo::World::boatCannon(kind, seat);
        const double now = steadySeconds();
        // (A little early is allowed: the packets arrive in bunches.)
        if (side == 0 || now < player.cannonReady - 0.3) {
            return;
        }
        const Terrain::ItemKind shot = Terrain::lootItem(Terrain::CannonShotLoot);
        if (player.inventory.items(shot) < 1) {
            if (now >= player.cannonNoticeAt) {
                player.cannonNoticeAt = now + 4.0;
                tellPlayer(player, "You have no cannon shot (an iron ingot and a coal make four at a crafting table)");
            }
            reject(player, 0, Building::Result::NeedIngredients);
            return;
        }
        // Firing at anyone ends a sanctuary potion, as any attack does.
        endPotion(player, Herblore::SanctuaryPotion);
        player.cannonReady = now + Tomulo::World::CannonReload;
        player.inventory.loot[static_cast<size_t>(Terrain::CannonShotLoot)] -= 1;
        world.setInventory(player.name, player.inventory);
        sendInventory(player);
        const float yaw = ship->transform.rotation.y;
        // (A gunner's body, or the helmsman's gone to the cannon, is at it: Server::boatOrigin.)
        const glm::dvec3 feet = self->transform.position;
        CannonBall ball;
        ball.id = nextArrowId++;
        ball.shooter = player.id;
        ball.ship = rower->first;
        ball.position = Tomulo::World::cannonMuzzle(feet, yaw, side);
        ball.velocity = Tomulo::World::cannonAim(yaw, side, request.direction) * Tomulo::World::CannonSpeed;
        ball.attack = player.effectiveLevel(Skills::Sailing);
        ball.damage = Tomulo::World::CannonDamage * Skills::damageFactor(ball.attack);
        ball.peaceful = parcelMap.safe(feet.x, feet.z);
        cannonBalls.push_back(ball);
        Net::ArrowMessage message;
        message.id = ball.id;
        message.shooter = ball.shooter;
        message.state = Net::ArrowMessage::Flying;
        message.position = ball.position;
        message.velocity = ball.velocity;
        message.spell = Net::ArrowMessage::CannonBall;
        sendNear(ball.position, Net::encode(message));
        std::cout << "[server] " << player.name << " fired a cannon of " << rower->second.name << "'s " << Tomulo::World::boatKindName(kind) << std::endl;
    }

    void Server::stepCannonBalls(float deltaTime) {
        if (cannonBalls.empty()) {
            return;
        }
        const std::vector<Tomulo::World::Box>& boxes = currentColliders();
        for (auto it = cannonBalls.begin(); it != cannonBalls.end();) {
            CannonBall& ball = *it;
            const glm::dvec3 from = ball.position;
            glm::dvec3 to = from;
            glm::vec3 velocity = ball.velocity;
            Tomulo::World::stepCannonBall(to, velocity, deltaTime);
            ball.age += deltaTime;
            const glm::vec3 step(to - from);
            const float length = glm::length(step);
            auto tell = [&](const glm::dvec3& at, uint8_t state) {
                Net::ArrowMessage message;
                message.id = ball.id;
                message.shooter = ball.shooter;
                message.state = state;
                message.position = at;
                message.velocity = velocity;
                message.spell = Net::ArrowMessage::CannonBall;
                sendNear(at, Net::encode(message));
            };
            if (ball.age > Tomulo::World::CannonFlightSeconds || to.y < Tomulo::Terrain::OriginY || length < 1e-5f) {
                tell(to, Net::ArrowMessage::Gone);
                it = cannonBalls.erase(it);
                continue;
            }
            const glm::vec3 direction = step / length;
            // The nearest thing along this step (a share of it): 1 the ground, a tree or a building, 2 a player, 4 a boat being
            // rowed, 5 a moored boat (its hull, before the boxes it is also among), 6 the water.
            float nearest = 1.0f;
            int what = 0;
            uint32_t victim = 0;
            {
                glm::dvec3 point;
                glm::vec3 normal;
                float distance = 0.0f;
                if (terrain.raycast(from, direction, length, point, normal, distance) && distance / length < nearest) {
                    nearest = distance / length;
                    what = 1;
                }
                Terrain::Trees::Tree tree;
                if (Terrain::Trees::raycast(terrain, from, direction, length, tree, distance) && distance / length < nearest) {
                    nearest = distance / length;
                    what = 1;
                }
                if (Tomulo::World::raycastBoxes(boxes, from, direction, length, distance) && distance / length < nearest) {
                    nearest = distance / length;
                    what = 1;
                }
                // Into the water: where it comes down through the surface.
                float surface = 0.0f;
                if (Tomulo::World::boatWater(terrain, to.x, to.z, surface, 0.0f) && to.y < surface && from.y >= surface) {
                    const float t = static_cast<float>((from.y - surface) / std::max(1e-4, from.y - to.y));
                    if (t < nearest) {
                        nearest = t;
                        what = 6;
                    }
                }
            }
            for (auto& entry : players) {
                Player& other = entry.second;
                if (other.boatWood < 0 || entry.first == ball.ship) {
                    continue;
                }
                const Tomulo::GameObject* body = scene.findById(entry.first);
                const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(other.boatKind);
                const Building::Asset* asset = boatAsset(kind, other.boatWood);
                if (body == nullptr || asset == nullptr) {
                    continue;
                }
                const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
                const float yaw = body->transform.rotation.y;
                const glm::dvec3 middle = boatOrigin(other, *body) + glm::dvec3(Tomulo::World::boatAhead(yaw) * spec.seatBack);
                const float surface = static_cast<float>(body->transform.position.y) - Tomulo::World::boatBodyOffset(kind);
                const std::vector<Tomulo::World::Box> hull{hullBox(middle, surface - spec.draft, yaw, *asset)};
                float distance = 0.0f;
                if (Tomulo::World::raycastBoxes(hull, from, direction, length, distance) && distance / length <= nearest + 0.01f) {
                    nearest = std::min(nearest, distance / length);
                    what = 4;
                    victim = entry.first;
                }
            }
            {
                thread_local std::vector<const Building::PlacedObject*> moored;
                moored.clear();
                world.within(from.x, from.z, Building::LargestShipReach + length, moored);
                for (const Building::PlacedObject* boat : moored) {
                    const Building::Asset* asset = Building::findAsset(boat->asset);
                    if (asset == nullptr || !Building::isBoat(*asset)) {
                        continue;
                    }
                    const float bottom = static_cast<float>(boat->position.y) - asset->size.y * 0.5f;
                    const std::vector<Tomulo::World::Box> hull{hullBox(boat->position, bottom, boat->rotation.y, *asset)};
                    float distance = 0.0f;
                    if (Tomulo::World::raycastBoxes(hull, from, direction, length, distance) && distance / length <= nearest + 0.01f) {
                        nearest = std::min(nearest, distance / length);
                        what = 5;
                        victim = boat->id;
                    }
                }
            }
            for (const auto& entry : players) {
                const Tomulo::GameObject* body = entry.first != ball.shooter ? scene.findById(entry.first) : nullptr;
                if (body == nullptr) {
                    continue;
                }
                float distance = 0.0f;
                const float t = nearestUpright(from, to, body->transform.position + glm::dvec3(0.0f, 0.1f, 0.0f), Tomulo::World::PlayerHeight - 0.15f, distance);
                if (distance < Tomulo::World::PlayerRadius + 0.2f && t < nearest) {
                    nearest = t;
                    what = 2;
                    victim = entry.first;
                }
            }
            if (what == 0) {
                ball.position = to;
                ball.velocity = velocity;
                ++it;
                continue;
            }
            const glm::dvec3 at = from + glm::dvec3(step * nearest);
            auto gunner = players.find(ball.shooter);
            Player* shooter = gunner != players.end() ? &gunner->second : nullptr;
            // Nothing is harmed by a shot fired from a parcel, nor where it lands in one.
            const bool harmless = ball.peaceful || parcelMap.safe(at.x, at.z);
            uint32_t struckPlayer = 0;
            if (!harmless) {
                if (what == 4) {
                    auto rowed = players.find(victim);
                    if (rowed != players.end()) {
                        hitRowedHull(rowed->second, shooter, Tomulo::World::CannonHullDamage);
                    }
                } else if (what == 5) {
                    if (const Building::PlacedObject* boat = world.find(victim)) {
                        hitMooredHull(*boat, shooter, Tomulo::World::CannonHullDamage);
                    }
                } else if (what == 2 && shooter != nullptr) {
                    auto target = players.find(victim);
                    Tomulo::GameObject* body = scene.findById(victim);
                    float took = 0.0f;
                    if (target != players.end() && body != nullptr
                        && strikePlayer(*shooter, at - glm::dvec3(direction * 2.0f), target->second, *body, ball.damage, 9.0f, ball.attack, true, &took)) {
                        grantXp(*shooter, Skills::Sailing, took * Skills::RangedXpPerDamage);
                        std::cout << "[server] " << shooter->name << "'s cannon shot hit " << target->second.name << std::endl;
                    }
                    struckPlayer = victim;
                }
                // The splinters (or the spray and the earth thrown up) among those near.
                if (shooter != nullptr && what != 6) {
                    cannonSplash(*shooter, at, ball.damage, ball.attack, struckPlayer);
                }
            }
            tell(at, what == 2 || what == 4 || what == 5 ? Net::ArrowMessage::Struck : Net::ArrowMessage::Gone);
            it = cannonBalls.erase(it);
        }
    }

    void Server::cannonSplash(Player& gunner, const glm::dvec3& at, float damage, int attack, uint32_t skip) {
        for (auto& entry : players) {
            if (entry.first == skip || entry.first == gunner.id) {
                continue;
            }
            Tomulo::GameObject* body = scene.findById(entry.first);
            if (body == nullptr) {
                continue;
            }
            const float off = static_cast<float>(glm::distance(body->transform.position + glm::dvec3(0.0f, Tomulo::World::PlayerHeight * 0.5f, 0.0f), at));
            if (off >= Tomulo::World::CannonSplash) {
                continue;
            }
            float took = 0.0f;
            if (strikePlayer(gunner, at, entry.second, *body, damage * 0.5f * (1.0f - off / Tomulo::World::CannonSplash), 5.0f, attack, true, &took)) {
                grantXp(gunner, Skills::Sailing, took * Skills::RangedXpPerDamage);
            }
        }
    }

    void Server::hitRowedHull(Player& rower, Player* gunner, float damage) {
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(rower.boatKind);
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
        rower.boatDamage += damage;
        rower.boatHitAt = steadySeconds();
        // The gunner learns its trade on another's boat (not one it sails in or rows).
        if (gunner != nullptr && gunner != &rower && gunner->passengerOf != rower.id) {
            grantXp(*gunner, Skills::Sailing, damage);
        }
        Tomulo::GameObject* body = scene.findById(rower.id);
        if (rower.boatDamage >= spec.hull && body != nullptr) {
            sendHull(rower, Net::HullMessage::Sunk, gunner);
            sinkBoat(rower, *body);
            return;
        }
        sendHull(rower, Net::HullMessage::Hit, gunner);
    }

    void Server::hitMooredHull(const Building::PlacedObject& boat, Player* gunner, float damage) {
        const Building::Asset* asset = Building::findAsset(boat.asset);
        Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
        if (asset == nullptr || !Tomulo::World::boatKindOf(asset->woodPiece, kind)) {
            return;
        }
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
        const float now = boatDamageOf(boat) + damage;
        const uint32_t id = boat.id;
        const glm::dvec3 at = boat.position;
        const std::string owner = boat.owner;
        if (gunner != nullptr && gunner->name != owner) {
            grantXp(*gunner, Skills::Sailing, damage);
        }
        if (now >= spec.hull) {
            // Gone, with nothing left of it but what floats off (what its chest held, if it has one, and what was built on it).
            Terrain::Inventory chest = world.getChest(boat.uid);
            world.setChest(boat.uid, Terrain::Inventory());
            for (uint32_t piece : world.piecesOn(boat.uid)) {
                if (const Building::PlacedObject* on = world.find(piece)) {
                    const glm::dvec3 where = on->position;
                    addPieceLoot(chest, on->asset, world.getChest(on->uid));
                    world.setChest(on->uid, Terrain::Inventory());
                    world.remove(scene, piece);
                    sendObjectRemoved(piece, where);
                    sendChest(piece);
                }
            }
            float surface = static_cast<float>(at.y);
            if (Tomulo::World::flies(kind)) {
                // (A flying ship's falls to the ground under it, or onto the water.)
                surface = dropLevel(at.x, at.z, surface);
            } else {
                Tomulo::World::boatWater(terrain, at.x, at.z, surface, 0.0f);
            }
            woodHits.erase(id);
            world.remove(scene, id);
            sendObjectRemoved(id, at);
            sendChest(id);
            spillChest(chest, glm::dvec3(at.x, surface, at.z), owner);
            if (gunner != nullptr) {
                tellPlayer(*gunner, std::string("You sank ") + owner + "'s moored " + Tomulo::World::boatKindName(kind));
            }
            std::cout << "[server] " << (gunner != nullptr ? gunner->name : std::string("someone")) << " sank " << owner << "'s moored "
                      << Tomulo::World::boatKindName(kind) << std::endl;
            return;
        }
        setBoatDamage(id, now);
        if (gunner != nullptr && gunner->peer != nullptr) {
            Net::HullMessage message;
            message.rower = 0;
            message.whole = static_cast<uint16_t>(spec.hull);
            message.left = static_cast<uint16_t>(std::clamp(std::lround(spec.hull - now), 0L, static_cast<long>(message.whole)));
            message.cause = Net::HullMessage::Hit;
            send(gunner->peer, Net::encode(message), Net::ReliableChannel, true);
        }
    }

    void Server::sinkBoat(Player& rower, Tomulo::GameObject& body) {
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(rower.boatKind);
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
        const float yaw = body.transform.rotation.y;
        const glm::dvec3 middle = boatOrigin(rower, body) + glm::dvec3(Tomulo::World::boatAhead(yaw) * spec.seatBack);
        const float surface = static_cast<float>(body.transform.position.y) - Tomulo::World::boatBodyOffset(kind);
        // Everyone aboard into the water (off the seats where they sat), then the rower: the boat is gone.
        for (auto& entry : players) {
            if (entry.second.passengerOf == rower.id) {
                if (Tomulo::GameObject* other = scene.findById(entry.first)) {
                    tellPlayer(entry.second, std::string("The ") + Tomulo::World::boatKindName(kind) + " sank under you");
                    leavePassenger(entry.second, *other);
                }
            }
        }
        const std::string name = Tomulo::World::boatKindName(kind);
        // What was in its chest and what was built on it float off where it went down (a flying ship's falls to the ground).
        Terrain::Inventory lost = rower.boatChest;
        loseShipPieces(rower, lost);
        const float dropped = Tomulo::World::flies(kind) ? dropLevel(middle.x, middle.z, surface) : surface;
        spillChest(lost, glm::dvec3(middle.x, dropped, middle.z), rower.boatOwner.empty() ? rower.name : rower.boatOwner);
        rower.boatChest = Terrain::Inventory();
        rower.boatWood = -1;
        rower.boatKind = 0;
        rower.boatCrew = 0;
        rower.boatOwner.clear();
        rower.boatDamage = 0.0f;
        rower.mendOwed = 0.0f;
        rower.helmPlace = -1;
        rower.helmUnderWay = false;
        tellPlayer(rower, "Your " + name + (Tomulo::World::flies(kind) ? " broke up" : " sank"));
        stepOffBoat(rower, body, middle, surface, yaw, overSideOf(kind));
        std::cout << "[server] " << rower.name << "'s " << name << " sank" << std::endl;
    }

    void Server::mendHulls(float deltaTime) {
        const double now = steadySeconds();
        for (auto& entry : players) {
            Player& rower = entry.second;
            if (rower.boatWood < 0 || rower.boatDamage <= 0.0f || now - rower.boatHitAt < Tomulo::World::HullMendAfter) {
                continue;
            }
            int crew = 1;
            for (const auto& other : players) {
                crew += other.second.passengerOf == rower.id ? 1 : 0;
            }
            float mend = std::min(rower.boatDamage, Tomulo::World::HullMendPerSecond * static_cast<float>(crew) * deltaTime);
            // Paid for a piece of wood at a time, from the helmsman's bag (any wood): none, no mending.
            if (rower.mendOwed + mend > 0.0f) {
                while (rower.mendOwed <= 0.0f) {
                    int species = -1;
                    for (int wood = 0; wood < Terrain::WoodKinds; wood++) {
                        if (rower.inventory.woods[static_cast<size_t>(wood)] > 0) {
                            species = wood;
                            break;
                        }
                    }
                    if (species < 0) {
                        if (now >= rower.mendToldAt) {
                            rower.mendToldAt = now + 60.0;
                            tellPlayer(rower, "The crew would mend the hull, but you carry no wood for it");
                        }
                        mend = 0.0f;
                        break;
                    }
                    rower.inventory.woods[static_cast<size_t>(species)] -= 1;
                    world.setInventory(rower.name, rower.inventory);
                    sendInventory(rower);
                    rower.mendOwed += Tomulo::World::HullMendPerWood;
                }
            }
            if (mend <= 0.0f) {
                continue;
            }
            rower.mendOwed -= mend;
            rower.boatDamage -= mend;
            // Told now and then while it mends, and when it is whole.
            if (rower.boatDamage <= 0.0f || now >= rower.mendToldAt) {
                rower.boatDamage = std::max(0.0f, rower.boatDamage);
                rower.mendToldAt = now + 5.0;
                sendHull(rower, Net::HullMessage::Mended);
            }
        }
    }

    void Server::nextSeat(Player& player) {
        auto rower = players.find(player.passengerOf);
        if (rower == players.end()) {
            return;
        }
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(rower->second.boatKind);
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
        const std::vector<bool> taken = takenSeats(rower->second);
        for (int step = 1; step < spec.seats; step++) {
            const int seat = (player.passengerSeat + step) % spec.seats;
            if (!taken[static_cast<size_t>(seat)]) {
                player.passengerSeat = seat;
                carryPassengers();
                if (Tomulo::GameObject* body = scene.findById(player.id)) {
                    body->snap();
                }
                const int side = Tomulo::World::boatCannon(kind, seat);
                tellPlayer(player, side != 0 ? std::string("You man a cannon on the ") + (side > 0 ? "port" : "starboard")
                                                   + " side: hold the attack button to aim it as a bow, let go to fire (it takes cannon shot)"
                                             : std::string("You take a place on the deck"));
                return;
            }
        }
        tellPlayer(player, "Every other place aboard is taken");
    }

    glm::dvec3 Server::boatOrigin(const Player& rower, const Tomulo::GameObject& body) const {
        if (rower.boatWood < 0 || rower.helmPlace < 0) {
            return body.transform.position;
        }
        return body.transform.position
               - glm::dvec3(Tomulo::World::boatPlaceOffset(static_cast<Tomulo::World::BoatKind>(rower.boatKind), body.transform.rotation.y, rower.helmPlace));
    }

    void Server::takeShipPieces(Player& rower, const Building::PlacedObject& ship) {
        rower.shipPieces.clear();
        const glm::mat3 axes = Building::pieceAxes(ship.rotation);
        for (uint32_t id : world.piecesOn(ship.uid)) {
            const Building::PlacedObject* piece = world.find(id);
            if (piece == nullptr) {
                continue;
            }
            Player::ShipPiece taken;
            taken.asset = piece->asset;
            taken.position = glm::transpose(axes) * glm::vec3(piece->position - ship.position);
            taken.rotation = piece->rotation - glm::vec3(0.0f, ship.rotation.y, 0.0f);
            taken.owner = piece->owner;
            taken.text = piece->text;
            taken.contents = world.getChest(piece->uid);
            rower.shipPieces.push_back(taken);
            const glm::dvec3 where = piece->position;
            world.setChest(piece->uid, Terrain::Inventory());
            woodHits.erase(id);
            world.remove(scene, id);
            sendObjectRemoved(id, where);
            sendChest(id);
        }
        if (!rower.shipPieces.empty()) {
            sendShipPieces(rower, nullptr);
            std::cout << "[server] " << rower.name << " takes the " << rower.shipPieces.size() << " pieces on the ship along" << std::endl;
        }
    }
    void Server::putShipPieces(Player& rower, const Building::PlacedObject& ship) {
        if (rower.shipPieces.empty()) {
            return;
        }
        const glm::mat3 axes = Building::pieceAxes(ship.rotation);
        for (const Player::ShipPiece& piece : rower.shipPieces) {
            Building::PlacedObject object;
            object.asset = piece.asset;
            object.position = ship.position + glm::dvec3(axes * piece.position);
            object.rotation = piece.rotation + glm::vec3(0.0f, ship.rotation.y, 0.0f);
            object.rotation.y = std::fmod(std::fmod(object.rotation.y, 360.0f) + 360.0f, 360.0f);
            object.owner = piece.owner;
            object.text = piece.text;
            const Building::PlacedObject& added = world.add(scene, object);
            world.setChest(added.uid, piece.contents);
            world.setOnShip(added.uid, ship.uid);
            sendAt(added.position, Net::encode(objectAddMessage(added)));
        }
        rower.shipPieces.clear();
        sendShipPieces(rower, nullptr);
        updateColliderGrid();
        terrainDirty = true;
    }
    void Server::addPieceLoot(Terrain::Inventory& into, const std::string& asset, const Terrain::Inventory& contents) {
        // As Server::handleRemove gives a piece back.
        into.woods[0] += Building::woodCostOf(asset);
        if (const int loot = Building::lootKindOf(asset); loot >= 0) {
            into.loot[static_cast<size_t>(loot)] += Building::lootCostOf(asset);
        }
        if (const Terrain::ItemKind item = Building::pieceItemOf(asset); item != 0) {
            into.built[static_cast<size_t>(Terrain::pieceSlot(item))] += 1;
        }
        Terrain::Inventory held = contents;
        for (int k = 1; k < Terrain::ItemKindEnd; k++) {
            const Terrain::ItemKind kind = static_cast<Terrain::ItemKind>(k);
            if (held.items(kind) > 0 && !Terrain::isStatueItem(kind)) {
                Storage::move(held, into, 100000, kind, held.items(kind));
            }
        }
    }
    void Server::loseShipPieces(Player& rower, Terrain::Inventory& into) {
        for (const Player::ShipPiece& piece : rower.shipPieces) {
            addPieceLoot(into, piece.asset, piece.contents);
        }
        const bool had = !rower.shipPieces.empty();
        rower.shipPieces.clear();
        if (had) {
            sendShipPieces(rower, nullptr);
        }
    }
    void Server::sendShipPieces(const Player& rower, Player* to) {
        Net::ShipPiecesMessage message;
        message.rower = rower.id;
        for (const Player::ShipPiece& piece : rower.shipPieces) {
            message.pieces.push_back({piece.asset, piece.position, piece.rotation});
        }
        const std::vector<uint8_t> bytes = Net::encode(message);
        if (to == nullptr) {
            broadcast(bytes, Net::ReliableChannel, true);
        } else if (to->peer != nullptr) {
            send(to->peer, bytes, Net::ReliableChannel, true);
        }
    }
    void Server::boatHullsNear(const Player& rower, const glm::dvec3& origin, std::vector<Tomulo::World::BoatHull>& hulls) {
        hulls.clear();
        const float reach = Tomulo::World::boatHullReach(static_cast<Tomulo::World::BoatKind>(rower.boatKind));
        for (const auto& entry : players) {
            const Player& other = entry.second;
            if (other.boatWood < 0 || entry.first == rower.id) {
                continue;
            }
            const Tomulo::GameObject* body = scene.findById(entry.first);
            if (body == nullptr) {
                continue;
            }
            const glm::dvec3 at = boatOrigin(other, *body);
            const double dx = at.x - origin.x, dz = at.z - origin.z;
            if (dx * dx + dz * dz < static_cast<double>(reach) * reach) {
                hulls.push_back(Tomulo::World::rowedHull(static_cast<Tomulo::World::BoatKind>(other.boatKind), at, body->transform.rotation.y));
            }
        }
        Tomulo::World::mooredHulls(world, origin.x, origin.z, reach, hulls);
    }

    std::vector<bool> Server::takenSeats(const Player& rower) const {
        const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(static_cast<Tomulo::World::BoatKind>(rower.boatKind));
        std::vector<bool> taken(static_cast<size_t>(spec.seats), false);
        for (const auto& entry : players) {
            if (entry.second.passengerOf == rower.id && entry.second.passengerSeat >= 0 && entry.second.passengerSeat < spec.seats) {
                taken[static_cast<size_t>(entry.second.passengerSeat)] = true;
            }
        }
        if (rower.helmPlace >= 0 && rower.helmPlace < spec.seats) {
            taken[static_cast<size_t>(rower.helmPlace)] = true;
        }
        return taken;
    }

    bool Server::moveHelm(Player& player, int place) {
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(player.boatKind);
        if (player.boatWood < 0 || !Tomulo::World::isShip(kind) || place == player.helmPlace) {
            return place == player.helmPlace;
        }
        // The body goes there (the boat stays where it is: boatOrigin).
        auto goTo = [&](int to) {
            if (Tomulo::GameObject* body = scene.findById(player.id)) {
                const float yaw = body->transform.rotation.y;
                body->transform.position += glm::dvec3(Tomulo::World::boatPlaceOffset(kind, yaw, to) - Tomulo::World::boatPlaceOffset(kind, yaw, player.helmPlace));
                body->snap();
            }
            player.helmPlace = to;
        };
        if (place < 0) {
            goTo(-1);
            player.helmUnderWay = false;
            tellPlayer(player, "You take the wheel again");
            return true;
        }
        const int side = Tomulo::World::boatCannon(kind, place);
        if (side == 0) {
            tellPlayer(player, "From the wheel you go only to a cannon: the deck's places are for the crew");
            reject(player, 0, Building::Result::NoSeat);
            return false;
        }
        if (takenSeats(player)[static_cast<size_t>(place)]) {
            tellPlayer(player, "That cannon is manned");
            reject(player, 0, Building::Result::SeatTaken);
            return false;
        }
        // Leaving the wheel the ship keeps on as it went: under way if it was being steered on, else lying still.
        if (player.helmPlace < 0) {
            constexpr uint8_t Steering = Tomulo::PlayerInput::Forward | Tomulo::PlayerInput::Back | Tomulo::PlayerInput::Left | Tomulo::PlayerInput::Right;
            player.helmUnderWay = (player.lastButtons & Steering) != 0;
        }
        goTo(place);
        tellPlayer(player, std::string("You leave the wheel for a cannon on the ") + (side > 0 ? "port" : "starboard")
                               + " side: hold the attack button to aim it as a bow, let go to fire. Nobody steers: the ship "
                               + (player.helmUnderWay ? "holds its course" : "lies still") + " till you take the wheel again (E at it)");
        std::cout << "[server] " << player.name << " left the wheel for cannon " << place << std::endl;
        return true;
    }

    void Server::handleShipPlace(Player& player, const Net::ShipPlaceMessage& request) {
        Tomulo::GameObject* self = scene.findById(player.id);
        if (self == nullptr || player.health <= 0.0f || player.riding) {
            return;
        }
        if (request.moored) {
            // A ship lying moored, at the place chosen: its wheel (taking it, as E at the ship) or a cannon (taking it as its
            // helmsman gone there: alone aboard, ready to fire). Whoever stands on its deck is its crew, as ever.
            const Building::PlacedObject* piece = world.find(request.boat);
            const Building::Asset* asset = piece != nullptr ? Building::findAsset(piece->asset) : nullptr;
            Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
            if (player.boatWood >= 0 || player.passengerOf != 0 || asset == nullptr || !Building::isBoat(*asset) || asset->wood < 0
                || !Tomulo::World::boatKindOf(asset->woodPiece, kind) || !Tomulo::World::isShip(kind)) {
                reject(player, 0, Building::Result::NoSeat);
                return;
            }
            // (Reach as Server::handleSeat allows for a boat.)
            const glm::dvec3 offset = self->transform.position - piece->position;
            if (glm::length(glm::dvec2(offset.x, offset.z)) > Building::SeatReach + 2.4f + asset->size.x * 0.5f) {
                reject(player, 0, Building::Result::NoSeat);
                return;
            }
            if (request.place >= 0 && Tomulo::World::boatCannon(kind, request.place) == 0) {
                tellPlayer(player, "Take its wheel or one of its cannons: lying moored, its deck is to walk about on");
                reject(player, 0, Building::Result::NoSeat);
                return;
            }
            standUp(player, *self);
            boardBoat(player, *self, *piece, request.place);
            if (player.boatWood >= 0 && player.helmPlace >= 0) {
                const int side = Tomulo::World::boatCannon(kind, player.helmPlace);
                tellPlayer(player, std::string("You take the ") + Tomulo::World::boatKindName(kind) + " at a cannon on the " + (side > 0 ? "port" : "starboard")
                                       + " side: hold the attack button to aim it as a bow, let go to fire; E at the wheel steers it");
            }
            return;
        }
        auto rower = players.find(request.boat);
        if (rower == players.end() || rower->second.remote() || rower->second.boatWood < 0
            || !Tomulo::World::isShip(static_cast<Tomulo::World::BoatKind>(rower->second.boatKind))) {
            reject(player, 0, Building::Result::NoSeat);
            return;
        }
        Player& helmsman = rower->second;
        if (&helmsman == &player) {
            moveHelm(player, request.place);
            return;
        }
        if (player.boatWood >= 0) {
            // (Steering a boat of one's own: not over onto another.)
            reject(player, 0, Building::Result::NoSeat);
            return;
        }
        if (request.place < 0) {
            tellPlayer(player, "The wheel is " + helmsman.name + "'s");
            reject(player, 0, Building::Result::SeatTaken);
            return;
        }
        const Tomulo::World::BoatKind kind = static_cast<Tomulo::World::BoatKind>(helmsman.boatKind);
        if (player.passengerOf == helmsman.id) {
            // Along our own ship to the place chosen.
            const std::vector<bool> taken = takenSeats(helmsman);
            if (request.place >= static_cast<int>(taken.size()) || taken[static_cast<size_t>(request.place)]) {
                tellPlayer(player, "That place is taken");
                reject(player, 0, Building::Result::SeatTaken);
                return;
            }
            player.passengerSeat = request.place;
            carryPassengers();
            self->snap();
            const int side = Tomulo::World::boatCannon(kind, request.place);
            tellPlayer(player, side != 0 ? std::string("You man a cannon on the ") + (side > 0 ? "port" : "starboard")
                                               + " side: hold the attack button to aim it as a bow, let go to fire (it takes cannon shot)"
                                         : std::string("You take a place on the deck"));
            return;
        }
        // Aboard from beside it (the water, the shore, a boat alongside) at the place chosen.
        if (player.passengerOf == 0) {
            standUp(player, *self);
        }
        boardAsPassenger(player, *self, helmsman, request.place);
    }
}

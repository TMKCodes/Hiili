#pragma once

#include <cstdint>

namespace Tomulo {
    // Storms: some spells of rain come with a dark sky, a hard wind and lightning. Server/serverstorm.cpp decides where the bolts
    // fall, and what they hurt and burn; Client/stormview.hpp draws them and plays their thunder. Like the rain, a storm is over
    // the whole world at once, and its bolts fall around the players.
    namespace Storm {
        // How many of the spells of rain are storms, and how much longer they go on than plain rain.
        constexpr float Chance = 0.3f;
        constexpr float LongerThanRain = 1.5f;
        // Bolts fall from this much of a storm (0 to 1). The same as Fire::RainStops, and a storm comes in with the rain: what they
        // set alight goes out in the rain, unless an admin calls a bolt on a dry day.
        constexpr float BoltsFrom = 0.35f;
        // The land goes by squares this big (meters), and each square with someone on it gets a bolt every BoltEvery seconds or
        // so at the height of the storm: a player alone sees as many as a crowd does, and the server never has more to do than
        // there are squares with players on them.
        constexpr double CellSize = 4096.0;
        constexpr float BoltEvery = 14.0f;
        // At most this many bolts in a tick: reading the ground far from everyone can take a millisecond.
        constexpr int MostInTick = 2;
        // How far from the player it was picked for a bolt falls (meters): mostly far off, now and then close.
        constexpr float NearestBolt = 150.0f;
        constexpr float FarthestBolt = 3000.0f;
        // Now and then one comes for someone out in the open instead: it falls this close to them (meters).
        constexpr float AtPlayerChance = 0.08f;
        constexpr float AtPlayerNearest = 2.0f;
        constexpr float AtPlayerFarthest = 16.0f;
        // A bolt goes to the tallest tree this close to where it was going to fall (meters); one an admin calls only to a tree
        // right there.
        constexpr float SeeksTrees = 25.0f;
        constexpr float CalledSeeksTrees = 3.0f;
        constexpr float SeeksPieces = 2.5f;
        // Who hears of a bolt (meters): the flash is seen and the thunder heard that far.
        constexpr float SeenReach = 6000.0f;
        // What a bolt does to someone in the open, as a share of their whole health: most right under it, nothing from HurtReach
        // (meters along the ground). Under a roof or under the ground it does nothing.
        constexpr float DirectReach = 2.5f;
        constexpr float DirectHurt = 0.45f;
        constexpr float EdgeHurt = 0.08f;
        constexpr float HurtReach = 8.0f;
        // Who is more than this far under what it struck is not touched by it (meters): someone in a pit.
        constexpr float HurtsBelow = 2.5f;
        inline float hurtAt(float distance) {
            if (distance >= HurtReach) {
                return 0.0f;
            }
            if (distance <= DirectReach) {
                return DirectHurt;
            }
            return DirectHurt + (EdgeHurt - DirectHurt) * (distance - DirectReach) / (HurtReach - DirectReach);
        }
        // How many hops of fire a bolt sets going (Fire::TorchReach): it scorches the spot, and a dry day burns a little round it.
        constexpr int FireReach = 2;
        // The bottom of the clouds (meters, shaders/shader.frag's cloudBase): a bolt comes down from there, or from this far
        // over what it strikes where the land is higher.
        constexpr float CloudBase = 2200.0f;
        constexpr float LeastDrop = 400.0f;
        // How many shapes a bolt has (Primitives::lightningBolt).
        constexpr uint8_t Shapes = 6;
    }
}

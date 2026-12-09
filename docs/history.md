# Development history

[← Docs](README.md)

How Hiili grew, milestone by milestone. For release-by-release changes, see the [changelog](../CHANGELOG.md).

## How it started

I started learning Vulkan 3D programming through [Vulkan Tutorial](https://vulkan-tutorial.com/) and [Brendan Galea's videos](https://www.youtube.com/watch?v=Y9U9IE0gVHA&list=PL8327DO66nu9qYVKLDmdLW_84-yE4auCR) to take my game development skills from 2D to 3D, since it seemed so hard to get work even as a web developer.

## 2022

- **8.8.2022** Working on the basic functionality.

## October 2026: the engine

- Descriptor sets, depth buffer, textures, OBJ model loading and a fly camera.
- A scene with multiple objects, transforms, shared models and materials, and a ground plane.
- Mipmapped textures and a fixed-timestep game loop with render interpolation.

## October 2026: becoming a game

- **Multiplayer:** a client–server prototype over ENet, with a headless HiiliServer, players with bodies and snapshot interpolation. Then client-side prediction with reconciliation. The server ticks at 20 Hz.
- **Building** as part of normal play with a hotbar (no build mode), synced by the server and saved to a world file.
- **Digging:** voxel terrain with shovel and pickaxe, soil, clay and rock, material counted in litres and conserved, and loose soil that slumps.
- **Sound:** procedural effects for digging, footsteps, water and rain. No audio files. Later made over with animal voices, ringing wood and stone, cave echo, wind, birds, crickets and owls, and a little quiet music.
- **Chickens,** the first animal.
- **More to craft:** tables, benches, beds, windows, barrels and lanterns, in every wood.
- **Life in the water:** fish, lily pads and reeds. Then **fishing** with a proper fight on the line, and more fish, ducks, frogs, dragonflies and fireflies.
- **Boats:** a rowing boat to fish from.
- **Notice boards** for notes and trade requests.
- **Ingots, glass and bricks** from ore, sand and clay.
- **Swords and armour** in copper, iron and gold, with sword skills on F1–F4.
- **Bows and arrows,** then **bows of every wood**, and **combat levels** as in Old School RuneScape.
- **Shields.**
- **The first boss,** Krikkenkakkelkookel.
- **Lava** deep in the rock.
- **14.10.2026** Aino, the first NPC, and **villages** with villagers.
- **26.10.2026** **Wanderers** (wandering traders) replace Aino, people can die and come back, and wanderers offer **quests**.

## November 2026

- **2.11.2026** **Fire** that spreads and burns out, with ground that heals over time.
- **3.11.2026** **Players with real bodies:** faces, hair, hands with fingers. **Market stalls** for selling to other players for KAS. **Storms** with lightning.
- **23.11.2026** **Bigger boats:** fishing skiff, sloop and longship. Then **ships to fight in:** brigantine, galleon and man-of-war, with cannons, crews, holds, cabins and chests.
- **24.11.2026** **The flying ship.**

## December 2026

- **1.8.0** Encrypted connections, Argon2id passwords, account deletion, update checks and [Continuum](https://github.com/codecustard/continuum) support.
- **1.9.0** The game no longer sells anything for KAS. Land parcels become rare monster and boss drops.

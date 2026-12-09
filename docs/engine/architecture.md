# Engine and architecture

[← Docs](../README.md)

Hiili runs on Tomulo, its own Vulkan engine (the `Tomulo` namespace in the code). This page is for people working on the code. For the design rules, see [HIILI_DESIGN.md](../HIILI_DESIGN.md); for models and animations, see [Adding 3D models and animations](../adding-3d-models-and-animations.md).

## Code layout

- `src/Scene`, `src/Simulation`, `src/Game` (world content, player rules, building), `src/Terrain` and `src/Net` (protocol and client connection) build the `HiiliShared` library, with no Vulkan or GLFW, so the server runs exactly the same simulation.
- `src/Server` is the server program on top of it.
- `src/Renderer`, `src/Client`, `src/Audio`, `src/Input`, `src/Wallet` and the `src/application*.cpp` files are the game client.

## Game loop

The world is simulated in fixed steps (`Tomulo::Simulation`, 20 Hz by default, like the server) and rendered as often as possible.

- Each frame, the elapsed time goes into an accumulator and `Scene::update` runs once per whole step (at most 5 steps per frame; if the simulation falls further behind, the extra time is dropped rather than piling up).
- The renderer draws every object interpolated between its previous and current step, so motion is smooth at any frame rate. After teleporting an object, call `object.snap()` so it doesn't visibly slide.
- **Gameplay logic belongs in the simulation step** (`GameObject::update` / `Scene::update`), never in rendering.
- The camera is local view state and updates every frame for the lowest input latency.

## Scene

The world is built in `World::build()` in `src/Game/world.cpp`. The server runs the same code, so objects there only *name* their model and material (`object.modelName = "models/cube.obj"`, `object.materialName = "textures/crate.png"`), and the client loads them afterwards (`Application::bindRenderResources`).

In client-only code, models and materials (a material is currently one texture) come from `renderer->getAssets()`. Each is loaded once and can be shared by any number of objects:

```cpp
Tomulo::Model* cube = assets->loadModel("models/cube.obj");
Tomulo::Material* crate = assets->loadMaterial("textures/crate.png");
// Transform(position, rotation in degrees (applied Y, X, Z), scale)
Tomulo::GameObject& box = scene->addObject("box", cube, crate,
    Tomulo::Transform(glm::vec3(0.0f, 0.0f, -4.0f), glm::vec3(0.0f, 45.0f, 0.0f), glm::vec3(1.5f)));
box.spin = glm::vec3(0.0f, 20.0f, 0.0f); // optional, degrees per second
```

- Generated meshes go through `assets->createModel(name, vertices, indices)`, for example the cubes from `Tomulo::Primitives`.
- Meshes that change at runtime (terrain chunks) use `assets->createDynamicModel(vertices, indices)` and `assets->retireModel(model)`, which frees the old mesh once no frame in flight still draws it.
- Objects can be moved at runtime through `scene->find("box")->transform`.
- Up to `MAX_MATERIALS` (32, in `src/Renderer/assets.hpp`) materials are supported.
- `loadModel` also reads glTF (`.gltf` / `.glb`). For a skeleton and animation clips, use `Tomulo::Rig` (`src/Client/rig.hpp`).
- Re-run `cmake` after adding asset files so they get copied to `build/`.

## Rendering

Per frame, the camera's view and projection go in a uniform buffer (descriptor set 0). Each object's model and normal matrix are sent as push constants, and its material's texture is bound as descriptor set 1. Textures get a full mip chain generated on the GPU and trilinear (plus anisotropic, when supported) filtering.

## Assets

Placeable assets are listed in `Building::palette()` in `src/Game/building.cpp`, each with an id (`crate`, `pillar`, `crafting_table`, `torch`...), a model, a material and a size. The network and world file only carry the id, so how an asset looks can change without touching saved worlds. Later an id could be a content hash of a player's own glTF model.

The test textures and `models/cube.obj` are original assets made by scripts in `tools/`:

```
python3 tools/generate_test_texture.py
python3 tools/generate_scene_textures.py
python3 tools/generate_player_textures.py
python3 tools/generate_build_textures.py
python3 tools/generate_terrain_textures.py
python3 tools/generate_wood_textures.py
python3 tools/generate_cube_model.py
python3 tools/generate_boss_textures.py
```

Sound is all synthesized at runtime: there are no audio files.

## Terrain

The terrain (`src/Terrain`, shared) is a grid of 0.5 m voxels, each a fill level 0–255 and a material.

- **Size:** about 1,048 × 1,048 km, from 3.2 km below the spawn level up to about 6 km above it, with a bedrock floor. See the constants at the top of `src/Terrain/terrain.hpp`.
- **Generation:** from a seed, with integer-only noise, so the server and every client get exactly the same ground.
- **Storage:** sparse, in chunks of 32³ voxels (16 m). Only a chunk someone changed takes memory or space in the terrain file; everything else is regenerated when read. All changes work in integer units, so material is conserved exactly.
- **Meshing:** clients stream terrain around the camera and draw it as a smooth surface (surface nets) for the chunks within 160 m, nearest first, unloading those behind and remeshing only chunks an edit touches. Meshes, trees and grass are built on worker threads (each with its own copy of the terrain from the seed, plus the edits around the work), GPU buffers included. Nothing waits for the GPU: new meshes and textures are uploaded by the next frame's commands, and old ones are freed on a thread of their own.

## Networking

The protocol (message layout in `src/Net/protocol.hpp`) is versioned by `ProtocolVersion`; the server turns away clients with another version. Networking uses ENet over UDP.

### Input and snapshots

- Clients send their input (W/A/S/D as bits plus the camera yaw) every tick on an unreliable channel, numbered. Each packet repeats the last 8 inputs, so a lost packet costs nothing.
- The server applies each input once, in order, one per tick (two per tick to work off a backlog).
- Every tick (20 Hz) the server sends each client a snapshot: its own player exactly (with the number of its last applied input), the nearest players within 150 m (at most 1024) and the animals within 110 m.
- Others are sent as **deltas** against a snapshot the client has acknowledged, in 5 cm steps and 8-bit angles: a walking player costs about 4 bytes, a still one 2, one sent whole about 9.
- Far players (beyond 50 m, or past the nearest 16) are in every second snapshot; beyond 100 m (or past the nearest 32) every fourth.
- Rough upload: 1000 players spread over the world need about 20 Mbit/s; 400 in one place about 36 Mbit/s; 1000 in one place, each seeing all others, some 250 Mbit/s.
- Joins and leaves go on a reliable channel.

### Prediction and interpolation

- **Your own player is predicted:** the client applies each input at once with the same code as the server (`World::applyInput`). When a snapshot arrives, it takes the server's position, replays the inputs the server hasn't applied yet, and compares. Small differences fade out over about 0.1 s; differences over 2 units snap.
- **Other players are drawn about 100 ms in the past**, interpolated between the two snapshots around that time.
- Collision samples the terrain's density around the player's box, identically on server and client.

### World changes

- **Building:** the client sends place and remove requests on the reliable channel. The server checks them (known asset, inside the world, not on another object's exact spot, object limit, rate limit of 8 at once then 4 per second), gives the object an id and tells every client, or refuses with a reason.
- **Digging:** the client sends a terrain request (dig or place, tool, aimed point and surface normal). The server checks the rate, the reach (5.5 m from the eyes), that the point is on the surface, the tool and the bag, then applies it and sends only the changed voxels (about 70–250 bytes per dig). The digging client shows its dig at once and reconciles with the server's answer.
- **Area streaming:** what players changed reaches each player in 64 × 64 m areas, those within about 384 m, nearest first, as fast as the connection allows (capped in total by `--area-rate`). An area left more than 512 m behind is sent again whole on return.
- Passwords are checked on their own threads, so a crowd joining doesn't hold up the game.

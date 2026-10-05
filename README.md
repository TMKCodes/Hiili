# Tomulo

Tomulo is Vulkan C++ 3D Engine for Game programming. 

# Background

I've started learning Vulkan 3D programming through [Vulkan Tutorial](https://vulkan-tutorial.com/) and
[Brendan Galea's videos](https://www.youtube.com/watch?v=Y9U9IE0gVHA&list=PL8327DO66nu9qYVKLDmdLW_84-yE4auCR) to upgrade my game development skills from 2D to 3D. Since it seems so hard to get work even as web developer.

# Current status

8.8.2022 Working on the basic functionality.  
10.2026 Descriptor sets, depth buffer, textures, OBJ model loading and a fly camera.  
10.2026 Scene with multiple objects, transforms, shared models and materials and a ground plane.  
10.2026 Mipmapped textures and a fixed-timestep game loop with render interpolation.  
10.2026 Client-server multiplayer prototype (ENet): headless TomuloServer, players with bodies, snapshot interpolation.

# Building

Builds with CMake on Linux and on Windows (MinGW).

1. Dependencies:
    * Vulkan SDK or loader, headers and `glslc` -- Graphics API and shader compiler
    * GLFW 3.3+ -- Window creation and input
    * GLM -- 3D mathematics
    * CMake -- Building

    Bundled under `external/`: stb_image (images), tinyobjloader (OBJ models) and ENet (networking),
    with their licenses.

    Arch based Wayland distributions:
    ```
    pamac install vulkan-tools vulkan-validation-layers shaderc glfw-wayland glm cmake
    ```
    Debian/Ubuntu:
    ```
    sudo apt install cmake g++ libvulkan-dev vulkan-validationlayers glslc libglfw3-dev libglm-dev
    ```

2. Clone the repository:
    ```
    git clone https://github.com/TMKCodes/tomulo.git
    cd tomulo
    ```

3. Linux: compile the shaders, then build and run from `build/`:
    ```
    mkdir -p build/shaders
    glslc shaders/shader.vert -o build/shaders/vert.spv
    glslc shaders/shader.frag -o build/shaders/frag.spv
    cmake -S . -B build
    cmake --build build -j 8
    cd build && ./Tomulo
    ```
    `tomulo-linux.sh` does the same in one go.

4. Windows (MinGW, e.g. TDM-GCC): install the Vulkan SDK and CMake, download the GLFW 64-bit
   Windows binaries and GLM, then create `.env.cmake` in the repository root (it is gitignored):
    ```
    set(MINGW_PATH "C:/TDM-GCC-64")
    set(VULKAN_SDK_PATH "C:/VulkanSDK/<version>")
    set(GLFW_PATH "C:/libs/glfw")
    set(GLM_PATH "C:/libs/glm")
    ```
    Then in PowerShell:
    ```
    mkdir build\shaders -Force
    glslc shaders\shader.vert -o build\shaders\vert.spv
    glslc shaders\shader.frag -o build\shaders\frag.spv
    cmake -S . -B build -G "MinGW Makefiles"
    cmake --build build -j 8
    cd build; .\Tomulo.exe
    ```

5. Server only (headless machines): `TOMULO_BUILD_CLIENT=OFF` builds just `TomuloServer`, which needs
   only a C/C++ compiler, CMake and GLM (no Vulkan SDK, GLFW or shaders).
    ```
    # Linux (Debian/Ubuntu: sudo apt install cmake g++ libglm-dev)
    cmake -S . -B build-server -DTOMULO_BUILD_CLIENT=OFF
    cmake --build build-server -j 8
    ./build-server/TomuloServer
    ```
    ```
    # Windows (PowerShell, .env.cmake needs MINGW_PATH and GLM_PATH)
    cmake -S . -B build-server -G "MinGW Makefiles" -DTOMULO_BUILD_CLIENT=OFF
    cmake --build build-server -j 8
    .\build-server\TomuloServer.exe
    ```
   The normal build (step 3 or 4) builds both `Tomulo` and `TomuloServer`.

Always run the engine from `build/`. Shaders, textures and models are loaded relative to the working
directory, and the build copies `textures/` and `models/` there. Re-run `cmake` after adding new
source or asset files. Debug builds (no `NDEBUG`) enable the Vulkan validation layers.

Options: `--stats` prints simulation and render rates once per second, `--tick-rate N` sets the
simulation rate in Hz (default 60), e.g. `./Tomulo --stats --tick-rate 30`.

# Controls

| Input | Action |
| --- | --- |
| W / A / S / D | Move forward / left / back / right |
| Space or E | Move up |
| Left Ctrl or Q | Move down |
| Left Shift | Move faster |
| Hold right mouse button | Look around |
| Esc | Release the mouse, press again to quit |

Online (see Multiplayer) the camera follows your player and W/A/S/D walk it, relative to where the
camera looks. Hold the right mouse button to look around, V switches between third and first person
(your own body is hidden in first person) and F toggles the free fly camera (your player stands still).

# Assets

`textures/tomulo.png`, `textures/ground.png`, `textures/crate.png`, `textures/player_0..3.png` and
`models/cube.obj` are original test assets made by the scripts in `tools/`
(`python3 tools/generate_test_texture.py`, `python3 tools/generate_scene_textures.py`,
`python3 tools/generate_player_textures.py`, `python3 tools/generate_cube_model.py`).

# Scene

The world is built in `World::build()` in `src/Game/world.cpp`. The server runs the same code, so
objects there only name their model and material (`object.modelName = "models/cube.obj"`,
`object.materialName = "textures/crate.png"`) and the client loads them afterwards
(`Application::bindRenderResources`). Add world objects there, the same way as the existing ones.

In client-only code, models and materials (a material is currently one texture) come from
`renderer->getAssets()`. Each one is loaded once and can be shared by any number of objects:

```cpp
Tomulo::Model* cube = assets->loadModel("models/cube.obj");
Tomulo::Material* crate = assets->loadMaterial("textures/crate.png");
// Transform(position, rotation in degrees (applied Y, X, Z), scale)
Tomulo::GameObject& box = scene->addObject("box", cube, crate,
    Tomulo::Transform(glm::vec3(0.0f, 0.0f, -4.0f), glm::vec3(0.0f, 45.0f, 0.0f), glm::vec3(1.5f)));
box.spin = glm::vec3(0.0f, 20.0f, 0.0f); // optional, degrees per second
```

Generated meshes go through `assets->createModel(name, vertices, indices)`, for example the ground
from `Tomulo::Primitives::plane(size, uvRepeat, ...)`. Objects can be moved at runtime through
`scene->find("box")->transform`. Up to `MAX_MATERIALS` (32, in `src/Renderer/assets.hpp`)
materials are supported. Re-run `cmake` after adding new asset files so they get copied to `build/`.

Per frame the camera's view and projection go in a uniform buffer (descriptor set 0). Each object's
model and normal matrix are sent as push constants and its material's texture is bound as
descriptor set 1. Textures get a full mip chain generated on the GPU and trilinear (plus
anisotropic, when supported) filtering.

# Game loop

The world is simulated in fixed steps (`Tomulo::Simulation`, 60 Hz by default) and rendered as
often as possible. Each frame the elapsed time goes into an accumulator and `Scene::update` runs
once per whole step (at most 5 steps per frame; if the simulation falls further behind, the extra
time is dropped instead of piling up). The renderer draws every object interpolated between its
transform at the previous and the current step, so motion is smooth at any frame rate. After
teleporting an object, call `object.snap()` so it doesn't visibly slide to the new place.

Gameplay logic belongs in the simulation step (`GameObject::update`/`Scene::update`), never in
rendering. `src/Scene` and `src/Simulation` don't use Vulkan or GLFW, so a headless server can
run the same simulation. The camera is local view state and updates every frame for the lowest
input latency.

# Multiplayer

`TomuloServer` is a headless, authoritative server (Linux and Windows, no Vulkan). It runs the same
world simulation as the client, applies each player's input and sends snapshots. Each connected
client gets a player: a blocky body in one of four colors that turns to where its player looks
(the nose shows the direction).

Linux, from `build/` (three terminals):
```
./TomuloServer --bind 127.0.0.1
./Tomulo --connect 127.0.0.1 --name alice
./Tomulo --connect 127.0.0.1 --name bob
```
Windows (PowerShell, from `build\`):
```
Start-Process .\TomuloServer.exe -ArgumentList '--bind','127.0.0.1'
Start-Process .\Tomulo.exe -ArgumentList '--connect','127.0.0.1:7777','--name','alice'
Start-Process .\Tomulo.exe -ArgumentList '--connect','127.0.0.1:7777','--name','bob'
```
Without `--connect` the client runs offline as before.

Server options: `--bind ADDRESS` (default all interfaces; `127.0.0.1` keeps it local and avoids the
Windows Firewall prompt), `--port N` (default 7777), `--tick-rate N` (default 60), `--bots N`
(server-controlled players walking in circles), `--duration SECONDS` (stop by itself), `--stats`.
Stop it with Ctrl+C. Playing over a network needs the UDP port open in the firewall.

Client options: `--connect HOST[:PORT]`, `--name NAME`, `--demo-input` (your player walks in a circle
by itself, for tests), plus `--stats` (adds snapshot rate, round trip time and player positions).

How it works:
- `src/Scene`, `src/Simulation`, `src/Game` (world content and player rules) and `src/Net` (protocol
  and client connection) build the `TomuloShared` library without Vulkan or GLFW; `src/Server` is the
  server program on top of it.
- Clients send their input (W/A/S/D as bits plus the camera yaw) every tick on an unreliable channel.
  The server applies the latest input in each fixed step and sends a snapshot of all players every
  2 ticks (30 per second). Joins and leaves (Spawn/Despawn) go on a reliable channel.
- Clients draw players 100 ms in the past, interpolating between the two snapshots around that time,
  so motion is smooth despite the snapshot rate and small delays.
- The protocol (message layout in `src/Net/protocol.hpp`) is versioned; the server turns away clients
  with another version.

Known limitations of the prototype: your own player also waits for the server (no client side
prediction yet), so it reacts about 100 ms plus the round trip late; players walk through objects
(no collision); only players are networked (the static world is built identically everywhere, the
spinning cube spins locally); no authentication or encryption.

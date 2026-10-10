# Adding 3D models and animations

Until now, everything you see in TerraForge was either a hand-coded shape in
`src/Renderer/primitives.cpp` (a box, a tool, a torch...), or a creature built from a C++ table of boxes
with hand-written trig driving them (`src/Client/chickenview.cpp`'s `ChickenParts`/`CowParts`/etc.,
`Application::updateRigs` for a player's body). The textures those shapes wear are made by the scripts in
`tools/` (`python3 tools/generate_*_textures.py`), but the *shapes themselves* were never imported from a
3D tool -- there was no code to do it.

This page is about the code added to fix that: loading a real 3D model (and, if it has one, its skeleton
and animation clips) from a [glTF 2.0](https://www.khronos.org/gltf/) file (`.gltf` or `.glb`), the
standard interchange format every modern 3D tool (Blender, among others) can export. It covers the whole
path from modeling to a moving object in the game.

## When to still use a hand-coded shape

A `Primitives::` function or a `Part[]` table (see `src/Client/chickenview.cpp`) is still the right call
for a small, simple, blocky shape -- a tool, a torch, a crate -- where opening a 3D tool would be more
effort than writing the box. Reach for a glTF file once the shape needs real modeling (more than a
handful of boxes), or once you want it to *bend* somewhere instead of just having rigid parts swing.

## Two kinds of animation

TerraForge's "animation" has always meant several rigid GameObjects (a head, a torso, an arm...) with
their own `Transform`s, repositioned every frame by code. `Tomulo::Rig` (`src/Client/rig.hpp`) generalizes
exactly that, driven by a file instead of hand-written trig, and adds one more thing hand-written trig
never gave this engine: a single mesh that actually bends.

- **Rigid hierarchy** -- several separate parts, each its own GameObject, each repositioned every frame.
  No shader or renderer change was needed for this: a part's `Model` never changes, only its `Transform`.
  Use this for anything built like the existing creatures: boxy, jointed, no smoothly curving skin.
- **Vertex (bone) skinning** -- one continuous mesh that deforms, e.g. a rounded limb that actually bends
  at the elbow instead of two rigid boxes hinging. `Tomulo::Rig` re-skins such a mesh on the CPU every
  frame (up to 4 weighted bones per vertex, blended) and re-uploads it through
  `Tomulo::Assets::createDynamicModel` / `retireModel` -- the same mechanism already used to re-upload a
  terrain chunk after you dig it. No shader or pipeline change was needed for this either. CPU skinning
  costs scale with (vertex count) x (skinned instances on screen); fine for a handful of characters, not
  thousands -- if you ever need a crowd of skinned characters, that's the point to look at GPU skinning
  instead (a real renderer change: a second vertex format, a second pipeline, and per-object joint
  matrices sent some way other than the current 128-byte push constant, which already holds the model and
  normal matrix -- see `shaders/shader.vert`).

Both kinds can live in the same file and the same `Tomulo::Rig` instance: a node with no skin moves
rigidly, a node with a skin gets re-skinned, and `Rig::update` decides per node automatically.

One thing glTF does *not* give you here: **materials and textures are not read from the file.** A glTF
material/image is ignored completely, the same way an OBJ's `.mtl` is ignored today -- a part's texture is
still assigned the usual way, through `GameObject::materialName` (see `# Scene` in `README.md`). This
keeps one texture naming scheme for every asset in the game, hand-coded or imported.

## 1. Modeling and animating the asset

Use [Blender](https://www.blender.org/) (free) or any tool that exports glTF 2.0. A few things matter for
the engine to read the file correctly and for it to look right:

- **Export as glTF 2.0 Binary (`.glb`)** -- one file, no separate `.bin`/textures to lose track of. A
  plain-text `.gltf` (with an embedded `data:` buffer, or a companion `.bin`) works too; both extensions
  are recognized.
- **Apply all transforms** before exporting (Blender: Object > Apply > All Transforms). The engine reads
  each node's translation/rotation/scale directly; leftover object-level transforms end up baked into
  places you didn't expect.
- **Triangulate.** Only triangle primitives are read; anything else is rejected.
- **Y up.** glTF's own convention, and the one this engine already uses (`Tomulo::Transform`).
- **At most 4 bone influences per vertex** for a skinned mesh (`JOINTS_0`/`WEIGHTS_0`) -- the glTF
  standard limit, and what `Tomulo::Rig`'s skinning reads.
- **Keep animations to simple TRS keyframes** (translation/rotation/scale), LINEAR or STEP interpolation.
  CUBICSPLINE tangents are read but not honored (only the keyframe value itself is used, sampled as
  LINEAR) -- harmless, just less smooth than a tangent-aware importer would give you.
- A node can carry a mesh, a skin, both, or neither (a plain joint/empty transform node) -- all of this is
  read.

Put the finished file in `models/`. Re-run CMake afterwards (`cmake -S . -B build`/`build-debug`/etc.) so
it gets copied next to the built executable -- see `# Building` in `README.md`.

## 2. A static model, no animation

If the file has no rig you care about -- a detailed prop, modeled as one connected mesh, maybe with
several parts baked in one piece -- load it exactly like the existing `models/cube.obj` test asset. Every
node in the file is flattened (by its own place in the node hierarchy) into one static mesh:

```cpp
Tomulo::Model* statue = assets->loadModel("models/statue.glb");
Tomulo::Material* stone = assets->loadMaterial("textures/stone.png");
scene->addObject("statue", statue, stone, Tomulo::Transform(glm::vec3(2.0f, 0.0f, -6.0f)));
```

No `Tomulo::Rig` needed here -- `Tomulo::Model`'s constructor already dispatches `.gltf`/`.glb` to a glTF
loader the same way it already dispatches `.obj` to `tinyobjloader` (`src/Renderer/model.cpp`).

## 3. An animated rig

`Tomulo::Rig` (`src/Client/rig.hpp`) is for a file with a node hierarchy and animation clips you want to
play. It creates one GameObject per mesh-bearing node, assigns a part's `Model` for you (shared/cached for
a rigid part, re-skinned per instance for a skinned one), and `update()` re-poses (or re-skins) every part
each frame from whichever clip is playing.

`tools/generate_demo_rig.py` writes `models/demo_rig.gltf`, a small hand-built file that exercises both
animation kinds at once, used as this tutorial's example (and as `tools/gltf_selftest.cpp`'s fixture -- see
below). It has:

- `Post` -> `Board`: a plank on a post. The `Swing` clip rotates `Board` back and forth -- a rigid part.
- `ReedRoot` -> `ReedTip` (two joints) skinning one vertical strip mesh, `ReedMesh`. The `Wave` clip
  rotates `ReedTip` back and forth, and the whole strip visibly bends, base to tip.

```cpp
// Build it once: python3 tools/generate_demo_rig.py
Tomulo::Rig* post = new Tomulo::Rig(assets, scene, "models/demo_rig.gltf", "my_post");
for (uint32_t id : post->partIds()) {
    Tomulo::GameObject* part = scene->findById(id);
    part->materialName = "textures/tomulo.png"; // Tomulo::Rig never reads the file's own materials.
    bindRenderResources(*part); // resolves .material from materialName, like any other GameObject.
}
post->root = Tomulo::Transform(glm::vec3(3.0f, 0.0f, 9.0f)); // where the whole rig stands.
post->play("Swing"); // or play("Wave", false) to play once and stop instead of looping.

// Every frame:
post->update(frameSeconds);

// Later, taking it out of the world:
delete post; // retires any outstanding skinned Model and removes every part's GameObject.
```

`Rig::play` switches the *whole file's* active clip; it does not blend between two clips playing at once,
or run one clip per part. `Application::placeDemoRig` (`src/application.cpp`, next to where the sky and
rain objects are created) spawns two separate `Rig` instances of `models/demo_rig.gltf` near spawn, one on
`"Swing"` and one on `"Wave"`, so both parts of the demo file are visible and moving at the same time --
run the client and look for them close to the login spawn point.

A part's own GameObject id, if you need to find one by name (e.g. to attach something to a hand bone),
comes from `Rig::partIds()`, in the same order as the glTF file's nodes.

### Why rotations have one limitation

`Tomulo::Transform` stores rotation as Euler degrees (`src/Scene/transform.hpp`), while glTF animates
quaternions. `Rig::update` converts one to the other with the exact inverse of
`Transform::orientation()`'s composition (yaw around Y, then pitch around X, then roll around Z). That
conversion is exact for a single axis turning at a time -- a leg swinging, a head turning, a board
rotating on its hinge, everything every creature in this game actually needs -- but can drift under
simultaneous rotation on more than one axis at once (gimbal lock). If you hit this, keep the clip to one
rotating axis per node, which is also simply easier to read as an animator.

## Verifying a new asset

- **Headless**: `tools/gltf_selftest.cpp` loads `models/demo_rig.gltf` through `Tomulo::GltfAsset`
  directly -- no Vulkan, no GLFW, no GPU -- and checks the node/mesh/animation counts, samples the `Swing`
  clip at a few known times, and skins the `Wave` mesh to confirm the tip actually moves while the base
  stays put. Build the `gltf_selftest` target (next to the existing `htn_selftest`) and run it **from the
  repository root** (it reads `models/demo_rig.gltf` relative to the working directory, and unlike the
  main game executable this small dev tool has no CMake step copying assets next to it):
  ```
  cmake --build build --target gltf_selftest
  ./build/gltf_selftest
  ```
- **In the running game**: build and run the client as usual (`# Building` in `README.md`); the two demo
  rigs are placed near the spawn point. For your own asset, do the same as `Application::placeDemoRig`:
  load it, assign a material, place it, play a clip, and look at it.

## Where everything lives

| What | Where |
| --- | --- |
| glTF parsing, hierarchy, animation sampling, CPU skinning math (no Vulkan/GLFW) | `src/Renderer/gltfasset.hpp`/`.cpp` (`Tomulo::GltfAsset`) |
| `.gltf`/`.glb` dispatch for a plain static `loadModel()` | `src/Renderer/model.cpp` (`Model::loadGltfFlattened`) |
| Caching a parsed glTF file by path | `src/Renderer/assets.hpp`/`.cpp` (`Assets::loadGltfAsset`) |
| Playing an animated rig (rigid parts and/or a skinned mesh) | `src/Client/rig.hpp`/`.cpp` (`Tomulo::Rig`) |
| The demo asset used above | `tools/generate_demo_rig.py` -> `models/demo_rig.gltf` |
| The headless test of the parser/animation/skinning math | `tools/gltf_selftest.cpp` (CMake target `gltf_selftest`) |
| The in-game example | `Application::placeDemoRig`, `src/application.cpp` (near the sky/rain objects, ticked next to `updateRigs`) |
| Vendored glTF reader (MIT) | `external/tinygltf/` (`tiny_gltf.h`, `json.hpp`) |

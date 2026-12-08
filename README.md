# Hiili

Hiili is a sandbox game: a voxel world to dig, build and chop trees in, with multiplayer. It is written in C++ on the Vulkan based Tomulo engine (the `Tomulo` namespace in the code). 

# Background

I've started learning Vulkan 3D programming through [Vulkan Tutorial](https://vulkan-tutorial.com/) and
[Brendan Galea's videos](https://www.youtube.com/watch?v=Y9U9IE0gVHA&list=PL8327DO66nu9qYVKLDmdLW_84-yE4auCR) to upgrade my game development skills from 2D to 3D. Since it seems so hard to get work even as web developer.

# Current status

8.8.2022 Working on the basic functionality.  
10.2026 Descriptor sets, depth buffer, textures, OBJ model loading and a fly camera.  
10.2026 Scene with multiple objects, transforms, shared models and materials and a ground plane.  
10.2026 Mipmapped textures and a fixed-timestep game loop with render interpolation.  
10.2026 Client-server multiplayer prototype (ENet): headless HiiliServer, players with bodies, snapshot interpolation.  
10.2026 Client-side prediction with reconciliation; building as part of normal play with a hotbar (no build mode): place and remove objects, synced by the server and saved to a world file. Server ticks at 20 Hz by default.  
10.2026 Voxel terrain you can dig: shovel and pickaxe, soil / clay / rock, carried material counted in liters (conserved), loose soil slumps to its angle of repose; synced by the server and saved.
10.2026 Sound: procedural effects for digging, footsteps, water and rain (M mutes). No audio files.
10.2026 Chickens: the first animal. They wander near the players (server side), die to any tool or the fist, and drop raw chicken and feathers that F loots into the bag.
10.2026 More to craft: a table, a bench, a bed (feathers and leather), windows (glass), a barrel (iron) and a lantern that gives light (glass, iron and a torch), in every wood.
10.2026 Life in the water: schools of fish in the lakes, ponds and rivers, lily pads on shallow water and reeds along the shore (only for the eyes, the same for everyone).
10.2026 Fishing: craft a fishing rod (three wood slanting and a feather), cast the float onto water with the left button, strike when a fish pulls it under (not at a nibble), then fight it: hold to reel, ease off when it runs, never let the line snap or go slack. Roach, carp and hard-fighting pike.
10.2026 More fish and more life in the water: perch, bream, trout (more in the rain), eels (at night), rare catfish, golden carp and pearls, the legendary sturgeon of the deepest water, and old boots; ducks and frogs (animals like the chickens: hit them, they flee; kill them for raw duck, feathers and frog legs), dragonflies by day, fireflies at night, and fish leaping out of the water.
10.2026 Boats: craft a rowing boat at the crafting table (wood: two sides on a bottom, W W over WWW), put it down on water, E gets in, W A S D row it, and the fishing rod fishes from it; E or Space gets out (onto the shore when it is near).
10.2026 Notice boards: craft one (WWW, WFW, W W: wood and a feather), put it up, and E opens it. T pins a written note for everyone who passes (its writer or the board's owner takes it down). N posts a trade request (what you want, and what you pay from a hotbar stack: the payment waits on the board), fill other players' notices for their payment, and collect what was brought to yours, even if it was filled while you were away.
10.2026 Ingots: mine ore (iron, copper, gold) and coal from rock with the pickaxe, then at a crafting table three ore in a row over one coal in the middle (OOO over .K.) make an ingot of that metal. Glass is three sand over a coal (SSS over .K.), bricks three clay and a coal (CC over CK).
10.2026 Swords and armour: copper, iron and gold swords (two ingots on a wooden grip) and armour (helmet, chestplate, leggings, boots of ingots), crafted at the crafting table. Armour is put on in the inventory's armour slots (left of the bag) and shown on the body: a full set takes 20 % (copper), 35 % (iron) or 50 % (gold) off every hit, and every hit wears each piece down until it breaks (copper 40 hits, gold 60, iron 80; the slot shows what is left). With a sword in hand F1 lunges, F2 whirls round striking everyone near, F3 lands a heavy blow, F4 guards (hits take a quarter and throw the striker back).
10.2026 Bow and arrows: a bow (a bent stave of wood strung with leather: `_WL / W_L / _WL` at the crafting table, W any wood, L leather) and arrows (stone over wood over a feather, a column: four arrows). With the bow in hand hold the left button to draw it (a full draw takes about a second; the line above the hotbar shows how far) and let go to shoot where you aim. The longer the draw, the farther and harder the arrow flies (up to about a gold sword's strike); arrows fall as they fly, so aim above far targets. An arrow that hits a player or an animal is used up; one that hits the ground, a tree or a building sticks there for 90 seconds, and walking over it picks it back up. Armour takes its share of arrow hits too, and nobody is hurt by arrows in a parcel. Aiming: when you start drawing, the view turns to where the cursor points; from then on the mouse turns the view (no need to hold the right button) and the arrow goes to the crosshair in the middle of the screen. In third person the camera moves in over your right shoulder while you draw. The view zooms in a little, a dotted arc shows the arrow's real flight (it drops with distance) and a marker shows where it will land.
10.2026 Shields: a wooden shield (`WWW / WIW / WWW`, W any wood, I an iron ingot) and an iron shield (`III / IWI / III`). Put one on in the shield slot under the armour slots in the inventory (I). Hold Q (or the middle mouse button) to raise it: you walk slower and can't strike or shoot, but a hit from in front takes 60 % (wooden) or 80 % (iron) less damage and barely throws you, and an arrow from in front is stopped. Hits from behind get past it. Every blocked hit wears it down (wooden 50 hits, iron 140) until it breaks. Others see the shield on your left arm, and raised in front of you when you block.
10.2026 The first boss, Krikkenkakkelkookel: antlers, a dragon's body, pig's hooves, a pony's tail, camel's humps, eagle's wings, octopus tentacles round its neck and a snake's eyes. It sleeps in the deepest room of every dungeon and wakes when you step in; each of its attacks comes from one of its parts and can be seen coming (see The first boss).
10.2026 Lava: pockets of glowing molten rock deep in the rock (small ones, 3 to 4 m across, from 20 m under the surface; more and bigger ones from 45 m; none around dungeons). Dig into one and the lava runs out and spreads into a low pool. Standing in it burns (four seconds from full health to dead), animals too: they keep off it, one caught in it runs for the nearest way out, and one that burns to death drops its meat cooked. Water poured on lava or against it boils away in steam; a lake, or ground water near one, never runs dry, so lava that runs into it cools into stone instead. Only an iron bucket scoops it (a copper one would melt) and pours it back out, and an iron bucket with lava in it glows. In the bag lava is like any other material: it can be traded, kept in a chest, put in the crafting grid, sculpted with (it glows in a sculpture too) and destroyed.
10.2026 Sound, made over (still synthesized, still no audio files): animals with real throats, wood and stone that ring when struck, a soft marimba tick for the HUD, an echo that grows in caves, wind, birds by day and crickets and owls by night, and now and then a little quiet music. Esc, SOUND sets the volume and turns the music and the nature sounds on or off.
10.2026 Combat levels as in Old School RuneScape: Attack (Ranged for arrows) against the Defence of the one you hit decides how much of a blow lands, Strength how hard a melee blow is and Ranged how hard an arrow is; animals have levels too (farm animals 1, wolf 12, crocodile 20, chimera 40, the boss 100), and combat xp comes at about old school hourly rates. Bows of every wood: three of one wood with the leather (`_WL / W_L / _WL`) makes a bow of it, from the plain bow (pine, birch or mixed woods) through oak, willow, cherry, maple, mahogany, yew and aetherwood to giant cedar. A better bow shoots harder (giant cedar 1.8 times the plain one) and takes a Ranged level to shoot (oak 5, willow 20, cherry 25, maple 30, mahogany 35, yew 40, aetherwood 50, giant cedar 60) and a Fletching level to make (oak 20 up to giant cedar 90).
14.10.2026 Aino, the first NPC: she stands a few steps east of the spawn pads. E within reach opens her (a chest or a crafting table next to you still takes E). She trades feathers for arrows, raw chicken for a cooked one, and copper ore for a copper ingot, as often as you like, a little worse than making them yourself. Three jobs, once each: twenty feathers for a pine bed, five roach for a copper sword, eight iron ore for an iron pickaxe. Which jobs you have done is saved in the world file (a "quest" line) and kept when you come back, including on a server cluster. An older world loads with none of them done.
14.10.2026 Villages: the terrain seed picks plots well away from the spawn pads, and each gets a village of its own, set onto the slope rather than a flattened pad: a hall with a crafting table, a workshop, a market stall and houses of one to three storeys around a green, with roofs of crafted roof boards, a well or a shrine, a campfire and a notice board. Saimi, Onni, Helmi and Taavi walk the street. E next to one of them (a chest or a crafting table next to you still takes E) shows what they say. They do not trade. The buildings are put down when a player comes near and saved with the world. A tree does not grow on the plot. An admin's `/town` goes to the village nearest the spawn. Aune, Eero, Lilja and Toivo walk there too.
26.10.2026 Wanderers (wandering traders), and people who can die: Aino is gone from the spawn. A wanderer walks every 3 km square of land, a round of stops about a camp of its own, always where the clock says, and E next to one opens its trades: two things it sells for coins and two it buys, different for every wanderer. Wanderers and villagers can be struck and killed (a wanderer fights back, villagers run), and their bodies looted; a dead one comes back after a while (a wanderer 20 minutes, a villager 10). Admins: /tp wanderer. No names: each is a wanderer or a villager, and E stops one to talk.  
26.10.2026 Quests: each wanderer knows the sights of its square (beast camps, dungeons, woods, meadows, lakes, high ground, villages, a volcano) and offers one quest at a time about one of them, for xp in a skill: go somewhere, slay beasts, go into or clear a dungeon, fell trees, mine ore, build, sculpt, pick herbs, fish. Take it or skip it. O lists your quests (Enter tracks one, X drops one); the tracked one puts the map's waypoint on its place, and the map shows them all.  

3.11.2026 Players with real bodies: rounded heads with faces, hair in locks, shoulders, waists, knees, hands with fingers, boots; armour shaped to go over them. Tools, shields and every animation fit as they did.

3.11.2026 Market stalls: craft one (`LLL / W W / WWW`, L leather, W any wood), put it up, and sell up to 12 lots of your goods for KAS. Anyone near pays from their own wallet straight into yours, and the goods come into their bag when the payment is deep enough in the chain. See Market stalls.
3.11.2026 Storms: about one spell of rain in three brings a dark sky, a hard wind and lightning. The thunder comes as long after the flash as the bolt is far away. A bolt goes to the tallest tree near, leaves black ground or a burning tree, and hurts whoever stands out in the open close by: get under a roof.

2.11.2026 Fire: with a torch in hand, crouch (Ctrl) and left click to set grass, a tree or anything wooden alight. It spreads over the grass, to the trees and buildings it reaches and from tree to tree, but one touch only goes so far: it burns a patch and dies out by itself, unless you touch it again or water puts it out first. Trees go black and crumble away, wooden pieces burn away, herbs, bushes, hay, logs and stumps burn with the grass, and the ground heals by itself over about 20 minutes, from black ash to young grass to meadow, with the herbs and, in time, new trees. Rain speeds it up four times, and pouring water on it brings it to young grass at once. Lava and the fire spells set things alight too. Throw water from a bucket at the flames (left button), pour it on the ground under them, or wait for rain, which puts out everything and stops the spreading; wet ground is a firebreak. It burns whoever stands in it (a fire resistance potion keeps it off), and animals run from it. It does not cross into someone else's parcel and does not touch a village's buildings. Where no player is near it rests until someone comes.

23.11.2026 Ships to fight in: a brigantine (16 m, two masts, three cannons a side, ten crew) built of two sloops and a longship, and a galleon (26 m, three masts, five cannons a side, sixteen crew) of two brigantines and a longship. A man-of-war (36 m, three masts, seven cannons a side, twenty-two crew) of two galleons and a longship, sailed with Seafaring 90. Their crew man the cannons and fire cannon shot (iron and coal) at other boats and players (E at a place aboard goes there; the helmsman may leave the wheel for a cannon, the ship holding its course, and so fight it alone); a hull takes so many shots and sinks, and mends out of the fight with the helmsman's wood. Sail them with Seafaring 60 and 80. Boats run into one another, sailing or moored, instead of passing through: one stops against another's hull, or slides along it struck at a slant. A ship has a hold under its deck to walk about in, down stairs under a hatch amidships, with its cargo and lanterns, and a galleon's stern castle is a cabin you walk into through its door. Each ship has a chest (the galleon's in its cabin, the brigantine's in its hold) that keeps what you put in it as you sail; sink a ship and what was in its chest floats off for anyone to pick up. Pieces may be built on a moored ship to make it your own (planks, walls, furniture, chests, signs, lanterns...): they sail with it, drawn on it for everyone, and stand on it again just so when it is moored. A moored boat is walked about in (its bottom, a ship's deck behind its bulwark) instead of on a lid over it, nothing is built on a smaller boat, and a boat is easier to get into with E (it reaches along the boat, not to its middle). A boat put down faces the way you look and goes out as far as it takes to float. Sharks and crocodiles leave those aboard alone. See Crafting.

23.11.2026 Bigger boats, each built round a rowing boat of its wood: a fishing skiff (fish bite sooner from it, and the rarer ones more often), a sloop the wind drives (fastest with the wind across it, never within 30 degrees of it; the wind veers and freshens as the clock goes, and blows a gale in a storm) and a longship whose crew each pull an oar. Each takes a Seafaring level to take out (skiff 10, sloop 30, longship 50); anyone can sit in one. See Crafting.

24.11.2026 A flying ship (Crafting and Seafaring 95): a galleon on wings of feathers, lifted by sunstones, that sails the air. Space climbs, Ctrl comes down, and it comes down on the water or on the ground; E moors it wherever it is, in the air too, where it hangs with a deck to walk on. See Crafting.

# Building

Builds with CMake on Linux and on Windows (MinGW).

1. Dependencies:
    * Vulkan SDK or loader, headers and `glslc` -- Graphics API and shader compiler
    * GLFW 3.3+ -- Window creation and input
    * GLM -- 3D mathematics
    * CMake -- Building

    Bundled under `external/`: stb_image (images), tinyobjloader (OBJ models), tinygltf (glTF models
    and animations, see `docs/adding-3d-models-and-animations.md`) and ENet (networking), with their
    licenses. The client also compiles in a Kaspa (KAS) wallet (libsecp256k1, BLAKE3,
    Argon2 and Monocypher, under `external/`). Keys stay in `hiili-wallet.json` in the directory
    the game is started from. The server never holds a key: it only links the hashing and address code
    (and libsecp256k1 to check signatures) to check land parcel payments on the chain (see Land parcels).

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
    cd build && ./Hiili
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
    cd build; .\Hiili.exe
    ```

5. Server only (headless machines): `HIILI_BUILD_CLIENT=OFF` builds just `HiiliServer`, which needs
   only a C/C++ compiler, CMake and GLM (no Vulkan SDK, GLFW or shaders).
    ```
    # Linux (Debian/Ubuntu: sudo apt install cmake g++ libglm-dev)
    cmake -S . -B build-server -DHIILI_BUILD_CLIENT=OFF
    cmake --build build-server -j 8
    ./build-server/HiiliServer
    ```
    ```
    # Windows (PowerShell, .env.cmake needs MINGW_PATH and GLM_PATH)
    cmake -S . -B build-server -G "MinGW Makefiles" -DHIILI_BUILD_CLIENT=OFF
    cmake --build build-server -j 8
    .\build-server\HiiliServer.exe
    ```
   The normal build (step 3 or 4) builds both `Hiili` and `HiiliServer`.

6. Scripts:
    - `hiili-server-linux.sh`: pulls the latest code (`git pull --ff-only`; `--no-pull` skips it), builds the
      server alone (as in step 5) and runs it, with the world and the accounts kept in `server-data/`
      (`--data DIR` to choose) and what it prints added to `server-data/server.log`. Other options go to the
      server, e.g. `./hiili-server-linux.sh --port 7800`; `--skip-build` runs the last build. If Linux's socket
      buffer caps (`net.core.rmem_max` / `wmem_max`) are under 16 MB, it raises them to 32 MB with sudo and
      keeps them in `/etc/sysctl.d/90-hiili.conf` (too small, many players time out), and raises the network
      card's receive ring to its most (`ethtool -G`; a full ring drops packets before anything sees them).
      Ctrl+C stops and saves.
    - `package-windows-client.ps1`: builds the Windows client in `build-dist\` (a game running from `build\` is
      left alone) and zips it with its shaders, textures and models to `dist\Hiili-<version>-windows.zip`
      to give to players (it needs only a Vulkan capable graphics driver). `-Server host:port` fills in the
      server on the login screen.
    - `package-linux-client.sh`: the same on Linux. Builds in `build-dist-linux/` and packs `dist/linux/Hiili/` to
      `dist/Hiili-<version>-linux-x86_64.tar.gz`, and to `dist/Hiili-<version>-x86_64.AppImage` when `appimagetool` is
      on PATH (or `APPIMAGETOOL=`). Players run `Hiili`, a launcher (`packaging/linux/launcher.sh`) that first checks
      the glibc, the libraries and above all Vulkan, and says what to install on their distribution, in a window when
      there is no terminal; `--install-desktop` puts it in the application menu. The game is linked with libstdc++
      inside and brings `libglfw.so.3` in `lib/`; build on the oldest distribution it should run on (the README in
      the package names the glibc it needs). `--server host:port` as above, `--no-appimage`, `--clean`.
    - `publish-windows.ps1` and `publish-linux.sh`: the release. Each checks out the release commit in a clean clone of
      its own, builds the packages there (the Linux ones in a Debian 12 container, for glibc 2.36), signs them, checks
      the checksums and signatures, and pushes them to itch.io with butler: the Windows client to `windows`, the Linux
      client and server to `linux` and `linux-server`. `-NoPush` / `--no-push` builds, signs and checks only; the
      archives end up in `dist/`.

Always run the engine from `build/`. Shaders, textures and models are loaded relative to the working
directory, and the build copies `textures/` and `models/` there. Re-run `cmake` after adding new
source or asset files. Debug builds (no `NDEBUG`) enable the Vulkan validation layers.

Hiili is played on a server (see Multiplayer; `run-multiplayer.ps1` starts a local one and a client). Options:
`--stats` prints simulation and render rates once per second (with the second's longest frame), e.g. `./Hiili --stats`.

# Controls

These are the default keys. Esc, CONTROLS lists every action with two keys each: click a key and press the key or mouse
button it should be (Esc leaves it as it was), right click a key to empty it, RESET TO DEFAULTS puts them all back. A key
two actions share is red, and pointing at it says which. The keys are saved at once to `hiili-keys.txt` in the working
directory (one line per action, e.g. `interact E -`), and every hint on screen names the key as it is now, on the keyboard's
own layout (an AZERTY player sees Z, Q, S, D for moving). Shift and Ctrl are either side; Esc and the keys menus use by
themselves (arrows, Enter, Backspace in their pages, typing) stay as they are.

| Input | Action |
| --- | --- |
| W / A / S / D | Move forward / left / back / right |
| Space | Jump (swim up in water) |
| Left Ctrl | Crouch (lower, slower, edge guard; fits under ~1.5 m) |
| Shift while moving | Sprint (~1.6× forward; Shift+R/T/Y still reverse rotation) |
| Left Alt | Roll the way you are moving (straight ahead with no key held): about 4 m, and low enough for a 1.5 m gap. Once in about 2 s |
| Ctrl + Space while moving | Leap that way: a long low dive, about 5.5 m (with no movement key, a crouched jump) |
| Ctrl while sprinting | Slide feet first, slowing as you go: about 4.7 m, low enough for a 1.5 m gap. Space in its first moment springs out of it into a leap |
| Hold right mouse button | Look around |
| Esc | Release the mouse, press again to quit |

Online (see Multiplayer) the camera follows your player and W/A/S/D walk it, relative to where the
camera looks; Space jumps (about 1.2 m, when you stand on the ground) and you fall with gravity, e.g.
into a hole you dug. Hold the right mouse button to look around, V switches between third and first person
(your own body is hidden in first person; instead your arm, in your shirt and skin colours, holds the selected
item low on the right: a tool as a small model, anything else as a small block, swaying as you walk and swinging
when you dig, chop or put something down) and Ctrl + mouse wheel zooms the third person camera.

## Recording video

Esc, RECORD VIDEO records what the game shows to `recordings/Hiili-<date>_<time>.mp4` (in the working
directory, so `build/recordings/`): H.264 at 60 frames per second, at the window's size (times the render scale).
Esc, STOP RECORDING ends it; quitting the game ends it too, and the file is finished before the game closes. The
window title shows `REC` and the time while it records. The recording pauses while the menu is open, so the menu is
never in the video.

The HUD is in the video, as on your screen. Options, Display, HUD IN VIDEO OFF leaves it out of the video (it stays on
your screen either way): then the video has no hotbar, messages or windows (the inventory, crafting, the chat
line...), but your hands and tools are in it.

Recording needs [ffmpeg](https://ffmpeg.org/) (Windows: `winget install Gyan.FFmpeg`), found next to the game
(`ffmpeg.exe` or `ffmpeg/bin/ffmpeg.exe`) or on the PATH. It encodes on the graphics card when it can (NVIDIA NVENC,
AMD AMF, Intel Quick Sync, tried in that order the first time), else on the processor (x264). The game hands it the
pictures from a thread of its own; if the encoder falls behind, frames are left out (the console says how many)
rather than slowing the game down. When the game draws slower than 60 frames per second, frames repeat so the
video still runs in real time. Changing the window size or the render scale while recording ends the recording.

## Hotbar and building

There is no separate build mode: building is part of normal play. You always have a hotbar (shown
at the bottom of the screen, the selected slot framed in yellow; the window title names it), and
what you hold decides what the mouse does. Walking, looking around and everything else keep working
at the same time.

| Slot | Item | Left click | Short right click |
| --- | --- | --- | --- |
| 1 | Empty hand | (nothing yet) | Pick up the placed object you aim at. A wooden piece stays: the axe cuts it |
| 2 | Crafting table | Place it. You start with one. Your own comes down in one axe hit and is given back; someone else's takes four hits | |
| 3-5 | Empty | | |
| 6 | Shovel | Dig soil and clay (hold to keep digging) | Put soil back where you aim (clay when you carry no soil); hold the right button still to keep putting |
| 7 | Pickaxe | Break rock, or anything else in smaller bites (hold to keep breaking) | Set stone where you aim; hold the right button still to keep setting |
| 8 | Axe | Chop the tree you aim at (four hits; the rare trees take more). Each kind of tree takes a Woodcutting level, as in Old School RuneScape: pine and birch 1, oak 15, willow 30, cherry 35, maple 45, and the rare mahogany 50 (warm lowlands), yew 60, aetherwood 75 (anywhere in the woods) and giant cedar 90 (among the cold pines). Aimed at a crate, a pillar or a crafting table, chop that too: one hit if you placed it, four if someone else did, then you get the item back | |
| 9 | Bucket | Aimed at water, scoop it (hold to keep scooping; an iron bucket also scoops lava). Aimed at the ground, pour what it holds: lava first (iron bucket), else water, a steady stream while held | A short click pours one bucketful, into a lake too (holding the button turns the view). What it pours runs downhill, pools into ponds, raises a pond it runs into and falls over edges as a waterfall |

| Input | Action |
| --- | --- |
| 1-9, mouse wheel | Select a hotbar slot |
| Mouse | Aim. Holding a building piece shows a preview where it would go: green = can place, red = not allowed there. Holding the hand highlights the placed object a right click would pick up (orange). The axe highlights a wooden piece it would cut |
| R / Shift+R | Rotate the piece 15 degrees / back |
| Z / C | Make the dump pile (right click) smaller / larger (radius 0.2 to 3 m in steps of 0.2 m, shown on the HUD) |
| E | Use the nearest storage chest, door (open or close, within 4 m) or crafting table under the crosshair (see Crafting), or sit on the bench or stool / lie in the bed you aim at (within 3 m); aiming at none, the nearest chest when no crafting table is near, else the crafting table within reach, else (carrying no table) hand crafting to make one; E or Esc closes the window. Sitting or lying, E (or a fresh press of W, A, S, D or Space) gets up |
| I | Inventory: click to move stacks (right click: half / one); put a stack on the hotbar and select it: left click puts it down, right click dumps a pile; Delete (or X) on a stack (under the mouse or on it) destroys it for good, after a second press to confirm (not the crafting table); a click outside the windows with a stack on the mouse drops it on the ground by your feet (right click: one of it; not the crafting table or a sculpture). Dropped items lie there for anyone for 10 minutes |
| F | Pick up the nearest dropped item within 2.5 m (as much as the bag takes), else take what a dead animal near you dropped |
| G | Spell book: every Sorcery spell by level. Click one to choose what your staff casts (a cut gem in hand always casts its own bolt). A staff channels the spells up to the next gem's bolt: an opal staff those under level 9, a sunstone staff all of them |
| Space | Jump (walking) |
| X or Delete | Remove the placed object you aim at. A crate, a pillar or a crafting table needs an axe, and four chops unless you placed it. A storage chest with something in it stays: empty it first |
| Hold right mouse button | Look around (aims with the middle of the screen meanwhile); a short click (under 0.3 s, without turning) is the item's right click action instead; with the shovel or pickaxe, holding it still puts material down again and again |

Pieces go on the ground or on top of other objects, or next to a side you point at, on a 0.25 m
grid, rotated in 15 degree steps (as in `docs/HIILI_DESIGN.md`). Against something already placed, that
turn rounds to the nearest right angle with it, and the piece snaps to the join you are aimed nearest
(the next wall, a corner, a door in the row, a plank on the floor) from about a meter away, so a house
goes up flush without lining the crosshair up on a 16 cm edge. A wall is one storey, 3.25 m tall
(1 x 3.25 x 0.16 m; a jump does not reach the ceiling), and a door has the very same outer size: a frame
with posts and a header around a 0.76 x 2.5 m opening and a hinged leaf in it. So a row of walls and
doors has a flat top and a plank ceiling between the walls is flush with it; a wall of the next storey
aimed at the ceiling next to a wall top goes right on that wall (an apartment house). E on a door opens
or closes it for everyone (the server decides and the world file keeps it); the leaf swings 90 degrees,
an open door lets you through, a closed one does not, and a door does not close on someone standing in
it. E works on the nearest door, chest or crafting table under the crosshair (an open door's leaf and
its doorway count as the door), and only when you aim at none of them on the nearest chest or table. Worlds saved before this keep loading:
their walls and doors get the new height and keep their bottom where it was. Stairs lead up a storey:
a stair piece is 1 x 0.8125 x 1 m (a quarter storey) with two 0.41 m steps, low enough to walk up
without jumping (players collide with the steps, not with a block), so four of them reach the top of
a wall and the floor of the next storey. Placed against the side of a wall a stair goes on the wall's
foot and climbs along it, away from you; aimed at a stair's steps or back, or into the air above its
top front, the next one continues the flight (one step up, same turn), aimed at its low front one goes
below it. Stairs in older worlds (1 m blocks) shrink and keep their bottom on the ground.
For a ceiling, aim a plank (any flat piece) at
the upper part of a wall's side (the top 0.75 m): it goes against that side with its top level with the
wall's top, lined up with the wall; in a corner it slides over to fit against the other wall too, and the
next planks snap beside it at the same level. To lay a plank on top of a wall instead, aim at the wall's
top face or just over its top edge: the preview goes on top, reaching over toward you. The same works for
any box whose top is above your eyes (a stack of crates). The build assist does not line pieces up with
furniture (a crafting table, a chest, a shelf, a stool), so a plank floor goes on along its planks and
walls, partly under the furniture; aim at the furniture itself to put a piece right against it. A piece may go partly into the
ground or into other pieces (only the very same piece at the very same spot is refused); soil, clay,
stone and the other materials put down never fill the space of a placed piece (and only what is
really put down leaves the bag). Placed pieces, tree trunks and the bigger things lying on the ground
(boulders, stumps, logs, hay bales) are solid: you stand on them and walk into them; grass, bushes,
loose hay and torches are not. Only placed objects can be
removed, not the built-in world. Items are defined in `src/Game/items.cpp` (shared with the server).

## Digging

The ground is voxel terrain and changes only by digging and filling, and material is conserved:
what you dig goes into your bag, what you put back comes out of it. Above the hotbar the HUD shows
how many liters of soil, clay and stone you carry and, above them, the bag line (`BAG 1234 / 100000
L`; also in the window title). You carry at most 100 m3 (100000 liters) in total, about 250 scoops,
so dig, dump it somewhere else, dig again. Hold the left button with the shovel (slot 6) to dig a
scoop every 0.2 s (soil and clay, about 400 liters each: the real volume of ground in a 0.5 m radius ball where you aim; a pickaxe hit takes about 200 liters from a 0.4 m ball). Right click puts a small mound (0.2 m radius)
of the stack selected on the hotbar back where you aim (hold the right button still to keep putting, every 0.15 s), and holding G
dumps a small pile (0.4 m radius) at a time of what you carry most of. Mountains have crevices (narrow cracks 20 to 50 m deep) and the low country has rivers. A fall of more than about 3 m hurts, one of about 14 m kills; after dying (falling or drowning) you respawn at the middle of the world (0, 0). Materials are hidden in the ground and found only by digging: beds of sand (about 1 m down) and pockets of gravel in the soil (the shovel works them), and ore deposits inside the rock that only the pickaxe breaks, deeper the rarer (coal from 2 m, copper from 3 m, iron from 4 m, gold from 8 m under the surface). Deeper still (from 20 m) there are pockets of lava: it burns, runs out when you dig into it, and only an iron bucket takes it. Rock is too hard for the shovel: it lies 0.7-2.7 m under the
soil, on the hills, in the boulder next to the spawn points and all the way down. The pickaxe
(slot 7) breaks rock, and anything else too, in smaller bites (0.7 m radius) every 0.3 s. You can dig about 40 m
down: look down (hold the right button and drag), keep digging and step into the hole. Clicking
faster than the tool works just queues the next scoop. The small cube where you aim is green when
the tool can work there and red otherwise, and a message above the hotbar (also in the window
title) says why a tool did nothing: bag full (the counters blink), too far away, rock too hard for
the shovel, nothing to put down, or what the server refused. Digging throws
some clumps of the material, the tool swings and the camera dips a little. Loose soil and clay that
stand steeper than their angle of repose (soil about 34 degrees, clay about 50, rock never) slump
down slowly, and material with nothing under it settles. Players collide with the terrain as a
0.6 x 1.8 m box (walls, floors and ceilings, so you can walk through tunnels and caves you dig and
stand under overhangs), climb steps up to 0.5 m, jump about 1.2 m and fall with gravity; someone
buried by soil is pushed out to the nearest free space; building pieces stand on it.

## Crafting

You start with one crafting table. It is a single item: placing it spends it, and the axe cuts it back into that one table.
If you have none (lost, or never had one), make it by hand: with no table in your bag and none within reach, press E
away from any door, chest or seat and the HAND CRAFTING window opens, from anywhere. Six wood of any kind, two rows of
three (wood wood wood / wood wood wood), make the table. That is the one recipe the server lets through without a table
nearby; everything else needs one.
Stand within 4 m of a placed table. E opens its window: a 3 x 3 grid, a result slot and, below, the items you carry. Click an item to pick
it, then click a square to put one of it there (right click empties a square). When the items in the squares are the
shape of a recipe, the result shows; click it to make it. A shape can stand anywhere in the grid and be mirrored left to
right, and every filled square uses up one item. The server checks that a table is within reach (a little more than the
client asks for), that the bag holds the items and that the product fits, so nothing is made from nothing. What is made
is carried like what animals drop and is saved with the player.

| Makes | Shape (top row first) |
| --- | --- |
| 2 bricks | clay clay / clay coal |
| 2 glass | sand sand sand / (empty) coal (empty) |
| 1 iron ingot | iron ore x3 / (empty) coal (empty) |
| 1 copper ingot | copper ore x3 / (empty) coal (empty) |
| 1 gold ingot | gold ore x3 / (empty) coal (empty) |
| 4 torches | coal / wood (any kind) |
| 1 crafting table (by hand too) | wood x3 / wood x3 (any kind) |
| 4 planks | wood wood wood |
| 4 beams | wood / wood |
| 3 walls | wood x3 / wood x3 / wood x3 |
| 2 stairs | (empty) (empty) wood / (empty) wood wood / wood wood wood |
| 2 fences | wood (empty) wood / wood (empty) wood |
| 1 door | wood wood / wood wood / wood wood |
| 1 shelf | wood wood wood / wood (empty) wood |
| 1 stool | (empty) wood (empty) / wood wood wood |
| 1 crate | wood wood / wood wood |
| 1 pillar | wood / wood / wood |
| 1 storage chest | wood wood wood / wood (empty) wood / wood wood wood |
| 1 table | wood wood wood / wood (empty) wood / wood (empty) wood |
| 1 bench | wood wood wood / (empty) wood (empty) |
| 1 bed | feather leather leather / wood wood wood |
| 2 windows | wood wood wood / wood glass wood / wood wood wood |
| 1 barrel | wood iron ingot wood / wood (empty) wood / wood wood wood |
| 1 lantern | (empty) iron ingot (empty) / glass torch glass / (empty) wood (empty) |
| 1 campfire | (empty) wood (empty) / wood wood wood / stone stone stone |
| 1 rowing boat | wood (empty) wood / wood wood wood |
| 1 fishing skiff | fishing rod (empty) fishing rod / wood boat wood |
| 1 sloop | (empty) wood wool / (empty) wood wool / wood boat wood |
| 1 longship | wood iron ingot wood / boat wood boat |
| 1 cannon | iron ingot iron ingot iron ingot / wood iron ingot wood |
| 4 cannon shot | iron ingot / coal |
| 1 brigantine | cannon sloop cannon / cannon longship cannon / cannon sloop cannon |
| 1 galleon | cannon brigantine cannon / wood longship wood / cannon brigantine cannon |
| 1 man-of-war | cannon galleon cannon / cannon longship cannon / cannon galleon cannon |
| 1 flying ship | sunstone feather sunstone / feather galleon feather / sunstone feather sunstone |

Everything from planks down is a building piece of one kind of wood: oak wood makes oak planks, and a mix of woods
makes nothing. The table, bench, bed, barrel and lantern are furniture. A window is as big as a wall and stands in a
row of walls (its glass is clear, but you can't walk through it). A lantern gives light like a torch and stands on
anything: the ground, a table, a shelf.

The bigger boats are built round a rowing boat ("boat" in the table) of the same wood as the rest: an oak sloop takes an
oak boat and oak wood, and a pine boat with oak wood makes nothing. The dismantler gives the boat back. Put one down on
water deep enough for it (a sloop or a longship wants 0.6 m, and all of its length over the water) and E gets in, as into
a rowing boat; each takes a Seafaring level to take out, and a Crafting level to make:

- Fishing skiff (Crafting 10, Seafaring 10): a rowing boat with a live well, rod holders and a lantern. Rowed a little
  slower than a rowing boat. Fishing from it (rowing it or sitting in it), a fish bites in about two thirds of the time
  and the rarer ones bite as for an angler ten Fishing levels higher.
- Sloop (Crafting 25, Seafaring 30): a mast and a sail. The wind fills the sail while W, A, S, D take it where you look:
  fastest with the wind across the boat, a little slower with it behind, slower and slower as the bow comes up into it, and
  nothing within 30 degrees of where it blows from (row there, slowly). The wind is the same for everyone: it veers right
  round in about an hour and a half, freshens and drops off, and blows a gale in a storm. At the helm you are told where it
  blows from and how hard, and again when it changes. In a fresh wind across it an oak sloop goes about twice as fast as an
  oak rowing boat; no boat goes over 24 m/s. Two more sit in it.
- Longship (Crafting 40, Seafaring 50): 7.5 m long, with six oars on three benches and painted shields along its sides.
  The helmsman steers it (slowly, alone); each of the six who sit on its benches and hold W pulls an oar, and with all six
  pulling it goes 2.4 times as fast as a rowing boat. Pulling an oar trains Seafaring as rowing does.
- Brigantine (Crafting 60, Seafaring 60): a two-masted ship 16 m long from the bowsprit to its stern cabin, square sails
  on both masts, a black flag at the mainhead and three cannons along either side. It wants 1.5 m of water under its
  middle (the sea, or a big lake). Its sails drive it a little faster than a sloop's; it turns slowly. Ten crew.
- Galleon (Crafting 75, Seafaring 80): three masts, 26 m, a stern castle over the wheel and a forecastle at the bow, a
  gilded wale, five cannons along either side and sixteen crew. It wants 2.4 m of water; under sail it goes as fast as a
  sloop, and turns slower still.
- Man-of-war (Crafting 90, Seafaring 90): the biggest, 36 m from the bowsprit to its stern, three tall masts, a stern
  castle and a forecastle, a gilded wale over two rows of painted ports, seven cannons along either side and twenty-two
  crew. It wants 3.3 m of water (the open sea), sails a little slower than a galleon, turns slower still, and takes 100
  shots to sink. Its hold is half a meter taller than a galleon's and its stern castle is a cabin too.
- Flying ship (Crafting 95, Seafaring 95): a galleon (of its wood) on wings of feathers, lifted by four sunstones set in
  its keel that glow under it. It sails the air as the others sail the sea: W, A, S, D steer it over land and water alike,
  its sails take the wind up there too and its sunstones drive it on a little even in a calm, Space climbs and Ctrl brings
  it down (4 m/s, as high as the top of the world). Its keel never goes into the ground: rising ground lifts it, a cliff
  stops it until you climb over it. Brought down, it floats on the water as a ship does or rests on its keel on dry
  ground. E moors it wherever it is, up in the air too: it hangs there, a deck to walk on, and E at its wheel takes it out
  again from there. Who goes over its side up in the air falls. It has a galleon's deck, hold, cabin and five cannons a
  side, sixteen crew, takes as many shots, and passes over the boats under it.

A cannon is cast of iron (Smithing 40), and an iron ingot and a coal make four cannon shot (Smithing 20). A ship is put
down from the shore like any boat (it faces the way you look and goes out along the aim until it floats), and with it
moored you walk about its deck: up its gangway (the gap in the bulwark amidships) from a pier, or E from the water. E at
it takes the wheel, or E at one of its cannons takes it there; whoever stands on its deck then is its crew. Its crew are
those who come aboard with E by its side (from the water, the shore or another boat alongside): at the place you aim at
(a cannon or a place on the deck), else the first free one (the cannons, port and starboard in turn from the bow, then the
open deck). Aboard, E at another place goes there (or at a boat alongside, to board it), and jump goes over the side. The
helmsman too may leave the wheel for a cannon (E at it; E at the wheel takes it again), and so fight the ship alone:
nobody steers meanwhile, and it holds its course, under way if it was, else lying still. A cannon is aimed as a bow is
drawn: hold the attack button and the view zooms in (over the shoulder in third person), the mouse turns it with the
crosshair in the middle, dots show the ball's flight from the muzzle and a marker where it lands (on the water too), and
the bar shows it loading; let go and it fires toward where you look: out of its side, turned up to 50 degrees toward the
bow or the stern and tipped from 12 degrees down to 20 up, a shot from your bag each time, reloading in 5 seconds. A ball flies some 300 m at the most and drops as an arrow does. On any boat (rowed or
moored) it takes 30 off the hull: a rowing boat takes 2 shots, a longship 10, a brigantine 30, a galleon 60 and a man-of-war 100. On a
player it strikes very hard (by your Seafaring level, against their Toughness and armour), and the splinters strike
those within 2.5 m. Nothing is harmed by a shot fired from a parcel or landing in one. Hitting another's boat or a player
trains Seafaring. The crew are told how much of their hull is left at each hit, and over every other ship within 160 m
(sailing, or lying moored once hit) its name and a bar show how much of its hull is left; when it is gone the ship sinks, its crew
in the water, and it is lost for good. Under a moored ship's deck is its hold: down the stairs under the hatch amidships,
a planked room below the waterline (dry: the sea stays outside the hull) with crates, barrels and two lanterns, the masts
coming down through it; whoever is down there when someone takes the wheel comes along as crew. The stern castle of a
galleon or a man-of-war is the captain's cabin: through the doorway beside the wheel, with a table, a chest, a lantern and
the stern windows. The ship's chest (in that cabin, the brigantine's in its hold by the crates) opens with E like any chest
and holds as much (no sculptures): what is in it sails with the ship and is in it again when it is moored. A ship with
anything in its chest is not taken down, and when a ship sinks or cannot be moored, what was in its chest floats on the
water where it went, a drop for anyone to pick up. A moored ship can be made your own: building pieces, furniture,
chests, signs, lanterns, crates and pillars go on its deck, in its hold or its cabin (not a bed, a torch, a statue, a
notice board, a stall or a machine; nothing on a smaller boat), lined up with its own deck whichever way it lies. They are
the ship's: taken out, it carries them (everyone sees them on it, a chest's things and a sign's words with them), and
moored again each stands on it where it stood. A ship with anything built on it is not taken down (take them off first),
and when it sinks they float off with what was in its chest. Boats do not pass through one another: rowed or sailed into another boat (sailing or
lying moored) one stops against its hull, or slides along it if it struck at a slant. Kill the helmsman and the ship lies moored where it was, for anyone to take the
wheel (or sink at their leisure). A hull mends once nobody has fired on it for half a minute: a point a second for each
of its crew, a piece of wood from the helmsman's bag for every five. Moored, a boat keeps the damage it has (in the world
file). Sailing: the wind at the wheel as for a sloop; when you moor (E or jump), the helmsman and the crew stand up on its
deck.

Every boat lying moored is solid as it is built (its bottom, its sides, a ship's deck, bulwark, masts and cannons), so
you walk in it rather than over a lid at the top of its sides, and the aim goes past the air over it. Nothing can be
built on a boat (it would hang in the air when the boat is taken out). Sharks, whales, octopuses and crocodiles do not go
for anyone aboard a boat, nor on a ship's deck or a pier over the water.

Health does not come back by itself: you heal by eating. Put a campfire down (any woods mix in it), select raw
chicken, raw beef, raw duck, frog legs, raw meat or a fish (not an old boot or a pearl) on the hotbar, aim at the fire within 4 m
and left click it. One piece goes on the fire and turns over the flames: frog legs take 4 seconds, fish 5, chicken 6, duck
and meat 7 and beef 8 (the message counts down). Stay within reach of the fire meanwhile: walk away, or let the piece leave your
bag, and it comes off uncooked (you keep the raw piece); E at the fire takes your own piece off on purpose before
it's done, the same way. One piece at a time per player; others can cook on the same fire. Put cooked food on the
hotbar, select it and hold the left mouse button for 1.2 seconds to eat one piece (you can still turn the view
meanwhile); let go and hold it again for the next. Cooked beef gives back 40 % of your health, meat 35 %, duck 30 %,
chicken 25 %, fish 20 % and frog legs 15 %; at full health you can still eat, it just gives nothing. A campfire gives
light like a torch, and an empty hand's right click (or X / Delete, aimed at it) picks it back up, same as a torch; an
axe or a pickaxe takes it down too, in one swing.

Chickens, cows, pigs, ducks and frogs are everywhere, but sheep, wolves, horses and unicorns live in hotspots of their own
(the same places for everyone on a world), and when they come depends on the time of day. Herds of sheep graze their
meadows and herds of horses their plains by day. Wolves come out in packs at night; by day only the heart of their woods
has one about. Unicorns are very rare: one may show itself at night in one of a few far-between glades. Sheep and
horses run from a blow (a unicorn fastest of all). A wolf fights back like a cow, its whole pack with it, and at night it
hunts anyone who comes within about 16 m (not inside a parcel). A pig runs squealing from a blow. Crocodiles live at
the water's edge, where the frogs are: they lie on the shore, wade and swim, and go for anyone who comes within about
10 m, by day and by night, with a bite worse than a wolf's (they give up sooner than a cow, and keep to their water).
Deep lake water has life of its own, and none of it can leave the water. Pods of dolphins swim near the surface
(they whistle, and leap away when hit). A shark cruises with its fin out of the water and goes for anyone within about
14 m who comes into the water or to its edge. A rare whale, only where the water is at least 4 m deep and wide, sings,
and its tail slap knocks you back (slowly: there is time to hit it back between slaps). An octopus lurks on the bottom where the water is 1.5 to 4 m deep, and grabs
and pulls in anyone who swims within about 6 m.

Birds fly over the land by day. Flocks of crows wheel 13 to 22 m up, come down together now and then to peck in the
open, and take off again after a while, or at once when you come within about 9 m or one of them is hit. Eagles are
fewer and bigger (two meters across the wings): one or two soar 26 to 40 m up in wide, slow circles, hardly beating
their wings, and seldom come down (and take off when you are still 18 m away). At nightfall the birds about come down
and sit it out. A bird in the air is out of reach of a sword: shoot it with the bow (lead it a little, and aim high, as
the arrow drops). An arrow kills a crow; an eagle takes about two. One shot dead falls to the ground. On the ground,
if you can sneak close enough, a sword reaches them too.

Kill them and press F: a sheep drops wool and raw meat, a wolf bones and raw meat, a horse and a pig raw meat, a unicorn
raw meat and its horn, a crocodile raw meat and leather, a whale a great deal of meat and bones, and a dolphin, a shark
or an octopus raw meat, a crow feathers (and sometimes a little raw meat), and an eagle a handful of feathers and raw
meat. Raw meat cooks on a campfire like the rest; feathers make arrows.

Aim at a horse, a unicorn, a cow or a pig within reach and press E to get on it. W, A, S, D ride it (it turns to where
you go), Shift gallops, Space jumps it and E gets you off on its side. A unicorn is the fastest and jumps the highest,
then the horse; a pig trots and a cow plods, and neither jumps as high as you do on foot. Everyone sees you in the
saddle. A heavy blow, like a cow's ram, throws you off. Let go of it, and it is a wild animal again and wanders off.

About a third of the world is sea: seas 20 to 60 km across between the lands, with islands, somewhere to take a boat (at
a boat's best, about 3.9 m/s, a kilometre is some four minutes of rowing; a sloop or a ship in a good wind or a longship
with its crew pulling goes about twice as fast: see Crafting). The spawn stands on a continent of its own.
A coast has a beach behind a low rise and a shallow shelf before the bed falls away to some 30 to 45 m deep; small islands
rise out of the open sea, and a volcano out there is an island of its own. In the arctic north the sea is frozen over.
Nothing built before the oceans came went under: the land round every square a save held something in (objects, where
players last stood, parcels, dug ground) is as it was, as an island or a stretch of coast (`tools/ocean_keep.py` lists
those squares from the server's data into `src/Terrain/oceankeep.inc`).

Sky islands float high over the land, about one in every five squares of 512 m: grassy meadows, thick forests, bare
crags with pinnacles of rock, flat mesas and snowy peaks, each with its own trees (aetherwood and yews among them more
often than below), over a rocky underside that narrows to a craggy point, a flat slab or a long hanging spire, spikes of
rock hanging from it. A third of them have a few small islets round them. Their rims are 300 to 850 m over the highest ground near them, and they are seen from kilometres
away (a far mesh made from the same shape, drawn until the island's own ground takes over); their shadows cross the
land as the sun moves, and under one the sky lights less and no rain falls. A flying mount gets you up there: it climbs
as high as you like now, up to the top of the world. Their rock is rich in the deep ores (astralite from 6 m in,
tungstenite, mithril, gold and silver near the surface) and holds no lava. Each has a chest of good loot on its top
(put there when someone first comes up) and a griffins' nest, three griffins circling over it at the island's height.
An island holds itself up as the land's ground does: digging into one brings down only what is cut loose.

The sky raid: on about one island in twelve the Majestic Owl roosts, a level 2000 boss twice the first one's level, a great
horned owl of gold and bronze with wings 13 m across. It sleeps in the middle of a round clearing and wakes when someone
steps in: it swoops down at its prey talons first (dodge aside, and strike it while it is down on the ground after), puffs
up and screeches (get away), rakes with its talons, beats its wings to blow you toward the island's edge, turns its head
right round with burning eyes (look away), and, enraged, soars high and crashes down. It calls griffins to help it. Bring
friends: everyone who fought it gets the sky raid's reward.

Aim at a bench or a stool and press E to sit down on it (a bench seats two, one on each half), or at a bed to lie
down in it. You sit facing the side you came from. The server holds you there and everyone sees you sitting or lying;
E, or a fresh press of a walking key or jump, gets you up beside it (a key you were already holding when you sat down
doesn't count).

A storage chest is placed like the other pieces. E opens it next to your inventory: click a chest stack to take
it (right click: half), click the chest with a stack on the mouse to store it (right click: one), shift + click a
bag stack to store all of it. It holds 24 stacks; anything but the crafting table goes in. The server keeps the
contents (in the world file), checks every move (the chest must be open and within 4 m, the items must be there and
fit) and shows the change to everyone who has the chest open. Taking a chest down needs it empty.

## Sculpting

Craft a sculpting table (wood wood wood / wood wood wood / wood (empty) wood, one kind of wood) and place it. Over its
top (1 x 1 m, all of it) stands an invisible 1 m block of 32 x 32 x 32 cells (3 cm each). Hold the chisel (it is on the hotbar, slot 5 for a
new player, or the last free slot) and aim at the block within 4 m. X (or Delete) always carves (hold to keep carving);
the left button does what the chisel's tool is (R steps through them, hold to keep going):

- **Add** puts cells of material from your bag on the face you aim at. Cells only go on the table's top or against
  other cells, so nothing floats.
- **Paint** gives the cells on the surface under the brush the material; their old material comes back to your bag.
- **Smooth** carves the cells that stick out (spikes, lumps, sharp corners) and fills pits and inner corners with the
  material around them, a little each stroke. A wall one cell thick stays.

The brush has a shape (T steps through them): a **cube** (adding, it rests on the face you aim at and reaches out;
carving, it reaches in), a **ball** centred on the cell you aim at, or a **flat** square one cell thick lying on the face,
for layers and trims. Shift + the mouse wheel sizes it, from 1 to 9 cells across. The cells the next stroke changes are
drawn over the block: green adding, red carving, and the target colour painting or smoothing, exactly as the server will
do it with what you carry. Backspace undoes your last stroke at the table (the server keeps your last 24 strokes while
you are on, and undoing gives back or takes the material again, like any stroke).

The chisel's panel at the right of the view shows its tool, brush and material (with the material's colour), how many
cells the stroke under the crosshair changes, and its keys. Tab opens the chisel's window, worked with the mouse: the
tool, the shape, the size, **mirroring** (every stroke is also done on the other side of the block's middle, left to
right, front to back, or both ways: four at once), the material from everything you carry, and for the table you aimed
at as it opened its sculpture's behaviours, and buttons to fill, clear, lift it off and undo. The brush and the tool are
kept in your options.

Z and C step through the materials you carry, a middle click on the sculpture takes the material of the cell you aim
at, and picking a material stack on the hotbar chooses it too. Material is conserved: each cell costs a little of the
bag's material and carving gives it back. Insert fills the block with the material, whole layers from the table's top up
(as many as you carry), to carve a shape out of; End twice clears it, all of it back to your bag. The server keeps the
blocks in the world file and shows every change to everyone. A table with something on it can't be taken down: carve it
away first.

From Sculpting level 75 no table is needed. With the chisel's add tool, the left button on the ground within 4 m starts
a sculpture right there: a statue's block is put down where it would stand (as L puts a carried one down, turned the
same way) with the stroke's cells on its floor, green in the preview where it fits and red where something is in the
way. Insert on the ground starts one as a block, whole layers of the material, to carve down. (Uncut gems you can cut
come first: with some in the bag, the left button cuts them, and Insert still starts a block.) From then on, and on any
standing statue, the chisel does all it does at a sculpting table where the statue stands: adds, carves, paints,
smooths and undoes, fills (Insert), sets its two behaviours (J, K or the Tab window) and lifts it off (P: it is taken up
whole, with its blueprint, to carry), and its box follows its cells. Carving its last cell, or clearing it (End twice),
takes it away, all its material back in your bag (so undoing the first stroke takes it away too); taken down with a
pickaxe, it is carried like any sculpture. While you carry a sculpture, L puts it down on the spot the chisel's brush
shows on the ground. Someone else's parcel keeps its ground and statues as it keeps its tables, and anywhere only whoever
put a statue, a sculpting table or a sign down changes it: chiselling it, setting its behaviours, taking it up with the
chisel or writing on the sign (a pickaxe still takes it down; E still does its behaviours; a village's are anyone's).

A sculpture can do things. With the chisel, aim at it and open the window with Tab: a left click on a behaviour sets
the first one, a right click the second, and the window says what each does under the mouse. (J and K still step the
first and the second through the list.) The behaviours: turn on E (the whole sculpture turns a quarter round), light on E (it glows like a lantern,
E again puts it out), spin on E (it starts or stops turning slowly), always spin, swing on E (a statue swings open a
quarter round one end of its longer side, like a door, and shut again; it swings what you sculpted, so carve the door
as a slab, and an open one lets you through)
and pass E on (a moment later it wakes the sculptures right next to it, diagonals too, which do their own "on E"
behaviours and pass it on if they have it too: chains of statues, each woken once). Anyone who aims at the sculpture and
presses E does its "on E" behaviours. Only ready-made behaviours, no code; the server keeps them in the world file and
everyone sees the same. One that always spins holds still while someone with a chisel is near it, so they can work on it; one set spinning
with E spins anyway.

A finished sculpture becomes an item. With the chisel, aim at it and press P: it comes off the table (the table is
empty again) and goes in your bag as a sculpture, with a small picture of itself, its behaviours and a name
("Sculpture 1" until you name it). Put it on the hotbar and select it: a preview shows where it would stand, and a left
click puts it down there as a statue, standing on the ground (R turns it, like a building piece; with the chisel, L puts
down your first sculpture where you aim). To name one, select it on the hotbar, open the chat and type /name and the
name. A statue is solid, as big as the sculpture (not the whole block), and E does its behaviours as on the table. It
stands upright: only R (the turn round the vertical) counts when it is put down. The pickaxe takes it down, as the axe does wooden
pieces (aim and left click or X: one hit for your own, four for someone else's) and it goes back in the bag of
whoever took it down, name and all. You can carry 32 sculptures; each takes a bag slot.

The chisel also cuts gems. Mining rock and ore with the pickaxe sometimes turns up an uncut gem (opal, jade, red topaz,
sapphire, emerald, ruby, diamond, amethyst, obsidian, sunstone). Hold the chisel and press the left button while not aiming at
a sculpting table: it cuts the best uncut gem your Crafting level allows (hold the button to keep cutting). Each gem takes
a Crafting level, after Old School RuneScape's (opal 1 up to sunstone 89), and gives Crafting xp.
Sculptures go in chests (a chest holds up to 32, each taking one of its 24 slots) and can be traded: in the trade
window the last column is SCULPTURES (click to offer the next one, hover to see their names). A sculpture moves whole,
with its name and behaviours: it is never copied.

Recipes are in `src/Game/crafting.cpp` (shared with the server). A new material product is another loot kind in
`src/Terrain/terrain.hpp` plus a picture in `src/Renderer/primitives.cpp`. A new wooden piece is another
`Terrain::WoodPiece` (added at the end, so saved item kinds stay put) with a size in `Building::palette()` and a mesh
in `Primitives::woodForm`.

## The first boss

Krikkenkakkelkookel sleeps in the deepest level of every dungeon, in the biggest room of the middle row (the row the
stairs always lead along). It is too big for the corridors, so it never leaves its room. Its eyes glow and light the
room, dimly while it sleeps. Step into its room (or hit it) and it wakes, rears up and roars; everyone near is told in the
chat. A bar over the hotbar shows its health while it is awake near you, and what to do when it matters. Every attack
comes from one of its parts and has a wind-up you can see:

| Part | Wind-up | Attack | What to do |
| --- | --- | --- | --- |
| Antlers | Paws the floor, head down | Charges in a straight line and gores whoever is in the way | Step aside. Into a pillar it is dazed for a while (stars over its head) and every blow takes half again; into a wall only for a moment |
| Pig's hooves | Rears up on its hind legs | Stamps a quake through the floor, 7.5 m all round | Jump as it comes down |
| Octopus tentacles | They spread stiff round its neck | Lash everyone within about 5 m, all round, and fling them away | Back off |
| Eagle's wings | Raised high | One beat that blows everyone in front of it away (13 m) | Get out from in front of it, or raise a shield |
| Snake's eyes | Its eyes burn, it hisses | Hurts whoever looks at it (the camera turned toward it) while they burn | Look away, or keep a pillar between you |
| Pony's tail | (none) | Swishes at whoever stands behind it | Don't loiter behind it |

Its dragon's scales take half of every arrow's damage, so it is best fought up close. Under half its health it is enraged:
it winds up quicker and also flies up on its wings and crashes down where its prey stood. It has 40 health: about a
hundred blows of a gold sword (a cow has 1.2). Shields, armour and a sword's guard work against all of its blows. Every so often it turns on another player in its room. When everyone leaves its room it goes back to the
middle, heals, and in a while lies down to sleep again.

Killed, it lies there for five minutes, and every player who comes takes a share of it once (F by it): feathers, leather,
raw beef, iron and gold ingots and pearls. Its lair stays empty for 30 minutes after that (the server forgets this when
it restarts). The boss is in `src/Game/boss.cpp` (server) and `src/Client/bossview.cpp` (how it looks); its textures come
from `python3 tools/generate_boss_textures.py`.

# Security

Hiili is a product under the EU Cyber Resilience Act; its manufacturer is Toni Lukkaroinen. Vulnerabilities are reported
as [SECURITY.md](SECURITY.md) says. The technical documentation (risk assessment, essential requirements, vulnerability
handling, the update manifest, the declaration of conformity) is in [docs/cra/](docs/cra/README.md).

- Each release gets security fixes for 5 years after it comes out (`Net::SupportYears`). `Hiili --version` and
  `HiiliServer --version` print the version, the support period and where to report.
- The client checks `https://hiili.hoosat.fi/latest.json` when it starts, and the server when it starts and once a day.
  A newer release is shown on the login screen and in the chat, or in the server's log, marked when it is a security
  fix. Turn it off with Esc, CREDITS, CHECK FOR UPDATES, or with `--no-update-check` on either. The format is in
  [docs/cra/update-manifest.md](docs/cra/update-manifest.md), and `hiili_updateprobe` tests it.
- Every package gets `SECURITY.txt` (the user information) and `sbom.cdx.json` (the Software Bill of Materials, CycloneDX,
  from `tools/sbom.cmake`), and every archive gets a `.sha256` signed with the release key (`.sha256.sig`); `Hiili.exe` is
  Authenticode-signed. The keys are made once with `tools/make-signing-keys.ps1`; their public halves are in
  `packaging/signing/`, and `SECURITY.txt` says how players check a download.
- Every program is built with exploit mitigations (`HIILI_HARDENING`, on by default): the stack protector,
  `_FORTIFY_SOURCE`, ASLR and DEP, and on Linux PIE and full RELRO. The packaging scripts check the built program with
  `tools/hardening.cmake` and stop if one is missing (`cmake -DEXE=<program> -P tools/hardening.cmake` checks any build).

# Assets

`textures/tomulo.png`, `textures/ground.png`, `textures/crate.png`, `textures/player_0..3.png`,
`textures/build_*.png`, `textures/hud_*.png`, `textures/items.png`, `textures/terrain.png`,
`textures/mat_*.png`, `textures/crafting_table.png`, `textures/pillar.png` and `models/cube.obj` are original test assets made by the scripts in `tools/`
(`python3 tools/generate_test_texture.py`, `python3 tools/generate_scene_textures.py`,
`python3 tools/generate_player_textures.py`, `python3 tools/generate_build_textures.py`,
`python3 tools/generate_terrain_textures.py`, `python3 tools/generate_wood_textures.py`, `python3 tools/generate_cube_model.py`).

Placeable assets are listed in `Building::palette()` in `src/Game/building.cpp` with an id
(`crate`, `pillar`, `crafting_table`, `torch`), a model, a material and a size. Crate and pillar are stacks made at the crafting table. The network and the world file
only carry the id, so how an asset looks can change without touching saved worlds; later an id can
be a content hash of a player's own model (glTF).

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

Generated meshes go through `assets->createModel(name, vertices, indices)`, for example the cubes
from `Tomulo::Primitives`. Meshes that change at runtime (terrain chunks) use
`assets->createDynamicModel(vertices, indices)` and `assets->retireModel(model)`, which frees the
old mesh once no frame in flight still draws it. Objects can be moved at runtime through
`scene->find("box")->transform`. Up to `MAX_MATERIALS` (32, in `src/Renderer/assets.hpp`)
materials are supported. Re-run `cmake` after adding new asset files so they get copied to `build/`.

`loadModel` also reads a glTF file (`.gltf`/`.glb`), not just OBJ. For a file with a skeleton and
animation clips, use `Tomulo::Rig` (`src/Client/rig.hpp`) instead of `loadModel` directly: see
`docs/adding-3d-models-and-animations.md` for the whole path from modeling to a moving object.

Per frame the camera's view and projection go in a uniform buffer (descriptor set 0). Each object's
model and normal matrix are sent as push constants and its material's texture is bound as
descriptor set 1. Textures get a full mip chain generated on the GPU and trilinear (plus
anisotropic, when supported) filtering.

# Game loop

The world is simulated in fixed steps (`Tomulo::Simulation`, 20 Hz by default, like the server) and rendered as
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

`HiiliServer` is a headless, authoritative server (Linux and Windows, no Vulkan). It runs the same
world simulation as the client, applies each player's input, sends snapshots and keeps (and saves)
the objects players build. Each connected client gets a player: a blocky body in one of four colors
that turns to where its player looks (the nose shows the direction).

Linux, from `build/` (three terminals):
```
./HiiliServer --bind 127.0.0.1
./Hiili --connect 127.0.0.1 --name alice
./Hiili --connect 127.0.0.1 --name bob
```
Windows (PowerShell, from `build\`):
```
Start-Process .\HiiliServer.exe -ArgumentList '--bind','127.0.0.1'
Start-Process .\Hiili.exe -ArgumentList '--connect','127.0.0.1:7777','--name','alice'
Start-Process .\Hiili.exe -ArgumentList '--connect','127.0.0.1:7777','--name','bob'
```
Without `--connect` the client opens the login screen.

Crashes: when the game crashes (Windows), or stops on an error, it adds what happened and where to
`hiili-crash.txt` next to it (an error also shows in a message box). The stack is offsets in `Hiili.exe`; every
build keeps line tables (`-g1`), so with the same build `addr2line -f -C -i -e Hiili.exe ADDRESS` (ADDRESS =
0x140000000 + the offset) gives the function, file and line.

Accounts: a player is a name and a password. The game starts with a login screen: click a box (or Tab
between them) and type the server (`127.0.0.1` for a server on this computer, `host:port` otherwise), your
name and your password (shown as stars). Click the "new account" switch to create the account (the button then
says REGISTER), and click LOG IN or press Enter. A wrong login shows why under the buttons (wrong password, no
such account, ...). After the login a loading screen shows HIILI and a bar for how much of the ground around
you is ready (at most 45 seconds; the rest streams in while you play). The server and your name are remembered in
`hiili-login.txt` next to the game (never the password). The login screen is skipped with `--connect HOST --name NAME --password PASSWORD` (the password can also come from
the environment variable `HIILI_PASSWORD`; add `--register` to create the account). The server keeps the accounts in `accounts.txt` (`--accounts
PATH`): only a random salt and an Argon2id hash (19 MiB, 2 passes), never the password. A player deletes their own account with `/deleteaccount <their name>` in the chat (`/deleteaccount` alone says what goes): the account, its name on everyone's friends and blocked lists, everything the world keeps of the player (bag, gear, look, place, xp, quests), their tagged animals (wild again), explored map, parcels, linked wallet addresses and payments being checked, and their name in the reports they made, on every server of a cluster; what they built stays, nobody's (anyone's to take down). The server's log, the purchases file (bookkeeping), reports others made about them and Continuum versions already on Walrus stay. `hiili_deleteprobe` tests it on a cluster of two. Deleting a
line by hand only frees the name (older hashes, SHA-256 run 20000 times, still log in, and are remade as Argon2id when they do). Names are not case sensitive, a password has 4-64 characters, an account can only play
once at a time, and three wrong passwords in a row make the account wait (1 to 60 seconds). The server
refuses a wrong login with the reason, which the client prints. `--no-accounts` turns accounts off (anyone
joins under any name, as before). The password and date of birth go sealed to the server's key (`src/Net/sealed.hpp`; the key is in `login-key.txt` next to the accounts, and the server prints the public half when it starts); everything after the login, chat and the game included, is encrypted both ways with keys of that connection's own, and a packet changed or sent again on the way is refused. The client remembers each server's key in `hiili-known-servers.txt`, and if it changes refuses to send the password until its line is deleted, so keep `login-key.txt` with your backups. Nobody under 13 can make an account (or log in, with a date on the account that says so), and a login needs the Terms of Service accepted (`TermsVersion` in `src/Net/protocol.hpp`): the login screen asks once per version on a computer, and each account keeps which one it accepted and when (`terms=VERSION:SECONDS`). `--connect` skips the screen and accepts them for you. `hiili_logintest` tests all of this against a real server. `run-multiplayer.ps1` starts the local server and one client at the login screen.

Admins: stop the server, add the word `admin` at the end of your account's line in `accounts.txt`
(`account <name> <salt> <hash> <created> admin`) and start it again. An admin types commands in the chat; only the
admin sees them and their answers: `/tp <x> <z>` (onto the ground there), `/tp <x> <y> <z>`, `/tp <player>`,
`/where`, `/town` (to the village nearest the spawn), `/kick <player> [reason]`, `/ban <player> [reason]` (kicks too, and the account cannot log in again),
`/unban <player>`, `/bans`, `/op <player>` (makes another account an admin), `/admins`, `/passwd <player> [new password]` (resets a lost password; without a password it makes a random one and shows it to the admin only), `/deleteaccount <player>` (deletes another account and everything kept of it, as a player's own `/deleteaccount` does; not an admin's), `/give <item> [count]` (puts
items in the admin's own bag, as many as fit: `/give iron pickaxe`, `/give lava 20`, `/give oak wood 64`; a name is what
the bag calls the item, spaces optional, or its item kind number, and part of a name lists what it matches) and `/help`. `/op` and `/ban`
write the `admin` and `banned` flags into `accounts.txt`. Admins cannot kick or ban each other; take an admin's flag off
in the file (with the server stopped, as it rewrites the file). With `--no-accounts` there are no admins.

Moderation:
- `/mute <player> [minutes] [reason]` stops a player's chat (without minutes: until `/unmute <player>`); `/mutes` lists who is muted and for how long. The mute is kept on the account (`muted=` and `mutewhy=` in `accounts.txt`), so it lasts through logging out and restarts. The player is told for how long and why, and again whenever they try to chat; they can still play and use commands. Admins cannot be muted.
- Reports: with the chat line open (Enter), a player clicks another player, or a line they said, and chooses REPORT and a reason (chat, griefing, cheating, name, other; OTHER asks what happened). It sends `/report <player> <reason> [what happened]`, which can be typed too. The server appends it to `reports.txt` next to the accounts (`--reports PATH`) with the reported player's last 10 lines (kept for 30 minutes after they leave, muted and filtered ones marked) and where both players stood, and tells the admins online. A player can report once a minute, 6 times an hour, and the same player once in 10 minutes. `/reports` shows the last 5, `/reports 20` more, `/reports <player>` those on or by a player, `/reports #12` one in full.
- The chat filter runs on the server: `chatfilter.txt` next to the accounts (`--chat-filter PATH`; written with a starter list the first time) has one word a line and a `mode` line: `mask` shows a word found as stars, `block` does not send the line. `word` matches the word alone, `word*` words starting with it, `*word` words ending with it, `*word*` anywhere (even inside other words). Capitals, stand-ins for letters (4 @ 3 1 ! 0 5 $ 7 ...), letters said again and letters spaced out or split by dots are seen through. The server reads the file again a few seconds after it is saved. New accounts' names get the same check (a name with such a word is refused). In the game: `/filter`, `/filter mask|block`, `/filter add <word>`, `/filter remove <word>`, `/filter test <text>`, `/filter reload`.

Friends and private messages (everyone's; Server/serverfriends.cpp):
- FRIENDS in the menu (Esc) lists a player's friends, online ones first (in violet), with a field to add one by name (Enter or ADD). Friends need no accepting: the one added is told, and can add back. A friend clicked opens SEND MESSAGE (which opens the chat line with `/msg name ` typed), REMOVE FRIEND and BLOCK; BLOCKED (n) lists the blocked players, to unblock them or block another by name. In the chat: `/friend add <player>`, `/friend remove <player>`, `/friends`.
- `/msg <player> <text>` (or `/w`, `/tell`) sends a private message to the player wherever they are, on whichever server of a cluster; `/r <text>` answers the last one who messaged you. Both show in violet, and go through the mute and the chat filter like any chat line (and are kept with the player's last lines for a report).
- `/block <player>`, `/unblock <player>`, `/blocked`: a blocked player's private messages, chat lines and friend requests do not reach the one who blocked them, and to them that one shows as offline (in the list, and to `/msg`). Blocking a friend takes them off the friends list.
- The lists are kept on the account as `friend=NAME` and `blocked=NAME` flags (one for each name, at most 200 of each) and go to the other servers of a cluster with the account's line. They need accounts (with `--no-accounts`, only `/msg` and `/r` work). `hiili_friendprobe 127.0.0.1 PORT0 PORT1` checks all of it on a cluster of two servers with accounts (see tools/friendprobe.cpp).

Logging out and idling: the menu (Esc) has LOG OUT next to QUIT GAME; it closes the game and starts it again at the login screen (the options on the command line stay, `--connect`, `--name`, `--password` and `HIILI_PASSWORD` do not). The server sends away a player who has done nothing for 15 minutes (no keys, no turning of the camera, no chat or other action); `--idle-minutes N` changes that, 0 turns it off. Tools that stand still on purpose (load tests, bots that watch) need `--idle-minutes 0` on the server.

Lost passwords: a player can reset their own if the account keeps an e-mail address. In the game `/email <address>` keeps one (`/email none` removes it; the server reminds players who have none), and it is saved as `email=ADDRESS` on the account's line. On the login screen, "Forgot password?" (F3) asks the server to e-mail an 8-digit code to that address; type the code and a new password in the same screen and press the button again. A code works for 15 minutes and for 5 tries, only one is sent per name per minute, a connection may ask only a few times, and the answer is the same for names with no account or no address, so it does not tell which names exist. The server sends no mail itself: start it with `--mail-webhook URL` and it POSTs `{"to", "subject", "text"}` as JSON to that address for every mail (any 2xx answer counts as sent). `tools/mailrelay.py` is a small relay for it that records the mails in a file, or sends them over SMTP (STARTTLS) if given a mail account; keep it on the server's own machine (set `MAILRELAY_BIND=0.0.0.0` to open it to the network: it has no password). `hiili-server-linux.sh` starts the relay itself when `server-data/mail.env` exists (chmod 600), with `MAILRELAY_SMTP_HOST`, `_PORT` (587), `_USER`, `_PASSWORD` and `_FROM` (default: the user) one per line, and gives the server `--mail-webhook` for it; it records no mails. Without `--mail-webhook` the screen says so, and a lost password is an admin's `/passwd`. In a cluster, ask for the code and use it on the same server.

Server options: `--bind ADDRESS` (default all interfaces; `127.0.0.1` keeps it local and avoids the
Windows Firewall prompt), `--port N` (default 7777), `--tick-rate N` (default 20, the design target),
`--snapshot-interval N` (ticks between snapshots, default automatic: tick rate / 30 rounded, at
least 1, so 20 snapshots per second at 20 Hz and 30 at 60 Hz), `--max-clients N` (connections at once, default
4095; at most 4095 for each network thread, ENet's most for one host, so 16380 with `--network-threads 4`), `--area-rate KB` (kB/s for sending players the world around them, all players together, default
6000: see below), `--network-threads N` (ENet hosts on the port, each serviced by a thread of its own with its share
of the clients, room for twice its share of `--max-clients`; Linux only, where the sockets share the port and the
kernel keeps each client on one; default one for
every 20 of the machine's threads, at most 16; datagrams also go out and come in in batches there, sendmmsg and
recvmmsg), `--water-step CM` (running water is sent to the players when a column's surface has moved this
much since they were last told, default 20; smaller waves are not sent while it runs, and where it comes to rest
its exact level is), `--threads N` (threads that move the players besides the tick's own, default all the machine's other
threads; 0 moves them all on the tick thread), `--bots N` (server-controlled players walking in circles), `--duration SECONDS` (stop by itself), `--stats`
(once a second: simulation rate, how busy the tick thread is and its longest tick, players, terrain edits and areas sent, traffic, and
the tick thread's milliseconds a second on each part of its work: receiving, moving the players, their vitals, the animals, loot
chests, villages, the ground and water, snapshots, areas),
`--world PATH` (world file, default `world.txt` in the working directory; `none` keeps the world in
memory only; the terrain is saved next to it as `world.terrain` and the folder `world.terrain.regions/`, a file for each 512 m square with changes in it, and only the squares that changed are written again), `--terrain-save-minutes N` (how often the terrain is saved, default 2; the placed objects and the players are saved every 30 s, and everything when the server stops: Ctrl+C, closing its window, logging off or shutting down Windows, SIGTERM or SIGHUP), `--max-objects N` (most objects players may place, default 0: no limit), `--fixed-spawn` (new players start at the spawn points in the flat area instead of a random place in the world),
`--seed N` (terrain seed 1-2147483647 for a new world; an existing terrain file keeps its own. New worlds use the hotspot generator: mountain clusters, lake basins, rock crags, hill domes, forest patches and long rivers in every direction, more trees, and winter in the north (-Z, "N" on the HUD compass) from about 2.5 km out: a snow cover (dig it with the shovel, carried and put down like soil), frozen lakes of ice (walkable; the pickaxe breaks ice), glaciers, snowy massifs and snow-laden pine woods, plus snow caps on peaks over about 95 m anywhere. A `world.terrain` saved before it keeps the first rules so its digs and buildings stay on the ground they were made on; delete or rename `world.terrain` and `world.terrain.regions/` (and restart the server) to get the new terrain), `--parcel-config PATH` (land
parcel settings, default `parcels.cfg` next to the world file, see Land parcels), `--follow-price 0|1` (parcel prices
fixed in KAS, or following the KAS/USD price; overrides `follow-price` in `parcels.cfg`). Stop it with Ctrl+C. Playing over a network needs the
UDP port open in the firewall.

What players changed in the world (dug ground, poured water, placed objects) reaches each player in areas of 64 x 64 m,
the ones within about 384 m of it: nearest first when it joins or walks into new ground, each as fast as its
connection takes it (the server never sends more of it than `--area-rate` in all), then what changes in the areas it
has. A player joining takes only the world around it, not the whole world, and an area left more than 512 m behind
is sent again whole when the player comes back. The passwords are checked on their own threads, so a crowd joining
does not hold up the game.

Load test: `hiili_loadtest` (built next to the server, no Vulkan needed) connects many headless players to a
running server. Each is a real network client that logs in, walks about at random and takes the snapshots; once a
second it prints how many play, their round trip times and the snapshots they get. Run the server with `--stats`
beside it to see how busy its tick is:
```
HiiliServer --world none --no-accounts --max-clients 1100 --stats
hiili_loadtest --bots 1000 --join-rate 50 --duration 120
```
Options: `--host HOST`, `--port N`, `--ports N,N,...` (the bots take turns at these servers: a cluster), `--bots N`, `--join-rate N` (logins per second), `--duration SECONDS`,
`--name PREFIX` (bots are PREFIX1, PREFIX2...), `--password TEXT` (they register accounts on a server that keeps
them), `--latency MS` and `--loss PERCENT` (simulated on every bot), `--threads N` (threads playing the bots). For real numbers run the bots on another
machine than the server. New players start at random places in the world, so the bots spread out; with
`--fixed-spawn` on the server they all start in the flat area together, the crowded case.

Client options: `--connect HOST[:PORT]`, `--name NAME`, `--stats` (adds snapshot rate, round trip
time, player positions, prediction error, interpolation holds and placed object count; a prediction
and interpolation summary is printed at exit). For tests: `--demo-input` (your player walks in a
circle by itself), `--time HOUR` (a fixed hour of the day, 0 to 24), `--sim-latency MS` (adds that much round trip time to this client's connection),
`--sim-jitter MS` (up to that much extra random delay), `--sim-loss PERCENT` (drops unreliable
packets: inputs and snapshots).

World file: plain text, written by the server at most every 2 seconds after a change and when it
stops (to `PATH.tmp` first, then renamed over the old file, so a crash never leaves half a world):
```
tomulo-world 2
next-uid 4
object 1 crate -5 0 -7 0 alice
object 3 pillar -1 1 -7 45 bob
inventory 1020 0 255 alice
```
One line per placed object: a stable id, the asset id, the center position, the yaw in degrees and
the player who placed it. `inventory` lines keep what each player carries (soil, clay and stone in
units, 255 = 125 liters) between sessions. Version 1 files still load. The terrain file (binary,
`TFTERR01`) holds the seed and only the voxels that differ from the generated terrain, so it stays
small; it is written the same safe way. Lines that are invalid (unknown asset, outside the area) are skipped with
a warning when the server starts.

How it works:
- `src/Scene`, `src/Simulation`, `src/Game` (world content, player rules, building) and `src/Net` (protocol
  and client connection) build the `HiiliShared` library without Vulkan or GLFW; `src/Server` is the
  server program on top of it.
- Clients send their input (W/A/S/D as bits plus the camera yaw) every tick on an unreliable channel,
  numbered, and each packet repeats the last 8 inputs so a lost packet costs nothing. The server
  applies each input once, in order, one per tick (two per tick to work off a backlog), and sends each
  client a snapshot every tick at 20 Hz: its own player exactly (with the number of its last applied
  input), the nearest players within 150 m (at most 1024) and the animals within 110 m, all in one
  packet (a crowd's past ENet's MTU goes in unreliable fragments). The others and the animals are told as their changes since a snapshot the client says it
  has (it acks the newest with its inputs; the client keeps the last snapshots to add the changes to),
  in 5 cm steps and 8-bit angles: a walking player costs about 4 bytes, one standing still 2, and one
  told whole (new in view, or nothing acked lately) about 9. The far ones (beyond 50 m,
  or past the nearest 16) are in every second snapshot, beyond 100 m (or past the nearest 32) every
  fourth, and drawn that much further behind. 1000 players spread over the world need about 20 Mbit/s
  of upload; 400 all in one place (some 300 in each one's view) about 36 Mbit/s, and 1000 in one place,
  each seeing all the others, some 250 Mbit/s. Swings and arrows go to the players within 200 m,
  what a player holds rides in the snapshots. Joins and leaves (Spawn/Despawn) go on a reliable channel.
- Your own player is predicted: the client applies each input right away with the same code as
  the server (`World::applyInput`), so it moves without waiting for the round trip. Its state is the position plus the vertical
  speed (jumps and falls, gravity 20 m/s2), which snapshots carry too, so replays start from exactly
  the server's state. Collision samples the terrain's density around the player's box, the same on
  the server and the client. When a snapshot
  arrives the client takes the server's position, replays the inputs the server hasn't applied yet
  and compares. Small differences fade out over about 0.1 s, differences over 2 units jump.
- Other players are drawn 100 ms in the past (or two snapshot intervals, or as far apart as their snapshots come, if longer), interpolating
  between the two snapshots around that time, so motion is smooth despite the snapshot rate and
  small delays. Clients always step at the server's tick rate, and the renderer interpolates between
  steps, so a 20 Hz simulation still moves smoothly at any frame rate.
- Building: the client sends place and remove requests (asset id, position, rotation) on the reliable
  channel. The server checks them (known asset, inside the area and height limit, not on top of
  another placed object's spot, object limit, at most 8 requests at once then 4 per second per
  player), gives the object an id and tells every client; it refuses with a reason otherwise. A
  player who joins later gets all placed objects right after Welcome.
- Terrain (`src/Terrain`, shared): a grid of 0.5 m voxels, 32 x 32 km and 640 m tall (320 m of it below
  the spawn level, rock under the soil, a bedrock floor), each voxel a fill level 0-255 and a
  material. It is generated from a seed with integer-only noise so the server and every client get
  exactly the same ground (a flat 60 m build area around the spawn, then hills, uplands and mountain
  ranges). It is stored sparsely in chunks of 32^3 voxels (16 m): only a chunk someone changed takes
  memory (or space in the terrain file), everything else is generated again when read. Everything that
  changes it works in integer units, so material is conserved exactly. Clients stream the terrain
  around the camera: they draw it as a smooth surface (surface nets) for the chunks within 160 m
  (nearest first), unload the ones behind and remesh only the chunks an edit touches. The meshes, and
  the trees and grass of each 16 x 16 m column, are made on a few threads of their own (each with its
  own copy of the terrain from the seed, and the edits around the work copied in), GPU buffers and all.
  Nothing waits for the GPU: new meshes and textures are copied by the next frame's commands, and old
  ones are freed on a thread of their own, so walking holds the frame rate (180 fps at 180 Hz).
- Digging: the client sends a terrain request (dig or place, tool, the aimed point and surface
  normal). The server checks the rate (10 at once, then 8 per second, more than the fastest tool needs), the reach (5.5 m from the
  eyes), that the point is on the surface (it snaps a point that the surface moved away from by a
  few centimeters, e.g. by slumping, back onto it), the tool (shovel: soil and clay, pickaxe: everything)
  and the bag space or what you carry, then applies it and sends every client only the changed
  voxels (about 70-250 bytes per dig) and you your new bag. The digging client shows its dig
  right away and reconciles with the server's answer. Slumping runs on the server each tick and is
  sent the same way. A player who joins later gets the modified voxels after the placed objects.
- The protocol (message layout in `src/Net/protocol.hpp`) is versioned (now version 43); the server turns away clients
  with another version.

### Clusters: several servers, one world

Several servers can play one world together, so players connected to different servers see and meet each other
(and each server's upload carries only its own players' snapshots). Start every server with the same list of all
the servers, its own place in it and a shared key (or set `HIILI_CLUSTER_KEY` instead of `--cluster-key`):
```
HiiliServer --port 7777 --world w0.txt --cluster a.example:7777,b.example:7778 --node 0 --cluster-key SECRET
HiiliServer --port 7778 --world w1.txt --cluster a.example:7777,b.example:7778 --node 1 --cluster-key SECRET
```
A later server connects to the earlier ones (and tries again every few seconds while one is down); they prove the
key to each other first. Players connect to any of them. How it works (`src/Server/cluster.hpp`, `servercluster.cpp`):
- Each server keeps the whole world and runs only its own players. With every snapshot it sends the others where
  its players are, and shows theirs as players of its own, so clients need nothing new: they see everyone near
  them, whatever server they are on. Chat, swings, sword skills and arrows reach the players near on every server.
  A hit on a player of another server, an animal's ram on one, and the kill it earns are done by that player's server.
- Changes to the world go as records: everything the world file keeps of one object (placed, removed, a door, a
  chest's contents, a sculpture, a board) or of one player (bag, gear, look, xp, where they were), and the terrain
  edits and fallen trees as the clients get them. They all go through server 0, which passes them on to the
  rest, so every server applies them in the same order. Server 0 also runs the world's own clock: slumping,
  running water, the weather, loot chests, bosses and parcel sales. Accounts registered on any server reach all.
- When a server connects to server 0 it gets the whole world from it first (and drops what only it had). While a
  server is out of touch with server 0 its players can still play, but not change the world.
- Each server has the animals near its own players and shows the others'; where players of several servers meet
  there are only one player's worth of animals. Hitting or looting another server's animal is done by its server.
- Each server's world file is its own copy (server 0's is the one that counts). New objects get uids in a range
  of their server's, so they never clash.
- Not across servers yet: buying from a market stall (only players on server 0, where the payments are followed), trading, riding in another player's boat, sitting on the same bench place, cooking
  shown on the fire. Two players changing the same chest within a few milliseconds of each other on different
  servers can still get different results on each.

Test a cluster on one machine: start two servers as above with `127.0.0.1` addresses, `--no-accounts --fixed-spawn`,
then `hiili_clustertest --ports 7777,7778` (two players, one on each server, check that they see each other, chat,
build, dig, hit and carry their bags across), or `hiili_loadtest --ports 7777,7778` to spread bots over both.

## Land parcels

Players buy land with KAS from their own wallet in the game and own it on this server: ESC, WALLET, LAND
PARCELS. Each size on sale is a button ("RADIUS 8 M, 201 M2: 180,000 KAS (~$3.06)"); a click shows what is paid and to
which address, PAY sends it. When the payment is deep enough in the chain the parcel is yours (the wallet page
shows each step: the server checks it, sent, confirming n / 200 DAA, bought). It stays unused until you press
ACTIVATE HERE: a circle of its radius around the spot you stand on becomes yours, for good (a parcel can't be
moved once it is active, so nothing built in it is ever left unprotected or dropped on someone else).

Bought more than one? Two ways to make your land bigger with another unused parcel (the wallet page shows each
active parcel's radius and area, and their total):
- EXTEND MY PARCEL (shown while you stand in one of your active parcels or within 12 m of its edge): the unused
  parcel's area is added to that parcel. The circle stays centred where it was and grows to the radius of the summed
  area (8 m + 8 m: 402 m2, radius 11.3 m). The server refuses if the bigger circle would come within 1 m of
  someone else's parcel, leave the world or reach into the spawn area, and says so ("can't grow to radius 14 m:
  it would come too close to bob's parcel. Activate the new parcel on a free side of yours instead").
- ACTIVATE HERE next to your land: your own parcels may overlap or touch each other (the 1 m gap only applies to
  other owners' parcels). Overlapping circles of one owner are one piece of land: protected as a whole, one wall
  along its outer outline only (none inside your land) and "Entering alice's parcel" only when you cross that
  outline. The overlap is paid twice (extending uses every square meter). Circles that don't overlap (even 0.5 m
  apart) stay separate, with a wall each and an unprotected strip between them.

Inside an active parcel (the whole column: deep underground and high in the air too) only its owner digs, mines, puts down soil or stone, places, removes or chops objects,
opens or empties chests and opens or closes doors. Others may walk through. Nobody is hurt in any parcel: a
player standing in one can neither be hit nor hit anyone (the owner can't be killed on his own land, and his
land can't be used as a sniper's nest either). A dig or a pile from outside that reaches over the edge changes
only the voxels outside it (nothing is taken from or paid into the parcel), water doesn't run into it and
slumping ground doesn't cross its edge. The server checks all of it; the client says no at once with the same
shared code (`src/Game/parcels.hpp`). Every active parcel has a dim see-through wall in its owner's shirt colour,
following the ground and fading out going up, seen by everyone, and "Entering alice's parcel" shows when you
walk in. Server bots don't build near parcels.

With `follow-price 1`, prices follow the dollar: the price is set in US dollars per square meter and the server turns it into KAS with
the KAS price it reads every 10 minutes from public tickers (read only: NonKYC's KAS/USDT market, the exchange that
trades KAS, and CoinPaprika). It takes the median of the sources that answer, leaves out any more than 30 % from it
(two sources that far apart give no price at all), moves the price by at most x1.5 per fetch, and rounds the KAS
price up to two significant digits (at $0.000017 an KAS: radius 8 180,000, 16 720,000, 32 2,900,000 KAS). The
last good KAS price is saved with the parcels; if no source answers it is kept, and once it is older than an hour
nothing new is sold (the menu says why) rather than selling at a stale price. Clients get the new prices pushed and
show KAS with about how many dollars. A price, once quoted, holds: the invoice keeps its price for
`invoice-minutes`, and a payment the server accepted before it was sent only has to reach that price, however the
rate moves until it is confirmed. CoinGecko is not a default source (it rate-limits anonymous use and has no Kaspa
entry), but any ticker with a JSON price can be added as a `price-source`.

With `follow-price 0` the price is the fixed `kas-per-m2` (area times it, rounded up to `round-to`): the server
fetches no prices at all, never refuses a sale for a stale price, and clients show KAS only. Without a
`follow-price` line the server decides as before: it follows the price when `usd-per-m2` is above 0 (its default is
0.015) and there is a price source, so an older `parcels.cfg` with only `kas-per-m2` follows the price until
`follow-price 0` is added.

Prices and settings are in `parcels.cfg` next to the world file (written with the defaults on the first start,
`--parcel-config PATH` to use another; restart the server after a change). The server sends the sizes, the prices
and the address to every client, so both always agree:
```
enabled 1
payment-address kaspa:qq7vppufh4wga7nxzckyx7w54ggprjr0682hpp8vxjdgkn2mhru2vdxpkw475
follow-price 1         # 1: follow the KAS/USD price, 0: fixed kas-per-m2, no price fetching
usd-per-m2 0.015       # radius 8 (201 m2) about $3
price-refresh-minutes 10
price-max-age-minutes 60   # no sales with an older KAS price
price-max-jump 50      # percent one fetch may move it
price-digits 2         # KAS prices rounded up to 2 significant digits
min-kas-per-m2 0       # optional limits of the KAS price per m2 (0: none)
max-kas-per-m2 0
price-source nonkyc https://api.nonkyc.io/api/v2/ticker/KAS_USDT last_price
price-source coinpaprika https://api.coinpaprika.com/v1/tickers/kas-kaspa quotes.USD.price
kas-per-m2 0.5         # with follow-price 0: area x this, rounded up to round-to
round-to 1   
radii 8 16 32          # 1 to 6 sizes
confirmations 200      # DAA score a payment must be deep (about 20 s)
api https://api.kaspa.org
invoice-minutes 10     # how long a quoted price holds
claim-pending-minutes 5  # drop a claim never seen on the chain (failed broadcast) so a retry works
claim-hours 24         # how long a seen payment is looked for
spawn-exclusion 48     # no parcel this close to the middle of the world
market-enabled 1       # 1: lots on market stalls can be bought (see Market stalls)
binding-change 0.5     # KAS a payment sends back to the payer (ties it to the player)
require-accounts 1
```
Parcels and payments are kept in `<world>.parcels` (written like the world file), with the last good KAS price
(`rate <usd per kas> <unix time>`). An extended parcel is
saved with its grown radius, and a `merged <used parcel> <into parcel>` line keeps the parcel that went into it
(so its payment stays used and it can't be activated); files from before extending load as they are.

How a payment is tied to the player (KAS is always non-custodial: the server has no keys and keeps no balances,
it only reads the chain through the Kaspa REST API):
1. Link: the server sends each client a one-time challenge; the wallet signs it (Schnorr, with the player's name
   and the address) with the keys of its receive and change addresses, and the server checks both signatures
   against the keys in the addresses. Only an account login can link (`require-accounts`).
2. Invoice: the player picks a size; the server answers with the price (held for `invoice-minutes`) and the address.
3. Claim, before anything is paid: the wallet builds and signs the payment but doesn't send it. It sends the
   server the transaction id and everything the id covers. The server recomputes the id and checks that one
   output pays at least the price to the payment address and another at least 0.1 KAS back to an address linked
   to this player, and that no one claimed or used this transaction before. Only when the server accepts does
   the wallet send the payment. Someone else's payment can't be claimed (its change doesn't go to your linked
   wallet, and a transaction id fixes every output), the same payment counts once (used ids are kept for good),
   and a payment that comes up short is refused before it is sent.
4. The server watches the payment address on the chain until the payment's output is there and 200 DAA deep, then
   gives the parcel and keeps the transaction id as used. The node being down only delays it (it asks again,
   waiting longer each time); a payment that disappears (a reorg) goes back to waiting; one that never shows up
   fails after `claim-hours`. A claim that was never seen on the chain (broadcast failed) is dropped after
   `claim-pending-minutes` so a retry always works; only a confirmed payment marks the transaction id spent. The server's owner should not spend from the payment address while purchases
   are being checked (it looks for the unspent output).

## Market stalls

A market stall (crafted `LLL / W W / WWW`, L leather, W any wood) is a counter under an awning. Whoever put it up sells from it;
anyone near can buy. KAS goes from the buyer's wallet straight into the seller's: the server never has it, takes no cut and holds
no key. It keeps the goods and hands them over when the chain shows the payment. As with everything in the wallet, this is from
age 18, and it needs a server with accounts (`market-enabled` in `parcels.cfg` switches it off).

Selling: unlock your wallet (ESC, WALLET; buyers pay into it), then E at your stall. N starts a lot: pick the stack on the hotbar
(1 to 9), UP and DOWN set how many (Shift: 10 at a time, at most 9,999), P types the price in KAS for the whole lot (at least 1),
Enter puts it up. A stall has 12 lots. The goods leave your bag and stay on the stall until sold or taken back (Enter on a lot; what
does not fit in your bag stays up). A stall with lots on it can't be taken down and does not burn. Put it on your own parcel to keep
others from building around it: buyers can still use it there.

Buying: unlock your wallet, E at the stall, UP and DOWN choose a lot, Enter shows what it costs and whom it pays, Enter again pays.
A lot is bought whole. While you pay it is held for you (nobody else can buy it, the seller can't take it back). When the payment
is `confirmations` DAA deep (200: about a minute), the goods come into your bag, also if you are away meanwhile. If they don't all
fit, the rest waits for room: nothing is lost. A payment on the chain can't be taken back.

How a sale is checked (`src/Server/parcelledger.hpp`, `src/Server/servermarket.cpp`): the same steps as a parcel, with the seller's
linked address in place of the server's. The wallet builds and signs the payment and the server checks it before it goes out: at
least the price to the seller, at least `binding-change` back to the buyer's linked wallet, a transaction never used before. If the
server refuses, nothing is paid. A seller can spend what was paid at once, and spent outputs no longer show at the address, so the
server looks for either the seller's output or the buyer's: both exist only if the transaction is in the chain, and each side
controls only its own. So a seller can't keep both the money and the goods by spending fast. If a payment leaves the chain (both
outputs gone) nothing is handed over, and the lot stays held until `claim-hours` runs out. A payment never seen on the chain lets
the lot go after `claim-pending-minutes`, and an invoice nobody answers after a minute. `hiili_marketprobe` tests all of this on a
real server with a pretend Kaspa node.

All digging numbers (bag size, reach, tool sizes and pace, the server's rate limit, slumping)
are in one block at the top of `src/Terrain/terrain.hpp`, shared by the server and the client.

Known limitations of the prototype: players walk through objects and each other (no collision) and
land only on the terrain, not on top of placed objects;
the bucket is still a fixed hotbar tool, while the shovel, pickaxe and axe are items the server keeps and checks
(the crafting table is the one you start with, and crates and pillars are crafted); the terrain is a fixed 16 x 16 km area (no fog yet, so chunks pop in at the 160 m edge; every dig is sent to all players, not only those nearby);
others don't see the tool in your hand;
placed objects appear after the server confirms them (one round trip, no optimistic placement);
anyone can remove anyone's placed objects; the static world is built identically everywhere (the
spinning cube spins locally); no authentication or encryption.

## License

Copyright (c) 2022-2026 Toni Lukkaroinen

Hiili is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE](LICENSE) for the full text.

This covers the game's own code and assets (`src/`, `shaders/`, `textures/`, `models/`, `packaging/`, `tools/`, `docs/`).
The libraries under `external/` keep their own licenses (MIT, zlib, BSD, ISC, Apache 2.0, CC0), all of which can be
combined with the GPL; [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) lists them. `tools/continuum/` is MIT (its own
`LICENSE`).

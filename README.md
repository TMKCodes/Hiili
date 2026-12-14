<div align="center">

<img src="packaging/linux/hiili.png" alt="Hiili logo: a dark stone cracked open with glowing embers" width="128">

# Hiili

**A multiplayer voxel sandbox: dig, build, craft, sail and explore together.**

[![Build](https://github.com/TMKCodes/Hiili/actions/workflows/build.yml/badge.svg)](https://github.com/TMKCodes/Hiili/actions/workflows/build.yml)
[![Version](https://img.shields.io/badge/version-1.10.0-orange)](CHANGELOG.md)
[![License: GPL v3](https://img.shields.io/badge/license-GPLv3-blue)](LICENSE)
[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20Linux-lightgrey)](#getting-started)
[![C++](https://img.shields.io/badge/C%2B%2B-Vulkan-red?logo=vulkan)](docs/engine/architecture.md)
[![itch.io](https://img.shields.io/badge/play%20on-itch.io-fa5c5c?logo=itchdotio&logoColor=white)](https://tomulo.itch.io/hiili)

[Download](https://tomulo.itch.io/hiili) · [Docs](docs/README.md) · [Changelog](CHANGELOG.md) · [Report a bug](https://github.com/TMKCodes/Hiili/issues/new/choose) · [Contribute](CONTRIBUTING.md)

</div>

---

**Hiili is a multiplayer sandbox game.** Dig into a voxel world, build houses, craft tools and ships, hunt and fish, sculpt statues and sail the seas, together with other players on a shared server.

It's written in C++ on Tomulo, its own Vulkan engine, and runs on Windows and Linux.

## What you can do

- **Dig anywhere.** The whole world is voxel terrain. Every scoop of soil, clay and stone goes into your bag and comes back out where you put it.
- **Build.** No build mode: pick a piece on the hotbar and place it. Walls, doors and stairs snap together, so houses go up straight.
- **Craft.** Ingots from ore, glass from sand, furniture, weapons, armour, boats and warships.
- **Survive.** Hunt animals, cook on a campfire, fight wolves, crocodiles, sharks and dungeon bosses.
- **Sail.** From a rowing boat to a 36 m man-of-war with a crew working its cannons, or a flying ship.
- **Explore.** Seas, islands, a frozen north, villages, wandering traders with quests, and sky islands floating hundreds of metres up.
- **Sculpt.** Carve statues cell by cell, give them simple behaviours, and place or trade them.
- **Own land.** Claim a protected land parcel where only you can build and nobody gets hurt.

## Getting started

**Play:** download the game for Windows or Linux from [itch.io](https://tomulo.itch.io/hiili), start it, and log in to a server. It needs a graphics card with Vulkan support.

**Build it yourself:**

```
git clone https://github.com/TMKCodes/Hiili.git
cd Hiili
./hiili-linux.sh    # compiles the shaders, builds and runs the game
```

You'll need the Vulkan SDK, GLFW, GLM and CMake first. See [Building from source](docs/build-from-source.md) for dependencies, shaders, Windows setup and packaging.

**Run a server:** `HiiliServer` is headless and needs no graphics card. See [Running a server](docs/server/running-a-server.md).

## Basic controls

| Key | Action |
| --- | --- |
| W A S D | Move |
| Space | Jump |
| Shift / Ctrl | Sprint / crouch |
| Right mouse (hold) | Look around |
| 1–9, mouse wheel | Pick a hotbar slot |
| Left click | Use what you hold (dig, chop, place, strike) |
| E | Use: chests, doors, crafting tables, boats, seats |
| F | Pick up items and loot |
| I | Inventory |
| V | First / third person |

Every key can be changed in **Esc → CONTROLS**. See [Controls](docs/playing/controls.md) for the full list.

## Documentation

Everything else is in [docs/](docs/README.md):

| Playing | Hosting | Developing |
| --- | --- | --- |
| [Controls](docs/playing/controls.md) | [Running a server](docs/server/running-a-server.md) | [Building from source](docs/build-from-source.md) |
| [Building](docs/playing/building.md) | [Accounts and moderation](docs/server/accounts-and-moderation.md) | [Engine and architecture](docs/engine/architecture.md) |
| [Digging](docs/playing/digging.md) | [Clusters](docs/server/clusters.md) | [3D models and animations](docs/adding-3d-models-and-animations.md) |
| [Crafting](docs/playing/crafting.md) | | [Design rules](docs/HIILI_DESIGN.md) |
| [Food and health](docs/playing/food-and-health.md) | | [Development history](docs/history.md) |
| [Wildlife](docs/playing/wildlife.md) | | [Changelog](CHANGELOG.md) |
| [Boats and ships](docs/playing/ships.md) | | |
| [The world](docs/playing/world.md) | | |
| [Sculpting](docs/playing/sculpting.md) | | |
| [Bosses](docs/playing/bosses.md) | | |
| [Land parcels](docs/playing/land-parcels.md) | | |
| [Market stalls](docs/playing/market-stalls.md) | | |

## Security

Found a vulnerability? Please report it as described in [SECURITY.md](SECURITY.md).

- Each release gets security fixes for 5 years. `Hiili --version` and `HiiliServer --version` show the version, the support period and where to report.
- The game and server check `https://hiili.hoosat.fi/latest.json` for new releases and tell you when one is out (louder for security fixes). Turn it off in **Esc → CREDITS → CHECK FOR UPDATES** or with `--no-update-check`. The format is in [docs/cra/update-manifest.md](docs/cra/update-manifest.md).
- Every package includes `SECURITY.txt` and a software bill of materials (`sbom.cdx.json`). Every archive has a signed `.sha256`, and `Hiili.exe` is Authenticode-signed. The public keys are in `packaging/signing/`.
- Programs are built with exploit mitigations (stack protector, `_FORTIFY_SOURCE`, ASLR, DEP, and PIE and full RELRO on Linux).

Hiili is a product under the EU Cyber Resilience Act; its manufacturer is Toni Lukkaroinen. The project does not request money from players: the game sells nothing. Players can only trade KAS with each other for game objects at [market stalls](docs/playing/market-stalls.md), wallet to wallet, and the project takes no cut. The technical documentation is in [docs/cra/](docs/cra/README.md).

## License

Copyright (c) 2022-2026 Toni Lukkaroinen

Hiili is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE](LICENSE) for the full text.

This covers the game's own code and assets (`src/`, `shaders/`, `textures/`, `models/`, `packaging/`, `tools/`, `docs/`). The libraries under `external/` keep their own licenses (MIT, zlib, BSD, ISC, Apache 2.0, CC0), all compatible with the GPL; [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) lists them. `tools/continuum/` is MIT (its own `LICENSE`).

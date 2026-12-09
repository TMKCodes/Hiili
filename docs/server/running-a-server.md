# Running a server

[← Docs](../README.md)

`HiiliServer` is a headless, authoritative server for Linux and Windows (no Vulkan needed). It runs the same world simulation as the game, applies each player's input, sends snapshots, and keeps and saves everything players change.

To build it alone, see [Building from source](../build-from-source.md#server-only). On Linux, `hiili-server-linux.sh` builds and runs it in one go.

## Quick start

**Linux**, from `build/` (three terminals):
```
./HiiliServer --bind 127.0.0.1
./Hiili --connect 127.0.0.1 --name alice
./Hiili --connect 127.0.0.1 --name bob
```

**Windows** (PowerShell, from `build\`):
```powershell
Start-Process .\HiiliServer.exe -ArgumentList '--bind','127.0.0.1'
Start-Process .\Hiili.exe -ArgumentList '--connect','127.0.0.1:7777','--name','alice'
Start-Process .\Hiili.exe -ArgumentList '--connect','127.0.0.1:7777','--name','bob'
```

Without `--connect` the game opens the login screen. Stop the server with Ctrl+C. To play over a network, open the UDP port in the firewall.

See also: [Accounts and moderation](accounts-and-moderation.md) · [Clusters](clusters.md)

## Server options

### Network

| Option | Default | Meaning |
| --- | --- | --- |
| `--bind ADDRESS` | all interfaces | `127.0.0.1` keeps it local and avoids the Windows Firewall prompt |
| `--port N` | 7777 | UDP port |
| `--max-clients N` | 4095 | Connections at once. At most 4095 per network thread (ENet's limit), so 16380 with `--network-threads 4` |
| `--network-threads N` | 1 per 20 machine threads, max 16 | ENet hosts sharing the port, each on its own thread with its share of clients. Linux only; uses `sendmmsg`/`recvmmsg` batching |
| `--area-rate KB` | 6000 | kB/s for sending players the world around them, all players together |
| `--water-step CM` | 20 | Running water is sent when a column's surface has moved this much |
| `--idle-minutes N` | 15 | Kick players idle this long; 0 turns it off (needed for load tests and watching bots) |

### Simulation

| Option | Default | Meaning |
| --- | --- | --- |
| `--tick-rate N` | 20 | Simulation rate (the design target) |
| `--snapshot-interval N` | automatic | Ticks between snapshots (tick rate / 30 rounded, at least 1: 20 per second at 20 Hz) |
| `--threads N` | all other machine threads | Threads moving players besides the tick's own; 0 does it all on the tick thread |
| `--bots N` | 0 | Server-controlled players walking in circles |
| `--duration SECONDS` | – | Stop by itself |
| `--stats` | off | Once a second: simulation rate, tick load and longest tick, players, terrain edits, areas sent, traffic, and the milliseconds spent on each part of the tick |

### World

| Option | Default | Meaning |
| --- | --- | --- |
| `--world PATH` | `world.txt` | World file. `none` keeps the world in memory only |
| `--terrain-save-minutes N` | 2 | How often the terrain is saved (objects and players every 30 s) |
| `--max-objects N` | 0 (no limit) | Most objects players may place |
| `--fixed-spawn` | off | New players start at the spawn points instead of a random place |
| `--seed N` | – | Terrain seed (1–2147483647) for a new world. An existing terrain file keeps its own |
| `--parcel-config PATH` | `parcels.cfg` next to the world | [Land parcel and market stall](../playing/land-parcels.md#for-server-owners) settings |

### Accounts and mail

| Option | Meaning |
| --- | --- |
| `--accounts PATH` | Accounts file (default `accounts.txt`) |
| `--no-accounts` | Anyone joins under any name; no admins |
| `--reports PATH` | Player reports file (default `reports.txt` next to the accounts) |
| `--chat-filter PATH` | Chat filter file (default `chatfilter.txt` next to the accounts) |
| `--mail-webhook URL` | Where password reset mails are POSTed |
| `--no-update-check` | Don't check for new releases |

Everything is saved when the server stops: Ctrl+C, closing its window, logging off or shutting down Windows, SIGTERM or SIGHUP.

## Saved data

- **World file** (`world.txt`): plain text, written at most every 2 seconds after a change and when the server stops. It's written to `PATH.tmp` first and renamed over the old file, so a crash never leaves half a world.
- **Terrain**: `world.terrain` plus the folder `world.terrain.regions/`, one file per 512 m square with changes in it. Only changed squares are rewritten. It holds the seed and only the voxels that differ from the generated terrain, so it stays small.
- **Accounts**: `accounts.txt`, plus `login-key.txt` (the server's key; keep it with your backups, or every client will refuse to send passwords to the "new" server).
- **Parcels**: `<world>.parcels`.

A world file looks like this:

```
tomulo-world 2
next-uid 4
object 1 crate -5 0 -7 0 alice
object 3 pillar -1 1 -7 45 bob
inventory 1020 0 255 alice
```

One line per placed object: a stable id, the asset id, the centre position, the yaw in degrees and the player who placed it. Invalid lines (unknown asset, outside the world) are skipped with a warning at start-up.

**Getting the newer terrain:** a `world.terrain` saved under older rules keeps them, so digs and buildings stay on the ground they were made on. To get the current terrain generator, stop the server and delete or rename `world.terrain` and `world.terrain.regions/`.

## Client options

| Option | Meaning |
| --- | --- |
| `--connect HOST[:PORT]` | Skip the login screen and connect |
| `--name NAME`, `--password PASSWORD`, `--register` | Log in (or create the account) without the login screen. The password can also come from `HIILI_PASSWORD` |
| `--stats` | Adds snapshot rate, round trip time, positions, prediction error, interpolation holds and object count; prints a summary at exit |
| `--no-update-check` | Don't check for new releases |
| `--demo-input` | Your player walks in a circle by itself (testing) |
| `--time HOUR` | Fixed time of day, 0–24 (testing) |
| `--sim-latency MS`, `--sim-jitter MS`, `--sim-loss PERCENT` | Simulate a bad connection (testing) |

## Load testing

`hiili_loadtest` (built next to the server, no Vulkan needed) connects many headless players to a running server. Each is a real network client that logs in, walks about at random and receives snapshots. Once a second it prints how many are playing, their round trip times and the snapshots they get. Run the server with `--stats` alongside to see how busy its tick is:

```
HiiliServer --world none --no-accounts --max-clients 1100 --stats
hiili_loadtest --bots 1000 --join-rate 50 --duration 120
```

Options: `--host HOST`, `--port N`, `--ports N,N,...` (bots take turns across a cluster), `--bots N`, `--join-rate N` (logins per second), `--duration SECONDS`, `--name PREFIX`, `--password TEXT` (register accounts), `--latency MS`, `--loss PERCENT`, `--threads N`.

For real numbers, run the bots on a different machine than the server. New players start at random places, so bots spread out; with `--fixed-spawn` on the server they all start together, the crowded case.

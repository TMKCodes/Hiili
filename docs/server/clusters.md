# Clusters: several servers, one world

[← Docs](../README.md)

Several servers can run one world together. Players connected to different servers see and meet each other, and each server only uploads snapshots for its own players.

## Setting one up

Start every server with the same list of all servers, its own place in the list, and a shared key (or set `HIILI_CLUSTER_KEY` instead of `--cluster-key`):

```
HiiliServer --port 7777 --world w0.txt --cluster a.example:7777,b.example:7778 --node 0 --cluster-key SECRET
HiiliServer --port 7778 --world w1.txt --cluster a.example:7777,b.example:7778 --node 1 --cluster-key SECRET
```

Later servers connect to earlier ones (retrying every few seconds while one is down), and they prove the key to each other first. Players can connect to any of them.

## How it works

The code is in `src/Server/cluster.hpp` and `servercluster.cpp`.

- **Each server keeps the whole world but only runs its own players.** With every snapshot it tells the others where its players are, and shows theirs as if they were its own, so clients need nothing special. Chat, swings, sword skills and arrows reach nearby players on every server. A hit on another server's player is handled by that player's server.
- **Server 0 orders all changes.** Changes go as records (everything the world file keeps about one object or one player, plus terrain edits and fallen trees). They all pass through server 0, which forwards them, so every server applies them in the same order.
- **Server 0 runs the world's clock:** slumping, running water, weather, loot chests, bosses and stall payments. Accounts registered on any server reach all of them.
- **Joining:** a server connecting to server 0 first gets the whole world from it (dropping anything only it had). While out of touch with server 0, its players can still play but can't change the world.
- **Animals:** each server runs the animals near its own players and shows the others'. Hitting or looting another server's animal is handled by its server.
- **World files:** each server's world file is its own copy; server 0's is the one that counts. Each server hands out object ids from its own range, so they never clash.

## Not yet across servers

- Buying from a market stall (only players on server 0, where payments are tracked)
- Trading
- Riding in another player's boat
- Sitting on the same bench
- Seeing someone else's cooking on a fire
- Land parcel drops (only server 0 keeps parcels)

Two players changing the same chest within a few milliseconds of each other on different servers can still get different results on each.

## Testing on one machine

Start two servers as above with `127.0.0.1` addresses and `--no-accounts --fixed-spawn`, then:

- `hiili_clustertest --ports 7777,7778`: two players, one on each server, check that they see each other, chat, build, dig, hit and carry their bags across.
- `hiili_loadtest --ports 7777,7778`: spreads bots over both.

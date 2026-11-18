# Hiili — KAS Sandbox MMORPG Design Document

Oct 5, 2026 · @Someone · revised Oct 5, 2026 and Nov 7, 2026 with the decisions below

### Decisions (Oct 5, 2026)

| Topic | Decision |
| --- | --- |
| Engine | **tomulo**: a custom C++/Vulkan client and a cross-platform C++ server (Linux and Windows) sharing the simulation code. Replaces the earlier Unreal Engine 5 / Godot 4 options. |
| KAS custody | **Always non-custodial.** Every KAS payment, trade and land purchase settles on-chain from the player's own wallet. The game never holds player KAS and keeps no KAS balances. Soft coins stay off-chain and can never be withdrawn. |
| Launch world | **16 km × 16 km**, growing with the population. (Superseded: the world is now 1024 km across, and a new player's first spawn is random anywhere in it.) |
| Modes | **No separate build mode.** Building, digging and sculpting are part of normal play, done with the items and tools in the player's hotbar. |

### Decisions for 1.0 (Nov 6, 2026)

| Topic | Decision |
| --- | --- |
| PvP | **Everywhere, with land parcels as the safe zones.** Any player can attack another outside the parcels; standing on a parcel is how a player opts out. New players can't be hurt by other players until they reach combat level 10 or total level 200 (see PvP). |
| Lua and model import | **Removed.** No player scripting and no importing of players' own 3D models. **Sculpting and its functions take their place:** players shape objects cell by cell at a sculpting table, give them ready-made behaviours, and trade them and their blueprints. |
| Auction house | **Player-made, not game-run.** Players build their own market stalls and sell from them for KAS, wallet to wallet. There is no game-run auction house or marketplace. |
| World events | **After 1.0.** |
| Groups | **A friends list and private messages, no parties, groups or guilds.** |
| KAS | **Stays at 1.0.** The game sells digital goods (land parcels) and runs a non-custodial wallet; players pay each other wallet to wallet, with no middleman (see Legal). |

## Vision and pillars

Hiili (working title) is a persistent MMORPG sandbox where players dig, shape and build a single, enormous open world, sculpt their own objects and statues and make them move, light up and open, and trade with Hoosat Network (KAS) coins straight from their own wallets. Everything in the world can be changed by someone holding a shovel, and anything a player makes can become a tradeable item.

**Elevator pitch:** a planet-scale shared world where the terrain is physical earth, the economy is real KAS that never leaves the players' own wallets until they pay, and the content is made by the players themselves.

### Design pillars

1. **The ground is real.** Terrain is volumetric soil, rock and water. It changes only through physical work: shovels, pickaxes, explosives, machines. No instant flatten button.
2. **Players author the world.** Building, digging and sculpting are first-class gameplay, done in normal play with the tools in your hotbar. There is no separate build mode or editor mode, and no player code: what a sculpture can do is picked from ready-made behaviours.
3. **Ownership you can carry out.** Rare items, sculptures, their blueprints and land deeds can be traded for KAS. Every KAS payment settles on-chain from the player's own wallet; the game never holds anyone's KAS.
4. **A game, not just a toolbox.** Survival, crafting, exploration, combat and professions give non-builders a reason to play and give builders an audience. World events come after 1.0.
5. **Scale without walls.** One seamless world that starts at 256 km² and grows with its population to thousands of square kilometres, streamed and simulated across many servers.

### Target audience

| Segment | What they want | What we give them |
| --- | --- | --- |
| Builders and creators | Tools, permanence, recognition | Terraforming, building, sculpting, plots, attractions (dungeons, rides) |
| Explorers and survivors | Discovery, danger, progression | Huge procedural world, biomes, dungeons, crafting |
| Traders and crypto users | Markets, scarcity, real value | Market stalls players build and run, the trade window, land, all paid wallet to wallet in KAS |
| Tinkerers | Things that do something | Sculpture behaviours (turn, light, spin, swing like a door, push, pull, seat, pass E on to the next), chains of statues, blueprints and the cloning machine |
| Fighters | A real risk | PvP everywhere outside the parcels, combat levels, dungeons and bosses |

Platform target: PC (Windows, Linux) first, with a dedicated server build for community-hosted test realms. Both run on the tomulo engine (see Technical architecture).

## World and terrain

The world is one seamless planet surface of 16 km × 16 km (256 km²) at launch that grows with its population, first to 64 km × 64 km (4,096 km²) and later up to 256 km × 256 km, with terrain stored as sparse voxels so every cubic metre can be dug. Only player-modified chunks are stored; untouched ground is regenerated from the world seed.

### Scale and coordinates

- **Unit:** 1 voxel = 0.5 m for terrain detail; building parts snap to a 0.25 m grid.
- **Vertical range:** 2 km deep to 2 km high, so mines, caves and mountains all fit.
- **Precision:** 64-bit world coordinates on the server; the client uses a floating origin that re-centres every 2 km to avoid jitter far from the origin.
- **Chunks:** 32 × 32 × 32 voxels (16 m cubes), grouped into 512 m regions for streaming and server ownership.

### Growing with the population

- The launch map is 16 km × 16 km (32 × 32 regions), sized so the first players meet each other.
- When the active population per open region stays above a threshold for some weeks, a new ring of regions opens around the edge (for example 2 km wide). The terrain is generated from the same seed, so new land joins seamlessly and needs no storage until someone digs.
- New rings bring their own biomes, ruins and dungeons, and their sellable parcels go to auction in new release waves (see Land ownership).
- The world never shrinks. If the population falls, empty regions sleep on the servers, but land and builds stay.

### Terrain representation

A hybrid approach keeps both scale and editability:

| Layer | Technique | Why |
| --- | --- | --- |
| Generation | Seeded noise (continents, erosion, rivers, caves) per biome | Infinite detail with zero storage for untouched land |
| Storage | Sparse voxel octree per region, only edited chunks persisted as deltas | Small saves even after millions of edits |
| Material | Per-voxel material ID + density (signed distance) | Smooth hills, distinct soil, clay, sand, gravel, rock, ore |
| Rendering | Dual-contouring or Transvoxel meshing with LOD rings | Smooth surfaces, no seams between LOD levels |
| Far view | Pre-baked heightfield impostors beyond 4 km | Horizon visible at low cost |

### Shovelling: the only way to change the land

Terrain is modified by physical tools held in the hotbar, in normal play (there is no terraforming mode). Each action removes or places a volume of material, costs stamina and time, and the removed material goes into the player's inventory or a container.

| Tool | Volume per action | Works on | Notes |
| --- | --- | --- | --- |
| Hand trowel | 0.05 m³ | Soil, sand | Fine shaping, gardening |
| Shovel | 0.25 m³ | Soil, sand, gravel, clay | Core tool; can also place material and tamp it |
| Pickaxe | 0.1 m³ | Rock, ore | Required before shovelling rock |
| Wheelbarrow | Carries 0.5 m³ | Loose material | Moving earth is a real logistics task |
| Excavator (late game) | 2 m³ | Soil, gravel | Fuel-powered, slow to craft |
| Explosives | 5 to 50 m³ | Rock | Licensed in claimed land; leaves rubble to clear |

Rules that make shovelling meaningful:

- **Conservation of material.** Dug soil is an item. Raising ground means bringing soil from somewhere else. Large projects create real demand for haulers.
- **Angle of repose.** Loose material slumps if piled steeper than its material limit (sand ~34°, gravel ~40°, clay steeper). Retaining walls and compaction let builders exceed it.
- **Water.** A cellular water simulation flows into dug channels, floods pits and erodes slowly. Dams, canals and wells are real engineering.
- **Support.** Tunnels in soil collapse without supports; rock holds. Collapses are local and server-authoritative.
- **Land claims.** Digging is free in the wild. Inside a claim, only the owner and permitted players can dig.

### Biomes and points of interest

At least eight biomes at launch (temperate forest, grassland, desert, tundra, swamp, mountains, coast, volcanic), each with its own soil profile, ore distribution, flora and creatures. Hand-made ruins, dungeons and caves are stamped into the procedural world at seeded locations, so exploration always has something to find.

### Travel

Walking takes hours across the map by design. Players build roads, rails, boats and later vehicles; fast travel exists only between player-built waystones that cost materials to construct and upkeep.

## Building and sculpting

Players build with a built-in parts kit and shape their own objects by sculpting. Nothing is imported from outside the game and no player code runs on the servers: sculpting and its ready-made behaviours take the place of the earlier plans for 3D model import and Lua scripting (decided Nov 6, 2026).

### Built-in building

- **Part of normal play, no build mode:** the player always has a hotbar (number keys or mouse wheel) whose slots hold items and tools: an empty hand, building parts, a shovel, a chisel. Selecting a building part shows a ghost preview at the aimed spot (green = allowed, red = not); left click places it, R rotates it in 15° steps, and the empty hand removes placed parts. Walking, combat, chat and the camera all keep working at the same time. The tomulo prototype already works this way (hotbar with an empty hand, one crafting table, a shovel, a pickaxe, an axe and a bucket; crates and pillars are crafted at the table, and the axe cuts every wooden piece, including the table (four hits when someone else placed it, one hit for your own); server-validated placement on a 0.25 m grid).
- **Parts kit:** walls, floors, beams, roofs, doors, windows, stairs, pipes, fences and props in wood, stone, brick, metal and glass. Parts cost in-game materials gathered from the world.
- **Placement:** grid snap (0.25 m), free placement with collision, rotation in 15° steps, mirror and array tools.
- **Structural integrity:** a simplified load model. Parts need a path to the ground or to rock; overhangs beyond a material limit sag or fall.
- **Blueprints:** any build can be saved as a blueprint, shared, sold, and placed by others (who supply the materials).
- **Land claims:** players build on land parcels they own (bought with KAS, see Land ownership) or on a free 16 m × 16 m homestead claim marked with a claim stone. Homestead claims decay after 60 days of inactivity.

### Sculpting

A sculpting table (a crafted wood piece) carries an invisible 1 m block of 32 × 32 × 32 cells, about 3 cm each, far finer than the ground's half-metre voxels. The chisel in the hotbar adds cells of a material from the bag and carves them away again, with a small or a big cube brush.

- **Any material the player carries:** soil, clay, stone, sand, ore, lava (it glows in a sculpture too) and wool of any dyed colour. Air and water can't be sculpted.
- **Material is conserved,** like the shovel's: each cell costs a little of the bag's material and carving gives it back. Cells only go on the table's top or against other cells, so nothing floats.
- **Server-checked:** the server keeps every block (with the placed objects in the world file), checks each stroke for reach, rate and material, and shows the change to everyone near.
- **Sculpting is a skill** of its own, with xp for each chisel stroke that changes something, and a quest kind for the wanderers.

### What a sculpture can do

Each sculpture has two behaviour slots, set with the chisel. They replace scripting: ready-made actions only, run by the server, so they can't be used to crash or cheat it.

| Behaviour | What it does |
| --- | --- |
| Turn on E, turn back on E | The sculpture turns a quarter round, one way or the other |
| Mirror on E, flip on E | Mirrors it left to right, or turns it upside down |
| Light on E, always lit | Glows like a lantern |
| Spin on E, always spin, always bob | Turns slowly or bobs gently; holds still while someone with a chisel is near |
| Swing on E | Swings open like a door round one side, and shut again; an open one lets players through |
| Sit on E | Seats the player on its top, like a bench |
| Push next, pull next on E | Moves the statue it touches, or the next one along, a metre (where there is room and the parcel allows) |
| Pass E on | A moment later wakes the sculptures next to it, which do their own "on E" behaviours: chains of statues, each woken once |
| E for anyone | Anyone may use it, also on a parcel that is not theirs (a public door, bell or lamp); sculpting it still takes the owner |

With these a player makes doors, lamps, seats, bells, signs, moving walls, chain reactions and puzzle rooms without writing code.

### Sculptures as items

- **Lift it off the table** and it becomes an item in the bag, with a picture of itself, its behaviours and a name the player gives it. Put down from the hotbar, it stands as a solid statue as big as the sculpture, and E does its behaviours. The pickaxe takes a statue down again, whole.
- **Blueprints:** lifting a sculpture also gives its blueprint, a tradeable item with the design, behaviours and bill of materials. A cloning machine (a crafted piece) makes a copy from a blueprint, taking the bill's materials from the bag, so a design can be sold many times while every copy is still made of gathered material.
- **A dismantler** takes a sculpture back apart into its materials.
- **Trading:** sculptures and blueprints go in chests, in the trade window and on market stalls. A sculpture moves whole, with its name and behaviours; it is never copied except by a cloning machine from its blueprint.

### Limits that protect performance

Every sculpture fits in its fixed 32³ block, so one player cannot ship a huge object into a busy town; a statue's size and the cost of drawing it are bounded by the block. Behaviours are a fixed set run by the server, and the server limits chisel strokes to the same rate as digging.

## Gameplay systems beyond building

Non-builders get a full survival-RPG loop (gather, craft, explore, fight, trade), and every loop feeds materials or customers back to builders. All core gameplay is playable without spending KAS.

### Core loop

1. **Gather** soil, stone, wood, ore, fibre and creature drops by digging, chopping and hunting.
2. **Craft** tools, weapons, armour, machines and building parts at workbenches that players build.
3. **Explore** biomes, caves and ruins for rare materials, recipes and loot.
4. **Fight** creatures, dungeon bosses and, anywhere outside the land parcels, other players.
5. **Trade** surplus at market stalls that players run, or face to face in the trade window, then reinvest in bigger projects.

### Systems

| System | Summary |
| --- | --- |
| Survival | Hunger, thirst, temperature and stamina. Mild by default; a hardcore ruleset exists per server. |
| Skills | Use-based progression in Digging, Building, Mining, Smithing, Farming, Cooking, Combat, Engineering and Sculpting. No classes; higher skill means faster work and better recipes. |
| Crafting | Recipe tree with quality tiers. Material origin matters (iron from volcanic biomes is stronger). |
| Farming | Tilled soil from shovelling, irrigation from dug channels, seasons that change yields. |
| Combat | Action combat with melee, ranged and thrown weapons. Server-side hit validation. |
| PvP | Everywhere outside the land parcels: standing on a parcel (one's own or anyone's) is the opt-out, and on a parcel nobody can fight. New players can't be hurt by other players until they reach combat level 10 or total level 200, and a protected player who attacks someone unprotected gives the protection up for good. One-time hints tell a player when they first step off a parcel or meet another player outside them. |
| Creatures | Ecosystem-driven spawning per biome; creatures dig burrows and react to terraforming. |
| Dungeons | Hand-made dungeons with bosses, plus player-built dungeons made of parts, sculptures and their behaviours, with rewards funded by the builder (see Player-made attractions). |
| Quests | A first-steps chain for every new player, quests from the wandering traders about the sights near them, and later a main exploration storyline. |
| Professions | Hauler, surveyor, architect, miner, merchant, guide: roles that emerge from real logistics needs. |
| Social | A friends list, private messages and blocking. No parties, groups or guilds: players who work together just do, on shared parcels and at shared projects. |
| World events (after 1.0) | Earthquakes that reshape terrain, meteor strikes that expose rare ore, server-wide build contests. Storms and lightning are already part of the weather. |

### Why digging is fun

- Digging reveals buried ruins, fossils, ore veins and cave systems, so it is also exploration.
- Satisfying feedback: particle soil, sound layers per material, a visible pile in the wheelbarrow.
- Cooperative earthworks: several shovels on one project scale linearly, encouraging groups.
- Engineering payoff: canals, terraces, moats and mines change how a place looks and works.

## Player-made attractions

Players can turn land they own into attractions that others visit: dungeons, rollercoasters, obstacle courses, haunted houses, arenas. They build everything in normal play with the same hotbar tools as any other building: parts, sculptures and their behaviours, and the game's own creatures set on spawners. All moving parts run with server-authoritative physics.

### Making one

1. **Buy or rent land.** Attractions live on owned parcels (bought with KAS, see Land ownership) or on parcels rented from their owner. Merged parcels make room for bigger rides.
2. **Sculpt the props.** Statues, signs, doors, lamps and set pieces are sculpted and put down as statues; a blueprint and a cloning machine repeat one as often as needed.
3. **Give it behaviours.** Doors that swing, lamps that light, walls that push and pull, and chains of statues that pass E on are the sculptures' ready-made behaviours. Monsters are the game's own creatures, set on spawners. No player code, so nothing needs approving or a CPU budget.
4. **Build and test in place.** Placing track, wiring triggers and setting spawners happens in normal play. While building, the owner can close the attraction to visitors (a closed sign at the entrance), so there is no separate editor or build mode.
5. **Open it.** Set an entry fee (coins, or KAS paid straight to the owner's wallet), a visitor limit and age or difficulty labels.

### Building blocks

| Block | What it does | Notes |
| --- | --- | --- |
| Paths and tracks | Spline track pieces for coasters, rails, water rides and walkways | Snap to the 0.25 m grid and 15° steps like other parts; slopes, loops and banking from the parts kit |
| Moving platforms | Lifts, doors, swinging blades, rotating floors | Kinematic: keyframed paths, or sculpture behaviours (swing, turn, push, pull) |
| Rideable vehicles | Coaster cars, mine carts, boats, mounts | Players take a seat; the server moves the vehicle along its track or simulates it |
| Spawners | Spawn monsters, props or hazards | Caps on count and rate, counted against the parcel's budget |
| Triggers | Volumes, pressure plates, buttons, timers | Wake sculptures (as E does), doors, spawners and rides |
| Loot | Chests, drops, reward tables | Filled from the owner's own stock; never creates new items |

### Server-authoritative physics

- The region server simulates every moving platform, vehicle and creature at the 20 Hz world tick, with substeps for fast rides. Clients only predict and interpolate, so a coaster looks the same for everyone and cannot be cheated.
- Track rides follow deterministic paths (position as a function of time and speed), so clients can predict them smoothly between snapshots and riders don't feel the network.
- Each parcel has a physics budget (bodies, constraints, CPU time per tick), set by its size, so one giant ride can't slow a whole region.
- Players riding a vehicle are attached to it by the server. Leaving a ride is always possible (a safe-exit key), and attractions can't trap players.

### Economy and safety

- Entry fees in coins go to the owner on the ledger; entry fees in KAS are payment requests that the visitor signs, paid straight to the owner's wallet (the game never holds them).
- Rewards come only from what the owner put in. Rewards per visitor per day are capped so attractions can't become farming loops.
- Visitors see ratings and warnings (hostile creatures, heights) before entering. Reported attractions can be closed pending review.

## Economy and Hoosat Network (KAS) integration

KAS is the game's hard currency, and it is always non-custodial: every KAS payment, trade and land purchase settles on the Hoosat chain directly from the paying player's own wallet to the recipients. The game never holds player KAS, keeps no KAS balances and has no deposits or withdrawals. Everyday gameplay runs on soft coins and items in the game database.

### Why non-custodial

Hoosat is a proof-of-work, UTXO-based fork of Kaspa using GhostDAG ([network.hoosat.fi](https://network.hoosat.fi/)), with a max supply of 17.1 billion KAS ([Blockspot](https://blockspot.io/coin/hoosat-network/)). Its fast block rate makes payments confirm in seconds, which makes paying on-chain for every KAS purchase practical. Like Kaspa it has no general-purpose smart contracts on the base layer, so the game server coordinates trades: it holds the items (game state), never the KAS, and hands items over when the matching payment confirms on-chain. A TypeScript SDK (`hoosat-sdk`) exists for wallet and transaction work ([Medium](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)).

Not holding player funds removes the biggest risk of the earlier custodial draft: there is no hot wallet to drain, no reserves to prove and no player balances to freeze.

### Currencies

| Currency | Where it lives | Earned by | Spent on | Tradeable for KAS |
| --- | --- | --- | --- | --- |
| KAS | The player's own wallet, on-chain. Never held by the game | Selling to players, rent, attraction fees | Goods on market stalls and in trades, land, attraction fees | It is KAS |
| Coins (soft currency) | Off-chain ledger only | Quests, NPC vendors, gameplay | NPC goods, repairs, crafting fees, land tax | No, never; cannot be withdrawn |
| Materials and items | Game database | Gathering, crafting, loot | Building, crafting, trading | Yes, on market stalls and in trades |

Keeping a soft currency that can never be converted to KAS protects the economy from bot farming turning into money. The only way to earn KAS in the game is to be paid by another player (or by the operator, for example contest prizes), wallet to wallet.

### Wallet flows

- **Account link:** a player links an KAS address by signing a challenge message. Keys never leave the player's wallet (web wallet, mobile wallet or Ledger). Sale proceeds and rent are paid to the linked address.
- **Payment requests:** for every KAS purchase the server creates a payment request: the outputs (the seller, or for land the operator's address, and the change back to the buyer's own wallet), the amounts, an order reference and an expiry. The player's wallet shows the recipients and amounts and signs one transaction that pays all outputs at once.
- **Order matching:** the indexer watches for the transaction carrying the order reference (mechanism to confirm against KASD: the transaction payload field if available, otherwise a unique amount tag) and completes the order after a fixed confirmation depth (proposed 20 seconds of DAA score; larger amounts wait longer). The transaction ID is stored as provenance.
- **Locks instead of escrow:** while a buyer pays, the listing is locked (proposed 10 minutes) so it can't be sold twice. The item itself is game state held by the server until the payment confirms; the KAS goes straight from buyer to seller.
- **Late or wrong payments:** the game can't refund what it never held. Wallets build payments from the request, so mismatches should be rare; a payment that arrives after expiry still completes the order if the item is available, otherwise the seller is asked to refund it and repeat refusals affect their seller reputation.
- **Post-quantum readiness:** support ML-DSA-44 P2PKH addresses for linking and payments as soon as KASD enables that address type, so players and the operator's treasury can move to quantum-resistant keys early.
- **Transparency:** the operator's treasury address is public, and every KAS sale records its transaction ID. There are no player reserves to prove.

### Land ownership

Land in the world is purchasable with KAS as deeded parcels, while a protected share stays public so free digging and exploration never disappear.

- **Parcels:** the world is divided into 64 m × 64 m parcels (64 per 512 m region). A deed covers the full column from bedrock to sky, so the owner controls digging, mining and building inside it.
- **Zoning:** about 60% of the world is sellable. The remaining 40% (wild frontier, dungeons, waterways, spawn areas) is public commons that can never be bought.
- **Primary sales:** parcels are released in waves by region, not all at once, through descending-price (Dutch) auctions, which suit non-custodial payment: the first player to sign a payment at the current price wins, and nobody's bid has to be held. Starting prices scale with location (wilderness lowest, coast and town centres highest) and are set in land units converted to KAS at an average price, so a short price swing does not move them. As the world grows, each new ring of regions brings a new release wave.
- **Secondary market:** deeds trade freely in direct trades for KAS, paid from the buyer's wallet to the seller's, with no fee: the game is not a party to the sale. Buildings on the parcel transfer with the deed unless the seller removes them first.
- **Merging and renting:** adjacent parcels can merge into one estate. Owners can rent parcels or sub-plots to other players from the parcel's own menu, with rent paid in coins or in KAS. KAS rent is a payment request the renter signs each period (there is no automatic debit); unpaid rent ends the rental.
- **Upkeep:** a small weekly land tax paid in coins (earned by playing) keeps owners active. Parcels unpaid for 90 days return to auction, and the winning buyer's payment goes straight to the previous owner's linked address.
- **Anti-speculation:** a per-account cap on parcels in each release wave, and a higher land tax on parcels with no building or activity for 30 days.
- **Proceeds:** primary sales are the game's own sales of a digital good, paid to the operator's address. A later split into a treasury, a grants fund for player-run events and contests, and a burn is still open.
- **Provenance:** each deed records its chain of owners and, for KAS-settled sales, the Hoosat transaction ID of each purchase.

### Trading

There is no game-run marketplace or auction house. Players build their own: a market stall is a crafted counter that anyone can put up, alone or many together on a parcel as a market hall, and the game takes no cut.

- **Market stalls:** the owner puts up to 12 lots of goods on a stall at an KAS price each. Anyone near can buy a lot: their wallet pays the seller's linked address directly, the lot is held for them while the payment confirms, and the goods come into their bag once it is deep enough in the chain. The server keeps the goods, never the KAS, and holds no key.
- **Player-to-player trade window:** both sides place items, sculptures, blueprints, coins and an KAS amount, and both confirm. The server locks the items; the side paying KAS signs a payment to the other side's linked address, and the server swaps the items when it confirms. Items and coins alone swap instantly on the game database. No fee.
- **Auctions, if players want them,** are something players run at their stalls and in the chat, not a game system.
- **Every KAS sale settles on-chain:** the buyer pays the seller's address directly; the server watches the chain and transfers the item when the payment confirms. The item record stores the transaction ID as provenance.

### Anti-abuse

- New accounts have limits on open KAS orders and listings, rising with account age and reputation.
- Trade and market stall patterns are watched for wash trading and scams. The game cannot freeze anyone's KAS (it holds none), but suspicious accounts can have their items, listings and land actions frozen pending review.
- Item minting is capped by gameplay rules (drop tables, crafting time), never by KAS spend, so KAS cannot buy unlimited power.
- Sculptures are cosmetic or structural, with ready-made behaviours only; any gameplay stats on an item come from crafting, never from KAS (no pay-to-win).

## Technical architecture

The world is split into 512 m regions, each simulated by one region server process; a stateless gateway routes players, and a separate economy stack is the only part that talks to the Hoosat chain. Client and servers are built on the tomulo engine.

[embedded content: system architecture · 9 services]

Players connect through the gateway to the region they stand in; region servers persist terrain and entities and call the economy service for every trade, while only the economy stack (indexer and payment request service) touches KASD.

### Servers and sharding

- **Region servers:** each owns a set of 512 m regions, runs physics, terrain edits, sculpting, creatures and sculpture behaviours at 20 Hz. Hot regions (towns, events) are split into 256 m sub-regions; empty regions sleep and are unloaded.
- **Seamless borders:** players and entities near a border are visible to both neighbouring servers; ownership hands over when the entity crosses. Terrain edits on a border are applied by the owning server and replicated.
- **Single world, not shards:** all players share one world. Load is spread by region, not by duplicate copies. Instanced dungeons run on separate instance servers.
- **Engine: tomulo.** A custom C++/Vulkan client and a cross-platform C++ server (Linux and Windows, buildable without Vulkan) that share the world simulation code, so the client predicts with exactly the server's rules. This replaces the earlier Unreal Engine 5 / Godot 4 options. Status (Oct 2026): ENet client-server with client-side prediction and reconciliation, snapshot interpolation, 20 Hz server tick (configurable), a hotbar with server-validated object placement and removal, late-join sync and world persistence. Voxel terrain and the shovel are next.

### Persistence

| Data | Store | Notes |
| --- | --- | --- |
| Terrain deltas | Object storage, per-chunk compressed blobs + write-ahead log | Untouched chunks never stored |
| Entities, claims, inventories | PostgreSQL, partitioned by region | Snapshots every 30 s, event log in between |
| Economy records | Separate PostgreSQL cluster | Orders, payment requests, item locks and the coin ledger (double-entry, append-only). KAS itself lives only on the chain; orders are reconciled against confirmed transactions |
| Sculptures, statues and blueprints | With the placed objects, as runs of cells | A fixed 32³ block each; behaviours kept with them |

### Networking

- UDP with reliable channels, client-side prediction and server reconciliation for movement and digging.
- Interest management by distance and line of sight; terrain chunk diffs streamed only to players within view range.
- Bandwidth target: under 100 kbit/s per player in normal play, bursts during heavy terraforming.

### Hoosat integration services

- **Node:** two or more self-run KASD nodes for redundancy, no reliance on public APIs for settlement.
- **Indexer:** watches the chain for payments that match open orders (to sellers and to the operator's address for land), completes them at the confirmation depth, and records transaction IDs for provenance.
- **Payment request service:** builds the unsigned payment requests that players' wallets sign. It holds no player keys and no player funds. The only keys the operator holds are its own treasury keys (operator revenue only), in multisig and offline.

## Security, moderation, legal and compliance

Holding player funds is avoided by design (non-custodial KAS), and there is no game-run marketplace taking a cut between players. The biggest remaining non-technical risk is hosting what players make and say: builds, sculptures, statue names, signs and chat.

### Security

- Server-authoritative simulation for movement, digging, combat and inventory; the client only predicts.
- No custody: the game never holds player KAS or keys. Payment requests are audited so wallets always show the real recipients and amounts (anti-phishing); the operator's treasury is multisig.
- No player code runs anywhere: sculpture behaviours are a fixed set the engine implements, and every chisel stroke is checked by the server for reach, rate and material. Bug bounty paid in KAS.
- Attraction physics and creatures run only on the server, inside each parcel's budget.
- Nothing is imported: every object in the world is built from the game's own parts and cells, so there are no outside files to parse.

### Moderation

- `/report` and an in-game report panel (a click on a player or a chat line), kept for admins to review with `/reports`; reported builds can be hidden pending review.
- Admins can `/mute` a player; a chat filter (an editable word list) catches the chat and new account names.
- Players can block others, which hides their chat and private messages.
- Region and parcel admins can remove content on their parcels.

### Legal

- **Non-custodial, no middleman (decided Nov 6, 2026):** the game sells digital goods (land parcels) for KAS and runs a non-custodial wallet in the client, whose keys stay with the player. Between players it only hands over the goods when the chain shows the payment; it never holds, exchanges or transfers KAS for anyone and takes no fee on their sales. KAS stays at 1.0 on that basis.
- **Gambling:** no paid random loot boxes; any randomised reward bought with KAS is avoided.
- **Age:** 18+ for KAS features; minors can play with coins only.
- **Tax:** players are responsible for their own; the game provides a transaction export.
- **Content:** terms of service grant the platform a licence to host and show what players build and sculpt, and let admins remove what breaks the rules.

## Roadmap, risks and open questions

The plan reaches launch in about 24 months in four phases, and each phase starts only when its gate is passed; real-money KAS features stayed on a pretend chain until the payment flow was proven (a real KAS payment has since been made in the game).

[embedded content: roadmap · 4 phases, 3 gates]

The prototype must prove that shovelling is fun before scale or economy work begins.

### Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Payment friction | Players must sign every KAS payment in their wallet | Clear payment requests, wallet integrations, coins for everyday spending |
| Terrain sync at scale | Lag and desync when many players dig | Server-authoritative chunk diffs, edit rate limits, early load tests |
| Abusive builds, names and chat | Players leave, platform bans | Reports, mutes, the chat filter, blocking, parcel owners control their land |
| KAS price volatility | Land prices swing in value | Prices set in a fixed unit and converted at an average price |
| Bots farming for KAS | Inflation, scams | Soft currency never convertible; KAS only from other players' payments; bot detection |
| PvP everywhere drives new players off | Players killed before they learn the game | Parcels as safe zones, new-player protection to combat level 10 or total level 200, one-time hints |
| Sculpture abuse | Griefing with moving statues, heavy objects | Ready-made behaviours only, pushes and pulls only where the parcel allows, fixed block size, server rate limits |
| Attraction abuse | Farming loops, traps, heavy physics | Owner-funded rewards with daily caps, safe exit, per-parcel physics budgets, reports |
| Empty world | Too much land for too few players | Seeded points of interest, villages, wandering traders, waystones, the friends list, world events after 1.0 |

### Open questions

- [x] Custodial off-chain balances or fully on-chain settlement for every KAS trade? **Resolved (Oct 5, 2026): always non-custodial**; every KAS payment, trade and land purchase settles on-chain from the player's wallet.
- [x] Import fee split? **Moot (Nov 6, 2026): no model import.**
- [x] Client engine: Unreal Engine 5 or Godot 4 with a custom voxel module? **Resolved (Oct 5, 2026): tomulo**, the custom C++/Vulkan client with a cross-platform C++ server.
- [x] Launch world size: 64 km × 64 km, or start at 16 km and grow with population? **Resolved (Oct 5, 2026): 16 km × 16 km, growing with the population.** Since superseded by a 1024 km world with a random first spawn.
- [x] Separate build mode or building in normal play? **Resolved (Oct 5, 2026): no separate mode**; building, digging and sculpting are part of normal play.
- [x] PvP in opt-in zones or everywhere? **Resolved (Nov 6, 2026): everywhere outside the land parcels**, with new-player protection.
- [x] Lua scripting and model import? **Resolved (Nov 6, 2026): neither**; sculpting and its behaviours take their place.
- [x] A game-run auction house? **Resolved (Nov 6, 2026): no**; players build market stalls.
- [x] Parties and guilds? **Resolved (Nov 6, 2026): no**; a friends list and private messages.
- [x] World events at 1.0? **Resolved (Nov 6, 2026): after 1.0.**
- [ ] Should player-run community servers exist, and can they use KAS?
- [ ] How are payments matched to orders on KASD (transaction payload field or unique amount tags)?
- [ ] Physics budget per parcel for attractions: how many bodies and how much CPU per 64 m parcel?

## Sources

- [Hoosat Network official site](https://network.hoosat.fi/)
- [Hoosat Network on Blockspot](https://blockspot.io/coin/hoosat-network/)
- [How Hoosat Network's accessibility is democratizing decentralized crypto (Medium)](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)

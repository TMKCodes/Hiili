# Terraforge — HTN Sandbox MMORPG Design Document

Oct 5, 2026 · @Someone · revised Oct 5, 2026 with the decisions below

### Decisions (Oct 5, 2026)

| Topic | Decision |
| --- | --- |
| Engine | **tomulo**: a custom C++/Vulkan client and a cross-platform C++ server (Linux and Windows) sharing the simulation code. Replaces the earlier Unreal Engine 5 / Godot 4 options. |
| HTN custody | **Always non-custodial.** Every HTN payment, trade and land purchase settles on-chain from the player's own wallet. The game never holds player HTN and keeps no HTN balances. Soft coins stay off-chain and can never be withdrawn. |
| Launch world | **16 km × 16 km**, growing with the population. |
| Modes | **No separate build mode.** Building, digging and scripting are part of normal play, done with the items and tools in the player's hotbar. |
| Scripting | **Secure and extensible**: scripts declare a permission manifest that the landowner approves, and call versioned, extensible API modules. |
| Attractions | Players can buy land, import their own items and rigged monsters with AI scripts, and build dungeons and rollercoasters with server-authoritative physics (see Player-made attractions). |

## Vision and pillars

Terraforge (working title) is a persistent MMORPG sandbox where players dig, shape and build a single, enormous open world, import their own 3D models and creatures, script behaviour in Lua, build attractions such as dungeons and rollercoasters, and trade with Hoosat Network (HTN) coins straight from their own wallets. Everything in the world can be changed by someone holding a shovel, and anything a player creates can become a tradeable item.

**Elevator pitch:** a planet-scale shared world where the terrain is physical earth, the economy is real HTN that never leaves the players' own wallets until they pay, and the content is made by the players themselves.

### Design pillars

1. **The ground is real.** Terrain is volumetric soil, rock and water. It changes only through physical work: shovels, pickaxes, explosives, machines. No instant flatten button.
2. **Players author the world.** Building, digging, 3D model import and Lua scripting are first-class gameplay, done in normal play with the tools in your hotbar. There is no separate build mode or editor mode.
3. **Ownership you can carry out.** Rare items, imported model licences and land deeds can be traded for HTN. Every HTN payment settles on-chain from the player's own wallet; the game never holds anyone's HTN.
4. **A game, not just a toolbox.** Survival, crafting, exploration, combat, professions and world events give non-builders a reason to play and give builders an audience.
5. **Scale without walls.** One seamless world that starts at 256 km² and grows with its population to thousands of square kilometres, streamed and simulated across many servers.

### Target audience

| Segment | What they want | What we give them |
| --- | --- | --- |
| Builders and creators | Tools, permanence, recognition | Terraforming, model import, Lua, plots, attractions (dungeons, rides), creator royalties |
| Explorers and survivors | Discovery, danger, progression | Huge procedural world, biomes, dungeons, crafting |
| Traders and crypto users | Markets, scarcity, real value | HTN marketplace, player shops, auction house |
| Modders and programmers | Programmable worlds | Sandboxed Lua API, scripted items, minigames |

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
| Excavator (late game) | 2 m³ | Soil, gravel | Fuel-powered, scriptable, slow to craft |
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

Walking takes hours across the map by design. Players build roads, rails, boats and later scripted vehicles; fast travel exists only between player-built waystones that cost materials to construct and upkeep.

## Building and 3D model import

Players build with a built-in parts kit for free and pay HTN only to import their own 3D models, which then become reusable "blueprints" they own and can sell or licence.

### Built-in building

- **Part of normal play, no build mode:** the player always has a hotbar (number keys or mouse wheel) whose slots hold items and tools: an empty hand, building parts, a shovel, a script tool. Selecting a building part shows a ghost preview at the aimed spot (green = allowed, red = not); left click places it, R rotates it in 15° steps, and the empty hand removes placed parts. Walking, combat, chat and the camera all keep working at the same time. The tomulo prototype already works this way (hotbar with an empty hand, one crafting table, a shovel, a pickaxe, an axe and a bucket; crates and pillars are crafted at the table, and the axe cuts every wooden piece, including the table (four hits when someone else placed it, one hit for your own); server-validated placement on a 0.25 m grid).
- **Parts kit:** walls, floors, beams, roofs, doors, windows, stairs, pipes, fences and props in wood, stone, brick, metal and glass. Parts cost in-game materials gathered from the world.
- **Placement:** grid snap (0.25 m), free placement with collision, rotation in 15° steps, mirror and array tools.
- **Structural integrity:** a simplified load model. Parts need a path to the ground or to rock; overhangs beyond a material limit sag or fall.
- **Blueprints:** any build can be saved as a blueprint, shared, sold, and placed by others (who supply the materials).
- **Land claims:** players build on land parcels they own (bought with HTN, see Land ownership) or on a free 16 m × 16 m homestead claim marked with a claim stone. Homestead claims decay after 60 days of inactivity.

### Importing 3D models

Import is a pipeline, not a file drop. Every import is validated, converted to engine format, reviewed, and paid for with HTN before it can appear in the shared world.

1. **Upload** a glTF 2.0 (.glb) file. FBX and OBJ are converted client-side to glTF first.
2. **Automatic validation** on the server:
   - Triangle budget by category (prop ≤ 10k, building piece ≤ 25k, large structure ≤ 100k, character ≤ 20k).
   - Textures ≤ 2048², PBR metal-rough only, recompressed to KTX2/Basis.
   - Bounding box ≤ 64 m per axis; scale normalised to metres.
   - Auto-generated LODs (4 levels) and a simplified convex collision hull.
   - Optional rig and animations for characters and creatures, skeleton mapped to the standard humanoid rig.
3. **Content scan:** perceptual hashing against known copyrighted and banned assets, plus an image classifier for prohibited content.
4. **Quote and payment:** the server quotes an HTN fee (see Economy) as a payment request. The player signs the payment in their own wallet; it goes straight to the fee addresses on-chain.
5. **Review:** low-risk imports go live after payment and automated checks; flagged imports wait for a human moderator. If rejected, the operator refunds the fee (minus a small processing fee) on-chain from its treasury to the paying address.
6. **Mint:** the model becomes a blueprint asset with a content hash, the creator's wallet address, and licence terms.

### Ownership and licences

| Licence | Who can place it | Creator earns |
| --- | --- | --- |
| Private | Creator only | Nothing |
| Sell copies | Buyers of each copy | Sale price per copy |
| Licence to place | Anyone paying a per-placement fee | Fee per placement |
| Open | Everyone, free | Recognition only |

Resales of copies pay a creator royalty (default 5%) on the in-game marketplace.

### Limits that protect performance

Each region has a render budget (total triangles and draw calls). Claims get a share of that budget proportional to size, so one player cannot ship a 5-million-triangle statue into a busy town.

## Lua scripting

Scripts run server-side in a sandboxed Luau-style VM (Lua 5.1 syntax with gradual types), attached to objects, blueprints or claims, with hard CPU, memory and network budgets per claim. No script ever touches the file system, raw sockets or the player's wallet keys. Scripting is secure by default (deny everything not in an approved permission manifest) and extensible (versioned API modules that grow without breaking existing scripts). Like building, it happens in normal play: the script tool in the hotbar opens the editor on the object you aim at.

### Where scripts live

| Script kind | Runs on | Typical use |
| --- | --- | --- |
| Object script | Server, in the region owning the object | Doors, lifts, turrets, machines, NPC behaviour |
| Claim script | Server, per claim | Shop logic, access rules, minigames, quests |
| UI script | Client, read-only view of state | Custom HUDs, shop menus, scoreboards |
| Item script | Server, when the item is used | Scripted tools, wands, gadgets |

Client scripts can only display state and send requests to server scripts, so cheating via scripts stays server-authoritative.

### Sandbox

- Standard library limited to `string`, `table`, `math`, `utf8`, `coroutine`. No `io`, `os`, `debug`, `load` of bytecode, or `require` outside the claim's own modules.
- **Budgets per claim:** 5 ms CPU per server tick (20 Hz), 32 MB memory, 200 entity spawns per minute, 10 outbound HTTP calls per minute to an allow-listed set of domains (off by default).
- Instruction counting with pre-emption: a script that exceeds its budget is paused, then disabled after repeated overruns, and the owner is notified.
- Scripts are versioned and signed by the author's account.

### Permission manifests

Every script package carries a manifest that lists what it may do. Anything not in the manifest is denied at runtime.

```lua
-- manifest.lua of a rollercoaster package
return {
  name = "loop-coaster", version = "1.2.0",
  api = { world = "^1", ride = "^1", events = "^1", economy = "^1" },
  permissions = {
    "world.spawn",          -- spawn the cars
    "ride.vehicle",         -- seat players in vehicles and move them along a track
    "economy.request_coins" -- ask riders for an entry fee in coins
  },
  budgets = { cpu_ms_per_tick = 1.0, memory_mb = 8, bodies = 12 },
}
```

- **The landowner approves it.** A script runs on a parcel only after the parcel's owner (or a guild role they delegate to) has approved its manifest, much like app permissions on a phone. Visitors can see the approved manifest of anything on the parcel.
- **Updates that need more ask again.** A new version that adds permissions, API modules or budget stays inactive until the landowner approves the difference; versions that need the same or less update automatically.
- **Dangerous permissions are separate and loud.** Payments, outbound HTTP, spawning hostile creatures and moving players are their own permissions, shown with warnings at approval.
- **Budgets come out of the claim's budget**, so a script cannot ask for more than its parcel has.

### Versioned, extensible API

- The API is a set of modules, each with a semantic version (`world@1`, `entity@1`, `ride@1`, `npc@1`, ...). Scripts pin the major versions they were written against in their manifest.
- New capabilities arrive as new modules or minor versions (for example `terrain@1` with the shovel, `ride@1` and `npc@1` for attractions) without breaking existing scripts. A breaking change ships as a new major version, and the old one keeps working for a long, announced deprecation window.
- Modules are implemented by the engine, never by native code from players. Later, community libraries written in Lua can be published as packages with their own manifests and depended on by version.

### API surface (v1)

```lua
-- A door that opens for claim members and charges visitors 5 coins
local door = script.Parent

door.Touched:Connect(function(player)
  if claim:IsMember(player) then
    door:Animate("open")
  elseif economy:RequestCoins(player, 5, "Door toll") then
    door:Animate("open")
  end
end)
```

Core modules:

- `world`: query and spawn entities, raycasts, read terrain material (no terrain edits beyond what a placed machine could physically dig).
- `entity`: transform, physics, animation, health, inventory.
- `player`: identity, stats, chat, UI messages, permissions.
- `claim`: members, roles, budget, persistent key-value storage (1 MB per claim).
- `economy`: ask a player for coins (always a player-confirmed prompt), ask a player for an HTN payment to the landowner's or creator's address (the player signs it in their own wallet), pay out coins or items from the claim's stock, list items for sale.
- `events`: timers, triggers, signals between scripts.
- `ui`: declarative panels, buttons, text, for UI scripts only.

The `economy` module can never move HTN by itself: the game holds no player HTN, so a script can only ask a player to sign a payment from their own wallet, shown with the amount and recipient. Coins move on the off-chain ledger, and every outgoing payment needs the paying player's confirmation.

### Tooling

- In-game code editor with syntax highlighting, autocomplete for the API and a per-claim console.
- External workflow: a CLI that syncs a local folder to a test claim, so creators can use their own editor and git.
- A private sandbox realm where scripts run with no budget cost for testing.

## Gameplay systems beyond building

Non-builders get a full survival-RPG loop (gather, craft, explore, fight, trade), and every loop feeds materials or customers back to builders. All core gameplay is playable without spending HTN.

### Core loop

1. **Gather** soil, stone, wood, ore, fibre and creature drops by digging, chopping and hunting.
2. **Craft** tools, weapons, armour, machines and building parts at workbenches that players build.
3. **Explore** biomes, caves and ruins for rare materials, recipes and loot.
4. **Fight** creatures, dungeon bosses and, in opt-in zones, other players.
5. **Trade** surplus at player shops or the marketplace, then reinvest in bigger projects.

### Systems

| System | Summary |
| --- | --- |
| Survival | Hunger, thirst, temperature and stamina. Mild by default; a hardcore ruleset exists per server. |
| Skills | Use-based progression in Digging, Building, Mining, Smithing, Farming, Cooking, Combat, Engineering and Scripting. No classes; higher skill means faster work and better recipes. |
| Crafting | Recipe tree with quality tiers. Material origin matters (iron from volcanic biomes is stronger). |
| Farming | Tilled soil from shovelling, irrigation from dug channels, seasons that change yields. |
| Combat | Action combat with melee, ranged and thrown weapons. Server-side hit validation. |
| PvP | Opt-in only: designated wild frontier zones and player-declared arenas. Claims are safe zones by default. |
| Creatures | Ecosystem-driven spawning per biome; creatures dig burrows and react to terraforming. |
| Dungeons | Hand-made instanced dungeons plus player-built dungeons scripted in Lua, with rewards funded by the builder (see Player-made attractions). |
| Quests | A main exploration storyline plus player-authored quests via the `claim` and `events` APIs. |
| Professions | Hauler, surveyor, architect, miner, merchant, guide: roles that emerge from real logistics needs. |
| Guilds | Shared claims, treasuries, roles and permissions; guild halls with shared storage. |
| World events | Seasonal storms, earthquakes that reshape terrain, meteor strikes that expose rare ore, server-wide build contests. |

### Why digging is fun

- Digging reveals buried ruins, fossils, ore veins and cave systems, so it is also exploration.
- Satisfying feedback: particle soil, sound layers per material, a visible pile in the wheelbarrow.
- Cooperative earthworks: several shovels on one project scale linearly, encouraging groups.
- Engineering payoff: canals, terraces, moats and mines change how a place looks and works.

## Player-made attractions

Players can turn land they own into attractions that others visit: dungeons, rollercoasters, obstacle courses, haunted houses, arenas. They import their own items and rigged monsters, give the monsters AI scripts, and build everything in normal play with the same hotbar tools as any other building. All moving parts run with server-authoritative physics.

### Making one

1. **Buy or rent land.** Attractions live on owned parcels (bought with HTN, see Land ownership) or on parcels rented from their owner. Merged parcels make room for bigger rides.
2. **Import items and monsters.** Props, track pieces and rigged creatures go through the normal import pipeline (rigged character or creature category, mapped to the standard rig with its animations).
3. **Script behaviour.** Monster AI and ride logic are Lua scripts using the `npc` and `ride` API modules: state machines or behaviour trees, perception (sight, hearing), navigation queries and animation control, all within the parcel's budget and approved manifest.
4. **Build and test in place.** Placing track, wiring triggers and setting spawners happens in normal play. While building, the owner can close the attraction to visitors (a closed sign at the entrance), so there is no separate editor or build mode.
5. **Open it.** Set an entry fee (coins, or HTN paid straight to the owner's wallet), a visitor limit and age or difficulty labels.

### Building blocks

| Block | What it does | Notes |
| --- | --- | --- |
| Paths and tracks | Spline track pieces for coasters, rails, water rides and walkways | Snap to the 0.25 m grid and 15° steps like other parts; slopes, loops and banking from the parts kit |
| Moving platforms | Lifts, doors, swinging blades, rotating floors | Kinematic: keyframed or script-driven paths |
| Rideable vehicles | Coaster cars, mine carts, boats, mounts | Players take a seat; the server moves the vehicle along its track or simulates it |
| Spawners | Spawn monsters, props or hazards | Caps on count and rate, counted against the parcel's budget |
| Triggers | Volumes, pressure plates, buttons, timers | Fire `events` signals to scripts, doors, spawners and rides |
| Loot | Chests, drops, reward tables | Filled from the owner's own stock; never creates new items |

### Server-authoritative physics

- The region server simulates every moving platform, vehicle and creature at the 20 Hz world tick, with substeps for fast rides. Clients only predict and interpolate, so a coaster looks the same for everyone and cannot be cheated.
- Track rides follow deterministic paths (position as a function of time and speed), so clients can predict them smoothly between snapshots and riders don't feel the network.
- Each parcel has a physics budget (bodies, constraints, CPU time per tick), set by its size, so one giant ride can't slow a whole region.
- Players riding a vehicle are attached to it by the server. Leaving a ride is always possible (a safe-exit key), and attractions can't trap players outside opt-in PvP rules.

### Economy and safety

- Entry fees in coins go to the owner on the ledger; entry fees in HTN are payment requests that the visitor signs, paid straight to the owner's wallet (the game never holds them).
- Rewards come only from what the owner put in. Rewards per visitor per day are capped so attractions can't become farming loops.
- Visitors see the approved permission manifest, ratings and warnings (hostile creatures, heights) before entering. Reported attractions can be closed pending review.

## Economy and Hoosat Network (HTN) integration

HTN is the game's hard currency, and it is always non-custodial: every HTN payment, trade and land purchase settles on the Hoosat chain directly from the paying player's own wallet to the recipients. The game never holds player HTN, keeps no HTN balances and has no deposits or withdrawals. Everyday gameplay runs on soft coins and items in the game database.

### Why non-custodial

Hoosat is a proof-of-work, UTXO-based fork of Kaspa using GhostDAG ([network.hoosat.fi](https://network.hoosat.fi/)), with a max supply of 17.1 billion HTN ([Blockspot](https://blockspot.io/coin/hoosat-network/)). Its fast block rate makes payments confirm in seconds, which makes paying on-chain for every HTN purchase practical. Like Kaspa it has no general-purpose smart contracts on the base layer, so the game server coordinates trades: it holds the items (game state), never the HTN, and hands items over when the matching payment confirms on-chain. A TypeScript SDK (`hoosat-sdk`) exists for wallet and transaction work ([Medium](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)).

Not holding player funds removes the biggest security and regulatory risk of the earlier custodial draft: there is no hot wallet to drain, no reserves to prove and no player balances to freeze.

### Currencies

| Currency | Where it lives | Earned by | Spent on | Tradeable for HTN |
| --- | --- | --- | --- | --- |
| HTN | The player's own wallet, on-chain. Never held by the game | Selling to players, creator royalties, rent, attraction fees | Imports, marketplace, licences, land, attraction fees | It is HTN |
| Coins (soft currency) | Off-chain ledger only | Quests, NPC vendors, gameplay | NPC goods, repairs, crafting fees, land tax | No, never; cannot be withdrawn |
| Materials and items | Game database | Gathering, crafting, loot | Building, crafting, trading | Yes, via the marketplace |

Keeping a soft currency that can never be converted to HTN protects the economy from bot farming turning into money. The only way to earn HTN in the game is to be paid by another player (or by the operator, for example contest prizes), wallet to wallet.

### Wallet flows

- **Account link:** a player links an HTN address by signing a challenge message. Keys never leave the player's wallet (web wallet, mobile wallet or Ledger). Sale proceeds, royalties and rent are paid to the linked address.
- **Payment requests:** for every HTN purchase the server creates a payment request: the outputs (seller, creator royalty, marketplace fee, burn where applicable), the amounts, an order reference and an expiry. The player's wallet shows the recipients and amounts and signs one transaction that pays all outputs at once.
- **Order matching:** the indexer watches for the transaction carrying the order reference (mechanism to confirm against HTND: the transaction payload field if available, otherwise a unique amount tag) and completes the order after a fixed confirmation depth (proposed 20 seconds of DAA score; larger amounts wait longer). The transaction ID is stored as provenance.
- **Locks instead of escrow:** while a buyer pays, the listing is locked (proposed 10 minutes) so it can't be sold twice. The item itself is game state held by the server until the payment confirms; the HTN goes straight from buyer to seller.
- **Late or wrong payments:** the game can't refund what it never held. Wallets build payments from the request, so mismatches should be rare; a payment that arrives after expiry still completes the order if the item is available, otherwise the seller is asked to refund it and repeat refusals affect their seller reputation.
- **Post-quantum readiness:** support ML-DSA-44 P2PKH addresses for linking and payments as soon as HTND enables that address type, so players and the operator's treasury can move to quantum-resistant keys early.
- **Transparency:** the operator's treasury and burn addresses are public, and every HTN sale records its transaction ID. There are no player reserves to prove.

### Import fees

Import fees are priced in a fixed "import unit" and converted to HTN at a 7-day average price, so creators are not punished by short-term price swings.

| Import category | Triangle budget | Base fee (import units) |
| --- | --- | --- |
| Small prop | ≤ 10k | 1 |
| Building piece | ≤ 25k | 3 |
| Character or creature (rigged) | ≤ 20k | 5 |
| Large structure | ≤ 100k | 15 |
| Re-upload of an updated version | Same category | 25% of base |

Fees go to a split (proposed): 50% operations treasury, 30% moderation and creator grants fund, 20% sent to an unspendable address so imports permanently remove HTN from circulation. The split is paid as outputs of the player's own payment transaction.

### Land ownership

Land in the world is purchasable with HTN as deeded parcels, while a protected share stays public so free digging and exploration never disappear.

- **Parcels:** the world is divided into 64 m × 64 m parcels (64 per 512 m region). A deed covers the full column from bedrock to sky, so the owner controls digging, mining and building inside it.
- **Zoning:** about 60% of the world is sellable. The remaining 40% (wild frontier, PvP zones, dungeons, waterways, spawn areas) is public commons that can never be bought.
- **Primary sales:** parcels are released in waves by region, not all at once, through descending-price (Dutch) auctions, which suit non-custodial payment: the first player to sign a payment at the current price wins, and nobody's bid has to be held. Starting prices scale with location (wilderness lowest, coast and town centres highest) and are set in land units converted to HTN at a 7-day average, like import fees. As the world grows, each new ring of regions brings a new release wave.
- **Secondary market:** deeds trade freely on the marketplace or in direct trades for HTN, paid from the buyer's wallet to the seller's, with the standard 2.5% marketplace fee as a separate output. Buildings on the parcel transfer with the deed unless the seller removes them first.
- **Merging and renting:** adjacent parcels can merge into one estate. Owners can rent parcels or sub-plots to other players through the `claim` Lua API, with rent paid in coins or in HTN. HTN rent is a payment request the renter signs each period (there is no automatic debit); unpaid rent ends the rental.
- **Upkeep:** a small weekly land tax paid in coins (earned by playing) keeps owners active. Parcels unpaid for 90 days return to auction, and the winning buyer's payment goes straight to the previous owner's linked address, minus the marketplace fee.
- **Anti-speculation:** a per-account cap on parcels in each release wave, and a higher land tax on parcels with no building or activity for 30 days.
- **Proceeds (proposed):** primary sale revenue splits 60% operations treasury, 25% world-event and creator grants fund, 15% sent to an unspendable address.
- **Provenance:** each deed records its chain of owners and, for HTN-settled sales, the Hoosat transaction ID of each purchase.

### Trading

- **Player-to-player trade window:** both sides place items, coins and an HTN amount, and both confirm. The server locks the items; the side paying HTN signs a payment to the other side's linked address, and the server swaps the items when it confirms. Items and coins alone swap instantly on the game database. No fee.
- **Marketplace and auction house:** listings in HTN or coins. An HTN sale is one transaction from the buyer's wallet with outputs to the seller, the 2.5% marketplace fee and the creator royalty on copies of imported models. Auctions with HTN bids use a final payment window: the winner signs the payment after the auction ends, and the next bidder is offered the item if they don't.
- **Player shops:** Lua-scripted shop counters in claims, using the `economy` module's payment requests.
- **Every HTN sale settles on-chain:** the buyer pays the seller's address directly; the server watches the chain and transfers the item when the payment confirms. The item record stores the transaction ID as provenance.

### Anti-abuse

- New accounts have limits on open HTN orders and listings, rising with account age and reputation.
- Trade and marketplace patterns are monitored for wash trading and money laundering. The game cannot freeze anyone's HTN (it holds none), but suspicious accounts can have their items, listings and land actions frozen pending review.
- Item minting is capped by gameplay rules (drop tables, crafting time), never by HTN spend, so HTN cannot buy unlimited power.
- Imported models are cosmetic or structural by default; any gameplay stats on an item come from crafting, never from the import itself (no pay-to-win).

## Technical architecture

The world is split into 512 m regions, each simulated by one region server process; a stateless gateway routes players, and a separate economy stack is the only part that talks to the Hoosat chain. Client and servers are built on the tomulo engine.

[embedded content: system architecture · 9 services]

Players connect through the gateway to the region they stand in; region servers persist terrain and entities and call the economy service for every trade, while only the economy stack (indexer and payment request service) touches HTND.

### Servers and sharding

- **Region servers:** each owns a set of 512 m regions, runs physics, terrain edits, creatures and Lua at 20 Hz. Hot regions (towns, events) are split into 256 m sub-regions; empty regions sleep and are unloaded.
- **Seamless borders:** players and entities near a border are visible to both neighbouring servers; ownership hands over when the entity crosses. Terrain edits on a border are applied by the owning server and replicated.
- **Single world, not shards:** all players share one world. Load is spread by region, not by duplicate copies. Instanced dungeons run on separate instance servers.
- **Engine: tomulo.** A custom C++/Vulkan client and a cross-platform C++ server (Linux and Windows, buildable without Vulkan) that share the world simulation code, so the client predicts with exactly the server's rules. This replaces the earlier Unreal Engine 5 / Godot 4 options. Status (Oct 2026): ENet client-server with client-side prediction and reconciliation, snapshot interpolation, 20 Hz server tick (configurable), a hotbar with server-validated object placement and removal, late-join sync and world persistence. Voxel terrain and the shovel are next.

### Persistence

| Data | Store | Notes |
| --- | --- | --- |
| Terrain deltas | Object storage, per-chunk compressed blobs + write-ahead log | Untouched chunks never stored |
| Entities, claims, inventories | PostgreSQL, partitioned by region | Snapshots every 30 s, event log in between |
| Economy records | Separate PostgreSQL cluster | Orders, payment requests, item locks and the coin ledger (double-entry, append-only). HTN itself lives only on the chain; orders are reconciled against confirmed transactions |
| Imported assets | Object storage + CDN, addressed by content hash | Deduplicated across uploads |
| Script state | Per-claim key-value store | 1 MB limit per claim |

### Networking

- UDP with reliable channels, client-side prediction and server reconciliation for movement and digging.
- Interest management by distance and line of sight; terrain chunk diffs streamed only to players within view range.
- Bandwidth target: under 100 kbit/s per player in normal play, bursts during heavy terraforming.

### Hoosat integration services

- **Node:** two or more self-run HTND nodes for redundancy, no reliance on public APIs for settlement.
- **Indexer:** watches the chain for payments that match open orders (to sellers, creators, treasury and burn addresses), completes them at the confirmation depth, and records transaction IDs for provenance.
- **Payment request service:** builds the unsigned payment requests that players' wallets sign. It holds no player keys and no player funds. The only keys the operator holds are its own treasury keys (operator revenue only), in multisig and offline.

## Security, moderation, legal and compliance

Holding player funds is avoided by design (non-custodial HTN). The biggest remaining non-technical risks are hosting user-generated content and the regulatory status of the HTN marketplace; both need legal review before any real-HTN launch.

### Security

- Server-authoritative simulation for movement, digging, combat and inventory; the client only predicts.
- No custody: the game never holds player HTN or keys. Payment requests are audited so wallets always show the real recipients and amounts (anti-phishing); the operator's treasury is multisig.
- Lua sandbox fuzzed and pen-tested before launch, permission manifests enforced at runtime; bug bounty paid in HTN.
- Attraction physics and AI run only on the server, inside each parcel's budget.
- Imported assets parsed only in an isolated conversion service, never by the game server process.

### Moderation

- Automated scans on imports (hash matching, image classifiers), plus a human review queue.
- In-game report tool on any object, script, chat message or player; reported builds can be hidden pending review.
- DMCA-style takedown process for imported models, with counter-notice and creator strikes.
- Region and claim admins can remove content in their claims.

### Legal and compliance (needs counsel)

- **Non-custodial by design:** the operator never holds player HTN, which should keep it outside the crypto-asset custody service category under MiCA. Counsel must confirm that, and whether running the marketplace (matching orders and taking a fee on wallet-to-wallet payments) counts as another crypto-asset service.
- **KYC/AML:** a smaller burden without custody, but counsel to confirm thresholds for marketplace volume and land auctions.
- **Gambling:** no paid random loot boxes; any randomised reward bought with HTN is avoided.
- **Age:** 18+ for HTN features; minors can play with coins only.
- **Tax:** players are responsible for their own; the game provides a transaction export.
- **Content licences:** importers warrant they own the rights; terms of service grant the platform a licence to host and render.

## Roadmap, risks and open questions

The plan reaches launch in about 24 months in four phases, and each phase starts only when its gate is passed; real-money HTN features stay on testnet until the payment flow and legal review are done.

[embedded content: roadmap · 4 phases, 3 gates]

The prototype must prove that shovelling is fun before scale or economy work begins.

### Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Crypto regulation (MiCA, AML) | The marketplace role could still be regulated in the EU | Non-custodial design (no player funds held); legal review of the marketplace fee model |
| Payment friction | Players must sign every HTN payment in their wallet | Clear payment requests, wallet integrations, coins for everyday spending |
| Terrain sync at scale | Lag and desync when many players dig | Server-authoritative chunk diffs, edit rate limits, early load tests |
| Copyright and abusive imports | Takedowns, platform bans | Paid imports deter spam; hashing, classifiers, human review |
| HTN price volatility | Import fees swing in value | Fees in import units converted at a 7-day average |
| Bots farming for HTN | Inflation, scams | Soft currency never convertible; HTN only from other players' payments; bot detection |
| Lua exploits | Server crashes, griefing | Strict sandbox, permission manifests approved by landowners, budgets, fuzzing, bug bounty |
| Attraction abuse | Farming loops, traps, heavy physics | Owner-funded rewards with daily caps, safe exit, per-parcel physics budgets, reports |
| Empty world | Too much land for too few players | 16 km launch world that grows with the population, seeded points of interest, waystones, world events |

### Open questions

- [x] Custodial off-chain balances or fully on-chain settlement for every HTN trade? **Resolved (Oct 5, 2026): always non-custodial**; every HTN payment, trade and land purchase settles on-chain from the player's wallet.
- [ ] Import fee split: keep the 20% burn, or send it all to treasury and creator grants?
- [x] Client engine: Unreal Engine 5 or Godot 4 with a custom voxel module? **Resolved (Oct 5, 2026): tomulo**, the custom C++/Vulkan client with a cross-platform C++ server.
- [x] Launch world size: 64 km × 64 km, or start at 16 km and grow with population? **Resolved (Oct 5, 2026): 16 km × 16 km, growing with the population.**
- [x] Separate build mode or building in normal play? **Resolved (Oct 5, 2026): no separate mode**; building, digging and scripting are part of normal play.
- [ ] Should player-run community servers exist, and can they use HTN?
- [ ] How are payments matched to orders on HTND (transaction payload field or unique amount tags)?
- [ ] Physics budget per parcel for attractions: how many bodies and how much CPU per 64 m parcel?

## Sources

- [Hoosat Network official site](https://network.hoosat.fi/)
- [Hoosat Network on Blockspot](https://blockspot.io/coin/hoosat-network/)
- [How Hoosat Network's accessibility is democratizing decentralized crypto (Medium)](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)

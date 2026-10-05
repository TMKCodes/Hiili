# Terraforge — HTN Sandbox MMORPG Design Document

Oct 5, 2026 · @Someone

## Vision and pillars

Terraforge (working title) is a persistent MMORPG sandbox where players dig, shape and build a single, enormous open world, import their own 3D models, script behaviour in Lua, and trade with Hoosat Network (HTN) coins. Everything in the world can be changed by someone holding a shovel, and anything a player creates can become a tradeable item.

**Elevator pitch:** a planet-scale shared world where the terrain is physical earth, the economy is real HTN, and the content is made by the players themselves.

### Design pillars

1. **The ground is real.** Terrain is volumetric soil, rock and water. It changes only through physical work: shovels, pickaxes, explosives, machines. No instant flatten button.
2. **Players author the world.** Building, 3D model import and Lua scripting are first-class gameplay, not a separate editor mode.
3. **Ownership you can carry out.** Rare items, imported model licences and land deeds can be traded for HTN, with on-chain settlement for value that matters.
4. **A game, not just a toolbox.** Survival, crafting, exploration, combat, professions and world events give non-builders a reason to play and give builders an audience.
5. **Scale without walls.** One seamless world measured in thousands of square kilometres, streamed and simulated across many servers.

### Target audience

| Segment | What they want | What we give them |
| --- | --- | --- |
| Builders and creators | Tools, permanence, recognition | Terraforming, model import, Lua, plots, creator royalties |
| Explorers and survivors | Discovery, danger, progression | Huge procedural world, biomes, dungeons, crafting |
| Traders and crypto users | Markets, scarcity, real value | HTN marketplace, player shops, auction house |
| Modders and programmers | Programmable worlds | Sandboxed Lua API, scripted items, minigames |

Platform target: PC (Windows, Linux) first, with a dedicated server build for community-hosted test realms.

## World and terrain

The world is one seamless planet surface of 64 km × 64 km (4,096 km²) at launch, expandable to 256 km × 256 km, with terrain stored as sparse voxels so every cubic metre can be dug. Only player-modified chunks are stored; untouched ground is regenerated from the world seed.

### Scale and coordinates

- **Unit:** 1 voxel = 0.5 m for terrain detail; building parts snap to a 0.25 m grid.
- **Vertical range:** 2 km deep to 2 km high, so mines, caves and mountains all fit.
- **Precision:** 64-bit world coordinates on the server; the client uses a floating origin that re-centres every 2 km to avoid jitter far from the origin.
- **Chunks:** 32 × 32 × 32 voxels (16 m cubes), grouped into 512 m regions for streaming and server ownership.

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

Terrain is modified by physical tools. Each action removes or places a volume of material, costs stamina and time, and the removed material goes into the player's inventory or a container.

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
4. **Quote and payment:** the server quotes an HTN fee (see Economy). The player signs a payment transaction from their wallet.
5. **Review:** low-risk imports go live after payment and automated checks; flagged imports wait for a human moderator. Refund (minus a small processing fee) if rejected.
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

Scripts run server-side in a sandboxed Luau-style VM (Lua 5.1 syntax with gradual types), attached to objects, blueprints or claims, with hard CPU, memory and network budgets per claim. No script ever touches the file system, raw sockets or the player's wallet keys.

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
- Scripts are versioned and signed by the author's account; buyers of scripted blueprints see a permission list before placing them, like a mobile app.

### API surface (v1)

```lua
-- A door that opens for claim members and charges visitors 1 HTN-credit
local door = script.Parent

door.Touched:Connect(function(player)
  if claim:IsMember(player) then
    door:Animate("open")
  elseif economy:RequestPayment(player, 1, "Door toll") then
    door:Animate("open")
  end
end)
```

Core modules:

- `world`: query and spawn entities, raycasts, read terrain material (no terrain edits beyond what a placed machine could physically dig).
- `entity`: transform, physics, animation, health, inventory.
- `player`: identity, stats, chat, UI messages, permissions.
- `claim`: members, roles, budget, persistent key-value storage (1 MB per claim).
- `economy`: request a payment from a player in in-game credits (always shows a player-confirmed prompt), pay out from the claim treasury, list items for sale.
- `events`: timers, triggers, signals between scripts.
- `ui`: declarative panels, buttons, text, for UI scripts only.

The `economy` module never moves HTN on-chain directly. It moves in-game credits backed by HTN deposits (see Economy), and every outgoing payment requires the paying player's confirmation.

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
| Dungeons | Hand-made instanced dungeons plus player-built dungeons scripted in Lua, with rewards funded by the builder. |
| Quests | A main exploration storyline plus player-authored quests via the `claim` and `events` APIs. |
| Professions | Hauler, surveyor, architect, miner, merchant, guide: roles that emerge from real logistics needs. |
| Guilds | Shared claims, treasuries, roles and permissions; guild halls with shared storage. |
| World events | Seasonal storms, earthquakes that reshape terrain, meteor strikes that expose rare ore, server-wide build contests. |

### Why digging is fun

- Digging reveals buried ruins, fossils, ore veins and cave systems, so it is also exploration.
- Satisfying feedback: particle soil, sound layers per material, a visible pile in the wheelbarrow.
- Cooperative earthworks: several shovels on one project scale linearly, encouraging groups.
- Engineering payoff: canals, terraces, moats and mines change how a place looks and works.

## Economy and Hoosat Network (HTN) integration

HTN is the game's hard currency: players deposit HTN to an in-game balance, spend it on model imports and player trades, and withdraw it back to their own wallet. Gameplay itself runs on an off-chain ledger for speed; the Hoosat chain settles deposits, withdrawals and high-value trades.

### Why this split

Hoosat is a proof-of-work, UTXO-based fork of Kaspa using GhostDAG ([network.hoosat.fi](https://network.hoosat.fi/)), with a max supply of 17.1 billion HTN ([Blockspot](https://blockspot.io/coin/hoosat-network/)). Its fast block rate makes deposits confirm in seconds, but like Kaspa it has no general-purpose smart contracts on the base layer, so escrow and item ownership logic must live in the game server. A TypeScript SDK (`hoosat-sdk`) exists for wallet and transaction work ([Medium](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)).

### Currencies

| Currency | Where it lives | Earned by | Spent on | Tradeable for HTN |
| --- | --- | --- | --- | --- |
| HTN balance | Off-chain ledger, 1:1 backed by HTN held in game wallets | Deposits, selling to players | Imports, marketplace, licences, land upkeep boosts | Yes, withdraw any time |
| Coins (soft currency) | Off-chain ledger only | Quests, NPC vendors, gameplay | NPC goods, repairs, crafting fees | No, never |
| Materials and items | Game database | Gathering, crafting, loot | Building, crafting, trading | Yes, via the marketplace |

Keeping a soft currency that can never be converted to HTN protects the economy from bot farming turning straight into withdrawable money.

### Wallet flows

- **Account link:** a player links an HTN address by signing a challenge message. Keys never leave the player's wallet (web wallet, mobile wallet or Ledger).
- **Deposit:** each account gets a unique deposit address derived from the game's HD wallet. The indexer credits the balance after a fixed confirmation depth (proposed 20 seconds of DAA score), and larger deposits wait longer.
- **Withdrawal:** requested in game, batched every 5 minutes from a hot wallet holding at most 5% of reserves; the rest sits in multisig cold storage. Withdrawals above a threshold need 2FA and a 24-hour delay for new accounts.
- **Post-quantum readiness:** support ML-DSA-44 P2PKH addresses for linking, deposits and withdrawals as soon as HTND enables that address type, so the game's large custody wallets can move to quantum-resistant keys early.
- **Proof of reserves:** a public page lists the game's custody addresses and the total of all player balances, updated hourly.

### Import fees

Import fees are priced in a fixed "import unit" and converted to HTN at a 7-day average price, so creators are not punished by short-term price swings.

| Import category | Triangle budget | Base fee (import units) |
| --- | --- | --- |
| Small prop | ≤ 10k | 1 |
| Building piece | ≤ 25k | 3 |
| Character or creature (rigged) | ≤ 20k | 5 |
| Large structure | ≤ 100k | 15 |
| Re-upload of an updated version | Same category | 25% of base |

Fees go to a split (proposed): 50% operations treasury, 30% moderation and creator grants fund, 20% sent to an unspendable address so imports permanently remove HTN from circulation.

### Land ownership

Land in the world is purchasable with HTN as deeded parcels, while a protected share stays public so free digging and exploration never disappear.

- **Parcels:** the world is divided into 64 m × 64 m parcels (64 per 512 m region). A deed covers the full column from bedrock to sky, so the owner controls digging, mining and building inside it.
- **Zoning:** about 60% of the world is sellable. The remaining 40% (wild frontier, PvP zones, dungeons, waterways, spawn areas) is public commons that can never be bought.
- **Primary sales:** parcels are released in waves by region, not all at once, through descending-price auctions. Starting prices scale with location (wilderness lowest, coast and town centres highest) and are set in land units converted to HTN at a 7-day average, like import fees.
- **Secondary market:** deeds trade freely on the marketplace or in direct trades for HTN, with the standard 2.5% marketplace fee. Buildings on the parcel transfer with the deed unless the seller removes them first.
- **Merging and renting:** adjacent parcels can merge into one estate. Owners can rent parcels or sub-plots to other players through the `claim` Lua API, with rent paid in HTN or coins.
- **Upkeep:** a small weekly land tax paid in coins (earned by playing) keeps owners active. Parcels unpaid for 90 days return to auction, and the previous owner gets the sale proceeds minus unpaid tax.
- **Anti-speculation:** a per-account cap on parcels in each release wave, and a higher land tax on parcels with no building or activity for 30 days.
- **Proceeds (proposed):** primary sale revenue splits 60% operations treasury, 25% world-event and creator grants fund, 15% sent to an unspendable address.
- **Provenance:** each deed records its chain of owners and, for HTN-settled sales, the Hoosat transaction ID of each purchase.

### Trading

- **Player-to-player trade window:** both sides place items and HTN, both confirm, the server swaps atomically on the ledger. No fee.
- **Marketplace and auction house:** listings in HTN or coins; 2.5% marketplace fee on HTN sales, plus the creator royalty on copies of imported models.
- **Player shops:** Lua-scripted shop counters in claims, settling through the `economy` module.
- **On-chain settlement (optional):** for high-value items, a seller can require settlement directly on Hoosat. The buyer pays the seller's address; the server watches the chain and transfers the item when the payment confirms. The item record stores the transaction ID as provenance.

### Anti-abuse

- Withdrawals are rate-limited per account age and reputation.
- Trade and marketplace patterns are monitored for wash trading and money laundering; suspicious accounts are frozen pending review.
- Item minting is capped by gameplay rules (drop tables, crafting time), never by HTN spend, so HTN cannot buy unlimited power.
- Imported models are cosmetic or structural by default; any gameplay stats on an item come from crafting, never from the import itself (no pay-to-win).

## Technical architecture

The world is split into 512 m regions, each simulated by one region server process; a stateless gateway routes players, and a separate economy stack is the only part that talks to the Hoosat chain.

[embedded content: system architecture · 9 services]

Players connect through the gateway to the region they stand in; region servers persist terrain and entities and call the ledger for every trade, while only the wallet service touches HTND.

### Servers and sharding

- **Region servers:** each owns a set of 512 m regions, runs physics, terrain edits, creatures and Lua at 20 Hz. Hot regions (towns, events) are split into 256 m sub-regions; empty regions sleep and are unloaded.
- **Seamless borders:** players and entities near a border are visible to both neighbouring servers; ownership hands over when the entity crosses. Terrain edits on a border are applied by the owning server and replicated.
- **Single world, not shards:** all players share one world. Load is spread by region, not by duplicate copies. Instanced dungeons run on separate instance servers.
- **Engine:** C++ or Rust server core; client in Unreal Engine 5 or Godot 4 with a custom voxel module (decision pending, see open questions).

### Persistence

| Data | Store | Notes |
| --- | --- | --- |
| Terrain deltas | Object storage, per-chunk compressed blobs + write-ahead log | Untouched chunks never stored |
| Entities, claims, inventories | PostgreSQL, partitioned by region | Snapshots every 30 s, event log in between |
| Economy ledger | Separate PostgreSQL cluster, double-entry accounts | Append-only, reconciled against the chain hourly |
| Imported assets | Object storage + CDN, addressed by content hash | Deduplicated across uploads |
| Script state | Per-claim key-value store | 1 MB limit per claim |

### Networking

- UDP with reliable channels, client-side prediction and server reconciliation for movement and digging.
- Interest management by distance and line of sight; terrain chunk diffs streamed only to players within view range.
- Bandwidth target: under 100 kbit/s per player in normal play, bursts during heavy terraforming.

### Hoosat integration services

- **Node:** two or more self-run HTND nodes for redundancy, no reliance on public APIs for settlement.
- **Indexer:** watches the game's deposit addresses, credits the ledger at the confirmation depth, and records transaction IDs for provenance.
- **Wallet service:** builds and signs withdrawal batches in an isolated network segment; cold keys held offline with multisig.

## Security, moderation, legal and compliance

The two biggest non-technical risks are holding player funds and hosting user-generated content; both need legal review before any real-HTN launch.

### Security

- Server-authoritative simulation for movement, digging, combat and inventory; the client only predicts.
- Custody: HD wallets, multisig cold storage, hot-wallet cap, withdrawal delays, independent audit of the custody service.
- Lua sandbox fuzzed and pen-tested before launch; bug bounty paid in HTN.
- Imported assets parsed only in an isolated conversion service, never by the game server process.

### Moderation

- Automated scans on imports (hash matching, image classifiers), plus a human review queue.
- In-game report tool on any object, script, chat message or player; reported builds can be hidden pending review.
- DMCA-style takedown process for imported models, with counter-notice and creator strikes.
- Region and claim admins can remove content in their claims.

### Legal and compliance (needs counsel)

- **Custody of crypto-assets:** an EU operator holding player HTN may fall under MiCA as a crypto-asset service provider. Alternatives: a licensed custody partner, or a non-custodial design where every trade settles on-chain.
- **KYC/AML:** likely needed above deposit and withdrawal thresholds.
- **Gambling:** no paid random loot boxes; any randomised reward bought with HTN is avoided.
- **Age:** 18+ for HTN features; minors can play with coins only.
- **Tax:** players are responsible for their own; the game provides a transaction export.
- **Content licences:** importers warrant they own the rights; terms of service grant the platform a licence to host and render.

## Roadmap, risks and open questions

The plan reaches launch in about 24 months in four phases, and each phase starts only when its gate is passed; real-money HTN features stay on testnet until custody and legal review are done.

[embedded content: roadmap · 4 phases, 3 gates]

The prototype must prove that shovelling is fun before scale or economy work begins.

### Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Custody regulation (MiCA, AML) | Could block HTN features in the EU | Licensed custody partner, or on-chain-only settlement mode |
| Terrain sync at scale | Lag and desync when many players dig | Server-authoritative chunk diffs, edit rate limits, early load tests |
| Copyright and abusive imports | Takedowns, platform bans | Paid imports deter spam; hashing, classifiers, human review |
| HTN price volatility | Import fees swing in value | Fees in import units converted at a 7-day average |
| Bots farming for HTN | Inflation, drained reserves | Soft currency not withdrawable; withdrawal limits; bot detection |
| Lua exploits | Server crashes, griefing | Strict sandbox, budgets, fuzzing, bug bounty |
| Empty world | 4,096 km² feels lifeless | Seeded points of interest, waystones, world events that pull players together |

### Open questions

- [ ] Custodial off-chain balances (current draft) or fully on-chain settlement for every HTN trade?
- [ ] Import fee split: keep the 20% burn, or send it all to treasury and creator grants?
- [ ] Client engine: Unreal Engine 5 or Godot 4 with a custom voxel module?
- [ ] Launch world size: 64 km × 64 km, or start at 16 km and grow with population?
- [ ] Should player-run community servers exist, and can they use HTN?

## Sources

- [Hoosat Network official site](https://network.hoosat.fi/)
- [Hoosat Network on Blockspot](https://blockspot.io/coin/hoosat-network/)
- [How Hoosat Network's accessibility is democratizing decentralized crypto (Medium)](https://medium.com/@toni.lukkaroinen/how-hoosat-networks-accessibility-is-democratizing-decentralized-crypto-293829c0d577)

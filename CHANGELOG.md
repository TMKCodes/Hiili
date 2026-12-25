# Changelog

## Unreleased

Nearly all of it is the client's looks: no protocol change. Swimming up small steps in running water changed on both sides (see Water), so update the server along with the clients.

### Ground
- The ground has deeper colours, and the grass blades the same as the meadow they stand on. Whole hillsides differ, one lush and the next dry.
- Grass grows into rock, sand and soil in tufts instead of a blurred seam. Rock's cracks stand out, snow is white and lies in drifts, and glitters close by.
- No more red contour lines on hills past the nearest ground: the far rings of detail drew the clay under the soil.
- What faces the sky is lit by it, bluish, and what faces down by the ground, so slopes and shadows have a shape. The haze starts further off and is bluer.
- The snow at Christmas has crisp edges, fills the hollows first and lies smooth over the stones.

### Far view
- The trees far off stand on trunks and have the shape and the colours of the ones near by, autumn woods and blossom included, instead of plain diamonds and cones. So do the sky islands' trees.
- The far hills have their trees out to 2.6 km instead of 1.4, and past that the woods show as darker ground.
- The Christmas snow on far hills lies in fields with clear edges instead of grey streaks.

### Water
- Lakes are coloured by how deep they are: clear over the shallows, dark blue over the deep. The wind's ripples break up the long waves, which showed as stripes, and a thin line of foam washes along the shore.
- Running water is drawn out along the way it runs, round every bend, and gets whiter the faster it goes. Falls run down in strands and foam where they land.
- A stream down a steep hillside is one sheet instead of a box of water at every step, and its edges fade out instead of ending in teeth.
- Water can be swum up only where a fall is drawn: over a step of half a meter or more (it was a quarter).

### Monsters
- The chimera is a golden lion with a dark mane, a horned goat's head and neck rising from its back, a snake for a tail and wings held high. The manticore is a rust-red lion with a black mane, a bearded, horned face, wings and a stinging tail.
- All the monsters are shaped anew: lean hunters and heavy brutes, eyes under a frown, open jaws with teeth, claws and a row of spikes down the back.
- Horns, tusks and trunks curve, manes are made of locks and shells of bands. Bat wings are half raised and beat in flight. Pincers, spiders' legs, a mantis's blades and a hydra's necks look like what they are instead of sticks and blocks.
- Krikkenkakkelkookel is sculpted anew: a deep-chested, scaly body, a mouth full of fangs, branching antlers, spikes down its back, feathered wings and thicker tentacles. It fights as before.
- Scylla's three heads rear up on bent necks, snarling, over a spiked back.
- Hybrids get the new heads, tails and wings from them. Wings on a mount stay folded, out of the rider's way.

### Animals
- Deer, elk, reindeer and the monsters made from them have branching antlers, moose broad palms with points, and ibex, oryx and addax long horns swept back, instead of sticks.
- The elephant's trunk curls and its tusks curve. The moose's beard hangs from its chin instead of below it. Hares, goats and others with a stub of a tail have a round one, not a cube.

## 1.10.0 (14.12.2026)

Network protocol 195 (1.9.0 is on 194): clients and servers must both be updated. A server's first start on a world copies its files to `*.before-protocol-195`, to roll back with.

### Server owners
- `/continuum publish` also publishes the beasts, as Continuum records of their own (`continuum/world/mobs/`). Like the statues, only what changed is stored again. See [Continuum](docs/continuum.md#continuum-publish).
- Typed in the game, `/continuum publish` makes the beasts' records and models there (the server has no textures) and sends them along; the server checks each (admins only, every number must be its own, each model a glTF of at most 256 KB), keeps them in `continuum/mobs/` and publishes them with the world. Nothing to export first: any admin updates everything with one `/continuum publish`. `hiili_continuummobs server-data/continuum/mobs` still fills that folder for a server where no admin publishes from the game.
- On Linux, `/continuum publish` could not store the world record on Walrus (too long for curl's command line); it goes through a file now.

## 1.9.0 (8.12.2026)

Network protocol 194, as in 1.8.0: 1.8.0 clients and servers play with 1.9.0 ones. Update the server to stop the sales; a 1.8.0 client shows no parcels or coins for sale on a 1.9.0 server.

### Nothing sold for KAS by the game
- Land parcels and coins are not sold any more: the wallet has no LAND PARCELS sizes to buy and no COINS page. Market stalls stay: players still sell to each other for KAS, straight from the buyer's wallet to the seller's.
- A parcel bought before stays its owner's, and coins bought before and not yet in the purse still go there. New parcels are rare drops: looting a monster (a chimera beast, the chimera, the manticore, the scylla) gives you one 0.25 % of the time at level 1, up to 1.5 % from level 500 on (radius 8 m, 12 m from level 200, 16 m from level 400), and each player who loots a boss gets one 10 % of the time (radius 16 m). It goes straight into your parcels, unplaced. Admins still give them with `/give parcel <radius> [player]`. The parcels page (ESC, WALLET, LAND PARCELS) is open to players under 18 too: owning land needs no wallet.

### Server owners
- `parcels.cfg` keeps only `market-enabled`, `confirmations`, `api`, `claim-pending-minutes`, `claim-hours`, `spawn-exclusion`, `binding-change` and `require-accounts`. The sale settings of an older one (`enabled`, `payment-address`, `follow-price`, `usd-per-m2`, `price-source`, `kas-per-m2`, `radii`, `invoice-minutes`, `coins-enabled`, `coin-packs`, ...) and `--follow-price` are ignored, and the log says so.
- The server no longer fetches the KAS/USD price and no longer writes `<world>.parcels.purchases.csv` (one written before stays where it is).
- A payment for a parcel or a coin pack still being checked when the server is updated is dropped: the log names the player, the invoice, the amount and the transaction, to look up on the chain and settle by hand.

## 1.8.0 (8.12.2026)

Network protocol 194 (1.7.x is on 193): clients and servers must both be 1.8.0, and every server of a cluster too (cluster version 8). A server's first start on a world copies its files to `*.before-protocol-194`, to roll back with.

### Safer accounts
- Everything after the login, chat and the game included, is now encrypted both ways, and a packet changed on the way is refused.
- Passwords are kept as Argon2id hashes. An old one is remade the next time its player logs in, so nobody needs a new password.
- `/deleteaccount <your name>` deletes your account and everything the world keeps of you (bag, gear, look, xp, quests, explored map, parcels, linked wallet addresses; tagged animals go wild again), on every server of a cluster. `/deleteaccount` alone says what goes. What you built stays, nobody's.
- The login screen says when a newer Hiili is out, louder when it fixes a security hole. It is one plain download of a small file, the same for everyone, when the game starts; Esc, CREDITS, CHECK FOR UPDATES turns it off.
- Each release gets security fixes for 5 years: `--version` and the CREDITS page say until when. Every download carries SECURITY.txt (how to report a vulnerability, and what the game keeps of you) and a software bill of materials, `sbom.cdx.json`.

### Continuum
- Hiili speaks Continuum (github.com/codecustard/continuum), an open standard for games that load each other's worlds. For now on Walrus testnet only: nothing to sign, nothing to pay.
- Every item and every statue in the world can be published as one Continuum world that other games load and draw: each sculpture as a glTF model and MagicaVoxel voxels, credited to whoever made it, all under CC0-1.0. `/continuum world` says where it is.
- Admins: `/continuum publish` stores it (the server publishes nothing on its own unless `--continuum-update-minutes` is given). `/continuum pond` and `/continuum load` build another game's world here, its places, doors and things, their models carved or voxelized, signs written and ponds deep enough to fish. `/continuum run` fights another game's encounter wave by wave, each creature matched to an animal here, the boss last. `/continuum clear` takes it all down again.

### Pets
- A led pet that fights (a chimera, a griffin, a wolf, a hybrid) goes for an animal or a monster as soon as it comes after you, before its first blow: it went only for one that had struck you, or that you struck. A foe dead, gone or out of reach is let go of, and the next one is fought instead.

### Chat
- Text can be pasted into the chat line with Ctrl+V (Cmd+V) or Shift+Insert. Line breaks and tabs become spaces.

### Server owners
- A new server on a world file starts again: the `parcels.cfg` it wrote on its first start said `binding-change 0.1`, which the server itself refuses (Kaspa refuses outputs under 0.2 KAS), so it stopped at once. It now writes 0.5. A `parcels.cfg` that says 0.1 needs it changed by hand.
- The server says in its log when a newer one is out, at the start and once a day (`--no-update-check` turns it off).
- On Linux the server's files are owner-only. Every program is built with the compiler's and linker's exploit mitigations, and the network message decoders are fuzzed.

## 1.7.1 (30.11.2026)

Network protocol 193, as in 1.7.0: 1.7.0 clients and servers play with 1.7.1 ones. The fix is in the client; the server needs no update.

### Fixes
- A fishing skiff, a sloop and a longship can be crafted again, and the brigantine, galleon and man-of-war: the crafting window never listed the boats and ships these are built round, so they could not be put in the grid. Now the rowing boat (and the sloop, longship, brigantine and galleon) you carry show among the items to pick from.

## 1.7.0 (29.11.2026)

Network protocol 193 (1.6.x is on 192): clients and servers must both be 1.7.0. A server's first start on a world copies its files to `*.before-protocol-193`, to roll back with.

### Christmas
- The first of the world's events: all December by the UTC calendar (from 1 December 00:00 UTC to 1 January), on its own, nothing to set up.
- A little snow lies everywhere and falls now and then, and rain falls as snow. Only the look changes: the ground itself is as it was.
- Elves stand on every village's green, by the spawn and at waystations out in the land between the villages. Talk to one and it points the way (the map's waypoint is put there): to the next elf nearer Santa or, from the nearest, to Santa himself.
- Santa Claus keeps a grotto in every 6 km square of the land, two elves by him, so he is never a long voyage away. The grotto moves every day at midnight UTC.
- Whoever finds him gets the Santa hat, the first of the collectibles (worn in the helmet slot, no protection), and one present from his sack: coins, gems, bars, potions, food, a pearl, a golden carp, a unicorn's horn or a koi of your own. Once every December; with a full bag, come back with room.

### Server owners
- `/christmas on`, `/christmas off` and `/christmas auto` (admins) turn Christmas on or off whatever the calendar says, or back to December; `/christmas santa` goes to today's grotto of your square. The setting is not kept over a restart. A present given outside December does not use up that player's December one.

## 1.6.1 (25.11.2026)

Network protocol 192, as in 1.6.0: 1.6.0 clients and servers play with 1.6.1 ones. The fix is on the server; a 1.6.0 client may show the old recipe's result in its crafting preview, but the server makes the right thing.

### Fixes
- A boat can be crafted again: the fence gate had its recipe and was made instead. A fence gate is now a leaf braced corner to corner: `W W` over ` W ` over `W W`, of one wood.
- A wooden pickaxe can be crafted again: the sign had its recipe. A sign is now a wide board on a post: `WWW` over `WWW` over ` W `, of one wood.

## 1.6.0 (24.11.2026)

Network protocol 192 (1.5.x is on 182): clients and servers must both be 1.6.0. A server's first start on a world copies its files to `*.before-protocol-192`, to roll back with.

### The sea
- About a third of the world is sea: seas 20 to 60 km across between the lands, with islands. A coast has a beach behind a low rise and a shallow shelf, the bed falling to some 30 to 45 m; small islands rise out of the open sea, a volcano at sea is an island, the arctic sea is frozen over, and the spawn stands on a continent of its own.
- Nothing built in the default seed's world goes under: the land round every square a save holds something in (objects, where players last stood, parcels, dug ground) stays as it was. Server owners on another seed: that is kept for the default seed only, so what stands where the sea now comes goes under.

### Boats and ships
- Bigger boats, each built round a rowing boat of its wood: a fishing skiff (fish bite sooner from it, the rarer ones more often), a sloop the wind drives (fastest with the wind across it, never within 30 degrees of it) and a longship whose crew each pull an oar. They take Seafaring 10, 30 and 50 to take out; anyone can sit in one.
- The wind is the same for everyone: it veers round in about an hour and a half, freshens and drops, and blows a gale in a storm.
- Ships to fight in: a brigantine (Seafaring 60), a galleon (80) and a man-of-war (90), with three, five and seven cannons a side. The crew man the cannons and fire cannon shot (iron and coal); the helmsman may leave the wheel for a cannon, the ship holding its course. A hull takes so many shots and sinks, and mends out of the fight with the helmsman's wood.
- A ship has a hold under its deck, down the stairs under the hatch, and a galleon's or a man-of-war's stern castle is a cabin. The ship's chest keeps what is put in it as it sails; sink the ship and its contents float off for anyone to pick up.
- Pieces built on a moored ship (planks, walls, furniture, chests, signs, lanterns...) make it your own: they sail with it and stand on it again when it is moored.
- A flying ship (Crafting and Seafaring 95): a galleon on wings of feathers, lifted by sunstones. Space climbs, Ctrl comes down, it lands on the water or the ground, and E moors it wherever it is, in the air too.
- Boats run into one another instead of passing through. A moored boat is walked about in rather than on a lid over it, and a boat is easier to get into with E. Sharks, whales, octopuses and crocodiles leave those aboard alone.

### Sculpting
- Tools, shapes, sizes, mirroring, undo and a preview, and a tidier chisel panel and window.
- From Sculpting 75 a sculpture can be started straight on the ground, and the chisel does to a standing statue all it does at a sculpting table: Insert fills, End twice carves away, J and K or the window set its behaviours, and P takes it up whole with its blueprint.
- Only whoever put a statue, sculpting table or sign down changes it (a village's are anyone's). A pickaxe still takes it down and E still works it.

### Building
- Two doors side by side in one wall make a double door: E opens or shuts both (fence gates too).
- Ladders (wood) and ropes (wool) are crafted, and both are climbed. A rope hangs 4 m from where it is put.

### Animals
- An animal no longer goes for a player of a higher combat level unprovoked, nor leaves its prey for one. Struck, it still fights back; a raid's beasts and the bosses go for anyone as before.

### Sitting in first person
- In first person you sit as in third: the view faces the seat's way and turns with a spinning statue, and your own body shows below you sitting, walking and riding.

### Loading and the view
- The loading screen builds the whole view before the game starts, and what comes into view as you go shows all at once instead of chunk by chunk.
- No sky shows through the seams between the rings of terrain detail any more.

### Fixes
- Sitting on a low statue or a bench no longer hurts.
- A statue set spinning with E keeps spinning with a chisel near.
- A video recording no longer freezes while the game keeps the graphics card busy (out at sea, with the water filling the screen).

## 1.5.1 (20.11.2026)

Network protocol 182, as in 1.5.0: all of it is on the client, and 1.5.0 clients and servers play with 1.5.1 ones.

### The graphics card does half the work
- In the big town (FOV 120, EXTREME distance, FULL terrain detail, 4096 shadows) a frame cost the graphics card 7.6 ms and now 3.0 ms, the same picture. The processor's part of a frame is about 1.2 ms shorter, and with no limit the town runs at about 295 FPS on a Radeon RX 6600 XT.
- Shadows of what stays put (the ground, the trees, placed pieces) are kept and drawn again only when the sun has moved, the view has moved 8 m or something in them changed; each frame only what moves is drawn over them. The shadow pass costs 0.3 ms instead of 2.7 ms.
- Terrain detail ends where a voxel comes to two pixels: with a wide view the big town draws 6.7 million triangles instead of 10 million. At FOV 60 nothing changes.
- Lanterns light only what they reach, the ground's texture is looked up from the sides only where they show, grass takes its cloud shadows from the clouds' pattern, and solid things are drawn nearest first, so what is hidden behind a wall is not shaded.
- The town's pieces stay in the graphics card's memory between frames, runs of terrain chunks go out in one draw (1,700 draw calls a frame instead of 3,300), and each thing drawn sends half the data it did.

### MAX FPS
- New in the display options: the frame rate holds to the display's refresh rate by default, so the graphics card rests between frames instead of running flat out on frames never shown. It can be set from 30 to 240 or OFF.
- In the background (another window has the focus) the game draws 30 frames a second.

### Fixes
- A stutter every two seconds in the big town while anyone dug or built anywhere: the parcels' walls were all made again (17 ms). Now only a wall the changed ground touches is.
- With the display asleep or the session locked the game no longer crashes in AMD's driver; drawing pauses until there is something to draw on. Minimizing no longer stops the game.
- `--stats` shows each pass's time on the graphics card.

## 1.5.0 (18.11.2026)

Network protocol 182, as in 1.4.0: 1.4.0 clients and servers play with 1.5.0 ones. The wallet, land parcels and market stalls now use Kaspa (KAS) instead of Hoosat (HTN), so buying and selling for coin needs both the client and the server on 1.5.0. The speed in towns is on the client; the smoother crowds take hold when the server is updated.

### Kaspa wallet
- The in-game wallet is a Kaspa wallet: `kaspa:` addresses, Kaspa's transaction and signing hashes, and the coin is KAS everywhere it was HTN. The wallet and the server read the chain through the Kaspa REST API (api.kaspa.org).
- The same wallet file and recovery phrase open the same keys, now as a Kaspa address. HTN still in it stays on the Hoosat chain, where a Hoosat wallet with the same phrase reaches it.
- Sends pay Kaspa's fee (100 sompi per gram of mass, about 0.0025 KAS per input) and keep within Kaspa's limit on small outputs (KIP-9): change too small to send is given to the fee, and a payment too small for Kaspa is refused with the reason.
- SEND answers at once: a lit SENDING bar while it goes, then OK or why not right above it, with a sound. A refused send shows the node's reason. SEND ALL only fills in "all" as the amount; SEND sends it.

### Prices in KAS
- Land parcels are paid to the server's new Kaspa address. Fixed prices are 0.5 KAS per square meter and parcels are rounded to whole KAS; coins follow 0.00002 USD each (10,000 for about 0.20 USD), or 0.001 KAS each fixed.
- A payment must send at least 0.5 KAS back to the payer (Kaspa refuses outputs much under 0.1 KAS), and 200 DAA deep is now about 20 seconds.
- Server owners: `parcels.cfg` keys are renamed (`kas-per-m2`, `min-kas-per-m2`, `max-kas-per-m2`), and the price sources are NonKYC's KAS/USDT and CoinPaprika's Kaspa ticker.

### Big towns on weak machines
- On a two-core laptop with integrated graphics the big town ran at about 10 FPS: at a low render distance it cost as much as at the highest. The squares of placed pieces wholly past the end of the view are no longer drawn (from the air at low settings 30,000 pieces to 7,000), and window panes and other see-through pieces share draws instead of one each.
- The ground is kept in squares like the town, so a chunk built again no longer remakes a town's square, and the town's draws are written once a frame straight where they are drawn from, instead of copied twice on the way.
- Terrain, tree and water meshes share a few big buffers: about 830 binds a frame instead of 2,150, and a dozen memory allocations instead of thousands. Running water far off is rebuilt less often, where its changes cannot be seen.
- The client forgets the pieces of areas left far behind (flying out of town went from 135 back to 180 FPS), lights are gathered from nearby squares, doors at rest are left alone, and closed panels, the HUD and the aim cost less.
- In the big town about 107 FPS became 150 to 170.

### Crowds
- The server takes a player's own step in a crowd when it stands clear of others (a little overlap allowed), so walking among animals and people no longer pulls you back.

### Other
- `--stats` shows the triangles, draws and binds of the colour and shadow passes.
- `hiili-client-linux.sh` builds and runs the Linux client.

## 1.4.0 (17.11.2026)

Network protocol 182, as in 1.3.0: 1.3.0 clients and servers play with 1.4.0 ones. The smoother towns, the names and the roofs are on the client; getting off a mount anywhere, animals on objects and the water fix take hold when the server is updated.

### Big towns stay smooth
- On a town of about 110,000 placed pieces the client ran at 11 to 17 fps, most of it spent walking over every object every frame. Placed pieces are now kept in 32 m squares: each square's pieces are drawn together, a square is redrawn only when something in it changes, and small pieces far off are left out. Collisions, aiming and the systems that went over every plank look only in the squares near them.
- Areas arriving (a join, a teleport, flying over a town) come in over a few frames instead of stopping one, and the client makes an area's ground on several threads. Pieces turned by quarter turns are fitted into the ground much faster.
- Where the ground is still on its way, the far land stands in for it instead of a hole to the sky.
- A town's planks no longer each build a mesh that was made already.

### Off a mount anywhere
- E gets you off wherever you are: on a roof, on top of an object, or in the air (a flying mount no longer has to land first). Off in the air you fall from there, and a winged mount comes down by itself. A disconnect, a death, a teleport or a hard blow still sets you down on the ground below.

### Animals and objects
- Animals stand on the flat tops of placed objects (floors, roofs, crates) no higher than a step, and a pet let go in the air comes down onto a roof instead of through it.
- An animal that was already a little inside one object could walk through every object; now it may only get out of the one it is in. A fast animal no longer slips through a thin wall.

### Roofs
- Roof gables carry the plank lines of the walls, untinted.
- A roof board turned upside down (the half that fills a gable square under an upper course) has its grain running the same way as the boards beside it.

### Names readable from afar
- Past 7 m from the camera, animal labels and player names grow with the distance, up to 3.2 times their size. Zoomed out in third person, animal labels show as much further off as the camera pulled back.

### Water
- Water no longer climbs into the sky. A hollow under a cap of ground, with its water standing over the cap's top, took in every pour on the cap and rose into a column of water 120 m tall on the live server. Water under ground and water on top now stay apart, and water standing over its roof is pushed out onto the ground above, which mends saved worlds when the server starts.
- Water more than 16 m deep finds its ways out.

## 1.3.0 (16.11.2026)

Network protocol 182: old clients cannot connect to a new server, nor new clients to an old one. Water changes now carry each column's layers, which an old client would misread. Region files are written as TFREGN11; TFREGN10 files still load.

### Water runs in layers
- A column holds up to four bodies of water, each on its own floor, so water in a cave and a pond on the land over it can both be there (1.2.0 only drew them both; the simulation could hold one depth).
- Water no longer sticks where a cave column already had water lower down: it lands on the ledge as a body of its own. It no longer vanishes when ground inside it lifted the floor it was worked out from (each layer keeps its floor), and a pool that ran dry no longer stays drawn in its chunk.
- Each side of a column has up to two ways out (the lowest and the highest opening). A space in a column is one with no solid voxel between its floors.
- Water meets lava at its own floor: cave water on lava now boils.
- The mesh is drawn in sheets of joined layers, each body once. A thin sheet runs over the gentle lip of a dug slope, and any water spilling over a brink hangs a fall, so a pool and its waterfall meet.
- `hiili_waterstuck` checks stuck water, seams, mesh coverage and the wire round trip; `hiili_waterview` draws ground and water as a picture with no window.

## 1.2.0 (16.11.2026)

Network protocol 181, as in 1.1.x: 1.1.x clients and servers play with 1.2.0 ones. Most of it is on the client; the animals that fight, the far view's edits and the faster load take hold when the server is updated (an older server just answers no far edits, and an older client never asks).

### The far view shows what players changed
- The far land was made from the seed alone, so a hill dug away or a town built past the drawn terrain was not there. Now the client asks the server for each 512 m square (`FarEditsRequest`, `FarEdits` in `Net/faredits.hpp`; answered only when the square has changed) and draws the ground's height changes (on an 8 m grid, changes under 30 cm left out) and one box for each 8 m square of built pieces, coloured by the wood of its biggest piece. No protocol change: an older server ignores the ask.
- Near far squares wait up to 3 s for the server's answer, so the seed's untouched ground does not show first and then change. The drawn terrain likewise holds a chunk until its area has been synced (up to 8 s).
- Not yet seen in a client window: how the boxes and the changed ground look, and where the boxes meet the real objects between the edge of the drawn terrain and 384 m. Trees under changed ground are left out, and a village's flattened ground shows only inside areas that were edited. `hiili_farprobe` checks the answers on a real server.

### Faster world load
- A world with 60,000 placed objects loads in 1.6 s instead of 13.5 s, and the busiest area's objects are taken away in 44 ms instead of 1.2 s. The object checker no longer sorts a whole 16 m cell, a capped voxel is kept in a sorted list instead of its own map node, and the list of objects is packed only when an eighth of it is holes.

### Water and ponds
- Water poured into a hole you dug no longer shows dark slits between it and the wall. The pit's part-filled walls were taken for dry ground far lower than the water and the pool's corners were let down them; a dry column beside higher water that cannot spill into it now gets that water's level, and the edge never goes under the ground it is let down to. Water lying under a ledge of part-filled voxels is drawn too, and water of a flooded cave under dry ground is drawn twice, the pond's surface over it and the cave's below. Poured water no longer waves unless it meets a lake.
- A koi can be put into poured water (a pond), and let go within 1.5 m of deep water.
- Water enters a land parcel where its ground is dug 0.3 m down.
- Known: a column still holds one depth of water, so water in a cave and a pond on the land over it do not stack in the simulation; only the drawing was mended.

### Tagged animals fight for you
- A grown tagged animal of a kind that fights (a griffin, a wolf, a cow, any beast that is not skittish) fights for the player it follows (/follow), as only hybrids did: a plain griffin just ran along. Its blow is its kind's own, grown by its level as a monster's is. A chicken or a sheep still keeps out of it.
- They go for the animal you strike too, not only for one that struck you (within 25 m of you, for 8 s after the last blow), and stay on it until it is dead instead of turning to whichever struck you last. Striking another one sends them to that one.
- As before the foe strikes back at them, so one can die fighting. Server only (`Flock::defend`, `Flock::struckByPlayer`); `hiili_defendprobe` checks it.

### Tagged animals on the map
- The world map (M) shows your tagged animals: a light blue dot each with its name over it, and with the pointer on one its kind and how far it is. A mount lost by logging out in the air, or an animal left somewhere, can be found again (click by it for a waypoint). The koi are not shown, nor the animal you are riding.
- The map asks the server while it is open (`MapPetsRequest`, `MapPets` in `Net/mapprotocol.hpp`, answered by `Server::handleMapPets` from the world's list of tagged animals, at most 5 seconds old). No protocol change: an older server ignores the ask and its map shows no animals; an older client never asks. `tools/petmapprobe.cpp` checks it on a real server.

### The land from afar
- The ground no longer ends in fog at the edge of the drawn terrain: past it the land goes on out to 4.5 km, drawn from the world's seed (`Client/fargroundview`, `Terrain::buildFarGroundMesh`) in squares of 512 m, 8 m to a cell within 1.4 km and 32 m beyond. It has the ground's own colours (grass by its biome, rock, sand, snow, ash), forests darker, lakes and the sea flat and blue, lava glowing; the clouds' and the sky islands' shadows lie on it, it is hazed by its distance and goes into the haze where it ends. Within 1.4 km its natural trees stand on it as plain crowns in their kinds' colours (a cone for a pine, a double cone for the others: `Trees::generatedIn`); further off a forest is darker ground. On the land past the view a fog thickens with its distance from the edge of the view. It is the ground as generated: nothing dug or built, no villages, no tree felled or planted.
- Options, graphics: FAR VIEW, on by default. Off, the terrain ends in the fog at the edge of its view as before, and nothing of the far land is made or drawn: for a slow computer.
- At the edge of the view the drawn terrain and all on it are dithered out and the far land in, instead of fading into the fog's colour. In a cave the fog is as it was.
- Everything past 700 m is drawn squeezed in under the sky (as the sky islands' far meshes were), so the ground under a camera high up and the far land keep their order; the ground more than 900 m under a griffin is drawn now.
- From more than a kilometer up, where the terrain's view does not reach the ground, the far land is drawn under the camera too.

## 1.1.3 (15.11.2026)

Network protocol 181, as in 1.1.0: a 1.1.0 client plays on a 1.1.3 server and a 1.1.3 client on a 1.1.0 server. Fixes and speed on the client; the one change to the animals takes hold when the server is updated.

### Fixes
- The view no longer ripples in a griffin's sprint. The widening of the view by speed measured the speed from the position as the server sent it, which jumps between snapshots; it is measured from the interpolated position now.
- An animal running to its prey faces the way it runs. The limit on how fast a fighting animal turns (110 degrees a second) held all through the fight, so it ran to its prey sideways. Now it holds only once the animal is at its prey (its strike distance plus its back-off and a meter), where it keeps facing the prey whichever way it steps; further off it turns at once to the way it runs.

### Speed
- The clouds' pattern is looked up in textures instead of being worked out from noise at every pixel (`Renderer/cloudfield`), a pixel looks only at the sky islands that can reach it, and still water works out no streaks: by a lake at the farthest view the frame went from 7.0 to 5.2 ms (142 to 180 fps on a 180 Hz screen).
- The shadow pass draws only the part of the shadow map that the camera's view can look up, and lit things of a material are drawn nearest first, so the ground behind a hill is not shaded: by a lake at the farthest view 193 to about 208 fps with no cap, and a steady 180 on a 180 Hz screen while walking.

## 1.1.0 (14.11.2026)

Network protocol 181: old clients cannot connect to a new server, nor new clients to an old one. Every client makes the ground itself from the seed, and an old one has no sky islands (or, built on 9.11 with protocols 177 and 178, other ones): it would not see them as they are and would fall through them. An old one also knows no Majestic Owl, no owl and no koi, new kinds of animal, and would throw away every snapshot one is in. Worlds saved before load as they are (nothing can have been built where the islands are: no one could fly that high).

### Koi
- A koi is a new catch of the rod (rare, any water, any hour: `Fishing::Koi`, loot `Terrain::KoiLoot`): white with orange and red patches. Hold it on the hotbar and click on water at least 35 cm deep within 16 m (a lake, a river or a pond you made with a bucket) to put it back in: it becomes a tagged pet (`Net::Species::Koi`, `Server::releaseKoi`) that swims about just under the top of the water, its back at it, where everyone sees it. Nothing hurts it, the world file keeps it over a restart, and it takes no tag, does not breed and does not count against the 30 animals one may tag (up to 40 koi each).
- Not yet tried in a client (only built): the look of the koi in the water, and the click to let one go.

### Sky islands
- Sky islands float high over the land, part of the generated world like the hills: about one in five squares of 512 m has one, wholly inside it, 24 to 96 m across the middle (the small ones more often) and its edge wobbling from three quarters to five quarters of that. The rim is 40 to 440 m higher than it must be: its lowest point always more than 260 m over the highest ground within 200 m of it (checked every 4 m round the nearest islands: 350 to 670 m clear), so rims are 350 to 1300 m up, and its top stays under the clouds (2.1 km; an island that would not is left out). Integer maths from the seed like the rest of the ground (`Terrain::SkyIsland`, `skyIslandsOfCell`, `skyIslandsNear`), so nothing is sent but the edits.
- Five kinds of top (`Terrain::SkyKind`): a meadow (grassy hills and a dome over the middle, three in ten), a forest (trees close together, a fifth), a crag (bare rock in ridges with pinnacles up to 12 m, soil and pines only in its hollows, its rock richer still in ores), a mesa (flat, with a sharp rim) and a snowy peak (a high dome coming to a point, under snow, with pines and giant cedars; most of the islands over the cold north are these). And three kinds of underside (`SkyUnder`): a cone narrowing to a craggy, lumpy point (more than half), a slab (flat under, with cliffs round it and more spikes hanging), or a spire hanging two to three times the island's radius down. Every one has spikes of rock up to 15 m long hanging from it (a slab's up to 22 m).
- About a third of the islands have two to five islets round them: 7 to 18 m across, 10 to 70 m off its edge, from 30 m under its rim to 70 m over it (never nearer the ground than an island may be), of its kind (a mesa's are meadows), with a cone or a spire under them. They are islands of their own to everything (voxels, trees, far meshes, shadows) but have no nest or chest.
- Their rock is rich in the deep ores, nearer the top than in the ground (astralite from 6 m in, more than twice as often as at 35 m down there; tungstenite, mithril, gold, silver and coal; a crag's half as often again), and holds no lava. An island holds itself up as the land's ground does: digging into one brings down only what is cut loose.
- Their own trees, a few meters in from the edge and off the nest and the chest, on gentle slopes: one in three of the 8 m cells over a meadow's soil has one (seven in ten of a forest's, a fifth of a mesa's); aetherwood one in 25 and yews one in 14, else oak, birch, cherry, maple and pine (a forest's more aetherwood and yews, and mahogany; a crag's pines and yews; a snowy peak's, and any where it is cold, pines and giant cedars). A felled one grows back on the island.
- Seen from afar: each island within 5 km has a far mesh made from its shape (grass, bare rock or snow on its top as its voxels have, rock under it, its trees as cones), drawn nearer than the sky when it is far off (its distance squeezed past 700 m, as a bolt of lightning's) and left out where the island's own voxels are drawn, so it hands over as you come close. Its ground is hazed by its distance, not cut off by the fog at the edge of the drawn terrain.
- They block the light: their shadows (cast from the rim, their edges as wobbly as the islands') fall on the land and on other islands as the sun or the moon moves, under one the sky's own light is dimmer, and no rain falls under one.
- On each: a griffins' nest, three griffins circling over it at the island's height (off its edge too) while a player is within 140 m of it (counted round the nest: counted round a player 90 to 140 m off, they were never enough and thirty and more came), and a chest of good loot put on its top when a player first comes up: four to six rolls favouring the better kinds, and a solo dungeon's sure prize.
- The ground of the land under an island is the land's for everything that lives or lies on it (animals, lakes, fishing, boats, grass and flowers), and a lake under one keeps its water. Water poured on an island, and farming on one, are not tried yet.
- `hiili_skyprobe` checks them with no window: how many there are and how high, how many of each kind, that the islets keep apart and off the ground and every kind's spans stay inside its bounds, that one's voxels, ground heights, meshed chunks, trees and ores agree with its shape, that a lake under one keeps its bed, how long a tile under one takes (about 0.45 ms against 0.31 ms of plain land), and pictures of its voxels cut through and of its far mesh (`--kind K` picks the nearest of a kind, K = kind × 3 + underside). `--server HOST PORT NAME PASSWORD` checks on a real server that a griffin climbs past 300 m, that the nearest island's chest is put on its top with loot in it, that griffins come round its nest, and that no more than its three come to someone hovering 115 m off it.

### The sky raid: the Majestic Owl
- The second boss, level 2000 (Krikkenkakkelkookel is 1000): the Majestic Owl, a great horned owl of gold and bronze, 4.6 m to the tips of its ear tufts and 13 m across its wings, with a rusty facial disc ringed in black, glowing amber eyes under scowling brows, a white bib, a hooked beak and black talons on yellow toes. It roosts on about one island in twelve (the meadows, forests and mesas of 56 m and more, three in ten of them: `Terrain::SkyIsland::roost`), asleep in the middle of a round clearing out to half the island's radius (28 to 48 m), its arena (`Terrain::skyArena`): no trees grow there, and the nest and the chest stand out past it. It comes when someone is within 120 m of the roost and up near it, and wakes with a hoot when someone steps into the arena.
- It fights by the first boss's moves, each with a wind-up to see coming, as an owl would (`Game/owl.cpp`): it rises on its wings over its prey, then swoops down at it in a straight line talons first, striking all in its way, and comes down on the ground after it (grounded: every blow lands half again as hard for a moment, longer when it swooped to the arena's edge); it puffs up, then screeches, hurting and pushing back everyone within 10 m whichever way they stand; it raises its talons and rakes all round; it raises its wings and beats them once, blowing away everyone in front (toward the island's edge); its head turns right round and its eyes burn, hurting whoever looks at it; behind it, its wing flicks. Under half its health it is enraged, quicker, and soars up 16 m over the arena to crash down where its prey stood. At two thirds and one third of its health it screeches for griffins, one more than the players in the arena up to four. Nobody left in the arena: back to its perch, healing, and asleep again.
- How hard: its toughness is in its health, about 98,000 hit points (the first boss has about 12,800). Blows are aimed at it as at level 250, not 2000 (`Net::defenceLevel`): at its own level a maxed player's blows landed a twentieth of themselves (a Meteor 10 to 20), and now about 0.42 (a starforged sword with the fighting potions about 220 a blow, on a probe 217 on average and 315 at the most), so a maxed player's blade never off it takes about four minutes, twice the first boss. Its feathers take a quarter off an arrow, not off a spell. Its blows land 18 % harder for its level, taken down so its hardest is as hard as the first boss's. As with the first boss, each blow counts less the more players are in the arena.
- Slain, it falls to the ground and lies for five minutes; everyone who comes takes a share of it once (F): golden feathers by the armful, astralite bars, uncut gems, elixirs, 3,500 to 5,500 coins, and oftener than the first boss's the best arms there are (starforged two times in five, stormstalker or starfall three in ten, the Krikken talon bow 15 % against 12 %). Everyone who fought it gets the sky raid's reward, waiting for them in the owl's raid chest (E: only taking out), put at its arena's edge on the side away from the nest when it first falls and found again after (into the bag if none fits there). The reward is the best there is (`ChestLoot::owlPrize`), none of the chests' common run: always a piece of the best gear (starforged arms or armour, stormstalker or starfall armour, a third each), 5 to 9 astralite bars, 2 to 4 cut obsidian or sunstone, two of the elixir of life, Warlord's draught, super healing and super battle brew (3 to 5 each), 10 to 16 of the meats that heal the most (dread steak, worldspine fillet, Behemoroth marrow, Thundertusk steak), 60 to 120 diamond, obsidian or sunstone arrows and 6,000 to 10,000 coins; and by chance a second piece of the best gear (35 %), a gold ring or necklace set with amethyst, obsidian or sunstone (25 %), the obsidian or sunstone staff (20 %), the wyrmbone bow (15 %) and the Krikken talon bow (10 %). It comes back half an hour after.
- On the client: its own model on a skeleton (`Client/owllook.hpp`, `Client/owlview.cpp`, textures from `tools/generate_owl_textures.py`), its wings folding against its flanks and spreading in two parts, its feathers puffing up, its eyes lighting the air round it (brighter as it stares). It hoots and screeches (two new sounds, `Sfx::Hoot` and `Sfx::Screech`), and the boss bar names it and says what each wind-up asks: DODGE ASIDE, GET AWAY, BACK OFF, MIND THE EDGE, LOOK AWAY, MOVE, GROUNDED: STRIKE.
- Admins: `/tp owl [max radius]` onto the nearest roost, just outside the arena; `/bosshp <percent>` sets the nearest boss's health (either boss), to try a fight's later stages and its end.
- Hit splats on a big body (the bosses, a whale) are drawn toward the camera by its girth: at its middle the owl's body hid them.
- `hiili_beastsheet OUT.png --owl [FROM COUNT]` draws it in its moves with no window. `hiili_skyprobe` checks that about one island in twelve is a roost, that no tree, nest or chest is in an arena and that every arena lies on its island's top; with `--server` it goes to the owl with `/tp owl`, finds it asleep, steps into the arena, sees it wake and fight (a maxed player in starforged armour went from 255 to about 104 to 139 of its health in 25 s, three runs), measures what a starforged sword lands on it in 12 s, and brings it down to a sliver with `/bosshp` and finishes it with a sword: the chat says who slew it, its raid chest stands at the arena's edge, and opened it holds seven kinds or more with a piece of the best gear (one run: 3 obsidian, 7 astralite bars, 5 super healing, 3 super battle brew, the Krikken talon bow, 8,374 coins, 12 worldspine fillets, 110 diamond arrows, stormstalker boots and a starfall robe top). Not seen in a client window: the owl's model, its animations and its sounds in the game.

### Owls
- Owls, the third bird after the crow and the eagle (`Net::Species::Owl`): tawny owls half a meter tall, in the Majestic Owl's colours (a round head with a rusty facial disc, amber eyes and little ear tufts, a pale barred breast, barred wings and tail, feathered legs). Only at night: one comes now and then, alone, and glides low and slow over the land in small circles, its wings beating slowly and hardly heard; often it comes down onto a branch of a grown tree near (where the bare trunk ends, half a meter out from it, about 3 to 5 m up), and as day comes it settles on one and sits it out there (a crow or an eagle sits out the night on the ground). Walk within 10 m and it goes up. It hoots now and then (the Majestic Owl's hoot, higher), and shrieks when hit. As the other birds, it is reached in the air only by an arrow; shot, it drops off its branch. It gives 2 to 4 feathers, and seldom a little meat.
- `hiili_skyprobe` runs the flock in woods near the spawn: at night an owl comes, flies and perches in a tree (4.9 m up), by day none is in the air (the one about sits on its branch), and walked up to it goes up. `hiili_beastsheet OUT.png --birds` draws the crow, the eagle and the owl sitting.

### Teleports
- Admins: `/tp village` goes into the village nearest where you stand (`/town` is still the one nearest the spawn), `/tp solo-raid1` and `/tp raid1` to the entrance of the nearest solo dungeon and of the nearest group raid (`/tp krikken` still goes into its lair), and `/tp raid2` onto the nearest roost of the Majestic Owl (as `/tp owl`). Each takes a max radius after it, and `/help` lists them.
- The teleports to something on the land (the village spell and the map-point spell, `/town`, `/unicorn`, `/tp` to a volcano, a wanderer, a unicorn glade, a village or a dungeon) find the land's ground from 60 m over the generated ground: from the top of the world, as before, one under a sky island would have put you on the island. `/tp x z` still takes the topmost ground there.
- `hiili_skyprobe --server` tries all four from over the spawn: each says where it went, and the first three put you on the land, `/tp raid2` up on a roost.

### Flying
- A flying mount climbs as high as its rider likes: the 250 m over the ground below is gone, and only the top of the world (about 6075 m) stops it. At 6 m/s that is about 17 minutes from the lakes. No protocol change: an old client stops climbing at 250 m and the server sets it right, and a new client on an old server is held at 250 m.

### Pets
- A led animal (a hybrid too) keeps up with its player, and a young one with its mother: it goes as fast as the one it follows, a little faster while behind. It trotted at most 1.4 to 2.5 times its own walk (a chicken about 2 m/s, against a player's 4 walking and 6.4 sprinting), fell further behind every second and, 60 m back, stopped following. No protocol change.

### Water
- The lake's sheet no longer leaves dry pits at the waterline. The flats the generator lays at the lakes' level stand at it to the millimeter, their ground (from a voxel's fill) comes out a hair under it, and the sheet was not laid over them (`Field::lakeSheetOver` took them for a bank dug under the level): wherever the ground as drawn dipped a centimeter or two under the level there, a dry pit in the water. Now the shore is anything within a centimeter of the level and up to the reach over it, round the corner from the lake's water too (the ground as drawn at a corner is about the middle of the four columns round it, and one of them deep pulls it under).
- Under the coarse ground of the far rings of detail (1 and 2 m cells from 80 m out) the sheet is laid a meter up the shore and does not fade out at the waterline. That ground is the hills averaged over its cells, tens of centimeters off the fine ground on a shore, and the fade was laid by the fine ground: the water was faded out where the coarse ground dipped under the level (dry pits in the far water) and stopped short of where it came out, in teeth along every far shore. Cut by the coarse ground alone, a far shore is one line, wherever that ground meets the level. The sheet is built again as the rings move over a column (`TreeColumn::lakeStep`).
- Poured water running down a slope: each column's quad is split along the diagonal whose ends are nearer in height. Split the other way (always the same diagonal), a stream crossing the grid stood up in a ridge or sank in a trough at every quad, teeth all the way down.
- `hiili_waterprobe --shore N` also lays the coarse ground of the far rings over the shore and says how far off the fine ground it lies along the waterline and how many points of it would dip under the level with no sheet over them at the near reach and at the far one.
- Waterfalls start at the brink. Water pouring off an edge is thin there (it leaves as fast as it comes: 0.6 to 1.7 cm at the mouth of a cave 20 m deep), under the 2 cm a fall was drawn from, so none was: a stream ran to the brink and stopped, a pool lay far down, and nothing between. Now a fall hangs from water of any depth that falls onto water landed under it; a film left on a ledge over a dry drop still hangs none.
- A lake runs into a channel dug out of it where a cave lies under its edge. A lake column with an open space within 12 m under its bed was taken for ground up to its level, so the channel beside it stayed dry; now over its bed it is the lake's, and the lake pours in (and drains into the cave if the channel reaches it).
- `hiili_waterprobe --fall` pours at the nearest edge (a cave's mouth too) and `--lakefall [--ledge K]` cuts a channel out of the nearest lake, and both print every `--look` steps, while the water still runs, the water at the brink and the fall hung there, its top and its foot. `--survey N` prints the ground and the lakes round the point.

### Lava
- Lava runs. It is drawn as a melt that moves: the whole surface creeps downhill along the ground it lies on (faster the steeper, a slow drift on a level pool), with plates of dark crust riding on it, broken up the more it runs, the melt glowing between them from dull red to orange and white hot in the cracks along their edges, its heat wandering and pulsing, and now and then a bubble swelling bright and bursting; the sun or the moon glints on the glassy melt. None of the ground's texture is on it (it had sand's grains, lit by the day: it looked like red sand), and it blends out over the edge of a pool.
- It lights its surroundings: a chunk with a pool's worth of lava in it puts an orange light in the middle of its lava, 0.6 m over it, reaching as far as the lava spreads and 3.5 m past (4 to 16 m), flickering as a torch does (`TerrainView::submit`, the chunk's `GameObject::lightRadius`), so a cave with lava in it glows and the ground round a pool is lit at night.
- Poured, it oozes. It came to rest at about 9 degrees (`LavaReposeUnits` 40) and moved as soil does, half the difference to the lowest neighbour a pass, so a bucket of it was a cone of sand in a second. It rests at about 3 degrees now (14 units) and a column sheds no more than an eighth of its excess and 4 units a pass (`LavaOozeUnits`), 20 passes a second: a bucket spreads over a few seconds into a low pool twice as wide, seen creeping. Lava lying in the generated gullies and pockets is not touched until something is dug near it.
- Lava creeps, down a hill too: the front of a flow comes on half a meter a second. Lava that moved into a column went to the back of the pass's queue and was moved on again in the same pass, as far as the pass's budget of 128 columns reached, so a thin stream of it ran down a slope tens of meters a tick, 20 m and more while a few buckets were still being poured. Now lava moves at most a column a pass, and lava come onto bare ground waits there a second (`LavaFrontPasses`) before it runs on (`Field::holdLava`). The melt as drawn moves slowly too: 1 to 16 cm a second downhill (it was 3 to 48, like running water), its heat churning and pulsing and its bubbles coming up at about half the speed they did.
- `hiili_lavaprobe` pours buckets of lava with no window (all at once with `--at-once`), runs the slumping as the server does until it rests and prints how long it ran and how far and how deep it spread, checks that none of it was lost and that its edge is no steeper than its repose, builds the chunk meshes at the three steps of detail and checks that its vertices are marked for the shader and where the chunk's light goes. Not seen in a client window: the melt, its motion and its light in the game.

### Icon
- The game has an icon: a glossy lump of coal with embers in its cracks. `Hiili.exe` shows it in Explorer, and its window and the taskbar show it too. The Linux package's icon is the same coal now, and a Discord server icon is made with it (`packaging/discord/`). `tools/generate_icon.py` makes them all.

## 1.0.0 (8.11.2026)

The first full release.

Network protocol 176: old clients cannot connect to a new server, nor new clients to an old one. The first steps are a new kind of quest, and an old client throws away the whole quest list when it meets a kind it does not know. Worlds saved before load as they are.

### Linux package
- `package-linux-client.sh` makes the Linux client package as `package-windows-client.ps1` makes the Windows one: `dist/Hiili-<version>-linux-x86_64.tar.gz` with the game, its shaders, textures, models, the third-party notices and a README, and an AppImage too when `appimagetool` is found. The game is built with libstdc++ inside it and brings its own `libglfw.so.3`; from the system it needs glibc (the version it was built against or newer, named in the README), the Vulkan loader with a driver, and X11 or Wayland.
- Players start `Hiili`, a launcher that checks first: an x86_64 computer, a new enough glibc, the libraries the game needs, above all the Vulkan loader. It says what is missing and what to install for the graphics card on the distribution (Debian and Ubuntu, Fedora, Arch, openSUSE; others in general words), in a window when started from the menu (zenity, kdialog or xmessage). Without a terminal what the game prints goes to `hiili-log.txt`, and if the game stops with an error its last lines are shown. `./Hiili --install-desktop` adds Hiili to the application menu with its new icon.
- The game's own Vulkan check now works on Linux too: no driver, or none that can draw to a window, is said on the terminal and through the launcher, before the window opens. The game exits with 3 then (on Windows too).
- From an unpacked folder the game keeps its files there, as on Windows; from the AppImage, or a folder it cannot write to, in `~/.local/share/Hiili`.

### First steps
- A new player's first login puts First steps in the quest list (O), tracked: nine steps, one at a time. Each pays xp and puts in the bag what the next one needs:
  1. Fell a tree (6 oak wood)
  2. Make a crafting table and put it down (3 stone and 2 oak wood)
  3. Make a stone pickaxe at the table (4 torches)
  4. Dig down and mine 3 copper or tin ore (2 coal and a copper ore: with what was mined, a copper ingot or a bronze bar)
  5. Smelt an ingot or a bar (a campfire and 3 raw chicken)
  6. Cook food on the campfire (a feather, 2 leather and 3 oak wood)
  7. Put down a bed and lie in it: your respawn point
  8. Follow the waypoint to the nearest wanderer and take a quest (the waypoint walks with them; the spawn's own wanderer counts)
  9. Find a village (the waypoint is on the nearest one)
- Each step is said in the chat when it comes and at every login, with how it is done in your own keys; the quest list shows its reward and the how under it. The first seven steps have no place, so no waypoint and no mark on the map. A step done already (a crafting table of your own, a stone pickaxe, a bed lain in) passes at once.
- X twice on it in the quest list skips the whole chain for good. An account that already has levels (any skill but Hitpoints above 1) is never given it. Saved as `firststeps <name>` in the world file, and it goes with the player across a cluster.
- The planter box is now made W W / W W / WWW. It had the crafting table's shape, so six wood of one kind made a planter box: a new player with one kind of wood could not make their first table.
- `hiili_firststepsprobe` plays the whole chain on a real server as a new account, checks every reward, and checks skipping; `--levelled` checks an old account with levels is given none.

### Hints
- One-time hints, each said once to an account, when the player first meets what it is about:
  - the first night: wolves are out, nothing that hunts comes up in the light of a torch or a fire, and no animal goes for you on a land parcel
  - the first animal that hunts you (a wolf at night, a jackal, a crocodile, ...; not a cow you struck): how to strike back and raise the shield, and that it gives up when you get far enough away
  - the first deep water: the jump key swims up, and the breath bar
  - the first lava a few meters away (looked for once a second in a few spots up to 5 m round the feet), or underfoot: it burns you to death in seconds
  - "Outside land parcels other players can attack you": the first time you step off a parcel, or, for a player who has never stood on one (most new players, who start anywhere in the world), the first time another player comes within 40 m with both of you outside the parcels
- A hint is a chat line from Hint, and its first sentence shows over the hotbar too. Keys are named as you bound them. None come in the first 8 seconds after a login, and at most one every 15 seconds, except lava and a hunting animal, which come at once.
- Saved as `hints <bits> <name>` in the world file, and they go with the player across a cluster. An account that has levels already at its first login since the first steps came gets only the parcel hint.
- `hiili_hintsprobe` meets each of them on a real server as new accounts, logs in again, steps off a parcel, and steps into lava.

### Updates
- A server says what it runs (its protocol and build, "1.0.0") the moment a client connects, before its key. A client of another protocol leaves at once, before it sends the password, and says who has to update. If the client is the older one, the login screen says "This Hiili is out of date" and, in the Terms link's place, CLICK HERE TO DOWNLOAD HIILI 1.0.1, which opens the download page (`Net::DownloadUrl`, https://tomulo.itch.io/hiili/). If the server is the older one, it says so: "The server runs an older Hiili 0.44.0 and has to be updated". `--connect` prints the same with the address of the page.
- A server from before says nothing of its version, and its refusal now reads "the server runs another version of Hiili". A client from before skips the new message and logs in as always, so no protocol bump. The message reads the same in every version from now on: anything new goes at its end.
- It downloads nothing by itself. A real updater that fetches and swaps the files comes after 1.0.
- `hiili_logintest` checks that the server says its version before its key, and has a pretend server of a newer and of an older protocol check that the client leaves at once, says the right one, and sends no password.

### New-player protection
- No other player can hurt a player below combat level 10. Melee, arrows, spells and their burning all count. The striker is told "<name> is new here" (at most every 10 seconds) and the blow does nothing. Combat level is worked out the OSRS way without Prayer, so a new player is 3. It shows in the skills panel (K), in its title and as a row of its own over the combat skills.
- The protection also ends at total level 200, so a player who only gathers and never fights is not kept safe forever.
- Striking a player who is not protected, outside the parcels, ends your own protection for good, and you are told so. Striking another protected player does not. Saved on the account (a bit of its `hints` line), so it lasts through relogs and goes across a cluster.
- Reaching combat level 10 or total level 200 is told as a hint. A protected player's parcel hint says when other players can start to attack them.
- The protected player's own server decides it. A blow from another server of the cluster at a protected player does nothing, but the striker is not told why, and a protected striker gives up its protection even then.
- Every other player's combat level shows by their name, as an animal's does: "Ann  Lv 12". The server sends it when the player comes into view and whenever it changes, and the servers of a cluster pass it to each other. A client from before skips it and shows the name alone; a server from before sends none, so the name shows alone. No protocol bump.
- `hiili_protectprobe` has new accounts strike each other and an admin on a real server, gives one up by attacking, logs it in again, and raises two past the levels. It also checks the combat levels the others are told.
- `hiili_clustertest` checks that bob is told alice's combat level from the other server. A cross-server punch at a new bob does nothing now, so on new worlds bob punches alice instead, who gave up her protection striking him.

### Controls
- Key rebinding: CONTROLS in the menu (Esc) lists every action (moving, the camera, the hands, building, the chisel, fighting, the windows, boards and stalls, the hotbar) with two keys each. Click a key and press the new one, a key or a mouse button; Esc leaves it as it was, a right click empties it, RESET TO DEFAULTS puts every key back. A key two actions share turns red and the page says which (the defaults share only where they are used apart, as T pitches a piece and pins a note at a board).
- Saved at once to `hiili-keys.txt` (one line per action: `interact E -`), read when the game starts.
- Every hint names the key as it is bound: the HUD's hint line (chisel, staff, bow, sword skills, piles), tooltips, the inventory, chest, trade, board, stall, quest, skills and spell book panels, the map, the messages, the skill guide, and the server's own lines (they name the default in brackets, `[F]`, and the client puts the player's key there). Keys are named as on the keyboard's layout.

### Moderation
- `/mute <player> [minutes] [reason]` for admins (no minutes: until `/unmute`), `/unmute` and `/mutes`. The mute is saved on the account like a ban, so it lasts through relogs and restarts; the muted player is told for how long and why, and again when they try to chat.
- Report a player: with the chat line open, click a player or a line they said, choose REPORT and a reason (chat, griefing, cheating, name, other). The server writes it to `reports.txt` with the reported player's last lines and where they were, and tells the admins online; `/reports` reads them in the game. A player can report once a minute, 6 times an hour, and the same player once in 10 minutes.
- Chat filter on the server: an editable word list (`chatfilter.txt`, read again when saved, `/filter` in the game) that sees through capitals, stand-ins for letters (4, @, 1, !, $ ...), repeated letters and spacing. Masking with *** or blocking the line is a setting in the file. New account names get the same check. Server options `--chat-filter PATH` and `--reports PATH`.

### Friends and private messages
- A friends list: FRIENDS in the menu (Esc) lists your friends, online ones first and in violet, with a field to add one by name. A friend needs no accepting (they are told who added them). Click a friend for SEND MESSAGE (the chat line opens with `/msg name `), REMOVE FRIEND and BLOCK. `/friend add|remove <player>` and `/friends` in the chat do the same.
- Private messages: `/msg <player> <text>` (also `/w`, `/tell`) reaches the player anywhere in the world, on any server of a cluster; `/r <text>` answers the last one who messaged you. They are violet in the chat, and go through the mute and the chat filter like any line.
- Blocking: `/block <player>`, `/unblock`, `/blocked`, or BLOCK in the menu (the BLOCKED page lists and unblocks them). A blocked player's private messages, chat and friend requests do not reach you, and you are offline to them.
- The lists are kept on the account (`friend=` and `blocked=` in `accounts.txt`, up to 200 each), so they last and work on every server of a cluster. The servers of a cluster must be updated together (cluster version 7).

### Game
- A wild griffin leaves players on the ground alone. It dives only at one more than 1.75 m over the terrain (or the water on it), however they got up there: on a flying mount, on a tower, on a ledge of placed pieces (higher than a jump goes, so standing 2 m up counts). It gives up the chase when they come down. One that is struck still turns on whoever struck it, on the ground too, and that is how to get one close enough to ride from the ground. Only the server changes.
- Armour no longer wears out or breaks. Hits still take their share off as before, and the armour slots show no number under a piece. Taking a piece apart gives back all of it. Saved armour loads as it was, and the wear that was on a piece is forgotten. Shields still wear down and break.
- The chat lines are drawn under every window and panel: the quest list, the skills, the spell book, notice boards, a trader's trades and the report panel no longer have chat written over them. The chat looks the same and is where it was.
- Roll, leap and slide. Left Alt rolls the way the movement keys say (straight ahead with none): about 4 m in under half a second, low enough to pass under a 1.5 m gap. Ctrl + Space with a movement key held is a leap: a long, low dive of about 5.5 m (with no movement key it is still a crouched jump). Ctrl in a sprint is a slide: feet first and slowing, about 4.7 m, low enough for the same 1.5 m gap, and Space in its first moment springs out of it into a leap. One of the three in about 2 seconds, not in deep water, not riding, and a press in the air waits a moment for the ground. Swiftness and a chill change them as they do walking. Both are predicted and checked by the server like walking.

### Server
- Fix: when a crowd left at once, the server stalled for half a minute (1000 players logging out together held it at 1 Hz for about 35 s, with nobody left on it). Its terrain cache fell from about 120,000 tiles to 4,000, and freeing them was slow on Windows, which hands the pages of blocks this big back to the system one by one. Tiles now live in slabs that are kept, and a dropped tile only goes back on a list. The cache is also cut down to its size in one pass, not a quarter at a time.

## 0.44.0 (4.11.2026)

Network protocol 175, unchanged: clients and servers of 0.43.0 talk to this one. Worlds saved by 0.43.0 load as they are (new item kinds are appended; wool cells are saved as `woolcells` lines).

### Game
- Dyeing. Two herbs, a measure of water and a vial press a vial of dye in one of seven colours (red, yellow, blue, white, black, brown, green); two vials of dye beside each other mix two of another colour (nine mixes make the other nine of the 16 colours); three wools around a vial of dye are three wools of that colour. Pressing and mixing train Herblore.
- Wool of any colour is a sculpting material. A wool item is 64 cells; the cells left over from a whole wool are kept in the bag, so a cell costs and gives back exactly what it holds. Blueprint bills, cloning and the dismantler count wool.
- Jewellery helps in every fight: a gem's ring lifts the Melee, Archery and Toughness levels (30% of its mana bonus), and a gem's necklace makes melee blows (Might) and arrows strike harder as it does spells. The worn-piece tooltip lists these.
- Any level can wear jewellery: the Sorcery level a gem's ring or necklace took is gone (server check, client message and skill guide lines).
- Fix: a tagged ground animal that is in the air comes down (6 m/s), not only a griffin. A winged hybrid like a unicorn griffin left up after its rider logged out stayed hanging there.

### Graphics
- Players have ankles: the near shin ends in a ball and the foot is a part of its own that turns there, flat while it carries the body, toes down as it leaves the ground and toes up reaching forward (boots follow). Far bodies and townspeople keep the one-piece leg.
- The waist turns: the shoulders swing against the hips as a player walks, and a strike puts the chest into the blow (wound back, then through), carrying the arms, shield and held tool with it.
- The bust is softer and wider, blending into the chest instead of sitting on it as two balls, and the upper arm swells less at the shoulder.

### Interface
- The item name tooltip holds 90 characters instead of 24 and wraps onto several lines (36 characters, cut at spaces), staying on screen, so a blueprint's whole bill ("COSTS ...") is readable.
- The chisel's hint line is no longer cut off: a line longer than a screen row wraps onto up to three rows (cut at the gaps between hints) and the message and bars lift above them. The chisel names wool by its colour instead of "unknown".

### Windows package
- Startup checks for a working Vulkan driver (loader, instance, a card that can present to a window). If there is none it says what is missing and asks before opening the card maker's driver page or Windows Update. The package ships `vulkan-1.dll` so the game can start and explain itself on a PC with no driver.

### Tools
- `hiili_dyeprobe` checks the dyes, mixes and wool cells with no server.

## 0.43.0 (3.11.2026)

Network protocol 175: clients and servers of 0.42.0 do not talk to this one: a login is sealed.

### Security and legal
- A password and a date of birth no longer travel in the clear: they are sealed to the server's key, and only for that connection, so a recording of a login can't be sent again. The server makes its key on the first start (`login-key.txt` next to the accounts: keep it with your backups). The client remembers each server's key and sends no password to one whose key has changed. The rest of the traffic, chat included, is still not encrypted.
- Nobody under 13 can make an account, and nothing of the attempt is kept. An account whose date of birth says under 13 can't log in.
- The login screen asks to accept the Terms of Service once per version, with a link to read them. Each account keeps which version it accepted and when.
- Before paying for coins or land the wallet says when the 14-day right to cancel ends, and the button says PAY NOW.
- `hiili-server-linux.sh` writes a log per day in `logs/` and deletes those older than 90 days (`HIILI_LOG_DAYS`): the logs hold IP addresses and chat.
- The Windows package has `THIRD-PARTY-NOTICES.txt`, and no longer copies Windows' own `winhttp.dll` and `bcrypt.dll`.

### Accounts
- LOG OUT in the menu closes the game and starts it again at the login screen. A player who does nothing for 15 minutes (no keys, no turning of the camera, no chat or other action) is sent away; `--idle-minutes N` on the server changes that (0: never). A server that load tests or bots stand on needs `--idle-minutes 0`.
- A lost password can be reset in the game. `/email <address>` keeps an e-mail address on the account; "Forgot password?" on the login screen (F3) has the server e-mail an 8-digit code (15 minutes, 5 tries, one per name per minute), and the code with a new password sets it. The answer is the same for names without an account or address. The server hands mail to a web address given with `--mail-webhook` (`tools/mailrelay.py` is a relay for it); without it a lost password is an admin's `/passwd <player> [new password]`, which also sets a random password if none is given. `hiili_logintest --mail-file FILE` tests the reset.

### Game
- Flying mounts: a griffin can be ridden (E at one that is in reach, as it dives at you), and so can any rideable animal bred with the wings of a flyer (a griffin's, an eagle's, a drake's: not a chicken's, a duck's or an ostrich's). In the saddle of one, Space climbs (6 m/s), Ctrl dives, neither holds the height, and it never swims. Its wings open and beat in the air. It flies up to 250 m over the ground below; the griffin goes 8 m/s (12.8 galloping). E lands you only within 2 m of the ground ("Land the griffin first"); a rider who disconnects or dies in the air is set down on the ground below. Admins: /fly puts you on a griffin at once, /fly <body> <wings> on a rideable animal with a flyer's wings (/fly horse griffin, /fly unicorn eagle), and /breed takes a flyer as its wings (/breed horse horse horse griffin).

## 0.42.0 (3.11.2026)

Network protocol 174: clients and servers of 0.41.0 do not talk to this one (nor the servers of a cluster): a client that knew nothing of fire would burn in flames it cannot see. Worlds saved by 0.41.0 load as they are.

### Game
- Market stalls. Craft one (`LLL / W W / WWW`: leather over any wood), put it up, and sell up to 12 lots of your goods, each so many of one item for a price in KAS. Anyone near buys a lot whole, from their own wallet straight into yours: the server never has the KAS and takes no cut. The goods wait on the stall and come into the buyer's bag when the payment is 200 DAA deep, also if the buyer is away, and what does not fit waits for room. From age 18, on servers with accounts (`market-enabled` in `parcels.cfg`). In a cluster only players on server 0 can buy.
- A seller can't keep the goods by spending the payment before it is deep: the server accepts either the seller's output of the payment or the buyer's own change, which only exist if the payment is in the chain.
- Fire. With a torch in hand, crouch (Ctrl) and left click: grass, a tree or anything wooden catches. It spreads from square to square of a meadow, from the grass to trees and buildings and from tree to tree, but one touch goes only so far: it burns a patch some 10 m across and dies out by itself, unless you touch it again or water puts it out first. A burning tree goes black and crumbles away where it stands, wooden pieces burn away, and herbs, bushes, ferns, flowers, hay, bales, logs and stumps burn with the grass (you can walk where they stood). Burnt ground heals by itself over about 20 minutes, greening in patches: black ash, then bare soil with thin young grass, then grass, with the herbs, and a new tree can come up where one burnt. Rain makes it go four times as fast, and pouring water on it brings it to young grass at once. Lava that runs onto something sets it alight, and so do the fire spells where they land.
- The bucket pours with the left button when aimed at the ground, and scoops with it when aimed at water or lava, so the right button only turns the view, as with anything else (a short right click still pours, into a lake too).
- Putting it out: a bucket of water thrown at the flames (hold the left button with the bucket, aimed at them, walls and treetops too) or poured on the ground under them; water that runs there does it too; the rain puts out everything in a few seconds and nothing spreads while it rains; a frost bolt puts out what it hits. Wet ground does not burn, so water makes a firebreak.
- Standing in a fire burns: 14 seconds from full health to dead, and a fire resistance potion keeps it off. Animals keep away from it, run out of it if caught, and drop cooked meat if it kills them.
- What a fire leaves alone: someone else's parcel (fire does not cross into a parcel, and only those allowed there can light one in it), a village's buildings, a dungeon's furnishings, and what an axe can't take either (a chest with something in it, a notice board with notices on it, a sculpting table in use). Campfires and stoves stay as they are.
- What cooks on a stove lies on the hob's rings, not floating high above it.
- Fix: the stove could not be cooked on. The aim went through it (and so did players and other pieces); it is solid now, like the campfire.
- Charcoal: a log of any wood on the hotbar, left click a stove, and some seconds later it is one coal, the fuel of bricks, glass, torches and all smelting. Only a stove does it, not a campfire; it never burns away.
- Storms: about one spell of rain in three is a storm, darker and windier and half as long again, with lightning falling around the players. A bolt goes to the tallest tree near, or to what is built there, and leaves black ground or a burning tree (the rain soon puts that out); it does not burn parcels. Someone out in the open within 8 m is hurt by it, up to 45% of their health right under it, and it can kill. A roof or the ground overhead keeps it off, and nobody is hurt on safe ground. Admins: /storm [seconds] and /storm off, /bolt [meters ahead] and /bolt <x> <z>.
- Credits: Esc, CREDITS shows who has worked on the game.
- Fix: opening the options or the sound page with an unlocked wallet linked it to the server, which learned its addresses. That now waits until you look at the land parcels or coins.

### Graphics
- Players and the people of the world have real bodies now, not boxes: rounded heads with a nose and ears, eyes that stay white on every skin with an iris of their own colour, brows in the colour of the hair, hair lying over the head in locks (short, long, crop, ponytail, bun), shoulders, a waist, knees and calves, hands with fingers and a thumb, long sleeves with cuffs (as the arm in first person always had), a collar, a belt with a buckle and boots with soles. Only the shoulders moved in (a little more on a female body), so the arms hang against the chest; tools and shields follow the hand.
- The knees and elbows bend: running with the knees coming through and the elbows bent, feet that stay on the ground as the hips move, a real crouch, sitting with the shins down and riding with them hanging. A weapon is held up and ready, and each strikes its own way: a sword goes up over the shoulder and comes down across the body, a dagger is pulled back and stabbed fast, a spear is drawn and thrust (it points ahead in first person), and a warhammer goes up slowly and comes crashing down with the knees giving. Lunge, whirlwind, heavy blow and guard have their own moves too. A shield is strapped along the forearm and comes up across the chest on bent knees, drawing a bow pulls the string back to the face, and a hand closes round what it holds. Riding, the rider sits on top of a narrower seat, the hips on the body and the thighs going out over the seat's edge and round the animal, the shins back against its flank. Traders and villagers walk and run the same way.
- First person: the fist is its own piece and turns at the wrist round what it holds, so handles go through the fingers while tools and weapons lean toward the crosshair, and they are a little smaller in the view.
- Armour follows the new bodies: a helmet with a comb, a brow band and a nose guard, a breastplate down over the hips, shoulder domes and forearm plates, knee guards and boots with toe caps. A bun is left out under a helmet (it came through). The ring sits on a finger now, and the first person arms have rounded fists with fingers and a thumb.
- A body more than 40 m away is drawn with a quarter of the triangles and with arms and legs in one piece each (held straight toward where they would end), so a crowd costs about what it did. No effect close up.
- Lightning: a jagged bolt with branches from the clouds to the ground, seen from kilometers away, that flickers as its strokes run down it. Its flash lights the clouds and the land, most on its own side of the sky, and one close by lights what is around it. In a storm the sky and the land go darker, the rain falls aslant and the grass bends harder.
- The ground has real surfaces now, not one grey noise under every colour: grass has blades, soil, clay and gravel have clods and pebbles, rock has slabs and cracks, sand and snow have wind ripples and grain. The light of the sun, the moon and torches falls on these near you. The pattern is sharper and no longer repeats every few meters, and meadows have lusher and drier patches, so a far hill is not one flat colour. No change for the server or the protocol.

- Grass: meadows are thick with blades of their own, wherever the ground is green, and the wind goes over them in waves (harder in a storm). Esc, GRAPHICS: GRASS on or off, and GRASS DISTANCE short, medium or far (about 33, 60 and 100 m).

### Sound
- Thunder comes as long after the flash as the bolt is far away (a second for 340 m): close by a crack, a blow and a boom that rolls away, far off only a long low rumble. It comes from the bolt's side, and through the ground it is muffled. A storm has more wind, and harder rain.
- Walking made over: a foot comes down heel first and rolls off the toe, and every ground has its own step: grass, bare soil, clay, sand, gravel, rock, snow, ice, wooden floors (which now and then creak) and shallow water. Crouching is quiet, a sprint heavy and quick, and no two steps are the same.
- Fix: much of the grass sounded like clay or rock, and thin snow like the ground under it. A step reads the top of the ground now, not what lies beneath it.
- Other players' steps are heard to 24 m, and in a big crowd they leave the sound's voices to everything else.

### Tools
- `hiili_playersheet OUT.png [faces|bodies|armour|poses|hands]` draws the player's body to a PNG with no window and no GPU (a software rasterizer) and checks its meshes: triangle counts, normals pointing out, armour lying outside both bodies. It runs from the build directory.

## 0.41.0 (31.10.2026)

Network protocol 173: clients and servers of 0.40.0 do not talk to this one (nor the servers of a cluster). Worlds saved by 0.40.0 load as they are.

### Game
- Up to 1,024 other players in view at once (was 64), within the same 150 m. The nearest ones move every snapshot, the farther ones and those standing still every second or fourth, as before.
- Far animals are sent less often, and the client keeps them going between snapshots.
- Running water is sent when its surface has moved 20 cm (the server's --water-step), and water no player is near rests until one comes.

### Server
- Big crowds: the server's tick, snapshots and network were reworked for a thousand players and more in one place. With load-test bots all at the spawn on an 80-thread machine: 1,000 bots take about 55% of the tick, 1,500 about 65%, at 20 ticks a second.
- Less bandwidth: snapshots tell each client only what changed since one it acknowledged, its own position is left out when it has it, ids go as steps from the one before. Spread out (some 30 players in view) a player costs about 45 kbit/s; in a crowd of 1,000 all in view, about 180 kbit/s.
- On Linux several network threads share the port (--network-threads, one per 20 threads of the machine by default), sending and receiving in batches; --max-clients goes up to 4,095 per network thread.
- World saves: the copy taken on the tick shares the chests and the players' bags with the save instead of copying them, and copies the rest on the worker threads: 14 to 57 ms with 80,000 placed objects (was 50 to 200).
- No more stutter after slumps and running water: finding loose torches went through every object in the world; now only the torches.
- --stats tells much more: the tick by part, the snapshot build, the animals and their spawning by kind, the network threads, and the time no part covers.

### Tools
- run-loadtest.ps1: builds hiili_loadtest and runs its bots against a server (1,000 bots by default).

## 0.40.0 (28.10.2026)

Network protocol 170: clients and servers of 0.39.0 do not talk to this one (nor the servers of a cluster). Worlds saved by 0.39.0 load as they are.

### Game
- New wood craftables: a fence gate that swings open and shut like a door (at fence height), a planter box, a bookshelf, and a sign you write on: aim at it and type, and its text shows on the board in the world for everyone (the parcel must allow it).
- Felled trees: a natural tree that is cut down (or loses its ground) grows back 2 to 6.5 m away again as before, unless something is built within 8 m of the spot; a tree grown from a seed leaves nothing behind.
- Stack counts show up to 999,999, not 999: a purse of more than 999 coins showed "999" in the bag, a chest, the trade window and the hotbar.
- Breeding pairs need only be 4 m apart, not 12 m.

### Water
- Water fills dug ground to the lake's level: no dry holes left under the water along the rim of a channel that meets the lake.
- Digging or filling under poured water by the shore no longer sends the water to the far edge of the world (the column was worked out in 32 bits, and the world is 1024 km across). Water already misplaced that way in a save is left out on loading.
- Poured water that joins the lake's sheet waves as much as the sheet does there: no stripes along the seam.
- The lake's sheet fades out where it thins to nothing, so a beach as flat as the lake's level no longer shows its triangles in a saw-tooth line.
- Poured water against a bank stays level: no teeth where the bank cuts it.
- No waterfalls out of water too thin to run (the films left on the ledges of a dug trench hung falls over every edge), none from the lake's edge into a film of water, and a fall is a 15 cm sheet, not a 40 cm slab.

### Tools
- hiili_waterprobe: digs a channel to a lake (or pours into a cave), lets it rest and checks the water meshes for holes.

## 0.39.0 (26.10.2026)

Network protocol 169: clients and servers of 0.38.0 do not talk to this one (nor the servers of a cluster). Worlds saved by 0.38.0 load as they are.

### Game
- Aino is gone from the spawn, with her trades and her three jobs.
- Wanderers (wandering traders): one walks every 3 km square of land (a square that is all water or cliff has none). Each keeps a camp somewhere in the middle of its square and goes round a few stops about it, 120 to 500 m out, along legs that keep to dry land, resting a minute or two at the camp and a little at each stop; a round takes about a quarter of an hour. The walk is worked out from the world's seed and the clock, so a wanderer is always where the clock says, whether anyone was near or not, and the same wanderer is there every time.
- The people have no names: each is a wanderer or a villager. Each wanderer has a look and a few words of their own, and E next to one opens their trades: two things they sell for coins (arrows, a copper sword, an iron pickaxe, cooked chicken, a fishing rod, a bed, torches, a wooden shield, glass, ingots, a wooden tag) and two they buy for coins (feathers, wool, leather, ore, bones, roach, meat, coal, oak, a unicorn's horn), different for every wanderer. Standing, a wanderer turns to face whoever is near.
- Wanderers and villagers can be struck and killed, with any weapon, arrow or spell that strikes an animal, and show what they are, their level and health over their heads ("Wanderer  Lv 20"). A wanderer (level 20) fights back with a short blade until you get away; a villager (level 3) runs, and so does the rest of the village close by. A dead one lies there to be looted (a wanderer: 20 to 50 coins and some arrows; a villager: a few coins) and comes back where the clock has it 20 minutes later (a villager 10 minutes). Neither trades while it is fighting or running.
- A wanderer of the spawn: one more walks a short round within some 12 m of the spawn (0, 0), from where Aino stood, so one is always in sight there. It trades (deals of its own) and gives quests like the rest, and a killed one is back in about a minute and a half (when its body is gone).
- The top right corner shows the way to the nearest wanderer ("WANDERER 340 M W") instead of the nearest dungeon: the wanderers know where the dungeons are (their quests).
- E next to a wanderer or a villager stops it: it stands and turns to you while its trades are open (until you close them, walk off, or leave them alone for 90 s), then hurries back onto its walk.
- The villagers are the server's now, as the animals are (they were drawn on each client from the clock): they walk the same paths in their village, and a struck one runs off it and walks back.
- Admins: /tp wanderer [max radius] (or /tp trader) goes to the nearest wanderer.
- Quests from the wanderers: every wanderer knows the sights of its 3 km square (the beast camps, the dungeons and whether each is a raid or a solo one, the woods, meadows and lakes, its highest ground, the villages, a volcano near it, its own camp), and offers you one quest about one of them, with the xp it pays in a skill. Talk to a wanderer (E): under its trades is its quest, where it is, and two rows, take the quest or skip it (ask for another). Each wanderer lets a player skip 3 times, given back 10 minutes after the first skip; the row says how many are left.
- The quests: go somewhere (the top of the high ground, a lake shore, the deep woods, a village, a volcano's rim, a beast camp), slay 3 to 6 of a camp's beasts, go into a dungeon, clear a raid or a solo dungeon, fell trees in the woods, mine ore there (one of the best few ores your Mining reaches), build wood pieces or make chisel strokes at a sculpting table by the wanderer's camp, pick wild herbs in a meadow, catch fish at a lake. What you do counts within the quest's ring (60 to 250 m), and a done quest pays its xp at once and is gone. The xp is set when it is offered, by your level in its skill (about 40 at level 1, 1,350 at 50 and 4,600 at 99 for going somewhere; a raid four times that).
- O opens your quests (up to 10 taken): what each wants, how far along it is, its xp, how far and which way it is. Up and Down choose, Enter tracks one (or stops tracking it), X drops one. The tracked quest puts the map's waypoint on its place (the beacon, and the "QUEST 340 M AHEAD" line); on the map (M) every quest has a yellow square and the tracked one the ring where it counts. Taking a quest tracks it when none is.
- Your quests are kept in the world file (a "questlog" line) and go with you between the servers of a cluster.

### Server
- World saves no longer stall the game. The world file's text is made on the save thread from a copy of the world taken on the tick (10 to 25 ms with a big world and 1,000 players; making the text on the tick took 350 to 500 ms, the longest gap between snapshots 400 to 500 ms), and what edits changed in the terrain is found again a little at a time (2 ms a step) instead of all at once when the terrain is saved (the villages levelled where players first come near had made a terrain save take half a second). With 1,000 load-test bots on a copy of a test world: every save 4 to 24 ms on the tick, the longest gap between snapshots 141 ms.
- The save's log lines say how long it took on the tick and on the save thread.

### Tools
- hiili_peopleprobe: how many squares of a stretch of land have a wanderer, then at the nearest wanderer and the nearest village, whether they come to a player, keep to their walks, fight back or run, die, give loot and come back after their wait.

## 0.38.0 (25.10.2026)

Network protocol 166: clients and servers of 0.37.0 do not talk to this one.

### Game
- Hybrids breed: a hybrid is no longer sterile, and its young are new chimeras. Every animal has four kinds in it, its body's, its head's, its tail's and its wings' (a plain one its own four times). A hybrid's young gets its body, head, tail and wings each from the one parent or the other, at random, and one time in eight any of the four from any kind in the two parents. So a rabhant (rabbit with an elephant's head) and a pig can have a rabbit with a pig's head and an elephant's tail, or a pig with a rabbit's tail, and their young can have others again. Two alike hybrids breed true. A cross with a hybrid takes the Breeding level of ten over the highest of all the kinds in the pair, and its xp is that of each kind in the young.
- Wings: a cross of two plain kinds now gives the young its father's wings too, with his head and tail. A pig with a chicken father has a chicken's wings (and a chicken with a pig father has none). Chickens have folded wings at their sides now. The wings of ducks, ostriches and the winged monsters carry over the same way.
- Shiny hybrids: one young in 2048 of a hybrid parent is born shiny (a first cross of two plain kinds never is), and its coat shimmers in colours running over it as it moves, with glints that twinkle and a faint glow at night. A shiny parent's young is shiny one time in 64, two shiny parents' one in two. "It shines!" says the birth message, and its name shows "shiny" (the shiny rabhant).
- The chat says what a hybrid is made of: "pig with chicken head, tail and wings", "rabbit with elephant head and wolf tail".
- Admins: /breed [shiny] <body> [head] [tail] [wings] (/breed shiny cow pig wolf, /breed pig pig pig chicken).
- Beast camps: the beasts out in the land (not the cave ones) come at fixed spots, the same in a world every time: one camp at most in each 48 m square, of one of the kinds whose hotspots are there. A camp gets its herd when a player comes within 75 m (not nearer than 20 m), and each one of the herd that is killed comes again there 30 s after it died (the rest need not be killed first). Players can learn where a kind lives and come back for it. A camp left by everyone fills again when someone comes back (its herd was left behind, not killed). /tp <beast> takes an admin a little off one of its camps.
- Animals of different kinds no longer come in a heap: a new one comes no nearer than 22 m to an animal of another kind (10 m in a cave), and the chickens, cows and the rest keep that far from the beasts' camps. Three kinds had come on the same spot.
- Admins: /give parcel <radius> [player] gives a land parcel for nothing (radius 2 to 128 m), to yourself or to a player (online, or any account). It comes unplaced, like a bought one, and is placed from the parcels window.

## 0.37.0 (25.10.2026)

Network protocol 165: clients and servers of 0.36.0 do not talk to this one. A server of 0.37.0 copies the world it loads to <file>.before-protocol-165 once before saving over it (the ground changes where dungeons went).

### Game
- Stack counts show in front of the item icons in the bag, a chest, the trade window and the hotbar (the icons hid them, and in the bag they were not drawn at all). The faint pictures in the empty armour and jewellery slots are smaller, each inside its slot.
- Wanderers: eight new beasts of levels 5 to 50 that live on any dry land in every biome, so every stretch of the world has fights for those levels, not only the biomes with beasts of their own (the swamp had none, the jungle, the flower meadows and the arctic one each). Giant rat (level 5, neutral, packs of 2 to 4), feral dog (10, aggressive, packs), giant spider (15, aggressive; eight jointed legs that walk), wildcat (21, aggressive, alone), Briarhog (27, neutral: a boar with a bramble-bark back grown with moss), dire wolf (33, aggressive, packs), Mossback (40, neutral: a bear under a mossy tortoise shell) and Rockjaw (48, aggressive: a badger with crocodile jaws and stone plates). Like the other beasts they live farther out of spawn the higher their level (a level 48 one from about 1 km). Their hotspots cover nearly all the land, about three kinds at any spot.
- Many more animals and monsters: every player (players within 60 m of each other count as one) now gets a new one every 0.75 s while some kind is short around them; before, the whole server got one every 1.5 s, shared by all its players, and most of those turns went to ducks, frogs and sea animals that found no water. The cap of 120 animals on the whole server is gone. A kind that finds no spot is not tried there again for 6 s, and up to four kinds are tried each turn.
- Beasts come first: a beast kind that is short near a player comes before the chickens, cows and pigs. Beast hotspots are wider, so more kinds share each spot, and about twice as many beasts are about: up to 30 within 90 m of a player (was 14), each kind up to twice its herd.
- Packs that fight come spread out: the members of a wolf pack or of a beast herd that is not skittish come 10 to 18 m apart (more for big ones; before 2 to 5 m, in a clump that all went for a player at once), and hitting one brings in only those of its kind within 12 m (was 25 m; a dungeon raid's pack still all of its room). Skittish herds, sheep and horses still come close together.
- The forest beasts (wild turkey, red fox, roe deer, hedgehog, porcupine, Thornlop, badger, raccoon, wild boar, red stag, brown bear) also live in any thick wood, not only in the rare forest hotspots: there were none within 1.5 km of spawn, so they never came there.
- Land animals come on ground up to 400 m high: above 90 m (a fifth of the land) none ever came, the horses' hotspot west of spawn included.
- Chickens, sheep, cows and pigs come about as often as before all this (only one try in 10 for a chicken, one in 12 for sheep, one in 3 for a cow or a pig): the turns go to the monsters.
- The server no longer stalls a tick every 0.75 s bringing in new animals: the players' turns are spread over the ticks, and a frog's or crocodile's search for a shore no longer goes down through the rock under a hill.
- The animals cost the server far less with many players far apart (60 players spread over 30 km: about 16 ms a tick for their 2,700 animals instead of 45; 150 players, 6,700 animals: 35 ms): every animal on the ground (not only the beasts) sleeps more than 64 m from every player, a bird in the air looks at the ground under it every half second (and not at all far from everyone) instead of three times a tick, a swimmer that stays where it is keeps to the water's top once a second, whether a player is near an animal is looked up by squares instead of going through every player, and the terrain tiles round each player are made ready out to 80 m on the preparing threads and all kept (about 4 MB a player; before, the animals made them on the tick, and with many players they were thrown away and made again).
- The animals that only move themselves (not birds, griffins, the boss, raids' beasts, tagged ones or the hunters of other animals) are moved on all the server's threads at once, with the players. A hunter finds its prey by squares instead of looking at every animal.
- A budget for the animals: when they take more than a fifth of the tick, fewer are wanted everywhere (down to a tenth of the full numbers), and more again once there is room (a second at a time). `--stats` shows how many there are and the share wanted now (`animals N, density D%`).
- Birds now and then, not all the time: a flock of crows (or a pair of eagles) comes to a player's place seldom, stays about a minute, then flies off far away; after one came no other comes there for five minutes.
- Dungeons are rarer: a raid under 10% of the 256 m cells (was 35%) and a solo dungeon under 20% of the rest (was 80%), about a third as many as before. The ground of the world changes where dungeons went: protocol 165.
- A thousand players spread over the world: on the dev PC (a 6-core Ryzen, the 1000 load-test bots on the same machine, each starting somewhere new anywhere in the 1024 km world) all 1000 are in after about 50 s and the server keeps 20 Hz at about 62-65% busy with some 7,000 animals about them, round trips about 32 ms, the longest gap between snapshots about 120 ms. Before, the same test never got them all in, at 1-5 Hz with ticks of up to 5 s. What it took:
  - Dungeons are laid out on the terrain's own threads, ahead of the players, into one shared cache, and the lairs near a player are looked up among those made (each newcomer and each player walking into new land laid out 25 of them on the tick, about 100 ms; the threads' own dungeon caches are kept too, not dropped at 256).
  - A newcomer's start spot is picked from ones whose ground was made ahead on the terrain's threads (and looked at from the generated columns first, not the ground read tile by tile).
  - Animals come to a place once its ground is made, and each animal minds only the players within 100 m of it (its bumps, a hunt, a scare, a leader), not all of them.
  - The raids: the state of each (its gatekeepers left, its boss fighting) found in one pass over the animals once a tick, not by going through every animal for every beast, and the dungeon-entrance message from each raid's first rooms worked out once a tick, not each dungeon's rooms rebuilt for every player. A raid's beasts come once its rooms' ground is made (asked for as a player comes near), and a room's open floor is kept until an object in that room changes, not any object anywhere.
  - Tiles the cache drops are handed to the terrain's threads to make new ones of, not freed on the tick (a quarter of a big cache freed at once stalled it for seconds); a village looks only at the objects of its own areas, as does a newcomer's start.
  - A raid room's open floor (where its beasts may stand) is worked out on all the server's threads at once, and a village's levelling too: the ground under each of its columns read, and each column's changes worked out, on the threads, then made in order. A village's pieces go up 3 ms of each tick (not 50 a tick, whatever they cost).
  - The ground underfoot is made first: the terrain's threads take each player's near ground (24 m) and a newcomer's start before the rest, and the rest newest first, the oldest dropped past 32,768 (one queue in order held about 148,000 tiles, the ground under players behind them all). A player asks for its ground only when it walks into another 16 m tile. Moving 1000 players costs about 175 ms a second (was 316).
  - The animals' grids (the players near them, the spawn turns, the bodies kept apart) are flat sorted lists kept from tick to tick instead of hash maps made again each tick, and only the animals awake look round them to keep apart. With 1000 players the tick is about 68% busy, and a tick over 150 ms comes about once a minute.
  - A village levels its ground in about 50 ms of the tick (was 200): many voxels set at once (the chunks first edited made on all the threads, the caches round each column dropped once, not once a voxel).
  - A raid's beasts are put down a few each update (4 ms of it) instead of all at once (a third of a second); the lair stays shut until they are all down.
  - A dungeon's furnishings: the rock behind the walls and the ground at each piece's spot looked at on all the threads at once (was 100-360 ms on the tick, now a few ms).
  - Every player's step looks at the trees and the clutter round it: what the generator put in each cell (a tree, the item a cell may hold) is kept per thread instead of worked out again each step (the biomes, the woods, the cold of each cell); whether an item grows there is still looked at each time. Moving 1000 players costs about 12% less.
  - The animals' grids find a square by an open-addressed table (a probe or two, not a binary search) and are built without a sort, and the beasts' obstacles are in one too (a hash map of vectors, made again whenever an object anywhere changed): keeping the animals apart costs about half.
  - A dungeon's furnishing is worked out a room at a time and put down a piece at a time, 4 ms of each tick (all at once it held a tick up to a tenth of a second); a chest is filled as it is put down.
  - A dungeon near players whose rooms are not made yet is looked at again only every 5 s, 3 ms of them a second (hundreds of them each second took a few tens of ms).
  - Animals come only to ground already made, and an awake one whose ground round it is not made yet waits where it is; a bird or a griffin over ground not made goes as over none. (A tile made where it is read costs some ms on that thread, tens with its dungeons, and the preparing threads are behind with a thousand players: the animals' worst tick went from 150-250 ms to about 50.)
  - The biome weights of the last points asked are kept per thread (the animals asked the same point again for each kind). With 1000 players the animals cost about 39 µs each a second (was 59), the tick is about 63% busy, and a tick over 150 ms comes about once every 80 s.
  - The terrain is made about 2.6 times faster (the same ground): its whole square roots come from the floating point root put right to the exact one (the integer steps were half of all the time making a column), and the noise is put inline where it is used. What a tile's 1024 columns share is worked out once for the tile (the noises' lattice corners, the biome regions' sites, the hotspots), and each dungeon is laid out once for all threads (each cell was laid out again by every thread, and up to nine times by its neighbours). A first tile at a new spot takes about 0.9 ms (was 6.2). With 1000 bots the terrain's threads now catch up 30-40 s after the joins; before they were always 32,768 tiles behind.
  - The tile cache is trimmed a little every half second (the least recently read of a slice of it) instead of a quarter of it dropped at once, which held the tick 30-50 ms every 20 s or so.
  - Catching up: when a step ran long and the next wake-up runs several steps one after another, the snapshots due between them go out between them (all after the last, the clients had none for up to 200 ms: a stutter), and what can wait (a village's pieces, a dungeon's furnishing, a raid's beasts, the lairs, new animals) waits for a step on time. The longest gap between snapshots with 1000 bots went down to about 130 ms.
  - `--stats` shows the tick's time taking in the prepared tiles (`tiles`) and, per part, where the longest moment of the second went (`longest tick ms:`), the animals' time split (`animals ms/s:` the players handed to them, their obstacles, lights, the flock's update in its parts, raids, pets), and a slow animal update is told on the log part by part. A wake-up of the tick over 100 ms is told on the log (`slow tick`) with where its time went, the parts outside the steps too (the save, the stats, the positions), and the stats show the longest gap between two snapshots going out.

## 0.36.0 (24.10.2026)

Network protocol 163: clients and servers of 0.35.0 do not talk to this one. A server of 0.36.0 copies the world it loads to <file>.before-protocol-163 once before saving over it.

### Game
- /follow: a led animal is never moved to you any more; held up behind a cliff or water it keeps trying where it is, and stays once you are 60 m ahead.
- Admins: /breed <body> [head] puts a grown hybrid of the two kinds in front of you at once, tagged yours and named after its kind (/breed cow pig: a "Coig"; /breed brown bear elephant; one kind: a plain one). Any two kinds that take a tag; names any case, spaces or underscores.
- Fishing rods of the better woods: made at a crafting table like the plain rod (three of the wood and a feather) with a wool line or a metal reel at the butt, each takes a Fishing level to cast and makes the rarer fish bite more often: oak (wool; Fishing 10, Bowyery 15), willow (wool; 20, 30), cherry (copper ingot; 30, 35), maple (iron ingot; 40, 45), mahogany (steel bar; 50, 50), yew (mithril bar; 60, 60), aetherwood (tungstenite bar; 70, 75) and giant cedar (astralite bar; 80, 90). Each wood up adds 10% to the uncommon fish, 25% to the rare ones and 35% to the legendary sturgeon, and an old boot bites 10% less: on the giant cedar rod rare fish bite three times as often as on the plain rod, the sturgeon 3.8 times, on top of what the Fishing level gives. The rod in hand is the one cast; it is drawn in the colour of its wood and its reel in its metal's, for other players too. The skill guide lists the rods under Fishing. Protocol 163.
- The leveller works on stone too: it cuts rock above the height down into stone in the bag, and fills hollows with stone carried (after soil, sand, gravel and clay). Stone taken so gives no Mining xp and finds no gems (those stay the pickaxe's); ore is left alone.
- Bred young are nobody's until tagged: a newborn has no name and shows as its kind ("Chicken"), stays by its mother while it grows (kept, saved, not hurt), and a wooden tag on it (by the owner of its mother or father; anyone once neither is about) names it and makes it yours. Grown up untagged it is a wild animal and goes when left behind like any other. While young it counts toward its mother's owner's 30. Births still give the breeders their xp.
- Rain falls only from cloud: from the first drops the sky closes into a thick grey overcast (no clear gaps to rain out of), opening again as the rain stops. No rain inside houses, caves or under overhangs, drop by drop: a shelter map around the camera (the top of the ground or of the placed pieces over each cell, 48 x 48 cells over the 32 m the rain falls in) hides every drop under a roof, a floor above or a ceiling, so from inside a house you see it pour outside the windows and the door, and none falls in. Admins: /rain [seconds] makes it rain now, /rain off stops it.
- Breeding scales: each animal looks for a mate only in its own 12 m square and the eight round it (30,000 tagged animals take about 33 ms at dawn instead of comparing all with all). Monsters fight back against a defending hybrid with their own blow, so it can die (its owner is told), and hurt tagged animals heal whole in two minutes out of a fight.
- Fix: a crash at dawn: GCC 10.3 at -O3 miscompiled the random engine's refill inside the breeding (src/Game/chickens.cpp is now built without loop vectorization), and grid keys of negative squares no longer shift a negative number.
- Hybrids defend you: a grown hybrid following you (/follow) goes for any animal or monster that strikes you, within 25 m of you and for 8 s after its last blow, then comes back to heel. Its blow is the stronger of its two kinds' (a plain one if neither fights), grown by the higher of their levels as a monster's is: a wolf-headed sheep bites for little, a rabhant (rabbit with an elephant's head) hits like an elephant. Its blows count as yours, so the monster keeps fighting you (and a raid counts you in). Plain tagged animals and young hybrids do not fight.
- The map (M) loads faster: the server draws its tiles on several threads at once instead of one after another (a screenful at the usual zoom in about a third of the time, zoomed far out in about a quarter), and the client asks for the tiles in the middle of the screen first. The zoomed-out tiles (16 m a pixel and more, the slow ones) are also kept on disk in <world>.mapcache/, so after a server restart they come at once; that folder is emptied by itself when the seed or the server program changes.
- Dropping items: in the inventory, click outside the windows with a stack on the mouse and it goes down on the ground by your feet (right click drops one of it). It lies there as the item itself, turning slowly, for anyone to pick up: F by it takes as much as the bag holds (walking up to one says what it is and who dropped it), and F still loots a dead animal when no dropped item is near. Dropping more of the same thing on the same spot adds to that pile. A drop is gone 10 minutes after it was dropped (or last added to), and stays over a server restart until then. Not the crafting table, nor a sculpture. Drops are not solid, do not keep the ground from being dug, and cannot be taken down like placed objects. Protocol 162.
- No parent and young breed together: a young one now remembers its father as well as its mother, and a pair where one is the mother or father of the other never breeds (siblings still may). Young born before this only know their mother, so only that link counts for them.
- /release <name> lets one of your tagged animals go: it is wild again (no name, no owner, it may wander off, be left behind and hunted) and its place among your 30 is free. A young one keeps growing and a hybrid keeps its looks after it is let go (and if it is tagged again). Protocol 161.
- Swinging at a placed object (a fence, a wall) or a tree trunk no longer hits an animal standing next to it: with the crosshair on an object, only an animal right on the crosshair in front of it is struck. Away from objects the forgiving melee aim is as before.
- Tagged animals can no longer be hurt by anyone, their owner included (before, the owner could kill them). They still die in lava.
- Hybrids and herding: two tagged animals of different kinds that spend the night together may breed too, more seldom (half the chance) and at a Breeding level 10 over the higher of the two kinds'. Their young is a hybrid, a chimera of the two: its mother's body and legs (her pace, health, what she can carry) with its father's head and tail, put on at the neck and rump and scaled to fit (an elephant's head on a rabbit keeps its trunk and ears at about a rabbit's head size, a peacock's fan stands on a boar's rump). It gets a name made of the two kinds ("rabhant", "sheow", "cocken"), drops its body's loot and half of its head kind's, keeps its looks while ridden, and is sterile. Births give the xp of both kinds. New commands for everyone: /follow makes your tagged animals within 30 m walk after you (/follow Bessie just the one), /stay stops them where they are and makes that their home; they also stop if you leave or get 60 m ahead. Protocol 160.
- Breeding, a new skill: make wooden tags at a crafting table (a piece of wood over a wool: three tags, Bowyery 1). With a tag selected, E at an animal opens the chat line with /tag: type a name and Enter tags it. A tagged animal is yours: it never disappears (when everyone leaves it rests where it is, and it is kept over server restarts), it stays within 10 m of where it was tagged, it no longer attacks players or hunts other animals, wolves and griffins leave it alone, and only you can hurt or ride it. Its name shows over it ("Bessie (cow)  Lv 2"); tagging your own again renames it. When a night ends, two grown tagged animals of the same kind within 12 m of each other may breed (35% at the level the kind needs, up to 80% at 99; each at most once every three game days). The young one ("Calf of Bessie") is born by its mother, follows her, and grows from 40% to full size over three game weeks (7 real hours); it cannot be ridden or breed until grown, and gives less loot. Each kind needs a Breeding level to tag and to breed: chicken 1, duck 3, pig 5, cow 8, sheep 10, horse 15, wolf 25, unicorn 70, the land beasts 5 to 98 by their combat level (not chimeras, cave or dungeon beasts, birds, frogs, crocodiles or sea animals). Tagging and births give Breeding xp (to an owner who is offline too). At most 30 tagged animals each. Protocol 159.
- More mounts: besides the horse, unicorn, cow and pig, a sheep, a wolf, a tarpan, a zebra, a reindeer, a camel (sat on its hump), a moose, an elephant, an ostrich, a yak, a brown bear, a polar bear, a mountain goat, a giant tortoise and a rhinoceros can be ridden (E at one). Each has its own pace and jump: the ostrich runs as fast as the unicorn (7.5 m/s), the mountain goat jumps highest (2.5 m), the elephant plods and barely jumps, and the tortoise is slower than walking. They wear a saddle fitted to their back while ridden (back spines are hidden under it), and the rider sits astride, legs out in front on low backs and laid along broad ones. Protocol 158 (the mount byte is 6 bits of kind and 2 of coat).
- Farming: a herb grown from a seed is picked 3 times, then it is gone and its spot is plain soil (one seed, 3 herbs; herbs already grown keep 3 picks). Seeds may be planted as close as you like, one to a 0.5 m spot (no more 1 m between seeds, 2.5 m between tree seeds or a tree, or one herb per 7 m wild-herb cell). The herbs named after RuneScape's made-up plants are real herbs now: guam -> yarrow, marrentill -> chamomile, tarromin -> mugwort, ranarr -> comfrey (seeds too; same items, saves unchanged). Protocol 157.
- First person, refined: the arms run on off the edge of the screen (no cut-off end at any FOV or pose), a bigger closed fist the held handle passes through (held items now follow the arm exactly at every FOV), and the raised shield is brought toward the view with its grip in the fist instead of shrinking.
- First person: held items sit in the closed right fist (grip through the fist, handles square to the forearm, blades and heads forward and up; per-weapon grip points), the left arm is shown too (bare at ease, or carrying the shield strapped on the forearm, raised with Q in front of the view, easing between), and the hands look the same from FOV 70 to 120.
- Fish rebalance: each fish cooks into its own food (cooked roach, carp, pike, perch, bream, trout, eel, catfish, golden carp, sturgeon) with an OSRS-like ladder: Cooking 1/5/12/20/25/35/45/60/75/85, heals 30/40/50/60/70/90/110/140/180/220, xp 280 to 760. Old cooked fish is now cooked roach. Protocol 156.

### Servers
- A server of a new protocol first copies the world it loads (world file, terrain, lakes, terrain regions) to <file>.before-protocol-<N>, once, to roll back with.
- The terrain is saved in parts: world.terrain now holds only the seed, and the folder world.terrain.regions/ has a file for each 512 m square with changes in it. A save writes only the squares that changed since the last one, so it costs the same however big the built world gets. The files are packed too (runs of the same voxel, short numbers for the gaps): this world's 146 KB of terrain is 20 KB now. A terrain file of before still loads; the first save after a change writes it as regions and keeps the old file as world.terrain.before-regions. The terrain is saved every 2 minutes (--terrain-save-minutes N; the placed objects and the players still every 30 s), and the server saves everything whenever it stops: Ctrl+C, closing its console window, logging off or shutting Windows down, SIGTERM, SIGHUP, and an error that ends it. Only a hard crash or a killed process loses what changed since the last save.

## 0.35.0 (21.10.2026)

Network protocol 155: clients and servers of 0.34.0 do not talk to this one. Unedited ground that 0.34.0 cut flat at 180 m now rises (peaks about 480 m, about 1.5 km in the high ranges). Dug and built voxels stay where they were.

### Game
- Trees redrawn low-poly: tapered faceted trunks with flared roots and branches, crowns of lumpy faceted clumps (per kind: slim birch, broad cherry and mahogany, willow strands, aetherwood specks), pines and giant cedars in drooping faceted tiers (snow caps in the cold), each tree leaning and arranged its own way. About 260-420 triangles near (was ~85-230), 70-95 past the nearest ring.
- Field of view 110 and 120 in the options (saved values load, clamped 30-120); above 100 the first-person hands and held item are spread out and grown to look as at 100.
- Walking animations: animals and monsters swing their legs about the hips (knees bend on long legs as they lift), trot when walking and gallop when running, feet planted while standing (no sliding: the step follows the distance gone), body rides on the legs with a little roll (walk) or pitch (gallop), heads nod, tails sway (more on crawlers like the Duneworm), and they breathe standing still; two-legged ones step by turns, six or more legs in alternating sets; birds' legs swing from the hip; the boss's legs push back evenly while planted.
- Feet only where a leg has none of its own (no extra hooves or claws on authored hoof caps: camel, goat, elk, rhino, elephant, ...).
- Legs fixed: no knee blocks; a leg is never thinner than its old box (95 % at the foot, 106 % at the top), so upper and lower parts meet flush; feet are flush hooves (grazers) or claws (level 40+); cow and sheep legs thicker; saddle parts stay flat.
- Beasts redrawn with more shape: rounded bodies and heads, tapered legs, horns and tails that swell to a point, faceted eyes with a glint, shading darker underneath; added knees, claws (unhoofed), fangs (level 40+), back spines (level 120+), horn tips and tail tufts on every non-bird species and the boss. Average ~2.8x triangles (197 -> 554 a species, max 956; boss 1356 -> 4452).
- Fix: wool boots (and every item after the meats: stove, new arrows, boss arms, archer/mage armour) were read as meat, edible and cookable, past the end of the meat ladder. Meats are now bounded (Terrain::EndMeatLoot); cluster refunds carry u16 loot kinds. tools/probe_item_ids.cpp audits all ids.
- Solo dungeon chest: three rolls at luck 0.55 plus one guaranteed good prize (mid/high cooked meat, super potions, mithril-astralite arrows, crafted archer/mage armour, rare herbs, high bars, cut gems). Raid chest unchanged.
- Damage rolls: every melee, arrow and spell blow (players on monsters, monsters on players, PvP) rolls 15-100% of a max hit 1.677x the old damage, 5% crits at the max; average unchanged; animal hits on players now show splats. Burns and lava stay fixed.
- Archer and mage armour: leather, studded, mithril-studded (crafted), wyrmhide, stormstalker (level 300+ drops) and wool, silverweave, sapphire-woven (crafted), voidweave, starfall (drops); +3..+30 accuracy and x1.05..1.32 shot/spell damage per full set, less protection; tooltips show protection/damage/levels for all arms and armour; /maxout melee|archer|mage. Protocol 155 (worn armour u32).
- Boss arms and armour: wyrmsteel, dreadforged and starforged swords, daggers, spears, warhammers and armour (Attack/Defence 60/75/90), dropped only by beasts of level 300+ (1-4%) and the Krikken hoard; /maxout gives starforged. Protocol 154.
- Nine better arrows, tipped with what is mined and smelted: bronze, iron, steel, mithril, tungstenite and astralite (a bar or ingot), then diamond, obsidian and sunstone (a cut gem), four from one tip, a shaft of wood and a feather at the crafting table. Fletching 1 to 94 to make, Archery 1 to 80 to shoot, striking 1.05 to 1.5 times as hard as the stone arrow. The bow shoots the best arrows you carry that your Archery allows; a stuck arrow is picked up as what it was. The arrow's tooltip shows its damage and level, the skill guide (U) lists them, and /maxout also gives the Krikken talon bow and 200 sunstone arrows. (Protocol 153.)
- Dungeon beasts no longer appear stuck behind crates and barrels by the walls. The furnishings stand flush against the walls now (a heap of crates and a barrel flush with each other too), leaving no gap behind them, and a beast is only ever put down (spawned, respawned, put back home, or moved when the room is furnished around it) on a room's open floor: clear of the rock and of everything placed, and joined on foot to the rest of the room.
- /autoraid eats again: it never saw its food (cooked food is numbered past the first loot items, and it looked up how much each heals by the wrong number, so every food healed "nothing"), and under 55% it drank a healing potion or went without.
- Animals no longer stand inside each other (three dungeon beasts could stack on one spot and look like one): bodies that overlap are pushed apart every server tick, never into a wall, an object, a lair or out of a dungeon beast's room. A pack chasing a player comes at it from all round instead of piling up. Dungeon packs (and their respawns) are put down apart, and a beast put back home lands on a free spot.
- Solo dungeons: a smaller, easier dungeon for one player, more common than raids (most cells without a raid have one). One level of 8 to 12 rooms, all joined; packs of one or two of the weaker dungeon beasts; no gatekeepers; in the lair at the far end a mini-boss (a stronger dungeon beast, four times as hard to kill and hitting half again as hard) whose death gives everyone who fought it a lesser reward in the chest (two rolls of poorer loot). The packs and the mini-boss come back 3 minutes after they die, out of sight, so it can be farmed. Green on the map (raids stay red); stepping into the first room says "Solo dungeon" or "Raid (group)". /autoraid goes to the nearest dungeon of either kind; /autoraid solo or /autoraid raid picks one. (Existing worlds: raids are as they were; new solo dungeons are dug under cells that had none.)
- Beasts no longer vanish now and then in a dungeon: a snapshot takes at most a number of animals, and with a full dungeon (about a hundred) more were near than fit, so the first ones found were sent, in no order, and the ones left out (often right by you) disappeared until the next. Now the nearest go, and up to 96. A dungeon beast that cannot walk home is only put back where no player is within 40 m (it was snapped home in plain sight after 8 s). The server log says when it does, and when an empty raid is cleared. (Protocol 152: the client and the server must both be updated.)
- /autoraid no longer gets stuck on walls. Its walking went where the camera looked, eased round, and only while the camera was within 45 degrees of the way; when it chased a beast it also turned the camera to the beast (through the wall), so it walked into the wall, and the stuck check never fired while it turned. Now the movement goes exactly along the way whatever the camera does (which follows smoothly), never cutting a corner, and with under 0.3 m of headway in a second it backs off to a side (jumping on later tries), finds a new way, and after five tries moves itself on; every stuck is in autoraid.log with where.
- Every room of a dungeon can be walked to now. Rooms were cut off in three ways: the corridors were left to chance (a room could get none); the room under the stairs from the level above could be tall enough to eat the stairs' floor (the way down ended in a drop of several meters, the whole level below out of reach); and two dungeons of neighbouring cells could reach into each other (a room of one ate the floor of the other's). Now a room without a way gets one more corridor, that room stays low enough, the rock under every floor stays, and of two dungeons that would meet only one is dug. The lair is still only reached through its gate. Furnishings are not put in or in front of doorways any more, and /autoraid finds the longer corridors too. (Existing worlds: dungeons whose rooms were cut off change there; a few dungeons that met another are gone.)
- /autoraid heals itself: under 55% health it eats the best food (under 35% first the strongest healing potion), before striking anything, and with nothing left it backs off to the first room. It keeps Warlord's draught and super stoneskin up while it fights (again when they run out). /maxout also gives ten each of Warlord's draught, super stoneskin, the elixir of life and super healing.
- /autoraid no longer makes the game (and its video) stutter: its ways are searched on a worker thread, it stops when the player dies (it went on searching from the respawn), and autoraid.log gets the frame rate, the worst frame and the video frames repeated every 10 s. A dungeon's chasing beasts search for at most two ways per server update.
- A dungeon room's pack is one to four beasts now (more likely more the further in); a gatekeeper's room still has its gatekeeper too.
- Every room of a dungeon raid has its pack now (not the entrance, nor the lair, where only the boss is), stronger the further in: before, only 18 beasts were ever placed, so the first rooms and the gatekeepers' rooms had them and the middle was empty. A room cleared and left alone fills again after 3 minutes, so a dungeon can be farmed. (The boss's adds were capped by the same count.) A pack only rallies to its own room, not the one above or below it.
- A dungeon's beasts wake only when you come into their room or hit them (also with a bow or a spell from the corridor), and then they come after you through the corridors and up and down the stairs, as long as you stay within 40 m of their room. Get away and they go back and heal up; if they cannot get at you for 5 s (no way there, or you are up out of reach) they give up healed. They fit through the doorways past the furnishings. The boss stays in its lair, and no other beast goes in.
- /autoraid no longer stands still after the first fight: a way it cannot find (furnishings in a corridor) is tried again past the furnishings, a failed search is not repeated every frame (the game stalled for seconds each time), and after 3 s with nothing to do it moves on (the next room, into the lair, to the chest) and logs why. It starts in a room the corridors lead on from, films in first person (the camera mode is put back after), and writes its log also to autoraid.log next to the game.
- /autoraid finds its way better: it knows which rooms the corridors and stairs join (a room no corridor reaches is left out) and walks room to room, keeping its whole body clear of walls, pillars and placed things and off corners; stuck for a second, it backs off, steps aside, jumps and takes another way around that spot (after five tries an admin teleport). It closes in on a beast until it is well inside the server's reach, faces it from the body (not the camera) and strikes only then. It no longer stops on a key press: only when the player dies, the raid chest has been opened, on /autoraid stop, or when the game closes (its recording is finished first). Timeouts are logged ([autoraid] timeout: ...). A recording without pictures no longer leaves an empty .mp4 and a .wav behind.
- Fixed: the game could stop at startup with "Too many materials": room for 512 textures (was 96; the game has about 160), and the console tells how many are in use.
- Recordings have sound: the game's own music and effects (the mixer's output, nothing else from the computer), in AAC in the same .mp4, kept with the picture on the recording's clock. Muted (Shift+M), the sound still goes into the recording while the speakers stay quiet. When the encoder falls behind, a picture is shown longer instead of left out, so the video keeps its length and stays with the sound.
- Admins: /maxout sets every skill to 99 (990 hit points), fills the health and gives an astralite sword and armour (put on), a sunstone staff and 28 of the food that heals most. /autoraid (or /autoraid record) plays the nearest dungeon raid by itself for a showcase video: after the server confirms the player is an admin it goes into the first room, clears every room's pack and gatekeeper, walks into the lair when it opens, fights Krikkenkakkelkookel, eats below half health and opens the raid chest, turning the third person camera smoothly. It uses the keys and the mouse button a player would, so the server's rules hold. Any key or mouse button, or /autoraid stop, stops it; "record" records the run (from a moment after it is in the first room until the chest is open) into recordings/. Progress goes to the console ([autoraid]).
- The raid's own furnishings: heaps of bones and skulls, floor cages and cages hanging from the ceiling (a skeleton in each), crimson and black banners with a gold horned skull on the walls, and broken crates, about the dungeon's rooms. In the lair a big ornate raid chest stands against the far wall: everyone who fought the boss finds their own reward in it (E opens it; only taking out), every run. With no raid chest there, the reward goes into the bag as before. None of these can be made or placed by players.
- A dungeon raid beast: Vaultwyrm (level 760, aggressive): a drake with antlers, dark scales, a golden belly and wings; the deepest gatekeeper. It lives only in the dungeon raids (the deeper, the stronger); /tp Vaultwyrm takes you into the nearest dungeon.
- A dungeon raid beast: Torchmaw (level 540, aggressive): a huge black boar with an ember mane, quills and a fire-lit maw. It lives only in the dungeon raids (the deeper, the stronger); /tp Torchmaw takes you into the nearest dungeon.
- A dungeon raid beast: Ghoulmantis (level 380, aggressive): a hyena with a mantis's head and scythe arms. It lives only in the dungeon raids (the deeper, the stronger); /tp Ghoulmantis takes you into the nearest dungeon.
- A dungeon raid beast: Bonewarden (level 260, aggressive): a skeletal bull with curled ram horns, bare ribs showing. It lives only in the dungeon raids (the deeper, the stronger); /tp Bonewarden takes you into the nearest dungeon.
- A dungeon raid beast: Cryptgnaw (level 160, aggressive, in packs): a giant crypt rat with bone plates and a scorpion's tail. It lives only in the dungeon raids (the deeper, the stronger); /tp Cryptgnaw takes you into the nearest dungeon.
- The dungeons are raids now. Going down into one fills it: packs of its beasts in its rooms (weaker up top, stronger deeper down) and a gatekeeper on each level, in its biggest room. The boss's room holds only Krikkenkakkelkookel: its doorways are walled up until every gatekeeper is dead, and shut again while it fights. No other beast steps into the lair. The boss stands up to a group (each blow counts less with more players in its room) and calls in beasts of its dungeon at two thirds and at one third of its health. Slain, it gives everyone who fought it a raid reward (five rolls of good loot, straight into the bag), every run (raids can be farmed); its hoard is still there to take with F. A dungeon left empty for 10 minutes is cleared, and comes back whole on the next visit.
- The dungeons are furnished: torches along the walls, braziers in the lair's corners, crates and barrels, and chests in about a third of the rooms, filled again with every new raid. Nobody can take them down.
- The autumn forest turns: its broadleaf trees (birch, oak, maple) wear orange, red, yellow and gold-brown leaves, each tree its own colour, a few still green.
- Smoke rises from the craters of the volcanoes: a column of grey puffs over a kilometer tall, drifting off with the wind, seen from up to 40 km away (the three nearest volcanoes), darker at night.
- Cacti and dead thorn bushes in the desert, a few in the badlands and the savanna (on worlds with biomes): a cactus is a ribbed green column, 1.8 to 3.4 m, with one or two arms; its trunk is solid. Dead bushes are walked through. Neither can be harvested.
- A desert beast: Duneworm (level 420, chimera, aggressive, alone): a giant sand worm with a lamprey maw of ivory teeth, the desert's terror. It lives only in the desert of the far south; /tp Duneworm finds it.
- A desert beast: Giant scorpion (level 175, aggressive, alone or in pairs): a pony-sized amber scorpion with great pincers and a red sting. It lives only in the desert of the far south; /tp giant scorpion finds it.
- Beasts live only in their home biomes: snow beasts in the arctic and the tundra steppe, hot-land ones in the savanna, badlands and desert, jungle beasts (gorilla, tiger, jaguar, cassowary, gaur, ...) in the jungle, the swamp's (hippo, water buffalo, Mirejaw, ...) in the swamp, fire chimeras (Worldspine, Cragtitan, Sunmane, ...) in the ash fields, and the common forest, grass and hill animals in the temperate land, meadows and autumn forest. No warm patches in the temperate land any more. Cave beasts are everywhere. /tp <beast> without a radius searches the whole world, finding the biome first.
- A desert beast: Addax (level 92, skittish, in herds of 3-6): a pale desert antelope with long spiral horns. It lives only in the desert of the far south; /tp addax finds it.
- A desert beast: Rattlesnake (level 58, aggressive, alone): a long blotched snake with an ivory rattle. It lives only in the desert of the far south; /tp rattlesnake finds it.
- A desert beast: Dune scarab (level 33, neutral, in groups of 2-4): a dog-sized beetle with a glossy blue-green shell. It lives only in the desert of the far south; /tp dune scarab finds it.
- A desert beast: Sand lizard (level 19, skittish): a low sandy lizard with an orange back stripe. It lives only in the desert of the far south; /tp sand lizard finds it.
- A desert beast: Fennec fox (level 7, skittish, in twos and threes): a small sand fox with huge ears. It lives only in the desert of the far south; /tp fennec fox finds it.
- A world map: M opens it over the whole screen (Shift+M now turns the sound on and off). The server draws it from the world's seed (relief shading, the land by its kind, water by its depth, snow and ice) in tiles from 1 km to 1 m a pixel, each when first asked for, and keeps them; edits show at the closest zooms. The wheel zooms around the pointer, dragging moves the map. It shows you and which way you look, villages, dungeon entrances (zoomed in) and your own parcels. Zoomed out, each tile is drawn from several samples, so the land stays clean.
- A new spell, Map teleport (Sorcery 52): with the world map open, Shift+click a point up to 5 km away and you go there, onto the ground. A ring on the map shows how far it reaches. It costs 40% mana only (a staff that channels it (diamond or better) in your bag); it can be cast again after 5 s, not within 10 s of being struck, and the mana is only taken when you get there. The server refuses water, someone else's parcel, past 5 km and (with --map-fog 1) squares you have not explored; it never lands you under the ground (dungeons, lairs). Chosen in the spell book (G), or cast with the left button while it is chosen, it opens the map in teleport mode, where a plain click teleports (M or Esc cancels); when it cannot be cast now the reason is said instead. Refusals, the client's and the server's, show on the map.
- Waypoints: click the map to set one, right click to clear it. It stands in the world as a tall beacon, and the screen says how far it is and which way to turn; it clears when you get there.

- Thirteen new meats, from the beasts by their level: a beast of level 5 and over drops the meat of its band instead of plain raw meat (Krikkenkakkelkookel a few of the best). Each takes a Cooking level and heals more, for a player of up to 990 hit points: game meat (beasts 5+, Cooking 5, heals 40), venison (20+, 12, 55), wild steak (40+, 20, 70), hunter's loin (60+, 28, 85), bear haunch (90+, 36, 100), mammoth rib (120+, 44, 115), beastflank (160+, 52, 130), chimera cutlet (200+, 60, 145), titan roast (250+, 67, 160), wyrm steak (300+, 74, 175), behemoth brisket (380+, 81, 190), dread steak (460+, 88, 210) and worldspine fillet (540+, 95, 240). Cooking xp from 150 to 800 a piece.
- Twelve more meats, each from its own beasts whatever their level: hare meat (Rabbit, arctic hare: Cooking 1, heals 25); hedgehog meat (Hedgehog, armadillo, porcupine, meerkat: Cooking 3, heals 30); boar loin (Wild boar, warthog: Cooking 16, heals 62); goat shank (Mountain goat, ibex, takin: Cooking 24, heals 78); elk roast (Moose, reindeer, red stag, Pincerelk: Cooking 32, heals 92); bison hump (Bison, yak, musk ox, water buffalo, gaur: Cooking 40, heals 108); big cat fillet (Lion, tiger, leopard, jaguar, cheetah, snow leopard, lynx: Cooking 48, heals 122); rhino rump (Rhinoceros, hippo, elephant, giraffe: Cooking 56, heals 138); hydrabison heart (Hydrabison (rare beast): Cooking 64, heals 158); Behemoroth marrow (Behemoroth: Cooking 78, heals 192); Thundertusk steak (Thundertusk: Cooking 91, heals 228); Krikken drumstick (Krikkenkakkelkookel (boss): Cooking 99, heals 260). The last three and the hydrabison heart heal a little more than the meat of their band.
- Every meat's picture has its tier's own tint, so the tiers can be told apart in the bag.
- A stove: made at a crafting table from iron ingots, a log and stone (I I / IWI / SSS), and put down from the bag like a campfire, on a house's floor or anywhere. A cast-iron range with a hob, a stove pipe and a fire glowing behind its door, lighting the room a little. Raw food is cooked on it as on a campfire (raw meat or fish on the hotbar, left click it; same Cooking levels and xp) and burns only two thirds as often. An axe takes it down again.
- Cooking sitting down: on a bench or a chair by a campfire or a stove, a left click with raw food cooks it, and you stay seated.
- Melee is easier to land on animals: a blow takes the nearest animal within reach that the view's ray passes within half a metre of (or within 35 degrees of its middle), and a small one right at your feet counts too, so a chicken close below the crosshair is no longer missed. The server allows that reach. Arrows and spells aim as before.
- Food can burn on the fire: 40% at the level it needs, less with every level, none 30 levels above it (by level 99 + 6 for the best). A burned piece is gone and gives no xp. The bag shows what food heals and, for raw food, the Cooking level it needs or how likely it burns.
- Biomes: new worlds (the hotspot generator) are made of regions of organic shapes, tens of kilometres across and blended at their edges, each of a style: temperate land as before, savanna (golden grass, few trees), swamp (flat ground just over the water, pools, willows), badlands (red clay mesas climbing in steps, bare red rock), autumn forest (birch and maple, russet grass), tundra steppe (flattened, grey-green, sparse pines), jungle (thick woods of willow, oak and mahogany), flower meadow (bright, open) and ash fields (grey ash over black rock). The arctic (snow, frozen lakes, glaciers, snowy pines) is now only the northernmost tenth of the world, and the southernmost tenth is a desert of sand dunes, both behind wandering borders. Spawn and the 4 km around it are unchanged. The world map draws every biome in its colours. Hot-land beasts live in the desert, savanna and badlands, snow beasts in the arctic and the tundra steppe, and grass beasts no longer in the desert or the ash fields.
- Volcanoes in the ash fields: a stratovolcano of 400 to 1200 m, steep under the summit and wide at the foot, with gullies and ridges down the flanks and a crater of lava (the rim broken on one side, still above the lake), and lava in some of the gullies, of dark rock and ash. None within 40 km of spawn. They are marked on the world map (an orange peak), and /tp volcano takes an admin to the crater rim of the nearest.
- Skill guides: in the skills panel (U) click a skill to see what each level of it opens, from the game's own tables: what you make (Smithing, Fletching, Herblore, Crafting, gem cutting), the food you cook and what it heals, spells and jewellery (Sorcery), the weapons (Melee), armour (Toughness), bows (Archery), ores, trees, seeds, and for Hitpoints the hit points by level and the creatures by combat level. Unlocked rows are green, locked ones grey; the wheel or the arrow keys scroll. Esc or a click on the guide's title goes back.
- The first foods are the low rungs of the same ladder: frog legs heal 15, cooked chicken 20, duck 25, beef 30, cooked meat 35, cooked fish 50 (they healed 20 to 70). Their cooking xp is unchanged.
- Mountains stand over the old 180 m cut: ground under 180 m is as it was, and what would have been cut flat keeps rising (peaks about 480 m, about 1.5 km in the rare high ranges, the soil thinning to bare rock). The clouds sit at 2200 to 2500 m.

### Servers
- Fog of war on the map, off by default (the whole map is shown): run the server with --map-fog 1 and each player's map is dark where they have not been (squares of 256 m within 384 m of them), kept in <world>.explored.

## 0.34.0 (20.10.2026)

Network protocol 130: clients and servers of 0.33.0 do not talk to this one. A world saved by 0.34.0 (its taller grid) cannot be opened by an older server, which moves it aside as world.terrain.old-size: back it up before going back. Older worlds load with everything at the same heights.

### Game
- 106 new land animals and chimeras, levels 1 to 600, from the hedgehog and the rabbit to the Worldspine: each lives in hotspots on its own kind of land (grass, forest, heights, snow, hot ground, lowland or caves) and comes in herds or packs. The higher its level, the further from the spawn it lives. They fight back, defend their herd and drop what they are made of (meat, leather, feathers or wool, bones) and, by their level, uncut gems, bars, arrows, healing potions and now and then a weapon.
- Two new bows: the wyrmbone bow (x1.9, Ranged 70), dropped now and then by the beasts of level 300 and over, and the Krikken talon bow (x2.0, Ranged 80), from Krikkenkakkelkookel's hoard.
- Krikkenkakkelkookel is level 1000: a fight for a group of the highest levels. It still sleeps in the deepest room of every dungeon.
- Coins: beasts and monsters drop gold coins by their level, and they can be bought with KAS (optional) on the wallet's own COINS page: packs of 10,000, 50,000 and 250,000 coins at 1 KAS a coin (10,000, 50,000 and 250,000 KAS; servers set the packs and price with coin-packs, kas-per-coin and usd-per-coin in parcels.cfg). Coins go in a purse: they take no bag or chest slot, have no stack limit and are never lost to a full bag.
- All 40 bag cells can be filled: the stacks on the hotbar no longer count against the bag (the bag said 40 / 40 SLOTS and refused more with cells still empty). You carry up to 48 stacks between the bag and the hotbar; the purse keeps its own cell and still takes no slot. The title counts the bag's own cells.
- The wallet asks your date of birth (once, for an existing account) and is only open from age 18.
- Sculpture blueprints and a cloning machine: lifting a sculpture off its table also gives its blueprint, a tradeable item with its design, behaviours and bill of materials. A cloning machine (a crafted wood piece) makes a copy of the sculpture from a blueprint, taking the materials from your bag, or draws the blueprint of a sculpture. The bill shows in the bag.
- A dismantler (a crafted wood piece) takes things apart again: a sculpture into its materials, a crafted item into the ingredients of its recipe.
- The chisel's J, K, P and L keys show on the screen at a sculpture.
- The world is 9280 m tall: you can build up to 6079.5 m (was 319.5) and dig down to 3200 m (was 320).
- Admins: /tp <animal or monster> [max radius] goes to the nearest one, or the nearest place it lives; /tp krikkenkakkelkookel to the lair of the nearest dungeon; /tp beasts lists them all with their levels.
- The world is 1024 x 1024 km, 1024 times the ground of the 32 km world (about the size of Egypt). The ground there is generated as before, centered on the same spot, and a saved world loads with its edits, water and drained lakes in their places. Positions are kept in double precision and everything is drawn relative to the camera, so far out (500 km from the middle) bodies, ground and trees are as steady and exact as at the middle; with floats they would have jumped by centimeters. A new player still starts at a random place anywhere in the world.
- Roof boards fill a square between them, as on a village house's gable: hold a roof board flipped over (T, pitch 180, turned the same way as the board below) and aim at a placed board's slope, and it goes into the empty half of that board's place, slope against slope. Before, it went on top of the board with a gap under it. With that half filled, the next board goes on top as before, so the gable end can be built up course by course.

## 0.33.0 (19.10.2026)

Network protocol 119: clients and servers of 0.32.0 do not talk to this one (more kinds of weapon, spells, staffs and jewellery, and the spell book).

### Game
- A spell book, and twenty new spells. G opens the book: every spell by its Sorcery level, the ten gems' bolts and the new ones, with the mana each takes. Click a spell to choose it (the book closes), and your staff casts it (a cut gem in hand still casts its own bolt and is used up). A staff channels the spells up to the next gem's bolt: an opal staff those under level 9, a jade staff those under 17, and so on up to the sunstone staff, which casts them all; with nothing chosen it casts its own gem's bolt as before. The book shows what the spell under the mouse does, what staff it takes, and how long until one with a wait between casts is ready. The line at the bottom of the screen names the spell your staff casts. The new spells:
  - Bolts that do more: Frost bolt (12) slows what it strikes for 4 s (a player runs at 60% of their speed, an animal does everything at that pace); Fire bolt (22) sets it burning, half the strike again over 4 s.
  - Lightning that leaps: Chain lightning (55) leaps on to two more within 8 m, each 70% of the one before; Tempest (94) on to four more within 10 m.
  - Spells that strike everyone around: Fireball (38) bursts where it lands (on someone, on the ground or at the end of its flight) within 3 m; Inferno (78) within 4 m, and sets all there burning; Meteor (85) within 5 m. Frost nova (58) needs no bolt: it strikes and slows everyone within 5 m of you. A burst strikes less toward its edge (half at the edge).
  - Healing: Mend (3) gives back 15% of your health (once every 8 s), Greater heal (68) half (every 12 s), Rebirth (97) all of it and then 2% a second for a minute (every 60 s).
  - Wards, the potions' effects on you: Featherfall (20), Water breathing (27), Regrowth (30, regeneration), Haste (36, swiftness), Stoneskin (47) and Diamondskin (82, super stoneskin). A stronger one already on (from a potion) is not weakened.
  - Teleports: Home teleport (15) to your bed, or the spawn; Town teleport (44) to the nearest village within 4 km (each once every 2 minutes, and not within 10 s of being struck); Blink (65) up to 12 m where you aim, short of a wall or a tree, onto the ground there.
  A spell that strikes trains Sorcery by what it takes, as before; the others give xp by their cost and level (Featherfall 3, Home teleport 9, Rebirth 30). Every spell looks like itself: a fire bolt, a fireball and an inferno trail flames and the ones they strike burn while the burn lasts, a frost bolt trails frost and the ones it chills give off frost, lightning flickers and jumps, and a meteor is only a small glint that calls its stone down. A fireball bursts in a quick bright ring of motes and flames; an inferno leaves a fire burning on the ground it reaches for two and a half seconds, embers rising off it; a meteor's stone falls out of the sky onto where it lands, throws up stone and earth, shakes the view near it and sends a shockwave out along the ground; a frost nova runs out along the ground in frost; chain lightning and the tempest draw a jagged line to each one they leap to. Heals rise round you in a spiral (Rebirth in a great golden one), wards circle you and close in (Haste round your feet, Stoneskin and Diamondskin shedding chips of stone, Water breathing in a cloud), Featherfall drifts down round you like feathers, a home or town teleport shoots up as a column where you leave and comes down where you arrive, and a blink is a puff. Being chilled shows CHILLED with the time left, as a potion's effect does.
- Two metals, three gems and two trees have new names: runite and rune are now astralite (astralite ore, an astralite bar, astralite arms and armour), adamantite and adamant tungstenite; dragonstone is amethyst, onyx obsidian and zenyte sunstone, with their spells (dragonfire is the amethyst blaze, the onyx shadow the obsidian shadow, the zenyte storm the sunstone storm), staffs and jewellery. The magic tree is now the aetherwood and the redwood the giant cedar, with their wood, seeds, bows, boats and everything built of them. Nothing else about them changes: what players carry, wear or have stored keeps its kind, and what is built of magic wood or redwood in a saved world stands as aetherwood or giant cedar.
- A boat goes faster the better its wood and the higher your Seafaring. The wood: pine and birch as before, oak 1.25 times as fast, willow 1.45, cherry 1.55, maple 1.75, mahogany 1.9, yew 2.1, aetherwood 2.4, giant cedar 2.7. Seafaring doubles it from level 1 to 99 (it was half again). A wood gives all of its speed only once your Seafaring reaches the Lumbering level of its tree (oak 15 up to giant cedar 90), and that share of it below. So a pine boat goes 2.6 m/s at level 1 and 5.2 at 99, a redwood boat 14 m/s at 99. Getting in says the boat's wood and its speed for you. A fast boat turns a little faster, not as much faster as it goes.
- Spells can be cast from a boat, rowing it or sitting in it (sitting on a bench or lying in a bed still casts nothing).
- Axes can be made at a crafting table again: their shape (two heads over a two-piece handle) never matched, since the shapes were checked with the empty column beside it. A shape is now checked by its filled part only, wherever it stands in the grid.
- The stone, copper, iron and gold chisels can be made again: their shape was the same as a dagger's (the head over a piece of wood), so the table made a dagger. A metal chisel is now the head beside its piece of wood, lying flat like the wooden chisel's two pieces.
- An empty armour, shield or jewellery slot in the inventory shows faintly, in grey, what goes in it: a helmet, a chestplate, leggings, boots, a shield, a ring or a necklace.
- Jewellery: rings and necklaces of silver or gold, made at a crafting table (a ring from one silver bar or gold ingot, a necklace from three in a V), and a cut gem set in one there (the gem over the piece) to make that gem's ring or necklace: forty of them, from an opal silver ring to a sunstone gold necklace. They are Crafting, as in Old School RuneScape: a plain silver ring at level 1, a silver necklace 4, a gold ring 5, a gold necklace 6, a gem's piece at the level of cutting its gem (a necklace 2 more, gold 3 more). Two new slots beside the armour take a ring and a necklace. A gem's ring brings the mana back faster and a gem's necklace makes spells strike harder, the more the rarer the gem and half as much again in gold: an opal silver ring 10% faster to a sunstone gold ring 82%, an opal silver necklace 4% harder to a sunstone gold necklace 33%. Putting one on takes the Sorcery level of its gem's spell; a plain piece takes nothing and gives nothing. Jewellery does not wear out. Others see the necklace round your neck and the ring on your left hand.
- A new skill, Hitpoints, that levels as in Old School RuneScape: everyone starts at level 10, and every hit that trains a combat skill (Melee, Might, Toughness, Archery or Sorcery) trains it too, a third as much. The hit points are ten times OSRS's: 100 at level 10, 10 more with every level, 990 at 99 (and each level gives its 10 at once). Health now comes back by itself, 10 hit points a minute. At level 10 nothing changes: a blow, a bite and a fall take what they did. Animals above level 10 hit harder in step with their level (a level 12 wolf 1.2 times, a level 20 crocodile twice, the level 100 boss ten times), falls, crushing, drowning and lava take a share of the whole health at any level, food heals a set number of hit points (chicken 30, meat 40, fish 70, frog legs 20) and the healing potion, the salve and the regeneration potion a share of the whole health. The hit numbers, the labels over animals (a cow has 120) and what eating says are in hit points.
- Weapons, bows and spells hit harder with the level, in step with the hit points: Might, Archery and Sorcery make a hit 1 times bigger at level 1, 3.5 at 50 and 6 at 99 (2.5 at 99 before). A fight between two players of the same level takes about three good blows at every level, as it always did at level 1 (at 99 an astralite sword strikes 339 of the 990 hit points; before Hitpoints it was 140 of everyone's 100, a blow and a bit). Animals have more health the higher their level, as much as a player of their level now hits harder, so they take as many blows as before: a wolf 109 hit points (80 before), a griffin 701 (350), Krikkenkakkelkookel 9629 (4000). The xp of a hit is counted as it was, so an hour of fighting gives what it did.
- Stepping into lava and burning to death in it are told again (the message was sent but the game refused it).
- A placed window has its glass: a pane behind the glazing bars, nearly clear with a faint green-blue tint, that mirrors the sky more the more slanting you look at it, catches the sun and shows soft streaks of light. You still see through it from both sides, and it lets the sunlight in. (The window took a glass to make but its opening was empty.)
- Every hit shows how much it took: the number flies off the one struck in an arc, to one side and the next to the other, marked by what struck: a blade's orange slash, an arrow's green chevron, or a spell's three motes circling it in the colour of its gem. A hit that took nothing shows a plain 0. Bigger hits show bigger.
- Over every animal near you: its name, its level and its health, as a bar with the hit points on it.
- A spell aims at the animal or the player under the crosshair, so it meets it in third person too (it aimed at the ground behind, and from the eye passed over it). The bow aims at players further than a blade's reach too.
- A new skill, Sorcery: a cut gem on the hotbar is a focus, and a left click casts its spell where you aim. Each of the ten gems has its own, from the opal's spark (Sorcery 1) through the sapphire's bolt (25), the diamond's lance (50) and the amethyst's blaze (62) to the sunstone's storm (90), each harder than the one before (an opal spark strikes about like a stone sword, a sunstone storm twice a full draw of a good bow). Casting from a gem in the hand uses that gem up, one gem a spell. A staff keeps its gem: made at a crafting table from a cut gem on top of two pieces of wood (any wood), one for each gem from the opal staff to the sunstone staff, it casts its gem's spell (the same Sorcery level and mana) as often as you like. Making one is Crafting, five levels above cutting its gem (an opal staff 6, a sapphire staff 25, a sunstone staff 94), for twice the xp of the cut. Every spell also takes mana, from a tenth of it (opal) to a quarter (sunstone), and the mana comes back by itself (empty to full in 30 s, 20 s at level 99). The line at the bottom of the screen names the spell in hand, and for a gem how many are left. A staff is carried a little in front of you and thrust forward when it casts. In first person a spell (from a gem or a staff) is aimed at the middle of the screen, where a crosshair shows, wherever the cursor is. A spell flies straight and fast as its glowing gem, up to 60 m, one every 1.2 s; it strikes as an arrow does (Sorcery against Defence, harder with the level; a raised shield in front takes it) and trains Sorcery by the health it takes. The mana bar shows under the health while a gem is held or the mana is short of full.
- A stone sword, and three more kinds of melee weapon besides the sword, each of stone or of any of the nine metals: the dagger (a light blow every 0.3 s, reaches 2.5 m), the spear (reaches 4.2 m, a blow every 0.6 s) and the warhammer (a heavy blow every 0.8 s that throws far). The sword stays the all-rounder (every 0.5 s, 3 m). Made at a crafting table: a stone sword is two stones over wood like the other swords, a dagger one stone, ingot or bar over a piece of wood, a spear one over two pieces of wood, a warhammer five round a piece of wood with another under it. Stone arms are Crafting from level 1 and wielded from Melee 1; metal ones take the Smithing and Melee levels of their metal (dagger 1, spear 5 and warhammer 9 above the metal's bar for Smithing). F1 to F4 work with all of them and strike as a sword of the same material. Loot chests now and then hold one.

### Faster
- Levels of detail for the ground: out to five chunks (80 m) it is drawn as before, out to ten in 1 m cells, past that in 2 m cells, a quarter and a sixteenth of the triangles. The hills keep their height (nine in ten points within 5 cm in the 1 m ring, 10 cm in the 2 m one); a dug hole or a thin wall far off is gone until you come near. Grass, flowers, pebbles, mushrooms, sticks and ferns are drawn only in the near ring, the bigger things lying about (stones, boulders, bushes, stumps, logs, bales) out to ten chunks, and the farthest trees are plainer (fewer pine tiers, no extra clumps of leaves). The rings follow you once you are two chunks from their middle, and what changes is built again behind the scenes, the old ground shown until then, a little each frame so the frame rate holds, and the old ground then fades into the new in about half a second instead of jumping. Where two levels meet, a short wall hangs under the edge of the ground on both sides, so no thin line of sky shows through the seam on a far hill. The far render distances (FAR, EXTREME) gain the most. Esc, GRAPHICS, TERRAIN DETAIL sets the rings: LOW (3 and 6 chunks), MEDIUM (5 and 10, the default), HIGH (8 and 14) or FULL (everything as near).
- VSYNC OFF no longer holds the frame rate at the display's refresh rate on AMD graphics cards (their drivers have no mailbox mode, and the game fell back to vsync): it now presents at once instead, which may tear. Turn VSYNC on for a frame rate held to the display without tearing.
- The loading screen stays until the world around you is drawn: the ground, and each column's trees, grass and lake water, where the server puts you. It ended once the ground was there, and the lakes then came a moment later (the bare lake beds showed, with the fish over them).
- After a teleport the trees come in with the ground around you, nearest first, and the lakes with their ground. The trees were made only once the whole view's ground was there, and then the farthest first, so those beside you came last, and a lake's water came with its trees.

### Server
- An admin command to set a skill's level: `/level <skill> <1 to 99> [player]` (`/level sorcery 50`, `/level mining 99 Ann`), or `/level all <level>` for every skill. The skill goes by its name in the game or its Old School RuneScape one (`magic`, `woodcutting`, `attack`), up or down to the start of that level; without a player it is your own. Hitpoints never goes below its starting 10, and lowering it takes off any health over the new whole. `/help` lists it.

## 0.32.0 (18.10.2026)

Network protocol 117: clients and servers of 0.31.0 do not talk to this one (the world is bigger). Worlds saved by 0.31.0 load as they are: every dig, build and pool of water stays where it was.

### World
- The world is 32 x 32 km instead of 16 x 16 km: four times the land. The ground of the old 16 km is the same as before; the new land around it is generated the same way, the raised rim, villages and dungeons now keep to the new edges, and the snowy north reaches on to the new edge.
- The top of the world is at 319.5 m instead of 191.5 m: 128 m more room to build up.
- Ground built up to the top of the world has its top face (it was left open, and a player stood on nothing that showed).

### Game
- Clouds: a layer of them between 130 and 172 m that drifts with the wind (the same sky for every player), lit by the time of day, grey in the rain, darker underneath. They cast shadows that drift over the ground and show in lakes. Mountain tops reach into them, and from high up they are under you.
- High over the ground the ground below is drawn: the terrain around the line from the camera down to the ground is loaded, not only a sphere around the camera, and the fog fades it by its distance from that line. Before, from 190 m up, the screen was all fog.
- The render distance option moves the fog with it: at 14 and 20 chunks the terrain past 165 m was loaded but hidden in the fog.
- The sky below the horizon is the colour of the fog, so from high up the edge of the drawn ground fades into it instead of a dark ring. A faint haze over long distances.
- A crash, or an error the game stops on, is written to `hiili-crash.txt` next to the game: what happened and the call stack (an error also shows in a message box instead of the window just closing). Every build keeps line tables (`-g1`, the code is the same), so the stack turns into files and lines with `addr2line`.
- The game no longer loses its graphics device (and stops) a minute or so into digging. A chunk or its water meshed twice between two frames freed the first mesh while the GPU could still be copying into it.
- When drawing a frame fails, the error says why (for example `VK_ERROR_DEVICE_LOST`), in the message and in `hiili-crash.txt`.

### Server
- The world is saved every 30 seconds instead of every 2 (shutting down and the last player leaving still save at once). What to write is taken between two steps of the game and only the writing goes on in the background, so a save no longer reads the world while it changes (a torn file or a crash), and two saves never write the same files at once.
- Running water takes at most 8 ms of a step. A lake running into a deep pit kept thousands of columns at work, and an idle server ran at 10-15 steps a second instead of 20 for an hour or more; now it keeps its 20, and the pit still fills, more slowly.

## 0.31.0 (17.10.2026)

Network protocol 116: clients and servers of 0.30.0 do not talk to this one (the world comes in areas, terrain edits are packed smaller, and a client says where its own steps took it). Worlds saved by 0.30.0 load as they are.

### Server
- A player joining gets only the world around them, not all of it: what players changed within about 384 m, in areas of 64 x 64 m, nearest first and as fast as their connection takes it. Walking on brings the next areas; an area left far behind is sent whole again on coming back. On a world with 386,000 dug or built voxels and 9,500 objects a join sent 4 to 5 MB at once; now it is the areas around the spawn point, and the server sends at most `--area-rate` kB/s of areas in all (default 6000). Each area is made once and kept until something in it changes.
- Digging, running water, placed and removed objects, doors and sculptures go only to the players who have that area, not to everyone on the server.
- Terrain edits and areas are packed smaller: a voxel takes 2 to 3 bytes instead of 10, a column of running water about 2 instead of 8, an object about 17 instead of 50. A world's changes come to about a quarter of what they were.
- Passwords are checked on their own threads (the hash takes 20 ms on purpose), so 20 players joining a second no longer hold up the game. In a test with 500 players joining at 20 a second, the server kept its 20 steps a second and the players their snapshots throughout.
- A player leaving no longer writes the whole world at once (the save every few seconds takes it), unless they were the last one on.
- More of each tick runs on all the machine's threads: every player's snapshot is made at once on the movement threads, and so are the ground checks for the players' breath, falls and lava and for the animals' targets. A player's step looks only at the boxes near it, not at every placed object in the world.
- Every thread pool is sized from the threads the process may actually use (its CPU affinity on Linux, every processor group on Windows), with no fixed cap: terrain is made ahead of the players on half of them (at most 8 before), logins are checked on an eighth, the client meshes terrain on a quarter (at most 3 before), and `hiili_loadtest` plays its bots on half (at most 8 before). The server says at start how many it uses for what.
- A player is told of another (its name and look) when that one first comes into view, not of everyone at once when joining, and nobody is told of a newcomer until they see it. With a thousand on the server, a join was a thousand messages each way.
- The boxes players bump into are kept up to date one object at a time, not made again for the whole world each time anything is placed or taken (a loot chest turning up near someone did it several times a second).
- A village is put up over a few seconds, fifty pieces a tick, once the ground under it is made (on the terrain threads), instead of all at once on one tick (half a second). Coming back to a village that stands already only puts up what is missing. Loot chests also wait for their ground.
- Walking costs the server less. The game tells the server where each step on foot took the player (it works that out anyway, to show it at once); the server takes that when it checks out (on the ground before and after, no farther than the keys go, the body fits there, the feet on something) instead of working the step out again, and every tenth one it works out anyway and compares. A player whose steps do not bear out is worked out by the server for a while. Jumps, falls, water and players close together are always the server's to work out. A player standing still is not worked out at all until something near them changes. With 200 predicting bots, 62% of the steps were taken from the bots and 9% skipped standing still.
- `hiili_loadtest --predict`: the bots work out their own steps too and tell the server, as the game does.
- The game no longer waits for the network: what a tick sends is handed to the network thread at its end, in one go, instead of each message waiting its turn for the network library while that thread sent everything queued for every player. With 700 players the tick spent a quarter of its time waiting so; now none, and the players got their full 20 updates a second again.
- Players no longer drop when the server sends more than the system lets it queue. On Linux a full send buffer made the network library stop for that turn before reading what the players sent, their acknowledgements among them, so it sent everything again and the players timed out (585 of 1000 bots on a server with the default 4 MB cap). A full buffer now only loses that one datagram. The server says at start what socket buffers it got and warns below the 16 MB it asks for; `hiili-server-linux.sh` says how to raise the cap (`net.core.wmem_max`, `net.core.rmem_max`).
- A thousand players from one machine no longer lose half their connections on a big Linux server. Their packets were dropped by the server's network card before anything else saw them: its receive ring (a Broadcom's 200 places of 2047) filled while every processor was busy making terrain and the kernel took the packets off the card too late. The threads making terrain now run below the others (nice 10; below normal on Windows), so the kernel's network work and the tick come first, and `hiili-server-linux.sh` raises the card's receive ring to its most at every start. `--stats` also shows the network thread's load and the players it is losing (throttled, not heard from, not acknowledging), and on Linux the socket's receive queue; `hiili_loadtest` says how long a dropped bot had heard nothing.
- `--stats` shows how the tick spends its time, part by part (receiving, movement, vitals, animals, loot chests, villages, the ground and water, snapshots, areas), in milliseconds a second.
- A player joining no longer stops the server for half a second (on a world with about 93,000 dug or built voxels). Working out which voxels differ from the generated ground went through every edited chunk on every join, every save and every leave. Now each chunk is worked out again only after it changes, so a join takes about 35 ms and the server keeps up with 20 joins a second.
- `--max-clients` defaults to 4095, the most ENet allows, instead of 16. A server started without it no longer quietly ignores the 17th player.

## 0.30.0 (16.10.2026)

Network protocol 114: clients and servers of 0.29.0 do not talk to this one (herbs, potions, seeds, the leveller, roof boards and talking to people are new, the weather carries the lakes that have drained, and every client builds the village ground from the seed). Worlds saved by 0.29.0 load as they are, with none of Aino's jobs done.

### Aino
- The first NPC. She stands a few steps east of the spawn pads (golden skin, chestnut hair in a bun, a red shirt and brown trousers) and turns to face you when you come near. Her name, AINO, floats over her head. Walk up to her and the game says to press E.
- Press E within reach to talk. A door, a chest, a bench, a bed, a horse or a boat you are aiming at still takes E, and so does a chest or a crafting table standing next to you. She offers three trades, as often as you like, each a little worse than making the thing yourself: 8 feathers for 4 arrows, 2 raw chicken for 1 cooked chicken, 4 copper ore for 1 copper ingot.
- Three jobs, once each: A PILLOW OF FEATHERS (20 feathers for a pine bed), SUPPER FROM THE LAKE (5 roach for a copper sword), FOR THE SMITH (8 iron ore for an iron pickaxe). The world file keeps which you have done, one "quest" line per player, and a server cluster sends that with the rest of the player. An older world has no such lines, so every job is still open.

### Villages
- The seed picks spots for villages, well away from the spawn pads: dry ground, not a cliff or a peak, and not on top of a dungeon. The server puts the buildings down when a player comes within about 180 m, and they save with the world.
- Each village is its own. The seed picks the plan, the woods, the sizes and which buildings are two or three storeys. A hall, a workshop, a market stall and houses stand around a green, some turned toward it, with a well or a shrine, a gate, a fenced garden, a woodpile, a campfire, a notice board, benches, fences, crates, barrels and lanterns. The hall has a crafting table anyone can use.
- Houses are wide, divided into rooms with doors between them. A house of two or three storeys has stairs inside, and the ceiling over them is open so they can be climbed.
- The roofs are roof boards, a new crafted piece, from the eaves up to the ridge. The gable is the ends of those boards, closed. Five of one wood make two boards.
- The ground is not flattened. Each building is set onto the slope under it, and the snow or the soil meets the bottom of the walls and runs a little past them, so a house does not hang in the air or sit in a hole. Trees do not grow on the plot. One you plant still can.
- Saimi, Onni, Helmi, Taavi, Aune, Eero, Lilja and Toivo walk the open ground around the buildings. Press E next to one to hear what they say. They do not trade. Coming within about 40 m says whose village it is. Once a session, if the nearest village is within about 2 km, the game points toward it.
- An admin's `/town` teleports to the village nearest the spawn.

### Herbalism
- A new skill, Herblore as in Old School RuneScape. Herbs grow wild as plants that fit their biome, the same for everyone, and grow back after picking. Picking is checked by the server and respects parcels. A plant follows the ground: dug away, buried, roofed, under water or under a placed object it is gone, and it comes back when the soil does. Digging no longer turns up herbs.
- Nineteen herbs: guam, marrentill, tarromin, ranarr and snapdragon, then sunpetal, heartroot, skyreed, emberleaf, hushbloom, springfern, windthistle, granitecap, mirewort and barkmoss, and the rare frostlotus, cinderheart, duskvine and glimmercap.
- Glass makes three vials at the crafting table (`G_G / _G_`). A herb over water over a vial makes a potion. Each potion takes its Herbalism level (3 to 96) and gives its xp. Twenty-nine potions: melee, might, toughness and archery (the level counts 3 + 10 % higher), swimming, fire resistance, healing, regeneration, featherfall, sanctuary (nothing attacks you until you attack), leaping, swiftness, stoneskin, water breathing and lumberjack (each axe stroke counts twice). Some take two herbs and do several things at once: greater healing, battle brew, hunter's draught and deepwater draught. From level 62, stronger ones: super healing, super regeneration, super stoneskin, extended sanctuary, titan's leap, gale swiftness, super battle brew, elixir of life, warlord's draught and wanderer's elixir. There is also a herbal poultice, eaten like food.
- Hold the left button with a potion on the hotbar to drink it. The empty vial comes back. The server starts, times and ends the effect, and the HUD shows what is on and for how long.

### Farming
- A new skill. A felled tree or a picked herb drops its seed three times in ten. Select a seed and left click soil to plant it. Planting takes a bucket and 0.2 m³ of the bag's water. The seed comes up as a sprout everyone sees and grows into its tree or herb plant: a herb in 2 minutes, a common tree in 4, a rare one in 6. Planting and the seed growing up both give Farming xp. Each seed takes a Farming level: a tree the Woodcutting level that chops it, a herb the level of OSRS's herb seed.
- Planting aims from the camera as far as digging and placing do, so it works in third person. Every refusal says why in the chat.

### Building and the ground
- The leveller, a new tool (`WWW / WMW / _W_`, wood and rock). Hold the left button on the ground to flatten it toward the height first aimed at.
- Lie down in your bed and you respawn beside it. The spawn point is saved per player.
- Sculptures have nine more behaviours: mirror, flip and turn back on E, always lit, always bob, E for anyone in a parcel, sit on E, and push next or pull next on E (moves the statue it touches, or the next one along, a metre).
- Placing objects is snappier.
- Placed ground fills a voxel only up to what a placed piece leaves free, so soil reaches an object but never goes through it. A sideways slide does not top up a voxel inside one.
- Digging with a full bag says the bag has no room instead of "Nothing to dig here".

### Water
- Hold the right button still with a bucket to pour water as a steady stream. You and the players near you see it fall from the bucket's rim to the ground.
- Poured water runs. It runs downhill, finds its level in a pool, raises a pond it runs into and falls over an edge as a waterfall, which can be swum in and climbed. A thin trickle runs as one rivulet rather than spreading over a slope, and a film too thin to run soaks into the ground.
- A lake can be drained. Dig a channel out of it and the water runs away, and the lake sinks, the shallows going dry first. Water poured or running into it raises it back up to the level of the lakes, never over. Rain fills a drained lake back up, and `/regen` does at once. A lake bigger than 4 km² is too big to drain.
- Waves on lakes and ponds. The lake surface reaches at most 5 cm up into sand and soil.

### Animals
- Animals collide with placed objects: walkers go round, flyers go over.
- A sprinting player can outrun the hunters (wolf, cow, chimera, manticore and a griffin's dive all at most 6.1 m/s, against a sprint of 6.4). Dolphins, sharks and Scylla are capped at 90 % of a boat's top speed.
- Nothing that hunts players spawns within reach of a placed light (a torch or lantern 12 m, a campfire 14 m). This covers wolves, crocodiles, chimeras, manticores, griffins, sharks, whales, octopuses and Scylla. A torch-lit cave stays free of new chimeras, and a lit camp gets no new wolf pack. Ones already about can still walk in.

### Skills and items
- Skill names shown to players are now Melee, Might, Toughness, Archery, Lumbering, Herbalism, Bowyery, Forging, Carpentry and Seafaring (they were Attack, Strength, Defence, Ranged, Woodcutting, Herblore, Fletching, Smithing, Construction and Sailing). Saves are unchanged.
- The skills panel text is smaller, and the panel is sized to fit it.
- Eating takes 0.4 s instead of 1.2 s. Eating and drinking are on the left button.
- A new item goes to a free hotbar slot before the bag.
- The bucket you hold shows what it would pour, to you and to other players. An iron bucket pours carried lava first, a plain one water.

### Faster
- Rendering keeps up when the world has a great many placed objects.
- After a terrain edit the server checks only the torches near it, not every torch in the world.

## 0.29.0 (12.10.2026)

Network protocol 91: clients and servers of 0.28.0 do not talk to this one (snapshots are smaller and hold only the players near you, a shot names its bow, and what a hand holds is two bytes). Worlds saved by 0.28.0 load as they are.

### Combat levels
- Attack, Strength, Defence and Ranged work as in Old School RuneScape, with effective levels (the level + 8, + 3 for the skill your combat style favours, + 1 each for controlled). Attack, or Ranged for an arrow, against the Defence of the one you hit decides how much of a blow lands: all of it at equal levels, up to nearly twice as much far above, as little as a twelfth far below. Strength makes a melee blow up to 2.5 times harder at level 99, and Ranged an arrow the same. This replaces the old +20 % Attack, +40 % Strength and -30 % Defence.
- Animals have levels for this too, both for how much of your blow lands on them and how much of theirs lands on you: farm animals and birds 1, horse 5, dolphin 8, eagle 10, wolf 12, octopus 15, unicorn 18, crocodile 20, shark 25, whale 30, chimera 40, griffin 50, Scylla 55, manticore 65, Krikkenkakkelkookel 100. Fighting what is far above you hurts.
- Armour lasts five times longer: copper 200 hits, gold 300, iron 400, up to rune 1200.

### Bows
- A bow of every wood: three of one wood with the leather (`_WL / W_L / _WL`) makes a bow of it. Pine, birch or mixed woods make the plain bow; oak, willow, cherry, maple, mahogany, yew, magic and redwood each make their own, its limbs the colour of the wood, and everyone sees which you hold.
- A better bow strikes harder (oak 1.1 times the plain one, up to redwood 1.8), takes a Ranged level to shoot (oak 5, willow 20, cherry 25, maple 30, mahogany 35, yew 40, magic 50, redwood 60) and a Fletching level to make, as OSRS's shortbows: oak 20 (33 xp), willow 35 (66.5), cherry 40 (75), maple 50 (100), mahogany 55 (110), yew 65 (135), magic 80 (166.5), redwood 90 (200).
- Loot chests now and then hold one of the better bows.

### Experience at old school rates
- Every skill checked against the hourly rates of Old School RuneScape. Doing it without a pause, roughly:
- Attack, Strength and Defence: 10 xp for every bit of health a blow takes (a player has 1), nothing past what the target had left: about 19k xp an hour at level 1 with a copper sword, 50k at 50 with steel, 100k at 99 with rune. It was some 650k an hour at level 1.
- Ranged: the same 10 xp per health: about 15k an hour at level 1 with the plain bow, 45k at 50 with a magic bow, 67k at 99 with a redwood one.
- Mining: about 11k an hour at level 1 with a wood pickaxe up to 37k-39k from 55 with a gold one (was 330k-470k). Gems are rarer: about one full hit in 1000 in rock and one in 250 in ore (it was one in twelve).
- Fishing: a fish gives 30 xp (common), 90 (uncommon), 250 (rare) or 700 (legendary), and the higher your level, the more often the rarer fish bite: about 12k an hour at level 1, 26k at 50, 42k at 99.
- Cooking: four times the xp (a fish 80, beef 160): about 50k-65k an hour at level 1 and 90k-120k at 99.
- Construction: a piece gives one and a half times the Woodcutting xp of the wood in it (a pine wall 9, a yew one 63, a redwood one 137). A piece you took down gives no xp when you put it up again.
- Sailing: 3 xp a second of rowing at level 1, up to 25 at 99 (was 2 at every level).
- Sculpting: 2 xp for every stroke of the chisel that changes something, however big the brush (it was per cell, and filling and carving the same block gave millions an hour).
- Crafted bars, swords and armour of the newer metals, and bows, now say "Crafted" when made, not "Found".

### Faster
- Walking holds 180 frames per second: terrain is meshed on worker threads and nothing waits for the graphics card (crossing a chunk border used to drop to 20-40 fps for a second or two since the caves). Caves are worked out 2.4 times faster, the same terrain as before.
- Snapshots are 5 to 10 times smaller and hold only the players near you (the nearest within 150 m, at most 64; far ones less often), with the animals in the same packet.

### Servers
- Server clusters: several servers play one world, and players on different servers see and meet each other (`--cluster`, `--node`, `--cluster-key`). Each server runs its own players and animals; server 0 runs the weather, water, loot chests, bosses and parcel sales and sends a joining server the world.
- A server keeps up with hundreds of players: players move on every thread (`--threads`), the network thread reads until the socket is empty, terrain reads are cached, placed objects are kept in a grid and have no limit by default (`--max-objects 0`), and up to 4095 players can join (`--max-clients`). `--stats` shows how busy the tick is.
- `hiili_loadtest` connects many headless players to a server and reports their round trips and snapshot rates; `hiili_clustertest` checks a cluster end to end.
- `run-multiplayer.ps1`: the server listens on all addresses by default, so other machines can join; `-Bind` picks one.

## 0.28.0 (11.10.2026)

Network protocol 87: clients and servers of 0.26.0 do not talk to this one (the animals now carry their health, cooking and eating are new requests, experience is now synced, snapshots carry what a player rides, birds fly, and a character's look carries its body).

### Hiili
- The game is now called Hiili (it was TerraForge): the window, the login screen, `Hiili.exe` and `HiiliServer.exe`, the scripts (`hiili-linux.sh`, `hiili-server-linux.sh`), the CMake option `HIILI_BUILD_CLIENT` and the environment variables `HIILI_PASSWORD`, `HIILI_KAS_API` and `HIILI_DATA`. The files next to the game have the new name too (`hiili-wallet.json`, `hiili-login.txt`, `hiili-options.txt`, `hiili-inventory-*.txt`): the old `terraforge-` ones are renamed when the game starts, so wallets and settings carry over.
- A loading screen after the login: HIILI, and a bar for how much of the ground around you is ready, instead of the login screen standing still.

### Caves and monsters
- Caves: winding tunnels and large caverns under the ground, cut in stone only (so they do not cave in), with a few mouths that open to the surface. `/regen [radius]` (admin) puts the ground around you back to generated terrain.
- The first chimera (network protocol 83): a lion's body, a goat's head on its back, a snake's tail and small wings. It spawns wherever there is no light (under a roof, in caves and dungeons), at any hour, and hunts players.
- Two chimeras guard the room of the Krikkenkakkelkookel in each dungeon (they come back with the boss).
- The manticore, a second chimera (protocol 84): a bull's body, a bearded face, bat wings and a scorpion's tail. It lives deep underground (25 m of ground over it), by itself, and stings hard.
- Scylla, a third chimera that lives in water (protocol 85): a long sea body with three dogs' heads and tentacles. It lurks in deep water (seldom), goes for players near the water and hunts dolphins and ducks.
- The griffin, a fourth chimera that flies (protocol 86): an eagle's head, wings and forelegs on a lion's body. It circles over high ground, dives on players and small animals, strikes and climbs away.
- Animals and monsters no longer spin on the spot trying to reach somewhere they cannot: they turn the same way round an obstacle every time, face half way round when they turn aside, and give up a chase or a walk that gets them nowhere for a second and a half (then rest, and do not hunt again for 8 seconds).
- Loot chests: wooden chests lie around the world at places the terrain generator decides from the seed (about one 48 m square in five has one). A chest is put in when a player comes within 100 m, on dry ground and not in a safe parcel. Each holds two to five finds: cooked meat, arrows, bars, uncut gems, swords, armour, a bow or a shield, the better kinds seldom. They are ordinary chests: take what you want.
- Monsters and aggressive animals also attack other animals: a chimera goes for anything that walks, a wolf (at night) for chickens, sheep, pigs, ducks and frogs, a crocodile for small animals and cows, a shark for dolphins. The prey runs.

### Characters
- Female characters. The character screens (after the first login, and CHARACTER in the menu) have a new first row, BODY: MALE or FEMALE. A female body has its own face (lashes, arched brows, fuller lips), a narrower waist with a bust, slimmer forearms and smaller shoes; the shoulders are as wide, so armour, tools and the bow sit the same. RANDOM picks either.
- Two new hair styles for everyone: PONYTAIL and BUN.
- The world file keeps the body in a "look2" line; an older "look" line still loads, as a male body.

### Gems
- The gems of Old School RuneScape: opal, jade, red topaz, sapphire, emerald, ruby, diamond, dragonstone, onyx and zenyte. Mining rock, coal and ore with a pickaxe sometimes turns one up (ore more often than plain rock; the rarer the gem, the rarer the find). Dragonstone needs an iron pickaxe, onyx and zenyte a gold one. Gems stack in the bag and chests like other loot.
- Mining turns gems up uncut (network protocol 87). Hold the chisel and press the left button away from a sculpting table to cut one (hold it to keep cutting, one about every 1.2 s, faster with a better chisel); it goes for the best gem your Crafting level allows. Each gem takes its OSRS Crafting level and gives its xp: opal 1 (15 xp), jade 13 (20), red topaz 16 (25), sapphire 20 (50), emerald 27 (67.5), ruby 34 (85), diamond 43 (107.5), dragonstone 55 (137.5), onyx 67 (167.5), zenyte 89 (200). Gems already cut in bags and chests stay cut.

### Metals
- More of the metals of Old School RuneScape. New ores in the rock, deeper the better: tin (2.5 m, a stone pickaxe), silver (6 m, iron), mithril (12 m), adamantite (20 m) and runite (35 m), the last three needing a gold pickaxe. New bars made at a crafting table: bronze (copper ore, tin ore, coal), steel (iron ore, two coal), silver, and mithril, adamant and rune (three ore and three, then six, coal). Ores can also hide gems, and they earn mining xp.

- Swords and armour (helmet, chestplate, leggings, boots) of the new bars, crafted like the older ones (sword: two bars on a wooden grip). Each is stronger than the last: bronze, silver, steel, mithril, adamant and rune, a full set of rune taking 75 % off every hit and lasting 240 hits a piece. The armour worn is now sent in two bytes.

### Melee skills
- Strength and Defence, with Attack the three melee skills. Strength makes every blow land harder (up to 40 % at level 99, Attack adds up to 20 %), Defence takes up to 30 % off every hit you take, on top of armour.
- Combat styles, as in Old School RuneScape: press H (Shift+H the other way) to pick what a landed melee hit trains: accurate (Attack), aggressive (Strength), defensive (Defence) or controlled (a third of the xp in each). The skills panel (U) lists the four with the one in use marked, and the sword's hotbar line shows it.

### Smithing
- A new skill, as in Old School RuneScape. Smelting ore into an ingot or a bar, and making swords, armour, the iron shield, metal pickaxes, axes, chisels and buckets at the crafting table, now gives Smithing xp instead of Crafting xp (everything else made there is still Crafting). The skills panel (U) lists it under Mining. The world file saves it, and every skill after it, in an "xpn" line that starts with how many skills it holds, so a new skill only makes it longer (an "xp3" line, which held Smithing alone for one version, still loads).
- Smelting takes a Smithing level and gives the OSRS xp: copper and bronze 1 (6.2 xp), iron 15 (12.5), silver 20 (13.7), steel 30 (17.5), gold 40 (22.5), mithril 50 (30), adamant 70 (37.5), rune 85 (50).
- Smithing an item takes its metal's level (bronze and copper 0, then where its bar is) plus the piece's OSRS bronze level: sword 4, helmet 7, leggings 16, chestplate 18, shield 12, pickaxe 5, axe 1 (boots 10, chisel 2, bucket 1), never above 99; so a rune sword takes 89 and a rune chestplate 99. It gives the metal's xp for every bar used: bronze and copper 12.5, iron 25, silver 30, steel 37.5, gold 45, mithril 50, adamant 62.5, rune 75. Under the level the crafting window says what it takes, and the server refuses it.
- A higher Smithing level works the table faster for metalwork, as Crafting does for the rest.

### Fletching
- A new skill, as in Old School RuneScape: making wooden gear at the crafting table gives Fletching xp instead of Crafting xp, and some of it takes a Fletching level. Four arrows: level 1, 10.5 xp (four bronze arrows' shafts, headless arrows and tips). The bow: level 5, 10 xp (a shortbow cut and strung). The wooden shield: level 27, 50 xp (an oak shield). The fishing rod (6 xp) and the wooden pickaxe, axe and chisel (2 xp a piece of wood) from level 1. Under the level the crafting window says what it takes, and the server refuses it; a higher Fletching level works the table faster for these.
- Planks, furniture and the other wood pieces, and the stone tools, are still Crafting.
- The skills panel lists Fletching under Woodcutting; "U: CLOSE" moved up to the title row to make room.

### Level requirements
- Ores take a Mining level: rock, coal, copper and tin 1, iron 15, silver 20, gold 40, mithril 55, adamantite 70, runite 85 (the pickaxe tier they need still counts). Under the level the aim marker stays red and the server says what it takes.
- Armour takes a Defence level to put on and a sword an Attack level to wield (below it the blow is a fist's), as in Old School RuneScape: copper, bronze and iron 1, silver and steel 5, gold 10, mithril 20, adamant 30, rune 40.

### Sound
- Every effect made over, softer and less like an old console, still synthesized on the client (no audio files). Wood and stone ring in their own tones when struck (chopping, building), digging and footsteps are a crunch of grit, the animals have throats and mouths (a cow's "mmoo" opens up, a sheep's bleat quavers, a horse whinnies and snorts), and no two digs or steps are quite the same.
- New sounds of their own for things that borrowed another's: the duck quacks, the crow caws, the frog says ribbit, the eagle cries, birds' wings flutter as they take off, and the boss roars. The sword swishes, the bow twangs (higher at a full draw), an arrow strikes home with a thunk, being hit is a thump, eating is three bites, and a level up, a good catch or a kill play three rising notes.
- The HUD's click is a soft marimba tick, and "can't do that" two gentle falling notes instead of a buzz.
- A pick on rock is a short dull tick with chips, not a ringing clink: it is heard several times a second while mining.
- An echo: a little air round every sound outdoors, far sounds more echo than sound, and a long dark echo underground.
- Nature: wind that comes and goes, birds by day (most at dawn and before dusk), crickets and now and then an owl at night, drips in caves. Rain is softer, and muffled under a roof.
- Music: now and then a short, quiet piece on kalimba and soft keys (major by day, minor at night and under ground), then a long quiet.
- Esc, SOUND: sound on or off (M still toggles it), the volume, and the music and the nature sounds each on or off. Kept in terraforge-options.txt.

### Video
- Record the game from the menu (Esc, RECORD VIDEO / STOP RECORDING) to `recordings/*.mp4`, 60 frames per second, encoded by ffmpeg on the graphics card when it can. The menu is never in the video; the HUD is in it, unless Options, Display, HUD IN VIDEO is turned off. Needs ffmpeg (Windows: `winget install Gyan.FFmpeg`).

### Food
- Health no longer comes back by itself: eat to heal. Leaving the server and joining again does not heal you either.
- Campfires: crafted from wood and stone (`_W_ / WWW / SSS`) and put down like a torch (an empty hand right click, X / Delete, or an axe or pickaxe swing, picks it back up); they give light. Select raw chicken, beef, duck, frog legs or fish on the hotbar and left click a campfire to put one piece on the fire: it turns over the flames and is cooked after 4 to 8 seconds, if you stay by the fire. E at a fire with your own piece on it takes it off before it's done. Everyone near sees it roasting.
- Cooked food: put it on the hotbar and hold the right mouse button for 1.2 seconds to eat one piece; press again for the next. Cooked beef gives back 40 % health, duck 30 %, chicken 25 %, fish 20 % and frog legs 15 %.

### Animals
- Sheep, wolves, horses and unicorns. Unlike the old animals they do not come everywhere: each lives in hotspots of its own and comes by the time of day. Sheep and horses come by day in herds, wolves at night in packs (by day only in the heart of their woods), and the very rare unicorn only at night in a few glades.
- Sheep and horses flee when hit. Wolves fight back like cows, the whole pack joins in, and at night they hunt players who come close (not inside a parcel).
- Pigs root about near the players like chickens and cows, and run squealing from a blow.
- Crocodiles at the water's edge: they lie on the shore, wade and swim, and go for any player who comes close, day or night.
- Life in deep lake water: pods of dolphins that whistle and leap away when hit; sharks with their fins out of the water; rare whales in the biggest, deepest water, whose slow tail slaps knock you back; and octopuses on the bottom that grab and pull in swimmers. Sharks, whales and octopuses go for anyone who comes into the water near them.
- New loot: wool (sheep), bones (wolves), a unicorn's horn, and raw meat (sheep, wolves, horses, unicorns, pigs and crocodiles), which cooks on a campfire into cooked meat (35 % health). Crocodiles also drop leather.
- Birds: flocks of crows wheel over the land by day, come down to peck in the open, and take off when you come near or one is hit; eagles, fewer and bigger, soar much higher in wide slow circles and seldom come down. At night they come down and sit it out. In the air only an arrow reaches them (one kills a crow, an eagle takes about two) and a bird shot dead falls to the ground; down on the ground a sword reaches them too. Crows drop feathers and sometimes raw meat, eagles more feathers and raw meat.
- Riding: E at a horse, a unicorn, a cow or a pig gets on, W A S D ride, Shift gallops, Space jumps and E gets off. Unicorns are the fastest, cows the slowest. A cow's ram throws you off.

### Combat
- The first boss, Krikkenkakkelkookel, sleeps in the deepest room of every dungeon: antlers, a dragon's body, pig's hooves, a pony's tail, camel's humps, eagle's wings, octopus tentacles round its neck and a snake's eyes. Its charge, quake, tentacle lash, wing gust, burning gaze and tail swish each come from one of its parts and have a wind-up to see; enraged under half its health it also leaps. Arrows glance off its scales. A health bar shows while it is awake near you, and everyone who fought it takes a share of its hoard.

## 0.26.0 (7.10.2026)

Network protocol 65: clients and servers of 0.25.0 do not talk to this one. Worlds saved by 0.25.0 load as they are.

### Combat
- Swords of copper, iron and gold (two ingots on a wooden grip). Left click swings, holding it keeps swinging; F1 to F4 use the sword's skills: lunge, whirlwind, heavy blow and guard, each with its own cooldown.
- Armour: a helmet, chestplate, leggings and boots of each metal. Put them on in the armour slots beside the bag; a full set takes 20 % (copper), 35 % (iron) or 50 % (gold) off every hit, and every hit wears the pieces down until they break. Others see the plates on your body.
- Bow and arrows. Hold the left button to draw, let go to shoot; the longer the draw, the farther and harder. Arrows drop as they fly, stick in the ground, trees and buildings, and walking over a stuck arrow picks it back up.
- Aiming the bow: while drawing, the mouse turns the view and you aim with a crosshair; the view zooms in, a dotted arc shows the arrow's flight and a marker where it lands. In third person the camera moves in over your right shoulder.
- Shields, wooden and iron, in their own slot under the armour. Hold Q (or the middle mouse button) to raise one: hits from in front take 60 % or 80 % less, arrows from in front are stopped, and you walk slower. Shields wear down and break like armour.

### Fishing and water
- Fishing rods: cast the float onto water, strike when a fish bites (not at a nibble) and fight it in: hold to reel, ease off when it runs. Drawn gauges show the line's tension and the reeling.
- Twelve catches: roach, carp, pike, perch, bream, trout (more in the rain), eels (at night), catfish, golden carp, the rare sturgeon of deep water, old boots and pearls.
- Life in the water: schools of fish, lily pads, reeds, dragonflies by day, fireflies at night, fish leaping. Fish, ducks and frogs come near water the way other animals come on land.
- Ducks and frogs are animals: hit them and they flee, kill them for raw duck, feathers and frog legs.
- Rowing boats: crafted from wood, put down on water, E gets in, W A S D row, and you can fish from one. Two can sit in a boat: the rower and a passenger at the bow.

### Building and crafting
- New furniture and fittings in every wood: table, bench, bed, window, barrel and lantern (which gives light).
- Sit on benches and stools, lie in beds.
- Storage chests; storey-high walls and doors that open and close with E; stairs that climb a storey.
- Notice boards: pin written notes for passers-by, or post trade requests that others fill and you collect, even while you are away.
- Item numbers widened to two bytes: room for many more items and pieces.

### Sculpting
- A sculpting table and a chisel: the left button adds the chosen material (Z / C or a middle click picks it), X carves.
- Sculptures can turn, light up, spin, swing open like doors, or pass E on to their neighbours.
- Lift a finished sculpture off its table, carry it as a named item (in chests and trades too), and put it up as a statue; a pickaxe takes it down again.

### World
- New terrain generator for new worlds: hot spots, long rivers, lakes raised over the sand flats of the plains.
- Snow and ice in the north and on high peaks; more trees, no clutter on water.
- Floating water rests on the voxels below it; chips of ground with nothing under them fall.

### Land parcels
- Land parcels bought with KAS from your own wallet: the server checks the payment on the chain, and only the owner digs and builds inside. Nobody fights in a parcel.
- Parcels are priced in USD (following the KAS/USDT price, can be turned off in parcels.cfg); a bought parcel can extend your active one, and your own circles can be joined into one area.

### Controls and feel
- Crouch on Left Ctrl, sprint on Shift while moving.
- A first-person hand that holds the selected item; tools point toward the crosshair, the bucket hangs from its bail.
- Aim markers for the empty hand, the axe and the chisel.
- Destroy items in the inventory with Delete (or X), twice to confirm.
- The held tool stays in the hand while walking sideways.

### Fixes
- Worn armour is no longer lost when the server restarts.
- Fishing rods and fish no longer turned into other items (desks, oak plinths) after new items were added.
- Parcel buying: a failed broadcast no longer blocks the payment.
- Stairs, doors and placed pieces: fixes to snapping and collision.

## 0.25.0 (6.10.2026)

- Non-custodial KAS wallet (keys, BIP39, chain and network client).
- Crafting, with new textures (crafting table, pillar).
- Face-to-face placement snapping.
- Smoother terrain: softer small hills, rock outcrops, broad soil swells.

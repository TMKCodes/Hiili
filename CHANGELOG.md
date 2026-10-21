# Changelog

## Trees redrawn low-poly: tapered faceted trunks with flared roots and branches, crowns of lumpy faceted clumps (per kind: slim birch, broad cherry and mahogany, willow strands, aetherwood specks), pines and giant cedars in drooping faceted tiers (snow caps in the cold), each tree leaning and arranged its own way. About 260-420 triangles near (was ~85-230), 70-95 past the nearest ring.

## Field of view 110 and 120 in the options (saved values load, clamped 30-120); above 100 the first-person hands and held item are spread out and grown to look as at 100.

## Walking animations: animals and monsters swing their legs about the hips (knees bend on long legs as they lift), trot when walking and gallop when running, feet planted while standing (no sliding: the step follows the distance gone), body rides on the legs with a little roll (walk) or pitch (gallop), heads nod, tails sway (more on crawlers like the Duneworm), and they breathe standing still; two-legged ones step by turns, six or more legs in alternating sets; birds' legs swing from the hip; the boss's legs push back evenly while planted.

## Feet only where a leg has none of its own (no extra hooves or claws on authored hoof caps: camel, goat, elk, rhino, elephant, ...).

## Legs fixed: no knee blocks; a leg is never thinner than its old box (95 % at the foot, 106 % at the top), so upper and lower parts meet flush; feet are flush hooves (grazers) or claws (level 40+); cow and sheep legs thicker; saddle parts stay flat.

## Beasts redrawn with more shape: rounded bodies and heads, tapered legs, horns and tails that swell to a point, faceted eyes with a glint, shading darker underneath; added knees, claws (unhoofed), fangs (level 40+), back spines (level 120+), horn tips and tail tufts on every non-bird species and the boss. Average ~2.8x triangles (197 -> 554 a species, max 956; boss 1356 -> 4452).

## Fix: wool boots (and every item after the meats: stove, new arrows, boss arms, archer/mage armour) were read as meat, edible and cookable, past the end of the meat ladder. Meats are now bounded (Terrain::EndMeatLoot); cluster refunds carry u16 loot kinds. tools/probe_item_ids.cpp audits all ids.

## Solo dungeon chest: three rolls at luck 0.55 plus one guaranteed good prize (mid/high cooked meat, super potions, mithril-astralite arrows, crafted archer/mage armour, rare herbs, high bars, cut gems). Raid chest unchanged.

## Damage rolls: every melee, arrow and spell blow (players on monsters, monsters on players, PvP) rolls 15-100% of a max hit 1.677x the old damage, 5% crits at the max; average unchanged; animal hits on players now show splats. Burns and lava stay fixed.

## Archer and mage armour: leather, studded, mithril-studded (crafted), wyrmhide, stormstalker (level 300+ drops) and wool, silverweave, sapphire-woven (crafted), voidweave, starfall (drops); +3..+30 accuracy and x1.05..1.32 shot/spell damage per full set, less protection; tooltips show protection/damage/levels for all arms and armour; /maxout melee|archer|mage. Protocol 155 (worn armour u32).

## Boss arms and armour: wyrmsteel, dreadforged and starforged swords, daggers, spears, warhammers and armour (Attack/Defence 60/75/90), dropped only by beasts of level 300+ (1-4%) and the Krikken hoard; /maxout gives starforged. Protocol 154.

## Unreleased

Network protocol 153: clients and servers of 0.34.0 do not talk to this one.

### Game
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
- A world map: M opens it over the whole screen (Shift+M now turns the sound on and off). The server draws it from the world's seed (relief shading, the land by its kind, water by its depth, snow and ice) in tiles from 1 km to 1 m a pixel, each when first asked for, and keeps them; edits show at the closest zooms. The wheel zooms around the pointer, dragging moves the map. It shows you and which way you look, villages, dungeon entrances (zoomed in) and your own parcels.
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
- Volcanoes in the ash fields: a cone of 400 to 1200 m with a crater holding a lake of lava, and a few lava flows down its upper flanks, of dark rock and ash. None within 40 km of spawn. They are marked on the world map (an orange peak), and /tp volcano takes an admin to the crater rim of the nearest.
- Skill guides: in the skills panel (U) click a skill to see what each level of it opens, from the game's own tables: what you make (Smithing, Fletching, Herblore, Crafting, gem cutting), the food you cook and what it heals, spells and jewellery (Sorcery), the weapons (Melee), armour (Toughness), bows (Archery), ores, trees, seeds, and for Hitpoints the hit points by level and the creatures by combat level. Unlocked rows are green, locked ones grey; the wheel or the arrow keys scroll. Esc or a click on the guide's title goes back.
- The first foods are the low rungs of the same ladder: frog legs heal 15, cooked chicken 20, duck 25, beef 30, cooked meat 35, cooked fish 50 (they healed 20 to 70). Their cooking xp is unchanged.

### Servers
- Fog of war on the map, off by default (the whole map is shown): run the server with --map-fog 1 and each player's map is dark where they have not been (squares of 256 m within 384 m of them), kept in <world>.explored.

## 0.34.0 (20.10.2026)

Network protocol 130: clients and servers of 0.33.0 do not talk to this one. A world saved by 0.34.0 (its taller grid) cannot be opened by an older server, which moves it aside as world.terrain.old-size: back it up before going back. Older worlds load with everything at the same heights.

### Game
- 106 new land animals and chimeras, levels 1 to 600, from the hedgehog and the rabbit to the Worldspine: each lives in hotspots on its own kind of land (grass, forest, heights, snow, hot ground, lowland or caves) and comes in herds or packs. The higher its level, the further from the spawn it lives. They fight back, defend their herd and drop what they are made of (meat, leather, feathers or wool, bones) and, by their level, uncut gems, bars, arrows, healing potions and now and then a weapon.
- Two new bows: the wyrmbone bow (x1.9, Ranged 70), dropped now and then by the beasts of level 300 and over, and the Krikken talon bow (x2.0, Ranged 80), from Krikkenkakkelkookel's hoard.
- Krikkenkakkelkookel is level 1000: a fight for a group of the highest levels. It still sleeps in the deepest room of every dungeon.
- Coins: beasts and monsters drop gold coins by their level, and they can be bought with HTN (optional) on the wallet's own COINS page: packs of 10,000, 50,000 and 250,000 coins at 1 HTN a coin (10,000, 50,000 and 250,000 HTN; servers set the packs and price with coin-packs, htn-per-coin and usd-per-coin in parcels.cfg). Coins go in a purse: they take no bag or chest slot, have no stack limit and are never lost to a full bag.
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
- The game is now called Hiili (it was TerraForge): the window, the login screen, `Hiili.exe` and `HiiliServer.exe`, the scripts (`hiili-linux.sh`, `hiili-server-linux.sh`), the CMake option `HIILI_BUILD_CLIENT` and the environment variables `HIILI_PASSWORD`, `HIILI_HTN_API` and `HIILI_DATA`. The files next to the game have the new name too (`hiili-wallet.json`, `hiili-login.txt`, `hiili-options.txt`, `hiili-inventory-*.txt`): the old `terraforge-` ones are renamed when the game starts, so wallets and settings carry over.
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
- Land parcels bought with HTN from your own wallet: the server checks the payment on the chain, and only the owner digs and builds inside. Nobody fights in a parcel.
- Parcels are priced in USD (following the HTN/USDT price, can be turned off in parcels.cfg); a bought parcel can extend your active one, and your own circles can be joined into one area.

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

- Non-custodial HTN wallet (keys, BIP39, chain and network client).
- Crafting, with new textures (crafting table, pillar).
- Face-to-face placement snapping.
- Smoother terrain: softer small hills, rock outcrops, broad soil swells.

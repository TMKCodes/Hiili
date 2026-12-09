# The world

[← Docs](../README.md)

## Land and sea

About a third of the world is sea: seas 20 to 60 km across between the lands, with islands. The spawn stands on a continent of its own.

- A coast has a beach behind a low rise and a shallow shelf before the bed drops to some 30–45 m deep.
- Small islands rise out of the open sea, and a volcano out there is an island of its own.
- In the arctic north (−Z, "N" on the HUD compass, from about 2.5 km out) there's snow cover, frozen lakes you can walk on, glaciers, snowy massifs and snow-laden pine woods. Peaks over about 95 m have snow caps anywhere.
- Mountains have crevices 20–50 m deep, and the lowlands have long rivers.

## Sky islands

Sky islands float high over the land, about one in every five 512 m squares, 300–850 m above the highest ground near them. You can see them from kilometres away.

- **Kinds:** grassy meadows, thick forests, bare crags with rock pinnacles, flat mesas and snowy peaks, each over a rocky underside that narrows to a point, a slab or a long hanging spire. A third have small islets around them.
- **Trees:** aetherwood and yews grow there more often than below.
- **Ores:** rich in the deep ores (astralite from 6 m in; tungstenite, mithril, gold and silver near the surface). No lava.
- **Loot:** each has a chest of good loot on top and a griffins' nest, with three griffins circling over it.
- Their shadows cross the land as the sun moves, and under one the sky is dimmer and no rain falls.
- An island holds itself up like the ground does: digging into one only drops what you cut loose.

You need a flying mount (or the [flying ship](ships.md#the-flying-ship)) to get up there.

## Weather

- **Rain** comes and goes. About one spell in three is a **storm**: a dark sky, a hard wind and lightning. The thunder comes as long after the flash as the bolt is far away.
- A bolt strikes the tallest tree near, leaves black ground or a burning tree, and hurts whoever stands in the open close by.
- Rain puts out fires, and trout bite more in the rain.

## Places to find

- **Villages** sit on plots well away from the spawn: a hall with a crafting table, a workshop, a market stall and houses of one to three storeys around a green, with a well or shrine, a campfire and a notice board. Villagers walk the streets; press **E** next to one to hear what they say.
- **Wanderers** (wandering traders) walk every 3 km square, on a round of stops about a camp of their own. **E** opens their trades: two things they sell for coins and two they buy.
- **Dungeons**, with [Krikkenkakkelkookel](bosses.md) sleeping in the deepest room.
- **Beast camps**, woods, meadows, lakes, high ground and the volcano.

Wanderers and villagers can be killed and looted (a wanderer fights back, villagers run). They come back after a while: a wanderer in 20 minutes, a villager in 10.

## Quests

Each wanderer knows the sights of its square and offers one quest at a time, for xp in a skill: go somewhere, slay beasts, enter or clear a dungeon, fell trees, mine ore, build, sculpt, pick herbs or fish. Take it or skip it.

**O** lists your quests (Enter tracks one, X drops one). The tracked quest puts the map's waypoint on its place, and the map shows them all.

## Notice boards

Craft one, put it up, and **E** opens it.

- **T** pins a written note for everyone who passes (its writer or the board's owner can take it down).
- **N** posts a trade request: what you want, and what you'll pay from a hotbar stack. The payment waits on the board.
- Fill other players' requests to earn their payment, and collect what was brought to yours, even if it was filled while you were away.

## Combat levels

Combat works as in Old School RuneScape: your Attack (Ranged for arrows) against the target's Defence decides how much of a blow lands, Strength how hard a melee blow is, and Ranged how hard an arrow is. Animals have levels too (farm animals 1, wolf 12, crocodile 20, chimera 40, the first boss 100).

## For developers

Nothing built before the oceans came went under: the land around every square a save had something in is kept as it was. `tools/ocean_keep.py` lists those squares from the server's data into `src/Terrain/oceankeep.inc`.

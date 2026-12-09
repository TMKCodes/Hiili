# Building

[← Docs](../README.md)

Building is part of normal play: select a piece on the hotbar, aim, and left click. A preview shows where it will go: **green** means it can be placed, **red** means it can't. R and Shift+R turn it in 15° steps.

To get pieces, craft them at a crafting table (see [Crafting](crafting.md)).

## Placing pieces

- Pieces go on the ground, on top of other objects, or against a side you point at, on a 0.25 m grid.
- **Snapping.** Next to something already placed, the turn rounds to the nearest right angle with it, and the piece snaps to the nearest join (the next wall, a corner, a door in the row, a plank on the floor) from about a metre away. A house goes up flush without lining the crosshair up on a 16 cm edge.
- Pieces may overlap the ground or each other; only the exact same piece at the exact same spot is refused.
- Soil, clay and stone you put down never fill the space of a placed piece.
- The build assist ignores furniture (a crafting table, a chest, a shelf, a stool), so a plank floor carries on under it. Aim at the furniture itself to put a piece right against it.

## Walls, doors and storeys

- A **wall** is one storey: 1 × 3.25 × 0.16 m. A jump doesn't reach the ceiling.
- A **door** has exactly the same outer size: a frame around a 0.76 × 2.5 m opening with a hinged leaf. A row of walls and doors has a flat top.
- **E** opens or closes a door for everyone (within 4 m). An open door lets you through; a door won't close on someone standing in it.
- A **window** is as big as a wall and stands in a row of walls. You can see through it but not walk through it.
- A wall of the next storey aimed at the ceiling next to a wall top goes right on top of that wall, so you can build apartment houses.

## Stairs

A stair piece is 1 × 0.8125 × 1 m (a quarter storey) with two 0.41 m steps, low enough to walk up without jumping. Four of them reach the top of a wall and the floor of the next storey.

- Placed against a wall, a stair goes at the wall's foot and climbs along it, away from you.
- Aimed at a stair's steps or back, or the air above its top, the next stair continues the flight upward. Aimed at its low front, it goes below.

## Ceilings and floors

- For a ceiling, aim a plank (any flat piece) at the top 0.75 m of a wall's side. It goes against that side, level with the wall's top. In a corner it slides over to fit the other wall too, and the next planks snap beside it.
- To lay a plank *on top* of a wall instead, aim at the wall's top face or just over its top edge.
- The same works for any box whose top is above your eyes, such as a stack of crates.

## Solid things

Placed pieces, tree trunks and the bigger things lying around (boulders, stumps, logs, hay bales) are solid: you stand on them and walk into them. Grass, bushes, loose hay and torches are not.

## Taking things down

- **Empty hand, short right click:** pick up the placed object you aim at.
- **X or Delete:** remove the placed object you aim at.
- **Axe:** wooden pieces, crates, pillars and crafting tables need the axe. One chop if you placed it, four if someone else did; you get the item back.
- **Pickaxe:** takes down statues, campfires and the like.
- A storage chest with something in it stays put: empty it first.
- Only placed objects can be removed, not the built-in world.
- Inside someone else's [land parcel](land-parcels.md) only the owner can build or remove anything.

## Storage chests

A storage chest is placed like any other piece. **E** opens it next to your inventory:

- Click a chest stack to take it (right click: half).
- Click the chest with a stack on the mouse to store it (right click: one). Shift + click a bag stack to store all of it.
- It holds 24 stacks; anything but the crafting table fits.

The server keeps the contents, checks every move (the chest must be open and within 4 m) and shows changes to everyone who has it open.

## Seats and beds

Aim at a bench or stool and press **E** to sit (a bench seats two), or at a bed to lie down. Everyone sees you sitting or lying. **E**, or a fresh press of a movement key or jump, gets you up.

## For developers

Items are defined in `src/Game/items.cpp` (shared with the server). Placeable assets are listed in `Building::palette()` in `src/Game/building.cpp`. The grid and rotation rules come from [HIILI_DESIGN.md](../HIILI_DESIGN.md).

Older worlds keep loading: walls and doors from before the storey height get the new height with their bottom where it was, and old 1 m stairs shrink with their bottom kept on the ground.

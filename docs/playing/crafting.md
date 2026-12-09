# Crafting

[← Docs](../README.md)

## The crafting table

You start with one crafting table. Placing it uses it up; the axe cuts it back into that same table.

**Lost it?** Make one by hand: with no table in your bag and none within reach, press **E** away from any door, chest or seat. The HAND CRAFTING window opens anywhere. Six wood of any kind in two rows of three makes a table. That's the only recipe that works without a table nearby.

## How to craft

1. Stand within 4 m of a placed table and press **E**. You get a 3 × 3 grid, a result slot and, below, what you carry.
2. Click an item to pick it, then click a square to put one there (right click empties a square).
3. When the squares match a recipe, the result appears. Click it to make it.

A shape can sit anywhere in the grid and can be mirrored left to right. Every filled square uses up one item. The server checks that a table is in reach, that you have the items and that the result fits in your bag.

## Recipes

Shapes are written top row first, rows separated by `/`. "Wood" can be any kind, but a building piece takes **one** kind: oak wood makes oak planks, and mixed woods make nothing.

### Materials

| Makes | Shape |
| --- | --- |
| 2 bricks | clay clay / clay coal |
| 2 glass | sand sand sand / – coal – |
| 1 iron, copper or gold ingot | ore ore ore / – coal – |
| 4 torches | coal / wood |

### Building pieces

| Makes | Shape |
| --- | --- |
| 1 crafting table (by hand too) | wood ×3 / wood ×3 |
| 4 planks | wood wood wood |
| 4 beams | wood / wood |
| 3 walls | wood ×3 / wood ×3 / wood ×3 |
| 2 stairs | – – wood / – wood wood / wood wood wood |
| 2 fences | wood – wood / wood – wood |
| 1 door | wood wood / wood wood / wood wood |
| 2 windows | wood wood wood / wood glass wood / wood wood wood |
| 1 crate | wood wood / wood wood |
| 1 pillar | wood / wood / wood |

### Furniture

| Makes | Shape |
| --- | --- |
| 1 shelf | wood wood wood / wood – wood |
| 1 stool | – wood – / wood wood wood |
| 1 table | wood wood wood / wood – wood / wood – wood |
| 1 bench | wood wood wood / – wood – |
| 1 bed | feather leather leather / wood wood wood |
| 1 storage chest | wood wood wood / wood – wood / wood wood wood |
| 1 barrel | wood iron-ingot wood / wood – wood / wood wood wood |
| 1 lantern (gives light) | – iron-ingot – / glass torch glass / – wood – |
| 1 campfire | – wood – / wood wood wood / stone stone stone |
| 1 sculpting table | wood wood wood / wood wood wood / wood – wood |
| 1 notice board | wood wood wood / wood feather wood / wood – wood |
| 1 market stall | leather leather leather / wood – wood / wood wood wood |

### Tools, weapons and armour

| Makes | Shape |
| --- | --- |
| Fishing rod | three wood slanting, and a feather |
| Bow | – wood leather / wood – leather / – wood leather (three of one wood) |
| 4 arrows | stone / wood / feather |
| Sword (copper, iron, gold) | two ingots on a wooden grip |
| Helmet, chestplate, leggings, boots | ingots in the shape of the piece |
| Wooden shield | wood wood wood / wood iron-ingot wood / wood wood wood |
| Iron shield | iron iron iron / iron wood iron / iron iron iron |

### Boats and ships

See [Boats and ships](ships.md) for what each one does.

| Makes | Shape |
| --- | --- |
| 1 rowing boat | wood – wood / wood wood wood |
| 1 fishing skiff | rod – rod / wood boat wood |
| 1 sloop | – wood wool / – wood wool / wood boat wood |
| 1 longship | wood iron-ingot wood / boat wood boat |
| 1 cannon | iron iron iron / wood iron wood |
| 4 cannon shot | iron-ingot / coal |
| 1 brigantine | cannon sloop cannon / cannon longship cannon / cannon sloop cannon |
| 1 galleon | cannon brigantine cannon / wood longship wood / cannon brigantine cannon |
| 1 man-of-war | cannon galleon cannon / cannon longship cannon / cannon galleon cannon |
| 1 flying ship | sunstone feather sunstone / feather galleon feather / sunstone feather sunstone |

## Skill levels

Better items need skill levels, after Old School RuneScape:

- **Bows** come in every wood. A better bow shoots harder (giant cedar 1.8× the plain one) and needs a Ranged level to shoot (oak 5, willow 20, cherry 25, maple 30, mahogany 35, yew 40, aetherwood 50, giant cedar 60) and a Fletching level to make (oak 20 up to giant cedar 90).
- **Trees** need a Woodcutting level to chop: pine and birch 1, oak 15, willow 30, cherry 35, maple 45, mahogany 50, yew 60, aetherwood 75, giant cedar 90.
- **Gems** need a Crafting level to cut (opal 1 up to sunstone 89).
- **Boats and ships** need Crafting to make and Seafaring to sail (see [Boats and ships](ships.md)). Cannons need Smithing 40, cannon shot Smithing 20.

## Armour and shields

Put armour on in the inventory's armour slots (left of the bag). It shows on your body.

| Set | Damage taken off every hit | Hits before a piece breaks |
| --- | --- | --- |
| Copper | 20 % | 40 |
| Gold | 50 % | 60 |
| Iron | 35 % | 80 |

A shield goes in the slot under the armour. Hold **Q** to raise it: a hit from in front takes 60 % (wooden) or 80 % (iron) less damage, and arrows from in front are stopped. Hits from behind get past. A wooden shield lasts 50 blocked hits, an iron one 140.

## For developers

Recipes are in `src/Game/crafting.cpp` (shared with the server). A new material product is another loot kind in `src/Terrain/terrain.hpp` plus a picture in `src/Renderer/primitives.cpp`. A new wooden piece is another `Terrain::WoodPiece` (added at the end, so saved item kinds stay put) with a size in `Building::palette()` and a mesh in `Primitives::woodForm`.

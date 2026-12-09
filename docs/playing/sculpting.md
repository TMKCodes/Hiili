# Sculpting

[← Docs](../README.md)

Sculpt statues out of the materials you dig, give them simple behaviours, and carry, trade or place them anywhere.

## Getting started

1. Craft a **sculpting table** (wood wood wood / wood wood wood / wood – wood, one kind of wood) and place it.
2. Over its 1 × 1 m top stands an invisible 1 m block of 32 × 32 × 32 cells (3 cm each).
3. Hold the **chisel** (on the hotbar, slot 5 for a new player) and aim at the block within 4 m.

**X** (or Delete) always carves. The left button does whatever the chisel's current tool is.

## Tools (R to switch)

- **Add** puts cells of material from your bag on the face you aim at. Cells only go on the table top or against other cells, so nothing floats.
- **Paint** changes the material of surface cells under the brush; the old material comes back to your bag.
- **Smooth** carves cells that stick out and fills pits and inner corners, a little each stroke. A wall one cell thick survives.

## Brushes (T to switch)

- **Cube:** adding, it rests on the face you aim at and reaches out; carving, it reaches in.
- **Ball:** centred on the cell you aim at.
- **Flat:** a square one cell thick on the face, for layers and trims.

**Shift + mouse wheel** sizes the brush from 1 to 9 cells. The cells the next stroke will change are drawn over the block (green adding, red carving), exactly as the server will do it.

## Other keys

| Key | Action |
| --- | --- |
| Backspace | Undo your last stroke (the server keeps your last 24) |
| Z / C | Step through the materials you carry |
| Middle click | Pick the material of the cell you aim at |
| Insert | Fill the block with material, whole layers from the bottom up, to carve a shape out of |
| End (twice) | Clear the block; all material goes back to your bag |
| Tab | Open the chisel window |
| P | Lift the finished sculpture off as an item |
| J / K | Step the first / second behaviour |

**The chisel window (Tab)** sets the tool, shape, size, **mirroring** (left–right, front–back, or both: four strokes at once) and material with the mouse, plus the sculpture's behaviours and buttons to fill, clear, lift off and undo.

Material is conserved: each cell costs a little of the bag's material and carving gives it back.

## Behaviours

A sculpture can do things. Open the chisel window (Tab) while aiming at it: left click a behaviour to set the first one, right click to set the second.

| Behaviour | What it does |
| --- | --- |
| Turn on E | The whole sculpture turns a quarter round |
| Light on E | Glows like a lantern; E again puts it out |
| Spin on E | Starts or stops turning slowly |
| Always spin | Turns slowly all the time (holds still while someone with a chisel is near) |
| Swing on E | Swings open a quarter round like a door, and shut again. Carve the door as a slab; an open one lets you through |
| Pass E on | A moment later wakes the sculptures right next to it (diagonals too), so you can build chains |

Anyone who aims at the sculpture and presses **E** triggers its "on E" behaviours.

## Statues

**P** lifts a finished sculpture off the table into your bag, with a small picture, its behaviours and a name ("Sculpture 1" until you rename it with `/name <name>` in chat while it's selected).

- Select it on the hotbar to see a preview; left click puts it down as a **statue** (R turns it).
- A statue is solid, as big as the sculpture itself, and **E** triggers its behaviours.
- The pickaxe takes it down (one hit for your own, four for someone else's), name and all.
- You can carry 32 sculptures; each takes a bag slot. Chests hold them too.
- Sculptures can be traded (the SCULPTURES column in the trade window). They move whole and are never copied.

## Sculpting without a table

From **Sculpting level 75** you don't need a table. With the Add tool, left click the ground within 4 m to start a sculpture right there, or press Insert to start one as a solid block. From then on the chisel works on any standing statue as it does at a table.

Only whoever put down a statue, sculpting table or sign can change it (a village's are anyone's). The pickaxe can still take it down, and anyone can press E on it.

## Cutting gems

Mining sometimes turns up uncut gems: opal, jade, red topaz, sapphire, emerald, ruby, diamond, amethyst, obsidian and sunstone. Hold the chisel and press the left button while *not* aiming at a sculpting table to cut the best gem your Crafting level allows (opal at 1 up to sunstone at 89). Each cut gives Crafting xp.

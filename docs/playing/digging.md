# Digging

[← Docs](../README.md)

The ground is voxel terrain, and it changes only when someone digs or fills it. **Material is conserved:** what you dig goes into your bag, and what you put back comes out of it.

## Tools

| Tool | Left click | Right click |
| --- | --- | --- |
| Shovel | Dig soil, clay, sand, gravel and snow: a scoop every 0.2 s, about 400 litres each (a 0.5 m ball where you aim) | Put a small mound (0.2 m) of the selected material back, every 0.15 s while held |
| Pickaxe | Break rock, ore, ice and anything else, in smaller bites (about 200 litres) every 0.3 s | Set stone where you aim |
| Bucket | Scoop water (an iron bucket scoops lava too) | Pour |

Holding the button keeps the tool working. Clicking faster than the tool works just queues the next scoop.

The small cube where you aim is **green** when the tool can work there and **red** when it can't. If a tool does nothing, a message above the hotbar says why: bag full (the counters blink), too far away, rock too hard for the shovel, nothing to put down, or what the server refused.

## Your bag

The HUD shows how many litres of soil, clay and stone you carry, and the bag total (`BAG 1234 / 100000 L`). You can carry **100 m³** (100,000 litres), about 250 scoops, so dig, dump it somewhere, and dig again.

## What's underground

- **Soil** on top, with **rock** 0.7–2.7 m down (and on hills and all the way down). Rock is too hard for the shovel.
- **Sand** beds about 1 m down and **gravel** pockets in the soil (shovel).
- **Ore** inside the rock (pickaxe only), deeper the rarer: coal from 2 m, copper from 3 m, iron from 4 m, gold from 8 m under the surface.
- **Uncut gems** sometimes turn up when mining rock and ore (see [Sculpting](sculpting.md#cutting-gems)).
- **Lava** pockets from 20 m down (more and bigger from 45 m). See [Lava](#lava) below.
- Mountains have crevices (narrow cracks 20–50 m deep) and the lowlands have rivers.

To dig down, look down (hold the right button and drag), keep digging, and step into the hole.

## Slumping and settling

Loose soil and clay steeper than their angle of repose (soil about 34°, clay about 50°, rock never) slowly slump down, and material with nothing under it settles. Someone buried by soil is pushed out to the nearest free space.

## Moving about underground

You collide with the terrain as a 0.6 × 1.8 m box, so you can walk through tunnels and caves you dig and stand under overhangs. You climb steps up to 0.5 m and fall with gravity.

**Falling:** a fall of more than about 3 m hurts; about 14 m kills. After dying you respawn.

## Water

Water you pour runs downhill, pools into ponds, raises a pond it runs into and falls over edges as a waterfall. A short right click with the bucket pours one bucketful, into a lake too.

## Lava

Lava pockets sit deep in the rock (3–4 m across from 20 m down; more and bigger from 45 m; none around dungeons). Dig into one and it runs out into a low pool.

- Standing in lava burns: four seconds from full health to dead. Animals avoid it, and one that burns to death drops cooked meat.
- Water poured on lava boils away in steam. A lake never runs dry, so lava that runs into one cools into stone.
- Only an **iron bucket** scoops lava (copper would melt). An iron bucket with lava in it glows.
- In the bag, lava is like any other material: trade it, store it, sculpt with it (it glows in a sculpture too).

## Fire

With a torch in hand, crouch (Ctrl) and left click to set grass, a tree or anything wooden alight.

- Fire spreads over grass, to trees and buildings, and from tree to tree. One touch only goes so far: it burns a patch and dies out by itself.
- Trees go black and crumble, wooden pieces burn away, and herbs, bushes, hay, logs and stumps burn with the grass.
- The ground heals by itself over about 20 minutes, from black ash to young grass to meadow (rain speeds this up four times; pouring water brings it to young grass at once).
- Put it out with water from a bucket (left click at the flames, or pour on the ground under them), or wait for rain. Wet ground is a firebreak.
- Fire burns whoever stands in it (a fire resistance potion protects you), and animals run from it.
- It never crosses into someone else's parcel and doesn't touch village buildings.

## For developers

All digging numbers (bag size, reach, tool sizes and pace, the server's rate limit, slumping) are in one block at the top of `src/Terrain/terrain.hpp`, shared by the server and client.

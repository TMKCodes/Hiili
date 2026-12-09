# Bosses

[← Docs](../README.md)

## Krikkenkakkelkookel

Antlers, a dragon's body, pig's hooves, a pony's tail, camel's humps, eagle's wings, octopus tentacles round its neck and a snake's eyes. Level 100.

It sleeps in the deepest level of every dungeon, in the biggest room of the middle row (the row the stairs always lead along). It's too big for the corridors, so it never leaves its room. Its glowing eyes light the room dimly while it sleeps.

Step into its room (or hit it) and it wakes, rears up and roars; everyone near is told in chat. A health bar shows over the hotbar while it's awake near you, with hints when they matter.

### Its attacks

Every attack comes from one of its parts and has a wind-up you can see:

| Part | Wind-up | Attack | What to do |
| --- | --- | --- | --- |
| Antlers | Paws the floor, head down | Charges in a straight line and gores whoever is in the way | Step aside. If it hits a pillar it's dazed for a while and takes 50 % more damage; a wall only stops it for a moment |
| Pig's hooves | Rears up on its hind legs | Stamps a quake through the floor, 7.5 m all round | Jump as it comes down |
| Octopus tentacles | They spread stiff round its neck | Lash everyone within ~5 m and fling them away | Back off |
| Eagle's wings | Raised high | One beat that blows everyone in front 13 m away | Get out from in front, or raise a shield |
| Snake's eyes | Eyes burn, it hisses | Hurts whoever looks at it while they burn | Look away, or keep a pillar between you |
| Pony's tail | None | Swishes at whoever stands behind it | Don't loiter behind it |

### Tips

- Its scales take half of every arrow's damage, so fight it up close.
- Below half health it's **enraged**: it winds up quicker and also flies up and crashes down where its prey stood.
- It has about a hundred gold-sword blows' worth of health. Shields, armour and a sword's guard all work against it.
- Every so often it turns on another player in the room.
- If everyone leaves, it goes back to the middle, heals, and eventually falls asleep again.

### Loot

Killed, it lies there for five minutes, and every player who comes can loot their share once (**F**): feathers, leather, raw beef, iron and gold ingots and pearls. Each looter also has a 10 % chance of a [land parcel](land-parcels.md). The lair stays empty for 30 minutes (forgotten if the server restarts).

## The Majestic Owl (sky raid)

On about one [sky island](world.md#sky-islands) in twelve roosts the Majestic Owl: a level 2000 great horned owl of gold and bronze with 13 m wings. It sleeps in the middle of a round clearing and wakes when someone steps in.

- **Swoop:** dives at its prey talons first. Dodge aside, then strike it while it's on the ground.
- **Screech:** puffs up and screeches. Get away.
- **Talon rake** up close.
- **Wing beat:** blows you toward the island's edge.
- **Burning eyes:** turns its head right round. Look away.
- **Enraged:** soars high and crashes down.

It calls griffins to help. Bring friends: everyone who fought it gets the sky raid's reward.

## For developers

The first boss is in `src/Game/boss.cpp` (server) and `src/Client/bossview.cpp` (looks). Its textures come from `python3 tools/generate_boss_textures.py`.

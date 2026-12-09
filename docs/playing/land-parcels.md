# Land parcels

[← Docs](../README.md)

A land parcel is a circle of land that's yours for good. Inside it, only you can change anything, and nobody can be hurt.

## Getting a parcel

Parcels aren't sold (until 1.8.0 they were bought with KAS; parcels bought then still belong to their owners). They're rare drops:

| Source | Chance | Radius |
| --- | --- | --- |
| Looting a monster (chimera beast, chimera, manticore, scylla) | 0.25 % at level 1, rising to 1.5 % from level 500 | 8 m; 12 m from level 200; 16 m from level 400 |
| Your share of a boss | 10 % | 16 m |

The chat tells you, and the parcel goes straight into your list, unplaced. You can hold up to 64. Admins can also hand them out with `/give parcel <radius 2-128> [player]`.

On a server cluster only the first server keeps parcels, so only its players get them.

## Activating a parcel

Open **Esc → WALLET → LAND PARCELS** (open to players under 18 too: owning land needs no wallet). Press **ACTIVATE HERE** and a circle of the parcel's radius around where you stand becomes yours. An active parcel can't be moved, so nothing built in it is ever left unprotected.

## Making your land bigger

Two ways to use another unused parcel:

- **EXTEND MY PARCEL** (shown while you're in one of your parcels or within 12 m of its edge) adds the new parcel's *area* to that one. The circle stays centred and grows (8 m + 8 m = 402 m², radius 11.3 m). The server refuses if it would come within 1 m of someone else's parcel, leave the world or reach the spawn area, and tells you why.
- **ACTIVATE HERE** next to your land. Your own parcels may overlap or touch (the 1 m gap only applies to other owners). Overlapping circles count as one piece of land, with one wall along the outer outline. Circles that don't overlap stay separate, with a gap between them that isn't protected.

## What a parcel protects

Inside an active parcel (the whole column, from deep underground to high in the air):

- Only the owner can dig, mine, put down soil or stone, place, remove or chop objects, use chests and open doors. Others can walk through.
- **Nobody is hurt.** A player standing in a parcel can't be hit and can't hit anyone, so it can't be used as a sniper's nest either.
- A dig or pile from outside only changes the voxels outside the edge. Water doesn't run in, slumping ground doesn't cross the edge, and fire doesn't spread in.
- Server bots don't build near parcels.

Every active parcel has a dim see-through wall in its owner's shirt colour, and "Entering alice's parcel" shows when you walk in.

## For server owners

Parcel and market stall settings are in `parcels.cfg` next to the world file (written with defaults on first start; `--parcel-config PATH` picks another; restart after changing it):

```
market-enabled 1         # 1: lots on market stalls can be bought (see Market stalls)
confirmations 200        # DAA score a payment must be deep (about 20 s)
api https://api.kaspa.org
claim-pending-minutes 5  # drop a claim never seen on the chain (failed broadcast) so a retry works
claim-hours 24           # how long a seen payment is looked for
spawn-exclusion 48       # no parcel this close to the middle of the world
binding-change 0.5       # KAS a payment sends back to the payer (ties it to the player)
require-accounts 1       # stall sales only on a server with accounts
```

An older `parcels.cfg` with the old sale settings (`enabled`, `payment-address`, `follow-price`, `usd-per-m2`, `price-source`, `kas-per-m2`, `radii`, `invoice-minutes`, `coins-enabled`, `coin-packs`, ...) still loads; the server logs that it ignores them. So does `--follow-price`.

Parcels and payments are kept in `<world>.parcels`. An extended parcel is saved with its grown radius, plus a `merged <used parcel> <into parcel>` line so the used parcel can't be activated again. In a file from 1.8.0 or earlier, the KAS price is dropped, and so is any parcel or coin payment still being checked: the log names the player, invoice, amount and transaction so it can be settled by hand. Coins bought then and not yet delivered still reach their buyer.

The parcel rules are shared code in `src/Game/parcels.hpp`: the server enforces them and the client refuses at once with the same checks. Drops are in `Chickens::parcelDrop`.

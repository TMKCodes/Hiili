# Market stalls

[← Docs](../README.md)

A market stall is a counter under an awning where you sell goods to other players for **KAS** (Kaspa). Payment goes straight from the buyer's wallet to the seller's: the server never holds the money, takes no cut and holds no keys. It just keeps the goods and hands them over once the blockchain shows the payment.

Market stalls are for players aged 18 and over, and need a server with accounts.

## Selling

1. Craft a stall (leather leather leather / wood – wood / wood wood wood) and put it up.
2. Unlock your wallet (**Esc → WALLET**). Buyers pay into it.
3. Press **E** at your stall, then **N** to start a lot:
   - pick the stack on the hotbar (1–9),
   - **UP / DOWN** set how many (Shift: 10 at a time, up to 9,999),
   - **P** types the price in KAS for the whole lot (at least 1),
   - **Enter** puts it up.

A stall holds 12 lots. The goods leave your bag and stay on the stall until sold or taken back (Enter on a lot). A stall with lots on it can't be taken down and doesn't burn. Put it on your own [parcel](land-parcels.md) so nobody builds around it; buyers can still use it.

## Buying

1. Unlock your wallet and press **E** at the stall.
2. **UP / DOWN** choose a lot; **Enter** shows the price and who it pays; **Enter** again pays.

A lot is bought whole. While you pay, it's held for you. Once the payment is deep enough in the chain (`confirmations`, 200 DAA by default), the goods arrive in your bag, even if you've logged off. If they don't all fit, the rest waits for room. A payment on the chain can't be undone.

## How a sale is checked

The server has no keys and keeps no balances; it only reads the chain through the Kaspa REST API (`src/Server/parcelledger.hpp`, `src/Server/servermarket.cpp`).

1. **Linking the wallet.** The server sends each client a one-time challenge. The wallet signs it (Schnorr, with the player's name and address) using the keys of its receive and change addresses, and the server checks both signatures. Only an account login can link (`require-accounts`).
2. **Checking the payment before it goes out.** The wallet builds and signs the payment, and the server checks it pays at least the price to the seller, at least `binding-change` back to the buyer's linked wallet, and uses a transaction never seen before. If the server refuses, nothing is paid.
3. **Watching the chain.** A seller can spend the money at once, and spent outputs no longer show at the address, so the server looks for *either* the seller's output *or* the buyer's. Both exist only if the transaction is in the chain, and each side controls only its own, so a seller can't keep both the money and the goods by spending fast.
4. **If it goes wrong.** If a payment leaves the chain, nothing is handed over and the lot stays held until `claim-hours` runs out. A payment never seen on the chain frees the lot after `claim-pending-minutes`, and an unanswered invoice after a minute.

`hiili_marketprobe` tests all of this on a real server with a pretend Kaspa node. Settings are in `parcels.cfg` (see [Land parcels](land-parcels.md#for-server-owners)); `market-enabled 0` turns stalls off.

## The wallet

The client has a Kaspa wallet built in (libsecp256k1, BLAKE3, Argon2 and Monocypher, under `external/`). Keys stay in `hiili-wallet.json` in the directory the game is started from. The server never holds a key: it only links the hashing and address code (and libsecp256k1 to check signatures) to verify stall payments.

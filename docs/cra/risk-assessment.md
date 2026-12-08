# Cybersecurity risk assessment

CRA Article 13(2)-(4) and Annex VII(3). This covers the Hiili client and the Hiili server as of version 1.9.0. Review it
whenever a release changes the attack surface (see [README.md](README.md#every-release)).

Last reviewed: 8.12.2026, Toni Lukkaroinen.

## 1. The product and its use

**Intended purpose.** Hiili is a multiplayer sandbox game. Players (13+) run the client on a Windows or Linux desktop and
play on a Hiili server over the internet. Anyone may run a server: there are the official ones, and others run by players
and communities. Players aged 18 and up can use the KAS wallet built into the client. With it they trade with each other
at market stalls; the game itself sells nothing (land parcels and coin packs were sold for KAS until 1.8.0). Payments are
ordinary Kaspa transactions that the client signs, from the buyer straight to the seller.

**Reasonably foreseeable misuse.** Connecting to a hostile server. Running a modified client to cheat or to attack a
server. Running a public server with `--no-accounts`. Reusing a password. Keeping large KAS amounts in the game wallet.
Running a server as root.

**Operating environment assumed.** A desktop OS the player keeps updated, without malware (malware on the player's own
computer is out of scope: it can read the game's memory). Servers run on Linux or Windows under an ordinary account,
behind a firewall that opens only the game's UDP port.

## 2. Assets

| Asset | Where | Why it matters |
|---|---|---|
| Wallet keys (seed, private keys) | Client, `hiili-wallet.json` (encrypted) | Real money |
| Account passwords | Typed in the client; salted hash on the server (`accounts.txt`) | Account takeover, password reuse elsewhere |
| Personal data: date of birth, e-mail, IP addresses, chat | Server (`accounts.txt`, logs for 90 days) | GDPR, privacy, minors |
| The world: buildings, inventories, parcels | Server (`server-data/`) | Players' time and purchases |
| The server's login key | Server key file (owner-only permissions) | Impersonating the server and collecting passwords |
| Cluster key | Server config / `HIILI_CLUSTER_KEY` | A fake node joining a cluster |
| Availability of the servers | Server | The game itself |
| Integrity of the downloads | itch.io, hiili.hoosat.fi | Every player's computer |

## 3. Attack surface

| Entry point | Exposed to | Code |
|---|---|---|
| UDP game port (ENet), default 7777 | The internet: any client | `Net/protocol.*`, `Server/server.cpp` |
| Messages from the server to the client | The server the player chose | `Net/netclient.cpp`, `application*.cpp` |
| Cluster links between servers | The other nodes | `Server/cluster.*` (HMAC-SHA512 proof of the shared key) |
| Outbound HTTPS: Kaspa REST API (api.kaspa.org), price feeds | Those services' answers | `Net/http.cpp`, `Wallet/kasnet.cpp`, `Server/pricefeed.cpp`, `Server/kaschain.cpp` |
| Outbound HTTPS: Walrus (Continuum worlds) | Content published by anyone | `Server/continuumloader.cpp`, `Game/continuum*.cpp` (admins only) |
| Outbound HTTPS: update manifest | hiili.hoosat.fi | `Net/updatecheck.cpp` |
| Mail webhook (password reset codes) | The configured relay | `Server/mailer.cpp`, `tools/mailrelay.py` |
| Local files read at start | Whoever can write the game folder | options, keys, login, wallet, world files |
| The download itself | itch.io, the network path | packaging scripts |

The client listens on no port. The server listens only on its game port (and on the cluster port, if clustered).

## 4. Threats, measures and residual risk

Likelihood and impact are each Low / Medium / High. The residual risk is what is left after the measures.

| # | Threat | Measures in place | Residual |
|---|---|---|---|
| T1 | A malicious client sends malformed or oversized messages to crash or take over the server | Every message is decoded by a bounds-checked reader that fails closed (`ok()`), and a bad message drops the client (`ReasonBadMessage`). Protocol version check before anything else. Size limits on names, chat (96 characters) and notes. Every decoder fuzzed (`hiili_protocolfuzz`, `tools/fuzz/`): no crash in 10.8 million inputs on 2026-12-08, after two undefined-behaviour bugs it found were fixed | **Low to medium.** Memory-unsafe parsers, fuzzed without AddressSanitizer so far (MinGW has none). Action A1 |
| T2 | A hostile server attacks the clients that connect to it, through malformed messages | The same bounds-checked decoding on the client. The client loads models and textures only from its own folder, never from the server. URLs it opens are compiled-in constants only | **Medium.** Same as T1. Action A1 |
| T3 | Passwords stolen on the network, or a login replayed | Password and date of birth are sealed to the server's X25519 key (XChaCha20-Poly1305), bound to a per-connection challenge. The client pins each server's key on first use (`hiili-known-servers.txt`) and refuses to send credentials if it changes | **Low.** A man-in-the-middle on the very first connection (trust on first use) |
| T4 | Offline cracking of a stolen `accounts.txt` | Per-account random salt, Argon2id (19 MiB, 2 passes). An account still on the old hash (20,000 rounds of SHA-256) gets Argon2id at its next login | Low for accounts that have logged in since. **Medium** for those that have not: their old hash is cheap to attack on GPUs until they log in |
| T5 | Online password guessing | Lockout after repeated wrong passwords (`Accounts::Locked`). Failed logins are logged with the IP | Low |
| T6 | Password reset codes guessed or abused | Random 8-digit code e-mailed to the account's address, compared in constant time, dead after five wrong tries. Wrong codes are logged | Low |
| T7 | Eavesdropping on or tampering with game traffic (chat, moves, trades) on the network path | Every packet after the Hello is sealed (XChaCha20-Poly1305) with per-connection keys from the client's key pair, the server's lasting key and a per-connection server key (forward secrecy). Each packet has its own nonce from its channel and number: changed, made-up, reordered reliable and replayed packets are refused. KAS cannot be stolen this way either: payments are signed by the client and checked on the chain | **Low.** A man-in-the-middle on the very first connection (T3). Packet sizes and timing still show. Server-to-server cluster links are authenticated (HMAC) but not encrypted: run them on a private network |
| T8 | The wallet file copied from the player's computer | Argon2id (64 MiB) key from the wallet password, XChaCha20-Poly1305. Keys are never sent anywhere. The wallet opens only from age 18 | Low to medium, depending on the player's password. Users are told to choose a strong one |
| T9 | A hostile server tricks a player into paying | The stall's payment screen shows the amount in KAS, whose wallet it pays and its address, and pays only on a second Enter. The client pays only the price and the address that screen showed (a different invoice is refused before anything is paid). The game itself sells nothing | Low |
| T10 | Server crashes or is flooded (denial of service) | Max clients per host, login work in a worker queue, idle players sent away, per-player rate limits on building and digging. Volumetric UDP floods are left to the hosting provider | Medium (inherent to a public UDP service) |
| T11 | Untrusted Continuum content (JSON, glTF, voxels from Walrus) exploits the server | Admin-only command. HTTPS. Responses capped at 4 MiB. File names restricted to `a-z0-9-`. JSON parsed with nlohmann/json, which throws on malformed input | **Medium.** Complex formats, not fuzzed. Action A1 |
| T12 | A player gains admin powers | Admin is a flag in `accounts.txt`, set only by the operator. Every admin command checks it and is logged | Low |
| T13 | Personal data exposed from the server | Data kept: name, salted hash, date of birth, optional e-mail, IP addresses and chat in logs for 90 days (`HIILI_LOG_DAYS`). On Linux every file the server and its scripts make is owner-only (umask 077), and the scripts close up an older data folder (A4, done) | **Medium.** On Windows the data folder's permissions are the operator's to set. Players delete their account and its data themselves with `/deleteaccount` (A5, done) |
| T14 | A tampered download (compromised account, mirror or network) | HTTPS downloads from itch.io. A SHA-256 published with each archive, signed with the release key (Ed25519, `.sha256.sig`) whose public half is published at hiili.hoosat.fi and in the source repository, two channels apart from itch.io. `Hiili.exe` is Authenticode-signed (timestamped). All third-party code is vendored in the repository at pinned versions and listed in the SBOM | **Low** for players who check the signature (most will not). The exe's certificate is self-signed, so Windows shows the publisher as unknown and only a thumbprint compared by hand ties it to the manufacturer. The signing key is passphrase-protected and backed up offline; if it is stolen, the security page says so and publishes a new one. Action A6 |
| T15 | A vulnerable third-party library | Vendored sources, an SBOM in every package, a vulnerability check of the SBOM before each release (README.md) | Low, while the release checklist is followed |
| T16 | A false or suppressed update notice (`latest.json` spoofed) | HTTPS only. The manifest carries a version and short notes, never a download address (the client always offers its compiled-in `Net::DownloadUrl`). Notes are cut to printable ASCII | Low. At worst a wrong notice, never a wrong download |
| T17 | An exploit is made easier because the binaries lack hardening | Every program and library is built with the stack protector (`-fstack-protector-strong`) and `_FORTIFY_SOURCE=2` (`HIILI_HARDENING`, on by default). Windows: 64-bit, ASLR with high entropy and relocations, DEP. Linux: PIE, full RELRO (`-z relro -z now`), a stack that does not run, stack clash protection and control-flow protection (`-fcf-protection`, where the compiler has it). The packaging scripts check the built program with `tools/hardening.cmake` and stop if a mitigation is missing (A7, done) | **Low.** No Control Flow Guard on Windows (MinGW's GCC cannot build it). MinGW's `_FORTIFY_SOURCE` covers few functions (the build calls only `__memcpy_chk`) |
| T18 | A fake node joins a cluster | Nodes prove the shared cluster key with HMAC-SHA512 | Low, if the key is kept secret |

## 5. Actions

Planned measures for the residual risks above. Each is tracked in
[essential-requirements.md](essential-requirements.md#open-gaps) too.

| # | Action | For |
|---|---|---|
| A1 | Fuzz the message decoders (client and server sides), and the Continuum JSON, glTF and voxel readers, with libFuzzer or AFL++ under AddressSanitizer. Run it before releases that change the protocol. **Message decoders: done** (`hiili_protocolfuzz`, CMake option `HIILI_FUZZ`; a libFuzzer + ASan target with clang, its own coverage-guided driver with GCC). Still to do: a clang + ASan run, and the Continuum readers | T1, T2, T11 |
| A2 | **Done.** Passwords are hashed with Argon2id (`Accounts::stretch`), and an old SHA-256 hash is replaced by an Argon2id one at its account's next login | T4 |
| A3 | **Done.** The whole connection is encrypted after the sealed login (`Net::Session`, network protocol 194): keys from the login's X25519 exchange plus a per-connection server key, every packet under XChaCha20-Poly1305 | T7 |
| A4 | **Done.** Create `accounts.txt`, the reports and the logs readable by the owner only, as the key file already is: `umask(077)` at the start of `HiiliServer` on Linux, and `umask 077` plus `chmod -R go-rwx` of the data folder in `hiili-server-linux.sh` and `packaging/linux/server-run.sh` | T13 |
| A5 | **Done.** `/deleteaccount <own name>` (a player's own) and `/deleteaccount <player>` (an admin's) delete an account and its personal data on every server of a cluster: `Accounts::remove`, `PlacedObjects::forgetPlayer`, `Flock::releaseAll`, `MapService::forgetExplored`, `ParcelLedger::forget`, the reporter's name in `reports.txt`; tested by `hiili_deleteprobe` | T13, Annex I Part I(2)(m) |
| A6 | **Done in the packaging**, closed once the keys are made (`tools/make-signing-keys.ps1`, once) and their public halves published. `package-windows-client.ps1` Authenticode-signs `Hiili.exe` with a self-signed certificate, and every packaging script signs its `.sha256` with the release key (`tools/sign-release.ps1`, `tools/sign-release.sh`). A certificate from a certificate authority (which would also quiet SmartScreen) is left for later | T14 |
| A7 | **Done.** `HIILI_HARDENING` in CMakeLists.txt (on by default; off only to measure it): `-fstack-protector-strong` and `-D_FORTIFY_SOURCE=2` everywhere (with the static libssp on MinGW, so no DLL comes with it), on Windows `-Wl,--dynamicbase,--high-entropy-va,--nxcompat`, on Linux `-fPIE -pie -Wl,-z,relro,-z,now,-z,noexecstack`, `-fstack-clash-protection` and `-fcf-protection=full`. `tools/hardening.cmake` checks a built program, and the three packaging scripts run it on the unstripped program and stop if a mitigation is missing. Tick cost, measured 8.12.2026 with 1000 bots (`--world none`, Windows, the same sources with and without): busy median 61.0% against 59.4%, within the run-to-run noise (about ±7 points). The client's frame cost was not measured separately: its frame is mostly the GPU's | T17 |

## 6. Accepted residual risks

- **Volumetric denial of service (T10)** is left to the hosting provider's network.
- **Trust on first use (T3)**: the first connection to a new server cannot be verified without a PKI the game does not
  have. Accepted.

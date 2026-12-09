# Accounts and moderation

[← Docs](../README.md)

## Accounts

A player is a name and a password.

**Logging in:** the game starts at a login screen. Type the server (`127.0.0.1` for one on this computer, `host:port` otherwise), your name and your password. Tick "new account" to create one (the button then says REGISTER), and press LOG IN or Enter. A failed login says why. The server and your name are remembered in `hiili-login.txt` (never the password).

After logging in, a loading screen shows how much of the ground around you is ready (at most 45 seconds; the rest streams in while you play).

**Rules:**

- Names aren't case sensitive. Passwords are 4–64 characters.
- An account can only be playing once at a time.
- Three wrong passwords in a row make the account wait (1 to 60 seconds).
- Nobody under 13 can make an account.
- Logging in needs the current Terms of Service accepted (`TermsVersion` in `src/Net/protocol.hpp`). The login screen asks once per version per computer; each account records which version it accepted and when. `--connect` accepts them for you.

**Logging out:** **Esc → LOG OUT** restarts the game at the login screen. The server sends away players who've done nothing for 15 minutes (`--idle-minutes`).

**Deleting an account:** `/deleteaccount <your name>` in chat (`/deleteaccount` alone explains what goes). It removes the account, its name from everyone's friends and blocked lists, everything the world keeps of the player (bag, gear, look, position, xp, quests), their tagged animals (wild again), explored map, parcels, linked wallet addresses and pending payments, and their name in reports they made, on every server of a cluster. What they built stays, owned by nobody. The server log, reports by others about them and Continuum versions already published stay.

### Security

- The server stores only a random salt and an Argon2id hash (19 MiB, 2 passes), never the password. Older SHA-256 hashes still log in and are upgraded when they do.
- The password and date of birth are sealed to the server's key (`src/Net/sealed.hpp`). The key is in `login-key.txt`, and the server prints its public half at start-up.
- Everything after the login, chat and game included, is encrypted both ways with keys unique to that connection. A changed or replayed packet is refused.
- The client remembers each server's key in `hiili-known-servers.txt`. If it changes, the client refuses to send the password until that line is deleted, so **keep `login-key.txt` with your backups**.

`hiili_logintest` tests all of this against a real server, and `hiili_deleteprobe` tests account deletion on a cluster of two.

### Lost passwords

A player can reset their own password if the account has an e-mail address.

- In game, `/email <address>` saves one (`/email none` removes it). The server reminds players who have none.
- On the login screen, **Forgot password?** (F3) e-mails an 8-digit code. Type the code and a new password in the same screen and press the button again.
- A code works for 15 minutes and 5 tries. Only one is sent per name per minute. The answer is the same whether or not the name or address exists, so it doesn't reveal which names are taken.
- In a cluster, ask for and use the code on the same server.

**Setting up mail:** the server doesn't send mail itself. Start it with `--mail-webhook URL` and it POSTs `{"to", "subject", "text"}` as JSON to that URL for every mail (any 2xx answer counts as sent).

`tools/mailrelay.py` is a small relay for this. It records mails to a file, or sends them over SMTP (STARTTLS) if given a mail account. Keep it on the server's own machine; it has no password (`MAILRELAY_BIND=0.0.0.0` opens it to the network).

`hiili-server-linux.sh` starts the relay itself when `server-data/mail.env` exists (`chmod 600`), with these lines:

```
MAILRELAY_SMTP_HOST=...
MAILRELAY_SMTP_PORT=587
MAILRELAY_SMTP_USER=...
MAILRELAY_SMTP_PASSWORD=...
MAILRELAY_SMTP_FROM=...      # default: the user
```

Without a mail webhook, the login screen says so, and an admin's `/passwd` is the way to reset a password.

## Admins

To make yourself an admin, stop the server, add the word `admin` at the end of your line in `accounts.txt` (`account <name> <salt> <hash> <created> admin`), and start it again. After that, `/op <player>` makes others admins.

Admins type commands in chat; only they see the commands and answers.

| Command | What it does |
| --- | --- |
| `/tp <x> <z>`, `/tp <x> <y> <z>` | Teleport to a place (onto the ground with two numbers) |
| `/tp <player>`, `/tp wanderer` | Teleport to a player, or to a wanderer |
| `/where` | Show where you are |
| `/town` | Go to the village nearest the spawn |
| `/kick <player> [reason]` | Kick a player |
| `/ban <player> [reason]`, `/unban <player>`, `/bans` | Ban (kicks too, and blocks logging in), unban, list bans |
| `/op <player>`, `/admins` | Make another account an admin; list admins |
| `/passwd <player> [new password]` | Reset a password. Without one, a random password is made and shown to the admin only |
| `/deleteaccount <player>` | Delete another (non-admin) account and everything kept of it |
| `/give <item> [count]` | Put items in your own bag: `/give iron pickaxe`, `/give lava 20`, `/give oak wood 64`. Spaces are optional; part of a name lists matches |
| `/give parcel <radius 2-128> [player]` | Give a [land parcel](../playing/land-parcels.md) |
| `/help` | List commands |

`/op` and `/ban` write the `admin` and `banned` flags into `accounts.txt`. Admins can't kick or ban each other: to remove an admin, take the flag off in the file with the server stopped (it rewrites the file). With `--no-accounts` there are no admins.

## Moderation

### Muting

`/mute <player> [minutes] [reason]` stops a player's chat (without minutes: until `/unmute <player>`). `/mutes` lists who is muted and for how long. The mute is saved on the account, so it survives logging out and restarts. The player is told for how long and why; they can still play and use commands. Admins can't be muted.

### Reports

With the chat open (Enter), a player clicks another player, or a line they said, and chooses **REPORT** and a reason (chat, griefing, cheating, name, other). This sends `/report <player> <reason> [what happened]`, which can also be typed.

The server appends it to `reports.txt` with the reported player's last 10 chat lines and where both players stood, and tells the admins online. Players can report once a minute, 6 times an hour, and the same player once in 10 minutes.

`/reports` shows the last 5, `/reports 20` more, `/reports <player>` those by or about a player, and `/reports #12` one in full.

### Chat filter

The filter runs on the server from `chatfilter.txt` (written with a starter list the first time). It has one word per line, plus a `mode` line:

- `mode mask` shows a matched word as stars; `mode block` doesn't send the line at all.
- `word` matches the word alone, `word*` words starting with it, `*word` words ending with it, `*word*` anywhere.

Capitals, look-alike characters (`4 @ 3 1 ! 0 5 $ 7`...), repeated letters and letters spaced out or split by dots are all seen through. The file is re-read a few seconds after it's saved. New account names get the same check.

In game: `/filter`, `/filter mask|block`, `/filter add <word>`, `/filter remove <word>`, `/filter test <text>`, `/filter reload`.

## Friends and private messages

Available to everyone (`src/Server/serverfriends.cpp`).

- **Friends:** **Esc → FRIENDS** lists your friends, online ones first (in violet), with a field to add one by name. No accepting needed: the one added is told and can add you back. Click a friend for SEND MESSAGE, REMOVE FRIEND and BLOCK. In chat: `/friend add <player>`, `/friend remove <player>`, `/friends`.
- **Private messages:** `/msg <player> <text>` (or `/w`, `/tell`) reaches the player wherever they are, on any server of a cluster. `/r <text>` replies to the last one who messaged you. Messages show in violet and go through the mute and chat filter like any chat.
- **Blocking:** `/block <player>`, `/unblock <player>`, `/blocked`. A blocked player's messages, chat lines and friend requests don't reach you, and you show as offline to them. Blocking a friend removes them from your friends.

Lists are saved on the account (at most 200 friends and 200 blocked) and follow the account across a cluster. They need accounts; with `--no-accounts`, only `/msg` and `/r` work. `hiili_friendprobe 127.0.0.1 PORT0 PORT1` checks it all on a cluster of two.

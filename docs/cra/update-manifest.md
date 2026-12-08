# The update manifest (`latest.json`)

The client and the server learn of a newer Hiili from one small file, `https://hiili.hoosat.fi/latest.json`
(`Net::UpdateManifestUrl`). The code is in [src/Net/updatecheck.hpp](../../src/Net/updatecheck.hpp).

The website's hourly update task (`tools/wiki/update.ps1` in the `hiili-website` repository) writes it from each new
release tag, once that release's zip is in `dist\`: `client` is the newest release in the tag's CHANGELOG, `server` the
newest one whose section does not say "the server needs no update", `security` is set when the section has a
`### Security` heading, and then `notes` is that section's first point. The site is uploaded by hand, after the download
is live.

## Format

```json
{
  "client": {"version": "1.7.2", "security": true, "notes": "Fixes a server crash from a malformed sculpt message (HIILI-2026-001)"},
  "server": {"version": "1.7.2", "security": true, "notes": "Fixes a server crash from a malformed sculpt message (HIILI-2026-001)"}
}
```

| Field | Required | Meaning |
|---|---|---|
| `client`, `server` | each optional | The newest release of that product. A product with no entry is never told of an update |
| `version` | yes | Dotted numbers, `MAJOR.MINOR.PATCH`. Compared number by number with the build's own version (`1.10.0` is newer than `1.9.3`) |
| `security` | no, default `false` | `true` when this release fixes a vulnerability. The notice says so, louder |
| `notes` | no | One short line for players. Only printable ASCII is kept, at most 160 characters |

The file carries no download address. The game always offers `Net::DownloadUrl` (https://tomulo.itch.io/hiili), so a
tampered manifest can at worst show a wrong notice, never send anyone to a wrong download.

Serve it as `application/json` over HTTPS, with a short cache lifetime (`Cache-Control: max-age=300`).

## Who is told, and how

| | When it checks | Where it says so |
|---|---|---|
| Client | Once, when the game starts | On the login screen under the form, with the hint line as a download link. Once in the game, in the chat (it stays there) with a short message above the hotbar |
| Server | At the start, then every 24 hours | One line in its log per newer version: `[server] Hiili server 1.7.2 is out (this is 1.7.1), with a SECURITY FIX: update soon. Download: ...` |

The request is a plain HTTPS GET: no cookies, no identifiers, no version in the URL. It is the same for everyone. It
runs in a thread of its own, so a slow or missing answer never holds up the game. A failed check stays silent.

Opt-out: in the client, Esc, CREDITS, CHECK FOR UPDATES: OFF (saved as `updateCheck 0` in `hiili-options.txt`), or
`--no-update-check` for one run. On the server, `--no-update-check`.

## Checking it

`hiili_updateprobe` tests the version order and the parsing. `hiili_updateprobe --live` fetches the published file and
says what a client and a server of this build would be told.

## Sample for the current release

```json
{
  "client": {"version": "1.8.0", "security": false, "notes": "Everything after the login, chat and the game included, is now encrypted both ways, and a packet changed on the way is refused."},
  "server": {"version": "1.8.0", "security": false, "notes": "Everything after the login, chat and the game included, is now encrypted both ways, and a packet changed on the way is refused."}
}
```

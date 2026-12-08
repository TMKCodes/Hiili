# Security policy

Hiili (the game client and the Hiili server) is made by Toni Lukkaroinen, its manufacturer under the EU Cyber Resilience
Act (Regulation (EU) 2024/2847). This is the coordinated vulnerability disclosure policy. The same text is published at
https://hiili.hoosat.fi/security/.

## Reporting a vulnerability

Send reports to **toni.lukkaroinen@hoosat.fi**. That address is the single point of contact for vulnerabilities in Hiili.

Please include:

- the version (`Hiili --version`, `HiiliServer --version`, or the CREDITS page in the game's Esc menu)
- what is affected (the client, the server, the wallet, the network protocol, a packaging script)
- steps to reproduce it, or a proof of concept
- what an attacker gains
- whether you know of it being exploited

Do not report a vulnerability in public (chat, notice boards, Discord, issue trackers) before it is fixed.

## What happens next

| Step | Within |
|---|---|
| We confirm we received your report | 3 working days |
| First assessment: is it a vulnerability, and how severe (CVSS v4.0) | 10 working days |
| Fix released, for critical and high severity | 30 days, sooner when it is being exploited |
| Fix released, for medium and low severity | the next release, at most 90 days |
| Public advisory | when the fix is out (see below) |

We keep you informed until it is fixed, and we credit you in the advisory unless you would rather we didn't. If the
vulnerability is in a library Hiili uses (listed in each package's `sbom.cdx.json`), we also tell that library's
maintainers.

If a vulnerability is being actively exploited, we also notify the CSIRT of Finland (NCSC-FI at Traficom) and ENISA
through the EU single reporting platform, as Article 14 of the Cyber Resilience Act requires.

## Supported versions

Each release gets security fixes for **5 years** after it comes out (the release dates are in `CHANGELOG.md`; 1.7.1, out on
30.11.2026, is supported until 30.11.2031). The fix comes as a new release, free of charge: a client and a server must run
the same network protocol, so a vulnerability in any supported release is fixed in the newest one, and you update to that.
Every release stays available for download for at least 10 years.

The game and the server tell you when a newer release is out: the login screen and the in-game chat, and the server's log.
Each release fixing a vulnerability says so in `CHANGELOG.md` under **Security**, and in the published advisory.

## Advisories

When a fix is released we publish an advisory with the CHANGELOG entry and at https://hiili.hoosat.fi/security/. It
describes the vulnerability, which versions are affected, how severe it is, and what to do: usually, install the new
release.

## Scope

In scope: the Hiili client and server built from this repository, their network protocol, the KAS wallet built into the
client, the packaging scripts, and the release downloads.

Out of scope: servers run by other people (report to their operator), the Kaspa network, api.kaspa.org, Walrus, itch.io,
denial of service by flooding the network, and social engineering.

## Safe harbour

We will not take legal action against research done in good faith under this policy. That means: you test only with
accounts and servers you own or have permission to use, you do not access, change or delete other players' data or KAS,
you do not degrade a public server for others, and you give us reasonable time to fix the problem before you disclose it.

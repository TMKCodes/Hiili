# Cyber Resilience Act

Hiili's compliance with the EU Cyber Resilience Act (Regulation (EU) 2024/2847, "CRA"). This folder holds the technical
documentation (Annex VII). It is kept with the code, so it changes along with the code.

## Hiili under the CRA

- **Product with digital elements:** the Hiili client and the Hiili server, software made available on the EU market
  (downloads from https://tomulo.itch.io/hiili). The project requests no money from players: since 1.9.0 the game sells
  nothing, for KAS or otherwise (land parcels and coin packs were sold for KAS until 1.8.0). Players can only trade KAS
  with each other for game objects at market stalls, straight from the buyer's wallet to the seller's; the project takes
  no cut and never holds the funds or the keys.
- **Manufacturer:** Toni Lukkaroinen, a natural person. Hoosat Oy hosts hiili.hoosat.fi but does not manufacture Hiili.
- **Category:** default. A game is not listed in Annex III (important) or Annex IV (critical). The built-in KAS wallet is
  not one of the listed categories either: it is not a password manager, an identity management system or a hardware
  wallet.
- **Conformity assessment:** internal control (Module A, Annex VIII Part I), done by the manufacturer. No notified body.
- **Support period:** 5 years from each release (Article 13(8)), stated to users in SECURITY.txt, SECURITY.md, `--version`
  and the CREDITS page (`Net::SupportYears`).

### Dates

| From | What applies |
|---|---|
| 11.9.2026 | Article 14 reporting: actively exploited vulnerabilities and severe incidents to the CSIRT and ENISA. **Already in force.** |
| 11.12.2027 | Everything else: the essential requirements, technical documentation, CE marking and EU declaration of conformity for every release from then on. |

## The documents

| File | What it is | CRA |
|---|---|---|
| [risk-assessment.md](risk-assessment.md) | The cybersecurity risk assessment: assets, attack surface, threats, measures, residual risks | Art. 13(2)-(4), Annex VII(3) |
| [essential-requirements.md](essential-requirements.md) | Each essential requirement, how Hiili meets it, and the open gaps | Annex I, Annex VII(6) |
| [vulnerability-handling.md](vulnerability-handling.md) | How vulnerabilities are received, fixed, disclosed and reported to authorities | Art. 13(6)-(8), Art. 14, Annex I Part II |
| [update-manifest.md](update-manifest.md) | The update check (`latest.json`): format, publishing | Annex I Part I(2)(c), Part II(7)-(8) |
| [SECURITY.txt](SECURITY.txt) | Information for users, shipped in every package | Annex II |
| [well-known-security.txt](well-known-security.txt) | RFC 9116 contact file, published at `https://hiili.hoosat.fi/.well-known/security.txt` | Annex I Part II(5)-(6) |
| [eu-declaration-of-conformity.md](eu-declaration-of-conformity.md) | The EU declaration of conformity, a template | Art. 28, Annex V |
| [../../SECURITY.md](../../SECURITY.md) | The coordinated vulnerability disclosure policy | Art. 13(8), Annex I Part II(5) |
| `sbom.cdx.json` in each package | The Software Bill of Materials (CycloneDX 1.6), made by [tools/sbom.cmake](../../tools/sbom.cmake) | Annex I Part II(1), Annex VII(8) |

The design and the code (Annex VII(2)) are described in [../HIILI_DESIGN.md](../HIILI_DESIGN.md), the README and the
comments in the code.

## Before the first release that relies on this

These are open, and only the manufacturer can close them:

1. The manufacturer's postal address is given as the postal code 28330 only. Annex II asks for a postal address: add the
   street, town and country in SECURITY.txt and the declaration of conformity. The security e-mail
   (toni.lukkaroinen@hoosat.fi) is in SECURITY.md, SECURITY.txt, well-known-security.txt and the declaration.
2. Upload the website (the `hiili-website` repository, uploaded by hand) so these go live at https://hiili.hoosat.fi/:
   `/legal/security.html` (the disclosure policy, support period, advisories, user information, and later the signed
   declaration of conformity; `/security/` forwards there), `/.well-known/security.txt`, and `/latest.json` (see
   update-manifest.md). The site's hourly update task (`tools/wiki/update.ps1`) rewrites `latest.json` and the support
   end date on the security page from each new release tag, once its zip is in `dist\`; a release is marked
   `"security": true` when its CHANGELOG section has a `### Security` heading. Until `latest.json` is live the update
   check finds nothing and stays silent. Renew the `Expires` line of security.txt before 30.11.2027.
3. Register as a manufacturer on ENISA's single reporting platform, so that a report can go out within 24 hours.
4. Keep every release downloadable for 10 years (Article 13(9)), on itch.io or at hiili.hoosat.fi, with its `.sha256` and `.sha256.sig`.
5. Work through the open gaps in [essential-requirements.md](essential-requirements.md#open-gaps).
6. Make the release signing keys once with `tools\make-signing-keys.ps1`: an Ed25519 key for the checksums
   (`%USERPROFILE%\.hiili-signing\hiili-release`, with a passphrase) and a self-signed code signing certificate for
   `Hiili.exe` (in the Windows certificate store). Commit the public halves it writes to `packaging/signing/`, and put
   `allowed_signers` and `FINGERPRINTS.txt` on `/legal/security.html`. Back both private halves up offline (the key file,
   and the certificate with `-BackupPfx`).

## Every release

1. Check the components in the SBOM for known vulnerabilities, for example by loading `sbom.cdx.json` into OSV-Scanner
   (`osv-scanner --sbom=sbom.cdx.json`) or Dependency-Track, and read the security advisories of ENet, libsecp256k1,
   Monocypher, stb, tinygltf, nlohmann/json and GLFW. No release goes out with a known exploitable vulnerability
   (Annex I Part I(2)(a)).
2. If the release fixes a vulnerability, give the CHANGELOG a **Security** section, publish an advisory
   ([vulnerability-handling.md](vulnerability-handling.md)). The `### Security` heading is what marks the release
   `"security": true` in `latest.json`.
3. Package and publish it with `publish-windows.ps1` (on Windows) and `publish-linux.sh` (on Linux): each builds
   from a clean clone of the release commit with the packaging scripts below, signs, checks and pushes to itch.io.
   The packaging scripts (`package-windows-client.ps1`, `package-linux-client.sh`, `package-linux-server.sh`): each package gets
   SECURITY.txt and sbom.cdx.json once the program passes `tools/hardening.cmake` (the exploit mitigations; a script
   stops if one is missing), and each archive gets a `.sha256` and a `.sha256.sig` (the checksum signed with the
   release key; ssh-keygen asks for its passphrase). On Windows `Hiili.exe` is Authenticode-signed before the SBOM takes
   its hash. A script without the key or the certificate warns that its package is unsigned: sign the checksums afterwards
   with `tools\sign-release.ps1` (every `dist\*.sha256` without a newer `.sig`; Linux packages built elsewhere can be
   copied into `dist\` for it) or `tools/sign-release.sh`. Publish the archive together with its `.sha256` and
   `.sha256.sig`.
4. Upload the website once the download is live: the hourly task has already rewritten `latest.json` and the support
   end date from the new tag.
5. If the release changes the risk picture (a new network service, a new file format read from others, new personal
   data, a new payment flow), update [risk-assessment.md](risk-assessment.md) and
   [essential-requirements.md](essential-requirements.md) in the same commit.
6. Keep the technical documentation (this folder, as of the release's commit) and the declaration of conformity for
   10 years after the release, or for the support period if that is longer (Article 13(13)).

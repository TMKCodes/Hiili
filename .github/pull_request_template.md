## What this changes

<!-- What does it do, and why? Link the issue if there is one (Fixes #123). -->

## How it was tested

<!-- Played it, ran a probe (tools/*probe.cpp), a load test... -->

## Checklist

- [ ] It builds on Linux or Windows (see [Building from source](https://github.com/TMKCodes/Hiili/blob/main/docs/build-from-source.md))
- [ ] Gameplay rules live in the shared code (`src/Game`, `src/Terrain`, `src/Net`), and the server checks what the client asks for
- [ ] If the network messages changed, `ProtocolVersion` in `src/Net/protocol.hpp` is bumped
- [ ] Saved worlds from before still load
- [ ] The docs and `CHANGELOG.md` are updated if players or server owners will notice

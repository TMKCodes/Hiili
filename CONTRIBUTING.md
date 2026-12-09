# Contributing to Hiili

Thanks for your interest in Hiili! Bug reports, ideas, fixes and new features are all welcome.

## Reporting bugs and ideas

- **Bugs:** open an [issue](https://github.com/TMKCodes/Hiili/issues/new/choose) using the bug report form. Include the version (`Hiili --version` or the CREDITS page), and `hiili-crash.txt` if the game crashed.
- **Ideas:** open an issue using the idea form.
- **Security holes:** please *don't* open a public issue. Follow [SECURITY.md](SECURITY.md).

## Making a change

1. **Build the game** first: see [Building from source](docs/build-from-source.md).
2. **Get to know the code:** [Engine and architecture](docs/engine/architecture.md) explains the layout, and [HIILI_DESIGN.md](docs/HIILI_DESIGN.md) the design rules.
3. **Make your change** on a fork and open a pull request. The template has a short checklist.

For a bigger change, it helps to open an issue first, so we can agree on the approach before you put in the work.

## How the code works

These rules keep the game fair and the multiplayer in sync:

- **The server decides.** The client asks; the server checks and answers. Never trust what a client sends: check reach, rate, the bag, the parcel and so on.
- **Shared code for shared rules.** Gameplay rules live in `src/Game`, `src/Terrain`, `src/Scene`, `src/Simulation` and `src/Net`, which build without Vulkan or GLFW, so the server and the client run exactly the same code. The client uses it to predict and to say no at once; the server uses it to enforce.
- **Gameplay in the simulation step**, never in rendering (see [Game loop](docs/engine/architecture.md#game-loop)).
- **Material is conserved.** Digging, crafting, trading and sculpting move things around; nothing is made from nothing.
- **Old saves keep loading.** When a saved format changes, read the old one too. New item kinds go at the end of their lists so saved ids stay put.
- **Protocol changes bump `ProtocolVersion`** in `src/Net/protocol.hpp`.
- **Mind the frame budget.** No per-frame walks over every placed object; placed pieces are static and only change when touched.

## Testing

There's no unit test suite yet. The `tools/*probe.cpp` programs (built next to the server) drive a real server through a feature: logins, the market, clusters, friends, account deletion and more. `hiili_loadtest` puts many bots on a server (see [Running a server](docs/server/running-a-server.md#load-testing)).

Every push and pull request is built on Linux by GitHub Actions, the same way a release is.

## Style

- Match the code around you: four-space indents, `camelCase` functions, the `Tomulo` namespace for the engine.
- Comments explain *why*, in plain sentences.
- Keep player-facing text short and clear.
- Update the [docs](docs/README.md) and [CHANGELOG.md](CHANGELOG.md) when players or server owners will notice your change.

## License

Hiili is licensed under the [GNU GPL v3 or later](LICENSE). By contributing, you agree that your contribution is licensed the same way.

Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).

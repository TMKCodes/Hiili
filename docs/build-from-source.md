# Building from source

[← Docs](README.md)

Hiili builds with CMake on Linux and on Windows (MinGW). A normal build makes both the game (`Hiili`) and the server (`HiiliServer`).

## Dependencies

| Dependency | Used for |
| --- | --- |
| Vulkan SDK or loader, headers and `glslc` | Graphics and shader compiler |
| GLFW 3.3+ | Windows and input |
| GLM | 3D maths |
| CMake | Building |

Bundled under `external/`, with their licenses: stb_image (images), tinyobjloader (OBJ models), tinygltf (glTF models and animations, see [Adding 3D models and animations](adding-3d-models-and-animations.md)), ENet (networking), and the wallet's crypto libraries (libsecp256k1, BLAKE3, Argon2, Monocypher).

**Arch-based (Wayland):**
```
pamac install vulkan-tools vulkan-validation-layers shaderc glfw-wayland glm cmake
```

**Debian / Ubuntu:**
```
sudo apt install cmake g++ libvulkan-dev vulkan-validationlayers glslc libglfw3-dev libglm-dev
```

## Get the code

```
git clone https://github.com/TMKCodes/Hiili.git
cd Hiili
```

## Linux

Compile the shaders, then build and run from `build/`:

```
mkdir -p build/shaders
glslc shaders/shader.vert -o build/shaders/vert.spv
glslc shaders/shader.frag -o build/shaders/frag.spv
cmake -S . -B build
cmake --build build -j 8
cd build && ./Hiili
```

`hiili-linux.sh` does the same in one go.

## Windows (MinGW)

Install the Vulkan SDK, CMake and a MinGW toolchain (e.g. TDM-GCC), and download the GLFW 64-bit Windows binaries and GLM. Then create `.env.cmake` in the repository root (it's gitignored):

```cmake
set(MINGW_PATH "C:/TDM-GCC-64")
set(VULKAN_SDK_PATH "C:/VulkanSDK/<version>")
set(GLFW_PATH "C:/libs/glfw")
set(GLM_PATH "C:/libs/glm")
```

Then in PowerShell:

```powershell
mkdir build\shaders -Force
glslc shaders\shader.vert -o build\shaders\vert.spv
glslc shaders\shader.frag -o build\shaders\frag.spv
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j 8
cd build; .\Hiili.exe
```

## Server only

For headless machines, `-DHIILI_BUILD_CLIENT=OFF` builds just `HiiliServer`. It needs only a C/C++ compiler, CMake and GLM: no Vulkan, GLFW or shaders.

```
# Linux (Debian/Ubuntu: sudo apt install cmake g++ libglm-dev)
cmake -S . -B build-server -DHIILI_BUILD_CLIENT=OFF
cmake --build build-server -j 8
./build-server/HiiliServer
```

```powershell
# Windows (.env.cmake needs MINGW_PATH and GLM_PATH)
cmake -S . -B build-server -G "MinGW Makefiles" -DHIILI_BUILD_CLIENT=OFF
cmake --build build-server -j 8
.\build-server\HiiliServer.exe
```

## Good to know

- **Always run the game from `build/`.** Shaders, textures and models are loaded relative to the working directory, and the build copies `textures/` and `models/` there.
- **Re-run `cmake`** after adding new source or asset files.
- **Debug builds** (no `NDEBUG`) turn on the Vulkan validation layers.
- **Hardening** (`HIILI_HARDENING`, on by default) builds every program with the stack protector, `_FORTIFY_SOURCE`, ASLR and DEP, and on Linux PIE and full RELRO. `cmake -DEXE=<program> -P tools/hardening.cmake` checks any build.
- `--stats` prints the simulation and render rates once a second, e.g. `./Hiili --stats`.
- The game is played on a server. `run-multiplayer.ps1` starts a local server and a client; see [Running a server](server/running-a-server.md).

## Helper scripts

| Script | What it does |
| --- | --- |
| `hiili-linux.sh` | Compiles the shaders, builds and runs the game on Linux |
| `hiili-server-linux.sh` | Pulls the latest code (`--no-pull` skips), builds the server alone and runs it, with data in `server-data/` (`--data DIR`) and output appended to `server-data/server.log`. Other options go to the server (e.g. `--port 7800`); `--skip-build` runs the last build. It also raises Linux's socket buffer caps to 32 MB (kept in `/etc/sysctl.d/90-hiili.conf`) and the network card's receive ring to its maximum, because small buffers make players time out. Ctrl+C stops and saves |
| `run-multiplayer.ps1` | Windows: starts a local server and one client at the login screen |
| `package-windows-client.ps1` | Builds the Windows client in `build-dist\` and zips it with shaders, textures and models to `dist\Hiili-<version>-windows.zip`. `-Server host:port` pre-fills the login screen |
| `package-linux-client.sh` | The same on Linux: builds in `build-dist-linux/` and packs `dist/Hiili-<version>-linux-x86_64.tar.gz` (and an AppImage when `appimagetool` is on PATH or `APPIMAGETOOL=` is set). Options: `--server host:port`, `--no-appimage`, `--clean` |
| `package-linux-server.sh` | Packages the Linux server |
| `publish-windows.ps1`, `publish-linux.sh` | The release: each checks out the release commit in a clean clone, builds the packages there (Linux ones in a Debian 12 container, for glibc 2.36), signs them, checks checksums and signatures, and pushes them to itch.io with butler (`windows`, `linux` and `linux-server` channels). `-NoPush` / `--no-push` builds, signs and checks only |

### About the Linux package

Players run `Hiili`, a launcher (`packaging/linux/launcher.sh`) that first checks glibc, the libraries and above all Vulkan, and says what to install on their distribution (in a window when there's no terminal). `--install-desktop` adds it to the application menu. The game is linked with libstdc++ inside and brings its own `libglfw.so.3` in `lib/`, so build on the oldest distribution it should run on (the README in the package names the glibc it needs).

The Windows package needs only a Vulkan-capable graphics driver.

## Crashes

When the game crashes (Windows) or stops on an error, it writes what happened to `hiili-crash.txt` next to it (an error also shows in a message box). The stack is offsets into `Hiili.exe`. Every build keeps line tables (`-g1`), so with the same build:

```
addr2line -f -C -i -e Hiili.exe ADDRESS
```

where ADDRESS is 0x140000000 + the offset, gives the function, file and line.

#!/usr/bin/env bash
# Builds the Hiili client for Linux and packs it into a .tar.gz (and an AppImage, if appimagetool is here) to give to
# other players. The Linux match of package-windows-client.ps1.
#
# Needs (Debian / Ubuntu):  sudo apt install cmake g++ libvulkan-dev glslc libglfw3-dev libglm-dev
#       (Fedora):           sudo dnf install cmake gcc-c++ vulkan-loader-devel glslc glfw-devel glm-devel
#       (Arch):             sudo pacman -S cmake gcc vulkan-icd-loader vulkan-headers shaderc glfw glm
#
# Usage: ./package-linux-client.sh [--server host[:port]] [--clean] [--jobs N] [--appimage | --no-appimage]
#   --server HOST[:PORT]  filled in on the login screen the first time the game starts
#   --clean               delete build-dist-linux/ first and configure from scratch
#   --jobs N              build with N jobs (default: the number of processors)
#   --appimage            also make an AppImage, and fail if appimagetool is not found (default: make one if it is found)
#   --no-appimage         make only the .tar.gz
#
# Builds in build-dist-linux/ (not build/, so a game running from build/ is left alone), compiles the shaders, and puts the
# game with everything it loads into dist/linux/Hiili/:
#     Hiili             the launcher players start (packaging/linux/launcher.sh): checks for Vulkan, glibc and the
#                       libraries first and says what to install, then starts bin/Hiili; --install-desktop puts it in the menu
#     bin/Hiili         the game, built with libstdc++ and libgcc inside it, and looking for libraries in lib/ first
#     lib/              the libraries it needs that a desktop Linux may not have (libglfw.so.3)
#     shaders/*.spv, textures/, models/, hiili.png, LICENSE.txt, THIRD-PARTY-NOTICES.txt, SECURITY.txt, sbom.cdx.json, README.txt
# then packs that folder to dist/Hiili-<version>-linux-x86_64.tar.gz. The game needs from the system only glibc (the version
# goes in the README), the Vulkan loader (libvulkan.so.1) with a driver, X11 or Wayland, and ALSA for sound (without it the game
# is silent).
# With appimagetool (https://github.com/AppImage/appimagetool/releases; on PATH, or APPIMAGETOOL=/path/to/it) the same folder
# also becomes dist/Hiili-<version>-x86_64.AppImage. The AppImage keeps the player's files in ~/.local/share/Hiili.
#
# Build on the oldest distribution the package should run on: the game needs the glibc it was built against or newer.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-dist-linux"
dist="$root/dist"
stage="$dist/linux"
package="$stage/Hiili"
server=""
clean=0
jobs="$(nproc 2> /dev/null || echo 4)"
appimage=auto

while [ $# -gt 0 ]; do
    case "$1" in
        --server)
            [ $# -ge 2 ] || { echo "--server needs host or host:port" >&2; exit 1; }
            server="$2"
            shift ;;
        --clean) clean=1 ;;
        --jobs)
            [ $# -ge 2 ] || { echo "--jobs needs a number" >&2; exit 1; }
            jobs="$2"
            shift ;;
        --appimage) appimage=yes ;;
        --no-appimage) appimage=no ;;
        -h|--help)
            sed -n '2,29p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *)
            echo "Unknown option: $1 (see --help)" >&2
            exit 1 ;;
    esac
    shift
done

say() { printf '\033[36m== %s\033[0m\n' "$*"; }
warn() { printf '\033[33mWarning: %s\033[0m\n' "$*" >&2; }
run() { printf '\033[90m> %s\033[0m\n' "$*"; "$@"; }

if [ "$(uname -s)" != "Linux" ]; then
    echo "This makes the Linux package and runs on Linux; on Windows use package-windows-client.ps1" >&2
    exit 1
fi

# ---- Tools
missing=()
command -v cmake > /dev/null || missing+=(cmake)
command -v c++ > /dev/null || command -v g++ > /dev/null || missing+=(g++)
command -v objdump > /dev/null || missing+=("objdump (binutils)")
command -v ldd > /dev/null || missing+=(ldd)
if command -v glslc > /dev/null; then
    shader_compiler=(glslc)
elif command -v glslangValidator > /dev/null; then
    shader_compiler=(glslangValidator -V)
else
    missing+=("glslc (or glslangValidator)")
fi
if [ ${#missing[@]} -gt 0 ]; then
    echo "Missing: ${missing[*]}. See the top of this script for what to install." >&2
    exit 1
fi

appimagetool=""
if [ "$appimage" != no ]; then
    if [ -n "${APPIMAGETOOL:-}" ]; then
        appimagetool="$APPIMAGETOOL"
    elif command -v appimagetool > /dev/null; then
        appimagetool="$(command -v appimagetool)"
    elif command -v appimagetool-x86_64.AppImage > /dev/null; then
        appimagetool="$(command -v appimagetool-x86_64.AppImage)"
    fi
    if [ -z "$appimagetool" ] && [ "$appimage" = yes ]; then
        echo "appimagetool not found: put it on PATH or set APPIMAGETOOL (https://github.com/AppImage/appimagetool/releases)" >&2
        exit 1
    fi
fi

# ---- Version: the project's, and the commit it is built from (+ "-modified" with uncommitted changes)
version="$(sed -n 's/^project([^ ]* VERSION \([0-9.]*\)).*/\1/p' "$root/CMakeLists.txt" | head -n 1)"
version="${version:-0.0.0}"
if commit="$(git -C "$root" rev-parse --short HEAD 2> /dev/null)" && [ -n "$commit" ]; then
    version="$version-$commit"
    if [ -n "$(git -C "$root" status --porcelain --untracked-files=no 2> /dev/null)" ]; then
        version="$version-modified"
    fi
fi

# ---- Build
if [ "$clean" -eq 1 ] && [ -d "$build" ]; then
    say "Removing build-dist-linux/"
    rm -rf "$build"
fi
say "Building Hiili $version (release) in build-dist-linux/"
# libstdc++ and libgcc go inside the game, so it does not need the C++ library of the distribution it was built on. The game
# looks for libraries in ../lib (next to bin/) before the system's: the libglfw.so.3 it brings along.
run cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc" \
    -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON "-DCMAKE_INSTALL_RPATH=\$ORIGIN/../lib"
run cmake --build "$build" --target Hiili -j "$jobs"

# ---- Package folder
say "Collecting the game into dist/linux/Hiili"
# A copy of the game running from dist/ would keep its old binary open: stop it (the builds in build-dist-linux/ and build/ are left alone).
if command -v pgrep > /dev/null; then
    for pid in $(pgrep -x Hiili 2> /dev/null || true); do
        exe="$(readlink -f "/proc/$pid/exe" 2> /dev/null || true)"
        case "$exe" in
            "$package"/*)
                warn "Stopping Hiili running from dist/ (pid $pid)"
                kill "$pid" 2> /dev/null || true
                for _ in 1 2 3 4 5 6 7 8 9 10; do kill -0 "$pid" 2> /dev/null || break; sleep 0.5; done
                kill -9 "$pid" 2> /dev/null || true ;;
        esac
    done
fi
rm -rf "$package" "$stage/Hiili.AppDir"
mkdir -p "$package/bin" "$package/lib" "$package/shaders" "$package/textures" "$package/models"

# The exploit mitigations (stack protector, PIE, full RELRO...), checked on the unstripped program: none may be missing.
# See docs/cra/.
run cmake "-DEXE=$build/Hiili" -P "$root/tools/hardening.cmake"
game="$package/bin/Hiili"
cp "$build/Hiili" "$game"
# Smaller without the symbols (the unstripped one stays in build-dist-linux/, for addr2line on a crash address).
command -v strip > /dev/null && strip "$game"

run "${shader_compiler[@]}" "$root/shaders/shader.vert" -o "$package/shaders/vert.spv"
run "${shader_compiler[@]}" "$root/shaders/shader.frag" -o "$package/shaders/frag.spv"
run "${shader_compiler[@]}" "$root/shaders/shadow.vert" -o "$package/shaders/shadow.vert.spv"
run "${shader_compiler[@]}" "$root/shaders/grass.vert" -o "$package/shaders/grass.vert.spv"
run "${shader_compiler[@]}" "$root/shaders/grass.frag" -o "$package/shaders/grass.frag.spv"
find "$root/textures" -maxdepth 1 -type f \( -name '*.png' -o -name '*.jpg' \) -exec cp {} "$package/textures/" \;
find "$root/models" -maxdepth 1 -type f \( -name '*.obj' -o -name '*.mtl' -o -name '*.gltf' -o -name '*.glb' -o -name '*.bin' \) \
    -exec cp {} "$package/models/" \;

# Libraries the game needs directly that a desktop Linux does not always have go into lib/ (the game's run path). The rest
# must come from the system: glibc's, the Vulkan loader (it finds the driver, which must match the system), and the
# window system's, which glfw uses.
is_system_library() {
    case "$1" in
        linux-vdso.so*|ld-linux*|libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*) return 0 ;;
        libgcc_s.so*|libstdc++.so*) return 0 ;;
        libvulkan.so*|libGL*.so*|libEGL.so*|libdrm.so*) return 0 ;;
        libX*.so*|libxcb*.so*|libwayland-*.so*|libxkbcommon*.so*|libdecor*.so*|libasound.so*) return 0 ;;
    esac
    return 1
}
needed_of() { objdump -p "$1" | awk '/^ *NEEDED/ { print $2 }'; }
resolved="$(ldd "$build/Hiili")"
for library in $(needed_of "$game"); do
    is_system_library "$library" && continue
    path="$(printf '%s\n' "$resolved" | awk -v want="$library" '$1 == want && $2 == "=>" { print $3; exit }')"
    if [ -n "$path" ] && [ -f "$path" ]; then
        echo "Adding $library"
        cp -L "$path" "$package/lib/$library"
        strip --strip-unneeded "$package/lib/$library" 2> /dev/null || true
        for inner in $(needed_of "$package/lib/$library"); do
            is_system_library "$inner" || warn "$library needs $inner, which is not included: players need it from their system"
        done
    else
        warn "the game needs $library, which was not found to include"
    fi
done
case "$(needed_of "$game" | tr '\n' ' ')" in
    *libstdc++*) warn "the game still needs libstdc++.so: players need one as new as this system's" ;;
esac

# The newest glibc version anything in the package needs: the oldest system it runs on.
min_glibc="$( { objdump -T "$game"; for so in "$package"/lib/*.so*; do [ -e "$so" ] && objdump -T "$so"; done; } \
    | grep -o 'GLIBC_[0-9][0-9.]*' | sed 's/GLIBC_//' | sort -uV | tail -n 1)"
min_glibc="${min_glibc:-2.17}"
echo "Needs glibc $min_glibc or newer"

sed "s/@MIN_GLIBC@/$min_glibc/" "$root/packaging/linux/launcher.sh" > "$package/Hiili"
chmod 755 "$package/Hiili" "$game"
cp "$root/packaging/linux/hiili.png" "$package/hiili.png"

if [ -n "$server" ]; then
    # The login screen starts with this server filled in (the player's own choice is saved over it).
    printf 'server %s\n' "$server" > "$package/hiili-login.txt"
fi

# The GPL the game is under, and the licenses of the libraries in it.
cp "$root/LICENSE" "$package/LICENSE.txt"
cp "$root/THIRD-PARTY-NOTICES.txt" "$package/"
# The Cyber Resilience Act's user information (support period, reporting a vulnerability, updates, removing your data) and the
# Software Bill of Materials: what the game is built of, with versions, and the hashes of the program and lib/ as shipped. See docs/cra/.
cp "$root/docs/cra/SECURITY.txt" "$package/"
compiler="$(command -v c++ || command -v g++ || true)"
run cmake -DPRODUCT=client "-DVERSION=$version" "-DOUT=$package/sbom.cdx.json" "-DEXE=$game" "-DPACKAGE_DIR=$package" \
    "-DCOMPILER=$compiler" -P "$root/tools/sbom.cmake"

cat > "$package/README.txt" << EOF
Hiili $version

For ages 13 and up. Creating an account means accepting the Terms of Service; the login screen links to them and to the Privacy Policy.
Health warning: the game has flashing lights (lightning, fire, spells), which can cause seizures in a few people. If you feel unwell, stop playing.
Use a password you use nowhere else.
Security: SECURITY.txt says how long this version gets security updates, how the game tells you of a new one, where to report
a vulnerability and how to remove your data. sbom.cdx.json lists the software the game is built of.
License: free software under the GNU General Public License version 3 or later (LICENSE.txt), with the source at
https://github.com/TMKCodes/Hiili. THIRD-PARTY-NOTICES.txt lists the libraries in it and their licenses.

Requirements: 64-bit Linux (x86_64) with glibc $min_glibc or newer (Ubuntu, Debian, Fedora, Arch, openSUSE... of the
last few years), X11 or Wayland, and a graphics card with a Vulkan driver: Mesa's for AMD and Intel (on Debian and Ubuntu
the packages libvulkan1 and mesa-vulkan-drivers), NVIDIA's own driver for NVIDIA. Sound needs ALSA (or PipeWire /
PulseAudio with their ALSA plugin, as most desktops have).

Start: unpack the whole folder anywhere (tar xzf Hiili-$version-linux-x86_64.tar.gz) and run ./Hiili in it. It checks
first that the computer has what the game needs and says what to install if not. ./Hiili --install-desktop puts Hiili in
the desktop's application menu. The game keeps its settings in the folder (or, if it cannot write there, in
~/.local/share/Hiili). The AppImage: make it executable (chmod +x) and run it; it keeps its settings in ~/.local/share/Hiili.
On the login screen enter the server (host, or host:port; the default port is 7777), a name and a password.
The first time, tick "Create a new account" to make your account on that server.

Controls
  W A S D        move              Space          jump
  Right mouse    hold to look      Ctrl + wheel   zoom, V first / third person
  1-9 or wheel   pick from the hotbar (hand, building pieces, hammer, shovel, pickaxe, axe, bucket)
  Left mouse     use: place, dig, chop, scoop water
  Right mouse    click: put down / pour (with the shovel, pickaxe or bucket), pick up (hand)
  G              hold to dump a pile; Z / C make it smaller / larger
  Tab            which carried material the shovel and pickaxe put down
  R T Y          turn / pitch / roll a building piece (Shift: back), Backspace: reset
  X or Delete    remove the object you aim at
  M              mute
EOF

# ---- .tar.gz
archive="$dist/Hiili-$version-linux-x86_64.tar.gz"
rm -f "$archive"
tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "$archive" Hiili
# Its SHA-256, to publish next to the download (docs/cra/: players can check what they got).
(cd "$(dirname "$archive")" && sha256sum "$(basename "$archive")" > "$(basename "$archive").sha256")
sums=("$archive.sha256")
say "Done: $archive ($(du -h "$archive" | cut -f1))"
echo "   Share it with its .sha256 and .sha256.sig; players unpack it and run Hiili/Hiili."

# ---- AppImage
if [ -n "$appimagetool" ]; then
    appdir="$stage/Hiili.AppDir"
    say "Making the AppImage"
    cp -a "$package" "$appdir"
    ln -s Hiili "$appdir/AppRun"
    ln -s hiili.png "$appdir/.DirIcon"
    cat > "$appdir/hiili.desktop" << EOF
[Desktop Entry]
Type=Application
Name=Hiili
Comment=Multiplayer sandbox world
Exec=Hiili
Icon=hiili
Terminal=false
Categories=Game;
EOF
    image="$dist/Hiili-$version-x86_64.AppImage"
    rm -f "$image"
    # (appimagetool is an AppImage itself: without FUSE, APPIMAGE_EXTRACT_AND_RUN=1 runs it anyway.)
    export ARCH=x86_64
    if run "$appimagetool" --no-appstream "$appdir" "$image"; then
        (cd "$(dirname "$image")" && sha256sum "$(basename "$image")" > "$(basename "$image").sha256")
        sums+=("$image.sha256")
        say "Done: $image ($(du -h "$image" | cut -f1))"
    else
        warn "appimagetool failed (no FUSE? try APPIMAGE_EXTRACT_AND_RUN=1 ./package-linux-client.sh): only the .tar.gz was made"
    fi
    rm -rf "$appdir"
elif [ "$appimage" = auto ]; then
    echo "   (No AppImage: appimagetool not found. See --help.)"
fi

# ---- The checksums signed with the release key (.sha256.sig; tools/sign-release.sh, docs/cra/). Without the key
# (HIILI_SIGNING_KEY, or ~/.hiili-signing/hiili-release) they stay unsigned: sign them later, here or on Windows.
bash "$root/tools/sign-release.sh" --if-key "${sums[@]}"

#!/usr/bin/env bash
# Builds the Hiili client and starts it (Linux). Needs a compiler, CMake, the Vulkan and GLFW headers and a shader compiler:
#   sudo apt install cmake g++ libvulkan-dev glslc libglfw3-dev libglm-dev        (Debian / Ubuntu)
#   sudo dnf install cmake gcc-c++ vulkan-loader-devel glslc glfw-devel glm-devel  (Fedora)
#   sudo pacman -S cmake gcc vulkan-icd-loader vulkan-headers shaderc glfw glm     (Arch)
# and, to run, a Vulkan driver: Mesa's for AMD and Intel (Debian / Ubuntu: mesa-vulkan-drivers), NVIDIA's own for NVIDIA.
#
# Usage: ./hiili-client-linux.sh [--skip-build] [--no-pull] [--clean] [client options...]
#   ./hiili-client-linux.sh                                git pull, build, then start at the login screen
#   ./hiili-client-linux.sh --connect host:7777 --stats    anything else goes to the client (options: docs/server/running-a-server.md)
#   ./hiili-client-linux.sh --skip-build                   start the last build (no pull either)
#   ./hiili-client-linux.sh --no-pull                      build what is checked out now
#   ./hiili-client-linux.sh --clean                        delete build-client/ first and configure from scratch
#
# Before a build the script pulls the latest code (git pull --ff-only; a failed pull is reported and the build goes on).
# It builds in build-client/ next to this script (not build/, which other scripts and editors use), compiles the shaders
# into build-client/shaders and starts the game there: its settings (hiili-options.txt, the login, the known servers) are
# kept in build-client/, so rebuilding keeps them. The build is made for this machine's processor with link-time
# optimisation (HIILI_NATIVE, HIILI_LTO); HIILI_PORTABLE=1 in the environment leaves both out, and a tuned build that fails
# is made again without them. To give the game to other players use package-linux-client.sh instead.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-client"
skip_build=0
pull=1
clean=0
client_args=()
original_args=("$@")

while [ $# -gt 0 ]; do
    case "$1" in
        --skip-build) skip_build=1; pull=0 ;;
        --no-pull) pull=0 ;;
        --clean) clean=1 ;;
        -h|--help)
            sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) client_args+=("$1") ;;
    esac
    shift
done

if [ "$(uname -s)" != "Linux" ]; then
    echo "This builds the client on Linux; on Windows use run-multiplayer.ps1" >&2
    exit 1
fi

if [ "$pull" -eq 1 ] && command -v git > /dev/null && git -C "$root" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    echo "== Pulling the latest code"
    script_before="$(git -C "$root" hash-object "$root/hiili-client-linux.sh")"
    if git -C "$root" pull --ff-only; then
        # The pull brought a new version of this script: run that one instead (without pulling again).
        if [ "$(git -C "$root" hash-object "$root/hiili-client-linux.sh")" != "$script_before" ]; then
            exec "$root/hiili-client-linux.sh" --no-pull ${original_args[@]+"${original_args[@]}"}
        fi
    else
        echo "== git pull failed (local changes, or no network?): building what is checked out" >&2
    fi
fi

if [ "$skip_build" -eq 0 ]; then
    # ---- Tools and libraries
    missing=()
    command -v cmake > /dev/null || missing+=(cmake)
    command -v g++ > /dev/null || command -v c++ > /dev/null || missing+=(g++)
    if command -v glslc > /dev/null; then
        shader_compiler=(glslc)
    elif command -v glslangValidator > /dev/null; then
        shader_compiler=(glslangValidator -V)
    else
        missing+=("glslc (or glslangValidator)")
    fi
    if command -v pkg-config > /dev/null; then
        pkg-config --exists vulkan || missing+=("the Vulkan headers (libvulkan-dev)")
        pkg-config --exists glfw3 || missing+=("GLFW (libglfw3-dev)")
    fi
    if [ ${#missing[@]} -gt 0 ]; then
        echo "Missing: ${missing[*]}. See the top of this script for what to install." >&2
        exit 1
    fi

    if [ "$clean" -eq 1 ] && [ -d "$build" ]; then
        echo "== Removing build-client/"
        rm -rf "$build"
    fi

    # ---- The game
    echo "== Building Hiili in $build"
    jobs="$(nproc 2> /dev/null || echo 4)"
    if [ "${HIILI_PORTABLE:-0}" = "1" ]; then
        tuned=(-DHIILI_NATIVE=OFF -DHIILI_LTO=OFF)
    else
        tuned=(-DHIILI_NATIVE=ON -DHIILI_LTO=ON)
    fi
    if ! { cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release "${tuned[@]}" \
           && cmake --build "$build" --target Hiili -j "$jobs"; }; then
        if [ "${HIILI_PORTABLE:-0}" = "1" ]; then
            exit 1
        fi
        echo "== The native, link-time optimised build failed: building without those" >&2
        cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DHIILI_NATIVE=OFF -DHIILI_LTO=OFF
        cmake --build "$build" --target Hiili -j "$jobs"
    fi

    # ---- The shaders, under the names the game loads (the textures and models are copied by the build)
    echo "== Compiling the shaders"
    mkdir -p "$build/shaders"
    "${shader_compiler[@]}" "$root/shaders/shader.vert" -o "$build/shaders/vert.spv"
    "${shader_compiler[@]}" "$root/shaders/shader.frag" -o "$build/shaders/frag.spv"
    "${shader_compiler[@]}" "$root/shaders/shadow.vert" -o "$build/shaders/shadow.vert.spv"
    "${shader_compiler[@]}" "$root/shaders/grass.vert" -o "$build/shaders/grass.vert.spv"
    "${shader_compiler[@]}" "$root/shaders/grass.frag" -o "$build/shaders/grass.frag.spv"
fi

game="$build/Hiili"
if [ ! -x "$game" ]; then
    echo "$game not found: run without --skip-build first" >&2
    exit 1
fi
if [ ! -f "$build/shaders/frag.spv" ]; then
    echo "$build/shaders has no shaders: run without --skip-build first" >&2
    exit 1
fi

# The Vulkan loader finds the driver; without one the game cannot open its window.
if command -v ldconfig > /dev/null && ! ldconfig -p 2> /dev/null | grep -q 'libvulkan\.so\.1'; then
    echo "== No Vulkan loader (libvulkan.so.1) found: install libvulkan1 and your card's Vulkan driver (mesa-vulkan-drivers)" >&2
fi

# The game loads shaders/, textures/ and models/ from where it starts, and keeps its settings there.
cd "$build"
echo "== Starting Hiili $(date '+%F %T')"
exec "$game" ${client_args[@]+"${client_args[@]}"}

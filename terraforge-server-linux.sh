#!/usr/bin/env bash
# Builds the headless TerraForgeServer and runs it (Linux). No Vulkan, GLFW or shaders needed: only
#   sudo apt install cmake g++ libglm-dev        (Debian / Ubuntu)
#   sudo dnf install cmake gcc-c++ glm-devel     (Fedora)
#
# Usage: ./terraforge-server-linux.sh [--skip-build] [--data DIR] [server options...]
#   ./terraforge-server-linux.sh                      build, then serve on port 7777 (all interfaces)
#   ./terraforge-server-linux.sh --port 7800 --stats  anything else goes to the server (options: README)
#   ./terraforge-server-linux.sh --skip-build         run the last build
#
# The world (world.txt, world.terrain) and the accounts (accounts.txt) live in the data directory, by default
# server-data/ next to this script (or $TERRAFORGE_DATA), so rebuilding never touches them. Players connect to
# this machine's address on UDP port 7777 (open it in the firewall, e.g. sudo ufw allow 7777/udp).
# Stop with Ctrl+C (or kill): the server saves the world on the way out. To keep it running after you log
# out, start it in tmux or screen, or with: nohup ./terraforge-server-linux.sh > server.log 2>&1 &
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-server"
data="${TERRAFORGE_DATA:-$root/server-data}"
skip_build=0
server_args=()

while [ $# -gt 0 ]; do
    case "$1" in
        --skip-build) skip_build=1 ;;
        --data)
            [ $# -ge 2 ] || { echo "--data needs a directory" >&2; exit 1; }
            data="$2"
            shift ;;
        -h|--help)
            sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) server_args+=("$1") ;;
    esac
    shift
done

if [ "$skip_build" -eq 0 ]; then
    missing=()
    command -v cmake > /dev/null || missing+=(cmake)
    command -v g++ > /dev/null || command -v c++ > /dev/null || missing+=(g++)
    if [ ${#missing[@]} -gt 0 ]; then
        echo "Missing: ${missing[*]}. Install with: sudo apt install cmake g++ libglm-dev" >&2
        exit 1
    fi
    echo "== Building TerraForgeServer in $build"
    cmake -S "$root" -B "$build" -DTERRAFORGE_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build "$build" --target TerraForgeServer -j "$(nproc 2> /dev/null || echo 4)"
fi

server="$build/TerraForgeServer"
if [ ! -x "$server" ]; then
    echo "$server not found: run without --skip-build first" >&2
    exit 1
fi

mkdir -p "$data"
cd "$data"
echo "== Starting TerraForgeServer in $data (Ctrl+C stops and saves)"
# exec: the server gets Ctrl+C and kill directly, and saves before it exits.
exec "$server" ${server_args[@]+"${server_args[@]}"}

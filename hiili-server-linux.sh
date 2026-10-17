#!/usr/bin/env bash
# Builds the headless HiiliServer and runs it (Linux). No Vulkan, GLFW or shaders needed: only
#   sudo apt install cmake g++ libglm-dev        (Debian / Ubuntu)
#   sudo dnf install cmake gcc-c++ glm-devel     (Fedora)
#
# Usage: ./hiili-server-linux.sh [--skip-build] [--data DIR] [server options...]
#   ./hiili-server-linux.sh                      build, then serve on port 7777 (all interfaces)
#   ./hiili-server-linux.sh --port 7800 --stats  anything else goes to the server (options: README)
#   ./hiili-server-linux.sh --skip-build         run the last build
#
# The world (world.txt, world.terrain) and the accounts (accounts.txt) live in the data directory, by default
# server-data/ next to this script (or $HIILI_DATA), so rebuilding never touches them. What the server prints
# is also added to server.log there. Players connect to
# this machine's address on UDP port 7777 (open it in the firewall, e.g. sudo ufw allow 7777/udp).
# Stop with Ctrl+C (or kill): the server saves the world on the way out. To keep it running after you log
# out, start it in tmux or screen, or with: nohup ./hiili-server-linux.sh > /dev/null 2>&1 &
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-server"
data="${HIILI_DATA:-$root/server-data}"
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
            sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'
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
    echo "== Building HiiliServer in $build"
    cmake -S "$root" -B "$build" -DHIILI_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build "$build" --target HiiliServer -j "$(nproc 2> /dev/null || echo 4)"
fi

server="$build/HiiliServer"
if [ ! -x "$server" ]; then
    echo "$server not found: run without --skip-build first" >&2
    exit 1
fi

# The server asks for 16 MB socket buffers; Linux gives at most net.core.rmem_max / wmem_max (about 208 KB by default),
# and with hundreds of players the kernel then drops their packets in bursts and they time out.
for key in net.core.rmem_max net.core.wmem_max; do
    value="$(sysctl -n "$key" 2> /dev/null || echo 0)"
    if [ "$value" -lt 16777216 ]; then
        echo "== $key is $value: too small for many players. Raise it with:"
        echo "     sudo sysctl -w net.core.rmem_max=33554432 net.core.wmem_max=33554432"
        echo "   and keep it with: printf 'net.core.rmem_max=33554432\nnet.core.wmem_max=33554432\n' | sudo tee /etc/sysctl.d/90-hiili.conf"
        break
    fi
done

mkdir -p "$data"
cd "$data"
# Everything the server prints goes to server.log in the data directory too (added to the end). tee -i: Ctrl+C
# stops the server, not the log, so what it prints while saving on the way out is kept.
exec > >(tee -ai "$data/server.log") 2>&1
echo "== Starting HiiliServer in $data (Ctrl+C stops and saves) $(date '+%F %T')"
# exec: the server gets Ctrl+C and kill directly, and saves before it exits.
exec "$server" ${server_args[@]+"${server_args[@]}"}

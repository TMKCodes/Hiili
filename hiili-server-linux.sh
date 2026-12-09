#!/usr/bin/env bash
# Builds the headless HiiliServer and runs it (Linux). No Vulkan, GLFW or shaders needed: only
#   sudo apt install cmake g++ libglm-dev        (Debian / Ubuntu)
#   sudo dnf install cmake gcc-c++ glm-devel     (Fedora)
#
# Usage: ./hiili-server-linux.sh [--skip-build] [--no-pull] [--data DIR] [server options...]
#   ./hiili-server-linux.sh                      git pull, build, then serve on port 7777 (all interfaces)
#   ./hiili-server-linux.sh --port 7800 --stats  anything else goes to the server (options: docs/server/running-a-server.md)
#   ./hiili-server-linux.sh --skip-build         run the last build (no pull either)
#   ./hiili-server-linux.sh --no-pull            build what is checked out now
#
# Before a build the script pulls the latest code (git pull --ff-only; a failed pull is reported and the build goes
# on). If the socket buffer caps (net.core.rmem_max / wmem_max) are under 16 MB it raises them to 32 MB with sudo
# and keeps them in /etc/sysctl.d/90-hiili.conf, and it raises the network card's receive ring to its most (ethtool -G)
# (sudo may ask for your password; without a terminal it only warns).
#
# The world (world.txt, world.terrain) and the accounts (accounts.txt) live in the data directory, by default
# server-data/ next to this script (or $HIILI_DATA), so rebuilding never touches them. What the server prints
# is also added to the daily logs in logs/ there. Players connect to
# this machine's address on UDP port 7777 (open it in the firewall, e.g. sudo ufw allow 7777/udp).
# Stop with Ctrl+C (or kill): the server saves the world on the way out. To keep it running after you log
# out, start it in tmux or screen, or with: nohup ./hiili-server-linux.sh > /dev/null 2>&1 &
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-server"
data="${HIILI_DATA:-$root/server-data}"
skip_build=0
pull=1
server_args=()
original_args=("$@")

while [ $# -gt 0 ]; do
    case "$1" in
        --skip-build) skip_build=1; pull=0 ;;
        --no-pull) pull=0 ;;
        --data)
            [ $# -ge 2 ] || { echo "--data needs a directory" >&2; exit 1; }
            data="$2"
            shift ;;
        -h|--help)
            sed -n '2,22p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) server_args+=("$1") ;;
    esac
    shift
done

if [ "$pull" -eq 1 ] && command -v git > /dev/null && git -C "$root" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    echo "== Pulling the latest code"
    script_before="$(git -C "$root" hash-object "$root/hiili-server-linux.sh")"
    if git -C "$root" pull --ff-only; then
        # The pull brought a new version of this script: run that one instead (without pulling again).
        if [ "$(git -C "$root" hash-object "$root/hiili-server-linux.sh")" != "$script_before" ]; then
            exec "$root/hiili-server-linux.sh" --no-pull ${original_args[@]+"${original_args[@]}"}
        fi
    else
        echo "== git pull failed (local changes, or no network?): building what is checked out" >&2
        if ! git -C "$root" symbolic-ref -q HEAD > /dev/null; then
            # A checkout on no branch never pulls, so every start would build the same old code.
            echo "   This checkout is on no branch (detached HEAD), so it can never pull. Put it back on main with:" >&2
            echo "     git -C \"$root\" fetch origin && git -C \"$root\" checkout -B main origin/main" >&2
        fi
    fi
fi
if command -v git > /dev/null && git -C "$root" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    version="$(sed -n 's/^project([^ ]* VERSION \([0-9.]*\)).*/\1/p' "$root/CMakeLists.txt" | head -n 1)"
    echo "== Code: Hiili $version at $(git -C "$root" log -1 --format='%h %cd' --date=short)"
fi

if [ "$skip_build" -eq 0 ]; then
    missing=()
    command -v cmake > /dev/null || missing+=(cmake)
    command -v g++ > /dev/null || command -v c++ > /dev/null || missing+=(g++)
    if [ ${#missing[@]} -gt 0 ]; then
        echo "Missing: ${missing[*]}. Install with: sudo apt install cmake g++ libglm-dev" >&2
        exit 1
    fi
    # A build folder configured from another source folder (the repository moved, or was renamed from TerraForge) is refused
    # by CMake: it only holds build output, so it is made again.
    if [ -f "$build/CMakeCache.txt" ]; then
        cached_source="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$build/CMakeCache.txt")"
        if [ -n "$cached_source" ] && [ "$cached_source" != "$root" ]; then
            echo "== $build was configured for $cached_source: making it again for $root"
            rm -rf "$build"
        fi
    fi
    echo "== Building HiiliServer in $build"
    # Built for this machine's processor with link-time optimisation (HIILI_NATIVE, HIILI_LTO in CMakeLists.txt): it runs
    # here and nowhere else. HIILI_PORTABLE=1 in the environment leaves both out (a build to copy to another machine), and
    # a tuned build that fails is made again without them.
    jobs="$(nproc 2> /dev/null || echo 4)"
    if [ "${HIILI_PORTABLE:-0}" = "1" ]; then
        tuned=(-DHIILI_NATIVE=OFF -DHIILI_LTO=OFF)
    else
        tuned=(-DHIILI_NATIVE=ON -DHIILI_LTO=ON)
    fi
    if ! { cmake -S "$root" -B "$build" -DHIILI_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release "${tuned[@]}" \
           && cmake --build "$build" --target HiiliServer -j "$jobs"; }; then
        if [ "${HIILI_PORTABLE:-0}" = "1" ]; then
            exit 1
        fi
        echo "== The native, link-time optimised build failed: building without those" >&2
        cmake -S "$root" -B "$build" -DHIILI_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release -DHIILI_NATIVE=OFF -DHIILI_LTO=OFF
        cmake --build "$build" --target HiiliServer -j "$jobs"
    fi
fi

server="$build/HiiliServer"
if [ ! -x "$server" ]; then
    echo "$server not found: run without --skip-build first" >&2
    exit 1
fi

# The server asks for 16 MB socket buffers; Linux gives at most net.core.rmem_max / wmem_max (about 208 KB by default),
# and with hundreds of players the kernel then drops their packets in bursts and they time out. Caps under 16 MB are
# raised to 32 MB and kept across reboots.
if [ "$(id -u)" -eq 0 ]; then
    as_root=()
elif [ -t 0 ]; then
    as_root=(sudo)
else
    # No terminal to ask for a password on: only if sudo needs none.
    as_root=(sudo -n)
fi
low=0
for key in net.core.rmem_max net.core.wmem_max; do
    value="$(sysctl -n "$key" 2> /dev/null || echo 0)"
    if [ "$value" -lt 16777216 ]; then
        low=1
    fi
done
if [ "$low" -eq 1 ]; then
    echo "== Socket buffer caps are under 16 MB: raising net.core.rmem_max and wmem_max to 32 MB"
    if ${as_root[@]+"${as_root[@]}"} sysctl -w net.core.rmem_max=33554432 net.core.wmem_max=33554432 > /dev/null \
        && printf 'net.core.rmem_max=33554432\nnet.core.wmem_max=33554432\n' | ${as_root[@]+"${as_root[@]}"} tee /etc/sysctl.d/90-hiili.conf > /dev/null; then
        echo "   done (kept in /etc/sysctl.d/90-hiili.conf)"
    else
        echo "== Could not raise them: with many players some will time out. Raise them with:" >&2
        echo "     sudo sysctl -w net.core.rmem_max=33554432 net.core.wmem_max=33554432" >&2
        echo "   and keep it with: printf 'net.core.rmem_max=33554432\nnet.core.wmem_max=33554432\n' | sudo tee /etc/sysctl.d/90-hiili.conf" >&2
    fi
fi

# The network card's receive ring: packets wait there until the kernel takes them, and when it is full the card drops
# them without a word (ip -s link: RX missed). Many cards start at a few hundred (a DL380's Broadcom at 200 of 2047):
# with a thousand players' packets coming in while every processor is busy, it overflowed and the players timed out.
# Raised to the card's most at every start (it does not last over a reboot).
dev="$(ip -o route show default 2> /dev/null | sed -n 's/.* dev \([^ ]*\).*/\1/p' | head -n 1)"
if [ -n "$dev" ] && command -v ethtool > /dev/null; then
    read -r ring_max ring_now <<< "$(ethtool -g "$dev" 2> /dev/null | awk '/^Pre-set maximums/ { part = 1 } /^Current hardware/ { part = 2 }
        /^RX:/ { if (part == 1) most = $2; else if (part == 2) now = $2 } END { print most + 0, now + 0 }')"
    if [ "${ring_max:-0}" -gt "${ring_now:-0}" ]; then
        echo "== $dev receive ring is $ring_now of $ring_max: raising it to $ring_max"
        if ! ${as_root[@]+"${as_root[@]}"} ethtool -G "$dev" rx "$ring_max"; then
            echo "== Could not: with many players the card may drop their packets. Raise it with: sudo ethtool -G $dev rx $ring_max" >&2
        fi
    fi
fi

mkdir -p "$data"
# The data directory holds personal data (accounts, IP addresses and chat in the logs, wallet addresses), so it is kept
# readable by its owner only: umask for everything the server and the logs make from now on, chmod for what an older
# version left readable by others (the Cyber Resilience Act's confidentiality requirement, docs/cra/ G4).
umask 077
chmod -R go-rwx "$data" 2>/dev/null || echo "== Could not make $data readable by its owner only: check its permissions" >&2
cd "$data"
# Everything the server prints goes to a log per day in logs/ in the data directory too. Those hold IP addresses and chat, so
# one older than HIILI_LOG_DAYS days (90: what the privacy policy says) is deleted. Ctrl+C stops the server, not the log, so
# what it prints while saving on the way out is kept.
log_days="${HIILI_LOG_DAYS:-90}"
write_logs() {
    trap '' INT
    local day="" today line
    mkdir -p "$data/logs"
    # The one log of before: it goes when it is as old as the rest.
    if [ -f "$data/server.log" ]; then
        mv "$data/server.log" "$data/logs/server-before-daily-logs.log"
    fi
    while IFS= read -r line || [ -n "$line" ]; do
        printf '%s\n' "$line"
        printf -v today '%(%F)T' -1
        if [ "$today" != "$day" ]; then
            day="$today"
            exec 3>>"$data/logs/server-$day.log"
            find "$data/logs" -name 'server-*.log' -mtime "+$log_days" -delete
        fi
        printf '%s\n' "$line" >&3
    done
}
exec > >(write_logs) 2>&1
echo "== Starting HiiliServer in $data (Ctrl+C stops and saves) $(date '+%F %T')"
# Mail for password resets: with a mail.env in the data directory (chmod 600) the mail relay (tools/mailrelay.py) is started
# on 127.0.0.1:8099 and the server is given --mail-webhook for it. mail.env holds
#   MAILRELAY_SMTP_HOST=127.0.0.1   MAILRELAY_SMTP_PORT=587   MAILRELAY_SMTP_USER=noreply@example.org
#   MAILRELAY_SMTP_PASSWORD=...     MAILRELAY_SMTP_FROM=noreply@example.org      (one per line; FROM defaults to USER)
# A --mail-webhook of your own on the command line is used instead, and the relay is not started. The relay keeps running after
# the server stops (the server is exec'd below); the next start replaces it (pid in mailrelay.pid).
mail_args=()
relay_pid_file="$data/mailrelay.pid"
if [ -f "$relay_pid_file" ]; then
    kill "$(cat "$relay_pid_file")" 2> /dev/null || true
    rm -f "$relay_pid_file"
fi
if [ -f "$data/mail.env" ] && [[ " ${server_args[*]-} " != *" --mail-webhook "* ]]; then
    if ! command -v python3 > /dev/null; then
        echo "== mail.env found but python3 is missing: password reset mails are off" >&2
    else
        # (Not exported past the relay: the server does not need the password.)
        (
            set -a
            # shellcheck disable=SC1091
            . "$data/mail.env"
            set +a
            exec python3 "$root/tools/mailrelay.py" 8099 - 0< /dev/null
        ) &
        echo $! > "$relay_pid_file"
        mail_args=(--mail-webhook http://127.0.0.1:8099/)
        echo "== Mail relay started (pid $(cat "$relay_pid_file")), from $data/mail.env"
    fi
fi
# exec: the server gets Ctrl+C and kill directly, and saves before it exits.
exec "$server" ${mail_args[@]+"${mail_args[@]}"} ${server_args[@]+"${server_args[@]}"}

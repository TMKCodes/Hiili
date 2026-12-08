#!/usr/bin/env bash
# Runs the Hiili server from the package (made by package-linux-server.sh). Nothing to build or install.
#
# Usage: ./hiili-server [--data DIR] [server options...]
#   ./hiili-server                 serve on UDP port 7777 (all interfaces), world and accounts in server-data/ here
#   ./hiili-server --port 7800     anything else goes to the server (see README.txt)
#   ./hiili-server --data /srv/hiili
#
# The data directory (world.txt, world.terrain, accounts.txt, logs/) is server-data/ next to this script, or $HIILI_DATA,
# so unpacking a newer version over this folder never touches the world. Daily logs in logs/ older than HIILI_LOG_DAYS
# days (90) are deleted. If the socket buffer caps (net.core.rmem_max / wmem_max) are under 16 MB they are raised to
# 32 MB with sudo and kept in /etc/sysctl.d/90-hiili.conf, and the network card's receive ring is raised to its most.
# With server-data/mail.env (chmod 600) the mail relay is started for password reset mails (see README.txt).
# Stop with Ctrl+C (or kill): the server saves the world on the way out. To keep it running after you log out use
# tmux, screen, or the systemd unit in README.txt.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
data="${HIILI_DATA:-$root/server-data}"
server_args=()

while [ $# -gt 0 ]; do
    case "$1" in
        --data)
            [ $# -ge 2 ] || { echo "--data needs a directory" >&2; exit 1; }
            data="$2"
            shift ;;
        -h|--help)
            sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) server_args+=("$1") ;;
    esac
    shift
done

server="$root/bin/HiiliServer"
if [ ! -x "$server" ]; then
    echo "$server not found or not executable" >&2
    exit 1
fi
case "$data" in /*) ;; *) data="$PWD/$data" ;; esac

# The server asks for 16 MB socket buffers; Linux gives at most net.core.rmem_max / wmem_max (about 208 KB by default),
# and with hundreds of players the kernel then drops their packets in bursts and they time out.
if [ "$(id -u)" -eq 0 ]; then
    as_root=()
elif [ -t 0 ]; then
    as_root=(sudo)
else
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

# The network card's receive ring: when it is full the card drops packets without a word (ip -s link: RX missed).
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
# Everything the server prints goes to a log per day in logs/ too (IP addresses and chat: old ones are deleted).
log_days="${HIILI_LOG_DAYS:-90}"
write_logs() {
    trap '' INT
    local day="" today line
    mkdir -p "$data/logs"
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
echo "== Starting HiiliServer $(cat "$root/VERSION" 2> /dev/null || true) in $data (Ctrl+C stops and saves) $(date '+%F %T')"

# Mail for password resets: with mail.env in the data directory the mail relay (tools/mailrelay.py) is started on
# 127.0.0.1:8099 and the server is given --mail-webhook for it. mail.env holds one per line:
#   MAILRELAY_SMTP_HOST=...  MAILRELAY_SMTP_PORT=587  MAILRELAY_SMTP_USER=...  MAILRELAY_SMTP_PASSWORD=...  MAILRELAY_SMTP_FROM=...
# A --mail-webhook of your own on the command line is used instead. The relay is replaced at the next start (mailrelay.pid).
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

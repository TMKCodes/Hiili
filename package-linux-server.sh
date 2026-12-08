#!/usr/bin/env bash
# Builds the headless Hiili server for Linux and packs it into a .tar.gz to unpack and run on a server machine (which then
# needs no compiler, CMake or source). The Linux server match of package-linux-client.sh.
#
# Needs (Debian / Ubuntu):  sudo apt install cmake g++ libglm-dev
#       (Fedora):           sudo dnf install cmake gcc-c++ glm-devel
#       (Arch):             sudo pacman -S cmake gcc glm
#
# Usage: ./package-linux-server.sh [--native] [--no-lto] [--clean] [--jobs N]
#   --native    build for this machine's processor (-march=native): faster, but runs only on the same kind of processor
#               (default: portable x86-64, to run on any server)
#   --no-lto    leave out link-time optimisation (a faster link, a slower server)
#   --clean     delete build-dist-server-linux/ first and configure from scratch
#   --jobs N    build with N jobs (default: the number of processors)
#
# Builds in build-dist-server-linux/ and puts the server into dist/linux-server/Hiili-Server/:
#     hiili-server        what to start (packaging/linux/server-run.sh): raises the socket buffers and the card's receive ring,
#                         keeps a log per day for 90 days, starts the mail relay when server-data/mail.env exists
#     bin/HiiliServer     the server, with libstdc++ and libgcc inside it (it needs only glibc from the system)
#     tools/mailrelay.py  the mail relay for password reset mails (needs python3)
#     VERSION, LICENSE.txt, THIRD-PARTY-NOTICES.txt, SECURITY.txt, sbom.cdx.json, README.txt
# then packs that folder to dist/Hiili-Server-<version>-linux-x86_64.tar.gz. Build on the oldest distribution it should run on:
# the server needs the glibc it was built against or newer. Unpacking a newer version over an old one keeps server-data/.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$root/build-dist-server-linux"
dist="$root/dist"
stage="$dist/linux-server"
package="$stage/Hiili-Server"
native=OFF
lto=ON
clean=0
jobs="$(nproc 2> /dev/null || echo 4)"

while [ $# -gt 0 ]; do
    case "$1" in
        --native) native=ON ;;
        --no-lto) lto=OFF ;;
        --clean) clean=1 ;;
        --jobs)
            [ $# -ge 2 ] || { echo "--jobs needs a number" >&2; exit 1; }
            jobs="$2"
            shift ;;
        -h|--help)
            sed -n '2,23p' "$0" | sed 's/^# \{0,1\}//'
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
    echo "This makes the Linux server package and runs on Linux" >&2
    exit 1
fi

missing=()
command -v cmake > /dev/null || missing+=(cmake)
command -v c++ > /dev/null || command -v g++ > /dev/null || missing+=(g++)
command -v objdump > /dev/null || missing+=("objdump (binutils)")
if [ ${#missing[@]} -gt 0 ]; then
    echo "Missing: ${missing[*]}. See the top of this script for what to install." >&2
    exit 1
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
    say "Removing build-dist-server-linux/"
    rm -rf "$build"
fi
say "Building HiiliServer $version (release, native $native, LTO $lto) in build-dist-server-linux/"
configure() {
    run cmake -S "$root" -B "$build" -DHIILI_BUILD_CLIENT=OFF -DCMAKE_BUILD_TYPE=Release \
        -DHIILI_NATIVE="$1" -DHIILI_LTO="$2" \
        "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc"
    run cmake --build "$build" --target HiiliServer -j "$jobs"
}
if ! configure "$native" "$lto"; then
    [ "$lto" = ON ] || exit 1
    warn "the link-time optimised build failed: building without it"
    configure "$native" OFF
fi

# ---- Package folder
say "Collecting the server into dist/linux-server/Hiili-Server"
rm -rf "$package"
mkdir -p "$package/bin" "$package/tools"
# The exploit mitigations (stack protector, PIE, full RELRO...), checked on the unstripped program: none may be missing.
# See docs/cra/.
run cmake "-DEXE=$build/HiiliServer" -P "$root/tools/hardening.cmake"
exe="$package/bin/HiiliServer"
cp "$build/HiiliServer" "$exe"
# Smaller without the symbols (the unstripped one stays in build-dist-server-linux/, for addr2line on a crash address).
command -v strip > /dev/null && strip "$exe"
cp "$root/packaging/linux/server-run.sh" "$package/hiili-server"
cp "$root/tools/mailrelay.py" "$package/tools/"
# The GPL the server is under, and the licenses of the libraries in it.
cp "$root/LICENSE" "$package/LICENSE.txt"
cp "$root/THIRD-PARTY-NOTICES.txt" "$package/"
# The Cyber Resilience Act's user information and the Software Bill of Materials (with the program's hash). See docs/cra/.
cp "$root/docs/cra/SECURITY.txt" "$package/"
compiler="$(command -v c++ || command -v g++ || true)"
run cmake -DPRODUCT=server "-DVERSION=$version" "-DOUT=$package/sbom.cdx.json" "-DEXE=$exe" "-DCOMPILER=$compiler" -P "$root/tools/sbom.cmake"
printf '%s\n' "$version" > "$package/VERSION"
chmod 755 "$package/hiili-server" "$exe"

needed="$(objdump -p "$exe" | awk '/^ *NEEDED/ { print $2 }' | tr '\n' ' ')"
for library in $needed; do
    case "$library" in
        libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*|ld-linux*) ;;
        libstdc++*|libgcc_s*) warn "the server still needs $library: the machine it runs on needs one as new as this system's" ;;
        *) warn "the server needs $library, which is not included: the machine it runs on needs it" ;;
    esac
done
min_glibc="$(objdump -T "$exe" | grep -o 'GLIBC_[0-9][0-9.]*' | sed 's/GLIBC_//' | sort -uV | tail -n 1)"
min_glibc="${min_glibc:-2.17}"
echo "Needs glibc $min_glibc or newer"

cat > "$package/README.txt" << EOF
Hiili Server $version

Needs: 64-bit Linux (x86_64) with glibc $min_glibc or newer. Nothing to install or build. python3 only for password reset mail.
$( [ "$native" = ON ] && echo "This build is for the processor it was built on (-march=native); it may crash with 'illegal instruction' on another." )

Start:   tar xzf Hiili-Server-$version-linux-x86_64.tar.gz && cd Hiili-Server && ./hiili-server
Players connect to this machine's address on UDP port 7777: open it in the firewall (sudo ufw allow 7777/udp).
Stop with Ctrl+C (or kill): the server saves the world on the way out.

The world (world.txt, world.terrain), the accounts (accounts.txt) and the logs (logs/, one file per day, deleted after 90 days
-- they hold IP addresses and chat) live in server-data/ here, or in \$HIILI_DATA, or the directory of --data DIR.
To update, unpack a newer package over this folder (or elsewhere, and move server-data/): the data is not touched.
The server says in its log when a newer server is out, and louder when it fixes a security problem (it reads
https://hiili.hoosat.fi/latest.json at the start and once a day; --no-update-check turns that off). SECURITY.txt has the
support period and where to report a vulnerability; sbom.cdx.json lists the software the server is built of.
License: free software under the GNU General Public License version 3 or later (LICENSE.txt), with the source at
https://github.com/TMKCodes/Hiili. THIRD-PARTY-NOTICES.txt lists the libraries in it and their licenses.
Back up server-data/ while the server is stopped (or at least copy it to somewhere safe often).

Options go to the server after the script's own: ./hiili-server --port 7800 --stats .
The script raises net.core.rmem_max / wmem_max to 32 MB (with sudo, kept in /etc/sysctl.d/90-hiili.conf) and the network card's
receive ring (ethtool, if installed) at every start; without them hundreds of players lose packets and time out.

Password reset mail: put these in server-data/mail.env (chmod 600), one per line, and start again:
  MAILRELAY_SMTP_HOST=smtp.example.org
  MAILRELAY_SMTP_PORT=587
  MAILRELAY_SMTP_USER=noreply@example.org
  MAILRELAY_SMTP_PASSWORD=...
  MAILRELAY_SMTP_FROM=noreply@example.org

Keep it running after you log out: tmux or screen, or a systemd unit such as /etc/systemd/system/hiili.service
  [Unit]
  Description=Hiili server
  After=network-online.target
  [Service]
  User=hiili
  ExecStart=/opt/Hiili-Server/hiili-server
  Restart=on-failure
  TimeoutStopSec=60
  LimitNOFILE=65536
  [Install]
  WantedBy=multi-user.target
(as a non-root user the script cannot raise the buffers: run its sysctl lines once by hand, see the top of server-run.sh)
EOF

# ---- .tar.gz
archive="$dist/Hiili-Server-$version-linux-x86_64.tar.gz"
rm -f "$archive"
tar -C "$stage" --owner=0 --group=0 --numeric-owner -czf "$archive" Hiili-Server
# Its SHA-256, to publish next to the download (docs/cra/: players can check what they got).
(cd "$(dirname "$archive")" && sha256sum "$(basename "$archive")" > "$(basename "$archive").sha256")
# And that checksum signed with the release key (.sha256.sig; tools/sign-release.sh). Without the key (HIILI_SIGNING_KEY, or
# ~/.hiili-signing/hiili-release) it stays unsigned: sign it later, here or on Windows.
bash "$root/tools/sign-release.sh" --if-key "$archive.sha256"
say "Done: $archive ($(du -h "$archive" | cut -f1))"
echo "   Copy it to the server, unpack it and run Hiili-Server/hiili-server."

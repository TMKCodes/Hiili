#!/usr/bin/env bash
# Builds, signs and publishes Hiili's Linux client and server on itch.io, from a Linux machine such as a Fedora server
# (headless is fine). The Linux match of the Windows release (package-windows-client.ps1, then butler push).
#
#   1. Checks out the release commit in a clean clone of its own (~/.cache/hiili-release/src), so the work tree here and
#      its uncommitted changes never reach a package, and the package names carry the commit (Hiili-1.8.0-b4766a4-...).
#   2. Builds both packages in a Debian 12 container (podman, or docker): the client and the server need the glibc they
#      were built against or newer, and Debian 12's 2.36 runs on Ubuntu 22.10+, Debian 12+, Fedora 37+, Arch and Manjaro.
#      Built on this machine's own (newer) glibc they would not start on most players' computers.
#   3. Signs the two checksums here with the release key (tools/sign-release.sh asks for its passphrase once) and checks
#      each archive against its .sha256 and each .sha256.sig against packaging/signing/allowed_signers.
#   4. Pushes the archives with butler: the client to the "linux" channel, the server to "linux-server".
#   The archives with their .sha256 and .sha256.sig end up in dist/ here, for the itch.io archive uploads (each release
#   stays downloadable for 10 years: docs/cra/README.md).
#
# Needs: git, ssh-keygen, curl, unzip and podman (or docker). It offers to install what is missing with dnf, pacman or apt.
#        The release key in ~/.hiili-signing/hiili-release (or $HIILI_SIGNING_KEY), made with tools/make-signing-keys.ps1.
#        butler: found on PATH or in ~/.local/share/hiili-release/butler, else downloaded there. The first run logs it in
#        (it prints a URL to open on any computer).
#
# Usage: ./publish-linux.sh [COMMIT] [options]
#   COMMIT             what to release (default: HEAD of this checkout; fetched from origin when it is not here)
#   --no-push          build, sign and check, push nothing
#   --yes              push without asking first
#   --target T         the itch.io game (default: tomulo/hiili)
#   --client-channel C (default: linux)
#   --server-channel C (default: linux-server)
#   --clean            build from scratch (the container image and the build folders are otherwise reused)
#   --no-container     build on this machine instead (test builds only: the packages then need this machine's glibc)
#
# Example on a fresh Fedora server:
#   git clone https://github.com/TMKCodes/Hiili.git ~/hiili && cd ~/hiili
#   mkdir -p ~/.hiili-signing && chmod 700 ~/.hiili-signing      # copy hiili-release and hiili-release.pub in there
#   ./publish-linux.sh b4766a4
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cache="${XDG_CACHE_HOME:-$HOME/.cache}/hiili-release"
src="$cache/src"
image="localhost/hiili-build:debian12"
target="tomulo/hiili"
client_channel="linux"
server_channel="linux-server"
commit_arg=""
push=1
ask=1
clean=0
container=1

say()  { printf '\033[36m== %s\033[0m\n' "$*"; }
ok()   { printf '\033[32m   %s\033[0m\n' "$*"; }
warn() { printf '\033[33mWarning: %s\033[0m\n' "$*" >&2; }
die()  { printf '\033[31mError: %s\033[0m\n' "$*" >&2; exit 1; }

while [ $# -gt 0 ]; do
    case "$1" in
        --no-push) push=0 ;;
        --yes) ask=0 ;;
        --target) [ $# -ge 2 ] || die "--target needs user/game"; target="$2"; shift ;;
        --client-channel) [ $# -ge 2 ] || die "--client-channel needs a name"; client_channel="$2"; shift ;;
        --server-channel) [ $# -ge 2 ] || die "--server-channel needs a name"; server_channel="$2"; shift ;;
        --clean) clean=1 ;;
        --no-container) container=0 ;;
        -h|--help) sed -n '2,37p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) die "unknown option: $1 (see --help)" ;;
        *) [ -z "$commit_arg" ] || die "only one commit, please"; commit_arg="$1" ;;
    esac
    shift
done

confirm() {
    [ "$ask" -eq 0 ] && return 0
    local answer
    read -r -p "$1 [y/N] " answer
    [[ "$answer" =~ ^[Yy] ]]
}

# ---- Tools on this machine
install_packages() {
    # $@: the packages, by their Fedora names; mapped for pacman and apt.
    local cmd=()
    if command -v dnf > /dev/null; then cmd=(sudo dnf install -y "$@")
    elif command -v pacman > /dev/null; then cmd=(sudo pacman -S --needed --noconfirm "${@/openssh-clients/openssh}")
    elif command -v apt-get > /dev/null; then cmd=(sudo apt-get install -y "${@/openssh-clients/openssh-client}")
    else die "install these first: $*"
    fi
    confirm "Missing: $*. Run '${cmd[*]}'?" || die "install them first: $*"
    "${cmd[@]}"
}

missing=()
for tool in git curl unzip sha256sum; do command -v "$tool" > /dev/null || missing+=("$tool"); done
command -v ssh-keygen > /dev/null || missing+=(openssh-clients)
if [ "$container" -eq 1 ]; then
    if command -v podman > /dev/null; then engine=podman
    elif command -v docker > /dev/null; then engine=docker
    else missing+=(podman); engine=podman
    fi
else
    for tool in cmake c++ objdump glslc; do command -v "$tool" > /dev/null || missing+=("$tool"); done
fi
if [ ${#missing[@]} -gt 0 ]; then
    if [ "$container" -eq 0 ]; then
        die "missing: ${missing[*]} (Fedora: sudo dnf install cmake gcc-c++ binutils vulkan-loader-devel glslc glfw-devel glm-devel)"
    fi
    install_packages "${missing[@]}"
fi

# ---- The release key
key="${HIILI_SIGNING_KEY:-$HOME/.hiili-signing/hiili-release}"
[ -f "$key" ] || die "no release key at $key: copy hiili-release and hiili-release.pub from the Windows machine's %USERPROFILE%\\.hiili-signing\\ (chmod 600)"
chmod 600 "$key"
if [ -f "$key.pub" ]; then
    published="$(git -C "$root" show HEAD:packaging/signing/allowed_signers 2> /dev/null | awk '{print $NF}')"
    if [ -n "$published" ] && [ "$(awk '{print $2}' "$key.pub")" != "$published" ]; then
        die "$key is not the published release key (packaging/signing/allowed_signers): signatures made with it would fail for players"
    fi
    ok "release key: $(ssh-keygen -l -E sha256 -f "$key.pub" | awk '{print $2}')"
fi

# ---- butler, logged in
butler="$(command -v butler || true)"
if [ -z "$butler" ]; then
    butler="$HOME/.local/share/hiili-release/butler/butler"
    if [ ! -x "$butler" ]; then
        say "Downloading butler"
        mkdir -p "$(dirname "$butler")"
        curl -fsSL -o "$(dirname "$butler")/butler.zip" https://broth.itch.zone/butler/linux-amd64/LATEST/archive/default
        unzip -qo "$(dirname "$butler")/butler.zip" -d "$(dirname "$butler")"
        rm -f "$(dirname "$butler")/butler.zip"
        chmod +x "$butler"
    fi
fi
if [ "$push" -eq 1 ]; then
    say "butler $("$butler" -V 2>&1 | head -n 1): checking the login (the first time it prints a URL to open)"
    "$butler" login
fi

# ---- The release commit, in a clean clone of its own
say "Release commit"
commit="$(git -C "$root" rev-parse --verify --quiet "${commit_arg:-HEAD}^{commit}" || true)"
if [ -z "$commit" ]; then
    git -C "$root" fetch --quiet origin
    commit="$(git -C "$root" rev-parse --verify --quiet "${commit_arg}^{commit}")" || die "no commit '$commit_arg' here or on origin"
fi
mkdir -p "$cache"
if [ ! -d "$src/.git" ]; then
    git clone --quiet --no-checkout "$root" "$src"
fi
git -C "$src" remote set-url origin "$root"
git -C "$src" fetch --quiet --tags origin '+refs/heads/*:refs/remotes/origin/*' '+refs/remotes/origin/*:refs/remotes/upstream/*'
git -C "$src" cat-file -e "$commit^{commit}" 2> /dev/null || git -C "$src" fetch --quiet origin "$commit"
git -C "$src" checkout --quiet --force --detach "$commit"
if [ "$clean" -eq 1 ]; then
    git -C "$src" clean -fdxq
else
    git -C "$src" clean -fdxq -e /build-dist-linux/ -e /build-dist-server-linux/
fi
version="$(sed -n 's/^project([^ ]* VERSION \([0-9.]*\)).*/\1/p' "$src/CMakeLists.txt" | head -n 1)"
[ -n "$version" ] || die "no version in CMakeLists.txt at $commit"
ok "Hiili $version at $(git -C "$src" log -1 --format='%h %s' | cut -c1-100)"
[ -f "$src/packaging/signing/allowed_signers" ] || die "that commit has no packaging/signing/allowed_signers: release a commit from 1.8.0 on"

# ---- Build both packages
build_cmd='set -e; ./package-linux-client.sh --no-appimage; ./package-linux-server.sh'
if [ "$container" -eq 1 ]; then
    if [ "$clean" -eq 1 ] || ! "$engine" image inspect "$image" > /dev/null 2>&1; then
        say "Making the build image $image (Debian 12, glibc 2.36) with $engine"
        context="$(mktemp -d)"
        cat > "$context/Containerfile" << 'EOF'
FROM docker.io/library/debian:bookworm
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      ca-certificates git cmake make g++ binutils file procps \
      libvulkan-dev glslc libglfw3-dev libglm-dev \
 && rm -rf /var/lib/apt/lists/* \
 && git config --system --add safe.directory '*'
EOF
        "$engine" build -t "$image" -f "$context/Containerfile" "$context"
        rm -rf "$context"
    fi
    run=(run --rm -v "$src:$src:Z" -w "$src" -e HOME=/tmp -e HIILI_SIGNING_KEY=/nonexistent)
    # Rootless podman maps root inside to you; docker needs your own user, or dist/ fills with files owned by root.
    [ "$engine" = docker ] && run+=(--user "$(id -u):$(id -g)")
    say "Building the client and the server in the container"
    "$engine" "${run[@]}" "$image" bash -c "$build_cmd"
else
    warn "building on this machine: the packages need glibc $(ldd --version | head -n 1 | awk '{print $NF}') or newer"
    (cd "$src" && HIILI_SIGNING_KEY=/nonexistent bash -c "$build_cmd")
fi

# ---- Into dist/ here, signed and checked
shopt -s nullglob
client_archives=("$src"/dist/Hiili-"$version"-*-linux-x86_64.tar.gz)
server_archives=("$src"/dist/Hiili-Server-"$version"-*-linux-x86_64.tar.gz)
[ ${#client_archives[@]} -eq 1 ] || die "expected one client archive in $src/dist, found ${#client_archives[@]}"
[ ${#server_archives[@]} -eq 1 ] || die "expected one server archive in $src/dist, found ${#server_archives[@]}"
case "${client_archives[0]}${server_archives[0]}" in *-modified-*) die "the build says -modified: the release clone has changes" ;; esac
mkdir -p "$root/dist"
archives=()
for archive in "${client_archives[0]}" "${server_archives[0]}"; do
    cp -f "$archive" "$archive.sha256" "$root/dist/"
    rm -f "$root/dist/$(basename "$archive").sha256.sig"
    archives+=("$root/dist/$(basename "$archive")")
done
client="${archives[0]}"
server="${archives[1]}"

say "Signing the checksums with $key"
HIILI_SIGNING_KEY="$key" bash "$src/tools/sign-release.sh" "$client.sha256" "$server.sha256"

say "Checking"
for archive in "$client" "$server"; do
    (cd "$(dirname "$archive")" && sha256sum --quiet -c "$(basename "$archive").sha256") || die "$(basename "$archive") does not match its .sha256"
    ssh-keygen -Y verify -f "$src/packaging/signing/allowed_signers" -I hiili-release -n hiili-release \
        -s "$archive.sha256.sig" < "$archive.sha256" > /dev/null 2>&1 || die "$(basename "$archive").sha256.sig does not verify"
    glibc="$(tar -xzOf "$archive" --wildcards '*/README.txt' 2> /dev/null | grep -o 'glibc [0-9.]*' | head -n 1 || true)"
    ok "$(basename "$archive"): checksum and signature good${glibc:+, needs $glibc}"
done

# ---- Push
if [ "$push" -eq 0 ]; then
    say "Done, nothing pushed (--no-push). In dist/:"
    ls -l "$client"* "$server"*
    exit 0
fi
echo
echo "  $target:$client_channel  <- $(basename "$client")"
echo "  $target:$server_channel  <- $(basename "$server")"
confirm "Push these to itch.io as version $version?" || { echo "Nothing pushed. The packages are in $root/dist/."; exit 0; }
"$butler" push "$client" "$target:$client_channel" --userversion "$version"
"$butler" push "$server" "$target:$server_channel" --userversion "$version"

say "Pushed. itch.io processes the builds for a minute; their state:"
"$butler" status "$target" || true
cat << EOF

Left to do by hand on itch.io:
  - name the $server_channel upload as the server (e.g. "Hiili Server (Linux, headless)"), so players don't take it for the game
  - for the 10-year archive, upload these from $root/dist/ as files of their own:
      $(basename "$client") (.sha256, .sha256.sig)
      $(basename "$server") (.sha256, .sha256.sig)
EOF

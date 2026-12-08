#!/usr/bin/env bash
# Signs the checksums of Hiili's downloads with the release key, so players can check that a download is the one the
# manufacturer published (docs/cra/, action A6). Each FILE.sha256 gets FILE.sha256.sig, an SSH signature (Ed25519,
# namespace "hiili-release") that anyone checks with ssh-keygen and packaging/signing/allowed_signers:
#     ssh-keygen -Y verify -f allowed_signers -I hiili-release -n hiili-release -s FILE.sha256.sig < FILE.sha256
#     sha256sum -c FILE.sha256
# The Windows match is tools/sign-release.ps1. The key is made once with tools/make-signing-keys.ps1 (or by hand:
# ssh-keygen -t ed25519 -C "Hiili release signing" -f ~/.hiili-signing/hiili-release).
#
# Usage: tools/sign-release.sh [--if-key] [FILE.sha256 ...]
#   FILE.sha256   the checksums to sign (default: every dist/*.sha256 that has no .sig newer than itself)
#   --if-key      if there is no key, only warn that the files are unsigned (the packaging scripts pass this)
# The private key is $HIILI_SIGNING_KEY, or ~/.hiili-signing/hiili-release. ssh-keygen asks for its passphrase once.
# Each signature is checked right away against packaging/signing/allowed_signers, the published key, so a signature
# made with any other key fails here instead of on a player's computer.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
key="${HIILI_SIGNING_KEY:-$HOME/.hiili-signing/hiili-release}"
signers="$root/packaging/signing/allowed_signers"
namespace=hiili-release
if_key=0
files=()

while [ $# -gt 0 ]; do
    case "$1" in
        --if-key) if_key=1 ;;
        -h|--help)
            sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        -*)
            echo "Unknown option: $1 (see --help)" >&2
            exit 1 ;;
        *) files+=("$1") ;;
    esac
    shift
done

warn() { printf '\033[33mWarning: %s\033[0m\n' "$*" >&2; }

if [ ${#files[@]} -eq 0 ]; then
    for sum in "$root"/dist/*.sha256; do
        [ -e "$sum" ] || continue
        [ "$sum.sig" -nt "$sum" ] || files+=("$sum")
    done
    if [ ${#files[@]} -eq 0 ]; then
        echo "Nothing to sign: every dist/*.sha256 has its .sig."
        exit 0
    fi
fi

if [ ! -f "$key" ]; then
    message="no release signing key at $key (set HIILI_SIGNING_KEY, or make one with tools/make-signing-keys.ps1)"
    if [ $if_key -eq 1 ]; then
        warn "$message: these are NOT signed, do not publish them until tools/sign-release.sh has signed them:"
        printf '   %s\n' "${files[@]}" >&2
        exit 0
    fi
    echo "$message" >&2
    exit 1
fi
command -v ssh-keygen > /dev/null || { echo "ssh-keygen not found (install openssh-client)" >&2; exit 1; }

printf '\033[36m== %s\033[0m\n' "Signing ${#files[@]} checksum file(s) with $key"
rm -f "${files[@]/%/.sig}"
ssh-keygen -q -Y sign -f "$key" -n "$namespace" "${files[@]}"

# Checked against the published key. Before it is published (packaging/signing/ not made yet), against the key's own .pub.
check="$signers"
if [ ! -f "$check" ]; then
    warn "packaging/signing/allowed_signers is missing: checking against $key.pub instead. Publish the key (tools/make-signing-keys.ps1)."
    check="$(mktemp)"
    trap 'rm -f "$check"' EXIT
    printf '%s namespaces="%s" %s\n' "$namespace" "$namespace" "$(cut -d' ' -f1,2 "$key.pub")" > "$check"
fi
for sum in "${files[@]}"; do
    if ! ssh-keygen -Y verify -f "$check" -I "$namespace" -n "$namespace" -s "$sum.sig" < "$sum" > /dev/null 2>&1; then
        rm -f "$sum.sig"
        echo "The signature of $sum does not match the published key in packaging/signing/: is HIILI_SIGNING_KEY the release key?" >&2
        exit 1
    fi
    echo "   signed: $sum.sig"
done

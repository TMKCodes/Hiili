#!/usr/bin/env bash
# Starts Hiili on Linux. package-linux-client.sh puts this script in the package as "Hiili" (and as the AppImage's AppRun),
# next to bin/Hiili (the game), lib/ (libraries the game brings along), shaders/, textures/ and models/.
#
#   ./Hiili [game options]       start the game (options as in the README, e.g. --connect host:port)
#   ./Hiili --install-desktop    add Hiili to the desktop's application menu (~/.local/share/applications)
#   ./Hiili --uninstall-desktop  take it out again
#
# Before starting it checks what would otherwise stop the game with a bare error, and says what to install:
#   - a 64-bit x86 computer, and a glibc as new as the one the game was built against
#   - the libraries the game needs (ldd), above all the Vulkan loader (libvulkan.so.1)
#   - a Vulkan driver for the graphics card: the game checks that itself and exits with 3, and this script says what to install
# Started from a terminal it says it there; from the application menu or a file manager, in a window (zenity, kdialog or
# xmessage, whichever there is). It installs nothing itself.
#
# The game reads shaders/, textures/ and models/ from the folder it runs in, and keeps its files there (hiili-options.txt,
# hiili-keys.txt, hiili-login.txt, hiili-log.txt...). From an unpacked folder it can write to, that is this folder, as on
# Windows. From an AppImage (read-only) or a folder it cannot write to, it is ${XDG_DATA_HOME:-~/.local/share}/Hiili, with
# links to this folder's shaders, textures and models.
set -u

# Filled in by package-linux-client.sh: the newest glibc version the game needs.
min_glibc="@MIN_GLIBC@"

here="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
game="$here/bin/Hiili"

# ---- Saying something: on the terminal, and in a window when there is no terminal to read it on.
escape_markup() {
    local text="$1"
    text="${text//&/&amp;}"
    text="${text//</&lt;}"
    text="${text//>/&gt;}"
    printf '%s' "$text"
}

tell() { # title, text
    local title="$1" text="$2"
    printf '%s\n\n%s\n' "$title" "$text" >&2
    if [ -t 2 ] || { [ -z "${DISPLAY:-}" ] && [ -z "${WAYLAND_DISPLAY:-}" ]; }; then
        return
    fi
    if command -v zenity > /dev/null 2>&1; then
        zenity --error --title="$title" --width=560 --text="$(escape_markup "$text")" > /dev/null 2>&1
    elif command -v kdialog > /dev/null 2>&1; then
        kdialog --title "$title" --error "$text" > /dev/null 2>&1
    elif command -v xmessage > /dev/null 2>&1; then
        printf '%s\n\n%s\n' "$title" "$text" | xmessage -center -file - > /dev/null 2>&1
    elif command -v notify-send > /dev/null 2>&1; then
        notify-send --urgency=critical "$title" "$text" > /dev/null 2>&1
    fi
}

# ---- What to install, for this distribution and graphics card.
graphics_vendors() { # amd, intel, nvidia, other: one per graphics device on the PCI bus
    local dev class vendor
    for dev in /sys/bus/pci/devices/*; do
        [ -r "$dev/class" ] && [ -r "$dev/vendor" ] || continue
        class="$(cat "$dev/class")"
        case "$class" in 0x03*) ;; *) continue ;; esac
        vendor="$(cat "$dev/vendor")"
        case "$vendor" in
            0x1002) echo amd ;;
            0x8086) echo intel ;;
            0x10de) echo nvidia ;;
            *) echo other ;;
        esac
    done | sort -u
}

graphics_names() {
    if command -v lspci > /dev/null 2>&1; then
        lspci 2> /dev/null | grep -E 'VGA compatible|3D controller|Display controller' | sed 's/^[^ ]* [^:]*: /  - /'
    fi
}

distro_family() { # debian, fedora, arch, suse or other
    local id="" like=""
    if [ -r /etc/os-release ]; then
        id="$(. /etc/os-release && printf '%s' "${ID:-}")"
        like="$(. /etc/os-release && printf '%s' "${ID_LIKE:-}")"
    fi
    case " $id $like " in
        *" ubuntu "*|*" debian "*) echo debian ;;
        *" fedora "*|*" rhel "*|*" centos "*) echo fedora ;;
        *" arch "*) echo arch ;;
        *" suse "*|*" opensuse "*|*" opensuse-tumbleweed "*|*" opensuse-leap "*) echo suse ;;
        *) echo other ;;
    esac
}

is_ubuntu() {
    [ -r /etc/os-release ] && case " $(. /etc/os-release && printf '%s %s' "${ID:-}" "${ID_LIKE:-}") " in *" ubuntu "*) true ;; *) false ;; esac
}

driver_advice() {
    local vendors family mesa="" nvidia=""
    vendors="$(graphics_vendors)"
    family="$(distro_family)"
    case "$family" in
        debian)
            mesa="sudo apt install libvulkan1 mesa-vulkan-drivers"
            if is_ubuntu; then
                nvidia="sudo ubuntu-drivers install   (then restart the computer)"
            else
                nvidia="sudo apt install libvulkan1 nvidia-driver   (from the non-free repository; then restart)"
            fi ;;
        fedora)
            mesa="sudo dnf install vulkan-loader mesa-vulkan-drivers"
            nvidia="sudo dnf install akmod-nvidia xorg-x11-drv-nvidia   (from RPM Fusion; then restart)" ;;
        arch)
            local packages="vulkan-icd-loader"
            case "$vendors" in *amd*) packages="$packages vulkan-radeon" ;; esac
            case "$vendors" in *intel*) packages="$packages vulkan-intel" ;; esac
            [ "$packages" = "vulkan-icd-loader" ] && packages="$packages vulkan-radeon vulkan-intel"
            mesa="sudo pacman -S $packages"
            nvidia="sudo pacman -S vulkan-icd-loader nvidia-utils" ;;
        suse)
            mesa="sudo zypper install libvulkan1 libvulkan_radeon libvulkan_intel"
            nvidia="NVIDIA's driver from NVIDIA's openSUSE repository (YaST: Software Repositories), then restart" ;;
    esac

    local names
    names="$(graphics_names)"
    [ -n "$names" ] && printf 'Graphics card(s) found:\n%s\n\n' "$names"
    if [ -z "$mesa" ]; then
        printf '%s\n' "Install your distribution's Vulkan loader (libvulkan.so.1) and the Vulkan driver for your graphics card:" \
            "Mesa's (RADV for AMD, ANV for Intel), or NVIDIA's own driver for NVIDIA."
        return
    fi
    printf 'To install it, in a terminal:\n'
    case "$vendors" in
        *nvidia*) printf '  NVIDIA: %s\n' "$nvidia" ;;
    esac
    case "$vendors" in
        *amd*|*intel*|*other*|"") printf '  AMD / Intel: %s\n' "$mesa" ;;
    esac
    printf '\nHiili installs nothing itself.\n'
}

# ---- Desktop entry
desktop_file="${XDG_DATA_HOME:-$HOME/.local/share}/applications/hiili.desktop"
icon_file="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/256x256/apps/hiili.png"
case "${1:-}" in
    --install-desktop)
        target="${APPIMAGE:-$here/Hiili}"
        case "$target" in
            *'"'*|*'`'*|*'$'*|*'\'*)
                echo "Move Hiili to a folder whose path has no \" \` \$ or \\ in it first: $target" >&2
                exit 1 ;;
        esac
        mkdir -p "$(dirname "$desktop_file")" "$(dirname "$icon_file")"
        cp "$here/hiili.png" "$icon_file"
        cat > "$desktop_file" << EOF
[Desktop Entry]
Type=Application
Name=Hiili
Comment=Multiplayer sandbox world
Exec="$target"
Icon=hiili
Terminal=false
Categories=Game;
EOF
        command -v update-desktop-database > /dev/null 2>&1 && update-desktop-database "$(dirname "$desktop_file")" > /dev/null 2>&1
        echo "Hiili is in the application menu now ($desktop_file). It starts $target: if you move that, run --install-desktop again."
        exit 0 ;;
    --uninstall-desktop)
        rm -f "$desktop_file" "$icon_file"
        echo "Removed $desktop_file"
        exit 0 ;;
esac

# ---- Checks before starting
if [ "$(uname -m)" != "x86_64" ]; then
    tell "Hiili cannot start" "This Hiili is for 64-bit x86 (x86_64) computers; this one is $(uname -m)."
    exit 1
fi

if [ -n "$min_glibc" ] && [ "$min_glibc" != "@MIN_GLIBC@" ]; then
    have="$(getconf GNU_LIBC_VERSION 2> /dev/null | awk '{ print $2 }')"
    if [ -z "$have" ]; then
        tell "Hiili cannot start" "Hiili needs a Linux with glibc $min_glibc or newer (most distributions have it; Alpine and other musl ones do not)."
        exit 1
    fi
    if [ "$(printf '%s\n%s\n' "$min_glibc" "$have" | sort -V | head -n 1)" != "$min_glibc" ]; then
        tell "Hiili cannot start" "Hiili needs glibc $min_glibc or newer, and this system has $have. A newer version of the distribution has it (for example Ubuntu 24.04 or Fedora 40)."
        exit 1
    fi
fi

if command -v ldd > /dev/null 2>&1; then
    missing="$(ldd "$game" 2>&1 | awk '/=> not found/ { print $1 }')"
    if [ -n "$missing" ]; then
        if printf '%s\n' "$missing" | grep -q '^libvulkan\.so'; then
            tell "Hiili: Vulkan needed" "Hiili draws with Vulkan, and this computer does not have the Vulkan loader (libvulkan.so.1).

$(driver_advice)"
        else
            tell "Hiili cannot start" "Hiili needs these libraries, which this system does not have:
$(printf '  %s\n' $missing)
Install them with your distribution's package manager."
        fi
        exit 1
    fi
fi

# ---- Where the game runs and keeps its files
if [ -z "${APPIMAGE:-}" ] && [ -w "$here" ]; then
    home="$here"
else
    home="${XDG_DATA_HOME:-$HOME/.local/share}/Hiili"
    mkdir -p "$home" || { tell "Hiili cannot start" "Could not make $home for the game's files."; exit 1; }
    for dir in shaders textures models; do
        # (A folder of one's own there is left alone, and used.)
        if [ -L "$home/$dir" ] || [ ! -e "$home/$dir" ]; then
            ln -sfn "$here/$dir" "$home/$dir"
        fi
    done
    # The server the package was made for, for the login screen the first time.
    if [ -f "$here/hiili-login.txt" ] && [ ! -e "$home/hiili-login.txt" ]; then
        cp "$here/hiili-login.txt" "$home/hiili-login.txt"
    fi
fi
cd "$home" || exit 1

# ---- Start
# With no terminal (started from the menu or a file manager) what the game prints goes to hiili-log.txt, new each start.
log=""
if [ ! -t 2 ]; then
    log="$home/hiili-log.txt"
fi
reason_file="$(mktemp "${TMPDIR:-/tmp}/hiili-vulkan.XXXXXX" 2> /dev/null || echo "")"
status=0
if [ -n "$log" ]; then
    HIILI_VULKAN_REASON_FILE="$reason_file" "$game" "$@" > "$log" 2>&1 || status=$?
else
    HIILI_VULKAN_REASON_FILE="$reason_file" "$game" "$@" || status=$?
fi
reason=""
if [ -n "$reason_file" ]; then
    reason="$(cat "$reason_file" 2> /dev/null)"
    rm -f "$reason_file"
fi

if [ "$status" -eq 3 ] && [ -n "$reason" ]; then
    tell "Hiili: graphics driver needed" "Hiili needs a Vulkan graphics driver, and this computer does not have a working one.

$reason

$(driver_advice)"
elif [ "$status" -ne 0 ] && [ -n "$log" ]; then
    if [ "$status" -gt 128 ]; then
        what="Hiili stopped (signal $((status - 128)))."
    else
        what="Hiili stopped (exit code $status)."
    fi
    tell "Hiili stopped" "$what Its last words:

$(tail -n 8 "$log" 2> /dev/null)

(All of it is in $log.)"
fi
exit "$status"

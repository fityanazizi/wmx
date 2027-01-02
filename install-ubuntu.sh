#!/bin/bash
# install-ubuntu.sh - add the wmx desktop to an Ubuntu machine (Jetson Nano).
#
#   ./install-ubuntu.sh        asks before optional parts
#   ./install-ubuntu.sh -y     answers yes to everything
#
# Run it as your normal user, not with sudo.  It can be run again at any time;
# files it replaces are first copied to ~/.local/state/wmx/backup-DATE/.
# wmx is added next to the desktops already there: the login screen, its
# default session, the X server setup and the network are left alone.

set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"

yes=
case "${1:-}" in
    "") ;;
    -y|--yes) yes=1 ;;
    *) sed -n '2,10s/^# \{0,1\}//p' "$0"; exit 1 ;;
esac

snixembed_version=0.3.3
snixembed_commit=6025cc7257d3f8cc245a538b8e2c4d117d9e4bed

backup=$HOME/.local/state/wmx/backup-$(date +%Y%m%d-%H%M%S)
warnings=()
tmp=$(mktemp -d)

step() { printf '\n==> %s\n' "$*"; }
warn() { printf 'WARNING: %s\n' "$*" >&2; warnings+=("$*"); }
die()  { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
trap 'printf "\nERROR: stopped at line %s. Fix the problem and run install-ubuntu.sh again.\n" "$LINENO" >&2' ERR
trap 'rm -rf "$tmp"' EXIT

ask() {
    local answer
    [ -n "$yes" ] && return 0
    read -r -p "$1 [Y/n] " answer || return 1
    [[ -z $answer || $answer == [Yy]* ]]
}

# put SOURCE TARGET [MODE]: install a file, with sudo outside $HOME. Keeps a
# copy of a different file that was there before.
put() {
    local source=$1 target=$2 mode=${3:-644} sudo=sudo
    [[ $target == "$HOME"/* ]] && sudo=
    if [ -e "$target" ] && ! $sudo cmp -s "$source" "$target"; then
        mkdir -p "$backup$(dirname "$target")"
        $sudo cat "$target" >"$backup$target"
        echo "  replaced $target (old one kept)"
    fi
    $sudo install -D -m "$mode" "$source" "$target"
}

# ---- checks ----

[ "$EUID" -ne 0 ] || die "run this as your normal user, not as root"
command -v apt-get >/dev/null || die "this script is for Ubuntu; on Arch use install.sh"
sudo -v || die "$USER may not use sudo"

# ---- packages ----

# No "apt upgrade" here: on a Jetson that is a decision of its own.
step "Installing packages"
mapfile -t packages < <(grep -v '^#' packages-ubuntu.txt | grep .)
confirm=()
[ -n "$yes" ] && confirm=(-y)
sudo apt-get update
sudo apt-get install "${confirm[@]}" "${packages[@]}"

# ---- wmx, wmx-bar and snixembed ----

step "Building wmx and wmx-bar"
log=$PWD/build.log
# -j2: a Jetson Nano has little memory to spare
if ! { sh ./configure && make clean && make -j2; } >"$log" 2>&1; then
    tail -n 20 "$log" >&2
    die "the build failed, see $log"
fi

step "Installing wmx, wmx-bar, scripts and services"
if [ -x /usr/local/bin/wmx ] && ! cmp -s wmx /usr/local/bin/wmx; then
    sudo install -m 755 /usr/local/bin/wmx /usr/local/bin/wmx.good
    echo "  previous wmx kept as /usr/local/bin/wmx.good"
fi
sudo install -m 755 wmx bar/wmx-bar scripts/* /usr/local/bin/

# The units are written for Arch; two programs live elsewhere on Ubuntu.
mkdir "$tmp/systemd"
cp systemd/* "$tmp/systemd/"
sed -i 's|/usr/lib/mate-polkit/|/usr/libexec/|' "$tmp/systemd/wmx-polkit.service"
sed -i 's|/usr/bin/snixembed|/usr/local/bin/snixembed|' "$tmp/systemd/wmx-snixembed.service"
sudo install -d /usr/local/lib/systemd/user
sudo install -m 644 "$tmp"/systemd/* /usr/local/lib/systemd/user/
put session/wmx.desktop /usr/share/xsessions/wmx.desktop

step "Building the terminal (st)"
bash install-st.sh || die "st could not be built; without it there is no terminal"

step "Installing snixembed (tray icons of newer apps)"
if [ -x /usr/local/bin/snixembed ] &&
    [[ $(/usr/local/bin/snixembed --version 2>/dev/null) == *"$snixembed_version"* ]]; then
    echo "  already there"
elif git -c advice.detachedHead=false clone -q --depth 1 -b "$snixembed_version" \
        https://git.sr.ht/~steef/snixembed "$tmp/snixembed" &&
    [ "$(git -C "$tmp/snixembed" rev-parse HEAD)" = "$snixembed_commit" ] &&
    make -C "$tmp/snixembed" >"$tmp/snixembed.log" 2>&1; then
    sudo install -m 755 "$tmp/snixembed/snixembed" /usr/local/bin/snixembed
else
    [ ! -f "$tmp/snixembed.log" ] || tail -n 20 "$tmp/snixembed.log" >&2
    warn "snixembed was not installed; Tailscale's tray icon will be missing"
fi

# ---- configuration ----

# Files read by other desktops too are avoided where a wmx-only name exists.
step "Installing configuration"
put config/wmx-menu "$HOME/.wmx-menu"
put config/dunst/dunstrc "$HOME/.config/dunst/dunstrc"
put config/stalonetray/stalonetrayrc "$HOME/.config/stalonetray/stalonetrayrc"
put config/portal/portals.conf "$HOME/.config/xdg-desktop-portal/wmx-portals.conf"
put config/mimeapps.list "$HOME/.config/wmx-mimeapps.list"
put config/qt6ct/colors/wmx.conf "$HOME/.config/qt6ct/colors/wmx.conf"
sed "s|@HOME@|$HOME|g" config/qt6ct/qt6ct.conf >"$tmp/qt6ct.conf"
put "$tmp/qt6ct.conf" "$HOME/.config/qt6ct/qt6ct.conf"

if ask "Use the light grey GTK theme? It also changes GTK apps in your other desktops."; then
    for version in 3.0 4.0; do
        put config/gtk-$version/settings.ini "$HOME/.config/gtk-$version/settings.ini"
        put config/gtk-$version/gtk.css "$HOME/.config/gtk-$version/gtk.css"
    done
fi

# "Open in Terminal" in Nemo
terminal=org.cinnamon.desktop.default-applications.terminal
gsettings set $terminal exec wmx-terminal &&
    gsettings set $terminal exec-arg "'-e'" ||
    warn "Nemo's terminal was not set"

xdg-user-dirs-update || true
systemctl --user daemon-reload 2>/dev/null || true

# ---- optional programs ----

step "9router"
if [ -e "$HOME/.local/bin/9router" ]; then
    echo "  already there"
elif ! command -v npm >/dev/null; then
    echo "  skipped, npm is not installed"
elif ask "Install 9router? It starts with wmx and accepts connections from the network (port 20128)."; then
    npm install -g --prefix "$HOME/.local" 9router ||
        warn "9router was not installed. Later: npm install -g --prefix ~/.local 9router"
fi

step "Tailscale"
if command -v tailscale >/dev/null; then
    # Lets the tray icon control Tailscale without root
    sudo timeout 20 tailscale set --operator="$USER" ||
        warn "Later, run once: sudo tailscale set --operator=$USER"
else
    warn "Tailscale is not installed, so its tray icon will be missing"
fi

# ---- done ----

step "Checking"
for unit in "$tmp"/systemd/*.service; do
    program=$(sed -n 's/^ExecStart=\([^ ]*\).*/\1/p' "$unit")
    program=${program//%h/$HOME}
    [ -x "$program" ] && continue
    case "$program" in
        */9router|*/tailscale|*/snixembed) ;;    # optional, reported above
        *) warn "$(basename "$unit") needs $program, which is missing" ;;
    esac
done
missing=$(ldd /usr/local/bin/wmx /usr/local/bin/wmx-bar | grep 'not found' || true)
[ -z "$missing" ] || warn "libraries missing: $missing"
systemctl is-enabled --quiet lightdm.service 2>/dev/null ||
    warn "LightDM is not the login screen: choose the session \"wmx\" in yours"

if [ ${#warnings[@]} -gt 0 ]; then
    printf '\nFinished, with %d warning(s):\n' ${#warnings[@]}
    printf '  - %s\n' "${warnings[@]}"
else
    printf '\nFinished.\n'
fi
[ ! -d "$backup" ] || echo "Replaced files are in $backup"
echo "Now log out and choose \"wmx\" in the session menu of the login screen."
echo "Your other desktops stay available there."

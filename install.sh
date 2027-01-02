#!/bin/bash
# install.sh - turn a fresh Arch install into the wmx desktop.
#
#   ./install.sh        asks before replacing another login screen or network
#                       service
#   ./install.sh -y     answers yes to everything
#
# Run it as your normal user, not with sudo.  It can be run again at any time;
# files it replaces are first copied to ~/.local/state/wmx/backup-DATE/.
# Nothing changes in the running session: reboot when it is done.

set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"

yes=
case "${1:-}" in
    "") ;;
    -y|--yes) yes=1 ;;
    *) sed -n '2,11s/^# \{0,1\}//p' "$0"; exit 1 ;;
esac

backup=$HOME/.local/state/wmx/backup-$(date +%Y%m%d-%H%M%S)
warnings=()
tmp=

step() { printf '\n==> %s\n' "$*"; }
warn() { printf 'WARNING: %s\n' "$*" >&2; warnings+=("$*"); }
die()  { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
trap 'printf "\nERROR: stopped at line %s. Fix the problem and run install.sh again.\n" "$LINENO" >&2' ERR
trap '[ -z "$tmp" ] || rm -rf "$tmp"' EXIT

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

is_enabled() { systemctl is-enabled --quiet "$1" 2>/dev/null; }

# ---- checks ----

[ "$EUID" -ne 0 ] || die "run this as your normal user, not as root"
command -v pacman >/dev/null || die "this script is for Arch Linux only"
command -v sudo >/dev/null || die "sudo is missing. As root: pacman -S sudo, then allow your user in visudo"
sudo -v || die "$USER may not use sudo. As root: usermod -aG wheel $USER, then enable the wheel line in visudo"

# ---- packages ----

step "Updating the system and installing packages"
mapfile -t packages < <(grep -v '^#' packages.txt | grep .)
noconfirm=()
[ -n "$yes" ] && noconfirm=(--noconfirm)
sudo pacman -Syu --needed "${noconfirm[@]}" base-devel git "${packages[@]}"

step "Installing yay"
if command -v yay >/dev/null && yay --version >/dev/null 2>&1; then
    echo "  already there"
else
    tmp=$(mktemp -d)
    # The prebuilt package is quick, but stops working for a while after some
    # pacman updates; building from source always matches.
    for name in yay-bin yay; do
        if git clone --depth 1 "https://aur.archlinux.org/$name.git" "$tmp/$name" &&
            (cd "$tmp/$name" && makepkg -si --rmdeps --noconfirm) &&
            yay --version; then
            break
        fi
        sudo pacman -Rns --noconfirm "$name" 2>/dev/null || true
    done
    command -v yay >/dev/null || warn "yay could not be installed; the desktop does not need it"
fi

# ---- wmx and wmx-bar ----

step "Building wmx and wmx-bar"
log=$PWD/build.log
if ! { sh ./configure && make clean && make -j"$(nproc)"; } >"$log" 2>&1; then
    tail -n 20 "$log" >&2
    die "the build failed, see $log"
fi

step "Installing wmx, wmx-bar, scripts and services"
if [ -x /usr/local/bin/wmx ] && ! cmp -s wmx /usr/local/bin/wmx; then
    sudo install -m 755 /usr/local/bin/wmx /usr/local/bin/wmx.good
    echo "  previous wmx kept as /usr/local/bin/wmx.good"
fi
sudo install -m 755 wmx bar/wmx-bar scripts/* /usr/local/bin/
sudo install -d /usr/local/lib/systemd/user
sudo install -m 644 systemd/* /usr/local/lib/systemd/user/
put session/wmx.desktop /usr/share/xsessions/wmx.desktop

step "Building the terminal (st)"
bash install-st.sh || die "st could not be built; without it there is no terminal"

# ---- configuration ----

step "Installing configuration"
put config/xorg/30-touchpad.conf /etc/X11/xorg.conf.d/30-touchpad.conf
put config/lightdm/lightdm-gtk-greeter.conf /etc/lightdm/lightdm-gtk-greeter.conf
put config/lightdm/50-wmx.conf /etc/lightdm/lightdm.conf.d/50-wmx.conf

put config/wmx-menu "$HOME/.wmx-menu"
put config/dunst/dunstrc "$HOME/.config/dunst/dunstrc"
put config/stalonetray/stalonetrayrc "$HOME/.config/stalonetray/stalonetrayrc"
put config/portal/portals.conf "$HOME/.config/xdg-desktop-portal/portals.conf"
put config/mimeapps.list "$HOME/.config/mimeapps.list"
for version in 3.0 4.0; do
    put config/gtk-$version/settings.ini "$HOME/.config/gtk-$version/settings.ini"
    put config/gtk-$version/gtk.css "$HOME/.config/gtk-$version/gtk.css"
done
put config/qt6ct/colors/wmx.conf "$HOME/.config/qt6ct/colors/wmx.conf"
[ -n "$tmp" ] || tmp=$(mktemp -d)
sed "s|@HOME@|$HOME|g" config/qt6ct/qt6ct.conf >"$tmp/qt6ct.conf"
put "$tmp/qt6ct.conf" "$HOME/.config/qt6ct/qt6ct.conf"

# "Open in Terminal" in Nemo
terminal=org.cinnamon.desktop.default-applications.terminal
gsettings set $terminal exec wmx-terminal &&
    gsettings set $terminal exec-arg "'-e'" ||
    warn "Nemo's terminal was not set"

xdg-user-dirs-update || true
systemctl --user daemon-reload 2>/dev/null || true

# ---- 9router ----

step "Installing 9router"
if [ -e "$HOME/.local/bin/9router" ]; then
    echo "  already there"
elif found=$(command -v 9router); then
    mkdir -p "$HOME/.local/bin"
    ln -s "$found" "$HOME/.local/bin/9router"
    echo "  using $found"
else
    npm install -g --prefix "$HOME/.local" 9router ||
        warn "9router was not installed. Later: npm install -g --prefix ~/.local 9router"
fi

# ---- system services ----

step "Enabling services"
sudo systemctl enable bluetooth.service
sudo systemctl enable --now tailscaled.service ||
    warn "tailscaled did not start; it may need the reboot (new kernel)"
# Lets the tray icon control Tailscale without root
sudo timeout 20 tailscale set --operator="$USER" ||
    warn "Later, run once: sudo tailscale set --operator=$USER"

# Two network services at once would fight over the same devices.
others=()
for unit in systemd-networkd.service dhcpcd.service iwd.service connman.service; do
    is_enabled "$unit" && others+=("$unit")
done
if is_enabled NetworkManager.service && [ ${#others[@]} -eq 0 ]; then
    echo "  NetworkManager is already in use"
elif [ ${#others[@]} -eq 0 ]; then
    sudo systemctl enable NetworkManager.service
elif ask "Use NetworkManager instead of ${others[*]} from the next boot? Wi-Fi passwords must be entered again."; then
    for unit in "${others[@]}"; do
        sudo systemctl disable "$unit"
    done
    [[ " ${others[*]} " != *" systemd-networkd.service "* ]] ||
        sudo systemctl disable systemd-networkd.socket systemd-networkd-wait-online.service 2>/dev/null || true
    sudo systemctl enable NetworkManager.service
else
    warn "NetworkManager is not enabled, so the network tray icon will not work"
fi

# Never started or stopped here: that would end the running session.
current=
[ -L /etc/systemd/system/display-manager.service ] &&
    current=$(basename "$(readlink /etc/systemd/system/display-manager.service)")
if [ "$current" = lightdm.service ]; then
    echo "  LightDM is already the login screen"
elif [ -z "$current" ]; then
    sudo systemctl enable lightdm.service
elif ask "Replace the login screen $current by LightDM from the next boot?"; then
    sudo systemctl disable "$current"
    sudo systemctl enable lightdm.service
else
    warn "$current stays the login screen: choose the session \"wmx\" there"
fi
[ "$(systemctl get-default)" = graphical.target ] ||
    sudo systemctl set-default graphical.target

# ---- done ----

step "Checking"
for unit in systemd/*.service; do
    program=$(sed -n 's/^ExecStart=\([^ ]*\).*/\1/p' "$unit")
    program=${program//%h/$HOME}
    [ -x "$program" ] || warn "$(basename "$unit") needs $program, which is missing"
done
missing=$(ldd /usr/local/bin/wmx /usr/local/bin/wmx-bar | grep 'not found' || true)
[ -z "$missing" ] || warn "libraries missing: $missing"

if [ ${#warnings[@]} -gt 0 ]; then
    printf '\nFinished, with %d warning(s):\n' ${#warnings[@]}
    printf '  - %s\n' "${warnings[@]}"
else
    printf '\nFinished.\n'
fi
[ ! -d "$backup" ] || echo "Replaced files are in $backup"
cat <<EOF

To copy and paste, whenever you like:

  Use the SF Mono font in st (Apple's licence applies):
git clone --depth 1 https://github.com/supercomputra/SF-Mono-Font /tmp/sf-mono && install -Dm644 -t ~/.local/share/fonts/sf-mono /tmp/sf-mono/*.otf && fc-cache && rm -rf /tmp/sf-mono

  Build and install st again (already done once; needed after changing config/st/config.h):
bash $(printf %q "$PWD/install-st.sh")

EOF
echo "Now reboot and log in to \"wmx\". For Tailscale, run once: tailscale up"

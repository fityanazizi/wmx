#!/bin/bash
# install-st.sh - build the terminal st with config/st/config.h and install it
# as ~/.local/bin/st.  Run by install.sh and install-ubuntu.sh; run it again by
# itself after changing the configuration.

set -euo pipefail

version=0.9.3
commit=6e970474743d57a5d8b054c41fd3bff2bc895742

cd "$(dirname "$(readlink -f "$0")")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

git -c advice.detachedHead=false clone -q --depth 1 -b "$version" \
    https://git.suckless.org/st "$tmp/st"
[ "$(git -C "$tmp/st" rev-parse HEAD)" = "$commit" ] ||
    { echo "st $version is not the expected source" >&2; exit 1; }

cp config/st/config.h "$tmp/st/config.h"
if ! make -C "$tmp/st" st >"$tmp/log" 2>&1; then
    tail -n 20 "$tmp/log" >&2
    exit 1
fi
install -D -m 755 "$tmp/st/st" "$HOME/.local/bin/st"
echo "  installed $HOME/.local/bin/st"

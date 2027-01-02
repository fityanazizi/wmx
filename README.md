# wmx (patched)

A patched version of [wmx](https://github.com/bbidulock/wmx) with XRandR support and minor tweaks for use on a ThinkPad X1 Yoga 6th Gen.

## Origin

Forked from: https://github.com/bbidulock/wmx (tag v0.3 / latest main)

## Changes from upstream

### XRandR support
- Subscribe to RandR screen change events (`RRScreenChangeNotify`)
- On screen rotation/resize, automatically clamp windows that exceed the new screen dimensions
- Dock windows (panels, trays) are skipped during clamping
- `DisplayWidth`/`DisplayHeight` are updated via `XRRUpdateConfiguration()` so maximize uses correct dimensions after rotation

**Files changed:** `General.h`, `Manager.h`, `Manager.C`, `Events.C`

### Window size cap
- New windows are capped at 75% of screen width/height instead of nearly fullscreen
- Prevents apps like Firefox, Nemo, Zed from opening at screen-filling size

**Files changed:** `Client.C`

### Terminal command
- "New" menu item launches `wmx-terminal`, which starts [st](https://st.suckless.org)

**Files changed:** `Config.h`

### Friend class access
- Added `friend class WindowManager` in `Client.h` and `friend class Client` in `Border.h` to allow the RandR screen-change handler to access window geometry

**Files changed:** `Client.h`, `Border.h`

## Install the full desktop (Arch Linux)

On a fresh Arch install with a network connection, as your normal user:

```bash
sudo pacman -S --needed git
git clone -b wmx-arch https://github.com/fityanazizi/wmx
cd wmx
./install.sh
```

Then reboot and log in to "wmx". The script installs the packages in
`packages.txt`, yay, 9router, wmx, the bar, services and configuration. It can
be run again at any time; replaced files go to `~/.local/state/wmx/`.

## Add the desktop to Ubuntu (Jetson Nano)

For Ubuntu 26.04, where a desktop and LightDM already work:

```bash
./install-ubuntu.sh
```

Then log out and choose "wmx" in the session menu of the login screen. It
installs `packages-ubuntu.txt`, builds wmx, the bar and snixembed, and leaves
the X server setup, network, login screen and default session alone.

## Build only wmx and the bar

The libraries needed are in the second block of `packages.txt`, plus
`base-devel`.

```bash
./configure
make
sudo install -m 755 wmx bar/wmx-bar /usr/local/bin/
```

## Notes

- Click a window to focus it; the focused window always comes to the front. For focus under the pointer: `mkdir -p ~/.wmx; ln -s /focus:follow ~/.wmx/options`, then restart wmx
- Alt+Tab switches to the last used window on the workspace. Hold Alt and press Tab for older ones, Shift+Tab to go the other way, Escape to go back
- Super+F toggles fullscreen; apps can also ask for it themselves (F11 in a browser)
- Super+1..9 or Super+Left/Right changes workspace; add Shift to take the window along. The last workspace is always an empty one
- Window groups moved from Super+number to Super+Alt+number
- `wmx-bar` shows workspace, time, date, CPU, memory and battery at the bottom of the primary monitor
- Right-click on the desktop opens a menu read from `~/.wmx-menu` (`Label:command` per line)
- Runtime options (colors, focus) are set via symlink at `~/.wmx/options`
- The terminal is st, built by `install-st.sh`. Font and colors are in `config/st/config.h`; run the script again after a change. It uses SF Mono if installed, else Cascadia Code
- Keybindings and other compile-time config are in `Config.h`

## License

Same as upstream wmx (ISC license).

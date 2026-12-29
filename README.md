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
- "New" menu item launches `alacritty` instead of `x-terminal-emulator` (which doesn't exist on Arch)

**Files changed:** `Config.h`

### Friend class access
- Added `friend class WindowManager` in `Client.h` and `friend class Client` in `Border.h` to allow the RandR screen-change handler to access window geometry

**Files changed:** `Client.h`, `Border.h`

## Build

Dependencies (Arch Linux):

```bash
sudo pacman -S libxcb xcb-util-wm xcb-util-keysyms xcb-util-xrm \
    libxrandr libxft fontconfig freetype2
```

Build and install:

```bash
./configure
make
sudo cp wmx /usr/local/bin/wmx
```

## Notes

- Super+F toggles fullscreen; apps can also ask for it themselves (F11 in a browser)
- Super+1..9 or Super+Left/Right changes workspace; add Shift to take the window along. The last workspace is always an empty one
- Window groups moved from Super+number to Super+Alt+number
- `wmx-bar` shows workspace, time, date, CPU, memory and battery at the bottom of the primary monitor
- Right-click on the desktop opens a menu read from `~/.wmx-menu` (`Label:command` per line)
- Runtime options (colors, focus) are set via symlink at `~/.wmx/options`
- Keybindings and other compile-time config are in `Config.h`

## License

Same as upstream wmx (ISC license).

WMX DESKTOP ENVIRONMENT - DESIGN AND PLAN
=========================================
Status : Built. This is the design as implemented; what is tested and what
         still has to be checked on the laptop is in docs/NOTES.txt.
Project: wmx (patched fork, github.com/fityanazizi/wmx)
Device : ThinkPad X1 Yoga 6th Gen (auto-rotates), Arch Linux, X11
Look   : ~/Pictures/bar-reference.jpeg (bottom bar, text only)

Principle: wmx stays small. Everything else is a separate process.

  wmx-session (startup script)
    |- wmx, restarted if it crashes
    |    |- media, screenshot and lock keys -> small scripts
    |    `- right-click -> built-in menu, items from ~/.wmx-menu
    |- xss-lock + i3lock         lock screen
    `- wmx-session.target        systemd user services, auto-restarted
         |- dunst                notifications, volume/brightness OSD
         |- mate-polkit agent    password dialogs
         |- wmx-bar              bottom text bar (our own, C)
         |- stalonetray, snixembed    system tray
         `- nm-applet, blueman-applet, udiskie, copyq, tailscale systray

[S] = checked in source or docs.  [T] = must be tested on the device.


1. ORDER OF WORK
----------------
 1. Session script, services, dunst, polkit, lock screen (no wmx patch)
 2. Media, screenshot and lock keys (HIGH priority, daily use)
 3. Workarea/strut and multi-monitor (extend) in wmx
 4. Fullscreen in wmx (uses the monitor code from step 3)
 5. Bar, including battery
 6. System tray and its apps
 7. Right-click menu
 8. Clipboard, file picker, default apps, keyring, USB
 9. Theme and touchpad config
10. Workspace indicator and easier switching
Test each step, including after rotation, before starting the next.


2. SESSION AND ROBUSTNESS
-------------------------
/usr/local/bin/wmx-session does, in order:
  1. export XDG_CURRENT_DESKTOP=wmx and QT_QPA_PLATFORMTHEME=qt6ct
  2. dbus-update-activation-environment --systemd DISPLAY XAUTHORITY \
       XDG_CURRENT_DESKTOP QT_QPA_PLATFORMTHEME
  3. xsetroot -solid "#cccccc"
  4. start xss-lock (section 12)
  5. systemctl --user start wmx-session.target
  6. run wmx in a loop (below)
  7. on logout: systemctl --user stop wmx-session.target

wmx loop:
- Exit code 0 = Log out: end the session. Anything else = crash: restart.
- [S] App windows survive a wmx crash (wmx uses the X save-set), as long as
  the script keeps the X session alive.
- 3 crashes within 30 seconds: start openbox instead, so there is always a
  usable desktop.
- Start wmx by FULL PATH. [S] Its SIGHUP restart uses execv(argv[0]), which
  does not search PATH. With plain "wmx" the restart fails, wmx exits with
  0, and the session would end.
- Log: ~/.local/state/wmx/wmx.log, previous log kept as .old.
- Before installing a new build, keep the last good one as wmx.good.

Helpers are systemd user services with Restart=on-failure, PartOf the target.
Exception: xss-lock runs from the script, so it stays inside the login
session. [T] The polkit agent works as a user service.

Login: display manager (decided). LightDM + lightdm-gtk-greeter.
- Small, mature, X11-native, GTK like the rest. SDDM would pull in Qt/QML.
- /usr/share/xsessions/wmx.desktop runs /usr/local/bin/wmx-session.
- [S] Arch's LightDM PAM file already unlocks gnome-keyring at login. This
  does not work with autologin, as no password is typed.
- [S] LightDM's Xsession wrapper already loads ~/.Xresources.
- Greeter: Adwaita light, background #cccccc.
- startx is not set up by the installer.


3. NOTIFICATIONS: DUNST
-----------------------
Decision: use dunst. Do not build our own.

How it works: apps send notifications over D-Bus to the name
org.freedesktop.Notifications. One daemon owns that name and draws popups.

X11 options considered:
  dunst                minimal, text config, in Arch extra   <- chosen
  xfce4-notifyd        GUI settings, more desktop-like
  mate-notification-daemon, lxqt-notificationd
                       fine, but made for their own desktops
  runst                very small, fewer features
  notification-daemon  the original, now archived upstream
  mako, fnott, swaync  Wayland only, not usable here

Why dunst fits:
- [S] Its window is override-redirect, so wmx does not frame or manage it.
- [S] It raises itself when new windows appear.
- [S] It has a progress bar, so it also serves as volume/brightness OSD.
Result: no wmx patch needed.

Install: sudo pacman -S dunst libnotify
Config : copy /etc/dunst/dunstrc to ~/.config/dunst/dunstrc, then set:
  font          = Cascadia Code 11
  origin        = top-right      (away from the bottom bar)
  offset        = (16, 16)
  frame_width   = 1
  frame_color   = "#000000"
  corner_radius = 0
  background "#ffffff", foreground "#000000" for low and normal urgency

Test: notify-send "Hello" "from dunst"
[T] Popup position after rotation.


4. POLKIT
---------
What it is: the system service that decides whether a normal app may do a
privileged action, such as mounting an internal disk, changing system
network settings, or running GParted. When a password is needed, polkit
asks an "authentication agent" to show the dialog.

Why it matters: full desktops ship an agent, wmx does not. Without one,
those actions in GUI apps usually fail, often with no clear message.

Decision: mate-polkit. Do not build our own (it handles passwords).
  mate-polkit    GTK, maintained, in Arch extra             <- chosen
  lxsession      provides lxpolkit, but is a whole session manager
  polkit-gnome   works, but labelled legacy and archived upstream

Install: sudo pacman -S polkit mate-polkit
Start  : user service (section 2). Run only one agent.
Test   : pkexec id     -> dialog appears, then prints uid=0(root)
[T] The dialog gets keyboard focus under wmx.


5. MEDIA KEYS (HIGH PRIORITY)
-----------------------------
Current: [S] not handled. wmx only binds Super-modified and Sun keys.

In wmx: the table CONFIG_COMMAND_KEYS in Config.h lists key, modifiers,
command and whether it repeats while held. The keys are grabbed on the root
window (also with Caps Lock and Num Lock), and the command runs through
/bin/sh -c by spawnShell(). spawn() cannot pass arguments.
The scripts take one: "wmx-volume up", "wmx-brightness down". wmx's debug
key moved from Super+Print to Super+Scroll_Lock.

  Key                        Command inside the script
  XF86XK_AudioRaiseVolume    wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%+
  XF86XK_AudioLowerVolume    wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-
  XF86XK_AudioMute           wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle
  XF86XK_AudioMicMute        wpctl set-mute @DEFAULT_AUDIO_SOURCE@ toggle
  XF86XK_MonBrightnessUp     brightnessctl set 5%+
  XF86XK_MonBrightnessDown   brightnessctl set 5%-

Decided: step 5% for both, volume capped at 100%, OSD shown through dunst.
The script reads the new value back, then for example:
  dunstify -u low -t 1200 -h string:x-dunst-stack-tag:volume \
           -h int:value:45 "Volume 45%"
The stack tag makes repeated presses update one popup.

[T] Audio stack is PipeWire/WirePlumber (else use pactl).
[T] brightnessctl works without root.
[T] Lowest step does not turn the screen fully black.
[T] Key names, using xev.


6. WORKAREA / STRUT (WMX)
-------------------------
Implemented in Monitors.C.

A. Read _NET_WM_STRUT_PARTIAL / _NET_WM_STRUT from docks and
   override-redirect windows on MapNotify and at startup, and drop the
   strut on unmap/destroy.
B. Publish _NET_WORKAREA and add it to _NET_SUPPORTED.
C. Maximise, new-window placement and the 75% size cap use the workarea.
D. So does moving windows back on screen after a RandR change.
E. Multi-monitor, for extend mode (decided: included in this step):
   - Read the monitor list with XRRGetMonitors at startup and again on
     RRScreenChangeNotify.
   - One helper returns the usable area of a given monitor: its rectangle
     minus the reserved part. C and D use this helper.
   - Maximize: the monitor containing the window's center.
   - New windows: the monitor containing the pointer.
   - Moving: windows can still be dragged freely between monitors.
   - Monitor removed: move its windows onto a remaining monitor, and refit
     maximized windows.
   - The strut is measured from the edge of the whole X screen, so with
     monitors of different heights it must be converted per monitor.
   - _NET_WORKAREA holds one rectangle per desktop, not per monitor. It is
     only a hint for apps; wmx uses its own helper.

Our own bar and tray reserve nothing: they are part of the desktop and windows
cover them (section 7). The strut support is for other docks and panels.


7. BAR (wmx-bar, C + Xlib + Xft)
--------------------------------
Position  : bottom edge, centered, 75% of the PRIMARY monitor's width
            (first monitor if none is primary). One bar only.
Top line  : 1 px black, full bar width (the 75%)
Text      : black, centered under the line
Font      : Cascadia Code, 11 pt
Height    : font height + 6 px (about 24 px at 96 dpi). Computed from the
            font, so it stays right if DPI or font size changes.
Refresh   : once per second

Content:
  w: 2  t: 01 : 20 : 44  d: 21/12/26  c:  7%  m: 5.1G  b: 85%

  w: workspace: from _NET_CURRENT_DESKTOP, redrawn at once on change
  time, date : localtime()
  c: CPU     : whole percent, padded so the text does not jitter.
               Delta of /proc/stat between two samples.
  b: battery : see section 13.
  m: memory  : used only (MemTotal - MemAvailable from /proc/meminfo).
               "812M" below 1 GiB, "5.1G" above. Decimal point.

Window:
- override-redirect, background ParentRelative.
  Reason [S]: wmx reparents managed windows into its own frame, so
  ParentRelative on a managed dock would copy the frame, not the desktop.
- Kept at the bottom of the stack, like text on the desktop. A window
  over it covers it, and maximized windows use the full height.
- Does not select button events, so clicks reach the root window and
  right-click on the bar opens the desktop menu too.
- On RRScreenChangeNotify: reread the primary monitor, then recompute
  width and position.

Background: [S] wmx's background.xpm is the window FRAME texture, not the
desktop. The desktop is solid grey, set with xsetroot (section 17).

Phases:
  1. Static text, correct position
  2. Clock and date
  3. CPU, memory and battery
  4. Rotation
  5. Spacing polish
[T] Cascadia Code installed: fc-list | grep -i cascadia


8. RIGHT-CLICK MENU (built into wmx)
------------------------------------
Decision: extend wmx's own menu (Menu.C). 9menu is dropped, because it
would appear as a normal window with a wmx frame, stay open when clicking
outside, and not support Cascadia Code.

Current: [S] Button3 on the desktop is unused. Left opens the client menu,
middle opens the ~/.wmx command menu. Both stay as they are.

What wmx's Menu class already provides [S]:
- A window created by wmx itself, so it gets no frame.
- Opens at the pointer and stays within the screen edges.
- Xft fonts, highlight under the pointer.

What we add:
- Menu.h/Menu.C: new class RootMenu, a subclass of Menu like CommandMenu.
- Items read from ~/.wmx-menu on each open: no recompile or restart needed.
  Built-in default items if the file is missing.
- Commands run through "/bin/sh -c", in its own fork code modelled on
  spawn(). Arguments therefore work, without wrapper scripts.
- Click behaviour. [S] Today menus are press-hold-release: a quick click
  closes them at once. RootMenu should support both:
    quick right-click  -> stays open, click an item to run it
    hold and release   -> runs the item, as now
    click outside, Esc -> closes
  RootMenu has its own event loop, so the other menus keep their old code.
- Left-aligned text. [S] Normal entries are right-aligned today.
- Buttons.C: open RootMenu on Button3 in the effectiveRoot block, before
  the CONFIG_GNOME_BUTTON_COMPLIANCE code, which also uses Button3.
- Config.h: CONFIG_MENU_FONT "Cascadia Code" (changes all wmx menus).

~/.wmx-menu ("Label:command", split at the first colon, # = comment):
  Terminal:alacritty
  Firefox:firefox
  Files:nemo
  Display...:@display
  Restart wmx:pkill -HUP -x wmx
  Lock:loginctl lock-session
  Power...:@power

"@power" opens a second RootMenu, so one misclick cannot shut down:
  Suspend:systemctl suspend
  Log out:pkill -TERM -x wmx
  Reboot:systemctl reboot
  Power off:systemctl poweroff

"@display" opens the display submenu (section 10):
  Extend:wmx-display extend
  Mirror:wmx-display mirror
  Laptop only:wmx-display laptop
  External only:wmx-display external
  Settings:arandr

[T] Quick click, hold-release, click outside, Esc, screen edges, and that
    the left and middle menus still work as before.


9. WORKSPACES
-------------
wmx calls them channels. Super+1..9 and Super+Left/Right switch, also with no
window focused; with Shift the active window comes along. Super+F1..F12 and
the mouse wheel on the desktop still work. The last workspace is always an
empty one. Window groups moved from Super+number to Super+Alt+number.
The bar shows the current one, for example "w: 2".

10. DISPLAY SETTINGS (EXTERNAL MONITOR, RESOLUTION, SCALING)
------------------------------------------------------------
Decision: external tools. All work through RandR, not through the WM.
  arandr       GUI: drag monitors, set resolution and rotation; saves
               layouts as scripts in ~/.screenlayout/
  autorandr    saves named profiles, applies them when a known monitor
               is plugged in or removed
  xorg-xrandr  command line, used by the scripts

Install: sudo pacman -S arandr autorandr xorg-xrandr
Menu   : "Display..." submenu in the right-click menu (section 8)
Scaling: Xft.dpi in ~/.Xresources, loaded by LightDM at login

Extend or mirror is chosen through RandR, not by wmx. Quick switching is
done by a small script, wmx-display, called from the submenu:
  extend     xrandr --output INT --auto --primary --output EXT --auto --right-of INT
  mirror     xrandr --output INT --auto --primary --output EXT --auto --same-as INT
  laptop     xrandr --output INT --auto --primary --output EXT --off
  external   xrandr --output EXT --auto --primary --output INT --off
- INT = the connected eDP output, EXT = the first other connected output.
  Detected from xrandr, not hardcoded.
- No external monitor: show a dunst message and change nothing, so the
  laptop screen is never switched off by mistake.
- Mirror: use a resolution both screens support, else the image is cropped.
- Extend defaults to the right; other positions are set in arandr.
- Unplugging while in "external only" must turn the laptop screen back on
  (wmx-display watch, a user service).

[T] Extend with different resolutions: maximize on each monitor, drag
    between them, new-window placement, bar on the primary monitor.
[T] Unplug while windows are on the external monitor.
[T] Laptop screen rotated while extended.

[T] autorandr does not fight the auto-rotate script.
[T] Touch and pen input still map to the internal screen when an external
    monitor is connected (xinput map-to-output).


11. FULLSCREEN (WMX)
--------------------
Goal: F11, YouTube, video players and games fill one monitor, no frame, no bar.

Why it did not work before [S]:
- _NET_WM_STATE_FULLSCREEN is not listed in _NET_SUPPORTED, so apps may not
  even ask for it.
- The _NET_WM_STATE message is misread: wmx uses data.l[1] as a bit mask,
  but it is an atom. updateFromNetwmProperty() then returns immediately.
- setNetwmProperty() is a stub, so apps never get confirmation.
- The initial state is read as CARDINAL, but it is a list of ATOMs.
- FULLSCREEN_LAYER (12) is above LAST_FOCUSABLE_LAYER (7), so merely moving
  a window there would leave it without keyboard focus.

How it works:
- Handle add/remove/toggle (data.l[0]) for the atoms in data.l[1] and l[2].
- Write a real _NET_WM_STATE atom list, and add the atoms to _NET_SUPPORTED.
- Read the initial state when a window is first mapped.
- enterFullscreen(): save geometry, size the client to the full monitor (not
  the workarea). Keep the frame window, but shape it to the client area only
  and hide tab, button and resize handle. No re-parenting needed.
- leaveFullscreen(): restore geometry and shape.
- The window's layer does not change. Docks and the bar on the same monitor
  are stacked below normal windows while a fullscreen window is visible, so
  dialogs still open on top.
- While fullscreen: ignore move/resize requests; refit on rotation or
  monitor change.
- Super+F as a manual toggle, for apps that do not ask themselves.
- Same handler also fixes maximize requests coming from apps.

Confidence: high for browsers and video players. Medium for older games that
change resolution or bypass the window manager.
[T] Firefox F11, YouTube, mpv, a dialog on top of fullscreen, workspace
    switch, rotation, extend mode, app closing while fullscreen.


12. LOCK SCREEN (removed later: no lock, and the screen never turns off)
---------------
Decision: i3lock + xss-lock. Small, mature, no config file.
  xss-lock --transfer-sleep-lock -- i3lock --nofork -c 555555
Locks on suspend, on lid close (if logind suspends), when idle, and on
"loginctl lock-session".
- Idle: xset s 600 (10 minutes).
- Super+L and a menu item run loginctl lock-session.
- i3lock's typing indicator uses its own colours. Kept, as it shows that
  keys are registered.
- Unlocking needs a keyboard. In tablet mode, unfold the laptop.
[T] Screen is locked before suspend; video playback does not trigger it.


13. BATTERY
-----------
- Bar field "b: 85%", with "+" while charging: "b: 85%+". From
  /sys/class/power_supply/BAT0/{capacity,status}. Hidden if no battery.
- wmx-battery, a systemd timer every minute: dunst warning at 15%, critical
  at 5%. One message per threshold.
[T] Battery name is BAT0.


14. SCREENSHOTS
---------------
Packages: maim xclip xdotool
  Print         whole screen
  Shift+Print   select an area
  Super+Print   active window
Each saves to ~/Pictures/Screenshots, copies to the clipboard, and shows a
dunst message. Keys are grabbed in wmx like the media keys (section 5).


15. SYSTEM TRAY
---------------
There are two tray protocols, and apps differ:
- XEmbed, the classic X11 one
- StatusNotifierItem (SNI), the newer D-Bus one

Decision: stalonetray shows the icons; snixembed converts SNI to XEmbed. Both
are in Arch extra. Do not write our own.

- Position: bottom-right corner of the primary monitor, on the bar's row. The
  bar is 75% wide and centered, so 12.5% is free there: about 240 px at 1920
  wide, or ten 24 px icons. In portrait at 1200 wide: about six.
- Set stalonetray's window type to dock, so wmx draws no frame. Background
  #cccccc, same as the desktop.
- Windows cover it, like the bar: wmx keeps a dock that reserves no space
  below the normal windows. An empty workspace (Super+9) shows both.
- Start snixembed --fork BEFORE the SNI apps, or some icons never appear.

  Network    nm-applet (network-manager-applet; includes the editor)
  Bluetooth  blueman-applet
  Tailscale  tailscale systray. [S] Official, beta, SNI only, so it needs
             snixembed. Do not run it with sudo.
             Run once: sudo tailscale set --operator=$USER
  9router    [S] uses systray2. [T] which protocol; both are covered.
  USB        udiskie --smart-tray
  Clipboard  copyq
[T] Every icon appears, left and right click work, no duplicate icons, tray
    follows rotation and monitor changes.


16. CLIPBOARD, FILES, KEYRING, USB
----------------------------------
Clipboard  : copyq. Keeps content after an app closes, has history.
File picker: xdg-desktop-portal + xdg-desktop-portal-gtk, with
             ~/.config/xdg-desktop-portal/portals.conf:
               [preferred]
               default=gtk
Default app: xdg-utils (xdg-settings, xdg-mime) and ~/.config/mimeapps.list
USB        : udiskie, mounts automatically, asks through polkit if needed.
Keyring    : gnome-keyring. Apps reach it through the Secret Service D-Bus
             API, which has nothing to do with X11 or the GNOME desktop. It
             can be unlocked by the login password through PAM.
             Alternative: keepassxc also provides Secret Service, but must be
             opened and unlocked by hand.
             LightDM is already set up for this (section 2).


17. THEME: LIGHT, FOUR COLOURS
------------------------------
  white      #ffffff   window content, notifications
  grey       #cccccc   desktop background, tray
  dark grey  #555555   selection, lock screen
  black      #000000   text, lines
wmx's own colours and frame texture stay unchanged.

- Desktop: solid grey through xsetroot. No wallpaper tool needed.
- GTK 3/4: Adwaita light, with a small gtk.css that replaces the blue accent
  by dark grey.
- Qt: qt6ct, Fusion style, custom palette.
- Font: Cascadia Code for bar, menu and notifications. Apps keep their own.
Limit: app icons, tray icons and web pages keep their own colours.


18. TOUCHPAD
------------
Not in wmx and no app needed. The X server's libinput driver reads
/etc/X11/xorg.conf.d/30-touchpad.conf:

  Section "InputClass"
      Identifier "touchpad"
      MatchIsTouchpad "on"
      Driver "libinput"
      Option "Tapping" "on"
      Option "NaturalScrolling" "on"
      Option "DisableWhileTyping" "on"
      Option "ClickMethod" "clickfinger"
  EndSection

Applies at the next X start. Try values live first:
  xinput list ; xinput list-props ID ; xinput set-prop ...


19. LATER (NEXT GEN)
--------------------
- On-screen keyboard for tablet mode, including the lock screen
- Touchpad gestures
- App launcher (rofi)
- Night light (redshift)
- Power profiles (power-profiles-daemon or tlp, not both)
- Compositor / true transparency


20. PROJECT LAYOUT AND INSTALLER
--------------------------------
Repository: github.com/fityanazizi/wmx, new branch "wmx-arch" from main.

  *.C, *.h, Makefile   patched wmx, stays at the root for readable diffs
  bar/                 wmx-bar source
  scripts/             wmx-session, wmx-volume, wmx-display, ...
  systemd/             user services and wmx-session.target
  config/              dunst, stalonetray, menu, GTK/Qt, portal, touchpad
  session/             wmx.desktop
  packages.txt         Arch packages
  install.sh           installer
  docs/NOTES.txt       state, laptop checklist, test setup
  docs/PLAN.md         this plan

One commit per feature, so a bad patch can be reverted alone.

install.sh:
- Run as the normal user; uses sudo only where needed. Arch only.
- Installs packages, builds wmx and wmx-bar, installs files, enables services.
- Backs up any existing config before replacing it. Safe to run again.
- Asks before switching the display manager. If another one is enabled, it
  is left alone unless the user agrees. Never restarts it mid-session.


21. NOTES
---------
- Developed against an Arch VM; hardware checks happen on the laptop.
- Keep wmx patches small and isolated.
- Line numbers refer to the current fork and will shift after edits.
- The packages chosen in sections 2 and 12-17 were found in Arch extra.

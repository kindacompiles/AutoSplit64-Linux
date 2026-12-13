<img alt="AS64+" src="resources/gui/icons/as64plus.png" width="96">

# AutoSplit64+ (Linux port) 


Automatic LiveSplit timing for Super Mario 64 console speedruns, now running natively on Linux.

[![Latest release](https://img.shields.io/github/v/release/kindacompiles/AutoSplit64-Linux?display_name=tag)](https://github.com/kindacompiles/AutoSplit64-Linux/releases)
![Platform: Linux x86-64](https://img.shields.io/badge/platform-Linux%20x86--64-informational)
[![Build AppImage](https://github.com/kindacompiles/AutoSplit64-Linux/actions/workflows/appimage.yml/badge.svg)](https://github.com/kindacompiles/AutoSplit64-Linux/actions/workflows/appimage.yml)
[![License: GPL v3.0](https://img.shields.io/badge/License-GPL%20v3.0-blue.svg)](LICENSE)

AutoSplit64+ watches your captured SM64 gameplay and drives your LiveSplit timer
for you. It counts stars, reads fade-outs and fade-ins, spots X-Cam, DDD entry,
the final star and console resets, and fires a split the moment your route calls
for one. There are no hotkeys to hit mid-run and no manual splitting.

This repository is a Linux port of
[DaviBe92/AutoSplit64plus](https://github.com/DaviBe92/AutoSplit64plus), itself an
enhanced fork of [Kainev/AutoSplit64](https://github.com/Kainev/AutoSplit64). The
upstream project is Windows-only. This port runs the same tool on Linux without
Wine, using Linux-native capture and timer integration.

---

## What the port adds

| Area | Upstream (Windows) | This port (Linux) |
|------|--------------------|-------------------|
| Frame capture | OBS plugin (Win32 shared memory) or Win32 window capture | OBS plugin rebuilt on POSIX shared memory (`/dev/shm`), or direct capture card via V4L2 |
| Timer control | LiveSplit Server (TCP) / named pipe | LiveSplit TCP, or the OBS LiveSplit One source driven over OBS WebSocket |
| Packaging | `AutoSplit64plus.exe` (PyInstaller) | Single self-contained AppImage that bundles its own Python 3.12 and Qt |
| Paths | Everything relative to the install folder | XDG dirs: config in `~/.config/autosplit64`, data and logs in `~/.local/share/autosplit64` |

Everything else is the upstream code, left unchanged: the recognition engine, the
route format, the `.lss` importer, the GUI. Your existing routes still work.

## Requirements

- Linux, x86-64
- Python 3.12, only if you run from source. The AppImage bundles its own, and the
  dependency pins target 3.12, so 3.13 won't work yet.
- A timer: the `obs-livesplit-one` OBS plugin, or LiveSplit 1.8.29+ through a
  Wine/VM setup
- OBS Studio if you capture or time through OBS. Version 28+ covers the WebSocket
  timer; 30+ is needed to build the frame-grabber capture plugin.
- A video feed of the game: a capture card for console play, or your emulator
  captured in OBS

## Install

### The install script

One command installs the app and builds the OBS capture plugin for your OBS. It
detects your distro and asks about the options it needs:

```bash
curl -sSL https://raw.githubusercontent.com/kindacompiles/AutoSplit64-Linux/main/install.sh | bash
```

It downloads the latest AppImage, adds a menu entry, and, if you let it, compiles
the frame-grabber plugin and drops it into the right OBS folder, native or Flatpak.
The only time it reaches for `sudo` is to install build dependencies, and it asks
first. Re-run it anytime to update.

Rather read it before you run it? [Here's `install.sh`](install.sh).

### AppImage, by hand

If you'd skip the script, download the latest `AutoSplit64-*.AppImage` from the
[releases page](https://github.com/kindacompiles/AutoSplit64-Linux/releases) and run it:

```bash
chmod +x AutoSplit64-*.AppImage
./AutoSplit64-*.AppImage
```

Your settings and logs live in `~/.config/autosplit64` and
`~/.local/share/autosplit64`, so a later update is just swapping the file. If you
want to build the AppImage yourself, it's a one-command container build, written
up in [`packaging/README.md`](packaging/README.md).

### From source

```bash
git clone https://github.com/kindacompiles/AutoSplit64-Linux.git
cd AutoSplit64-Linux
python3.12 -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt
python AutoSplit64.py
```

### The OBS capture plugin

If you capture through OBS, which is the suggested method, there's one extra
step. The frame-grabber plugin loads into OBS rather than AutoSplit64, so it can't
ride along inside the AppImage and has to be built once on your machine. The
install script does this for you; by hand it's:

```bash
cd obs-plugin/linux && ./build.sh
```

The full build and install steps, native OBS and Flatpak both, are in
[`obs-plugin/linux/README.md`](obs-plugin/linux/README.md). If you go with the
V4L2 capture-card method instead, you can skip the plugin entirely.

## First-time setup

The app's whole UI is its right-click menu:

![Interface](repo/right_click_menu.png)

You need three things wired up: a timer to control, a frame source to watch, and a
route that says when to split.

### 1. Timer

Right-click and open **Settings > Connection > Timer Method**:

- **OBS WebSocket (LiveSplit One)** needs no separate LiveSplit install. Add a
  LiveSplit One source in OBS, installing the `obs-livesplit-one` plugin if you
  haven't, and AutoSplit64 drives it over OBS WebSocket. Turn on **Tools >
  WebSocket Server Settings** in OBS, where the default is `localhost:4455`, and
  set the host, port and password to match.
- **LiveSplit Server (TCP)** runs LiveSplit with its TCP server. Resets are only
  detected once the SM64 logo appears, so set LiveSplit's **Edit Splits > Start
  Timer at** to 1.36 seconds.

Click **Test Connection** to confirm it finds your timer.

### 2. Capture

Right-click and open **Edit Coordinates**, then choose how AutoSplit64 sees the
game:

- **OBS plugin**, the one to prefer. Add the **AS64+ Frame grabber** effect filter
  to your SM64 source in OBS, then tick **Use OBS Plugin** here. It copies frames
  before OBS applies any resizing or overlays, so your scene layout never throws
  off recognition. The plugin isn't bundled in the AppImage; see
  [The OBS capture plugin](#the-obs-capture-plugin) above to build it.

  <img alt="Adding the AS64+ Frame grabber filter in OBS" src="repo/obs_filters_screen.png" width="460">

- **V4L2 capture card**, still experimental. Untick **Use OBS Plugin** and choose
  your `/dev/videoN` device to read the card directly. Two things to know: only
  one program can hold a V4L2 device at a time, so you can't share the card with
  OBS in this mode, and it's had less testing than OBS capture. If something's off,
  please [open an issue](https://github.com/kindacompiles/AutoSplit64-Linux/issues).

Now click **Capture Screen** for a preview, then **Auto Detect Region** on a bright
frame such as a star-select screen. Nudge the region so it sits 1-2 px inside the
game image, never outside it, and click **Apply**.

<img alt="The Game Capture editor with the region selected" src="repo/capture_screen_obs.png" width="560">

### 3. Route

Right-click and open **Edit Route**. The quickest start is **File > Convert LSS**,
which imports the `.lss` you already run in LiveSplit. Give each split a look
afterward.

### 4. Start

Click Start in the main window, and the run is live.

## Extras

A few conveniences the Linux port adds, all in the right-click menu:

- **Remember Window Position** (Settings > General). On by default, so the app
  reopens where you last left it, or at the default spot if that monitor is gone.
- **Pop Out LiveSplit View** opens a windowed OBS projector of your LiveSplit One
  source at a saved size and position, so you don't rebuild it by hand every
  session. It needs the OBS LiveSplit One timer method. The geometry is saved as
  `connection.obs_projector_geometry` in `~/.config/autosplit64/config.ini`.
- **Show Split Debug Log** is a live, colour-coded log of split-detection events,
  star counts, fades, resets and the rest, in its own window. It shows what the
  recognition engine is reacting to, which helps when you're tuning a route or
  chasing a mis-split.
- **Update check** flags a newer release on launch. Turn it off with the
  `update_check` setting.

## Troubleshooting

If splitting misbehaves, work through these:

- Recheck the capture region in **Edit Coordinates**. A region even 1 px outside
  the game area breaks recognition.
- Confirm the right route is loaded and its star and fade counts are correct.
- Run **Generate Reset Templates** from the right-click menu if reset detection is
  off.
- Turn off **SRL Mode** if you want console-reset detection.
- Keep capture colours near default. Very dull whites hurt star-select detection,
  so bump brightness on unpowered splitters.
- Aim for a 4:3 capture aspect ratio.
- Black or missing frames on V4L2? A capture card often exposes several
  `/dev/videoN` nodes, and usually only the first carries video, so try the next
  one with **Refresh Devices** in Edit Coordinates.
- `could not load the Qt platform plugin "xcb"` from the AppImage: see the
  troubleshooting notes in [`packaging/README.md`](packaging/README.md).
- Logs land in `~/.local/share/autosplit64/autosplit64.log`.

## Building

- The app: run from source, as above.
- The AppImage: [`packaging/README.md`](packaging/README.md).
- The OBS frame-grabber plugin: [`obs-plugin/linux/README.md`](obs-plugin/linux/README.md).

## Credits

- AutoSplit64+: [Davi Be](https://github.com/DaviBe92/AutoSplit64plus), the fork this port is based on
- AutoSplit64: [Synozure / Kainev](https://github.com/Kainev/AutoSplit64), the original
- Star Classifier: [Gerardo Cervantes](https://github.com/gerardocervantes8/Star-Classifier-For-Mario-64)
- The POSIX shared-memory capture approach follows the earlier Linux forks
  SmolAlli/AutoSplit64plusLinux and Poke711/AutoSplit64plusLinux.

The Linux port work in this repository was done with assistance from
[Claude Code](https://claude.com/claude-code) (Anthropic).

## License

GPLv3, see [`LICENSE`](LICENSE). This port inherits the upstream license.

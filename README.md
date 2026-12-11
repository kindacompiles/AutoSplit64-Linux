![License: GPL v3.0](https://img.shields.io/badge/License-GPL%20v3.0-blue.svg)
<h1 align="center">AutoSplit64+ (Linux port)</h1>
<p align="center">
    <img alt="AS64+" title="AS64+" src="resources/gui/icons/as64plus.png" width="256">
</p>
<p align="center">
    Automatic LiveSplit timing for Super Mario 64 console speedruns, now running natively on Linux.
</p>

---

## What is this?

AutoSplit64+ watches your captured SM64 gameplay and drives your LiveSplit timer
for you: it counts stars, detects fade-outs and fade-ins, X-Cam, DDD entry, the final star and
console resets, and fires a split when your route calls for it. No hotkeys to hit
mid-run, no manual splitting.

This repository is a Linux port of
[DaviBe92/AutoSplit64plus](https://github.com/DaviBe92/AutoSplit64plus) (itself an
enhanced fork of [Kainev/AutoSplit64](https://github.com/Kainev/AutoSplit64)). The
upstream project is Windows-only; this port makes the same tool run on Linux
without Wine, with Linux-native capture and timer integration.

## What the port adds

| Area | Upstream (Windows) | This port (Linux) |
|------|--------------------|-------------------|
| Frame capture | OBS plugin (Win32 shared memory) or Win32 window capture | OBS plugin rebuilt on POSIX shared memory (`/dev/shm`), or direct capture card via V4L2 (OpenCV) |
| Timer control | LiveSplit Server (TCP) / named pipe | LiveSplit TCP, or the OBS LiveSplit One source driven over OBS WebSocket |
| Packaging | `AutoSplit64plus.exe` (PyInstaller) | Single self-contained AppImage (bundles its own Python 3.12 + Qt) |
| Paths | Everything relative to the install folder | XDG dirs: config in `~/.config/autosplit64`, data/logs in `~/.local/share/autosplit64` |

Everything else (the recognition engine, the route format, the `.lss` importer,
the GUI) is the upstream code, left unchanged, so existing routes work as-is.

## Requirements

- Linux, x86-64
- Python 3.12 (only if running from source; the AppImage bundles its own)
- A timer: the `obs-livesplit-one` OBS plugin (native, recommended), or LiveSplit
  1.8.29+ run through Wine/VM
- OBS Studio if you capture or time through OBS: 28+ for the WebSocket timer,
  30+ to build the frame-grabber capture plugin
- A video feed of the game: a capture card for console play, or your emulator
  captured in OBS

## Install

### Recommended: the install script

One command installs the app and builds the OBS capture plugin for your OBS. It
detects your distro and prompts for the options it needs:

```bash
curl -sSL https://raw.githubusercontent.com/kindacompiles/AutoSplit64-Linux/main/install.sh | bash
```

It downloads the latest AppImage, adds a menu entry, and (if you choose) compiles
the frame-grabber plugin and drops it into the right OBS folder, native or Flatpak
OBS. It only ever uses `sudo` to install build dependencies, and always asks first.
Re-run it anytime to update.

> Prefer to inspect it first? [Read `install.sh`](install.sh).

> **The OBS capture plugin (only if you capture through OBS)**
>
> The frame-grabber plugin loads into OBS, not AutoSplit64, so it can't ship
> inside the AppImage and has to be built once on your machine. The install
> script does this for you; done by hand it's an extra step beyond just running
> the AppImage:
>
> ```bash
> cd obs-plugin/linux && ./build.sh
> ```
>
> Full build and install steps (native and Flatpak OBS) are in
> [`obs-plugin/linux/README.md`](obs-plugin/linux/README.md). Using the V4L2
> capture-card method instead? You don't need the plugin.

<details>
<summary><b>Manual install (AppImage)</b></summary>

Download the latest `AutoSplit64-*.AppImage`, then:

```bash
chmod +x AutoSplit64-*.AppImage
./AutoSplit64-*.AppImage
```

It's all inside the AppImage. Your settings and logs live in `~/.config/autosplit64` and `~/.local/share/autosplit64`,
so updating is just swapping the file.

Building the AppImage yourself is a one-command container build. See
[`packaging/README.md`](packaging/README.md).

Note: the AppImage doesn't bundle the OBS frame-grabber plugin. See the plugin
callout above if you capture through OBS.

</details>

<details>
<summary><b>Manual install (from source)</b></summary>

```bash
git clone https://github.com/kindacompiles/AutoSplit64-Linux.git
cd AutoSplit64-Linux
python3.12 -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt
python AutoSplit64.py
```

</details>

## First-time setup

The app's entire UI is its right-click menu (shown below).

![Interface](repo/right_click_menu.png)

You need three things wired up: a timer to control, a frame source to watch, and
a route that says when to split.

### 1. Timer

Right-click and open **Settings > Connection > Timer Method**:

- **OBS WebSocket (LiveSplit One)** (no separate LiveSplit install): add a
  LiveSplit One source in OBS (install the `obs-livesplit-one` plugin). AutoSplit64
  controls it over OBS WebSocket. Enable **Tools > WebSocket Server Settings** in
  OBS (default `localhost:4455`) and set the host/port/password to match.
- **LiveSplit Server (TCP)**: run LiveSplit with its TCP server. Because resets
  are detected only when the SM64 logo appears, set LiveSplit's **Edit Splits >
  Start Timer at** to 1.36 seconds.

Click **Test Connection** to confirm it finds your timer.

### 2. Capture

Right-click and open **Edit Coordinates**, then pick how AutoSplit64 sees the game:

- OBS plugin (preferred): add the **AS64+ Frame grabber** effect filter to your
  SM64 source in OBS, then tick **Use OBS Plugin** here. It copies frames before
  OBS applies resizing or overlays, so your scene layout never affects recognition.
  (The plugin isn't bundled in the AppImage; see the build note under
  [Install](#install).)
- V4L2 capture card (experimental): untick **Use OBS Plugin** and choose your
  `/dev/videoN` device to read the card directly. Caveats:
  - Only one program can open a V4L2 device at a time, so you can't share the card
    with OBS while using this mode.
  - Less tested than OBS capture. If you run into problems, please
    [open an issue](https://github.com/kindacompiles/AutoSplit64-Linux/issues).

Then click **Capture Screen** to preview a frame, **Auto Detect Region** (on a
bright frame, e.g. a star-select screen), nudge the region so it sits 1-2 px inside
the game image (never outside it), and click **Apply**.

### 3. Route

Right-click and open **Edit Route**. The fastest start is **File > Convert LSS** to
import the `.lss` you already use in LiveSplit; check each split afterward.

### 4. Start

Click Start in the main window to begin the run.

## Additional features

A few Linux-port conveniences, all in the right-click menu:

- Remember Window Position (Settings > General): when on (default), the app reopens
  where you last left it, falling back to the default spot if that monitor is gone.
- Pop Out LiveSplit View: opens a windowed OBS projector of your LiveSplit One
  source at a saved size and position, so you don't have to set it up by hand each
  session. Requires the OBS LiveSplit One timer method. The geometry is stored as
  `connection.obs_projector_geometry` in `~/.config/autosplit64/config.ini`.
- Show Split Debug Log: a live, colour-coded log of split-detection events (star
  counts, fades, resets, and so on) in its own window, so you can see what the
  recognition engine is reacting to. Handy when tuning a route or diagnosing a
  mis-split.
- Update check: on launch the app flags when a newer release is available; disable
  it with the `update_check` setting.

## Troubleshooting

<details>
<summary><b>Splitting misbehaving? Run through these.</b></summary>

- Recheck the capture region (Edit Coordinates): a region even 1 px outside the
  game area breaks recognition.
- Confirm the right route is loaded and its star and fade counts are correct.
- Use Generate Reset Templates (right-click menu) if reset detection is off.
- Disable SRL Mode if you want console-reset detection.
- Keep capture colours near default; very dull whites hurt star-select detection
  (bump brightness on unpowered splitters).
- Aim for a 4:3 capture aspect ratio.
- V4L2 capture black or no frames? A capture card often exposes several
  `/dev/videoN` nodes and usually only the first yields video, so try the next one
  (Refresh Devices in Edit Coordinates).
- `could not load the Qt platform plugin "xcb"` from the AppImage: see the
  troubleshooting notes in [`packaging/README.md`](packaging/README.md).
- Logs are written to `~/.local/share/autosplit64/autosplit64.log`.

</details>

## Building

- The app: from source (see [Install](#install)).
- The AppImage: [`packaging/README.md`](packaging/README.md).
- The OBS frame-grabber plugin: [`obs-plugin/linux/README.md`](obs-plugin/linux/README.md).

## Credits

- AutoSplit64+: [Davi Be](https://github.com/DaviBe92/AutoSplit64plus) (the fork this port is based on)
- AutoSplit64: [Synozure / Kainev](https://github.com/Kainev/AutoSplit64) (the original)
- Star Classifier: [Gerardo Cervantes](https://github.com/gerardocervantes8/Star-Classifier-For-Mario-64)
- The POSIX shared-memory capture approach follows the earlier Linux forks
  SmolAlli/AutoSplit64plusLinux and Poke711/AutoSplit64plusLinux.

The Linux port work in this repository was done with assistance from
[Claude Code](https://claude.com/claude-code) (Anthropic).

## License

GPLv3, see [`LICENSE`](LICENSE). This port inherits the upstream license.

# companion-module-fohmedia

Bitfocus Companion **4.3.2+ (API 2.0 / Node 22)** module for controlling **FOHMedia**.

## Quick Start

### 1. Automatic Build & Packaged Installation Locations
Building FOHMedia via CMake on **Linux, macOS, and Windows** automatically installs dependencies (when needed), compiles TypeScript, and packages `linuxfoh-fohmedia-<version>.tgz` into the build and OS installer outputs:
- **Windows:** `C:\Program Files\FOHMedia\companion\linuxfoh-fohmedia-1.2.1.tgz` (or `<build-dir>\companion\`)
- **macOS:** `Companion/linuxfoh-fohmedia-1.2.1.tgz` on `FOHMedia.dmg`, and inside `FOHMedia.app/Contents/Resources/companion/linuxfoh-fohmedia-1.2.1.tgz`
- **Linux:** `FOHMedia-Linux/companion/linuxfoh-fohmedia-1.2.1.tgz` (and `usr/share/fohmedia/companion/` or `<build-dir>/companion/`)

To build and package manually from this folder:
```bash
cd companion-module-fohmedia
npm install
npm run package
```
This compiles TypeScript, validates the Companion manifest, and creates `linuxfoh-fohmedia-1.2.1.tgz`.

### 2. Install into Bitfocus Companion (4.3.2+ / 5.x)
- **Option A — Import Module Package (Easiest):**
  1. In Companion's Web UI, go to **Modules**.
  2. Click the yellow **Import module package** button and select `linuxfoh-fohmedia-1.2.1.tgz` from your FOHMedia installation's `companion/` (or `Companion/`) folder.
- **Option B — Developer Modules Path (For live code iteration):**
  - Open the **Companion desktop launcher window** (the native tray/launcher window, not the Web UI), click the gear/settings icon, and set **Developer modules path** to the parent folder containing `companion-module-fohmedia/` (or pass `--extra-module-path` if running headless).

### 3. Add the FOHMedia Connection
In Companion's Web UI, go to **Connections → Add Connection**, search for **FOHMedia**, and configure:
- **FOHMedia Host / IP:** `127.0.0.1` (if running on the same machine) or FOHMedia's LAN IP.
- **Control Server Port:** `8091` (matches FOHMedia → Settings → Network & Cast → Remote Control / Companion Server).
- **Auth Token / PIN:** Leave blank unless you configured an Auth Token in FOHMedia.

### 3. Test Without Hardware (Stream Deck Emulator)
In Companion's Web UI, open **Emulator** (or add a virtual surface) and drag buttons from **Presets → FOHMedia → Compact 6-Key Pack (Stream Deck Mini)** or any of the other preset sections!

## Features Included
- **Slide & Section Navigation:** Next/Prev slide (with optional cross-deck stepping), Jump to Slide # / First / Last / Section / Blank, live active section badge color feedback.
- **Service & Deck Control:** Next/Prev/Select Deck, Switch Arrangement.
- **Per-Display Clear & Lock Controls:** Clear Foreground (text & slide image), Clear Background (image/video/color → black or transparent), Lock/Freeze Display (clocks & timers stay live), Blackout/Restore, Output State (`live` / `monitor_only` / `disabled`), Identify.
- **Presentation Live Control:** Start Live Output and **Press-Twice Stop Safety** (first press arms a 3-second confirmation window with red tally feedback; second press stops).
- **Timers & Clocks:** Start/Stop/Toggle/Reset individual or all timers, Countdown `+/-` adjustment, Target Time presets (`Next :00`, `Next :30`, `+5m`, `+10m`, `+15m`), and epoch-anchored local 1 Hz ticking variables.
- **Transitions & Backgrounds:** Set Transition Type, Duration, and Active Deck Background Media.

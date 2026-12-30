<p align="center">
  <img src="Media/logo0_192.png" alt="FOHMedia Logo" width="160">
</p>

<h1 align="center">FOHMedia</h1>

<p align="center">
  <strong>Broadcast-grade, open-source live presentation &amp; multi-display software for Front of House (FOH) production.</strong><br>
  Engineered natively in <strong>C++20</strong> and <strong>Qt 6 QML</strong> for <strong>Linux</strong>, <strong>macOS</strong>, and <strong>Windows</strong>.
</p>

<p align="center">
  <a href="https://linuxfoh.org/fohmedia.html"><strong>Website &amp; Showcase</strong></a> ·
  <a href="https://linuxfoh.org/fohmedia-features.html">Features &amp; Workflow</a> ·
  <a href="https://linuxfoh.org/fohmedia-displays.html">Displays &amp; Casting</a> ·
  <a href="https://linuxfoh.org/fohmedia-performance.html">Architecture &amp; Performance</a> ·
  <a href="https://groups.google.com/g/linux-foh">Mailing List</a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/License-GPLv3-42c2c2?style=flat-square" alt="License: GPLv3">
  <img src="https://img.shields.io/badge/Standard-C%2B%2B20-ff8c42?style=flat-square" alt="C++20">
  <img src="https://img.shields.io/badge/Framework-Qt%206.10%2B%20QML-00d4ff?style=flat-square" alt="Qt 6.10+ QML">
  <img src="https://img.shields.io/badge/Platforms-Linux%20%7C%20macOS%20%7C%20Windows-3fb950?style=flat-square" alt="Linux, macOS, Windows">
</p>

---

## Overview

**FOHMedia** is an open-source (GPLv3) live production presentation and media playback application built as part of the [**Linux FOH**](https://linuxfoh.org/) initiative. Designed for houses of worship, theaters, conferences, and live events, it delivers instant keyboard and **Bitfocus Companion / Stream Deck** slide control, custom stage confidence monitors, transparent OBS Studio compositing, 1-to-many 4K Chromecast casting, and LAN web/tablet displays—free from subscriptions, activation servers, and proprietary lock-in.

Unlike browser-wrapped (Electron) presentation tools or single-OS apps with sluggish secondary ports, FOHMedia compiles a **single unified C++20 + Qt 6 RHI codebase** directly to native machine code across **Linux, macOS, and Windows**—giving every operating system first-class GPU compositing, hardware video decoding, native font resolution, and local zero-chroma-key OBS output.

> 📸 **See full screenshots and interactive walkthroughs on the official site:** [linuxfoh.org/fohmedia.html](https://linuxfoh.org/fohmedia.html)

---

## Key Features

### Live Operator Workflow (`Services`, `Slide Decks`, `Layouts`, `Media`)
- **Keyboard-First Live Services Console:** Unified schedule sidebar, color-coded slide grid, quick-jump section pills, simultaneous live **Audience + Stage** monitor previews, per-display **Clear Foreground / Clear Background / Lock (Freeze)** controls, and safety confirmations before stopping live output or exiting.
- **Inline Arrangement Editor:** Reorder or repeat song sections (`Intro`, `Verse`, `Chorus`, `Bridge`, `Instrumental`, `Outro`, etc.) on the fly via click or drag-and-drop without duplicating lyric text.
- **4-Mode Production Timers:** Run unlimited simultaneous **Clock** (timezone & 12/24h aware), **Target Time** (with one-click `Next :00`, `Next :30`, `+5m`, `+10m`, `+15m` presets), **Countdown**, and **Stopwatch** timers routed straight into Stage layouts.
- **Syntax-Highlighted Lyrics & Media Decks:** Searchable library with `All / Lyrics / Media` filters, foreground image & video media slides, bracketed section syntax highlighting, 15 customizable section badge colors (plus custom section component names & colors synced across Stage Minimaps and Companion key tallies), per-deck layout & motion background bindings, and live Audience/Stage card previews.
- **Native ProPresenter 7 Import (`.pro`):** Built-in **Protocol Buffers** parser with custom RTF-to-plain-text decoding imports ProPresenter 7 presentations directly—preserving slide text, groups, and arrangements.
- **Interactive Stage & Audience Layout Editor:** Precision canvas (`720p`, `1080p`, `4K`, or custom ultra-wide LED wall ratios such as `1920×640` 3:1) with snap-to-grid, safe-area guides, layer z-order/locking, GPU **Drop Shadows**, layout-level **Allow/Ignore Deck Background Media** (keeping Stage & Backstage confidence layouts clean regardless of screen name), `Main Text`, `Next Text`, `Slide Image` (fit/fill/stretch, corner radius, borders), `Timers`, `Show Progress`, and a color-coded **Show Progress Minimap**.
- **Media Library & Live Asset Inspector:** Drag-and-drop still graphics and looping motion backgrounds with hover video previews, live timeline scrubber, resolution/aspect metadata, and FFmpeg hardware-accelerated playback.

### Multi-Display, OBS & Network Casting (`Displays`)
- **Physical & Ultra-Wide LED Outputs:** Independent logical screens (`Audience`, `Stage`, `Backstage`, `Overlay`, or custom) with native-first keystroke dispatch priority, opaque `XRGB8888` fullscreen surfaces for direct KMS hardware scanout on Wayland/X11, windowed 8-bit alpha overlays, and demand-driven hover cursor hiding.
- **Headless Virtual Display for OBS & Broadcast Keying (Full 8-Bit Premultiplied Alpha):** Render transparent lower-thirds and overlays offscreen at 60 FPS directly into OBS Studio on the same host—**no NDI overhead, no green-screen chroma-keying, no floating desktop windows**, with clean `RGBA(0,0,0,0)` 0-alpha output when blanked/disabled, consumer-gated `0 Hz` idle pacing when no receiver is connected, and `IVirtualFrameSink` (`RGBA8` / `BGRA8`) extensibility ready for **Blackmagic DeckLink SDI Fill + Key**:
  - **Linux:** Native **PipeWire** `Video/Source` (`FOHMedia - <ScreenName>`)
  - **macOS:** Native **Syphon** Metal server (`[FOHMedia] <ScreenName>` with *Allow Transparency*)
  - **Windows:** Native **Spout2** DXGI shared texture (zero external DLLs)
- **1-to-Many 4K Chromecast (`FOHMediaCast`):** Native TLS **Cast v2** client with automatic mDNS discovery (plus DHCP-swap UUID safety guards) and manual IP support for segmented VLANs. Renders opaque 4K graphics and looping motion backgrounds directly on the Chromecast / Google TV **4K hardware `<video>` underlay** via persistent **W3C MediaSource Extensions (MSE)** fragmented H.264 (`fMP4`), preserves 8-bit alpha on PNG overlays, and streams desktop `.ttf`/`.otf` fonts straight from the host OS. See [chromecast-receiver/README.md](chromecast-receiver/README.md) for receiver setup.
- **Built-In LAN Web & Tablet Mirroring:** Integrated HTTP + WebSocket server (default port `8090`) lets musicians, directors, or lobby mini-PCs open any live screen in a browser (`http://<host-ip>:8090/?screen=Stage`) with zero app installation, live client counts, and one-click `Identify` overlays.

### Bitfocus Companion, Stream Deck & Remote Control (`:8091`)
- **Official Bundled Companion Module ([`companion-module-fohmedia`](companion-module-fohmedia/README.md)):** Built for **Bitfocus Companion 4.3.2+ / 5.x** (Module API 2.0 / Node 22) to drive FOHMedia from an **Elgato Stream Deck**, X-keys, or any Companion surface. Automatically compiled and packaged as `linuxfoh-fohmedia-1.2.1.tgz` inside every Linux, macOS, and Windows build.
- **Tactile Live Control, Tally Feedbacks & Ready-Made Presets:** Includes preset packs from a **Compact 6-Key Pack (Stream Deck Mini)** up to 15-key and 32-key **Stream Deck XL** layouts—covering slide/section/deck/multi-show navigation with live active section badge colors, per-display **Clear Foreground / Clear Background / Lock (Freeze)**, Blackout/Restore All, **3-second Press-Twice Stop Safety**, epoch-anchored 1 Hz timer readouts & Target Time presets, transitions, and background media.
- **Built-In Remote Control Server (Default Port `8091`):** Dedicated WebSocket (`/ws`) and HTTP REST (`GET /api/v1/status`, `POST /api/v1/command`) control server running alongside the `:8090` display mirror server, hardened with localhost-first binding (`127.0.0.1`), optional LAN access (`0.0.0.0`), constant-time SHA-256 **Auth Token / PIN** verification, and cross-origin browser CSRF protection.

---

## Bitfocus Companion & Remote Control API

### 1. Setting Up Bitfocus Companion (4.3.2+ / 5.x)
Every CMake build and platform release automatically packages `linuxfoh-fohmedia-1.2.1.tgz` into the application output (`companion/` on Linux and Windows; `Companion/` on the macOS `.dmg` and `FOHMedia.app/Contents/Resources/companion/`):
1. **Enable in FOHMedia:** Open **Settings → Network & Cast → Remote Control / Companion Server** and verify **Enable Control Server** is active (default `127.0.0.1:8091`). If Companion runs on another machine on the network, enable **Allow LAN Connections** and set an **Auth Token / PIN**.
2. **Import Module Package:** In Companion's Web UI, open **Modules → Import module package** and select `linuxfoh-fohmedia-1.2.1.tgz` *(or point Companion's **Developer modules path** / `--extra-module-path` to the parent folder containing [`companion-module-fohmedia/`](companion-module-fohmedia/README.md) during development)*.
3. **Add Connection & Drag Presets:** Go to **Connections → Add Connection → FOHMedia**, enter the host IP, port `8091`, and optional Auth Token, then drag buttons from **Presets → FOHMedia** onto your Stream Deck or Companion Emulator:
   - *Compact 6-Key Pack (Stream Deck Mini)* · *Slide & Section Navigation* · *Multi-Show / Conference Services* · *Service & Deck Selection* · *Per-Display Controls (Clear FG / BG / Lock)* · *Presentation Live Control (Press-Twice Stop)* · *Timers & Clocks* · *Transitions & Backgrounds*

### 2. WebSocket & HTTP REST Control Server (`:8091`)
Custom booth automation, show-control scripts, and hardware controllers can talk directly to `ControlServer`:
- **WebSocket (`ws://<host>:8091/ws`):** Sends an immediate `state.full` snapshot upon connection/authentication, pushes coalesced `state.presentation`, `state.show`, `state.slide`, `state.displays`, `state.timers`, `state.transition`, and `state.media` events, and executes JSON commands (`{"id": "1", "cmd": "slide.next", "params": {"crossDeck": true}}`).
- **HTTP REST (`http://<host>:8091`):**
  - `GET /api/v1/status` — Returns the full JSON state snapshot (`{"ok": true, "data": {...}}`).
  - `POST /api/v1/command` — Dispatches any control command with JSON body `{"cmd": "<command>", "params": {...}}`.
- **Authentication:** When an Auth Token / PIN is configured, pass `Authorization: Bearer <token>` or `X-Auth-Token: <token>` on HTTP/WebSocket upgrade requests (or send `{"type": "auth", "token": "<token>"}` as the first WebSocket message).

| Namespace | Commands |
| :--- | :--- |
| **State & Live** | `state.get`, `presentation.start`, `presentation.stop` *(3 s press-twice arming unless `"confirm": true`)*, `presentation.toggle` |
| **Slides** | `slide.next`, `slide.previous` *(optional `"crossDeck": true`)*, `slide.jump` (`index` / `"first"` / `"last"`), `slide.jumpSection`, `slide.jumpBlank` |
| **Decks & Shows** | `deck.next`, `deck.previous`, `deck.select`, `deck.setArrangement`, `show.next`, `show.previous`, `show.select`, `show.load`, `show.unload` |
| **Displays** | `display.setClearForeground`, `display.toggleClearForeground`, `display.setClearBackground`, `display.toggleClearBackground`, `display.setLocked`, `display.toggleLocked`, `display.blackout`, `display.restore`, `display.setOutputState` (`live` / `monitor_only` / `disabled`), `display.identify` |
| **Timers** | `timer.start`, `timer.stop`, `timer.toggle`, `timer.reset`, `timer.startAll`, `timer.stopAll`, `timer.resetAll`, `timer.adjust`, `timer.setDuration`, `timer.setTargetTime`, `timer.setTargetPreset` (`next_hour`, `next_half`, `+5m`, `+10m`, `+15m`) |
| **Transitions & BG** | `transition.setType` (`Cut` / `Dissolve` / `Fade` / `Slide`), `transition.setDuration`, `background.set`, `background.clear` |

```bash
# Advance to the next slide via HTTP REST (add -H "Authorization: Bearer <token>" if Auth Token is set)
curl -sS -X POST http://127.0.0.1:8091/api/v1/command \
  -H "Content-Type: application/json" \
  -d '{"cmd":"slide.next","params":{"crossDeck":true}}'
```

---

## Architecture & Render Pipeline

FOHMedia follows a strict **C++20 / Qt 6 QML MVVM** architecture (`AppContext`, `ShowViewModel`, `SlideDeckViewModel`, `ArrangementViewModel`, `LyricsEditorViewModel`, `LayoutEditorViewModel`, `MediaViewModel`, `DisplayEngine`, `ControlServer`). Heavy I/O, Protobuf parsing, media decoding, image preloading, and network serialization remain in native C++ off the UI thread while Qt Quick QML drives GPU-composited views on **Qt's Rendering Hardware Interface (RHI)**.

### Multi-Destination Output Routing

```mermaid
flowchart LR
    Ctrl("<b>ControlServer (:8091)</b><br/>Bitfocus Companion · WS / REST<br/><i>Slides · Clear/Lock · Timers · Auth</i>") --> Engine("<b>FOHMedia Engine</b><br/>C++20 · Qt 6 RHI · DisplayEngine<br/><i>Audience · Stage · Overlay · Custom</i>")

    Engine --> Phys("<b>Physical Monitor / Ultra-Wide LED Wall</b><br/>QQuickView · Direct KMS Scanout (XRGB8888) or Alpha Window<br/>720p / 1080p / 4K / Custom 1920x640")
    Engine --> OBS("<b>OBS Studio — Headless 8-Bit Alpha (Consumer-Gated 60 FPS)</b><br/>PipeWire (Linux) · Syphon Metal (macOS) · Spout2 D3D11 (Windows)<br/>IVirtualFrameSink (RGBA8 / BGRA8) ready for Blackmagic SDI Fill+Key")
    Engine --> Cast("<b>1-to-Many 4K Chromecast TVs (FOHMediaCast)</b><br/>Native TLS Cast v2 · 4K MSE fMP4 Hardware Underlay<br/>42 KiB Streamed Slices · chunk_ack Flow Control · OS Fonts")
    Engine --> Web("<b>LAN Web & Tablet Mirrors (Zero App Install)</b><br/>Built-in HTTP Range + WebSocket (:8090)<br/>Simultaneous Multi-Transport Mirroring · Identify")

    classDef teal fill:#112329,stroke:#2dd4bf,stroke-width:2px,color:#e6fffa
    classDef orange fill:#261a12,stroke:#fb923c,stroke-width:2px,color:#fff7ed
    classDef blue fill:#0e1f2e,stroke:#00c8ff,stroke-width:2px,color:#e0f7ff
    classDef green fill:#112419,stroke:#4ade80,stroke-width:2px,color:#ecfdf5

    class Engine,Phys teal
    class Ctrl,OBS orange
    class Cast blue
    class Web green

    linkStyle 0 stroke:#fb923c,stroke-width:2px
    linkStyle 1 stroke:#2dd4bf,stroke-width:2px
    linkStyle 2 stroke:#fb923c,stroke-width:2px
    linkStyle 3 stroke:#00c8ff,stroke-width:2px
    linkStyle 4 stroke:#4ade80,stroke-width:2px
```

### Synchronous Keystroke-to-Frame & Zero-Duplicate State Pipeline

```mermaid
flowchart LR
    Input("<b>KEYBOARD INPUT · ShortcutManager</b><br/>Keystroke Coalescing<br/>Text-Focus Yield") --> Core("<b>C++20 ORCHESTRATOR · DisplayEngine</b><br/>Native/OBS Priority First<br/>Qt::DirectConnection checkTransition")
    Ctrl("<b>REMOTE CONTROL · ControlServer (:8091)</b><br/>Bitfocus Companion WebSocket<br/>&amp; HTTP REST API") --> Core

    Core --> RHI("<b>GPU RENDER TRACK (QRhi)</b><br/>cross_dissolve · rounded_clip · drop_shadow (.qsb)<br/>256 MiB RHI-Normalized Cache · Dual-Slot HW Video")
    RHI --> Sinks("<b>LOCAL / ZERO-COPY SINKS</b><br/>QQuickView (Physical / LED)<br/>Metal Syphon · D3D11 Spout2 · PipeWire MemFd")

    Core --> Proto("<b>STATE FAN-OUT TRACK</b><br/>StageProtocol: 1x Compact UTF-8 JSON<br/>3-Sample Min-RTT Sync · Coalesced Control Events")
    Proto --> Net("<b>NETWORK CLIENTS</b><br/>CastV2Client TLS (42 KiB Streamed + chunk_ack)<br/>LAN WebSocket (:8090) · Companion WS/REST (:8091)")

    classDef orange fill:#261a12,stroke:#fb923c,stroke-width:2px,color:#fff7ed
    classDef teal fill:#112329,stroke:#2dd4bf,stroke-width:2px,color:#e6fffa
    classDef blue fill:#0e1f2e,stroke:#00c8ff,stroke-width:2px,color:#e0f7ff
    classDef sinkLocal fill:#161922,stroke:#64748b,stroke-width:2px,color:#f1f5f9
    classDef sinkNet fill:#112419,stroke:#4ade80,stroke-width:2px,color:#ecfdf5

    class Input,Ctrl orange
    class Core,RHI teal
    class Proto blue
    class Sinks sinkLocal
    class Net sinkNet

    linkStyle 0 stroke:#fb923c,stroke-width:2px
    linkStyle 1 stroke:#fb923c,stroke-width:2px
    linkStyle 2 stroke:#2dd4bf,stroke-width:2px
    linkStyle 3 stroke:#2dd4bf,stroke-width:2px
    linkStyle 4 stroke:#00c8ff,stroke-width:2px
    linkStyle 5 stroke:#00c8ff,stroke-width:2px
```

### Core Engineering Highlights
- **Build-Time Compiled GLSL Shaders (`.qsb`):** Vulkan-style GLSL `#version 440` shaders compile via `qt6_add_shaders` into Metal, HLSL/D3D11, and OpenGL/Vulkan bytecode:
  - [`shaders/cross_dissolve.frag`](shaders/cross_dissolve.frag): Single-pass, two-sampler premultiplied-alpha GPU `mix(outColor, inColor, progress)` cross-dissolve driven by Qt Quick's render-thread `UniformAnimator` (0% midpoint brightness dip, zero main-thread jank).
  - [`shaders/rounded_clip.frag`](shaders/rounded_clip.frag): Analytical Signed Distance Field (SDF) fragment shader using `fwidth(dist)` for crisp anti-aliased rounded corners on slide images, video frames, and live monitors.
  - [`shaders/drop_shadow_h.frag`](shaders/drop_shadow_h.frag) & [`shaders/drop_shadow.frag`](shaders/drop_shadow.frag): 2-pass separable 7-tap bilinear Gaussian drop shadow cached in a downsampled `QSGLayer` FBO (costing a single textured-quad blit per frame over 60 FPS video), with automatic `< 0.85 px` sub-pixel vector fallback that eliminates ~75 offscreen FBO allocations across UI slide-card grids.
- **Native-First Frame Priority & Pre-Decoded GPU Transitions (`DisplayEngine`, `LiveOutputWindow.qml`):** Dispatches physical `QQuickView` and OBS `VirtualDisplayOutput` frames *before* network casting on every operator keystroke or Companion command, defers cross-Show Cast lookahead scanning onto a coalesced 15 ms timer, and pre-decodes incoming foreground media on an inactive ping-pong buffer across `Cut`, `Dissolve`, `Fade`, and `Slide` transitions alongside dual-slot latched-geometry background video decoders.
- **Zero-Duplicate State Fan-Out (`StageProtocol`):** Serializes each layout or slide update to compact UTF-8 JSON **once** and fans out the exact same byte buffer to all connected LAN WebSocket clients and Chromecast receivers.
- **3-Sample Min-RTT Clock Sync & Zero-Chatter Timers (`StageProtocol::ClockSyncTracker`, `TimerManager`):** Aligns remote displays via a shared 3-sample minimum-RTT NTP-lite handshake and broadcasts epoch anchors only on state transitions (`start`, `stop`, `reset`, `edit`)—never spamming 1 Hz network packets—while receiver JS timer loops sleep completely (`0 Hz`) on layouts without active timers.
- **256 MiB RHI-Normalized Async LRU Cache (`MediaImageProvider`):** Uses `ForceAsynchronousImageLoading`, EXIF auto-transform, quantized decode dimensions, and worker-thread normalization into `QRhi`'s native 32-bit `RGBA8888_Premultiplied` / `RGBX8888` pixel layout so `QSGRenderThread` uploads textures via direct `memcpy` with zero per-pixel swizzle or premultiply stalls.
- **4K MSE Hardware Underlay & Zero-RAM-Spike Cast Streaming (`ChromecastDisplayOutput`, `StageProtocol`, `receiver.js`):** Encodes opaque stills onto uniform-canvas 18-frame zero-B-frame BT.709 H.264 `fMP4` segments (`FOHRECT1` content-rect metadata) and splices looping H.264 videos onto one persistent `MediaSource` `<video>` locked to Chromecast / Google TV's 4K hardware underlay. Streams multi-megabyte videos directly from disk in `42 KiB` on-demand slices (`PreparedCastMedia`, `< 128 KiB` host RAM spike even for 48 MiB 4K videos) on an isolated low-priority worker pool with `chunk_ack` credit-window flow control, ISO-BMFF `avcC` 8-bit Level `<= 5.2` validation, latest-wins preemption, and single-copy receiver MSE/Blob memory management.
- **Remote Control Server & Coalesced Event Fan-Out (`ControlServer`):** Exposes real-time WebSocket (`/ws`) and HTTP REST (`GET /api/v1/status`, `POST /api/v1/command`) control on port `8091` for up to 32 concurrent clients with coalesced dirty-bit event broadcasting (`DirtyPresentation`, `DirtyShow`, `DirtySlide`, `DirtyDisplays`, `DirtyTimers`, `DirtyTransition`, `DirtyMedia`). Hardened with localhost-first binding (optional LAN `0.0.0.0`), constant-time SHA-256 Auth Token verification with live session eviction on token rotation, cross-origin browser CSRF protection, a `3000 ms` press-twice stop-arming state machine, and bounded `1 MiB` client write buffers.
- **Practice & Pipeline Latency Simulation:** Audience-only output delay slider in **Settings → Playback & Performance** lets operators rehearse with downstream LED wall processor or hardware video switcher delay while keeping Stage monitors instantaneous.

---

## Cross-Platform Performance Polish

Every supported OS gets dedicated native backends rather than lowest-common-denominator fallbacks:

| Subsystem | Linux (Ubuntu / Wayland & X11) | macOS (Apple Silicon & Intel) | Windows 11 / 10 (x64) |
| :--- | :--- | :--- | :--- |
| **Qt 6 RHI GPU Backend** | OpenGL / Vulkan (`QRhi`) | Native **Metal** (`QRhi::Metal`) | Native **Direct3D 11** (`QRhi::D3D11`) |
| **Virtual Display (OBS)** | Native **PipeWire** `pw_stream` (`Video/Source`, dedicated 60 Hz `pw_thread_loop`) | Native **Syphon** (`SyphonMetalServer` + `IOSurface`, compiled inline) | Native **Spout2** (DXGI shared handle + 280-byte shared memory, zero external DLLs) |
| **GPU-to-OBS Memory Path** | Native `SPA_VIDEO_FORMAT_RGBA` (zero channel swizzle), GPU vertical mirror (`setMirrorVertically`), pooled zero-malloc `QRhiReadbackResult` buffers, consumer-gated `0 Hz` idle when OBS is disconnected, triple-buffered `MemFd` with `writtenGeneration` skip-copy on static slides | **True Zero-Copy GPU** (`requiresCpuReadback() == false`) — publishes Qt's `id<MTLTexture>` directly on the Metal command queue, with 250 ms `hasClients` consumer-edge gating (`0 Hz` offscreen RHI when idle) | **True Zero-Copy GPU-to-GPU** (`requiresCpuReadback() == false`) — `ID3D11DeviceContext::CopyResource` directly from Qt's `QRhiTexture`, with non-blocking `2 ms` steady-state mutex lock cap |
| **Hardware Video Decode & Cast Transcode** | Auto-configured `vaapi,cuda,drm,vulkan` decode (~0.4% CPU @ 1080p60 on Intel Arc `iHD`); `h264_vaapi` & `h264_nvenc` GPU Cast MP4 transcoding (2-thread bounded `libx264` fallback) | Native **VideoToolbox** decode + `h264_videotoolbox` / `/usr/bin/avconvert` hardware Cast MP4 transcoding (2-thread bounded `libx264` fallback) | Native **DXVA2 / D3D11VA** decode (with VM/driver fallback toggle) + `h264_nvenc` / `h264_qsv` / `h264_amf` GPU Cast MP4 transcoding (2-thread bounded `libx264` fallback) |
| **Native Font Resolver** | **Fontconfig** (`FcFontMatch`) | **CoreText** (`CTFontDescriptor` + `kCTFontURLAttribute`) | **DirectWrite** (`IDWriteLocalFontFileLoader`) |
| **OS-Specific Live Polish** | Opaque `XRGB8888` fullscreen surfaces for direct Wayland/X11 KMS scanout; demand-driven hover cursor watchdog; PipeWire 1.4+ & Ubuntu 24.04/26.04 compatibility; GBM/DRM render-node support | `NSProcessInfo` **App Nap & timer-coalescing prevention** (`NSActivityLatencyCritical`) while backgrounded; native quit interception during live output; tuned macOS typography | Hardened multi-file DirectWrite face handling; self-contained Spout2 mutex & registry `MaxSenders` support; automatic WARP / software-video safety guards |
| **Native Packaging & Companion** | Standalone `.tar.gz` (`create_tar_gz` via `linuxdeployqt` + `.desktop`) with bundled `companion/linuxfoh-fohmedia-1.2.1.tgz` | `.app` bundle & drag-and-drop `.dmg` (`create_dmg` via `macdeployqt`) with bundled `Companion/linuxfoh-fohmedia-1.2.1.tgz` | `.exe` installer (`create_installer` via CPack **NSIS** + `windeployqt`) with bundled `companion\linuxfoh-fohmedia-1.2.1.tgz` |

---

## Getting Started (Build From Source)

To build FOHMedia from source, install the core build tools and dependencies for your operating system.

### Core Dependencies
- **C++20 Compiler** (GCC, Clang, or MSVC 2022)
- **CMake** (3.21 or newer) & **Ninja**
- **Qt 6** (6.10 or newer — Widgets, Qml, Quick, Multimedia, QuickControls2, Network, ShaderTools)
- **Protocol Buffers (Protobuf)**
- **FFmpeg**
- **Node.js** (22 or newer, with `npm` — compiles and packages the bundled `companion-module-fohmedia` `.tgz` archive during build)

---

### 🐧 Linux (Ubuntu/Debian)

**1. Install Build Tools & Dependencies**
```bash
sudo apt update
sudo apt install build-essential cmake ninja-build pkg-config
sudo apt install qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-multimedia-dev qt6-shadertools-dev
sudo apt install libprotobuf-dev protobuf-compiler
sudo apt install libpipewire-0.3-dev libdrm-dev libgbm-dev libfontconfig-dev
sudo apt install libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libavdevice-dev
```
*(Ensure **Node.js 22+** and `npm` are also installed via `nvm`, `fnm`, or NodeSource so CMake can package the Companion module.)*

**2. Build the Project**
```bash
mkdir build && cd build
cmake -G Ninja -B . -S ..
cmake --build .
```

---

### 🍎 macOS

**1. Install Build Tools & Dependencies via Homebrew**  
Install the Xcode Command Line Tools and [Homebrew](https://brew.sh/):
```bash
xcode-select --install
brew install cmake ninja pkg-config
brew install qt@6 protobuf ffmpeg node
```

**2. Build the Project** *(Syphon Metal server compiles inline with zero external frameworks)*
```bash
mkdir build && cd build
cmake -G Ninja -B . -S ..
cmake --build .
```

---

### 🪟 Windows

**1. Install Build Tools & Node.js 22+**
- Install [Visual Studio 2022](https://visualstudio.microsoft.com/vs/community/) with the **"Desktop development with C++"** workload (including CMake and Ninja), or install CMake and Ninja standalone and run from a Developer Command Prompt.
- Install **Node.js 22+ LTS** (`winget install OpenJS.NodeJS.LTS`) so CMake can package the bundled Companion module.

**2. Install Qt 6**
- Download the [Qt Online Installer](https://www.qt.io/download) and install **Qt 6.10.x MSVC 2022 64-bit** *(default path: `C:\Qt\6.10.3\msvc2022_64`)*.

**3. Install Protobuf & FFmpeg (via vcpkg)**
```cmd
git clone https://github.com/Microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
.\vcpkg install protobuf:x64-windows ffmpeg:x64-windows
```

**4. Build the Project** *(adjust paths to match your vcpkg and Qt installations)*
```cmd
mkdir build
cd build
cmake -G Ninja -B . -S .. -DCMAKE_TOOLCHAIN_FILE="C:\path\to\vcpkg\scripts\buildsystems\vcpkg.cmake" -DCMAKE_PREFIX_PATH="C:\Qt\6.10.3\msvc2022_64"
cmake --build .
```

---

### Running Tests & Packaging Targets
- **Run Unit & GUI Tests:**
  ```bash
  ctest --test-dir build --output-on-failure
  ```
- **Platform Packaging Targets:**
  - Linux: `cmake --build build --target create_tar_gz`
  - macOS: `cmake --build build --target create_dmg`
  - Windows: `cmake --build build --target create_installer`

---

## Links & Community

- **Official Website:** [https://linuxfoh.org/fohmedia.html](https://linuxfoh.org/fohmedia.html)
- **Linux FOH Project Hub:** [https://linuxfoh.org/](https://linuxfoh.org/)
- **Mailing List & Updates:** [https://groups.google.com/g/linux-foh](https://groups.google.com/g/linux-foh)
- **Bitfocus Companion Module Setup:** [`companion-module-fohmedia/README.md`](companion-module-fohmedia/README.md)
- **Chromecast Custom Receiver Setup:** [`chromecast-receiver/README.md`](chromecast-receiver/README.md)

---

## License

FOHMedia is licensed under the [GNU General Public License v3.0 (GPLv3)](LICENSE.txt).

This project also relies on open-source libraries including Qt 6, Protocol Buffers, FFmpeg, PipeWire, and the BSD-licensed Syphon Metal framework (macOS), which are distributed under their respective licenses. See [`LICENSE.txt`](LICENSE.txt) for full details.

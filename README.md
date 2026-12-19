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

**FOHMedia** is an open-source (GPLv3) live production presentation and media playback application built as part of the [**Linux FOH**](https://linuxfoh.org/) initiative. Designed for houses of worship, theaters, conferences, and live events, it delivers instant keyboard-driven slide control, custom stage confidence monitors, transparent OBS Studio compositing, 1-to-many Chromecast casting, and LAN web/tablet displays—free from subscriptions, activation servers, and proprietary lock-in.

Unlike browser-wrapped (Electron) presentation tools or single-OS apps with sluggish secondary ports, FOHMedia compiles a **single unified C++20 + Qt 6 RHI codebase** directly to native machine code across **Linux, macOS, and Windows**—giving every operating system first-class GPU compositing, hardware video decoding, native font resolution, and local zero-chroma-key OBS output.

> 📸 **See full screenshots and interactive walkthroughs on the official site:** [linuxfoh.org/fohmedia.html](https://linuxfoh.org/fohmedia.html)

---

## Key Features

### Live Operator Workflow (`Services`, `Slide Decks`, `Layouts`, `Media`)
- **Keyboard-First Live Services Console:** Unified schedule sidebar, color-coded slide grid, quick-jump section pills, simultaneous live **Audience + Stage** monitor previews, and safety confirmations before stopping live output or exiting.
- **Inline Arrangement Editor:** Reorder or repeat song sections (`Intro`, `Verse`, `Chorus`, `Bridge`, `Instrumental`, `Outro`, etc.) on the fly via click or drag-and-drop without duplicating lyric text.
- **4-Mode Production Timers:** Run unlimited simultaneous **Clock** (timezone & 12/24h aware), **Target Time** (with one-click `Next :00`, `Next :30`, `+5m`, `+10m`, `+15m` presets), **Countdown**, and **Stopwatch** timers routed straight into Stage layouts.
- **Syntax-Highlighted Lyrics & Image Decks:** Searchable library with `All / Lyrics / Images` filters, bracketed section syntax highlighting, 15 customizable section badge colors, per-deck layout & motion background bindings, and live Audience/Stage card previews.
- **Native ProPresenter 7 Import (`.pro`):** Built-in **Protocol Buffers** parser with custom RTF-to-plain-text decoding imports ProPresenter 7 presentations directly—preserving slide text, groups, and arrangements.
- **Interactive Stage & Audience Layout Editor:** Precision canvas (`720p`, `1080p`, `4K`, or custom ultra-wide LED wall ratios such as `1920×640` 3:1) with snap-to-grid, safe-area guides, layer z-order/locking, `Main Text`, `Next Text`, `Slide Image` (fit/fill/stretch, corner radius, borders), `Timers`, `Show Progress`, and a color-coded **Show Progress Minimap**.
- **Media Library & Live Asset Inspector:** Drag-and-drop still graphics and looping motion backgrounds with hover video previews, live timeline scrubber, resolution/aspect metadata, and FFmpeg hardware-accelerated playback.

### Multi-Display, OBS & Network Casting (`Displays`)
- **Physical & Ultra-Wide LED Outputs:** Independent logical screens (`Audience`, `Stage`, `Overlay`, or custom) with per-screen Live / Monitor-Only / Disabled states, fullscreen or windowed routing, and Wayland-safe hover-only cursor hiding.
- **Headless Virtual Display for OBS (Full 8-Bit Alpha):** Render transparent lower-thirds and overlays offscreen at 60 FPS directly into OBS Studio on the same host—**no NDI overhead, no green-screen chroma-keying, no floating desktop windows**:
  - **Linux:** Native **PipeWire** `Video/Source` (`FOHMedia - <ScreenName>`)
  - **macOS:** Native **Syphon** Metal server (`[FOHMedia] <ScreenName>` with *Allow Transparency*)
  - **Windows:** Native **Spout2** DXGI shared texture (zero external DLLs)
- **1-to-Many Chromecast (`FOHMediaCast`):** Native TLS **Cast v2** client with automatic mDNS discovery and manual IP support for segmented VLANs. Automatically resolves desktop `.ttf`/`.otf` font files from the host OS and streams them to connected TVs so remote displays match your exact layout typography. See [chromecast-receiver/README.md](chromecast-receiver/README.md) for receiver setup.
- **Built-In LAN Web & Tablet Mirroring:** Integrated HTTP + WebSocket server (default port `8090`) lets musicians, directors, or lobby mini-PCs open any live screen in a browser (`http://<host-ip>:8090/?screen=Stage`) with zero app installation, live client counts, and one-click `Identify` overlays.

---

## Architecture & Render Pipeline

FOHMedia follows a strict **C++20 / Qt 6 QML MVVM** architecture (`AppContext`, `ShowViewModel`, `SlideDeckViewModel`, `ArrangementViewModel`, `LyricsEditorViewModel`, `LayoutEditorViewModel`, `MediaViewModel`, `DisplayEngine`). Heavy I/O, Protobuf parsing, media decoding, image preloading, and network serialization remain in native C++ off the UI thread while Qt Quick QML drives GPU-composited views on **Qt's Rendering Hardware Interface (RHI)**.

### Multi-Destination Output Routing

```mermaid
flowchart LR
    Engine("<b>FOHMedia Engine</b><br/>C++20 · Qt 6 RHI · DisplayEngine<br/><i>Audience · Stage · Overlay · Custom</i>")

    Engine --> Phys("<b>Physical Monitor / Ultra-Wide LED Wall</b><br/>QQuickView · Borderless Fullscreen or Window<br/>720p / 1080p / 4K / Custom 1920x640")
    Engine --> OBS("<b>OBS Studio — Headless 8-Bit RGBA (60 FPS)</b><br/>PipeWire (Linux) · Syphon Metal (macOS) · Spout2 D3D11 (Windows)<br/>IVirtualFrameSink ready for future SDI Fill+Key")
    Engine --> Cast("<b>1-to-Many Chromecast TVs (FOHMediaCast)</b><br/>Native TLS Cast v2 · mDNS + Manual IP<br/>Paced 20ms Chunking · Native OS Font Streaming")
    Engine --> Web("<b>LAN Web & Tablet Mirrors (Zero App Install)</b><br/>Built-in HTTP + WebSocket (:8090)<br/>Simultaneous Multi-Transport Mirroring · Identify")

    classDef teal fill:#112329,stroke:#2dd4bf,stroke-width:2px,color:#e6fffa
    classDef orange fill:#261a12,stroke:#fb923c,stroke-width:2px,color:#fff7ed
    classDef blue fill:#0e1f2e,stroke:#00c8ff,stroke-width:2px,color:#e0f7ff
    classDef green fill:#112419,stroke:#4ade80,stroke-width:2px,color:#ecfdf5

    class Engine,Phys teal
    class OBS orange
    class Cast blue
    class Web green

    linkStyle 0 stroke:#2dd4bf,stroke-width:2px
    linkStyle 1 stroke:#fb923c,stroke-width:2px
    linkStyle 2 stroke:#00c8ff,stroke-width:2px
    linkStyle 3 stroke:#4ade80,stroke-width:2px
```

### Synchronous Keystroke-to-Frame & Zero-Duplicate State Pipeline

```mermaid
flowchart LR
    Input("<b>INPUT · ShortcutManager</b><br/>Keystroke Coalescing<br/>Text-Focus Yield") --> Core("<b>C++20 ORCHESTRATOR · DisplayEngine</b><br/>Qt::DirectConnection<br/>Synchronous checkTransition")

    Core --> RHI("<b>GPU RENDER TRACK (QRhi)</b><br/>cross_dissolve.frag (.qsb) · rounded_clip.frag (SDF)<br/>256 MiB Async LRU Cache · FFmpeg HW Decode")
    RHI --> Sinks("<b>LOCAL / ZERO-COPY SINKS</b><br/>QQuickView (Physical / LED)<br/>Metal Syphon · D3D11 Spout2 · PipeWire MemFd")

    Core --> Proto("<b>STATE FAN-OUT TRACK</b><br/>StageProtocol: 1x Compact UTF-8 JSON<br/>TimerManager: Epoch Anchors, Zero 1Hz Chatter")
    Proto --> Net("<b>NETWORK CLIENTS</b><br/>CastV2Client TLS (20ms Paced + Preemption)<br/>LAN WebSocket (:8090) · Native OS Fonts")

    classDef orange fill:#261a12,stroke:#fb923c,stroke-width:2px,color:#fff7ed
    classDef teal fill:#112329,stroke:#2dd4bf,stroke-width:2px,color:#e6fffa
    classDef blue fill:#0e1f2e,stroke:#00c8ff,stroke-width:2px,color:#e0f7ff
    classDef sinkLocal fill:#161922,stroke:#64748b,stroke-width:2px,color:#f1f5f9
    classDef sinkNet fill:#112419,stroke:#4ade80,stroke-width:2px,color:#ecfdf5

    class Input orange
    class Core,RHI teal
    class Proto blue
    class Sinks sinkLocal
    class Net sinkNet

    linkStyle 0 stroke:#fb923c,stroke-width:2px
    linkStyle 1 stroke:#2dd4bf,stroke-width:2px
    linkStyle 2 stroke:#2dd4bf,stroke-width:2px
    linkStyle 3 stroke:#00c8ff,stroke-width:2px
    linkStyle 4 stroke:#00c8ff,stroke-width:2px
```

### Core Engineering Highlights
- **Build-Time Compiled GLSL Shaders (`.qsb`):** Vulkan-style GLSL `#version 440` shaders compile via `qt6_add_shaders` into Metal, HLSL/D3D11, and OpenGL/Vulkan bytecode:
  - [`shaders/cross_dissolve.frag`](shaders/cross_dissolve.frag): Single-pass, two-sampler GPU `mix(outColor, inColor, progress)` cross-dissolve driven by Qt Quick's render-thread `Animator` (no dual-opacity brightness dip, zero main-thread jank).
  - [`shaders/rounded_clip.frag`](shaders/rounded_clip.frag): Analytical Signed Distance Field (SDF) fragment shader using `fwidth(dist)` for crisp anti-aliased rounded corners on slide images and live monitors.
- **Zero-Duplicate State Fan-Out (`StageProtocol`):** Serializes each layout or slide update to compact UTF-8 JSON **once** and fans out the exact same byte buffer to all connected LAN WebSocket clients and Chromecast receivers.
- **Epoch-Anchored Zero-Chatter Timers (`TimerManager`):** Broadcasts exact epoch anchors only on state transitions (`start`, `stop`, `reset`, `edit`)—never spamming 1 Hz network packets—allowing remote receivers to tick locally while the internal timer sleeps completely when idle.
- **256 MiB Async LRU Cache & Preloader (`MediaImageProvider`):** Uses `ForceAsynchronousImageLoading`, EXIF auto-transform, automatic `1920×1080` preload capping, and a 2-thread `QThreadPool` background preloader so high-resolution image decks advance instantaneously.
- **Paced Cast v2 Delivery with Preemption (`ChromecastDisplayOutput`):** Sends `<2 KB` layout instructions immediately, paces custom font and slide-image uploads on a 20 ms timer (~2 MB/s), and preempts queued chunks from superseded slides during rapid navigation.
- **Practice & Pipeline Latency Simulation:** Audience-only output delay slider in **Settings → Playback & Performance** lets operators rehearse with downstream LED wall processor or hardware video switcher delay while keeping Stage monitors instantaneous.

---

## Cross-Platform Performance Polish

Every supported OS gets dedicated native backends rather than lowest-common-denominator fallbacks:

| Subsystem | Linux (Ubuntu / Wayland & X11) | macOS (Apple Silicon & Intel) | Windows 11 / 10 (x64) |
| :--- | :--- | :--- | :--- |
| **Qt 6 RHI GPU Backend** | OpenGL / Vulkan (`QRhi`) | Native **Metal** (`QRhi::Metal`) | Native **Direct3D 11** (`QRhi::D3D11`) |
| **Virtual Display (OBS)** | Native **PipeWire** `pw_stream` (`Video/Source`, dedicated 60 Hz `pw_thread_loop`) | Native **Syphon** (`SyphonMetalServer` + `IOSurface`, compiled inline) | Native **Spout2** (DXGI shared handle + 280-byte shared memory, zero external DLLs) |
| **GPU-to-OBS Memory Path** | Native `SPA_VIDEO_FORMAT_RGBA` (zero channel swizzle), GPU vertical mirror (`setMirrorVertically`), triple-buffered `MemFd` with `writtenGeneration` skip-copy on static slides | **True Zero-Copy GPU** (`requiresCpuReadback() == false`) — publishes Qt's `id<MTLTexture>` directly on the Metal command queue | **True Zero-Copy GPU-to-GPU** (`requiresCpuReadback() == false`) — `ID3D11DeviceContext::CopyResource` directly from Qt's `QRhiTexture` |
| **Hardware Video Decode** | Auto-configured `vaapi,cuda,drm,vulkan` (skips legacy VDPAU probing; ~0.4% CPU @ 1080p60 on Intel Arc `iHD`) | Native **VideoToolbox** via Qt Multimedia / FFmpeg | Native **DXVA2 / D3D11VA** + UI toggle for software fallback on VMs / older GPUs |
| **Native Font Resolver** | **Fontconfig** (`FcFontMatch`) | **CoreText** (`CTFontDescriptor` + `kCTFontURLAttribute`) | **DirectWrite** (`IDWriteLocalFontFileLoader`) |
| **OS-Specific Live Polish** | Wayland-safe hover-based cursor hiding; PipeWire 1.4+ & Ubuntu 24.04/26.04 compatibility; GBM/DRM render-node support | `NSProcessInfo` **App Nap & timer-coalescing prevention** (`NSActivityLatencyCritical`) while backgrounded; inline Metal shader fallback; tuned macOS typography | Hardened multi-file DirectWrite face handling; self-contained Spout2 mutex & registry `MaxSenders` support |
| **Native Packaging** | Standalone `.tar.gz` (`create_tar_gz` via `linuxdeployqt` + `.desktop`) | `.app` bundle & drag-and-drop `.dmg` (`create_dmg` via `macdeployqt`) | `.exe` installer (`create_installer` via CPack **NSIS** + `windeployqt`) |

---

## Getting Started (Build From Source)

To build FOHMedia from source, install the core build tools and dependencies for your operating system.

### Core Dependencies
- **C++20 Compiler** (GCC, Clang, or MSVC 2022)
- **CMake** (3.21 or newer) & **Ninja**
- **Qt 6** (6.10 or newer — Widgets, Qml, Quick, Multimedia, QuickControls2, Network, ShaderTools)
- **Protocol Buffers (Protobuf)**
- **FFmpeg**

---

### 🐧 Linux (Ubuntu/Debian)

**1. Install Build Tools & Dependencies**
```bash
sudo apt update
sudo apt install build-essential cmake ninja-build pkg-config
sudo apt install qt6-base-dev qt6-declarative-dev qt6-multimedia-dev
sudo apt install libprotobuf-dev protobuf-compiler
sudo apt install libpipewire-0.3-dev libdrm-dev libgbm-dev libfontconfig-dev
sudo apt install libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libavdevice-dev
```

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
brew install qt@6 protobuf ffmpeg
```

**2. Build the Project** *(Syphon Metal server compiles inline with zero external frameworks)*
```bash
mkdir build && cd build
cmake -G Ninja -B . -S ..
cmake --build .
```

---

### 🪟 Windows

**1. Install Build Tools**
- Install [Visual Studio 2022](https://visualstudio.microsoft.com/vs/community/) with the **"Desktop development with C++"** workload (including CMake and Ninja), or install CMake and Ninja standalone and run from a Developer Command Prompt.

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
- **Chromecast Custom Receiver Setup:** [`chromecast-receiver/README.md`](chromecast-receiver/README.md)

---

## License

FOHMedia is licensed under the [GNU General Public License v3.0 (GPLv3)](LICENSE.txt).

This project also relies on open-source libraries including Qt 6, Protocol Buffers, FFmpeg, PipeWire, and the BSD-licensed Syphon Metal framework (macOS), which are distributed under their respective licenses. See [`LICENSE.txt`](LICENSE.txt) for full details.

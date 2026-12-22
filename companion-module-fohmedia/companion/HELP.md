## FOHMedia Companion Module

Control **FOHMedia** over its built-in WebSocket Remote Control Server (default port `8091`).

### Setup in FOHMedia
1. Open **FOHMedia → Settings → Network & Cast → Remote Control / Companion Server**.
2. Ensure **Enable Control Server** is turned on (default port `8091`).
3. If Companion runs on a **different computer** than FOHMedia, enable **Allow LAN Connections** and set an **Auth Token / PIN**.
4. In Bitfocus Companion, enter FOHMedia's **Host** (`127.0.0.1` for the same computer, or the FOHMedia machine's LAN IP), **Port** (`8091`), and **Auth Token** (if configured).

### Key Features
- **Slide, Deck & Multi-Show Navigation:** Next/Previous slide (with optional cross-deck stepping), Jump to Slide/First/Last/Section/Blank, Next/Previous/Select Deck, Switch Arrangement, **Next Show** (first deck of next show), **Previous Show** (last deck of previous show), **Select Loaded Show**, **Load / Open Show by Name** (spaces supported), and **Unload / Close Show** (current or by name).
- **Per-Display Clear & Lock Controls:** Clear Foreground (clears text & slide image, keeps background & timers), Clear Background (clears image/video/color to black or transparent, keeps foreground & timers), Lock Display (freezes display output while clocks/timers keep ticking), Blackout/Restore, Output State (Live / Monitor-Only / Disabled), and Identify.
- **Presentation Live Control:** Start Presentation and **Press-Twice Stop Safety** (first press arms a 3-second confirmation window with flashing tally feedback; second press stops the show).
- **Timers & Transitions:** Start/Stop/Toggle/Reset individual or all timers, adjust Countdown duration (`+1m`/`-1m`), Target Time presets (`Next :00`, `Next :30`, `+5m`, `+10m`, `+15m`), live local 1 Hz timer readout variables, and Transition Type / Duration controls.
- **Presets:** Ready-to-use presets for compact **6-key Stream Deck Mini** layouts as well as **15-key and 32-key XL** surfaces.

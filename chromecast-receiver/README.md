# FOHMedia Chromecast Custom Web Receiver

Static HTML/CSS/JavaScript Custom Web Receiver for driving one or more Chromecast / **Google TV Streamer (4K)** confidence monitors directly from FOHMedia over CastV2 (TLS port `8009`).

## What to Host (100% Static Files)

Upload the following 4 files to any valid **HTTPS** static web host (for example, `https://linuxfoh.org/cast/`, GitLab Pages, or GitHub Pages):

```text
index.html
styles.css
receiver.js
fonts/BebasNeue-Regular.ttf
```

> **Note:** No backend, database, or WebSocket server is required on your web host. Chromecasts fetch these static files once on launch; 100% of your slides, lyrics, timers, and custom fonts travel strictly over your local LAN between FOHMedia and each Chromecast.

### Optional Content-Security-Policy (CSP) Check
If your web server sets a strict `Content-Security-Policy` header, allow:
- `script-src 'self' https://www.gstatic.com` (Google's Cast Application Framework SDK)
- `font-src 'self' data: blob:` (dynamically transferred `.ttf`/`.otf` fonts via CastV2)
- `media-src 'self' data: blob:` and `img-src 'self' data: blob:` (4K `<video>`-plane backgrounds, foreground videos, and PNG overlays)
- `connect-src 'self' data: blob:` (fast native Base64 chunk assembly)

---

## Registering Your Cast App ID

1. Sign in to the [Google Cast SDK Developer Console](https://cast.google.com/publish/) ($5 one-time registration fee).
2. Click **Add New Application** → **Custom Receiver**.
3. Enter your hosted HTTPS URL (e.g. `https://linuxfoh.org/cast/index.html`) and save to obtain your 8-character **Application ID** (e.g. `1234ABCD`).
4. **Before publishing publicly:** Add each test Chromecast / Google TV Streamer's serial number under **Cast Receiver Devices** in the console, then reboot the device once. Once you publish the receiver app, any Cast device can launch it without serial whitelisting.
5. Open FOHMedia → **Settings → Global Settings → Chromecast**, paste your **Custom Receiver App ID**, then go to **Displays**, set a screen's Display target to **Chromecast**, and add one or more discovered or manual-IP devices.

---

## Venue Setup Tips for Chromecast & Google TV Streamer (4K)

- **Wired Ethernet:** Google TV Streamer (4K) includes a built-in Gigabit Ethernet port—use wired Ethernet whenever possible for zero Wi-Fi dropouts and ~1 ms LAN RTT clock sync.
- **4K UHD Backgrounds, Videos & Slide Images:** In FOHMedia → **Settings → Global Settings → Chromecast**, set **Cast Media Resolution** to `4K UHD (3840px)` (or `1080p HD` / `720p HD` for 1080p displays or congested Wi-Fi). Opaque 4K images and looping videos render directly on the Chromecast / Google TV 4K hardware `<video>` underlay via persistent MediaSource Extensions (MSE), while translucent PNG overlays retain full 8-bit alpha. Make sure your hosted `receiver.js` and `styles.css` are up to date so the receiver renders directly at native 4K physical device pixels without CSS transform scaling.
- **Prevent OS Sleep / Ambient Mode:** Our receiver sets `options.disableIdleTimeout = true` to disable Google Cast's 5-minute idle kill, **and** on Google TV / Android TV devices you should also disable Energy Saver auto-sleep (or enable *Settings → System → Developer options → Stay awake*) so the OS screensaver does not interrupt multi-hour services.
- **Segmented VLANs:** If FOHMedia and your Chromecasts sit on different VLANs without an mDNS reflector, use **+ Manual IP** in FOHMedia's **Displays** view to enter each device's IP address directly.

---

## Local Browser Testing (No Cast Account Needed)

Open `preview.html` in Chrome/Chromium (or serve this directory locally with `python3 -m http.server 8080` and visit `http://localhost:8080/preview.html`) to test layout scaling, slide transitions, multi-clock NTP-lite sync, minimap, setlist highlighting, and the Identify overlay right in your browser.

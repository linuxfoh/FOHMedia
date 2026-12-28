"use strict";

(function () {
  const STAGE_NAMESPACE = "urn:x-cast:org.fohmedia.stage";
  const BUNDLED_FONTS = ["Bebas Neue"];

  // Qt::Alignment bitmask constants (matching Qt6 qnamespace.h)
  const QT_ALIGN_LEFT    = 0x0001;
  const QT_ALIGN_RIGHT   = 0x0002;
  const QT_ALIGN_HCENTER = 0x0004;
  const QT_ALIGN_TOP     = 0x0020;
  const QT_ALIGN_BOTTOM  = 0x0040;
  const QT_ALIGN_VCENTER = 0x0080;

  function pad2(n) {
    return String(Math.floor(Math.max(0, n))).padStart(2, "0");
  }

  function applyQtAlignment(el, alignment) {
    const align = typeof alignment === "number" ? alignment : (QT_ALIGN_HCENTER | QT_ALIGN_VCENTER);

    if (align & QT_ALIGN_LEFT) {
      el.style.alignItems = "flex-start";
      el.style.textAlign = "left";
    } else if (align & QT_ALIGN_RIGHT) {
      el.style.alignItems = "flex-end";
      el.style.textAlign = "right";
    } else {
      el.style.alignItems = "center";
      el.style.textAlign = "center";
    }

    if (align & QT_ALIGN_TOP) {
      el.style.justifyContent = "flex-start";
    } else if (align & QT_ALIGN_BOTTOM) {
      el.style.justifyContent = "flex-end";
    } else {
      el.style.justifyContent = "center";
    }
  }

  function formatDurationMs(ms) {
    if (ms <= 0) return "";
    const totalSecs = Math.floor(ms / 1000);
    const hours = Math.floor(totalSecs / 3600);
    const mins = Math.floor((totalSecs % 3600) / 60);
    const secs = totalSecs % 60;
    if (hours > 0) {
      return `${pad2(hours)}:${pad2(mins)}:${pad2(secs)}`;
    }
    return `${pad2(mins)}:${pad2(secs)}`;
  }

  const clockFormattersByTz = new Map();

  function getClockParts(epochMs, timezone, utcOffsetSec) {
    if (timezone) {
      try {
        let fmt = clockFormattersByTz.get(timezone);
        if (!fmt) {
          fmt = new Intl.DateTimeFormat("en-US", {
            timeZone: timezone,
            hourCycle: "h23",
            hour: "2-digit",
            minute: "2-digit",
            second: "2-digit"
          });
          if (clockFormattersByTz.size > 16) clockFormattersByTz.clear();
          clockFormattersByTz.set(timezone, fmt);
        }
        const parts = fmt.formatToParts(new Date(epochMs));
        let h = 0, m = 0, s = 0;
        for (const p of parts) {
          if (p.type === "hour") h = parseInt(p.value, 10) % 24;
          else if (p.type === "minute") m = parseInt(p.value, 10);
          else if (p.type === "second") s = parseInt(p.value, 10);
        }
        return { h, m, s };
      } catch (_) {
        // Fallback to numeric UTC offset below
      }
    }
    const offsetMs = (typeof utcOffsetSec === "number" ? utcOffsetSec : 0) * 1000;
    const d = new Date(epochMs + offsetMs);
    return {
      h: d.getUTCHours(),
      m: d.getUTCMinutes(),
      s: d.getUTCSeconds()
    };
  }

  function formatQtTimeString(formatStr, h24, m, s) {
    const fmt = formatStr || "hh:mm:ss AP";
    const hasAmPm = /(?:AP|ap|A|a)/.test(fmt);
    const isPm = h24 >= 12;
    const h12 = (h24 % 12) || 12;

    // Single-pass token replacement matching Qt QTime::toString
    return fmt.replace(/HH|H|hh|h|mm|m|ss|s|AP|ap|A|a/g, (tok) => {
      switch (tok) {
        case "HH": return pad2(h24);
        case "H":  return String(h24);
        case "hh": return pad2(hasAmPm ? h12 : h24);
        case "h":  return String(hasAmPm ? h12 : h24);
        case "mm": return pad2(m);
        case "m":  return String(m);
        case "ss": return pad2(s);
        case "s":  return String(s);
        case "AP":
        case "A":  return isPm ? "PM" : "AM";
        case "ap":
        case "a":  return isPm ? "pm" : "am";
        default:   return tok;
      }
    });
  }

  function base64ToUint8Array(b64) {
    if (typeof Uint8Array.fromBase64 === "function") {
      return Uint8Array.fromBase64(b64);
    }
    const binary = atob(b64);
    const bytes = new Uint8Array(binary.length);
    for (let i = 0; i < binary.length; i++) {
      bytes[i] = binary.charCodeAt(i);
    }
    return bytes;
  }

  async function decodeBase64ChunksToBlob(b64Chunks, mimeType) {
    if (typeof Uint8Array.fromBase64 === "function") {
      const parts = new Array(b64Chunks.length);
      for (let i = 0; i < b64Chunks.length; i++) {
        parts[i] = Uint8Array.fromBase64(b64Chunks[i] || "");
      }
      return new Blob(parts, { type: mimeType });
    }
    // Use Chromium's native C++ SIMD data-URL Base64 decoder in ~1.3 MB batches
    // (each 42 KiB sender chunk is divisible by 3, so non-final chunks carry zero '=' padding).
    if (typeof fetch === "function") {
      try {
        const batchSize = 24;
        const batchPromises = [];
        for (let i = 0; i < b64Chunks.length; i += batchSize) {
          const joined = b64Chunks.slice(i, i + batchSize).join("");
          batchPromises.push(
            fetch("data:application/octet-stream;base64," + joined).then((r) => r.arrayBuffer())
          );
        }
        const buffers = await Promise.all(batchPromises);
        return new Blob(buffers, { type: mimeType });
      } catch (_) {
        // Fall through to synchronous JS fallback below
      }
    }
    const parts = new Array(b64Chunks.length);
    for (let i = 0; i < b64Chunks.length; i++) {
      parts[i] = base64ToUint8Array(b64Chunks[i] || "");
    }
    return new Blob(parts, { type: mimeType });
  }

  function isVideoFileId(mediaId) {
    return /\.(?:mp4|m4v|mov|webm|avi|mkv)$/i.test(String(mediaId || ""));
  }

  function scaledPx(px) {
    return `calc(var(--stage-scale, 1) * ${px || 0}px)`;
  }

  /**
   * Transport-agnostic StageRenderer.
   * Works identically over CastV2, postMessage (preview.html), or a future WebSocket adapter.
   */
  class StageRenderer {
    constructor() {
      this.canvasEl = document.getElementById("stage-canvas");
      this.waitingEl = document.getElementById("waiting-screen");
      this.waitingStatusEl = document.getElementById("waiting-status");
      this.screenPickerEl = document.getElementById("screen-picker");
      this.identifyOverlayEl = document.getElementById("identify-overlay");
      this.identifyScreenEl = document.getElementById("identify-screen");
      this.identifyDeviceEl = document.getElementById("identify-device");
      this.identifyHostEl = document.getElementById("identify-host");

      this.canvasWidth = 1920;
      this.canvasHeight = 1080;
      this.stageScale = 1;
      this.layout = null;
      this.state = null;

      this.widgetDomMap = new Map();
      this.timerDomEntries = [];
      this.timersById = new Map();
      this.pendingFontChunks = new Map();
      this.loadedFonts = new Set();

      this.useHttpMedia = false;
      this.bgImageEl = null;
      this.bgVideoEl = null;
      this.widgetsLayerEl = null;
      this.underlayLockEls = [];
      this.activeBgMediaId = "";
      this._bgImgGen = 0;
      this.pendingMediaChunks = new Map();
      this.mediaBlobs = new Map(); // mediaId -> { url, mimeType, size } (LRU-capped at 24 entries & 160 MiB)
      this.mediaBlobTotalBytes = 0;
      this._mediaDecodeGen = new Map();
      this._pendingAckCount = 0;

      this._ensureCanvasLayers();

      // Monotonic clock sync anchor: syncedHostNow = epochAtPerfZero + performance.now()
      this.epochAtPerfZero = Date.now() - performance.now();
      this.hasClockAnchor = false;
      this.identifyTimeoutId = null;

      const onViewportChange = () => {
        this.updateScale();
        this._watchDevicePixelRatio();
      };
      window.addEventListener("resize", onViewportChange);
      document.addEventListener("fullscreenchange", onViewportChange);
      document.addEventListener("webkitfullscreenchange", onViewportChange);
      this._dprMediaQuery = null;
      this._boundDprChange = onViewportChange;
      onViewportChange();

      this._timerTickId = null;
      this._boundTick = this._tickLoop.bind(this);
    }

    _watchDevicePixelRatio() {
      if (typeof window.matchMedia !== "function") return;
      if (this._dprMediaQuery) {
        if (typeof this._dprMediaQuery.removeEventListener === "function") {
          this._dprMediaQuery.removeEventListener("change", this._boundDprChange);
        } else if (typeof this._dprMediaQuery.removeListener === "function") {
          this._dprMediaQuery.removeListener(this._boundDprChange);
        }
      }
      const dpr = (window.devicePixelRatio && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
      this._dprMediaQuery = window.matchMedia(`(resolution: ${dpr}dppx)`);
      if (typeof this._dprMediaQuery.addEventListener === "function") {
        this._dprMediaQuery.addEventListener("change", this._boundDprChange);
      } else if (typeof this._dprMediaQuery.addListener === "function") {
        this._dprMediaQuery.addListener(this._boundDprChange);
      }
    }

    getSyncedHostNow() {
      return this.epochAtPerfZero + performance.now();
    }

    getHelloPayload() {
      const dpr = (window.devicePixelRatio && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
      const vw = window.innerWidth || 1920;
      const vh = window.innerHeight || 1080;
      return {
        type: "hello",
        version: 1,
        supportsChunkAck: true,
        bundledFonts: BUNDLED_FONTS,
        viewportWidth: vw,
        viewportHeight: vh,
        devicePixelRatio: dpr,
        physicalWidth: Math.round(vw * dpr),
        physicalHeight: Math.round(vh * dpr)
      };
    }

    updateScale() {
      const dpr = (window.devicePixelRatio && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
      const vw = window.innerWidth || 1920;
      const vh = window.innerHeight || 1080;
      const cw = this.canvasWidth > 0 ? this.canvasWidth : 1920;
      const ch = this.canvasHeight > 0 ? this.canvasHeight : 1080;
      const scale = Math.min(vw / cw, vh / ch);

      // Snap stage dimensions & origin directly to physical device pixels with transform: none.
      // Avoiding CSS transform: scale() and isolation: isolate prevents Chromium/Google TV WebViews
      // from rasterizing a 1080p intermediate RenderSurface and upscaling it onto a 4K framebuffer.
      const physW = Math.max(1, Math.round(cw * scale * dpr));
      const physH = Math.max(1, Math.round(ch * scale * dpr));
      const physLeft = Math.round(((vw * dpr) - physW) * 0.5);
      const physTop = Math.round(((vh * dpr) - physH) * 0.5);

      const cssW = physW / dpr;
      const cssH = physH / dpr;
      const effectiveScale = cssW / cw;

      this.stageScale = effectiveScale;
      this.canvasEl.style.left = `${physLeft / dpr}px`;
      this.canvasEl.style.top = `${physTop / dpr}px`;
      this.canvasEl.style.width = `${cssW}px`;
      this.canvasEl.style.height = `${cssH}px`;
      this.canvasEl.style.transform = "none";
      this.canvasEl.style.setProperty("--stage-scale", String(effectiveScale));
    }

    handleMessage(msg, replyFn) {
      if (!msg || typeof msg !== "object") return;

      switch (msg.type) {
        case "time_sync": {
          if (typeof replyFn === "function") {
            replyFn({
              type: "time_sync_ack",
              seq: msg.seq,
              t0: msg.t0,
              castPerfMs: performance.now(),
              castEpochMs: Date.now()
            });
          }
          break;
        }
        case "clock_anchor": {
          if (typeof msg.epochAtPerfZero === "number" && Number.isFinite(msg.epochAtPerfZero)) {
            this.epochAtPerfZero = msg.epochAtPerfZero;
            this.hasClockAnchor = true;
            this._renderTimers(true);
          }
          break;
        }
        case "font_chunk": {
          this._ackInboundChunk(replyFn, (msg.chunkIndex + 1) >= (msg.totalChunks || 1));
          this._handleFontChunk(msg);
          break;
        }
        case "media_chunk": {
          this._ackInboundChunk(replyFn, (msg.chunkIndex + 1) >= (msg.totalChunks || 1));
          this._handleMediaChunk(msg);
          break;
        }
        case "layout": {
          this._applyLayout(msg);
          if (this.state) {
            this._applyState(this.state);
          }
          break;
        }
        case "state": {
          this._applyState(msg);
          break;
        }
        case "identify": {
          this._showIdentify(msg);
          break;
        }
        case "keepalive": {
          this._pulseKeepAwake();
          break;
        }
        case "waiting": {
          this.showWaiting(msg.message || "Waiting for presentation...");
          break;
        }
        default:
          break;
      }
    }

    _ensureCanvasLayers() {
      if (!this.canvasEl) return;
      if (this.bgVideoEl && this.bgImageEl && this.widgetsLayerEl &&
          this.bgVideoEl.parentNode === this.canvasEl &&
          this.widgetsLayerEl.parentNode === this.canvasEl) {
        return;
      }

      this.canvasEl.textContent = "";

      const bgVideo = document.createElement("video");
      bgVideo.className = "layout-bg-video";
      bgVideo.muted = true;
      bgVideo.defaultMuted = true;
      bgVideo.volume = 0;
      bgVideo.disableRemotePlayback = true;
      bgVideo.setAttribute("muted", "");
      bgVideo.setAttribute("disableremoteplayback", "");
      bgVideo.playsInline = true;
      bgVideo.setAttribute("playsinline", "");
      bgVideo.preload = "auto";
      bgVideo.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;object-fit:cover;z-index:0;pointer-events:none;display:none;";
      bgVideo.onerror = () => {
        console.warn("FOHMedia Receiver: Background video element error", bgVideo.error);
        bgVideo.style.display = "none";
      };

      const bgImg = document.createElement("img");
      bgImg.className = "layout-bg-image";
      bgImg.decoding = "async";
      bgImg.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;object-fit:cover;z-index:0;pointer-events:none;display:none;";
      bgImg.onerror = () => { bgImg.style.display = "none"; };

      const widgetsLayer = document.createElement("div");
      widgetsLayer.className = "stage-widgets-layer";

      // Two 4x4 pre-composited TileDrawQuad sentinels keep both full-bleed background <video>
      // and centered foreground <video> permanently in OverlayStrategyUnderlay (z = -1).
      const lockTopLeft = document.createElement("div");
      lockTopLeft.className = "stage-underlay-lock";
      lockTopLeft.style.left = "0px";
      lockTopLeft.style.top = "0px";
      lockTopLeft.setAttribute("aria-hidden", "true");
      lockTopLeft.textContent = ".";

      const lockCenter = document.createElement("div");
      lockCenter.className = "stage-underlay-lock";
      lockCenter.style.left = "50%";
      lockCenter.style.top = "50%";
      lockCenter.setAttribute("aria-hidden", "true");
      lockCenter.textContent = ".";

      this.canvasEl.appendChild(bgVideo);
      this.canvasEl.appendChild(bgImg);
      this.canvasEl.appendChild(widgetsLayer);
      this.canvasEl.appendChild(lockTopLeft);
      this.canvasEl.appendChild(lockCenter);

      this.bgVideoEl = bgVideo;
      this.bgImageEl = bgImg;
      this.widgetsLayerEl = widgetsLayer;
      this.underlayLockEls = [lockTopLeft, lockCenter];
    }

    _clearBackgroundElements() {
      this._bgImgGen = (this._bgImgGen || 0) + 1;
      if (this.bgImageEl) {
        if (this.bgImageEl.style.display !== "none") {
          this.bgImageEl.style.display = "none";
        }
        if (this.bgImageEl.getAttribute("src") !== null) {
          this.bgImageEl.removeAttribute("src");
        }
      }
      if (this.bgVideoEl) {
        if (!this.bgVideoEl.paused) {
          try { this.bgVideoEl.pause(); } catch (_) {}
        }
        if (this.bgVideoEl.style.display !== "none") {
          this.bgVideoEl.style.display = "none";
        }
        if (this.bgVideoEl._loadedSrc) {
          this.bgVideoEl._loadedSrc = "";
          this.bgVideoEl.removeAttribute("src");
          try { this.bgVideoEl.load(); } catch (_) {}
        }
      }
    }

    showWaiting(statusText) {
      this.layout = null;
      this.activeBgMediaId = "";
      this.pendingMediaChunks.clear();
      this._clearBackgroundElements();
      for (const record of this.widgetDomMap.values()) {
        if (record.videoEl) {
          try { record.videoEl.pause(); } catch (_) {}
          if (record.videoEl._loadedSrc) {
            record.videoEl._loadedSrc = "";
            record.videoEl.removeAttribute("src");
            try { record.videoEl.load(); } catch (_) {}
          }
        }
      }
      if (this.widgetsLayerEl) {
        this.widgetsLayerEl.textContent = "";
      }
      this.widgetDomMap.clear();
      this.timerDomEntries = [];
      this._syncTimerLoopState();
      this.canvasEl.style.display = "none";
      this.waitingEl.style.display = "flex";
      if (this.waitingStatusEl && statusText) {
        this.waitingStatusEl.textContent = statusText;
      }
      this._syncKeepAwakeVideoYield();
    }

    _initKeepAwake() {
      if (this._keepAwakeInitialized) return;
      this._keepAwakeInitialized = true;
      // Layer 1: Screen Wake Lock API (maps to Android FLAG_KEEP_SCREEN_ON in Chromium)
      this._wakeLock = null;
      this._requestWakeLock = async () => {
        try {
          if (navigator.wakeLock && typeof navigator.wakeLock.request === "function") {
            this._wakeLock = await navigator.wakeLock.request("screen");
            this._wakeLock.addEventListener("release", () => {
              this._wakeLock = null;
              this._syncKeepAwakeVideoYield();
            });
            this._syncKeepAwakeVideoYield();
          }
        } catch (_) {
          // Ignore if unsupported or blocked; hidden video loop below provides fallback
          this._syncKeepAwakeVideoYield();
        }
      };
      this._requestWakeLock();
      document.addEventListener("visibilitychange", () => {
        if (document.visibilityState === "visible" && !this._wakeLock) {
          this._requestWakeLock();
        }
      });

      // Layer 2: Fallback 2x2 1-fps silent canvas->video stream ONLY when Screen Wake Lock API
      // is unavailable/released and no stage <video> is active or pending.
      try {
        const c = document.createElement("canvas");
        c.width = 2;
        c.height = 2;
        const ctx = c.getContext("2d");
        this._keepAwakeCtx = ctx;
        this._keepAwakeToggle = false;
        const drawTick = () => {
          if (!ctx || this._wakeLock || this._hasActiveStageVideo()) return;
          this._keepAwakeToggle = !this._keepAwakeToggle;
          ctx.fillStyle = this._keepAwakeToggle ? "#000000" : "#010101";
          ctx.fillRect(0, 0, 2, 2);
        };
        drawTick();
        setInterval(drawTick, 5000);

        if (typeof c.captureStream === "function") {
          const video = document.createElement("video");
          video.muted = true;
          video.defaultMuted = true;
          video.volume = 0;
          video.autoplay = false;
          video.playsInline = true;
          video.disableRemotePlayback = true;
          video.setAttribute("aria-hidden", "true");
          video.style.cssText = "position:fixed;width:1px;height:1px;opacity:0.001;pointer-events:none;bottom:0;right:0;z-index:-1;display:none;";
          this._keepAwakeCanvas = c;
          this._keepAwakeStream = null;
          document.body.appendChild(video);
          this._keepAwakeVideo = video;
          this._syncKeepAwakeVideoYield();
        }
      } catch (_) {
        // Non-fatal if captureStream is unavailable
      }
    }

    _pulseKeepAwake() {
      if (!this._wakeLock && typeof this._requestWakeLock === "function") {
        this._requestWakeLock();
      }
      this._syncKeepAwakeVideoYield();
    }

    _yieldKeepAwakeVideoNow() {
      if (!this._keepAwakeVideo) return;
      this._keepAwakeVideo.style.display = "none";
      if (!this._keepAwakeVideo.paused) {
        try { this._keepAwakeVideo.pause(); } catch (_) {}
      }
      if (this._keepAwakeVideo.srcObject) {
        this._keepAwakeVideo.srcObject = null;
      }
    }

    _hasActiveStageVideo() {
      if (this.canvasEl.style.display === "none") return false;
      if (this.bgVideoEl && this.bgVideoEl.style.display === "block") {
        return true;
      }
      // Also keep keep-awake video yielded while a layout background or foreground media asset
      // is expected/downloading so MediaCodec initializes with zero competing WebMediaPlayers.
      const pendingBgId = (this.layout && !this.layout.disabled && this.layout.canvas && this.layout.canvas.backgroundImage) || "";
      if (pendingBgId && !(this.state && this.state.clearBackground)) {
        return true;
      }
      const pendingFgId = (this.state && !this.state.clearForeground && this.state.foregroundImage) || "";
      for (const record of this.widgetDomMap.values()) {
        if (record.spec && record.spec.kind === "slideImage" && pendingFgId) {
          return true;
        }
        if (record.videoEl &&
            record.videoEl.style.display === "block" &&
            record.el.style.display !== "none" &&
            record.el.style.visibility !== "hidden") {
          return true;
        }
      }
      return false;
    }

    _syncKeepAwakeVideoYield() {
      if (!this._keepAwakeVideo) return;
      // Yield the fallback keep-awake <video> whenever native Screen Wake Lock is held OR
      // a real stage <video> is active/pending so Android TV's single-underlay hardware composer
      // dedicates its 4K video plane cleanly with zero surface contention.
      if (this._wakeLock || this._hasActiveStageVideo()) {
        this._yieldKeepAwakeVideoNow();
      } else {
        if (!this._keepAwakeVideo.srcObject && this._keepAwakeCanvas && typeof this._keepAwakeCanvas.captureStream === "function") {
          if (!this._keepAwakeStream) {
            this._keepAwakeStream = this._keepAwakeCanvas.captureStream(1);
          }
          this._keepAwakeVideo.srcObject = this._keepAwakeStream;
        }
        this._keepAwakeVideo.style.display = "";
        if (this._keepAwakeVideo.paused) {
          const p = this._keepAwakeVideo.play();
          if (p && typeof p.catch === "function") p.catch(() => {});
        }
      }
    }

    _ackInboundChunk(replyFn, forceFlush) {
      if (typeof replyFn !== "function") return;
      this._pendingAckCount = (this._pendingAckCount || 0) + 1;
      if (forceFlush || this._pendingAckCount >= 4) {
        const count = this._pendingAckCount;
        this._pendingAckCount = 0;
        replyFn({ type: "chunk_ack", count });
      }
    }

    async _handleFontChunk(msg) {
      const fontId = msg.fontId;
      if (!fontId || this.loadedFonts.has(fontId)) return;

      const total = msg.totalChunks || 1;
      const idx = msg.chunkIndex || 0;
      let entry = this.pendingFontChunks.get(fontId);
      if (!entry || entry.total !== total) {
        entry = {
          family: msg.family,
          weight: msg.weight || "400",
          style: msg.style || "normal",
          total,
          chunks: new Array(total),
          received: 0
        };
        this.pendingFontChunks.set(fontId, entry);
      }

      if (entry.chunks[idx] === undefined) {
        entry.chunks[idx] = msg.data || "";
        entry.received++;
      }

      if (entry.received >= entry.total) {
        this.pendingFontChunks.delete(fontId);
        try {
          const fullB64 = entry.chunks.join("");
          const bytes = base64ToUint8Array(fullB64);
          const face = new FontFace(entry.family, bytes, {
            weight: entry.weight,
            style: entry.style
          });
          await face.load();
          document.fonts.add(face);
          this.loadedFonts.add(fontId);
        } catch (err) {
          console.warn("FOHMedia Receiver: Failed to load custom font", fontId, err);
        }
      }
    }

    _encodeMediaUrl(mediaId) {
      if (!mediaId) return "";
      const normalized = String(mediaId).replace(/\\/g, "/").replace(/^\/+/, "");
      const encoded = normalized.split("/").map((seg) => encodeURIComponent(seg)).join("/");
      return `/media/${encoded}`;
    }

    _resolveMediaEntry(mediaId) {
      if (!mediaId) return null;
      if (this.useHttpMedia) {
        return {
          url: this._encodeMediaUrl(mediaId),
          isVideo: isVideoFileId(mediaId)
        };
      }
      if (this.mediaBlobs.has(mediaId)) {
        const info = this.mediaBlobs.get(mediaId);
        // Touch LRU
        this.mediaBlobs.delete(mediaId);
        this.mediaBlobs.set(mediaId, info);
        return {
          url: info.url,
          isVideo: String(info.mimeType || "").toLowerCase().startsWith("video/")
        };
      }
      return null;
    }

    _applyBackgroundMedia(bgMediaId, clearBg) {
      if (!this.bgImageEl && !this.bgVideoEl) return;
      if (!bgMediaId) {
        this.activeBgMediaId = "";
        this._clearBackgroundElements();
        this._syncKeepAwakeVideoYield();
        return;
      }

      const media = this._resolveMediaEntry(bgMediaId);
      if (!media || !media.url) {
        // If switching to a different deck's background whose chunks are still in transit,
        // clear the previous deck's background and pre-yield keep-awake before MediaCodec starts.
        if (this.activeBgMediaId && this.activeBgMediaId !== bgMediaId) {
          this._clearBackgroundElements();
        }
        this.activeBgMediaId = bgMediaId;
        this._syncKeepAwakeVideoYield();
        return;
      }

      this.activeBgMediaId = bgMediaId;

      if (media.isVideo && this.bgVideoEl) {
        this._bgImgGen = (this._bgImgGen || 0) + 1;
        if (this.bgImageEl) {
          this.bgImageEl.style.display = "none";
          this.bgImageEl.removeAttribute("src");
        }
        const vid = this.bgVideoEl;
        vid.muted = true;
        vid.defaultMuted = true;
        vid.volume = 0;
        // Real background videos loop infinitely; Option B still-image 4K MP4s play once and hold final 4K frame
        vid.loop = isVideoFileId(bgMediaId);
        const srcChanged = (vid._loadedSrc !== media.url);
        const wasHidden = (vid.style.display === "none");
        if (clearBg) {
          vid.style.display = "none";
          if (srcChanged) {
            vid._loadedSrc = media.url;
            vid.src = media.url;
          }
          if (!vid.paused) {
            try { vid.pause(); } catch (_) {}
          }
        } else {
          // Yield any fallback keep-awake video BEFORE making stage <video> visible or starting MediaCodec
          this._yieldKeepAwakeVideoNow();
          // Make element visible BEFORE assigning src/play so Android TV allocates hardware MediaCodec surface
          vid.style.display = "block";
          if (srcChanged) {
            vid._loadedSrc = media.url;
            vid.src = media.url;
            try { vid.load(); } catch (_) {}
            const p = vid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          } else if (vid.paused && (!vid.ended || wasHidden)) {
            if (vid.ended) {
              try { vid.currentTime = 0; } catch (_) {}
            }
            const p = vid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          }
        }
        this._syncKeepAwakeVideoYield();
        return;
      }

      // Image path (translucent PNG overlays or Web Display HTTP images)
      if (this.bgVideoEl) {
        try { this.bgVideoEl.pause(); } catch (_) {}
        this.bgVideoEl.style.display = "none";
        if (this.bgVideoEl._loadedSrc) {
          this.bgVideoEl._loadedSrc = "";
          this.bgVideoEl.removeAttribute("src");
          try { this.bgVideoEl.load(); } catch (_) {}
        }
      }
      if (this.bgImageEl) {
        this._bgImgGen = (this._bgImgGen || 0) + 1;
        const gen = this._bgImgGen;
        const targetBgEl = this.bgImageEl;
        const hasCurrentBg =
          targetBgEl.style.display === "block" &&
          targetBgEl.complete &&
          targetBgEl.naturalWidth > 0;
        const commitBg = () => {
          if (this._bgImgGen !== gen || this.bgImageEl !== targetBgEl) return;
          if (targetBgEl.getAttribute("src") !== media.url) {
            targetBgEl.src = media.url;
          }
          targetBgEl.style.display = clearBg ? "none" : "block";
          this._syncKeepAwakeVideoYield();
        };
        if (hasCurrentBg && targetBgEl.getAttribute("src") !== media.url) {
          const pre = new Image();
          pre.onload = () => {
            if (typeof pre.decode === "function") {
              pre.decode().then(commitBg, commitBg);
            } else {
              commitBg();
            }
          };
          pre.onerror = commitBg;
          pre.src = media.url;
        } else {
          commitBg();
        }
      }
    }

    _applyForegroundMedia(record, mediaId) {
      if (!record || (!record.imgEl && !record.videoEl)) return;
      if (!mediaId) {
        record._imgGen = (record._imgGen || 0) + 1;
        if (record.imgEl) {
          record.imgEl.style.display = "none";
          record.imgEl.removeAttribute("src");
        }
        if (record.videoEl) {
          try { record.videoEl.pause(); } catch (_) {}
          record.videoEl.style.display = "none";
          if (record.videoEl._loadedSrc) {
            record.videoEl._loadedSrc = "";
            record.videoEl.removeAttribute("src");
            try { record.videoEl.load(); } catch (_) {}
          }
        }
        record.el.style.display = "none";
        record.lastMediaSrc = "";
        record.lastMediaId = "";
        this._syncKeepAwakeVideoYield();
        return;
      }

      const media = this._resolveMediaEntry(mediaId);
      if (!media || !media.url) {
        // Chunks still in transit over CastV2: keep outgoing frame visible rather than flashing black
        return;
      }

      if (media.isVideo && record.videoEl) {
        record._imgGen = (record._imgGen || 0) + 1;
        if (record.imgEl) {
          record.imgEl.style.display = "none";
          record.imgEl.removeAttribute("src");
        }
        // Yield any fallback keep-awake video BEFORE making stage <video> visible or starting MediaCodec
        this._yieldKeepAwakeVideoNow();
        const vid = record.videoEl;
        // Foreground videos & Option B 4K still-image MP4s: muted, play 1 time, freeze on last frame
        vid.muted = true;
        vid.defaultMuted = true;
        vid.volume = 0;
        vid.loop = false;
        vid.style.display = "block";
        record.el.style.display = "block";
        if (record.lastMediaSrc !== media.url || record.lastMediaId !== mediaId) {
          record.lastMediaSrc = media.url;
          record.lastMediaId = mediaId;
          vid._loadedSrc = media.url;
          vid.src = media.url;
          try { vid.load(); } catch (_) {}
          const p = vid.play();
          if (p && typeof p.catch === "function") p.catch(() => {});
        }
        this._syncKeepAwakeVideoYield();
        return;
      }

      // Image path (translucent PNG overlays or Web Display HTTP images)
      if (record.videoEl) {
        try { record.videoEl.pause(); } catch (_) {}
        record.videoEl.style.display = "none";
        if (record.videoEl._loadedSrc) {
          record.videoEl._loadedSrc = "";
          record.videoEl.removeAttribute("src");
          try { record.videoEl.load(); } catch (_) {}
        }
      }
      if (record.imgEl) {
        if (record.lastMediaSrc !== media.url || record.lastMediaId !== mediaId) {
          record.lastMediaSrc = media.url;
          record.lastMediaId = mediaId;
          record._imgGen = (record._imgGen || 0) + 1;
          const gen = record._imgGen;
          const hasCurrent =
            record.imgEl.style.display === "block" &&
            record.imgEl.complete &&
            record.imgEl.naturalWidth > 0;
          const commit = () => {
            if (record._imgGen !== gen) return;
            record.imgEl.src = media.url;
            record.imgEl.style.display = "block";
            record.el.style.display = "block";
            this._syncKeepAwakeVideoYield();
          };
          if (hasCurrent) {
            const pre = new Image();
            pre.onload = () => {
              if (typeof pre.decode === "function") {
                pre.decode().then(commit, commit);
              } else {
                commit();
              }
            };
            pre.onerror = commit;
            pre.src = media.url;
          } else {
            commit();
          }
        } else {
          record.imgEl.style.display = "block";
          record.el.style.display = "block";
          this._syncKeepAwakeVideoYield();
        }
      }
    }

    async _handleMediaChunk(msg) {
      const mediaId = msg.mediaId;
      if (!mediaId) return;

      const total = msg.totalChunks === undefined ? 1 : msg.totalChunks;
      const idx = msg.chunkIndex === undefined ? 0 : msg.chunkIndex;
      // 4096 chunks * 42 KiB = 168 MiB ceiling (comfortably supports 7+ minute VBR videos & 4K assets)
      if (!Number.isInteger(total) || total <= 0 || total > 4096 ||
          !Number.isInteger(idx) || idx < 0 || idx >= total) {
        return;
      }

      let entry = this.pendingMediaChunks.get(mediaId);
      if (!entry || entry.total !== total) {
        entry = {
          mimeType: msg.mimeType || "video/mp4",
          total,
          b64Chunks: new Array(total),
          received: 0
        };
        this.pendingMediaChunks.delete(mediaId);
        this.pendingMediaChunks.set(mediaId, entry);
        // Cap partial/preempted chunk assemblies so low-RAM Chromecasts never leak
        while (this.pendingMediaChunks.size > 4) {
          const staleKey = this.pendingMediaChunks.keys().next().value;
          this.pendingMediaChunks.delete(staleKey);
        }
      } else {
        // Touch pending LRU
        this.pendingMediaChunks.delete(mediaId);
        this.pendingMediaChunks.set(mediaId, entry);
      }

      if (entry.b64Chunks[idx] === undefined) {
        entry.b64Chunks[idx] = msg.data || "";
        entry.received++;
      }

      if (entry.received >= entry.total) {
        this.pendingMediaChunks.delete(mediaId);
        const decodeGen = (this._mediaDecodeGen.get(mediaId) || 0) + 1;
        this._mediaDecodeGen.set(mediaId, decodeGen);
        const chunksSnapshot = entry.b64Chunks;
        const mimeSnapshot = entry.mimeType;

        try {
          const blob = await decodeBase64ChunksToBlob(chunksSnapshot, mimeSnapshot);
          if (this._mediaDecodeGen.get(mediaId) !== decodeGen) {
            return; // Superseded by a newer upload of the same mediaId
          }
          const existing = this.mediaBlobs.get(mediaId);
          if (existing && existing.size === blob.size && existing.mimeType === mimeSnapshot) {
            // Identical asset already cached in receiver RAM: touch LRU and preserve its live object URL
            // so an actively playing <video> never revokes/reloads or restarts from 0:00.
            this.mediaBlobs.delete(mediaId);
            this.mediaBlobs.set(mediaId, existing);
          } else {
            const blobUrl = URL.createObjectURL(blob);
            if (existing) {
              URL.revokeObjectURL(existing.url);
              this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - (existing.size || 0));
              this.mediaBlobs.delete(mediaId);
            }
            this.mediaBlobs.set(mediaId, { url: blobUrl, mimeType: mimeSnapshot, size: blob.size });
            this.mediaBlobTotalBytes += blob.size;
          }

          const activeBgId = (this.layout && this.layout.canvas && this.layout.canvas.backgroundImage) || "";
          const activeFgId = (this.state && this.state.foregroundImage) || "";
          const kMaxEntries = 24;
          const kMaxBlobBytes = 160 * 1024 * 1024; // 160 MiB cap for 2 GB Google TV safety
          if (this.mediaBlobs.size > kMaxEntries || this.mediaBlobTotalBytes > kMaxBlobBytes) {
            for (const [key, info] of this.mediaBlobs.entries()) {
              if (this.mediaBlobs.size <= kMaxEntries && this.mediaBlobTotalBytes <= kMaxBlobBytes) break;
              if (key === mediaId || key === activeBgId || key === activeFgId) continue;
              URL.revokeObjectURL(info.url);
              this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - (info.size || 0));
              this.mediaBlobs.delete(key);
            }
          }

          // Refresh any active background or slideImage elements referencing this mediaId
          if (this.layout && !this.layout.disabled && activeBgId === mediaId) {
            const bgCleared = Boolean(this.state && this.state.clearBackground);
            this._applyBackgroundMedia(activeBgId, bgCleared);
          }
          if (activeFgId === mediaId) {
            const fgCleared = Boolean(this.state && this.state.clearForeground);
            if (!fgCleared) {
              for (const record of this.widgetDomMap.values()) {
                if (record.spec.kind === "slideImage") {
                  this._applyForegroundMedia(record, activeFgId);
                }
              }
            }
          }
        } catch (err) {
          console.warn("FOHMedia Receiver: Failed to decode media", mediaId, err);
        }
      }
    }

    _applyLayout(layoutMsg) {
      this._ensureCanvasLayers();
      this.layout = layoutMsg;
      const canvas = layoutMsg.canvas || {};
      this.canvasWidth = canvas.width > 0 ? canvas.width : 1920;
      this.canvasHeight = canvas.height > 0 ? canvas.height : 1080;

      this.canvasEl.style.backgroundColor = canvas.backgroundColor || "#000000";
      this.canvasEl.style.display = "block";
      this.waitingEl.style.display = "none";
      this.updateScale();

      // Stop and release any outgoing foreground widget videos, while keeping persistent
      // background media (this.bgVideoEl / this.bgImageEl) intact across layout switches!
      for (const record of this.widgetDomMap.values()) {
        if (record.videoEl) {
          try { record.videoEl.pause(); } catch (_) {}
          if (record.videoEl._loadedSrc) {
            record.videoEl._loadedSrc = "";
            record.videoEl.removeAttribute("src");
            try { record.videoEl.load(); } catch (_) {}
          }
        }
      }

      if (this.widgetsLayerEl) {
        this.widgetsLayerEl.textContent = "";
      }
      this.widgetDomMap.clear();
      this.timerDomEntries = [];
      this._syncTimerLoopState();

      if (layoutMsg.disabled) {
        this._applyBackgroundMedia("", false);
        return;
      }

      // Dedicated persistent layout/deck background media layer (z-index: 0)
      const bgMediaId = canvas.backgroundImage || "";
      if (bgMediaId) {
        this._yieldKeepAwakeVideoNow();
      }
      const bgCleared = Boolean(this.state && this.state.clearBackground);
      this._applyBackgroundMedia(bgMediaId, bgCleared);

      const widgetsTargetEl = this.widgetsLayerEl || this.canvasEl;
      const widgets = Array.isArray(layoutMsg.widgets) ? layoutMsg.widgets : [];
      let minWidgetZ = 0;
      for (const w of widgets) {
        if (typeof w.z === "number" && w.z < minWidgetZ) {
          minWidgetZ = w.z;
        }
      }
      const zOffset = 1 - minWidgetZ; // Guarantees all widgets stay at z-index >= 1 above background (z-index 0)

      for (const w of widgets) {
        const zIdx = String((typeof w.z === "number" ? w.z : 0) + zOffset);

        if (w.kind === "slideImage") {
          const el = document.createElement("div");
          el.className = "stage-slide-image";
          el.style.position = "absolute";
          el.style.left = scaledPx(w.x);
          el.style.top = scaledPx(w.y);
          el.style.width = scaledPx(w.w);
          el.style.height = scaledPx(w.h);
          el.style.zIndex = zIdx;
          el.style.overflow = "hidden";
          el.style.boxSizing = "border-box";
          el.style.display = "none";
          if (w.cornerRadius > 0) {
            el.style.borderRadius = scaledPx(w.cornerRadius);
          }
          if (w.borderWidth > 0) {
            el.style.border = `${scaledPx(w.borderWidth)} solid ${w.borderColor || "#ffffff"}`;
          }

          const objFit = w.fitMode === "fill" ? "cover" : (w.fitMode === "stretch" ? "fill" : "contain");

          const video = document.createElement("video");
          video.muted = true;
          video.defaultMuted = true;
          video.volume = 0;
          video.disableRemotePlayback = true;
          video.setAttribute("muted", "");
          video.setAttribute("disableremoteplayback", "");
          video.playsInline = true;
          video.setAttribute("playsinline", "");
          video.preload = "auto";
          video.loop = false;
          video.style.width = "100%";
          video.style.height = "100%";
          video.style.objectFit = objFit;
          video.style.display = "none";
          video.onerror = () => {
            console.warn("FOHMedia Receiver: Foreground video element error", video.error);
            video.style.display = "none";
            el.style.display = "none";
          };

          const img = document.createElement("img");
          img.decoding = "async";
          img.style.width = "100%";
          img.style.height = "100%";
          img.style.objectFit = objFit;
          img.style.display = "none";
          img.onerror = () => {
            img.style.display = "none";
            el.style.display = "none";
          };

          el.appendChild(video);
          el.appendChild(img);
          widgetsTargetEl.appendChild(el);
          this.widgetDomMap.set(w.id, {
            spec: w,
            el,
            innerEl: el,
            imgEl: img,
            videoEl: video,
            lastMediaSrc: "",
            lastMediaId: ""
          });
          continue;
        }

        if (w.kind === "Minimap") {
          const el = document.createElement("div");
          el.className = "stage-minimap";
          el.style.left = scaledPx(w.x);
          el.style.top = scaledPx(w.y);
          el.style.width = scaledPx(w.w);
          el.style.height = scaledPx(w.h);
          el.style.zIndex = zIdx;
          widgetsTargetEl.appendChild(el);
          this.widgetDomMap.set(w.id, { spec: w, el, innerEl: el });
          continue;
        }

        const el = document.createElement("div");
        el.className = "stage-widget";
        el.style.left = scaledPx(w.x);
        el.style.top = scaledPx(w.y);
        el.style.width = scaledPx(w.w);
        el.style.height = scaledPx(w.h);
        el.style.zIndex = zIdx;
        el.style.color = w.fontColor || "#ffffff";
        const safeFont = w.fontFamily ? String(w.fontFamily).replace(/[\\"]/g, "") : "";
        el.style.fontFamily = safeFont ? `"${safeFont}", "Bebas Neue", sans-serif` : `"Bebas Neue", sans-serif`;
        el.style.fontSize = scaledPx(w.fontSize || 60);
        el.style.fontWeight = w.bold ? "700" : "400";
        el.style.fontStyle = w.italic ? "italic" : "normal";
        el.style.textTransform = w.allCaps ? "uppercase" : "none";
        if (w.shadowEnabled) {
          const ox = scaledPx(w.shadowOffsetX || 0);
          const oy = scaledPx(w.shadowOffsetY || 0);
          const blur = scaledPx(Math.max(0, w.shadowBlur || 0));
          const col = w.shadowColor || "rgba(0, 0, 0, 0.7843)";
          el.style.textShadow = `${ox} ${oy} ${blur} ${col}`;
        } else {
          el.style.textShadow = "none";
        }
        applyQtAlignment(el, w.alignment);

        const inner = document.createElement("div");
        inner.className = "stage-widget-text-inner";
        el.appendChild(inner);
        widgetsTargetEl.appendChild(el);

        const record = { spec: w, el, innerEl: inner, lastRenderedText: null };
        this.widgetDomMap.set(w.id, record);
        if (w.kind === "timer") {
          this.timerDomEntries.push(record);
        }
      }
      this._syncTimerLoopState();
    }

    _applyState(stateMsg) {
      this.state = stateMsg;

      // Index timers by ID for local 60fps rendering
      this.timersById.clear();
      if (Array.isArray(stateMsg.timers)) {
        for (const t of stateMsg.timers) {
          if (t && t.id) {
            this.timersById.set(t.id, t);
          }
        }
      }

      if (!this.layout || this.layout.disabled) {
        return;
      }

      const clearFg = Boolean(stateMsg.clearForeground);
      const clearBg = Boolean(stateMsg.clearBackground);

      // Apply per-display Clear Background (black for opaque layouts, transparent for transparent layouts)
      const canvas = this.layout.canvas || {};
      const origBgColor = canvas.backgroundColor || "#000000";
      const normBg = String(origBgColor).trim().toLowerCase();
      const isTransparentBg =
        normBg === "transparent" ||
        normBg === "#00000000" ||
        /^rgba\(\s*\d+\s*,\s*\d+\s*,\s*\d+\s*,\s*0(?:\.0+)?\s*\)$/.test(normBg);
      this.canvasEl.style.backgroundColor = clearBg ? (isTransparentBg ? "transparent" : "#000000") : origBgColor;
      this._applyBackgroundMedia(canvas.backgroundImage || "", clearBg);

      for (const record of this.widgetDomMap.values()) {
        const kind = record.spec.kind;
        if (kind !== "timer") {
          record.el.style.visibility = clearFg ? "hidden" : "";
        }
        switch (kind) {
          case "slideImage": {
            const mediaId = clearFg ? "" : (stateMsg.foregroundImage || "");
            this._applyForegroundMedia(record, mediaId);
            break;
          }
          case "mainText": {
            const txt = stateMsg.slideText || "";
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt.endsWith("\n") ? (txt + "\u200B") : txt;
            }
            break;
          }
          case "nextText": {
            const txt = clearFg ? "" : (stateMsg.nextSlideText || "");
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt.endsWith("\n") ? (txt + "\u200B") : txt;
            }
            record.el.style.visibility = (!clearFg && txt) ? "visible" : "hidden";
            break;
          }
          case "SlideCount": {
            const txt = stateMsg.slideCount || "";
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt;
            }
            break;
          }
          case "GroupSlideCount": {
            const txt = stateMsg.groupSlideCount || "";
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt;
            }
            break;
          }
          case "ComponentName": {
            const txt = stateMsg.componentName || "";
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt;
            }
            break;
          }
          case "NextComponentName": {
            const txt = stateMsg.nextComponentName || "";
            if (record.lastRenderedText !== txt) {
              record.lastRenderedText = txt;
              record.innerEl.textContent = txt;
            }
            break;
          }
          case "ShowProgress":
            this._renderShowProgress(record.innerEl, stateMsg.showProgress);
            break;
          case "Minimap":
            this._renderMinimap(record.el, stateMsg.minimap);
            break;
          default:
            break;
        }
      }

      this._renderTimers(true);
    }

    _renderShowProgress(container, showProgress) {
      const items = showProgress && Array.isArray(showProgress.items) ? showProgress.items : [];
      const cached = container._cachedNames;
      const children = container.children;

      if (cached && cached.length === items.length && children.length === items.length) {
        let same = true;
        for (let i = 0; i < items.length; ++i) {
          if (cached[i] !== (items[i].name || "")) {
            same = false;
            break;
          }
        }
        if (same) {
          for (let i = 0; i < items.length; ++i) {
            children[i].classList.toggle("is-active", Boolean(items[i].isActive));
          }
          return;
        }
      }

      container.textContent = "";
      const names = new Array(items.length);
      const frag = document.createDocumentFragment();
      for (let i = 0; i < items.length; ++i) {
        const item = items[i];
        const name = item.name || "";
        names[i] = name;
        const line = document.createElement("span");
        line.className = item.isActive ? "show-progress-line is-active" : "show-progress-line";
        line.textContent = name;
        frag.appendChild(line);
      }
      container._cachedNames = names;
      container.appendChild(frag);
    }

    _renderMinimap(container, segments) {
      if (!Array.isArray(segments) || segments.length === 0) {
        if (container.childElementCount > 0) {
          container.textContent = "";
        }
        container._cachedColors = [];
        return;
      }

      const cached = container._cachedColors;
      const children = container.children;
      if (cached && cached.length === segments.length && children.length === segments.length) {
        let same = true;
        for (let i = 0; i < segments.length; ++i) {
          if (cached[i] !== (segments[i].color || "#2d2d2d")) {
            same = false;
            break;
          }
        }
        if (same) {
          for (let i = 0; i < segments.length; ++i) {
            children[i].classList.toggle("is-active", Boolean(segments[i].isActive));
          }
          return;
        }
      }

      container.textContent = "";
      const colors = new Array(segments.length);
      const frag = document.createDocumentFragment();
      for (let i = 0; i < segments.length; ++i) {
        const seg = segments[i];
        const color = seg.color || "#2d2d2d";
        colors[i] = color;
        const div = document.createElement("div");
        div.className = seg.isActive ? "minimap-segment is-active" : "minimap-segment";
        div.style.backgroundColor = color;
        frag.appendChild(div);
      }
      container._cachedColors = colors;
      container.appendChild(frag);
    }

    _computeTimerString(timer, nowMs) {
      if (!timer) return "";

      if (timer.type === "clock") {
        const { h, m, s } = getClockParts(nowMs, timer.timezone, timer.utcOffsetSec);
        return formatQtTimeString(timer.formatString, h, m, s);
      }

      if (timer.type === "stopwatch") {
        if (timer.state === "stopped" && !timer.visibleWhenStopped) {
          return "";
        }
        let elapsed = timer.accumulatedMs || 0;
        if (timer.state === "running") {
          elapsed += Math.max(0, nowMs - (timer.lastStartTimeEpoch || nowMs));
        }
        return formatDurationMs(elapsed);
      }

      if (timer.type === "countdownDuration") {
        if (timer.state === "expired") return "";
        if (timer.state === "stopped" && !timer.visibleWhenStopped) return "";
        let remaining = 0;
        if (timer.state === "running") {
          remaining = (timer.endEpochMs || 0) - nowMs;
        } else {
          remaining = (timer.durationMs || 0) - (timer.accumulatedMs || 0);
        }
        if (remaining <= 0) return "";
        return formatDurationMs(remaining);
      }

      if (timer.type === "countdownToTime") {
        if (timer.state !== "running") return "";
        const remaining = (timer.endEpochMs || 0) - nowMs;
        if (remaining <= 0) return "";
        return formatDurationMs(remaining);
      }

      return "";
    }

    _renderTimers(force) {
      if (this.timerDomEntries.length === 0) return;
      const nowMs = this.getSyncedHostNow();

      for (const entry of this.timerDomEntries) {
        const timer = this.timersById.get(entry.spec.timerId);
        const text = this._computeTimerString(timer, nowMs);
        if (force || entry.lastRenderedText !== text) {
          entry.lastRenderedText = text;
          entry.innerEl.textContent = text;
        }
      }
    }

    _syncTimerLoopState() {
      // Zero JS wakeups on Audience layouts without timers so 4K video playback runs purely on MediaCodec/SurfaceFlinger
      if (this.timerDomEntries.length === 0 || !this.layout || this.layout.disabled) {
        if (this._timerTickId !== null) {
          clearTimeout(this._timerTickId);
          this._timerTickId = null;
        }
        return;
      }
      if (this._timerTickId === null) {
        this._timerTickId = setTimeout(this._boundTick, 200);
      }
    }

    _tickLoop() {
      this._timerTickId = null;
      if (this.timerDomEntries.length === 0 || !this.layout || this.layout.disabled) {
        return;
      }
      this._renderTimers(false);
      this._timerTickId = setTimeout(this._boundTick, 200);
    }

    _showIdentify(msg) {
      this.identifyScreenEl.textContent = msg.screenName || "Stage";
      this.identifyDeviceEl.textContent = msg.deviceName || "";
      this.identifyHostEl.textContent = msg.host || "";
      this.identifyOverlayEl.hidden = false;

      if (this.identifyTimeoutId !== null) {
        clearTimeout(this.identifyTimeoutId);
      }
      const dur = typeof msg.durationMs === "number" && msg.durationMs > 0 ? msg.durationMs : 4000;
      this.identifyTimeoutId = setTimeout(() => {
        this.identifyOverlayEl.hidden = true;
        this.identifyTimeoutId = null;
      }, dur);
    }
  }

  // ── Transport Adapters ────────────────────────────────────────────────────

  function initCastV2Transport(renderer) {
    const context = window.cast.framework.CastReceiverContext.getInstance();

    context.addCustomMessageListener(STAGE_NAMESPACE, (event) => {
      const senderId = event.senderId;
      let payload = event.data;
      if (typeof payload === "string") {
        try {
          payload = JSON.parse(payload);
        } catch (_) {
          return;
        }
      }
      renderer.handleMessage(payload, (replyObj) => {
        context.sendCustomMessage(STAGE_NAMESPACE, senderId, replyObj);
      });
    });

    context.addEventListener(window.cast.framework.system.EventType.SENDER_CONNECTED, (event) => {
      if (event && event.senderId) {
        context.sendCustomMessage(STAGE_NAMESPACE, event.senderId, renderer.getHelloPayload());
      }
    });

    const options = new window.cast.framework.CastReceiverOptions();
    // Critical: prevent Google Cast's 5-minute idle kill when no <video> element is active
    options.disableIdleTimeout = true;
    options.maxInactivity = 3600;
    options.skipPlayersLoad = true; // Free RAM for 4K image textures by skipping unused Shaka/MPL bundles
    // Isolate CAF PlayerManager onto an off-DOM dummy <video> so it never hijacks our stage 4K <video> layers
    options.mediaElement = document.createElement("video");
    options.customNamespaces = {};
    options.customNamespaces[STAGE_NAMESPACE] = window.cast.framework.system.MessageType.JSON;

    context.start(options);
    renderer._initKeepAwake();
  }

  function initPostMessageTransport(renderer) {
    window.addEventListener("message", (event) => {
      const payload = event.data;
      if (!payload || typeof payload !== "object" || typeof payload.type !== "string") {
        return;
      }
      renderer.handleMessage(payload, (replyObj) => {
        if (event.source && typeof event.source.postMessage === "function") {
          event.source.postMessage(replyObj, "*");
        }
      });
    });

    if (window.parent && window.parent !== window) {
      window.parent.postMessage(renderer.getHelloPayload(), "*");
    }
  }

  function initWebSocketTransport(renderer) {
    const params = new URLSearchParams(window.location.search);
    const fsBtn = document.getElementById("fullscreen-btn");
    let fadeTimer = null;

    function updateFullscreenBtn() {
      if (!fsBtn) return;
      const isFs = Boolean(document.fullscreenElement || document.webkitFullscreenElement);
      const canFs = Boolean(document.documentElement.requestFullscreen || document.documentElement.webkitRequestFullscreen);
      fsBtn.hidden = isFs || !canFs;
      if (!fsBtn.hidden) {
        fsBtn.classList.remove("is-faded");
        if (fadeTimer) clearTimeout(fadeTimer);
        fadeTimer = setTimeout(() => fsBtn.classList.add("is-faded"), 4000);
      }
    }

    if (fsBtn) {
      fsBtn.addEventListener("click", () => {
        renderer._pulseKeepAwake();
        const el = document.documentElement;
        if (el.requestFullscreen) el.requestFullscreen().catch(() => {});
        else if (el.webkitRequestFullscreen) el.webkitRequestFullscreen();
      });
      document.addEventListener("fullscreenchange", updateFullscreenBtn);
      document.addEventListener("webkitfullscreenchange", updateFullscreenBtn);
      window.addEventListener("pointerdown", () => {
        renderer._pulseKeepAwake();
        updateFullscreenBtn();
      });
      window.addEventListener("mousemove", updateFullscreenBtn);
      updateFullscreenBtn();
    }

    renderer.useHttpMedia = true;
    renderer._initKeepAwake();

    let backoffMs = 1000;
    let activeSocket = null;
    let activeScreen = params.get("screen");

    function connectToScreen(screenName) {
      activeScreen = screenName;
      if (renderer.screenPickerEl) {
        renderer.screenPickerEl.hidden = true;
      }
      renderer.showWaiting(`Connecting to "${screenName}"...`);

      const wsProto = window.location.protocol === "https:" ? "wss:" : "ws:";
      const wsUrl = `${wsProto}//${window.location.host}/ws?screen=${encodeURIComponent(screenName)}`;

      try {
        activeSocket = new WebSocket(wsUrl);
      } catch (_) {
        scheduleReconnect();
        return;
      }

      activeSocket.addEventListener("open", () => {
        backoffMs = 1000;
        activeSocket.send(JSON.stringify(renderer.getHelloPayload()));
      });

      activeSocket.addEventListener("message", (event) => {
        let payload;
        try {
          payload = JSON.parse(event.data);
        } catch (_) {
          return;
        }
        renderer.handleMessage(payload, (replyObj) => {
          if (activeSocket && activeSocket.readyState === WebSocket.OPEN) {
            activeSocket.send(JSON.stringify(replyObj));
          }
        });
      });

      activeSocket.addEventListener("close", () => {
        renderer.showWaiting(`Reconnecting to "${activeScreen}"...`);
        scheduleReconnect();
      });

      activeSocket.addEventListener("error", () => {
        if (activeSocket) {
          try { activeSocket.close(); } catch (_) {}
        }
      });
    }

    function scheduleReconnect() {
      const delay = backoffMs;
      backoffMs = Math.min(backoffMs * 2, 5000);
      setTimeout(() => {
        if (activeScreen) {
          connectToScreen(activeScreen);
        }
      }, delay);
    }

    if (activeScreen && activeScreen.trim() !== "") {
      connectToScreen(activeScreen.trim());
      return;
    }

    // No ?screen= specified -> fetch available web-enabled screens from FOHMedia
    renderer.showWaiting("Select a display screen:");
    fetch("/api/screens")
      .then((r) => r.json())
      .then((data) => {
        const screens = Array.isArray(data.screens) ? data.screens : [];
        if (screens.length === 1) {
          connectToScreen(screens[0]);
          return;
        }
        if (screens.length === 0) {
          connectToScreen("Stage");
          return;
        }
        if (renderer.screenPickerEl) {
          renderer.screenPickerEl.textContent = "";
          for (const name of screens) {
            const btn = document.createElement("button");
            btn.type = "button";
            btn.className = "screen-pick-btn";
            btn.textContent = name;
            btn.addEventListener("click", () => {
              const url = new URL(window.location.href);
              url.searchParams.set("screen", name);
              window.history.replaceState({}, "", url.toString());
              connectToScreen(name);
            });
            renderer.screenPickerEl.appendChild(btn);
          }
          renderer.screenPickerEl.hidden = false;
        }
      })
      .catch(() => {
        connectToScreen("Stage");
      });
  }

  // Boot
  const renderer = new StageRenderer();
  window.fohStageRenderer = renderer;

  const params = new URLSearchParams(window.location.search);
  const isLocalWebClient = params.has("screen") || window.location.protocol === "http:";
  const hasCastSdk = Boolean(window.cast && window.cast.framework && window.cast.framework.CastReceiverContext);

  if (window.parent !== window) {
    initPostMessageTransport(renderer);
  } else if (hasCastSdk && !isLocalWebClient) {
    try {
      initCastV2Transport(renderer);
    } catch (err) {
      console.warn("CastReceiverContext start failed, falling back to WebSocket transport:", err);
      initWebSocketTransport(renderer);
    }
  } else {
    initWebSocketTransport(renderer);
  }
})();

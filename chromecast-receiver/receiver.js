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

  function getClockParts(epochMs, timezone, utcOffsetSec) {
    if (timezone) {
      try {
        const fmt = new Intl.DateTimeFormat("en-US", {
          timeZone: timezone,
          hourCycle: "h23",
          hour: "2-digit",
          minute: "2-digit",
          second: "2-digit"
        });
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
    const binary = atob(b64);
    const bytes = new Uint8Array(binary.length);
    for (let i = 0; i < binary.length; i++) {
      bytes[i] = binary.charCodeAt(i);
    }
    return bytes;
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
      this._bgImgGen = 0;
      this.pendingMediaChunks = new Map();
      this.mediaBlobUrls = new Map(); // LRU-capped at 24 Blob URLs (revoked on eviction)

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

      this._boundTick = this._tickLoop.bind(this);
      requestAnimationFrame(this._boundTick);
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
          this._handleFontChunk(msg);
          break;
        }
        case "media_chunk": {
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

    showWaiting(statusText) {
      this.layout = null;
      this.pendingMediaChunks.clear();
      this.canvasEl.style.display = "none";
      this.waitingEl.style.display = "flex";
      if (this.waitingStatusEl && statusText) {
        this.waitingStatusEl.textContent = statusText;
      }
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
            });
          }
        } catch (_) {
          // Ignore if unsupported or blocked; hidden video loop below provides fallback
        }
      };
      this._requestWakeLock();
      document.addEventListener("visibilitychange", () => {
        if (document.visibilityState === "visible" && !this._wakeLock) {
          this._requestWakeLock();
        }
      });

      // Layer 2: Invisible 2x2 1-fps silent canvas->video stream so Android TV / Google TV
      // MediaShell treats the Cast session as active video playback and suppresses Ambient Mode.
      try {
        const c = document.createElement("canvas");
        c.width = 2;
        c.height = 2;
        const ctx = c.getContext("2d");
        this._keepAwakeCtx = ctx;
        this._keepAwakeToggle = false;
        const drawTick = () => {
          if (!ctx) return;
          this._keepAwakeToggle = !this._keepAwakeToggle;
          ctx.fillStyle = this._keepAwakeToggle ? "#000000" : "#010101";
          ctx.fillRect(0, 0, 2, 2);
        };
        drawTick();
        setInterval(drawTick, 5000);

        if (typeof c.captureStream === "function") {
          const video = document.createElement("video");
          video.muted = true;
          video.autoplay = true;
          video.playsInline = true;
          video.setAttribute("aria-hidden", "true");
          video.style.cssText = "position:fixed;width:1px;height:1px;opacity:0.001;pointer-events:none;bottom:0;right:0;z-index:-1;";
          video.srcObject = c.captureStream(1);
          document.body.appendChild(video);
          this._keepAwakeVideo = video;
          const playPromise = video.play();
          if (playPromise && typeof playPromise.catch === "function") {
            playPromise.catch(() => {});
          }
        }
      } catch (_) {
        // Non-fatal if captureStream is unavailable
      }
    }

    _pulseKeepAwake() {
      if (!this._wakeLock && typeof this._requestWakeLock === "function") {
        this._requestWakeLock();
      }
      if (this._keepAwakeVideo && this._keepAwakeVideo.paused) {
        const p = this._keepAwakeVideo.play();
        if (p && typeof p.catch === "function") p.catch(() => {});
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

    _resolveMediaSrc(mediaId) {
      if (!mediaId) return "";
      if (this.useHttpMedia) {
        return this._encodeMediaUrl(mediaId);
      }
      if (this.mediaBlobUrls.has(mediaId)) {
        const url = this.mediaBlobUrls.get(mediaId);
        // Touch LRU
        this.mediaBlobUrls.delete(mediaId);
        this.mediaBlobUrls.set(mediaId, url);
        return url;
      }
      return "";
    }

    _handleMediaChunk(msg) {
      const mediaId = msg.mediaId;
      if (!mediaId) return;

      const total = msg.totalChunks === undefined ? 1 : msg.totalChunks;
      const idx = msg.chunkIndex === undefined ? 0 : msg.chunkIndex;
      if (!Number.isInteger(total) || total <= 0 || total > 1024 ||
          !Number.isInteger(idx) || idx < 0 || idx >= total) {
        return;
      }

      let entry = this.pendingMediaChunks.get(mediaId);
      if (!entry || entry.total !== total) {
        entry = {
          mimeType: msg.mimeType || "image/jpeg",
          total,
          byteChunks: new Array(total),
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

      if (entry.byteChunks[idx] === undefined) {
        try {
          entry.byteChunks[idx] = base64ToUint8Array(msg.data || "");
          entry.received++;
        } catch (err) {
          console.warn("FOHMedia Receiver: Invalid base64 media chunk", mediaId, idx, err);
          this.pendingMediaChunks.delete(mediaId);
          return;
        }
      }

      if (entry.received >= entry.total) {
        this.pendingMediaChunks.delete(mediaId);
        try {
          const blob = new Blob(entry.byteChunks, { type: entry.mimeType });
          const blobUrl = URL.createObjectURL(blob);

          if (this.mediaBlobUrls.has(mediaId)) {
            URL.revokeObjectURL(this.mediaBlobUrls.get(mediaId));
            this.mediaBlobUrls.delete(mediaId);
          }
          this.mediaBlobUrls.set(mediaId, blobUrl);

          const activeBgId = (this.layout && this.layout.canvas && this.layout.canvas.backgroundImage) || "";
          const activeFgId = (this.state && this.state.foregroundImage) || "";
          if (this.mediaBlobUrls.size > 24) {
            for (const key of this.mediaBlobUrls.keys()) {
              if (this.mediaBlobUrls.size <= 24) break;
              if (key === mediaId || key === activeBgId || key === activeFgId) continue;
              URL.revokeObjectURL(this.mediaBlobUrls.get(key));
              this.mediaBlobUrls.delete(key);
            }
          }

          // Refresh any active background or slideImage elements referencing this mediaId
          if (this.layout && !this.layout.disabled) {
            if (activeBgId === mediaId && this.bgImageEl) {
              this._bgImgGen = (this._bgImgGen || 0) + 1;
              const gen = this._bgImgGen;
              const targetBgEl = this.bgImageEl;
              const hasCurrentBg =
                targetBgEl.style.display === "block" &&
                targetBgEl.complete &&
                targetBgEl.naturalWidth > 0;
              const commitBg = () => {
                if (this._bgImgGen !== gen || this.bgImageEl !== targetBgEl) return;
                targetBgEl.src = blobUrl;
                const bgCleared = Boolean(this.state && this.state.clearBackground);
                targetBgEl.style.display = bgCleared ? "none" : "block";
              };
              if (hasCurrentBg) {
                const pre = new Image();
                pre.onload = () => {
                  if (typeof pre.decode === "function") {
                    pre.decode().then(commitBg, commitBg);
                  } else {
                    commitBg();
                  }
                };
                pre.onerror = commitBg;
                pre.src = blobUrl;
              } else {
                commitBg();
              }
            }
          }
          if (activeFgId === mediaId) {
            for (const record of this.widgetDomMap.values()) {
              if (record.spec.kind === "slideImage" && record.imgEl) {
                record.lastMediaSrc = blobUrl;
                record._imgGen = (record._imgGen || 0) + 1;
                const gen = record._imgGen;
                const hasCurrent =
                  record.imgEl.style.display === "block" &&
                  record.imgEl.complete &&
                  record.imgEl.naturalWidth > 0;
                if (hasCurrent) {
                  const pre = new Image();
                  const commit = () => {
                    if (record._imgGen !== gen) return;
                    record.imgEl.src = blobUrl;
                    record.imgEl.style.display = "block";
                    record.el.style.display = "block";
                  };
                  pre.onload = () => {
                    if (typeof pre.decode === "function") {
                      pre.decode().then(commit, commit);
                    } else {
                      commit();
                    }
                  };
                  pre.onerror = commit;
                  pre.src = blobUrl;
                } else {
                  record.imgEl.src = blobUrl;
                  record.imgEl.style.display = "block";
                  record.el.style.display = "block";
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
      this.layout = layoutMsg;
      const canvas = layoutMsg.canvas || {};
      this.canvasWidth = canvas.width > 0 ? canvas.width : 1920;
      this.canvasHeight = canvas.height > 0 ? canvas.height : 1080;

      this.canvasEl.style.backgroundColor = canvas.backgroundColor || "#000000";
      this.canvasEl.style.display = "block";
      this.waitingEl.style.display = "none";
      this.updateScale();

      // Rebuild widget DOM from scratch (stateless)
      this.canvasEl.textContent = "";
      this.widgetDomMap.clear();
      this.timerDomEntries = [];
      this.bgImageEl = null;
      this._bgImgGen = (this._bgImgGen || 0) + 1;

      if (layoutMsg.disabled) {
        return;
      }

      // Dedicated layout fixed background image layer (z-index: 0, avoiding z-index: -1 + isolation: isolate)
      const bgMediaId = canvas.backgroundImage || "";
      if (bgMediaId) {
        const bgImg = document.createElement("img");
        bgImg.className = "layout-bg-image";
        bgImg.decoding = "async";
        bgImg.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;object-fit:cover;z-index:0;pointer-events:none;";
        bgImg.onerror = () => { bgImg.style.display = "none"; };
        const bgSrc = this._resolveMediaSrc(bgMediaId);
        if (bgSrc) {
          bgImg.src = bgSrc;
          bgImg.style.display = "block";
        } else {
          bgImg.style.display = "none";
        }
        this.canvasEl.appendChild(bgImg);
        this.bgImageEl = bgImg;
      }

      const widgets = Array.isArray(layoutMsg.widgets) ? layoutMsg.widgets : [];
      let minWidgetZ = 0;
      for (const w of widgets) {
        if (typeof w.z === "number" && w.z < minWidgetZ) {
          minWidgetZ = w.z;
        }
      }
      const zOffset = 1 - minWidgetZ; // Guarantees all widgets stay at z-index >= 1 above bgImg (z-index 0)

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

          const img = document.createElement("img");
          img.decoding = "async";
          img.style.width = "100%";
          img.style.height = "100%";
          img.style.display = "none";
          img.onerror = () => {
            img.style.display = "none";
            el.style.display = "none";
          };
          if (w.fitMode === "fill") img.style.objectFit = "cover";
          else if (w.fitMode === "stretch") img.style.objectFit = "fill";
          else img.style.objectFit = "contain";

          el.appendChild(img);
          this.canvasEl.appendChild(el);
          this.widgetDomMap.set(w.id, { spec: w, el, innerEl: el, imgEl: img, lastMediaSrc: "" });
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
          this.canvasEl.appendChild(el);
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
        this.canvasEl.appendChild(el);

        const record = { spec: w, el, innerEl: inner, lastRenderedText: null };
        this.widgetDomMap.set(w.id, record);
        if (w.kind === "timer") {
          this.timerDomEntries.push(record);
        }
      }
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
      if (this.bgImageEl) {
        if (clearBg) {
          this.bgImageEl.style.display = "none";
        } else if (this.bgImageEl.getAttribute("src")) {
          this.bgImageEl.style.display = "block";
        }
      }

      for (const record of this.widgetDomMap.values()) {
        const kind = record.spec.kind;
        if (kind !== "timer") {
          record.el.style.visibility = clearFg ? "hidden" : "";
        }
        switch (kind) {
          case "slideImage": {
            const mediaId = clearFg ? "" : (stateMsg.foregroundImage || "");
            const src = mediaId ? this._resolveMediaSrc(mediaId) : "";
            if (record.imgEl) {
              if (!mediaId) {
                record._imgGen = (record._imgGen || 0) + 1;
                record.imgEl.style.display = "none";
                record.el.style.display = "none";
                record.imgEl.removeAttribute("src");
                record.lastMediaSrc = "";
              } else if (src) {
                if (record.lastMediaSrc !== src) {
                  record.lastMediaSrc = src;
                  record._imgGen = (record._imgGen || 0) + 1;
                  const gen = record._imgGen;
                  const hasCurrent =
                    record.imgEl.style.display === "block" &&
                    record.imgEl.complete &&
                    record.imgEl.naturalWidth > 0;
                  if (hasCurrent) {
                    const pre = new Image();
                    const commit = () => {
                      if (record._imgGen !== gen) return;
                      record.imgEl.src = src;
                      record.imgEl.style.display = "block";
                      record.el.style.display = "block";
                    };
                    pre.onload = () => {
                      if (typeof pre.decode === "function") {
                        pre.decode().then(commit, commit);
                      } else {
                        commit();
                      }
                    };
                    pre.onerror = commit;
                    pre.src = src;
                  } else {
                    record.imgEl.src = src;
                    record.imgEl.style.display = "block";
                    record.el.style.display = "block";
                  }
                } else {
                  record.imgEl.style.display = "block";
                  record.el.style.display = "block";
                }
              }
              // If mediaId is non-empty but src is empty (CastV2 chunks still in transit),
              // keep the outgoing image visible instead of flashing black until chunks arrive.
            }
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

    _tickLoop() {
      this._renderTimers(false);
      requestAnimationFrame(this._boundTick);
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

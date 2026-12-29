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

  function hexByte(b) {
    return (b & 0xff).toString(16).padStart(2, "0");
  }

  function uint8ArraysEqual(a, b) {
    if (!a || !b || a.byteLength !== b.byteLength) return false;
    for (let i = 0; i < a.byteLength; i++) {
      if (a[i] !== b[i]) return false;
    }
    return true;
  }

  /**
   * Parses a W3C MSE fragmented MP4 (`ftyp + moov + moof + mdat`) produced by `encodeStillImageToMp4()`.
   * Returns `{ codec, initBytes, mediaBytes, fullBytes }` when valid and supported by `MediaSource`,
   * or `null` for regular non-fragmented MP4s / environments without MSE.
   */
  function parseFmp4Segments(bytes) {
    if (!(bytes instanceof Uint8Array) || bytes.byteLength < 64) return null;
    if (typeof MediaSource !== "function" || typeof MediaSource.isTypeSupported !== "function") {
      return null;
    }

    let pos = 0;
    let moovStart = -1;
    let moovEnd = -1;
    let moofStart = -1;
    let mdatEnd = -1;
    const len = bytes.byteLength;

    while (pos + 8 <= len) {
      const boxSize =
        ((bytes[pos] << 24) >>> 0) +
        ((bytes[pos + 1] << 16) >>> 0) +
        ((bytes[pos + 2] << 8) >>> 0) +
        (bytes[pos + 3] >>> 0);
      if (boxSize < 8 || pos + boxSize > len) break;

      const c0 = bytes[pos + 4];
      const c1 = bytes[pos + 5];
      const c2 = bytes[pos + 6];
      const c3 = bytes[pos + 7];
      // 'moov' = 0x6d 0x6f 0x6f 0x76
      if (c0 === 0x6d && c1 === 0x6f && c2 === 0x6f && c3 === 0x76) {
        moovStart = pos;
        moovEnd = pos + boxSize;
      } else if (c0 === 0x6d && c1 === 0x6f && c2 === 0x6f && c3 === 0x66) {
        // 'moof' = 0x6d 0x6f 0x6f 0x66
        if (moofStart < 0) moofStart = pos;
      } else if (c0 === 0x6d && c1 === 0x64 && c2 === 0x61 && c3 === 0x74) {
        // 'mdat' = 0x6d 0x64 0x61 0x74
        if (moofStart >= 0) mdatEnd = pos + boxSize;
      }
      pos += boxSize;
    }

    if (moovStart < 0 || moofStart <= 0 || mdatEnd <= moofStart) {
      return null;
    }

    // Locate 'avcC' inside `moov` to build exact RFC-6381 `avc1.PPCCLL` codec string
    let codec = 'video/mp4; codecs="avc1.640033"';
    for (let i = moovStart + 8; i + 8 <= moovEnd; i++) {
      if (bytes[i] === 0x61 && bytes[i + 1] === 0x76 && bytes[i + 2] === 0x63 && bytes[i + 3] === 0x43) {
        const ver = bytes[i + 4];
        if (ver === 1) {
          const prof = hexByte(bytes[i + 5]);
          const compat = hexByte(bytes[i + 6]);
          const level = hexByte(bytes[i + 7]);
          codec = `video/mp4; codecs="avc1.${prof}${compat}${level}"`;
          break;
        }
      }
    }

    if (!MediaSource.isTypeSupported(codec)) {
      const genericHigh = 'video/mp4; codecs="avc1.640033"';
      if (!MediaSource.isTypeSupported(genericHigh)) {
        return null;
      }
      codec = genericHigh;
    }

    return {
      codec,
      initBytes: bytes.subarray(0, moofStart),
      mediaBytes: bytes.subarray(moofStart, mdatEnd),
      fullBytes: mdatEnd === len ? bytes : bytes.subarray(0, mdatEnd)
    };
  }

  async function decodeBase64ChunksToUint8Array(b64Chunks, blobFallback) {
    if (blobFallback && typeof blobFallback.arrayBuffer === "function") {
      try {
        const ab = await blobFallback.arrayBuffer();
        return new Uint8Array(ab);
      } catch (_) {}
    }
    const parts = new Array(b64Chunks.length);
    let totalBytes = 0;
    for (let i = 0; i < b64Chunks.length; i++) {
      const arr = base64ToUint8Array(b64Chunks[i] || "");
      parts[i] = arr;
      totalBytes += arr.byteLength;
    }
    const out = new Uint8Array(totalBytes);
    let offset = 0;
    for (const p of parts) {
      out.set(p, offset);
      offset += p.byteLength;
    }
    return out;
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
      this.bgVideoEls = [];
      this.bgMseChannel = null;
      this.bgFreezeCanvasEl = null;
      this.activeBgVideoIdx = -1;
      this.standbyBgVideoIdx = -1;
      this.activeBgMode = "none";
      this.displayedBgSrc = "";
      this.displayedBgMediaId = "";
      this.targetBgSrc = "";
      this.targetBgMediaId = "";
      this._bgMediaGen = 0;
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

    _createStageVideoElement(className, objectFit) {
      const vid = document.createElement("video");
      if (className) {
        vid.className = className;
      }
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      vid.disableRemotePlayback = true;
      vid.setAttribute("muted", "");
      vid.setAttribute("disableremoteplayback", "");
      vid.playsInline = true;
      vid.setAttribute("playsinline", "");
      vid.preload = "auto";
      vid.loop = false;
      vid.style.cssText =
        `position:absolute;left:0;top:0;width:100%;height:100%;object-fit:${objectFit || "cover"};` +
        "z-index:0;opacity:0;pointer-events:none;display:none;";
      vid._loadedSrc = "";
      vid._rvfcHandle = null;
      vid._readyCleanup = null;
      return vid;
    }

    _disarmVideoReadyWait(vid) {
      if (!vid) return;
      if (vid._rvfcHandle !== null && vid._rvfcHandle !== undefined) {
        if (typeof vid.cancelVideoFrameCallback === "function") {
          try { vid.cancelVideoFrameCallback(vid._rvfcHandle); } catch (_) {}
        }
        vid._rvfcHandle = null;
      }
      if (typeof vid._readyCleanup === "function") {
        const fn = vid._readyCleanup;
        vid._readyCleanup = null;
        fn();
      }
    }

    _resetVideoElement(vid) {
      if (!vid) return;
      this._disarmVideoReadyWait(vid);
      if (!vid.paused) {
        try { vid.pause(); } catch (_) {}
      }
      if (vid.style.display !== "none") {
        vid.style.display = "none";
      }
      vid.style.opacity = "0";
      if (vid._loadedSrc || vid.getAttribute("src") !== null) {
        vid._loadedSrc = "";
        vid.removeAttribute("src");
        try { vid.load(); } catch (_) {}
      }
    }

    _armVideoFirstFrame(vid, onFrameReady, onDecodeError, contentionTimeoutMs) {
      this._disarmVideoReadyWait(vid);
      let settled = false;
      let backupTimer = null;
      let contentionTimer = null;
      let raf1 = null;
      let raf2 = null;
      const hasRvfc = (typeof vid.requestVideoFrameCallback === "function");

      const finish = () => {
        if (settled) return;
        settled = true;
        this._disarmVideoReadyWait(vid);
        onFrameReady();
      };

      const fail = (reason) => {
        if (settled) return;
        settled = true;
        this._disarmVideoReadyWait(vid);
        if (typeof onDecodeError === "function") {
          onDecodeError(reason);
        }
      };

      if (hasRvfc) {
        vid._rvfcHandle = vid.requestVideoFrameCallback(() => finish());
      }

      const onFrameData = () => {
        if (settled || vid.readyState < 2) return;
        if (contentionTimer !== null) {
          clearTimeout(contentionTimer);
          contentionTimer = null;
        }
        if (!hasRvfc) {
          if (typeof requestAnimationFrame === "function") {
            if (raf1 === null) {
              raf1 = requestAnimationFrame(() => {
                raf2 = requestAnimationFrame(() => finish());
              });
            }
          } else {
            finish();
          }
        } else if (backupTimer === null) {
          // True fallback only if an embedded WebView never dispatches requestVideoFrameCallback
          backupTimer = setTimeout(() => finish(), 600);
        }
      };

      const onError = () => fail("error");

      vid.addEventListener("loadeddata", onFrameData);
      vid.addEventListener("canplay", onFrameData);
      vid.addEventListener("playing", onFrameData);
      vid.addEventListener("ended", onFrameData);
      vid.addEventListener("error", onError);

      if (contentionTimeoutMs > 0 && typeof onDecodeError === "function") {
        contentionTimer = setTimeout(() => {
          if (!settled && vid.readyState < 2) {
            fail("timeout");
          }
        }, contentionTimeoutMs);
      }

      vid._readyCleanup = () => {
        vid.removeEventListener("loadeddata", onFrameData);
        vid.removeEventListener("canplay", onFrameData);
        vid.removeEventListener("playing", onFrameData);
        vid.removeEventListener("ended", onFrameData);
        vid.removeEventListener("error", onError);
        if (backupTimer !== null) {
          clearTimeout(backupTimer);
          backupTimer = null;
        }
        if (contentionTimer !== null) {
          clearTimeout(contentionTimer);
          contentionTimer = null;
        }
        if (raf1 !== null && typeof cancelAnimationFrame === "function") {
          cancelAnimationFrame(raf1);
          raf1 = null;
        }
        if (raf2 !== null && typeof cancelAnimationFrame === "function") {
          cancelAnimationFrame(raf2);
          raf2 = null;
        }
      };
    }

    _snapshotVideoToCanvas(videoEl, canvasEl, objectFit) {
      if (!videoEl || !canvasEl || videoEl.readyState < 2 || !(videoEl.videoWidth > 0) || !(videoEl.videoHeight > 0)) {
        return false;
      }
      try {
        const hostEl = canvasEl.parentElement || this.canvasEl;
        const rect = (hostEl && typeof hostEl.getBoundingClientRect === "function")
          ? hostEl.getBoundingClientRect()
          : null;
        const dpr = (window.devicePixelRatio && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
        const boxW = Math.max(2, Math.min(3840, Math.round(((rect && rect.width) || this.canvasWidth || 1920) * dpr)));
        const boxH = Math.max(2, Math.min(2160, Math.round(((rect && rect.height) || this.canvasHeight || 1080) * dpr)));
        canvasEl.width = boxW;
        canvasEl.height = boxH;
        const ctx = canvasEl.getContext("2d");
        if (!ctx) return false;
        ctx.clearRect(0, 0, boxW, boxH);

        const vw = videoEl.videoWidth;
        const vh = videoEl.videoHeight;
        if (objectFit === "fill") {
          ctx.drawImage(videoEl, 0, 0, boxW, boxH);
        } else if (objectFit === "cover") {
          const scale = Math.max(boxW / vw, boxH / vh);
          const dw = vw * scale;
          const dh = vh * scale;
          ctx.drawImage(videoEl, (boxW - dw) * 0.5, (boxH - dh) * 0.5, dw, dh);
        } else {
          const scale = Math.min(boxW / vw, boxH / vh);
          const dw = vw * scale;
          const dh = vh * scale;
          ctx.drawImage(videoEl, (boxW - dw) * 0.5, (boxH - dh) * 0.5, dw, dh);
        }
        return true;
      } catch (_) {
        return false;
      }
    }

    _hideFreezeCanvas(canvasEl) {
      if (!canvasEl) return;
      if (canvasEl.style.display !== "none") {
        canvasEl.style.display = "none";
      }
      if (canvasEl.width > 1 || canvasEl.height > 1) {
        canvasEl.width = 1;
        canvasEl.height = 1;
      }
    }

    _createMseChannel(videoEl) {
      return {
        videoEl,
        mediaSource: null,
        sourceBuffer: null,
        objectUrl: "",
        lastInitBytes: null,
        lastCodec: "",
        activeMediaId: "",
        pendingItem: null,
        failed: false
      };
    }

    _teardownMseChannel(mse) {
      if (!mse) return;
      mse.pendingItem = null;
      mse.activeMediaId = "";
      mse.lastInitBytes = null;
      mse.lastCodec = "";
      mse.failed = false;
      if (mse.sourceBuffer) {
        mse.sourceBuffer.onupdateend = null;
        mse.sourceBuffer.onerror = null;
        mse.sourceBuffer = null;
      }
      if (mse.mediaSource) {
        mse.mediaSource.onsourceopen = null;
        mse.mediaSource = null;
      }
      if (mse.videoEl) {
        this._resetVideoElement(mse.videoEl);
      }
      if (mse.objectUrl) {
        try { URL.revokeObjectURL(mse.objectUrl); } catch (_) {}
        mse.objectUrl = "";
      }
    }

    /**
     * Appends a fragmented 4K still-image fMP4 onto ONE persistent open `MediaSource` `<video>` stream.
     * - Never calls `endOfStream()`, so `vid.ended` never fires and Android TV never demotes the 4K underlay.
     * - Appends pure `moof + mdat` (skipping `ftyp + moov`) whenever resolution/SPS matches, avoiding
     *   `DemuxerStream::kConfigChanged`, `MediaCodec` re-allocation, or dual-`<video>` plane handoff flicker.
     */
    _pushStillToMseChannel(mse, mediaId, fmp4, zIndexStr, hasOtherLayerVisible, onFirstFrameReady, onFallbackNeeded) {
      if (!mse || !mse.videoEl || !fmp4) return false;
      const vid = mse.videoEl;

      const drainMseQueue = () => {
        if (mse.failed || !mse.mediaSource || mse.mediaSource.readyState !== "open") {
          return;
        }
        let sb = mse.sourceBuffer;
        if (!sb) {
          if (!mse.pendingItem) return;
          try {
            sb = mse.mediaSource.addSourceBuffer(mse.pendingItem.fmp4.codec);
            sb.mode = "sequence";
            mse.lastCodec = mse.pendingItem.fmp4.codec;
            mse.sourceBuffer = sb;
          } catch (err) {
            console.warn("FOHMedia Receiver: MSE addSourceBuffer failed, falling back to Blob", err);
            const fallbackFn = mse.pendingItem ? mse.pendingItem.onFallbackNeeded : null;
            this._teardownMseChannel(mse);
            mse.failed = true;
            if (typeof fallbackFn === "function") fallbackFn();
            return;
          }

          sb.onupdateend = () => {
            if (mse.failed || mse.sourceBuffer !== sb) return;
            if (vid.paused) {
              const p = vid.play();
              if (p && typeof p.catch === "function") p.catch(() => {});
            }
            // Only snap playhead forward if rapid button mashing queued >2 segments ahead;
            // normal slide advances glide across the 0.30s live edge with zero seek/flush.
            if (!mse.pendingItem && sb.buffered && sb.buffered.length > 0) {
              const bufEnd = sb.buffered.end(sb.buffered.length - 1);
              if ((bufEnd - vid.currentTime) > 0.75) {
                try { vid.currentTime = Math.max(0, bufEnd - 0.28); } catch (_) {}
              }
            }
            drainMseQueue();
          };

          sb.onerror = () => {
            if (mse.failed) return;
            console.warn("FOHMedia Receiver: MSE SourceBuffer error, falling back to Blob");
            const fallbackFn = mse.pendingItem ? mse.pendingItem.onFallbackNeeded : onFallbackNeeded;
            this._teardownMseChannel(mse);
            mse.failed = true;
            if (typeof fallbackFn === "function") fallbackFn();
          };
        }

        if (sb.updating) {
          return;
        }

        if (!mse.pendingItem) {
          // Prune played history >3s behind currentTime so cycling through slides thousands of times uses flat RAM
          if (vid.currentTime > 12.0 && sb.buffered && sb.buffered.length > 0) {
            const start0 = sb.buffered.start(0);
            const pruneEnd = vid.currentTime - 3.0;
            if ((pruneEnd - start0) > 6.0) {
              try { sb.remove(start0, pruneEnd); } catch (_) {}
            }
          }
          return;
        }

        const item = mse.pendingItem;
        mse.pendingItem = null;

        try {
          const sameInit = uint8ArraysEqual(mse.lastInitBytes, item.fmp4.initBytes);
          if (!sameInit) {
            if (mse.lastCodec && mse.lastCodec !== item.fmp4.codec && typeof sb.changeType === "function") {
              try {
                sb.changeType(item.fmp4.codec);
                mse.lastCodec = item.fmp4.codec;
              } catch (_) {}
            }
            sb.appendBuffer(item.fmp4.fullBytes);
            mse.lastInitBytes = item.fmp4.initBytes;
          } else {
            sb.appendBuffer(item.fmp4.mediaBytes);
          }
        } catch (err) {
          console.warn("FOHMedia Receiver: MSE appendBuffer failed, falling back to Blob", err);
          this._teardownMseChannel(mse);
          mse.failed = true;
          if (typeof item.onFallbackNeeded === "function") item.onFallbackNeeded();
        }
      };

      // Case A: Persistent MSE stream is ALREADY live and visible on the 4K hardware underlay!
      if (mse.mediaSource && !mse.failed && mse.mediaSource.readyState !== "ended" && !hasOtherLayerVisible) {
        this._yieldKeepAwakeVideoNow();
        vid.style.zIndex = zIndexStr;
        vid.style.opacity = "1";
        vid.style.display = "block";
        if (mse.activeMediaId === mediaId && !mse.pendingItem) {
          if (vid.paused) {
            const p = vid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          }
          if (typeof onFirstFrameReady === "function") onFirstFrameReady();
          return true;
        }
        mse.activeMediaId = mediaId;
        mse.pendingItem = { mediaId, fmp4, onFallbackNeeded };
        drainMseQueue();
        if (typeof onFirstFrameReady === "function") onFirstFrameReady();
        return true;
      }

      // Case B: Opening MSE stream from cold start OR transitioning from a non-MSE layer (e.g. PNG <img> or real video)
      this._teardownMseChannel(mse);
      const ms = new MediaSource();
      const objUrl = URL.createObjectURL(ms);
      mse.mediaSource = ms;
      mse.objectUrl = objUrl;
      mse.activeMediaId = mediaId;
      mse.pendingItem = { mediaId, fmp4, onFallbackNeeded };

      this._yieldKeepAwakeVideoNow();
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      vid.loop = false;

      if (hasOtherLayerVisible) {
        // Hold outgoing non-MSE layer visible until MSE decodes Frame 0, then hand off cleanly
        vid.style.zIndex = "1";
        vid.style.opacity = "0.004";
        vid.style.display = "block";
        this._armVideoFirstFrame(
          vid,
          () => {
            if (mse.mediaSource !== ms) return;
            vid.style.zIndex = zIndexStr;
            vid.style.opacity = "1";
            vid.style.display = "block";
            if (typeof onFirstFrameReady === "function") onFirstFrameReady();
          },
          () => {
            if (mse.mediaSource !== ms) return;
            this._teardownMseChannel(mse);
            mse.failed = true;
            if (typeof onFallbackNeeded === "function") onFallbackNeeded();
          },
          0
        );
      } else {
        // Cold start: place directly at opacity 1 so Android TV allocates the 4K hardware underlay immediately
        vid.style.zIndex = zIndexStr;
        vid.style.opacity = "1";
        vid.style.display = "block";
        if (typeof onFirstFrameReady === "function") onFirstFrameReady();
      }

      ms.onsourceopen = () => {
        if (mse.mediaSource !== ms) return;
        drainMseQueue();
      };
      vid._loadedSrc = objUrl;
      vid.src = objUrl;
      try { vid.load(); } catch (_) {}
      const p = vid.play();
      if (p && typeof p.catch === "function") p.catch(() => {});
      return true;
    }

    _ensureCanvasLayers() {
      if (!this.canvasEl) return;
      if (this.bgVideoEls.length === 2 && this.bgImageEl && this.widgetsLayerEl &&
          this.bgVideoEls[0].parentNode === this.canvasEl &&
          this.widgetsLayerEl.parentNode === this.canvasEl) {
        return;
      }

      this.canvasEl.textContent = "";

      // Dual ping-pong background <video> elements so switching background images/videos
      // holds the outgoing 4K frame until the incoming MediaCodec decodes Frame 0 (zero black gap).
      const bgVideoA = this._createStageVideoElement("layout-bg-video", 0);
      const bgVideoB = this._createStageVideoElement("layout-bg-video", 0);

      const bgFreezeCanvas = document.createElement("canvas");
      bgFreezeCanvas.className = "layout-bg-freeze";
      bgFreezeCanvas.width = 1;
      bgFreezeCanvas.height = 1;
      bgFreezeCanvas.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;z-index:0;pointer-events:none;display:none;";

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

      this.canvasEl.appendChild(bgVideoA);
      this.canvasEl.appendChild(bgVideoB);
      this.canvasEl.appendChild(bgFreezeCanvas);
      this.canvasEl.appendChild(bgImg);
      this.canvasEl.appendChild(widgetsLayer);
      this.canvasEl.appendChild(lockTopLeft);
      this.canvasEl.appendChild(lockCenter);

      this.bgVideoEls = [bgVideoA, bgVideoB];
      this.bgVideoEl = bgVideoA;
      this.bgMseChannel = this._createMseChannel(bgVideoA);
      this.bgFreezeCanvasEl = bgFreezeCanvas;
      this.bgImageEl = bgImg;
      this.widgetsLayerEl = widgetsLayer;
      this.underlayLockEls = [lockTopLeft, lockCenter];
      this.activeBgVideoIdx = -1;
      this.standbyBgVideoIdx = -1;
      this.activeBgMode = "none";
      this.displayedBgSrc = "";
      this.displayedBgMediaId = "";
      this.targetBgSrc = "";
      this.targetBgMediaId = "";
    }

    _clearBackgroundElements() {
      this._bgImgGen = (this._bgImgGen || 0) + 1;
      this._bgMediaGen = (this._bgMediaGen || 0) + 1;
      if (this.bgImageEl) {
        if (this.bgImageEl.style.display !== "none") {
          this.bgImageEl.style.display = "none";
        }
        if (this.bgImageEl.getAttribute("src") !== null) {
          this.bgImageEl.removeAttribute("src");
        }
      }
      this._hideFreezeCanvas(this.bgFreezeCanvasEl);
      this._teardownMseChannel(this.bgMseChannel);
      for (const vid of this.bgVideoEls) {
        this._resetVideoElement(vid);
      }
      this.activeBgVideoIdx = -1;
      this.standbyBgVideoIdx = -1;
      this.activeBgMode = "none";
      this.displayedBgSrc = "";
      this.displayedBgMediaId = "";
      this.targetBgSrc = "";
      this.targetBgMediaId = "";
    }

    _releaseRecordMedia(record) {
      if (!record) return;
      record._imgGen = (record._imgGen || 0) + 1;
      record._mediaGen = (record._mediaGen || 0) + 1;
      if (record.imgEl) {
        record.imgEl.style.display = "none";
        record.imgEl.removeAttribute("src");
      }
      this._hideFreezeCanvas(record.freezeCanvasEl);
      this._teardownMseChannel(record.mseChannel);
      if (Array.isArray(record.videoEls)) {
        for (const vid of record.videoEls) {
          this._resetVideoElement(vid);
        }
      } else if (record.videoEl) {
        this._resetVideoElement(record.videoEl);
      }
      record.activeVideoIdx = -1;
      record.standbyVideoIdx = -1;
      record.activeMode = "none";
      record.displayedMediaSrc = "";
      record.displayedMediaId = "";
      record.targetMediaSrc = "";
      record.targetMediaId = "";
      record.lastMediaSrc = "";
      record.lastMediaId = "";
    }

    showWaiting(statusText) {
      this.layout = null;
      this.activeBgMediaId = "";
      this.pendingMediaChunks.clear();
      this._clearBackgroundElements();
      for (const record of this.widgetDomMap.values()) {
        this._releaseRecordMedia(record);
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
      for (const v of this.bgVideoEls) {
        if (v && v.style.display === "block") {
          return true;
        }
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
        if (Array.isArray(record.videoEls) &&
            record.el.style.display !== "none" &&
            record.el.style.visibility !== "hidden") {
          for (const v of record.videoEls) {
            if (v && v.style.display === "block") {
              return true;
            }
          }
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
          isVideo: String(info.mimeType || "").toLowerCase().startsWith("video/"),
          fmp4: info.fmp4 || null
        };
      }
      return null;
    }

    _applyBackgroundMedia(bgMediaId, clearBg) {
      if (!this.bgImageEl && this.bgVideoEls.length === 0) return;
      if (!bgMediaId || clearBg) {
        this.activeBgMediaId = bgMediaId || "";
        if (!bgMediaId) {
          this._clearBackgroundElements();
        } else {
          // Clear Background toggled ON: hide layers without destroying warm active decoder
          if (this.bgImageEl) this.bgImageEl.style.display = "none";
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          if (this.standbyBgVideoIdx >= 0) {
            this._resetVideoElement(this.bgVideoEls[this.standbyBgVideoIdx]);
            this.standbyBgVideoIdx = -1;
          }
          if (this.activeBgVideoIdx >= 0) {
            const activeVid = this.bgVideoEls[this.activeBgVideoIdx];
            if (!activeVid.paused) {
              try { activeVid.pause(); } catch (_) {}
            }
            activeVid.style.display = "none";
          }
        }
        this._syncKeepAwakeVideoYield();
        return;
      }

      const media = this._resolveMediaEntry(bgMediaId);
      if (!media || !media.url) {
        // Chunks still in transit over CastV2: keep outgoing background visible rather than flashing black,
        // cancel any superseded standby preload, and pre-yield keep-awake before MediaCodec starts.
        if (this.targetBgMediaId !== bgMediaId && this.standbyBgVideoIdx >= 0) {
          this._bgMediaGen = (this._bgMediaGen || 0) + 1;
          this._resetVideoElement(this.bgVideoEls[this.standbyBgVideoIdx]);
          this.standbyBgVideoIdx = -1;
        }
        this.activeBgMediaId = bgMediaId;
        this.targetBgMediaId = bgMediaId;
        this.targetBgSrc = "";
        this._yieldKeepAwakeVideoNow();
        this._syncKeepAwakeVideoYield();
        return;
      }

      this.activeBgMediaId = bgMediaId;

      if (media.isVideo && this.bgVideoEls.length === 2) {
        this._bgImgGen = (this._bgImgGen || 0) + 1;

        // Fast zero-flicker MSE live-stream path for 4K still-image backgrounds (!isVideoFileId)
        if (media.fmp4 && !isVideoFileId(bgMediaId) && this.bgMseChannel && !this.bgMseChannel.failed) {
          const otherBgVisible =
            (this.activeBgMode === "image" && this.bgImageEl && this.bgImageEl.style.display === "block") ||
            (this.activeBgMode === "video" && this.activeBgVideoIdx === 1 && this.bgVideoEls[1].style.display === "block");
          if (this.standbyBgVideoIdx === 1) {
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetVideoElement(this.bgVideoEls[1]);
            this.standbyBgVideoIdx = -1;
          }
          const ok = this._pushStillToMseChannel(
            this.bgMseChannel,
            bgMediaId,
            media.fmp4,
            "0",
            otherBgVisible,
            () => {
              this.bgVideoEl = this.bgVideoEls[0];
              this.activeBgMode = "mse";
              this.activeBgVideoIdx = 0;
              this.standbyBgVideoIdx = -1;
              this.displayedBgSrc = media.url;
              this.displayedBgMediaId = bgMediaId;
              this.targetBgSrc = media.url;
              this.targetBgMediaId = bgMediaId;
              this._hideFreezeCanvas(this.bgFreezeCanvasEl);
              if (this.bgImageEl && this.bgImageEl.style.display !== "none") {
                this.bgImageEl.style.display = "none";
                this.bgImageEl.removeAttribute("src");
              }
              this._resetVideoElement(this.bgVideoEls[1]);
              this._syncKeepAwakeVideoYield();
            },
            () => {
              this._applyBackgroundMedia(bgMediaId, clearBg);
            }
          );
          if (ok) {
            this._syncKeepAwakeVideoYield();
            return;
          }
        }

        // Real background video file (or non-MSE fallback): if switching from MSE on slot 0, play on slot 1 first
        if (this.activeBgMode === "mse") {
          this.activeBgMode = "video";
          this.activeBgVideoIdx = 0;
        }
        // Both looping background videos AND fallback still-image MP4s stay active (`loop = true`)
        const shouldLoop = true;

        // 1. Same background video already active (e.g. un-clearing background or slide advance within deck)
        if (this.activeBgMode === "video" &&
            this.activeBgVideoIdx >= 0 &&
            this.bgVideoEls[this.activeBgVideoIdx]._loadedSrc === media.url &&
            this.displayedBgSrc === media.url &&
            this.displayedBgMediaId === bgMediaId) {
          if (this.standbyBgVideoIdx >= 0) {
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetVideoElement(this.bgVideoEls[this.standbyBgVideoIdx]);
            this.standbyBgVideoIdx = -1;
          }
          this.targetBgSrc = media.url;
          this.targetBgMediaId = bgMediaId;
          const activeVid = this.bgVideoEls[this.activeBgVideoIdx];
          activeVid.loop = shouldLoop;
          const wasHidden = (activeVid.style.display === "none");
          this._yieldKeepAwakeVideoNow();
          activeVid.style.zIndex = "0";
          activeVid.style.opacity = "1";
          activeVid.style.display = "block";
          if (activeVid.paused && (!activeVid.ended || wasHidden || shouldLoop)) {
            if (activeVid.ended) {
              try { activeVid.currentTime = 0; } catch (_) {}
            }
            const p = activeVid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          }
          this._syncKeepAwakeVideoYield();
          return;
        }

        // 2. Already pre-decoding this exact background video in standby slot
        if (this.standbyBgVideoIdx >= 0 &&
            this.targetBgSrc === media.url &&
            this.targetBgMediaId === bgMediaId) {
          return;
        }

        // 3. Cold start (nothing currently displayed on background layer): start slot 0 directly
        const hasOutgoingBg =
          (this.activeBgMode === "video" && this.activeBgVideoIdx >= 0 &&
           this.bgVideoEls[this.activeBgVideoIdx].style.display === "block") ||
          (this.activeBgMode === "image" && this.bgImageEl && this.bgImageEl.style.display === "block");

        if (!hasOutgoingBg) {
          this._bgMediaGen = (this._bgMediaGen || 0) + 1;
          if (this.bgImageEl) {
            this.bgImageEl.style.display = "none";
            this.bgImageEl.removeAttribute("src");
          }
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          this._resetVideoElement(this.bgVideoEls[1]);

          const vid = this.bgVideoEls[0];
          this._disarmVideoReadyWait(vid);
          this._yieldKeepAwakeVideoNow();
          vid.muted = true;
          vid.defaultMuted = true;
          vid.volume = 0;
          vid.loop = shouldLoop;
          vid.style.zIndex = "0";
          vid.style.opacity = "1";
          vid.style.display = "block";
          vid._loadedSrc = media.url;
          vid.src = media.url;
          try { vid.load(); } catch (_) {}
          const p = vid.play();
          if (p && typeof p.catch === "function") p.catch(() => {});

          this.bgVideoEl = vid;
          this.activeBgMode = "video";
          this.activeBgVideoIdx = 0;
          this.standbyBgVideoIdx = -1;
          this.displayedBgSrc = media.url;
          this.displayedBgMediaId = bgMediaId;
          this.targetBgSrc = media.url;
          this.targetBgMediaId = bgMediaId;
          this._syncKeepAwakeVideoYield();
          return;
        }

        // 4. Seamless ping-pong transition: keep outgoing background visible while standby decodes Frame 0
        const prevIdx = this.activeBgVideoIdx;
        const nextIdx = (prevIdx === 0) ? 1 : 0;
        const standbyVid = this.bgVideoEls[nextIdx];
        const gen = (this._bgMediaGen = (this._bgMediaGen || 0) + 1);
        this.standbyBgVideoIdx = nextIdx;
        this.targetBgSrc = media.url;
        this.targetBgMediaId = bgMediaId;

        this._disarmVideoReadyWait(standbyVid);
        this._yieldKeepAwakeVideoNow();

        // Ensure standby sits earlier in stacking/opacity than outgoing active background until Frame 0 is ready
        if (prevIdx >= 0) {
          this.bgVideoEls[prevIdx].style.zIndex = "0";
          this.bgVideoEls[prevIdx].style.opacity = "1";
        }
        standbyVid.muted = true;
        standbyVid.defaultMuted = true;
        standbyVid.volume = 0;
        standbyVid.loop = shouldLoop;
        standbyVid.style.zIndex = "0";
        standbyVid.style.opacity = "0.004";
        standbyVid.style.display = "block";

        let retriedSingleDecoder = false;
        const commitBgSwap = () => {
          if (this._bgMediaGen !== gen) return;
          standbyVid.style.zIndex = "0";
          standbyVid.style.opacity = "1";
          standbyVid.style.display = "block";
          this.bgVideoEl = standbyVid;

          const outgoingIdx = this.activeBgVideoIdx;
          this.activeBgMode = "video";
          this.activeBgVideoIdx = nextIdx;
          this.standbyBgVideoIdx = -1;
          this.displayedBgSrc = media.url;
          this.displayedBgMediaId = bgMediaId;

          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          if (this.bgImageEl && this.bgImageEl.style.display !== "none") {
            this.bgImageEl.style.display = "none";
            this.bgImageEl.removeAttribute("src");
          }
          if (outgoingIdx >= 0 && outgoingIdx !== nextIdx) {
            const outgoingVid = this.bgVideoEls[outgoingIdx];
            this._disarmVideoReadyWait(outgoingVid);
            outgoingVid.style.display = "none";
            outgoingVid.style.opacity = "0";
            setTimeout(() => {
              if (this._bgMediaGen === gen && this.activeBgVideoIdx !== outgoingIdx && this.standbyBgVideoIdx !== outgoingIdx) {
                if (outgoingIdx === 0 && this.bgMseChannel && this.bgMseChannel.mediaSource) {
                  this._teardownMseChannel(this.bgMseChannel);
                } else {
                  this._resetVideoElement(outgoingVid);
                }
              }
            }, 0);
          }
          this._syncKeepAwakeVideoYield();
        };

        const handleBgDecodeFail = () => {
          if (this._bgMediaGen !== gen) return;
          // Single-decoder hardware fallback: freeze outgoing frame to canvas, release decoder, and retry
          if (!retriedSingleDecoder && this.activeBgVideoIdx >= 0 && this.activeBgVideoIdx !== nextIdx) {
            retriedSingleDecoder = true;
            const outgoingVid = this.bgVideoEls[this.activeBgVideoIdx];
            if (this._snapshotVideoToCanvas(outgoingVid, this.bgFreezeCanvasEl, "cover")) {
              this.bgFreezeCanvasEl.style.display = "block";
            }
            this._resetVideoElement(outgoingVid);
            this.activeBgVideoIdx = -1;
            this._armVideoFirstFrame(standbyVid, commitBgSwap, handleBgDecodeFail, 0);
            standbyVid._loadedSrc = media.url;
            standbyVid.src = media.url;
            try { standbyVid.load(); } catch (_) {}
            const pRetry = standbyVid.play();
            if (pRetry && typeof pRetry.catch === "function") pRetry.catch(() => {});
            return;
          }
          console.warn("FOHMedia Receiver: Background video element error", standbyVid.error);
          this._resetVideoElement(standbyVid);
          if (this.standbyBgVideoIdx === nextIdx) {
            this.standbyBgVideoIdx = -1;
          }
          this._syncKeepAwakeVideoYield();
        };

        this._armVideoFirstFrame(standbyVid, commitBgSwap, handleBgDecodeFail, 700);
        standbyVid._loadedSrc = media.url;
        standbyVid.src = media.url;
        try { standbyVid.load(); } catch (_) {}
        const p = standbyVid.play();
        if (p && typeof p.catch === "function") p.catch(() => {});
        this._syncKeepAwakeVideoYield();
        return;
      }

      // Image path (translucent PNG overlays or Web Display HTTP images):
      // Pre-decode incoming image BEFORE hiding outgoing <video> or <img> so cross-type swaps never flash black.
      if (this.bgImageEl) {
        this._bgImgGen = (this._bgImgGen || 0) + 1;
        this._bgMediaGen = (this._bgMediaGen || 0) + 1;
        const gen = this._bgImgGen;
        if (this.standbyBgVideoIdx >= 0) {
          this._resetVideoElement(this.bgVideoEls[this.standbyBgVideoIdx]);
          this.standbyBgVideoIdx = -1;
        }
        const targetBgEl = this.bgImageEl;
        const hasCurrentBg =
          (targetBgEl.style.display === "block" && targetBgEl.complete && targetBgEl.naturalWidth > 0) ||
          ((this.activeBgMode === "video" || this.activeBgMode === "mse") && this.activeBgVideoIdx >= 0);
        const commitBg = () => {
          if (this._bgImgGen !== gen || this.bgImageEl !== targetBgEl) return;
          if (targetBgEl.getAttribute("src") !== media.url) {
            targetBgEl.src = media.url;
          }
          targetBgEl.style.display = "block";
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          this._teardownMseChannel(this.bgMseChannel);
          for (const vid of this.bgVideoEls) {
            this._resetVideoElement(vid);
          }
          this.activeBgVideoIdx = -1;
          this.standbyBgVideoIdx = -1;
          this.activeBgMode = "image";
          this.displayedBgSrc = media.url;
          this.displayedBgMediaId = bgMediaId;
          this.targetBgSrc = media.url;
          this.targetBgMediaId = bgMediaId;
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
      if (!record || (!record.imgEl && !Array.isArray(record.videoEls))) return;
      if (!mediaId) {
        this._releaseRecordMedia(record);
        record.el.style.display = "none";
        this._syncKeepAwakeVideoYield();
        return;
      }

      const media = this._resolveMediaEntry(mediaId);
      if (!media || !media.url) {
        // Chunks still in transit over CastV2: keep outgoing frame visible rather than flashing black,
        // while cancelling any superseded standby decode from an earlier skipped slide.
        if (record.targetMediaId !== mediaId && record.standbyVideoIdx >= 0) {
          record._mediaGen = (record._mediaGen || 0) + 1;
          this._resetVideoElement(record.videoEls[record.standbyVideoIdx]);
          record.standbyVideoIdx = -1;
        }
        record.targetMediaId = mediaId;
        record.targetMediaSrc = "";
        this._yieldKeepAwakeVideoNow();
        this._syncKeepAwakeVideoYield();
        return;
      }

      if (media.isVideo && Array.isArray(record.videoEls) && record.videoEls.length === 2) {
        record._imgGen = (record._imgGen || 0) + 1;

        // Primary broadcast-grade path for 4K still-image fMP4s (!isVideoFileId):
        // Append pure `moof + mdat` fragments into ONE persistent open `MediaSource` `<video>` stream
        // locked permanently on Android TV's 4K hardware underlay (zero MediaCodec churn, zero plane flicker).
        if (media.fmp4 && !isVideoFileId(mediaId) && record.mseChannel && !record.mseChannel.failed) {
          const otherFgVisible =
            record.el.style.display !== "none" &&
            ((record.activeMode === "image" && record.imgEl && record.imgEl.style.display === "block") ||
             (record.activeMode === "video" && record.activeVideoIdx === 1 && record.videoEls[1].style.display === "block"));
          if (record.standbyVideoIdx === 1) {
            record._mediaGen = (record._mediaGen || 0) + 1;
            this._resetVideoElement(record.videoEls[1]);
            record.standbyVideoIdx = -1;
          }
          record.el.style.display = "block";
          const ok = this._pushStillToMseChannel(
            record.mseChannel,
            mediaId,
            media.fmp4,
            "2",
            otherFgVisible,
            () => {
              record.videoEl = record.videoEls[0];
              record.activeMode = "mse";
              record.activeVideoIdx = 0;
              record.standbyVideoIdx = -1;
              record.displayedMediaSrc = media.url;
              record.displayedMediaId = mediaId;
              record.targetMediaSrc = media.url;
              record.targetMediaId = mediaId;
              record.lastMediaSrc = media.url;
              record.lastMediaId = mediaId;
              record.el.style.display = "block";
              this._hideFreezeCanvas(record.freezeCanvasEl);
              if (record.imgEl && record.imgEl.style.display !== "none") {
                record.imgEl.style.display = "none";
                record.imgEl.removeAttribute("src");
              }
              this._resetVideoElement(record.videoEls[1]);
              this._syncKeepAwakeVideoYield();
            },
            () => {
              this._applyForegroundMedia(record, mediaId);
            }
          );
          if (ok) {
            this._syncKeepAwakeVideoYield();
            return;
          }
        }

        // Real foreground video clips (.mp4/.mov/.webm) or non-MSE fallback:
        if (record.activeMode === "mse") {
          record.activeMode = "video";
          record.activeVideoIdx = 0;
        }
        const shouldLoopFg = !isVideoFileId(mediaId);

        // 1. Already displaying this exact asset on the active <video> slot
        if (record.activeMode === "video" &&
            record.activeVideoIdx >= 0 &&
            record.videoEls[record.activeVideoIdx]._loadedSrc === media.url &&
            record.displayedMediaSrc === media.url &&
            record.displayedMediaId === mediaId) {
          if (record.standbyVideoIdx >= 0) {
            record._mediaGen = (record._mediaGen || 0) + 1;
            this._resetVideoElement(record.videoEls[record.standbyVideoIdx]);
            record.standbyVideoIdx = -1;
          }
          record.targetMediaSrc = media.url;
          record.targetMediaId = mediaId;
          const activeVid = record.videoEls[record.activeVideoIdx];
          activeVid.loop = shouldLoopFg;
          activeVid.style.zIndex = "2";
          activeVid.style.opacity = "1";
          activeVid.style.display = "block";
          record.el.style.display = "block";
          this._syncKeepAwakeVideoYield();
          return;
        }

        // 2. Standby <video> slot is already decoding this exact asset
        if (record.standbyVideoIdx >= 0 &&
            record.targetMediaSrc === media.url &&
            record.targetMediaId === mediaId) {
          record.el.style.display = "block";
          return;
        }

        const hasOutgoingFrame =
          record.el.style.display !== "none" &&
          ((record.activeMode === "video" && record.activeVideoIdx >= 0 &&
            record.videoEls[record.activeVideoIdx].style.display === "block") ||
           (record.activeMode === "image" && record.imgEl && record.imgEl.style.display === "block"));

        // 3. Cold start (first image/video shown when slideImage was empty): load directly on slot 0
        if (!hasOutgoingFrame) {
          record._mediaGen = (record._mediaGen || 0) + 1;
          if (record.imgEl) {
            record.imgEl.style.display = "none";
            record.imgEl.removeAttribute("src");
          }
          this._hideFreezeCanvas(record.freezeCanvasEl);
          this._resetVideoElement(record.videoEls[1]);

          this._yieldKeepAwakeVideoNow();
          const vid = record.videoEls[0];
          this._disarmVideoReadyWait(vid);
          vid.muted = true;
          vid.defaultMuted = true;
          vid.volume = 0;
          vid.loop = shouldLoopFg;
          vid.style.zIndex = "2";
          vid.style.opacity = "1";
          vid.style.display = "block";
          record.el.style.display = "block";
          vid._loadedSrc = media.url;
          vid.src = media.url;
          try { vid.load(); } catch (_) {}
          const p = vid.play();
          if (p && typeof p.catch === "function") p.catch(() => {});

          record.videoEl = vid;
          record.activeMode = "video";
          record.activeVideoIdx = 0;
          record.standbyVideoIdx = -1;
          record.displayedMediaSrc = media.url;
          record.displayedMediaId = mediaId;
          record.targetMediaSrc = media.url;
          record.targetMediaId = mediaId;
          record.lastMediaSrc = media.url;
          record.lastMediaId = mediaId;
          this._syncKeepAwakeVideoYield();
          return;
        }

        // 4. Zero-black ping-pong handoff: keep outgoing 4K frame untouched at z-index 2 / opacity 1
        //    while the alternate <video> decodes Frame 0 behind it at z-index 1 / opacity 0.004.
        const prevIdx = record.activeVideoIdx;
        const nextIdx = (prevIdx === 0) ? 1 : 0;
        const standbyVid = record.videoEls[nextIdx];
        const gen = (record._mediaGen = (record._mediaGen || 0) + 1);
        record.standbyVideoIdx = nextIdx;
        record.targetMediaSrc = media.url;
        record.targetMediaId = mediaId;

        this._disarmVideoReadyWait(standbyVid);
        this._yieldKeepAwakeVideoNow();

        if (prevIdx >= 0) {
          record.videoEls[prevIdx].style.zIndex = "2";
          record.videoEls[prevIdx].style.opacity = "1";
        }
        standbyVid.muted = true;
        standbyVid.defaultMuted = true;
        standbyVid.volume = 0;
        standbyVid.loop = shouldLoopFg;
        standbyVid.style.zIndex = "1";
        standbyVid.style.opacity = "0.004";
        standbyVid.style.display = "block";
        record.el.style.display = "block";

        let retriedSingleDecoder = false;
        const objFit = standbyVid.style.objectFit || "contain";

        const commitFgSwap = () => {
          if (record._mediaGen !== gen) return;
          standbyVid.style.zIndex = "2";
          standbyVid.style.opacity = "1";
          standbyVid.style.display = "block";
          record.el.style.display = "block";
          record.videoEl = standbyVid;

          const outgoingIdx = record.activeVideoIdx;
          record.activeMode = "video";
          record.activeVideoIdx = nextIdx;
          record.standbyVideoIdx = -1;
          record.displayedMediaSrc = media.url;
          record.displayedMediaId = mediaId;
          record.lastMediaSrc = media.url;
          record.lastMediaId = mediaId;

          this._hideFreezeCanvas(record.freezeCanvasEl);
          if (record.imgEl && record.imgEl.style.display !== "none") {
            record.imgEl.style.display = "none";
            record.imgEl.removeAttribute("src");
          }

          // Hide outgoing video in the exact same style commit, then release its MediaCodec
          // asynchronously so decoder teardown IPC never stalls the frame swap.
          if (outgoingIdx >= 0 && outgoingIdx !== nextIdx) {
            const outgoingVid = record.videoEls[outgoingIdx];
            this._disarmVideoReadyWait(outgoingVid);
            outgoingVid.style.display = "none";
            outgoingVid.style.opacity = "0";
            outgoingVid.style.zIndex = "1";
            setTimeout(() => {
              if (record._mediaGen === gen && record.activeVideoIdx !== outgoingIdx && record.standbyVideoIdx !== outgoingIdx) {
                if (outgoingIdx === 0 && record.mseChannel && record.mseChannel.mediaSource) {
                  this._teardownMseChannel(record.mseChannel);
                } else {
                  this._resetVideoElement(outgoingVid);
                }
              }
            }, 0);
          }
          this._syncKeepAwakeVideoYield();
        };

        const handleFgDecodeFail = () => {
          if (record._mediaGen !== gen) return;
          // Single-decoder hardware contention fallback: bridge outgoing frame via <canvas>,
          // release outgoing MediaCodec, and retry incoming stream with zero competing decoders.
          if (!retriedSingleDecoder && record.activeVideoIdx >= 0 && record.activeVideoIdx !== nextIdx) {
            retriedSingleDecoder = true;
            const outgoingVid = record.videoEls[record.activeVideoIdx];
            if (this._snapshotVideoToCanvas(outgoingVid, record.freezeCanvasEl, objFit)) {
              record.freezeCanvasEl.style.zIndex = "2";
              record.freezeCanvasEl.style.display = "block";
            }
            this._resetVideoElement(outgoingVid);
            record.activeVideoIdx = -1;
            this._armVideoFirstFrame(standbyVid, commitFgSwap, handleFgDecodeFail, 0);
            standbyVid._loadedSrc = media.url;
            standbyVid.src = media.url;
            try { standbyVid.load(); } catch (_) {}
            const pRetry = standbyVid.play();
            if (pRetry && typeof pRetry.catch === "function") pRetry.catch(() => {});
            return;
          }
          console.warn("FOHMedia Receiver: Foreground video element error", standbyVid.error);
          this._resetVideoElement(standbyVid);
          if (record.standbyVideoIdx === nextIdx) {
            record.standbyVideoIdx = -1;
          }
          this._syncKeepAwakeVideoYield();
        };

        this._armVideoFirstFrame(standbyVid, commitFgSwap, handleFgDecodeFail, 700);
        standbyVid._loadedSrc = media.url;
        standbyVid.src = media.url;
        try { standbyVid.load(); } catch (_) {}
        const p = standbyVid.play();
        if (p && typeof p.catch === "function") p.catch(() => {});
        this._syncKeepAwakeVideoYield();
        return;
      }

      // Image path (translucent PNG overlays or Web Display HTTP images):
      // Hold any active outgoing <video> or <img> until pre.decode() finishes so cross-type swaps never flash black.
      if (record.imgEl) {
        if (record.standbyVideoIdx >= 0) {
          record._mediaGen = (record._mediaGen || 0) + 1;
          this._resetVideoElement(record.videoEls[record.standbyVideoIdx]);
          record.standbyVideoIdx = -1;
        }
        if (record.activeMode !== "image" || record.displayedMediaSrc !== media.url || record.displayedMediaId !== mediaId) {
          record.targetMediaSrc = media.url;
          record.targetMediaId = mediaId;
          record._imgGen = (record._imgGen || 0) + 1;
          record._mediaGen = (record._mediaGen || 0) + 1;
          const gen = record._imgGen;
          const hasCurrent =
            record.el.style.display !== "none" &&
            ((record.imgEl.style.display === "block" && record.imgEl.complete && record.imgEl.naturalWidth > 0) ||
             ((record.activeMode === "video" || record.activeMode === "mse") && record.activeVideoIdx >= 0));
          const commit = () => {
            if (record._imgGen !== gen) return;
            record.imgEl.src = media.url;
            record.imgEl.style.zIndex = "2";
            record.imgEl.style.display = "block";
            record.el.style.display = "block";
            this._hideFreezeCanvas(record.freezeCanvasEl);
            this._teardownMseChannel(record.mseChannel);
            if (Array.isArray(record.videoEls)) {
              for (const vid of record.videoEls) {
                this._resetVideoElement(vid);
              }
            }
            record.activeVideoIdx = -1;
            record.standbyVideoIdx = -1;
            record.activeMode = "image";
            record.displayedMediaSrc = media.url;
            record.displayedMediaId = mediaId;
            record.lastMediaSrc = media.url;
            record.lastMediaId = mediaId;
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
          let fmp4 = null;
          if (mimeSnapshot === "video/mp4" && !isVideoFileId(mediaId) && blob.size > 64 && blob.size <= 4 * 1024 * 1024) {
            const rawBytes = await decodeBase64ChunksToUint8Array(chunksSnapshot, blob);
            fmp4 = parseFmp4Segments(rawBytes);
          }
          if (this._mediaDecodeGen.get(mediaId) !== decodeGen) {
            return; // Superseded by a newer upload of the same mediaId
          }
          const existing = this.mediaBlobs.get(mediaId);
          if (existing && existing.size === blob.size && existing.mimeType === mimeSnapshot) {
            // Identical asset already cached in receiver RAM: touch LRU and preserve its live object URL
            // so an actively playing <video> never revokes/reloads or restarts from 0:00.
            if (fmp4 && !existing.fmp4) existing.fmp4 = fmp4;
            this.mediaBlobs.delete(mediaId);
            this.mediaBlobs.set(mediaId, existing);
          } else {
            const blobUrl = URL.createObjectURL(blob);
            if (existing) {
              URL.revokeObjectURL(existing.url);
              this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - (existing.size || 0));
              this.mediaBlobs.delete(mediaId);
            }
            this.mediaBlobs.set(mediaId, { url: blobUrl, mimeType: mimeSnapshot, size: blob.size, fmp4 });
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

      // Preserve an active slideImage DOM record in-place (without detaching its live <video> from the DOM!)
      // when the incoming layout also contains that slideImage widget, preventing black flashes across
      // layout refreshes or deck switches between two image/media decks.
      const widgets = (!layoutMsg.disabled && Array.isArray(layoutMsg.widgets)) ? layoutMsg.widgets : [];
      let incomingSlideImageId = null;
      for (const w of widgets) {
        if (w && w.kind === "slideImage") {
          incomingSlideImageId = w.id;
          break;
        }
      }

      let preservedSlideRecord = null;
      for (const [id, record] of this.widgetDomMap.entries()) {
        if (incomingSlideImageId !== null && id === incomingSlideImageId && record.spec && record.spec.kind === "slideImage") {
          preservedSlideRecord = record;
          continue;
        }
        this._releaseRecordMedia(record);
      }

      if (this.widgetsLayerEl) {
        if (preservedSlideRecord && preservedSlideRecord.el.parentNode === this.widgetsLayerEl) {
          let child = this.widgetsLayerEl.firstChild;
          while (child) {
            const next = child.nextSibling;
            if (child !== preservedSlideRecord.el) {
              this.widgetsLayerEl.removeChild(child);
            }
            child = next;
          }
        } else {
          this.widgetsLayerEl.textContent = "";
          preservedSlideRecord = null;
        }
      } else {
        preservedSlideRecord = null;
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
          const objFit = w.fitMode === "fill" ? "cover" : (w.fitMode === "stretch" ? "fill" : "contain");

          if (preservedSlideRecord && preservedSlideRecord.spec && w.id === incomingSlideImageId) {
            const el = preservedSlideRecord.el;
            el.style.left = scaledPx(w.x);
            el.style.top = scaledPx(w.y);
            el.style.width = scaledPx(w.w);
            el.style.height = scaledPx(w.h);
            el.style.zIndex = zIdx;
            el.style.borderRadius = w.cornerRadius > 0 ? scaledPx(w.cornerRadius) : "";
            el.style.border = w.borderWidth > 0 ? `${scaledPx(w.borderWidth)} solid ${w.borderColor || "#ffffff"}` : "";
            for (const vid of preservedSlideRecord.videoEls) {
              vid.style.objectFit = objFit;
            }
            if (preservedSlideRecord.imgEl) {
              preservedSlideRecord.imgEl.style.objectFit = objFit;
            }
            preservedSlideRecord.spec = w;
            this.widgetDomMap.set(w.id, preservedSlideRecord);
            preservedSlideRecord = null;
            continue;
          }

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

          // Dual ping-pong <video> slots so advancing between 4K image MP4s / videos holds the
          // outgoing frame on screen until the incoming MediaCodec decodes Frame 0 (zero black flash).
          const videoA = this._createStageVideoElement("", objFit);
          const videoB = this._createStageVideoElement("", objFit);

          const freezeCanvas = document.createElement("canvas");
          freezeCanvas.width = 1;
          freezeCanvas.height = 1;
          freezeCanvas.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;z-index:2;pointer-events:none;display:none;";

          const img = document.createElement("img");
          img.decoding = "async";
          img.style.cssText = `position:absolute;left:0;top:0;width:100%;height:100%;object-fit:${objFit};z-index:2;pointer-events:none;display:none;`;
          img.onerror = () => {
            img.style.display = "none";
          };

          el.appendChild(videoA);
          el.appendChild(videoB);
          el.appendChild(freezeCanvas);
          el.appendChild(img);
          widgetsTargetEl.appendChild(el);
          this.widgetDomMap.set(w.id, {
            spec: w,
            el,
            innerEl: el,
            imgEl: img,
            videoEl: videoA,
            videoEls: [videoA, videoB],
            mseChannel: this._createMseChannel(videoA),
            freezeCanvasEl: freezeCanvas,
            activeVideoIdx: -1,
            standbyVideoIdx: -1,
            activeMode: "none",
            displayedMediaSrc: "",
            displayedMediaId: "",
            targetMediaSrc: "",
            targetMediaId: "",
            lastMediaSrc: "",
            lastMediaId: "",
            _mediaGen: 0,
            _imgGen: 0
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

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

  async function decodeBase64ChunksToBlob(b64Chunks, mimeType, consumeChunks = false) {
    if (typeof Uint8Array.fromBase64 === "function") {
      const parts = new Array(b64Chunks.length);
      for (let i = 0; i < b64Chunks.length; i++) {
        parts[i] = Uint8Array.fromBase64(b64Chunks[i] || "");
        if (consumeChunks) b64Chunks[i] = "";
      }
      return new Blob(parts, { type: mimeType });
    }
    // Use Chromium's native C++ SIMD data-URL Base64 decoder in ~1.3 MB batches
    // (each 42 KiB sender chunk is divisible by 3, so non-final chunks carry zero '=' padding).
    if (typeof fetch === "function") {
      try {
        const batchSize = 24;
        const buffers = [];
        for (let i = 0; i < b64Chunks.length; i += batchSize) {
          const end = Math.min(b64Chunks.length, i + batchSize);
          const joined = b64Chunks.slice(i, end).join("");
          const ab = await fetch("data:application/octet-stream;base64," + joined).then((r) => r.arrayBuffer());
          if (consumeChunks) {
            for (let j = i; j < end; j++) b64Chunks[j] = "";
          }
          buffers.push(ab);
        }
        return new Blob(buffers, { type: mimeType });
      } catch (_) {
        // Fall through to synchronous JS fallback below
      }
    }
    const parts = new Array(b64Chunks.length);
    for (let i = 0; i < b64Chunks.length; i++) {
      parts[i] = base64ToUint8Array(b64Chunks[i] || "");
      if (consumeChunks) b64Chunks[i] = "";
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

  function readU16BE(b, o) {
    return (((b[o] << 8) | b[o + 1]) >>> 0);
  }

  function readU32BE(b, o) {
    return (
      ((b[o] << 24) >>> 0) +
      ((b[o + 1] << 16) >>> 0) +
      ((b[o + 2] << 8) >>> 0) +
      (b[o + 3] >>> 0)
    );
  }

  function readI32BE(b, o) {
    return (b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3];
  }

  function writeU32BE(b, o, v) {
    b[o] = (v >>> 24) & 0xff;
    b[o + 1] = (v >>> 16) & 0xff;
    b[o + 2] = (v >>> 8) & 0xff;
    b[o + 3] = v & 0xff;
  }

  function boxTypeIs(b, o, fourcc) {
    return (
      b[o] === fourcc.charCodeAt(0) &&
      b[o + 1] === fourcc.charCodeAt(1) &&
      b[o + 2] === fourcc.charCodeAt(2) &&
      b[o + 3] === fourcc.charCodeAt(3)
    );
  }

  function makeMp4Box(fourcc, payloads) {
    let total = 8;
    for (const p of payloads) total += p.byteLength;
    const out = new Uint8Array(total);
    writeU32BE(out, 0, total);
    out[4] = fourcc.charCodeAt(0);
    out[5] = fourcc.charCodeAt(1);
    out[6] = fourcc.charCodeAt(2);
    out[7] = fourcc.charCodeAt(3);
    let off = 8;
    for (const p of payloads) {
      out.set(p, off);
      off += p.byteLength;
    }
    return out;
  }

  function concatTwoUint8(a, b) {
    const out = new Uint8Array(a.byteLength + b.byteLength);
    out.set(a, 0);
    out.set(b, a.byteLength);
    return out;
  }

  function extractAvcCodecFromMoov(bytes, moovStart, moovEnd) {
    for (let i = moovStart + 8; i + 8 <= moovEnd; i++) {
      if (bytes[i] === 0x61 && bytes[i + 1] === 0x76 && bytes[i + 2] === 0x63 && bytes[i + 3] === 0x43) {
        if (bytes[i + 4] === 1) {
          const prof = hexByte(bytes[i + 5]);
          const compat = hexByte(bytes[i + 6]);
          const level = hexByte(bytes[i + 7]);
          return `video/mp4; codecs="avc1.${prof}${compat}${level}"`;
        }
      }
    }
    return "";
  }

  function resolveSupportedMseAvcCodec(rawCodec) {
    if (typeof MediaSource !== "function" || typeof MediaSource.isTypeSupported !== "function") {
      return "";
    }
    if (rawCodec && MediaSource.isTypeSupported(rawCodec)) {
      return rawCodec;
    }
    const genericHigh = 'video/mp4; codecs="avc1.640033"';
    if (MediaSource.isTypeSupported(genericHigh)) {
      return genericHigh;
    }
    return "";
  }

  function findDirectBoxes(bytes, start, end) {
    const list = [];
    let pos = start;
    while (pos + 8 <= end) {
      let sz = readU32BE(bytes, pos);
      let hdr = 8;
      if (sz === 1) {
        if (pos + 16 > end) break;
        const hi = readU32BE(bytes, pos + 8);
        const lo = readU32BE(bytes, pos + 12);
        sz = hi * 4294967296 + lo;
        hdr = 16;
      } else if (sz === 0) {
        sz = end - pos;
      }
      if (sz < hdr || pos + sz > end) break;
      const type = String.fromCharCode(bytes[pos + 4], bytes[pos + 5], bytes[pos + 6], bytes[pos + 7]);
      list.push({ type, start: pos, dataStart: pos + hdr, end: pos + sz, size: sz });
      pos += sz;
    }
    return list;
  }

  function parseFohContentRectFromFreeBox(bytes, boxStart, boxSize) {
    // 32-byte ISO-BMFF `free` box: [size=32]['free']['FOHRECT1'][uint16 fw, fh, cx, cy, cw, ch][0,0,0,0]
    if (boxSize !== 32 || boxStart + 32 > bytes.byteLength) return null;
    const magic = "FOHRECT1";
    for (let i = 0; i < 8; i++) {
      if (bytes[boxStart + 8 + i] !== magic.charCodeAt(i)) return null;
    }
    const fw = readU16BE(bytes, boxStart + 16);
    const fh = readU16BE(bytes, boxStart + 18);
    const cx = readU16BE(bytes, boxStart + 20);
    const cy = readU16BE(bytes, boxStart + 22);
    const cw = readU16BE(bytes, boxStart + 24);
    const ch = readU16BE(bytes, boxStart + 26);
    if (fw < 2 || fh < 2 || cw < 2 || ch < 2 || cx + cw > fw || cy + ch > fh) {
      return null;
    }
    return { fw, fh, cx, cy, cw, ch };
  }

  function parseFohPreviewBlobFromFreeBox(bytes, boxStart, boxSize) {
    // ISO-BMFF `free` box: [uint32 size]['free']['FOHPREV1'][1920x1080 JPEG bytes]
    if (boxSize <= 20 || boxStart + boxSize > bytes.byteLength || typeof Blob !== "function") return null;
    const magic = "FOHPREV1";
    for (let i = 0; i < 8; i++) {
      if (bytes[boxStart + 8 + i] !== magic.charCodeAt(i)) return null;
    }
    return new Blob([bytes.subarray(boxStart + 16, boxStart + boxSize)], { type: "image/jpeg" });
  }

  function extractVideoDimensionsFromTrak(bytes, tkhd, stsd) {
    let codedW = 0;
    let codedH = 0;
    if (stsd && stsd.dataStart + 8 <= stsd.end) {
      const entryStart = stsd.dataStart + 8;
      if (entryStart + 36 <= stsd.end) {
        codedW = readU16BE(bytes, entryStart + 32);
        codedH = readU16BE(bytes, entryStart + 34);
      }
    }
    let dispW = 0;
    let dispH = 0;
    if (tkhd) {
      const ver = bytes[tkhd.start + 8];
      if (ver === 0 && tkhd.size >= 92 && tkhd.start + 92 <= bytes.byteLength) {
        dispW = readU32BE(bytes, tkhd.start + 84) >>> 16;
        dispH = readU32BE(bytes, tkhd.start + 88) >>> 16;
      } else if (ver === 1 && tkhd.size >= 104 && tkhd.start + 104 <= bytes.byteLength) {
        dispW = readU32BE(bytes, tkhd.start + 96) >>> 16;
        dispH = readU32BE(bytes, tkhd.start + 100) >>> 16;
      }
    }
    const width = (dispW > 1 && dispH > 1) ? dispW : (codedW > 1 ? codedW : 1920);
    const height = (dispW > 1 && dispH > 1) ? dispH : (codedH > 1 ? codedH : 1080);
    return { width, height };
  }

  function extractVideoDimensionsFromMoov(bytes, moovStart, moovEnd) {
    const moovBoxes = findDirectBoxes(bytes, moovStart, moovEnd);
    const moov = moovBoxes.find((b) => b.type === "moov");
    const kids = moov
      ? findDirectBoxes(bytes, moov.dataStart, moov.end)
      : findDirectBoxes(bytes, moovStart + 8, moovEnd);
    for (const tb of kids) {
      if (tb.type !== "trak") continue;
      const tkids = findDirectBoxes(bytes, tb.dataStart, tb.end);
      const tkhd = tkids.find((b) => b.type === "tkhd");
      const mdia = tkids.find((b) => b.type === "mdia");
      if (!mdia) continue;
      const minf = findDirectBoxes(bytes, mdia.dataStart, mdia.end).find((b) => b.type === "minf");
      if (!minf) continue;
      const minfKids = findDirectBoxes(bytes, minf.dataStart, minf.end);
      if (!minfKids.some((b) => b.type === "vmhd")) continue;
      const stbl = minfKids.find((b) => b.type === "stbl");
      const stsd = stbl ? findDirectBoxes(bytes, stbl.dataStart, stbl.end).find((b) => b.type === "stsd") : null;
      return extractVideoDimensionsFromTrak(bytes, tkhd, stsd);
    }
    return { width: 1920, height: 1080 };
  }

  /**
   * Builds a multi-GOP fragmented W3C MSE asset (`{ codec, initBytes, fragments, fragDurationsSec,
   * firstPtsSec, durationSec, totalBytes, contentRect }`) from either a standard non-fragmented H.264
   * `.mp4` (stripping any audio track) or an already-fragmented H.264 `.mp4`.
   * Used for both 4K still-image fMP4s and real multi-minute looping background videos so all background
   * videos share ONE persistent `MediaSource` `<video>` element locked on Android TV's 4K hardware underlay.
   */
  function buildMseVideoAssetFromStandardMp4(bytes, maxSamples, targetFragSec) {
    const topBoxes = findDirectBoxes(bytes, 0, bytes.byteLength);
    const moovBox = topBoxes.find((b) => b.type === "moov");
    if (!moovBox) return null;

    const codec = resolveSupportedMseAvcCodec(extractAvcCodecFromMoov(bytes, moovBox.start, moovBox.end));
    if (!codec) return null;

    const moovKids = findDirectBoxes(bytes, moovBox.dataStart, moovBox.end);
    const mvhdBox = moovKids.find((b) => b.type === "mvhd");
    if (!mvhdBox || mvhdBox.size < 32) return null;

    let videoTrak = null;
    for (const tb of moovKids) {
      if (tb.type !== "trak") continue;
      const tkids = findDirectBoxes(bytes, tb.dataStart, tb.end);
      const tkhd = tkids.find((b) => b.type === "tkhd");
      const mdia = tkids.find((b) => b.type === "mdia");
      if (!tkhd || !mdia) continue;
      const mkids = findDirectBoxes(bytes, mdia.dataStart, mdia.end);
      const mdhd = mkids.find((b) => b.type === "mdhd");
      const hdlr = mkids.find((b) => b.type === "hdlr");
      const minf = mkids.find((b) => b.type === "minf");
      if (!mdhd || !hdlr || !minf) continue;
      const minfKids = findDirectBoxes(bytes, minf.dataStart, minf.end);
      const vmhd = minfKids.find((b) => b.type === "vmhd");
      const dinf = minfKids.find((b) => b.type === "dinf");
      const stbl = minfKids.find((b) => b.type === "stbl");
      if (vmhd && dinf && stbl) {
        videoTrak = { tkhd, mdhd, hdlr, vmhd, dinf, stbl };
        break;
      }
    }
    if (!videoTrak) return null;

    const stblKids = findDirectBoxes(bytes, videoTrak.stbl.dataStart, videoTrak.stbl.end);
    const stsd = stblKids.find((b) => b.type === "stsd");
    const stts = stblKids.find((b) => b.type === "stts");
    const stsc = stblKids.find((b) => b.type === "stsc");
    const stsz = stblKids.find((b) => b.type === "stsz");
    const stco = stblKids.find((b) => b.type === "stco");
    const co64 = stblKids.find((b) => b.type === "co64");
    const stss = stblKids.find((b) => b.type === "stss");
    const ctts = stblKids.find((b) => b.type === "ctts");
    if (!stsd || !stts || !stsc || !stsz || (!stco && !co64)) return null;
    if (!extractAvcCodecFromMoov(bytes, stsd.start, stsd.end)) return null;

    const mdhdOrigVer = bytes[videoTrak.mdhd.start + 8];
    const timescale = mdhdOrigVer === 1
      ? readU32BE(bytes, videoTrak.mdhd.start + 28)
      : readU32BE(bytes, videoTrak.mdhd.start + 20);
    if (!timescale || timescale <= 0) return null;

    // 1. Sample sizes (`stsz`)
    if (stsz.dataStart + 12 > stsz.end) return null;
    const defaultSampleSize = readU32BE(bytes, stsz.dataStart + 4);
    const sampleCount = readU32BE(bytes, stsz.dataStart + 8);
    if (sampleCount < 1 || sampleCount > (maxSamples || 60000)) return null;
    const sampleSizes = new Uint32Array(sampleCount);
    if (defaultSampleSize > 0) {
      sampleSizes.fill(defaultSampleSize);
    } else {
      if (stsz.dataStart + 12 + sampleCount * 4 > stsz.end) return null;
      for (let i = 0; i < sampleCount; i++) {
        const s = readU32BE(bytes, stsz.dataStart + 12 + i * 4);
        if (s <= 0) return null;
        sampleSizes[i] = s;
      }
    }

    // 2. Chunk offsets (`stco` / `co64`) + Sample-to-Chunk (`stsc`) -> per-sample file offsets
    let chunkOffsets = null;
    if (stco) {
      const nChunks = readU32BE(bytes, stco.dataStart + 4);
      if (nChunks < 1 || stco.dataStart + 8 + nChunks * 4 > stco.end) return null;
      chunkOffsets = new Float64Array(nChunks);
      for (let i = 0; i < nChunks; i++) chunkOffsets[i] = readU32BE(bytes, stco.dataStart + 8 + i * 4);
    } else {
      const nChunks = readU32BE(bytes, co64.dataStart + 4);
      if (nChunks < 1 || co64.dataStart + 8 + nChunks * 8 > co64.end) return null;
      chunkOffsets = new Float64Array(nChunks);
      for (let i = 0; i < nChunks; i++) {
        const hi = readU32BE(bytes, co64.dataStart + 8 + i * 8);
        const lo = readU32BE(bytes, co64.dataStart + 12 + i * 8);
        chunkOffsets[i] = hi * 4294967296 + lo;
      }
    }

    const stscEntries = readU32BE(bytes, stsc.dataStart + 4);
    if (stscEntries < 1 || stsc.dataStart + 8 + stscEntries * 12 > stsc.end) return null;
    const sampleOffsets = new Float64Array(sampleCount);
    let sampleIdx = 0;
    for (let e = 0; e < stscEntries && sampleIdx < sampleCount; e++) {
      const firstChunk1 = readU32BE(bytes, stsc.dataStart + 8 + e * 12);
      const samplesPerChunk = readU32BE(bytes, stsc.dataStart + 12 + e * 12);
      const nextFirstChunk1 = (e + 1 < stscEntries)
        ? readU32BE(bytes, stsc.dataStart + 8 + (e + 1) * 12)
        : (chunkOffsets.length + 1);
      if (firstChunk1 < 1) return null;
      if (samplesPerChunk === 0) continue;
      for (let c1 = firstChunk1; c1 < nextFirstChunk1 && c1 <= chunkOffsets.length && sampleIdx < sampleCount; c1++) {
        let curOff = chunkOffsets[c1 - 1];
        for (let k = 0; k < samplesPerChunk && sampleIdx < sampleCount; k++) {
          if (curOff < 0 || curOff + sampleSizes[sampleIdx] > bytes.byteLength) return null;
          sampleOffsets[sampleIdx] = curOff;
          curOff += sampleSizes[sampleIdx];
          sampleIdx++;
        }
      }
    }
    if (sampleIdx !== sampleCount) return null;

    // 3. Per-sample durations (`stts`), sync flags (`stss`), and optional composition offsets (`ctts`)
    const sttsEntries = readU32BE(bytes, stts.dataStart + 4);
    const sampleDurations = new Uint32Array(sampleCount);
    const fallbackDelta = Math.max(1, Math.round(timescale / 30));
    sampleDurations.fill(fallbackDelta);
    let dIdx = 0;
    for (let e = 0; e < sttsEntries && dIdx < sampleCount; e++) {
      if (stts.dataStart + 8 + (e + 1) * 8 > stts.end) break;
      const cnt = readU32BE(bytes, stts.dataStart + 8 + e * 8);
      const delta = readU32BE(bytes, stts.dataStart + 12 + e * 8) || fallbackDelta;
      for (let k = 0; k < cnt && dIdx < sampleCount; k++) {
        sampleDurations[dIdx++] = delta;
      }
    }

    const isSync = new Uint8Array(sampleCount);
    if (stss && stss.dataStart + 8 <= stss.end) {
      const syncCount = readU32BE(bytes, stss.dataStart + 4);
      for (let i = 0; i < syncCount && stss.dataStart + 8 + (i + 1) * 4 <= stss.end; i++) {
        const s1 = readU32BE(bytes, stss.dataStart + 8 + i * 4);
        if (s1 >= 1 && s1 <= sampleCount) isSync[s1 - 1] = 1;
      }
    } else {
      isSync.fill(1);
    }
    isSync[0] = 1;

    let ctsOffsets = null;
    if (ctts && ctts.dataStart + 8 <= ctts.end) {
      const cttsEntries = readU32BE(bytes, ctts.dataStart + 4);
      if (cttsEntries > 0) {
        ctsOffsets = new Int32Array(sampleCount);
        let cIdx = 0;
        for (let e = 0; e < cttsEntries && cIdx < sampleCount; e++) {
          if (ctts.dataStart + 8 + (e + 1) * 8 > ctts.end) break;
          const cnt = readU32BE(bytes, ctts.dataStart + 8 + e * 8);
          const off = readI32BE(bytes, ctts.dataStart + 12 + e * 8);
          for (let k = 0; k < cnt && cIdx < sampleCount; k++) {
            ctsOffsets[cIdx++] = off;
          }
        }
      }
    }

    const sampleDts = new Float64Array(sampleCount + 1);
    const minFuturePts = new Float64Array(sampleCount);
    let curDts = 0;
    let minPts = Infinity;
    let maxEndPts = -Infinity;
    for (let i = 0; i < sampleCount; i++) {
      sampleDts[i] = curDts;
      const cts = ctsOffsets ? ctsOffsets[i] : 0;
      const pts = curDts + cts;
      const endPts = pts + sampleDurations[i];
      if (pts < minPts) minPts = pts;
      if (endPts > maxEndPts) maxEndPts = endPts;
      curDts += sampleDurations[i];
    }
    sampleDts[sampleCount] = curDts;
    if (!Number.isFinite(minPts) || !(maxEndPts > minPts)) return null;

    let runningMinPts = Infinity;
    for (let i = sampleCount - 1; i >= 0; i--) {
      const pts = sampleDts[i] + (ctsOffsets ? ctsOffsets[i] : 0);
      if (pts < runningMinPts) runningMinPts = pts;
      minFuturePts[i] = runningMinPts;
    }

    // 4. Normalize `mvhd`, `tkhd`, and `mdhd` (zero timestamps & duration so initBytes stays deterministic!)
    const tkhdClone = bytes.slice(videoTrak.tkhd.start, videoTrak.tkhd.end);
    const tkhdVer = tkhdClone[8];
    const trackId = tkhdVer === 1 ? readU32BE(tkhdClone, 28) : readU32BE(tkhdClone, 20);
    if (tkhdVer === 1 && tkhdClone.byteLength >= 44) {
      tkhdClone.fill(0, 12, 28);
      tkhdClone.fill(0, 36, 44);
    } else if (tkhdClone.byteLength >= 32) {
      tkhdClone.fill(0, 12, 20);
      tkhdClone.fill(0, 28, 32);
    }

    const mvhdClone = bytes.slice(mvhdBox.start, mvhdBox.end);
    const mvhdVer = mvhdClone[8];
    if (mvhdVer === 1 && mvhdClone.byteLength >= 40) {
      mvhdClone.fill(0, 12, 28);
      mvhdClone.fill(0, 32, 40);
    } else if (mvhdClone.byteLength >= 28) {
      mvhdClone.fill(0, 12, 20);
      mvhdClone.fill(0, 24, 28);
    }

    const mdhdClone = bytes.slice(videoTrak.mdhd.start, videoTrak.mdhd.end);
    const mdhdVer = mdhdClone[8];
    if (mdhdVer === 1 && mdhdClone.byteLength >= 40) {
      mdhdClone.fill(0, 12, 28);
      mdhdClone.fill(0, 32, 40);
    } else if (mdhdClone.byteLength >= 28) {
      mdhdClone.fill(0, 12, 20);
      mdhdClone.fill(0, 24, 28);
    }

    const empty8 = new Uint8Array(8);
    const empty12 = new Uint8Array(12);
    const newStbl = makeMp4Box("stbl", [
      bytes.subarray(stsd.start, stsd.end),
      makeMp4Box("stts", [empty8]),
      makeMp4Box("stsc", [empty8]),
      makeMp4Box("stsz", [empty12]),
      makeMp4Box("stco", [empty8])
    ]);
    const newMinf = makeMp4Box("minf", [
      bytes.subarray(videoTrak.vmhd.start, videoTrak.vmhd.end),
      bytes.subarray(videoTrak.dinf.start, videoTrak.dinf.end),
      newStbl
    ]);
    const newMdia = makeMp4Box("mdia", [
      mdhdClone,
      bytes.subarray(videoTrak.hdlr.start, videoTrak.hdlr.end),
      newMinf
    ]);
    const newTrak = makeMp4Box("trak", [tkhdClone, newMdia]);

    const trexPayload = new Uint8Array(24);
    writeU32BE(trexPayload, 4, trackId || 1);
    writeU32BE(trexPayload, 8, 1);
    const mvex = makeMp4Box("mvex", [makeMp4Box("trex", [trexPayload])]);
    const newMoov = makeMp4Box("moov", [mvhdClone, newTrak, mvex]);

    const ftypPayload = new Uint8Array([
      0x69, 0x73, 0x6f, 0x6d, 0x00, 0x00, 0x02, 0x00,
      0x69, 0x73, 0x6f, 0x6d, 0x69, 0x73, 0x6f, 0x35, 0x6d, 0x70, 0x34, 0x32
    ]);
    const ftypBox = makeMp4Box("ftyp", [ftypPayload]);
    const initBytes = concatTwoUint8(ftypBox, newMoov);

    // 5. Partition samples into closed-GOP `[moof + mdat]` fragments
    const gopRanges = [];
    if (targetFragSec > 0) {
      const targetTicks = targetFragSec * timescale;
      let segStart = 0;
      for (let i = 1; i < sampleCount; i++) {
        if (isSync[i] === 1 && (sampleDts[i] - sampleDts[segStart]) >= targetTicks) {
          const idrPts = sampleDts[i] + (ctsOffsets ? ctsOffsets[i] : 0);
          if (minFuturePts[i] >= idrPts) {
            gopRanges.push([segStart, i]);
            segStart = i;
          }
        }
      }
      gopRanges.push([segStart, sampleCount]);
    } else {
      gopRanges.push([0, sampleCount]);
    }

    const hasCtts = Boolean(ctsOffsets);
    const entryBytes = hasCtts ? 16 : 12;
    const trunFlags = 0x000001 | 0x000100 | 0x000200 | 0x000400 | (hasCtts ? 0x000800 : 0);
    const tfhdPayload = new Uint8Array(8);
    writeU32BE(tfhdPayload, 0, 0x00020000);
    writeU32BE(tfhdPayload, 4, trackId || 1);
    const tfhdBox = makeMp4Box("tfhd", [tfhdPayload]);

    const fragments = new Array(gopRanges.length);
    const fragDurationsSec = new Array(gopRanges.length);
    let totalBytes = initBytes.byteLength;

    for (let g = 0; g < gopRanges.length; g++) {
      const s0 = gopRanges[g][0];
      const s1 = gopRanges[g][1];
      const count = s1 - s0;
      let segPayloadBytes = 0;
      for (let i = s0; i < s1; i++) segPayloadBytes += sampleSizes[i];

      const mfhdPayload = new Uint8Array(8);
      writeU32BE(mfhdPayload, 4, g + 1);
      const mfhdBox = makeMp4Box("mfhd", [mfhdPayload]);

      const baseDts = sampleDts[s0];
      const tfdtPayload = new Uint8Array(12);
      tfdtPayload[0] = 1;
      const hi = Math.floor(baseDts / 4294967296) >>> 0;
      const lo = (baseDts - hi * 4294967296) >>> 0;
      writeU32BE(tfdtPayload, 4, hi);
      writeU32BE(tfdtPayload, 8, lo);
      const tfdtBox = makeMp4Box("tfdt", [tfdtPayload]);

      const trunPayload = new Uint8Array(12 + count * entryBytes);
      writeU32BE(trunPayload, 0, ((hasCtts ? 1 : 0) << 24) | trunFlags);
      writeU32BE(trunPayload, 4, count);

      const trafSize = 8 + tfhdBox.byteLength + tfdtBox.byteLength + (8 + trunPayload.byteLength);
      const moofSize = 8 + mfhdBox.byteLength + trafSize;
      writeU32BE(trunPayload, 8, moofSize + 8);

      for (let k = 0; k < count; k++) {
        const i = s0 + k;
        const base = 12 + k * entryBytes;
        writeU32BE(trunPayload, base, sampleDurations[i]);
        writeU32BE(trunPayload, base + 4, sampleSizes[i]);
        writeU32BE(trunPayload, base + 8, (k === 0 || isSync[i]) ? 0x02000000 : 0x01010000);
        if (hasCtts) {
          writeU32BE(trunPayload, base + 12, ctsOffsets[i] >>> 0);
        }
      }
      const trunBox = makeMp4Box("trun", [trunPayload]);
      const trafBox = makeMp4Box("traf", [tfhdBox, tfdtBox, trunBox]);
      const moofBox = makeMp4Box("moof", [mfhdBox, trafBox]);

      const frag = new Uint8Array(moofBox.byteLength + 8 + segPayloadBytes);
      frag.set(moofBox, 0);
      let mOff = moofBox.byteLength;
      writeU32BE(frag, mOff, 8 + segPayloadBytes);
      frag[mOff + 4] = 0x6d; frag[mOff + 5] = 0x64; frag[mOff + 6] = 0x61; frag[mOff + 7] = 0x74;
      mOff += 8;
      for (let i = s0; i < s1; i++) {
        const sOff = sampleOffsets[i];
        const sLen = sampleSizes[i];
        frag.set(bytes.subarray(sOff, sOff + sLen), mOff);
        mOff += sLen;
      }
      fragments[g] = frag;
      fragDurationsSec[g] = Math.max(0.016, (sampleDts[s1] - sampleDts[s0]) / timescale);
      totalBytes += frag.byteLength;
    }

    let contentRect = null;
    for (const b of topBoxes) {
      if (b.type === "free") {
        const r = parseFohContentRectFromFreeBox(bytes, b.start, b.size);
        if (r) contentRect = r;
      }
    }

    const dims = extractVideoDimensionsFromTrak(bytes, videoTrak.tkhd, stsd);

    return {
      codec,
      width: dims.width,
      height: dims.height,
      initBytes,
      fragments,
      fragDurationsSec,
      firstPtsSec: minPts / timescale,
      durationSec: Math.max(0.033, (maxEndPts - minPts) / timescale),
      totalBytes,
      contentRect
    };
  }

  function remuxStandardMp4ToFmp4(bytes) {
    const asset = buildMseVideoAssetFromStandardMp4(bytes, 512, 0);
    if (!asset || asset.fragments.length === 0) return null;
    return {
      codec: asset.codec,
      width: asset.width,
      height: asset.height,
      initBytes: asset.initBytes,
      mediaBytes: asset.fragments[0],
      fullBytes: concatTwoUint8(asset.initBytes, asset.fragments[0]),
      firstPtsSec: asset.firstPtsSec || 0,
      durationSec: asset.durationSec || 0.30,
      contentRect: asset.contentRect
    };
  }

  function chainCallbacks(a, b) {
    if (typeof a !== "function") return (typeof b === "function") ? b : null;
    if (typeof b !== "function" || a === b) return a;
    return (...args) => {
      try { a(...args); } finally { b(...args); }
    };
  }

  function parseMseLoopVideoAsset(bytes) {
    if (!(bytes instanceof Uint8Array) || bytes.byteLength < 64) return null;
    if (typeof MediaSource !== "function" || typeof MediaSource.isTypeSupported !== "function") {
      return null;
    }
    const topBoxes = findDirectBoxes(bytes, 0, bytes.byteLength);
    const moovBox = topBoxes.find((b) => b.type === "moov");
    if (!moovBox) return null;
    const hasMoof = topBoxes.some((b) => b.type === "moof");
    if (!hasMoof) {
      // 1.0s closed-GOP fragments keep per-append byte copies tiny (<1.5 ms on Cast ARM)
      // while allowing >= 2.8s multi-fragment pre-roll before MediaCodec seeks/starts.
      return buildMseVideoAssetFromStandardMp4(bytes, 60000, 1.0);
    }

    const codec = resolveSupportedMseAvcCodec(extractAvcCodecFromMoov(bytes, moovBox.start, moovBox.end));
    if (!codec) return null;

    let timescale = 30000;
    const moovKids = findDirectBoxes(bytes, moovBox.dataStart, moovBox.end);
    for (const tb of moovKids) {
      if (tb.type !== "trak") continue;
      const mdia = findDirectBoxes(bytes, tb.dataStart, tb.end).find((b) => b.type === "mdia");
      if (!mdia) continue;
      const mdhd = findDirectBoxes(bytes, mdia.dataStart, mdia.end).find((b) => b.type === "mdhd");
      if (mdhd) {
        const ver = bytes[mdhd.start + 8];
        const ts = ver === 1 ? readU32BE(bytes, mdhd.start + 28) : readU32BE(bytes, mdhd.start + 20);
        if (ts > 0) { timescale = ts; break; }
      }
    }

    let firstMoofIdx = -1;
    const fragments = [];
    const fragDurationsSec = [];
    let totalDurationSec = 0;
    for (let i = 0; i < topBoxes.length; i++) {
      if (topBoxes[i].type === "moof" && i + 1 < topBoxes.length && topBoxes[i + 1].type === "mdat") {
        if (firstMoofIdx < 0) firstMoofIdx = i;
        const m0 = topBoxes[i];
        const m1 = topBoxes[i + 1];
        fragments.push(bytes.subarray(m0.start, m1.end));

        let ticks = 0;
        const traf = findDirectBoxes(bytes, m0.dataStart, m0.end).find((b) => b.type === "traf");
        if (traf) {
          const trun = findDirectBoxes(bytes, traf.dataStart, traf.end).find((b) => b.type === "trun");
          if (trun && trun.dataStart + 8 <= trun.end) {
            const flags = readU32BE(bytes, trun.dataStart) & 0xffffff;
            const sc = readU32BE(bytes, trun.dataStart + 4);
            let off = trun.dataStart + 8 + ((flags & 0x1) ? 4 : 0) + ((flags & 0x4) ? 4 : 0);
            const hasDur = Boolean(flags & 0x100);
            const step = (hasDur ? 4 : 0) + ((flags & 0x200) ? 4 : 0) + ((flags & 0x400) ? 4 : 0) + ((flags & 0x800) ? 4 : 0);
            if (hasDur && step > 0) {
              for (let k = 0; k < sc && off + step <= trun.end; k++) {
                ticks += readU32BE(bytes, off);
                off += step;
              }
            }
          }
        }
        const durSec = ticks > 0 ? (ticks / timescale) : 0.5;
        fragDurationsSec.push(durSec);
        totalDurationSec += durSec;
      }
    }
    if (firstMoofIdx <= 0 || fragments.length === 0) return null;
    const initBytes = bytes.subarray(0, topBoxes[firstMoofIdx].start);
    let totalBytes = initBytes.byteLength;
    for (const f of fragments) totalBytes += f.byteLength;

    let contentRect = null;
    for (const b of topBoxes) {
      if (b.type === "free") {
        const r = parseFohContentRectFromFreeBox(bytes, b.start, b.size);
        if (r) contentRect = r;
      }
    }
    const dims = extractVideoDimensionsFromMoov(bytes, moovBox.start, moovBox.end);

    return {
      codec,
      width: dims.width,
      height: dims.height,
      initBytes,
      fragments,
      fragDurationsSec,
      firstPtsSec: 0,
      durationSec: Math.max(0.033, totalDurationSec),
      totalBytes,
      contentRect
    };
  }

  /**
   * Parses a W3C MSE fragmented MP4 (`ftyp + moov + moof + mdat`) produced by `encodeStillImageToMp4()`
   * (or transparently remuxes a standard single-track H.264 MP4 from `QMediaRecorder`).
   * Returns `{ codec, initBytes, mediaBytes, fullBytes, contentRect }` when valid and supported by `MediaSource`,
   * or `null` for environments without MSE.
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
    let contentRect = null;
    let previewBlob = null;
    const len = bytes.byteLength;

    while (pos + 8 <= len) {
      const boxSize = readU32BE(bytes, pos);
      if (boxSize < 8 || pos + boxSize > len) break;

      if (boxTypeIs(bytes, pos + 4, "moov")) {
        moovStart = pos;
        moovEnd = pos + boxSize;
      } else if (boxTypeIs(bytes, pos + 4, "moof")) {
        if (moofStart < 0) moofStart = pos;
      } else if (boxTypeIs(bytes, pos + 4, "mdat")) {
        if (moofStart >= 0) mdatEnd = pos + boxSize;
      } else if (boxTypeIs(bytes, pos + 4, "free")) {
        const parsedRect = parseFohContentRectFromFreeBox(bytes, pos, boxSize);
        if (parsedRect) {
          contentRect = parsedRect;
        } else {
          const parsedPreview = parseFohPreviewBlobFromFreeBox(bytes, pos, boxSize);
          if (parsedPreview) previewBlob = parsedPreview;
        }
      }
      pos += boxSize;
    }

    if (moovStart >= 0 && moofStart < 0) {
      return remuxStandardMp4ToFmp4(bytes);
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

    const dims = extractVideoDimensionsFromMoov(bytes, moovStart, moovEnd);

    return {
      codec,
      width: dims.width,
      height: dims.height,
      initBytes: bytes.subarray(0, moofStart),
      mediaBytes: bytes.subarray(moofStart, mdatEnd),
      fullBytes: mdatEnd === len ? bytes : bytes.subarray(0, mdatEnd),
      firstPtsSec: 0,
      durationSec: 0.30,
      contentRect,
      previewBlob
    };
  }

  async function decodeBase64ChunksToUint8Array(b64Chunks, consumeChunks = false) {
    if (typeof Uint8Array.fromBase64 === "function") {
      const parts = new Array(b64Chunks.length);
      let totalBytes = 0;
      for (let i = 0; i < b64Chunks.length; i++) {
        const arr = Uint8Array.fromBase64(b64Chunks[i] || "");
        if (consumeChunks) b64Chunks[i] = "";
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
    if (typeof fetch === "function") {
      try {
        const batchSize = 24;
        const buffers = [];
        let totalBytes = 0;
        for (let i = 0; i < b64Chunks.length; i += batchSize) {
          const end = Math.min(b64Chunks.length, i + batchSize);
          const joined = b64Chunks.slice(i, end).join("");
          const ab = await fetch("data:application/octet-stream;base64," + joined).then((r) => r.arrayBuffer());
          if (consumeChunks) {
            for (let j = i; j < end; j++) b64Chunks[j] = "";
          }
          buffers.push(new Uint8Array(ab));
          totalBytes += ab.byteLength;
        }
        const out = new Uint8Array(totalBytes);
        let offset = 0;
        for (const buf of buffers) {
          out.set(buf, offset);
          offset += buf.byteLength;
        }
        return out;
      } catch (_) {}
    }
    const parts = new Array(b64Chunks.length);
    let totalBytes = 0;
    for (let i = 0; i < b64Chunks.length; i++) {
      const arr = base64ToUint8Array(b64Chunks[i] || "");
      if (consumeChunks) b64Chunks[i] = "";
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
      this.autoplayUnlockBtnEl = document.getElementById("autoplay-unlock-btn");

      this.canvasWidth = 1920;
      this.canvasHeight = 1080;
      this.stageScale = 1;
      this.layout = null;
      this.state = null;
      this._appliedCanvasRect = { left: 0, top: 0, width: 1920, height: 1080 };
      this._pinnedBgViewportRect = null;
      this._displayedBgVideoWidth = 1920;
      this._displayedBgVideoHeight = 1080;
      this._displayedBgFitMode = "fill";
      this._targetBgFitMode = "fill";
      this._pendingLayoutMsg = null;
      this._pendingSceneTimer = null;
      this._pendingScene = null;
      this._pendingSceneGen = 0;

      this.widgetDomMap = new Map();
      this.timerDomEntries = [];
      this.timersById = new Map();
      this.pendingFontChunks = new Map();
      this.loadedFonts = new Set();

      this.useHttpMedia = false;
      this._autoplayBlocked = false;
      this._suppressAutoplayOverlay = false;
      this.mediaRevs = new Map();
      this.prefetchedImages = new Map();
      this.prefetchedVideoUrls = new Set();
      this.bgLayerEl = null;
      this.bgSlots = [];
      this.activeBgSlotIdx = -1;
      this.standbyBgSlotIdx = -1;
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
      this.timersLayerEl = null;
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
      if (this.autoplayUnlockBtnEl) {
        this.autoplayUnlockBtnEl.addEventListener("click", () => {
          this.resumeBlockedVideos();
        });
      }
    }

    enableHttpMediaMode(options) {
      this.useHttpMedia = true;
      this._suppressAutoplayOverlay = Boolean(options && options.suppressAutoplayOverlay);
      if (this._suppressAutoplayOverlay && this.autoplayUnlockBtnEl) {
        this.autoplayUnlockBtnEl.hidden = true;
      }
      if (this.bgMseChannel) {
        this._teardownMseChannel(this.bgMseChannel);
        this.bgMseChannel = null;
      }
      for (const record of this.widgetDomMap.values()) {
        if (record && record.mseChannel) {
          this._teardownMseChannel(record.mseChannel);
          record.mseChannel = null;
        }
      }
    }

    _rememberMediaRev(mediaId, rev) {
      if (!mediaId || !rev) return;
      const revStr = String(rev);
      this.mediaRevs.delete(mediaId);
      this.mediaRevs.set(mediaId, revStr);
      while (this.mediaRevs.size > 128) {
        const oldest = this.mediaRevs.keys().next().value;
        this.mediaRevs.delete(oldest);
      }
    }

    _setAutoplayOverlayVisible(visible) {
      this._autoplayBlocked = Boolean(visible);
      if (!this.autoplayUnlockBtnEl) return;
      const shouldShow = Boolean(visible) && this.useHttpMedia && !this._suppressAutoplayOverlay;
      this.autoplayUnlockBtnEl.hidden = !shouldShow;
    }

    _safePlayVideo(vid) {
      if (!vid) return;
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      let playPromise = null;
      try {
        playPromise = vid.play();
      } catch (err) {
        if (err && err.name === "NotAllowedError") {
          this._setAutoplayOverlayVisible(true);
        }
        return;
      }
      if (playPromise && typeof playPromise.then === "function") {
        playPromise.then(
          () => {
            if (this._autoplayBlocked) {
              this._setAutoplayOverlayVisible(false);
            }
          },
          (err) => {
            if (err && err.name === "NotAllowedError") {
              this._setAutoplayOverlayVisible(true);
            }
          }
        );
      }
    }

    _disarmForegroundVideoClockSync(vid) {
      if (!vid) return;
      if (typeof vid._clockSyncCleanup === "function") {
        const fn = vid._clockSyncCleanup;
        vid._clockSyncCleanup = null;
        fn();
      }
    }

    _syncForegroundVideoTime(vid, allowResume) {
      if (!vid) return false;
      const startEpochMs = vid._targetStartEpochMs || 0;
      if (!(startEpochMs > 0) || vid.loop) {
        return false;
      }
      if (vid.readyState < 1) {
        return false;
      }
      const elapsedSec = Math.max(0, (this.getSyncedHostNow() - startEpochMs) / 1000);
      const dur = (Number.isFinite(vid.duration) && vid.duration > 0) ? vid.duration : 0;
      if (dur > 0 && elapsedSec >= Math.max(0, dur - 0.04)) {
        const endPos = Math.max(0, dur - 0.04);
        if (Math.abs((vid.currentTime || 0) - endPos) > 0.05) {
          try { vid.currentTime = endPos; } catch (_) {}
        }
        if (!vid.paused) {
          try { vid.pause(); } catch (_) {}
        }
        return true;
      }
      if (elapsedSec > 0.28 && Math.abs((vid.currentTime || 0) - elapsedSec) > 0.30) {
        try { vid.currentTime = elapsedSec; } catch (_) {}
      } else if (elapsedSec <= 0.28 && (vid.currentTime || 0) > 0.45) {
        try { vid.currentTime = 0; } catch (_) {}
      }
      if (allowResume && vid.paused && !vid.ended) {
        this._safePlayVideo(vid);
      }
      return false;
    }

    _attachForegroundVideoClockSync(vid, startEpochMs) {
      if (!vid) return;
      this._disarmForegroundVideoClockSync(vid);
      const epoch = (typeof startEpochMs === "number" && Number.isFinite(startEpochMs) && startEpochMs > 0)
        ? startEpochMs
        : 0;
      vid._targetStartEpochMs = epoch;
      if (!(epoch > 0) || vid.loop) {
        if (!vid.ended) {
          this._safePlayVideo(vid);
        }
        return;
      }
      const onMeta = () => {
        this._syncForegroundVideoTime(vid, true);
      };
      vid.addEventListener("loadedmetadata", onMeta);
      vid._clockSyncCleanup = () => {
        vid.removeEventListener("loadedmetadata", onMeta);
      };
      if (vid.readyState >= 1) {
        const parkedAtEnd = this._syncForegroundVideoTime(vid, true);
        if (parkedAtEnd) return;
      }
      this._safePlayVideo(vid);
    }

    _resyncActiveForegroundVideos() {
      if (!this.state || this.state.clearForeground) return;
      for (const record of this.widgetDomMap.values()) {
        if (!record || !record.spec || record.spec.kind !== "slideImage" || !Array.isArray(record.videoEls)) continue;
        for (const idx of [record.activeVideoIdx, record.standbyVideoIdx]) {
          if (idx >= 0 && record.videoEls[idx] && record.videoEls[idx]._loadedSrc) {
            this._syncForegroundVideoTime(record.videoEls[idx], true);
          }
        }
      }
    }

    resumeBlockedVideos() {
      this._pulseKeepAwake();
      this._setAutoplayOverlayVisible(false);
      const bgCleared = Boolean(this.state && this.state.clearBackground);
      if (!bgCleared) {
        for (const idx of [this.activeBgVideoIdx, this.standbyBgVideoIdx]) {
          if (idx >= 0 && this.bgVideoEls[idx] && this.bgVideoEls[idx]._loadedSrc) {
            const vid = this.bgVideoEls[idx];
            if (vid.paused && (!vid.ended || vid.loop)) {
              this._safePlayVideo(vid);
            }
          }
        }
      }
      const fgCleared = Boolean(this.state && this.state.clearForeground);
      if (!fgCleared) {
        for (const record of this.widgetDomMap.values()) {
          if (!record || !record.spec || record.spec.kind !== "slideImage" || !Array.isArray(record.videoEls)) continue;
          for (const idx of [record.activeVideoIdx, record.standbyVideoIdx]) {
            if (idx >= 0 && record.videoEls[idx] && record.videoEls[idx]._loadedSrc) {
              const vid = record.videoEls[idx];
              if (vid._targetStartEpochMs > 0 && !vid.loop) {
                this._syncForegroundVideoTime(vid, true);
              } else if (vid.paused && (!vid.ended || vid.loop)) {
                this._safePlayVideo(vid);
              }
            }
          }
        }
      }
    }

    onPageVisible() {
      this._pulseKeepAwake();
      this.resumeBlockedVideos();
      this._renderTimers(true);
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

      const cssLeft = physLeft / dpr;
      const cssTop = physTop / dpr;

      this.stageScale = effectiveScale;
      this._appliedCanvasRect = { left: cssLeft, top: cssTop, width: cssW, height: cssH };
      this.canvasEl.style.left = `${cssLeft}px`;
      this.canvasEl.style.top = `${cssTop}px`;
      this.canvasEl.style.width = `${cssW}px`;
      this.canvasEl.style.height = `${cssH}px`;
      this.canvasEl.style.transform = "none";
      this.canvasEl.style.setProperty("--stage-scale", String(effectiveScale));
      this._syncPinnedBgElementStyles();
    }

    _syncBgSlotElementStyles(slot) {
      if (!slot) return;
      const dpr = (window.devicePixelRatio && window.devicePixelRatio > 0) ? window.devicePixelRatio : 1;
      const vw = window.innerWidth || 1920;
      const vh = window.innerHeight || 1080;
      const cur = this._appliedCanvasRect || { left: 0, top: 0, width: vw, height: vh };
      const isOutgoingActive = (slot.idx === this.activeBgSlotIdx);
      const pin = slot.pinnedRect || (isOutgoingActive ? this._pinnedBgViewportRect : null);
      const box = pin || cur;

      // Keep background `<video>` layout bounds permanently fixed at `(vw, vh)` with `object-fit: fill`
      // and apply `fill` (`cover`) or `fit` (`contain` centered) scaling via `transform: translate3d(...) scale(...)`.
      // Because `<video>`'s CSS width/height NEVER changes across layout resizes (e.g. 1920x1080 <-> 1920x640),
      // Chromium's `VideoFrameSubmitter` never allocates a new `viz::LocalSurfaceId`, eliminating the 1-2 frame
      // `SurfaceAggregator` top-left corner letterbox flash on Android TV / Google TV.
      const vidW = (slot.videoWidth > 1)
        ? slot.videoWidth
        : ((this._displayedBgVideoWidth > 1) ? this._displayedBgVideoWidth : 1920);
      const vidH = (slot.videoHeight > 1)
        ? slot.videoHeight
        : ((this._displayedBgVideoHeight > 1) ? this._displayedBgVideoHeight : 1080);
      const bgFitMode = (slot.fitMode === "fit") ? "fit" : "fill";
      const bgCr = slot.contentRect;
      const fw = (bgCr && bgCr.fw > 0) ? bgCr.fw : vidW;
      const fh = (bgCr && bgCr.fh > 0) ? bgCr.fh : vidH;
      const cx = (bgCr && bgCr.cw > 0) ? bgCr.cx : 0;
      const cy = (bgCr && bgCr.ch > 0) ? bgCr.cy : 0;
      const cw = (bgCr && bgCr.cw > 0) ? bgCr.cw : fw;
      const ch = (bgCr && bgCr.ch > 0) ? bgCr.ch : fh;

      const boxW = Math.max(1, box.width);
      const boxH = Math.max(1, box.height);
      const bgScale = (bgFitMode === "fit")
        ? Math.min(boxW / Math.max(1, cw), boxH / Math.max(1, ch))
        : Math.max(boxW / Math.max(1, cw), boxH / Math.max(1, ch));
      const destW = cw * bgScale;
      const destH = ch * bgScale;
      const destX = (box.left - cur.left) + (boxW - destW) * 0.5;
      const destY = (box.top - cur.top) + (boxH - destH) * 0.5;

      const localX = Math.round((destX - cx * bgScale) * dpr) / dpr;
      const localY = Math.round((destY - cy * bgScale) * dpr) / dpr;
      const physDestW = Math.max(1, Math.round(fw * bgScale * dpr));
      const physDestH = Math.max(1, Math.round(fh * bgScale * dpr));
      const sx = (physDestW / dpr) / Math.max(1, vw);
      const sy = (physDestH / dpr) / Math.max(1, vh);
      const transformStr = `translate3d(${localX}px, ${localY}px, 0) scale(${sx}, ${sy})`;
      const hasBakedBars = Boolean(bgCr && (cw < fw || ch < fh));
      const rawBackdrop = ((this.layout && this.layout.canvas && this.layout.canvas.backgroundColor) || "#000000")
        .trim().toLowerCase().replace(/\s+/g, "");
      const isOpaqueBlackBackdrop = (
        rawBackdrop === "#000000" ||
        rawBackdrop === "#000" ||
        rawBackdrop === "#000000ff" ||
        rawBackdrop === "#ff000000" ||
        rawBackdrop === "black" ||
        rawBackdrop === "rgb(0,0,0)" ||
        rawBackdrop === "rgba(0,0,0,1)" ||
        rawBackdrop === "rgba(0,0,0,1.0)"
      );
      const needsBgBarClip = Boolean(
        hasBakedBars &&
        bgFitMode === "fit" &&
        !isOpaqueBlackBackdrop
      );

      const vid = slot.videoEl;
      if (slot.fgBox) {
        // Single-SurfaceControl Chromecast foreground still (`activeBgMode === "mse-fg"`):
        // Map `fmp4.contentRect` into `slideImage`'s `(x, y, w, h, fitMode, cornerRadius)` while keeping
        // `<video>` CSS width/height permanently fixed at `(vw, vh)` (zero LocalSurfaceId reallocation).
        const fb = slot.fgBox;
        const refCanvasRect = (isOutgoingActive && fb.pinnedCanvasRect) ? fb.pinnedCanvasRect : cur;
        const cwCanvas = fb.canvasW > 0 ? fb.canvasW : 1920;
        const chCanvas = fb.canvasH > 0 ? fb.canvasH : 1080;
        const sxC = refCanvasRect.width / cwCanvas;
        const syC = refCanvasRect.height / chCanvas;
        const boxX = (refCanvasRect.left - cur.left) + (fb.x || 0) * sxC;
        const boxY = (refCanvasRect.top - cur.top) + (fb.y || 0) * syC;
        const boxW = Math.max(1, (fb.w > 0 ? fb.w : cwCanvas) * sxC);
        const boxH = Math.max(1, (fb.h > 0 ? fb.h : chCanvas) * syC);

        const cr = fb.contentRect;
        const fw = (cr && cr.fw > 0) ? cr.fw : ((slot.videoWidth > 1) ? slot.videoWidth : 3840);
        const fh = (cr && cr.fh > 0) ? cr.fh : ((slot.videoHeight > 1) ? slot.videoHeight : 2160);
        const cx = (cr && cr.cw > 0) ? cr.cx : 0;
        const cy = (cr && cr.ch > 0) ? cr.cy : 0;
        const cw = (cr && cr.cw > 0) ? cr.cw : fw;
        const ch = (cr && cr.ch > 0) ? cr.ch : fh;
        const fgFit = fb.fitMode || "fit";

        let destX = boxX, destY = boxY, destW = boxW, destH = boxH;
        let clipX = boxX, clipY = boxY, clipW = boxW, clipH = boxH;
        if (fgFit === "stretch") {
          destX = boxX; destY = boxY; destW = boxW; destH = boxH;
          clipX = boxX; clipY = boxY; clipW = boxW; clipH = boxH;
        } else if (fgFit === "fill") {
          const s = Math.max(boxW / cw, boxH / ch);
          destW = cw * s;
          destH = ch * s;
          destX = boxX + (boxW - destW) * 0.5;
          destY = boxY + (boxH - destH) * 0.5;
          clipX = boxX; clipY = boxY; clipW = boxW; clipH = boxH;
        } else {
          const s = Math.min(boxW / cw, boxH / ch);
          destW = cw * s;
          destH = ch * s;
          destX = boxX + (boxW - destW) * 0.5;
          destY = boxY + (boxH - destH) * 0.5;
          clipX = destX; clipY = destY;
          clipW = Math.max(1, destW);
          clipH = Math.max(1, destH);
        }

        const scaleX = destW / Math.max(1, cw);
        const scaleY = destH / Math.max(1, ch);
        const fullVidX = Math.round((destX - cx * scaleX) * dpr) / dpr;
        const fullVidY = Math.round((destY - cy * scaleY) * dpr) / dpr;
        const fullVidW = Math.max(1, Math.round(fw * scaleX * dpr)) / dpr;
        const fullVidH = Math.max(1, Math.round(fh * scaleY * dpr)) / dpr;

        const needsClip = Boolean(
          (fb.cornerRadius > 0) ||
          !fb.opaqueBlackStage ||
          fgFit === "fill"
        );
        if (slot.el) {
          if (needsClip) {
            const cX = Math.round(clipX * dpr) / dpr;
            const cY = Math.round(clipY * dpr) / dpr;
            const cW = Math.max(1, Math.round(clipW * dpr)) / dpr;
            const cH = Math.max(1, Math.round(clipH * dpr)) / dpr;
            const fgClipTransform = `translate3d(${fullVidX - cX}px, ${fullVidY - cY}px, 0) scale(${fullVidW / Math.max(1, vw)}, ${fullVidH / Math.max(1, vh)})`;
            slot.el.style.left = `${cX}px`;
            slot.el.style.top = `${cY}px`;
            slot.el.style.width = `${cW}px`;
            slot.el.style.height = `${cH}px`;
            slot.el.style.overflow = "hidden";
            slot.el.style.borderRadius = (fb.cornerRadius > 0) ? `${(fb.cornerRadius * sxC).toFixed(2)}px` : "";
            if (slot.bridgePreviewActive) {
              slot.el.style.zIndex = slot.bridgeZIndex || "1";
              slot.el.style.opacity = "0.996";
            }
            if (vid) {
              vid.style.left = "0px";
              vid.style.top = "0px";
              vid.style.width = `${vw}px`;
              vid.style.height = `${vh}px`;
              vid.style.objectFit = "fill";
              vid.style.transformOrigin = "0 0";
              vid.style.transform = fgClipTransform;
            }
            if (slot.bridgePreviewActive && slot.imgEl) {
              slot.imgEl.style.left = "0px";
              slot.imgEl.style.top = "0px";
              slot.imgEl.style.width = `${vw}px`;
              slot.imgEl.style.height = `${vh}px`;
              slot.imgEl.style.objectFit = "fill";
              slot.imgEl.style.transformOrigin = "0 0";
              slot.imgEl.style.transform = fgClipTransform;
            }
          } else {
            const fgFullTransform = `translate3d(${fullVidX}px, ${fullVidY}px, 0) scale(${fullVidW / Math.max(1, vw)}, ${fullVidH / Math.max(1, vh)})`;
            slot.el.style.left = "0";
            slot.el.style.top = "0";
            slot.el.style.width = "100%";
            slot.el.style.height = "100%";
            slot.el.style.overflow = "";
            slot.el.style.borderRadius = "";
            if (slot.bridgePreviewActive) {
              slot.el.style.zIndex = slot.bridgeZIndex || "1";
              slot.el.style.opacity = "0.996";
            }
            if (vid) {
              vid.style.left = "0px";
              vid.style.top = "0px";
              vid.style.width = `${vw}px`;
              vid.style.height = `${vh}px`;
              vid.style.objectFit = "fill";
              vid.style.transformOrigin = "0 0";
              vid.style.transform = fgFullTransform;
            }
            if (slot.bridgePreviewActive && slot.imgEl) {
              slot.imgEl.style.left = "0px";
              slot.imgEl.style.top = "0px";
              slot.imgEl.style.width = `${vw}px`;
              slot.imgEl.style.height = `${vh}px`;
              slot.imgEl.style.objectFit = "fill";
              slot.imgEl.style.transformOrigin = "0 0";
              slot.imgEl.style.transform = fgFullTransform;
            }
          }
        }
        return;
      }

      if (needsBgBarClip && slot.el) {
        const cX = Math.round(destX * dpr) / dpr;
        const cY = Math.round(destY * dpr) / dpr;
        const cW = Math.max(1, Math.round(destW * dpr)) / dpr;
        const cH = Math.max(1, Math.round(destH * dpr)) / dpr;
        slot.el.style.left = `${cX}px`;
        slot.el.style.top = `${cY}px`;
        slot.el.style.width = `${cW}px`;
        slot.el.style.height = `${cH}px`;
        slot.el.style.overflow = "hidden";
        slot.el.style.borderRadius = "";
        slot.el.style.zIndex = slot.bridgePreviewActive ? (slot.bridgeZIndex || "1") : "";
        slot.el.style.opacity = slot.bridgePreviewActive ? "0.996" : "";
        if (vid) {
          vid.style.left = "0px";
          vid.style.top = "0px";
          vid.style.width = `${vw}px`;
          vid.style.height = `${vh}px`;
          vid.style.objectFit = "fill";
          vid.style.transformOrigin = "0 0";
          vid.style.transform = `translate3d(${localX - cX}px, ${localY - cY}px, 0) scale(${sx}, ${sy})`;
        }
      } else {
        if (slot.el) {
          slot.el.style.left = "0";
          slot.el.style.top = "0";
          slot.el.style.width = "100%";
          slot.el.style.height = "100%";
          slot.el.style.overflow = "";
          slot.el.style.borderRadius = "";
          slot.el.style.zIndex = slot.bridgePreviewActive ? (slot.bridgeZIndex || "1") : "";
          slot.el.style.opacity = slot.bridgePreviewActive ? "0.996" : "";
        }
        if (vid) {
          vid.style.left = "0px";
          vid.style.top = "0px";
          vid.style.width = `${vw}px`;
          vid.style.height = `${vh}px`;
          vid.style.objectFit = "fill";
          vid.style.transformOrigin = "0 0";
          vid.style.transform = transformStr;
        }
      }

      const img = slot.imgEl;
      if (img) {
        if (slot.bridgePreviewActive) {
          img.style.left = "0px";
          img.style.top = "0px";
          img.style.width = `${vw}px`;
          img.style.height = `${vh}px`;
          img.style.objectFit = "fill";
          img.style.objectPosition = "center center";
          img.style.transformOrigin = "0 0";
          img.style.transform = vid ? vid.style.transform : transformStr;
        } else {
          img.style.transform = "";
          img.style.transformOrigin = "";
          img.style.objectFit = (bgFitMode === "fit") ? "contain" : "cover";
          img.style.objectPosition = "center center";
          if (pin) {
            img.style.left = `${pin.left - cur.left}px`;
            img.style.top = `${pin.top - cur.top}px`;
            img.style.width = `${pin.width}px`;
            img.style.height = `${pin.height}px`;
          } else {
            img.style.left = "0";
            img.style.top = "0";
            img.style.width = "100%";
            img.style.height = "100%";
          }
        }
      }
    }

    _syncPinnedBgElementStyles() {
      if (!Array.isArray(this.bgSlots) || this.bgSlots.length === 0) return;
      for (const slot of this.bgSlots) {
        this._syncBgSlotElementStyles(slot);
      }
    }

    _unpinBgGeometry() {
      this._pinnedBgViewportRect = null;
      this._displayedBgFitMode = (this._targetBgFitMode === "fit") ? "fit" : "fill";
      for (const slot of (this.bgSlots || [])) {
        slot.pinnedRect = null;
        if (slot.fgBox) {
          slot.fgBox.pinnedCanvasRect = null;
        }
      }
      if (this.activeBgSlotIdx >= 0 && this.bgSlots[this.activeBgSlotIdx]) {
        this.bgSlots[this.activeBgSlotIdx].fitMode = this._displayedBgFitMode;
      }
      this._syncPinnedBgElementStyles();
    }

    _hasLiveStageScene() {
      return Boolean(
        this.layout &&
        !this.layout.disabled &&
        this.canvasEl &&
        this.canvasEl.style.display !== "none"
      );
    }

    _cancelPendingSceneCommit() {
      if (this._pendingSceneTimer !== null) {
        clearTimeout(this._pendingSceneTimer);
        this._pendingSceneTimer = null;
      }
      this._pendingLayoutMsg = null;
      if (this._pendingScene) {
        if (this._pendingScene.pairTimer !== null) {
          clearTimeout(this._pendingScene.pairTimer);
        }
        if (this._pendingScene.safetyTimer !== null) {
          clearTimeout(this._pendingScene.safetyTimer);
        }
        this._pendingScene = null;
      }
    }

    _flushPendingSceneCommit(fromVideoFrameReady) {
      if (this._pendingScene) {
        this._commitPendingScene(fromVideoFrameReady);
        return;
      }
      if (this._pendingSceneTimer !== null) {
        clearTimeout(this._pendingSceneTimer);
        this._pendingSceneTimer = null;
      }
      const pendingLayout = this._pendingLayoutMsg;
      this._pendingLayoutMsg = null;
      if (fromVideoFrameReady) {
        this._unpinBgGeometry();
      }
      if (pendingLayout) {
        const canvas = pendingLayout.canvas || {};
        const nextBgId = pendingLayout.disabled ? "" : (canvas.backgroundImage || "");
        if (!fromVideoFrameReady &&
            this.displayedBgMediaId &&
            nextBgId &&
            this.displayedBgMediaId !== nextBgId &&
            !this._pinnedBgViewportRect) {
          this._pinnedBgViewportRect = { ...this._appliedCanvasRect };
          if (this.activeBgSlotIdx >= 0 && this.bgSlots[this.activeBgSlotIdx]) {
            this.bgSlots[this.activeBgSlotIdx].pinnedRect = { ...this._appliedCanvasRect };
          }
        }
        this._applyLayout(pendingLayout, /*skipBgMedia=*/true);
        if (this.state) {
          this._applyState(this.state, /*skipBgMedia=*/true);
        }
      }
    }

    _refreshPendingSceneSafetyTimer(scene, timeoutMs) {
      if (!scene || this._pendingScene !== scene) return;
      if (scene.safetyTimer !== null) {
        clearTimeout(scene.safetyTimer);
        scene.safetyTimer = null;
      }
      const now = performance.now();
      const remainingToHardCap = Math.max(250, scene.hardDeadlineMs - now);
      const delay = Math.min(timeoutMs, remainingToHardCap);
      scene.safetyTimer = setTimeout(() => {
        if (this._pendingScene === scene) {
          this._commitPendingScene(false);
        }
      }, delay);
    }

    _checkPendingSceneReady(scene) {
      if (!scene || this._pendingScene !== scene) return;
      if (scene.bgReady && scene.fgReady) {
        this._commitPendingScene(true);
      }
    }

    _commitPendingScene(fromMediaReady) {
      const scene = this._pendingScene;
      if (!scene) return;
      if (scene.pairTimer !== null) {
        clearTimeout(scene.pairTimer);
        scene.pairTimer = null;
      }
      if (scene.safetyTimer !== null) {
        clearTimeout(scene.safetyTimer);
        scene.safetyTimer = null;
      }
      this._pendingScene = null;

      const layoutMsg = scene.layoutMsg;
      const stateMsg = scene.stateMsg || this.state;

      if (fromMediaReady) {
        this._unpinBgGeometry();
      } else if (layoutMsg && !layoutMsg.disabled &&
                 this.displayedBgMediaId && scene.bgId &&
                 this.displayedBgMediaId !== scene.bgId &&
                 !this._pinnedBgViewportRect) {
        this._pinnedBgViewportRect = { ...this._appliedCanvasRect };
        if (this.activeBgSlotIdx >= 0 && this.bgSlots[this.activeBgSlotIdx]) {
          this.bgSlots[this.activeBgSlotIdx].pinnedRect = { ...this._appliedCanvasRect };
        }
      }

      if (stateMsg) {
        this.state = stateMsg;
      }

      if (layoutMsg) {
        // If incoming scene had a background media preload already started/completed (`scene.bgStarted`),
        // or incoming foreground still was spliced onto the shared persistent `bgMseChannel` (`scene.fgOnUnderlay`),
        // skip `_applyBackgroundMedia` during `_applyLayout` & `_applyState`; otherwise clear outgoing background on this frame!
        const skipBg = Boolean((scene.bgId && scene.bgStarted) || scene.fgOnUnderlay);
        this._applyLayout(layoutMsg, skipBg);
        if (stateMsg) {
          this._applyState(stateMsg, /*skipBgMedia=*/true, /*skipFgIfAlreadyReady=*/Boolean(scene.fgId && scene.fgReady));
        }
      } else if (stateMsg) {
        this._applyState(stateMsg, /*skipBgMedia=*/Boolean(scene.fgOnUnderlay), /*skipFgIfAlreadyReady=*/Boolean(scene.fgId && scene.fgReady));
      }
    }

    _ensureStagingSlideImageRecord(spec) {
      if (!spec || !this.widgetsLayerEl) return null;
      const existing = this.widgetDomMap.get(spec.id);
      if (existing && existing.spec && existing.spec.kind === "slideImage") {
        return existing;
      }
      return this._createSlideImageWidgetRecord(spec, "1", this.widgetsLayerEl, /*deferBorder=*/true);
    }

    _drivePendingScenePreload(scene) {
      if (!scene || this._pendingScene !== scene) return;

      // 1. Pre-decode incoming background media (if required) while outgoing scene stays untouched
      if (!scene.bgReady && scene.bgId) {
        const bgEntry = this._resolveMediaEntry(scene.bgId);
        if (bgEntry && (bgEntry.url || bgEntry.fmp4 || bgEntry.mseVideo)) {
          if (!scene.bgStarted) {
            scene.bgStarted = true;
            this._targetBgFitMode = scene.bgFitMode;
            this._applyBackgroundMedia(scene.bgId, false, () => {
              if (this._pendingScene !== scene) return;
              scene.bgReady = true;
              this._checkPendingSceneReady(scene);
            });
          }
        } else {
          this.activeBgMediaId = scene.bgId;
          this.targetBgMediaId = scene.bgId;
          this._yieldKeepAwakeVideoNow();
          this._syncKeepAwakeVideoYield();
        }
      }

      // 2. Pre-decode incoming foreground slide media (if required) while outgoing scene stays untouched
      if (!scene.fgReady && scene.fgId && scene.slideImgSpec) {
        const fgEntry = this._resolveMediaEntry(scene.fgId);
        if (fgEntry && (fgEntry.url || fgEntry.fmp4 || fgEntry.mseVideo)) {
          if (!scene.fgStarted) {
            const effLayout = scene.layoutMsg || this.layout;
            // When Chromecast has NO background media on the incoming scene (`!scene.bgId`) and the foreground
            // slide is a 4K still fMP4, splice it directly onto the persistent `bgMseChannel` (`SurfaceControl` Plane -1)!
            // That avoids creating a 2nd `<video>` / 2nd `MediaCodec` and completely eliminates the `TextureOwner -> SurfaceControl`
            // black gap on `Video BG -> Foreground Image` and `Foreground Image -> Video BG` deck switches!
            if (!this.useHttpMedia && !scene.bgId && fgEntry.fmp4 && !isVideoFileId(scene.fgId) &&
                this.bgMseChannel && !this.bgMseChannel.failed) {
              const rec = this._ensureStagingSlideImageRecord(scene.slideImgSpec);
              scene.fgStarted = true;
              scene.fgOnUnderlay = true;
              this._applyUnderlayForegroundStill(rec, scene.slideImgSpec, effLayout, scene.fgId, fgEntry, () => {
                if (this._pendingScene !== scene) return;
                scene.fgReady = true;
                this._checkPendingSceneReady(scene);
              });
            } else {
              const rec = this._ensureStagingSlideImageRecord(scene.slideImgSpec);
              if (!rec) {
                scene.fgReady = true;
              } else {
                scene.fgStarted = true;
                const startEpoch = (scene.stateMsg && Number(scene.stateMsg.foregroundMediaStartEpochMs)) || 0;
                this._applyForegroundMedia(rec, scene.fgId, startEpoch, () => {
                  if (this._pendingScene !== scene) return;
                  scene.fgReady = true;
                  this._checkPendingSceneReady(scene);
                });
              }
            }
          }
        } else {
          this._yieldKeepAwakeVideoNow();
          this._syncKeepAwakeVideoYield();
        }
      }

      this._checkPendingSceneReady(scene);
    }

    _beginPendingScenePreload(scene) {
      if (!scene || this._pendingScene !== scene) return;
      scene.awaitingStatePair = false;
      if (scene.pairTimer !== null) {
        clearTimeout(scene.pairTimer);
        scene.pairTimer = null;
      }

      const effLayout = scene.layoutMsg || this.layout;
      const effState = scene.stateMsg || this.state;
      if (!effLayout || effLayout.disabled) {
        this._commitPendingScene(true);
        return;
      }

      const canvas = effLayout.canvas || {};
      const clearBg = Boolean(effState && effState.clearBackground);
      const clearFg = Boolean(effState && effState.clearForeground);
      const nextBgId = (!clearBg && scene.layoutMsg) ? (canvas.backgroundImage || "") : "";
      const nextBgFitMode = (canvas.backgroundFitMode === "fit") ? "fit" : "fill";

      const widgets = Array.isArray(effLayout.widgets) ? effLayout.widgets : [];
      let slideImgSpec = null;
      for (const w of widgets) {
        if (w && w.kind === "slideImage") {
          slideImgSpec = w;
          break;
        }
      }
      const nextFgId = (slideImgSpec && !clearFg && effState) ? (effState.foregroundImage || "") : "";

      const bgAlreadyShown =
        !nextBgId ||
        (nextBgId === this.displayedBgMediaId &&
         this.activeBgSlotIdx >= 0 &&
         this.bgSlots[this.activeBgSlotIdx] &&
         this.bgSlots[this.activeBgSlotIdx].el.style.display !== "none");

      const curSlideRec = slideImgSpec ? this.widgetDomMap.get(slideImgSpec.id) : null;
      const fgAlreadyShown =
        !nextFgId ||
        Boolean(curSlideRec &&
                curSlideRec.displayedMediaId === nextFgId &&
                (curSlideRec.el.style.display !== "none" ||
                 (curSlideRec.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg" &&
                  this.bgSlots[0] && this.bgSlots[0].el.style.display !== "none")));

      scene.bgId = nextBgId;
      scene.bgFitMode = nextBgFitMode;
      scene.slideImgSpec = slideImgSpec;
      scene.fgId = nextFgId;
      scene.bgReady = bgAlreadyShown;
      scene.fgReady = fgAlreadyShown;

      if (scene.bgReady && scene.fgReady) {
        this._commitPendingScene(true);
        return;
      }

      const bgCached = scene.bgReady || Boolean(this._resolveMediaEntry(nextBgId));
      const fgCached = scene.fgReady || Boolean(this._resolveMediaEntry(nextFgId));
      this._refreshPendingSceneSafetyTimer(scene, (bgCached && fgCached) ? 1800 : 2800);
      this._drivePendingScenePreload(scene);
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
            this._resyncActiveForegroundVideos();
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
          this._handleIncomingLayoutMessage(msg);
          break;
        }
        case "state": {
          this._handleIncomingStateMessage(msg);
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
        case "media_ready": {
          this._handleMediaReadyMessage(msg);
          break;
        }
        case "prefetch": {
          this._handlePrefetchMessage(msg);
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
      vid.width = 1920;
      vid.height = 1080;
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      vid.disableRemotePlayback = true;
      vid.disablePictureInPicture = true;
      vid.setAttribute("muted", "");
      vid.setAttribute("disableremoteplayback", "");
      vid.setAttribute("disablepictureinpicture", "");
      vid.setAttribute("aria-hidden", "true");
      vid.playsInline = true;
      vid.setAttribute("playsinline", "");
      vid.preload = "auto";
      vid.loop = false;
      vid.style.cssText =
        `position:absolute;left:0;top:0;width:100%;height:100%;object-fit:${objectFit || "cover"};` +
        "z-index:0;opacity:0;pointer-events:none;display:none;";
      vid._loadedSrc = "";
      vid._targetStartEpochMs = 0;
      vid._clockSyncCleanup = null;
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
      this._disarmForegroundVideoClockSync(vid);
      vid._targetStartEpochMs = 0;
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
          // Fallback when an embedded WebView suppresses requestVideoFrameCallback (e.g. while occluded behind an outgoing slide)
          backupTimer = setTimeout(() => finish(), 120);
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
      canvasEl.style.backgroundColor = "";
      canvasEl.style.opacity = "";
      canvasEl.style.zIndex = "";
      if (canvasEl.width > 1 || canvasEl.height > 1) {
        canvasEl.width = 1;
        canvasEl.height = 1;
      }
    }

    _createMseChannel(videoEl, clipEl) {
      return {
        videoEl,
        clipEl: clipEl || null,
        mediaSource: null,
        sourceBuffer: null,
        objectUrl: "",
        streamKind: "",
        lastInitBytes: null,
        lastCodec: "",
        activeMediaId: "",
        activeContentRect: null,
        pendingItem: null,
        pendingLoopSwitch: null,
        loopAsset: null,
        appendedSegments: [],
        _pendingSpliceCommit: null,
        _inFlightFeed: null,
        _gapStallTicks: 0,
        nextFragIdx: 0,
        cycleBaseOffsetSec: 0,
        bufferedEndEstSec: 0,
        _stillSnapPts: -1,
        _loopTimer: null,
        _onTimeUpdate: null,
        _geomRvfc: null,
        _geomTimer: null,
        _spliceRvfc: null,
        _spliceTimer: null,
        _spliceCleanup: null,
        _spliceWaitActive: false,
        failed: false
      };
    }

    _cancelMseSpliceWait(mse) {
      if (!mse) return;
      if (typeof mse._spliceCleanup === "function") {
        const fn = mse._spliceCleanup;
        mse._spliceCleanup = null;
        fn();
      }
      if (mse._spliceRvfc !== null && mse.videoEl && typeof mse.videoEl.cancelVideoFrameCallback === "function") {
        try { mse.videoEl.cancelVideoFrameCallback(mse._spliceRvfc); } catch (_) {}
      }
      mse._spliceRvfc = null;
      if (mse._spliceTimer !== null) {
        clearTimeout(mse._spliceTimer);
        mse._spliceTimer = null;
      }
      mse._spliceWaitActive = false;
    }

    _stopMseLoopFeeder(mse) {
      if (!mse) return;
      if (mse._loopTimer !== null) {
        clearInterval(mse._loopTimer);
        mse._loopTimer = null;
      }
      if (mse._onTimeUpdate && mse.videoEl) {
        mse.videoEl.removeEventListener("timeupdate", mse._onTimeUpdate);
        mse.videoEl.removeEventListener("waiting", mse._onTimeUpdate);
        mse.videoEl.removeEventListener("stalled", mse._onTimeUpdate);
        mse._onTimeUpdate = null;
      }
      mse.loopAsset = null;
      mse.pendingLoopSwitch = null;
      mse._pendingSpliceCommit = null;
      mse._inFlightFeed = null;
      mse._gapStallTicks = 0;
    }

    _cancelMseGeometryWait(mse) {
      if (!mse) return;
      if (mse._geomRvfc !== null && mse.videoEl && typeof mse.videoEl.cancelVideoFrameCallback === "function") {
        try { mse.videoEl.cancelVideoFrameCallback(mse._geomRvfc); } catch (_) {}
      }
      mse._geomRvfc = null;
      if (mse._geomTimer !== null) {
        clearTimeout(mse._geomTimer);
        mse._geomTimer = null;
      }
    }

    _isOpaqueBlackStageBehindSlide(record) {
      const spec = record && record.spec;
      if (spec && (spec.borderWidth > 0 || spec.cornerRadius > 0)) {
        return false;
      }
      const canvas = (this.layout && this.layout.canvas) || {};
      const clearBg = Boolean(this.state && this.state.clearBackground);
      if (!clearBg && canvas.backgroundImage) {
        return false;
      }
      const rawBg = clearBg ? (canvas.backgroundColor || "#000000") : (canvas.backgroundColor || "#000000");
      const norm = String(rawBg).trim().toLowerCase().replace(/\s+/g, "");
      if (clearBg) {
        const isTrans =
          norm === "transparent" ||
          norm === "#00000000" ||
          /^rgba\(\d+,\d+,\d+,0(?:\.0+)?\)$/.test(norm);
        return !isTrans;
      }
      return (
        norm === "#000000" ||
        norm === "#000" ||
        norm === "#000000ff" ||
        norm === "black" ||
        norm === "rgb(0,0,0)" ||
        norm === "rgba(0,0,0,1)" ||
        norm === "rgba(0,0,0,1.0)"
      );
    }

    _computeSlideMseGeometry(record, contentRect) {
      const spec = (record && record.spec) || {};
      const fitMode = spec.fitMode || "fit";
      const objFit = fitMode === "fill" ? "cover" : (fitMode === "stretch" ? "fill" : "contain");
      const W = spec.w > 0 ? spec.w : 1920;
      const H = spec.h > 0 ? spec.h : 1080;

      if (!contentRect || !(contentRect.fw > 0) || !(contentRect.fh > 0) ||
          !(contentRect.cw > 0) || !(contentRect.ch > 0)) {
        return {
          key: `full:${objFit}`,
          clipLeft: "0%", clipTop: "0%", clipWidth: "100%", clipHeight: "100%",
          vidLeft: "0%", vidTop: "0%", vidWidth: "100%", vidHeight: "100%",
          objectFit: objFit
        };
      }

      const { fw, fh, cx, cy, cw, ch } = contentRect;
      const fullFrame = (cx === 0 && cy === 0 && cw === fw && ch === fh);
      const sameBoxAspect = Math.abs((W / H) - (fw / fh)) < 0.005;

      // Fast zero-mutation passthrough on opaque #000000 16:9 `fit` stages (standard image decks):
      // active content is already centered at exact aspect ratio inside the 3840x2160 frame,
      // so neither `clipEl` nor `<video>` ever changes CSS geometry between slides.
      if (fullFrame || (fitMode === "fit" && sameBoxAspect && this._isOpaqueBlackStageBehindSlide(record))) {
        return {
          key: `full:${objFit}`,
          clipLeft: "0%", clipTop: "0%", clipWidth: "100%", clipHeight: "100%",
          vidLeft: "0%", vidTop: "0%", vidWidth: "100%", vidHeight: "100%",
          objectFit: objFit
        };
      }

      let destX = 0, destY = 0, destW = W, destH = H;
      let clipX = 0, clipY = 0, clipW = W, clipH = H;
      if (fitMode === "stretch") {
        destX = 0; destY = 0; destW = W; destH = H;
        clipX = 0; clipY = 0; clipW = W; clipH = H;
      } else if (fitMode === "fill") {
        const s = Math.max(W / cw, H / ch);
        destW = cw * s;
        destH = ch * s;
        destX = (W - destW) * 0.5;
        destY = (H - destH) * 0.5;
        clipX = 0; clipY = 0; clipW = W; clipH = H;
      } else {
        const s = Math.min(W / cw, H / ch);
        destW = cw * s;
        destH = ch * s;
        destX = (W - destW) * 0.5;
        destY = (H - destH) * 0.5;
        clipX = destX; clipY = destY;
        clipW = Math.max(1, destW);
        clipH = Math.max(1, destH);
      }

      const sx = destW / cw;
      const sy = destH / ch;
      const vidW = fw * sx;
      const vidH = fh * sy;
      const vidX = destX - cx * sx;
      const vidY = destY - cy * sy;

      const cl = ((clipX / W) * 100).toFixed(4) + "%";
      const ct = ((clipY / H) * 100).toFixed(4) + "%";
      const cwPct = ((clipW / W) * 100).toFixed(4) + "%";
      const chPct = ((clipH / H) * 100).toFixed(4) + "%";
      const vl = (((vidX - clipX) / clipW) * 100).toFixed(4) + "%";
      const vt = (((vidY - clipY) / clipH) * 100).toFixed(4) + "%";
      const vwPct = ((vidW / clipW) * 100).toFixed(4) + "%";
      const vhPct = ((vidH / clipH) * 100).toFixed(4) + "%";

      return {
        key: `${cl}|${ct}|${cwPct}|${chPct}|${vl}|${vt}|${vwPct}|${vhPct}`,
        clipLeft: cl, clipTop: ct, clipWidth: cwPct, clipHeight: chPct,
        vidLeft: vl, vidTop: vt, vidWidth: vwPct, vidHeight: vhPct,
        objectFit: "fill"
      };
    }

    _commitSlideMseGeometry(record, contentRect) {
      if (!record || !record.mseChannel || !record.mseChannel.videoEl) return;
      const mse = record.mseChannel;
      mse.activeContentRect = contentRect || null;
      const g = this._computeSlideMseGeometry(record, contentRect);
      if (record._mseGeomKey === g.key) return;
      record._mseGeomKey = g.key;
      if (mse.clipEl) {
        mse.clipEl.style.left = g.clipLeft;
        mse.clipEl.style.top = g.clipTop;
        mse.clipEl.style.width = g.clipWidth;
        mse.clipEl.style.height = g.clipHeight;
      }
      const vid = mse.videoEl;
      vid.style.left = g.vidLeft;
      vid.style.top = g.vidTop;
      vid.style.width = g.vidWidth;
      vid.style.height = g.vidHeight;
      vid.style.objectFit = g.objectFit;
    }

    _teardownMseChannel(mse) {
      if (!mse) return;
      this._cancelMseGeometryWait(mse);
      this._cancelMseSpliceWait(mse);
      this._stopMseLoopFeeder(mse);
      mse.pendingItem = null;
      mse.streamKind = "";
      mse.activeMediaId = "";
      mse.activeContentRect = null;
      mse.lastInitBytes = null;
      mse.lastCodec = "";
      mse.appendedSegments = [];
      mse._pendingSpliceCommit = null;
      mse._inFlightFeed = null;
      mse._gapStallTicks = 0;
      mse.nextFragIdx = 0;
      mse.cycleBaseOffsetSec = 0;
      mse.bufferedEndEstSec = 0;
      mse._stillSnapPts = -1;
      mse._coldStartPreRolling = false;
      mse._splicePreRollState = null;
      mse._spliceWaitActive = false;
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
    _pushStillToMseChannel(mse, mediaId, fmp4, zIndexStr, hasOtherLayerVisible, onFirstFrameReady, onFallbackNeeded, onSegmentGeometryCommit) {
      if (!mse || !mse.videoEl || !fmp4) return false;
      const vid = mse.videoEl;
      const setMseZ = (z) => {
        vid.style.zIndex = z;
        if (mse.clipEl) mse.clipEl.style.zIndex = z;
      };

      const scheduleGeometryForPts = (item, segStartPts) => {
        if (typeof item.onSegmentGeometryCommit !== "function") return;
        this._cancelMseGeometryWait(mse);
        if (!(segStartPts > 0)) {
          item.onSegmentGeometryCommit(item.fmp4.contentRect || null);
          return;
        }
        let done = false;
        const applyOnce = () => {
          if (done) return;
          done = true;
          this._cancelMseGeometryWait(mse);
          item.onSegmentGeometryCommit(item.fmp4.contentRect || null);
        };
        if (typeof vid.requestVideoFrameCallback === "function") {
          const pollFrame = (_now, meta) => {
            if (done) return;
            const mediaTime = (meta && typeof meta.mediaTime === "number") ? meta.mediaTime : vid.currentTime;
            if (mediaTime + 0.05 >= segStartPts) {
              applyOnce();
            } else {
              mse._geomRvfc = vid.requestVideoFrameCallback(pollFrame);
            }
          };
          mse._geomRvfc = vid.requestVideoFrameCallback(pollFrame);
          mse._geomTimer = setTimeout(applyOnce, 900);
        } else {
          mse._geomTimer = setTimeout(applyOnce, 120);
        }
      };

      const drainMseQueue = () => {
        if (mse.failed || !mse.mediaSource || mse.mediaSource.readyState !== "open") {
          return;
        }
        let sb = mse.sourceBuffer;
        if (!sb) {
          if (!mse.pendingItem) return;
          try {
            sb = mse.mediaSource.addSourceBuffer(mse.pendingItem.fmp4.codec);
            sb.mode = "segments";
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
        }

        sb.onupdateend = () => {
          if (mse.failed || mse.sourceBuffer !== sb) return;
          let didSnapSeek = false;
          if (mse._stillSnapPts >= 0) {
            const snapTo = mse._stillSnapPts;
            mse._stillSnapPts = -1;
            didSnapSeek = true;
            try { vid.currentTime = snapTo; } catch (_) {}
          }
          if (vid.paused) {
            const p = vid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          }
          if (!didSnapSeek && !vid.seeking && !mse.pendingItem && sb.buffered && sb.buffered.length > 0) {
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

        if (sb.updating) {
          return;
        }

        if (!mse.pendingItem) {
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
        const prevEnd = (sb.buffered && sb.buffered.length > 0)
          ? sb.buffered.end(sb.buffered.length - 1)
          : 0;
        const firstPts = (item.fmp4 && Number.isFinite(item.fmp4.firstPtsSec)) ? item.fmp4.firstPtsSec : 0;
        let segStartPts = firstPts;

        try {
          if (sb.mode !== "segments") {
            sb.mode = "segments";
            mse.lastInitBytes = null;
          }
          if (prevEnd > 0) {
            if (mse.streamKind !== "still") {
              // Disjoint forward jump after a looping video so trailing B-frames are never overlapped
              segStartPts = Math.ceil(prevEnd) + 2.0;
              mse.lastInitBytes = null;
              mse.appendedSegments = [];
              mse._stillSnapPts = segStartPts;
            } else {
              // Contiguous append onto open still timeline (0-gap slide advance)
              segStartPts = prevEnd;
              const curT = (Number.isFinite(vid.currentTime) && vid.currentTime >= 0) ? vid.currentTime : 0;
              if ((segStartPts - curT) > 0.65) {
                mse._stillSnapPts = segStartPts;
              }
            }
            sb.timestampOffset = segStartPts - firstPts;
          } else {
            segStartPts = firstPts;
            sb.timestampOffset = 0;
          }
          mse.streamKind = "still";
          const sameInit = uint8ArraysEqual(mse.lastInitBytes, item.fmp4.initBytes);
          if (!sameInit) {
            const prevFamily = mse.lastCodec ? mse.lastCodec.split(".")[0] : "";
            const nextFamily = item.fmp4.codec ? item.fmp4.codec.split(".")[0] : "";
            if (prevFamily && nextFamily && prevFamily !== nextFamily && typeof sb.changeType === "function") {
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
          scheduleGeometryForPts(item, segStartPts);
        } catch (err) {
          console.warn("FOHMedia Receiver: MSE appendBuffer failed, falling back to Blob", err);
          this._teardownMseChannel(mse);
          mse.failed = true;
          if (typeof item.onFallbackNeeded === "function") item.onFallbackNeeded();
        }
      };

      this._cancelMseSpliceWait(mse);
      this._stopMseLoopFeeder(mse);

      // Case A: Persistent MSE stream is ALREADY live and visible on the 4K hardware underlay!
      if (mse.mediaSource && !mse.failed && mse.mediaSource.readyState !== "ended" && !hasOtherLayerVisible) {
        this._yieldKeepAwakeVideoNow();
        setMseZ(zIndexStr);
        vid.style.opacity = "1";
        vid.style.display = "block";
        if (mse.streamKind === "still" && mse.activeMediaId === mediaId) {
          if (mse.pendingItem && mse.pendingItem.mediaId === mediaId) {
            mse.pendingItem.onSegmentGeometryCommit = chainCallbacks(
              mse.pendingItem.onSegmentGeometryCommit,
              onSegmentGeometryCommit
            );
            if (typeof onFirstFrameReady === "function") onFirstFrameReady();
            return true;
          }
          if (!mse.pendingItem) {
            if (typeof onSegmentGeometryCommit === "function") {
              onSegmentGeometryCommit(fmp4.contentRect || null);
            }
            if (vid.paused) {
              const p = vid.play();
              if (p && typeof p.catch === "function") p.catch(() => {});
            }
            if (typeof onFirstFrameReady === "function") onFirstFrameReady();
            return true;
          }
        }
        mse.activeMediaId = mediaId;
        mse.pendingItem = { mediaId, fmp4, onFallbackNeeded, onSegmentGeometryCommit };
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
      mse.pendingItem = { mediaId, fmp4, onFallbackNeeded, onSegmentGeometryCommit };
      if (typeof onSegmentGeometryCommit === "function") {
        onSegmentGeometryCommit(fmp4.contentRect || null);
      }

      this._yieldKeepAwakeVideoNow();
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      vid.loop = false;

      const holdBehindOutgoing = Boolean(hasOtherLayerVisible || this._hasLiveStageScene());
      if (holdBehindOutgoing) {
        // Hold outgoing scene visible without painting an uninitialized black <video> box until MSE decodes Frame 0
        setMseZ(zIndexStr === "0" ? "0" : (hasOtherLayerVisible ? "1" : zIndexStr));
        vid.style.opacity = "0.004";
        vid.style.display = "block";
        const hasCompetingDecoder = (zIndexStr !== "0" && this.activeBgSlotIdx >= 0) ||
                                    (zIndexStr === "0" && this._hasActiveForegroundVideoDecoder());
        this._armVideoFirstFrame(
          vid,
          () => {
            if (mse.mediaSource !== ms) return;
            setMseZ(zIndexStr);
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
          hasCompetingDecoder ? 850 : 0
        );
      } else {
        // Cold start from initial waiting screen: place directly at opacity 1 for immediate 4K underlay promotion
        setMseZ(zIndexStr);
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

    /**
     * Streams and infinitely loops real H.264 `.mp4` background videos onto ONE persistent open `MediaSource`
     * `<video>` element (`bgMseChannel`), splicing incoming background videos directly onto the same
     * `SourceBuffer` so Android TV NEVER creates a second `TextureOwner` decoder and NEVER flickers
     * promoting `TextureOwner -> SurfaceControl` after a deck switch.
     */
    _pushLoopingVideoToMseChannel(mse, mediaId, mseVideo, zIndexStr, hasOtherLayerVisible, onSpliceFrameReady, onFallbackNeeded) {
      if (!mse || !mse.videoEl || !mseVideo || !Array.isArray(mseVideo.fragments) || mseVideo.fragments.length === 0) {
        return false;
      }
      const vid = mse.videoEl;
      const setMseZ = (z) => {
        vid.style.zIndex = z;
        if (mse.clipEl) mse.clipEl.style.zIndex = z;
      };

      const executePrimedVideoStart = (targetPts, isSpliceFromLiveFrames, readyCb) => {
        this._cancelMseSpliceWait(mse);
        mse._spliceWaitActive = true;

        let done = false;
        let rvfcId = null;
        let fallbackTimer = null;

        const cleanupListeners = () => {
          vid.removeEventListener("loadeddata", onColdFrameReady);
          vid.removeEventListener("canplay", onColdFrameReady);
          if (rvfcId !== null && typeof vid.cancelVideoFrameCallback === "function") {
            try { vid.cancelVideoFrameCallback(rvfcId); } catch (_) {}
            rvfcId = null;
          }
          if (fallbackTimer !== null) {
            clearTimeout(fallbackTimer);
            fallbackTimer = null;
          }
        };

        const finishOnce = () => {
          if (done) return;
          done = true;
          mse._spliceCleanup = null;
          cleanupListeners();
          mse._spliceWaitActive = false;
          setMseZ(zIndexStr);
          vid.style.opacity = "1";
          vid.style.display = "block";
          if (!mse.failed && mse.streamKind === "loopVideo" && !mse.pendingLoopSwitch && vid.paused) {
            this._safePlayVideo(vid);
          }
          if (typeof readyCb === "function") {
            readyCb();
          }
        };

        function onColdFrameReady() {
          if (done || isSpliceFromLiveFrames) return;
          if (!vid.seeking && vid.readyState >= 2 && (vid.currentTime + 0.12 >= targetPts)) {
            finishOnce();
          }
        }

        mse._spliceCleanup = () => {
          done = true;
          cleanupListeners();
          mse._spliceWaitActive = false;
        };

        // Live-play seek after >= 2.85s SourceBuffer pre-roll (identical to Video -> Video!):
        // Because all Cast videos & stills share a uniform 16:9 BT.709 canvas (`scale(1, 1)`),
        // Frame 0 enters motion immediately with zero frozen Frame-0 pause, zero SurfaceControl
        // aspect stretching, and zero HAL_DATASPACE color-matrix bright flash.
        if (typeof vid.requestVideoFrameCallback === "function") {
          const pollFrame0 = (_now, meta) => {
            if (done) return;
            const mt = (meta && typeof meta.mediaTime === "number") ? meta.mediaTime : vid.currentTime;
            if (mt + 0.10 >= targetPts) {
              finishOnce();
              return;
            }
            rvfcId = vid.requestVideoFrameCallback(pollFrame0);
          };
          rvfcId = vid.requestVideoFrameCallback(pollFrame0);
        }
        if (!isSpliceFromLiveFrames) {
          vid.addEventListener("loadeddata", onColdFrameReady);
          vid.addEventListener("canplay", onColdFrameReady);
        }
        fallbackTimer = setTimeout(finishOnce, isSpliceFromLiveFrames ? 400 : 480);

        if (isSpliceFromLiveFrames || (targetPts > 0.001 && vid.currentTime < targetPts)) {
          try { vid.currentTime = targetPts; } catch (_) {}
        }
        if (vid.style.display === "block") {
          this._safePlayVideo(vid);
        }
      };

      const pruneSafeHistory = (force) => {
        const sb = mse.sourceBuffer;
        if (!sb || sb.updating || !sb.buffered || sb.buffered.length === 0) return false;
        const segs = mse.appendedSegments;
        if (!segs || segs.length < 2) return false;
        const curTime = (Number.isFinite(vid.currentTime) && vid.currentTime >= 0) ? vid.currentTime : 0;

        // Find the latest appended closed-GOP fragment whose IDR keyframe `startPts` is solidly behind `curTime`.
        // Because W3C MSE Coded Frame Removal (`sb.remove(start, end)`) deletes up to the NEXT keyframe after `end`,
        // keeping `pruneEnd = activeStartPts - 0.15` guarantees removal stops at `activeStartPts` and NEVER deletes
        // any frame of the currently playing GOP (even for 7s-10s single-GOP background videos!).
        let activeIdx = -1;
        for (let i = 0; i < segs.length; i++) {
          if (segs[i].startPts <= curTime - 0.35) {
            activeIdx = i;
          } else {
            break;
          }
        }
        if (activeIdx < 1) return false;

        const start0 = sb.buffered.start(0);
        const activeStartPts = segs[activeIdx].startPts;
        const pruneEnd = activeStartPts - 0.15;
        if (pruneEnd <= start0 + 0.20) return false;
        // Keep >= 16s of history before running background SourceBuffer.remove() so coded-frame removal
        // never contends with the first several seconds of playback after an Image -> Video deck switch.
        if (!force && (activeStartPts - start0) < 16.0) return false;

        try {
          sb.remove(start0, pruneEnd);
          segs.splice(0, activeIdx);
          return true;
        } catch (_) {
          return false;
        }
      };

      const pumpLoopQueue = () => {
        if (mse.failed || !mse.mediaSource || mse.mediaSource.readyState !== "open") {
          return;
        }
        let sb = mse.sourceBuffer;
        if (!sb) {
          const initAsset = (mse.pendingLoopSwitch && mse.pendingLoopSwitch.mseVideo) || mse.loopAsset;
          if (!initAsset) return;
          try {
            sb = mse.mediaSource.addSourceBuffer(initAsset.codec);
            sb.mode = "segments";
            mse.lastCodec = initAsset.codec;
            mse.sourceBuffer = sb;
          } catch (err) {
            console.warn("FOHMedia Receiver: Loop MSE addSourceBuffer failed, falling back to Blob", err);
            const fb = mse.pendingLoopSwitch ? mse.pendingLoopSwitch.onFallbackNeeded : onFallbackNeeded;
            this._teardownMseChannel(mse);
            mse.failed = true;
            if (typeof fb === "function") fb();
            return;
          }
        }

        sb.onupdateend = () => {
          if (mse.failed || mse.sourceBuffer !== sb) return;

          if (mse._pendingSpliceCommit) {
            const commit = mse._pendingSpliceCommit;
            mse._pendingSpliceCommit = null;

            // If superseded by a newer deck switch while appending, skip seeking and process latest switch immediately
            if (mse.pendingLoopSwitch) {
              mse._splicePreRollState = null;
              pumpLoopQueue();
              return;
            }

            let actualStart = commit.expectedStartPts;
            let actualEnd = actualStart + commit.expectedDurSec;
            if (sb.buffered && sb.buffered.length > 0) {
              const lastIdx = sb.buffered.length - 1;
              actualStart = sb.buffered.start(lastIdx);
              actualEnd = sb.buffered.end(lastIdx);
            }
            mse.appendedSegments.push({ startPts: actualStart, endPts: actualEnd });
            mse.bufferedEndEstSec = actualEnd;
            mse._gapStallTicks = 0;

            // Pre-roll >= 2.8s (exceeding steady-state `targetAhead = 2.2s` by > 0.6s) into SourceBuffer
            // BEFORE seeking/playing so ChunkDemuxer does ZERO `appendBuffer` work during the first ~1s of motion!
            const targetPreRoll = 2.85;
            const maxPreRollFrags = 5;

            if ((actualEnd - actualStart) < targetPreRoll && maxPreRollFrags > 1) {
              mse._splicePreRollState = {
                hasLiveFrames: commit.hasLiveFrames,
                spliceStartPts: actualStart,
                targetPreRollSec: targetPreRoll,
                fragsAppended: 1,
                maxFrags: maxPreRollFrags,
                onSpliceFrameReady: commit.onSpliceFrameReady
              };
              pumpLoopQueue();
              return;
            }

            mse._coldStartPreRolling = false;
            mse._splicePreRollState = null;
            executePrimedVideoStart(actualStart, commit.hasLiveFrames, commit.onSpliceFrameReady);
            return;
          }

          if (mse._inFlightFeed) {
            const feed = mse._inFlightFeed;
            mse._inFlightFeed = null;
            let segEnd = feed.startPts + feed.durSec;
            if (sb.buffered && sb.buffered.length > 0) {
              segEnd = sb.buffered.end(sb.buffered.length - 1);
            }
            mse.appendedSegments.push({ startPts: feed.startPts, endPts: segEnd });
            mse.bufferedEndEstSec = segEnd;

            if (mse._splicePreRollState) {
              const pr = mse._splicePreRollState;
              pr.fragsAppended++;
              const bufferedNewSec = segEnd - pr.spliceStartPts;
              if (bufferedNewSec < pr.targetPreRollSec && pr.fragsAppended < pr.maxFrags) {
                pumpLoopQueue();
                return;
              }
              mse._splicePreRollState = null;
              mse._coldStartPreRolling = false;
              executePrimedVideoStart(pr.spliceStartPts, pr.hasLiveFrames, pr.onSpliceFrameReady);
              return;
            }

            if (mse._coldStartPreRolling) {
              mse._coldStartPreRolling = false;
            }
          }

          if (!mse._coldStartPreRolling && !mse._splicePreRollState && !mse._spliceWaitActive &&
              vid.paused && vid.style.display === "block") {
            const p = vid.play();
            if (p && typeof p.catch === "function") p.catch(() => {});
          }
          pumpLoopQueue();
        };

        sb.onerror = () => {
          if (mse.failed) return;
          console.warn("FOHMedia Receiver: Loop MSE SourceBuffer error, falling back to Blob");
          const fb = mse.pendingLoopSwitch ? mse.pendingLoopSwitch.onFallbackNeeded : onFallbackNeeded;
          this._teardownMseChannel(mse);
          mse.failed = true;
          if (typeof fb === "function") fb();
        };

        if (sb.updating) {
          return;
        }

        if (mse.pendingLoopSwitch) {
          const sw = mse.pendingLoopSwitch;
          mse.pendingLoopSwitch = null;
          mse._pendingSpliceCommit = null;
          mse._inFlightFeed = null;
          const asset = sw.mseVideo;

          let prevBufEnd = 0;
          if (sb.buffered && sb.buffered.length > 0) {
            prevBufEnd = sb.buffered.end(sb.buffered.length - 1);
          }
          const hasLiveFrames = (prevBufEnd > 0 && vid.readyState >= 1);
          // Disjoint forward-jump splice: place incoming video >= 2.0s AFTER `prevBufEnd` so there is
          // zero overlap/truncation of outgoing B-frames, zero orphaned tail frames, and zero negative DTS.
          const spliceTargetPts = hasLiveFrames ? (Math.ceil(prevBufEnd) + 2.0) : 0;

          try {
            if (sb.mode !== "segments") {
              sb.mode = "segments";
              mse.lastInitBytes = null;
            }
            const prevFamily = mse.lastCodec ? mse.lastCodec.split(".")[0] : "";
            const nextFamily = asset.codec ? asset.codec.split(".")[0] : "";
            if (prevFamily && nextFamily && prevFamily !== nextFamily && typeof sb.changeType === "function") {
              try {
                sb.changeType(asset.codec);
                mse.lastCodec = asset.codec;
                mse.lastInitBytes = null;
              } catch (_) {}
            }

            mse.streamKind = "loopVideo";
            mse.loopAsset = asset;
            mse.cycleBaseOffsetSec = hasLiveFrames ? (spliceTargetPts - asset.firstPtsSec) : 0;
            sb.timestampOffset = mse.cycleBaseOffsetSec;

            const sameInit = uint8ArraysEqual(mse.lastInitBytes, asset.initBytes);
            const firstBuf = sameInit
              ? asset.fragments[0]
              : concatTwoUint8(asset.initBytes, asset.fragments[0]);

            sb.appendBuffer(firstBuf);

            if (!sameInit) {
              mse.lastInitBytes = asset.initBytes;
            }
            if (!hasLiveFrames) {
              mse.appendedSegments = [];
            }
            mse.nextFragIdx = 1 % asset.fragments.length;
            mse._pendingSpliceCommit = {
              hasLiveFrames,
              expectedStartPts: hasLiveFrames ? spliceTargetPts : asset.firstPtsSec,
              expectedDurSec: asset.fragDurationsSec[0],
              onSpliceFrameReady: sw.onSpliceFrameReady
            };
          } catch (err) {
            if (hasLiveFrames && err && (err.name === "QuotaExceededError" || err.code === 22) && !sw._retriedAfterPrune) {
              sw._retriedAfterPrune = true;
              mse.pendingLoopSwitch = sw;
              if (pruneSafeHistory(true)) {
                return;
              }
            }
            console.warn("FOHMedia Receiver: Loop MSE splice append failed, falling back to Blob", err);
            this._teardownMseChannel(mse);
            mse.failed = true;
            if (typeof sw.onFallbackNeeded === "function") sw.onFallbackNeeded();
          }
          return;
        }

        const asset = mse.loopAsset;
        if (mse.streamKind !== "loopVideo" || !asset || mse._pendingSpliceCommit || mse._inFlightFeed || mse._spliceWaitActive) {
          return;
        }
        if (!sb.buffered || sb.buffered.length === 0) {
          return;
        }

        const lastRangeIdx = sb.buffered.length - 1;
        const latestRangeStart = sb.buffered.start(lastRangeIdx);
        const actualBufEnd = sb.buffered.end(lastRangeIdx);
        const curTime = (Number.isFinite(vid.currentTime) && vid.currentTime >= 0) ? vid.currentTime : 0;
        const effectivePlayhead = mse._splicePreRollState
          ? mse._splicePreRollState.spliceStartPts
          : Math.max(curTime, latestRangeStart);
        const ahead = actualBufEnd - effectivePlayhead;
        const targetAhead = mse._splicePreRollState
          ? (mse._splicePreRollState.targetPreRollSec + 0.25)
          : Math.min(2.2, Math.max(1.4, asset.durationSec * 0.3));

        if (ahead < targetAhead) {
          try {
            if (sb.mode !== "segments") {
              sb.mode = "segments";
              mse.lastInitBytes = null;
            }
            const idx = mse.nextFragIdx;
            if (idx === 0) {
              mse.cycleBaseOffsetSec = actualBufEnd - asset.firstPtsSec;
            }
            sb.timestampOffset = mse.cycleBaseOffsetSec;
            const hasInit = (mse.lastInitBytes !== null);
            const buf = hasInit
              ? asset.fragments[idx]
              : concatTwoUint8(asset.initBytes, asset.fragments[idx]);
            sb.appendBuffer(buf);
            if (!hasInit) {
              mse.lastInitBytes = asset.initBytes;
            }
            mse._inFlightFeed = {
              startPts: actualBufEnd,
              durSec: asset.fragDurationsSec[idx]
            };
            mse.nextFragIdx = (idx + 1) % asset.fragments.length;
          } catch (err) {
            if (err && (err.name === "QuotaExceededError" || err.code === 22)) {
              pruneSafeHistory(true);
            } else {
              console.warn("FOHMedia Receiver: Loop MSE feeder append failed", err);
            }
          }
          return;
        }

        pruneSafeHistory(false);
      };

      const ensureLoopWatchers = () => {
        if (!mse._onTimeUpdate) {
          mse._onTimeUpdate = () => pumpLoopQueue();
          vid.addEventListener("timeupdate", mse._onTimeUpdate);
          vid.addEventListener("waiting", mse._onTimeUpdate);
          vid.addEventListener("stalled", mse._onTimeUpdate);
        }
        if (mse._loopTimer === null) {
          mse._loopTimer = setInterval(() => {
            if (mse.streamKind !== "loopVideo") return;
            pumpLoopQueue();
            if (vid.style.display !== "block") return;
            const sb = mse.sourceBuffer;
            if (!sb || sb.updating || mse._pendingSpliceCommit || !sb.buffered || sb.buffered.length === 0) {
              return;
            }
            if (!mse._coldStartPreRolling && !mse._splicePreRollState && !mse._spliceWaitActive && vid.paused && !vid.seeking) {
              const p = vid.play();
              if (p && typeof p.catch === "function") p.catch(() => {});
            }
            if (!mse._coldStartPreRolling && !mse._splicePreRollState && !mse._spliceWaitActive && !vid.seeking) {
              const ct = (Number.isFinite(vid.currentTime) && vid.currentTime >= 0) ? vid.currentTime : 0;
              let insideRange = false;
              for (let r = 0; r < sb.buffered.length; r++) {
                if (ct >= sb.buffered.start(r) - 0.08 && ct <= sb.buffered.end(r) + 0.05) {
                  insideRange = true;
                  break;
                }
              }
              if (!insideRange) {
                mse._gapStallTicks = (mse._gapStallTicks || 0) + 1;
                if (mse._gapStallTicks >= 2) {
                  mse._gapStallTicks = 0;
                  const snapStart = sb.buffered.start(sb.buffered.length - 1);
                  try { vid.currentTime = snapStart; } catch (_) {}
                }
              } else {
                mse._gapStallTicks = 0;
              }
            }
          }, 150);
        }
      };

      mse.pendingItem = null;
      this._cancelMseGeometryWait(mse);

      // Case A: Persistent MSE stream is ALREADY live on the 4K hardware underlay!
      if (mse.mediaSource && !mse.failed && mse.mediaSource.readyState !== "ended" && !hasOtherLayerVisible) {
        this._yieldKeepAwakeVideoNow();
        setMseZ(zIndexStr);
        vid.style.opacity = "1";
        vid.style.display = "block";
        ensureLoopWatchers();
        if (mse.activeMediaId === mediaId) {
          if (mse.pendingLoopSwitch && mse.pendingLoopSwitch.mediaId === mediaId) {
            mse.pendingLoopSwitch.onSpliceFrameReady = chainCallbacks(
              mse.pendingLoopSwitch.onSpliceFrameReady,
              onSpliceFrameReady
            );
            return true;
          }
          if (mse._pendingSpliceCommit) {
            mse._pendingSpliceCommit.onSpliceFrameReady = chainCallbacks(
              mse._pendingSpliceCommit.onSpliceFrameReady,
              onSpliceFrameReady
            );
            return true;
          }
          if (mse._splicePreRollState) {
            mse._splicePreRollState.onSpliceFrameReady = chainCallbacks(
              mse._splicePreRollState.onSpliceFrameReady,
              onSpliceFrameReady
            );
            return true;
          }
          if (mse.streamKind === "loopVideo" && !mse._spliceWaitActive) {
            if (vid.paused) {
              const p = vid.play();
              if (p && typeof p.catch === "function") p.catch(() => {});
            }
            pumpLoopQueue();
            if (typeof onSpliceFrameReady === "function") onSpliceFrameReady();
            return true;
          }
        }
        this._cancelMseSpliceWait(mse);
        mse.activeMediaId = mediaId;
        mse.pendingLoopSwitch = { mediaId, mseVideo, onSpliceFrameReady, onFallbackNeeded };
        pumpLoopQueue();
        return true;
      }

      // Case B: Cold start or transitioning from a non-MSE layer (`<img>` or slot 1 `<video>`)
      this._teardownMseChannel(mse);
      const ms = new MediaSource();
      const objUrl = URL.createObjectURL(ms);
      mse.mediaSource = ms;
      mse.objectUrl = objUrl;
      mse.activeMediaId = mediaId;
      mse._coldStartPreRolling = true;
      mse.pendingLoopSwitch = {
        mediaId,
        mseVideo,
        onSpliceFrameReady,
        onFallbackNeeded
      };

      this._yieldKeepAwakeVideoNow();
      vid.muted = true;
      vid.defaultMuted = true;
      vid.volume = 0;
      vid.loop = false;
      ensureLoopWatchers();

      const opaqueBlackBehind = !hasOtherLayerVisible &&
        this._isOpaqueBlackLayoutCanvas(this.layout, Boolean(this.state && this.state.clearBackground));
      if (hasOtherLayerVisible && this.activeBgSlotIdx === 1 && this.bgSlots[1] && this.bgSlots[0]) {
        // Keep outgoing slotB above slotA so slotA.videoEl can initialize directly at opacity 1 on SurfaceControl!
        this.bgSlots[1].el.style.zIndex = "1";
        this.bgSlots[0].el.style.zIndex = "0";
      }
      setMseZ(zIndexStr);
      // Avoid opacity: 0.004 whenever behind an outgoing slotB or on an opaque #000000 stage so Android TV
      // binds MediaCodec directly to SurfaceControl (Plane -1) from Frame 0 without TextureOwner promotion jitter!
      vid.style.opacity = (!this._hasLiveStageScene() || hasOtherLayerVisible || opaqueBlackBehind) ? "1" : "0.004";
      vid.style.display = "block";

      ms.onsourceopen = () => {
        if (mse.mediaSource !== ms) return;
        pumpLoopQueue();
      };
      vid._loadedSrc = objUrl;
      vid.src = objUrl;
      try { vid.load(); } catch (_) {}
      // Stay paused during SourceBuffer pre-roll; `executePrimedVideoStart` starts playback once >= 2.8s
      // is buffered, 4 initial frames are decoded (`readyState >= 3`), and DOM/CSS layout has painted.
      return true;
    }

    _ensureCanvasLayers() {
      if (!this.canvasEl) return;
      if (this.bgSlots.length === 2 && this.bgLayerEl && this.widgetsLayerEl && this.timersLayerEl &&
          this.bgLayerEl.parentNode === this.canvasEl &&
          this.widgetsLayerEl.parentNode === this.canvasEl &&
          this.timersLayerEl.parentNode === this.canvasEl) {
        return;
      }

      this.canvasEl.textContent = "";

      // ── Layer 1: Unified Background Layer (bgSlotA / bgSlotB, 100% × 100% stage) ──
      // Strictly 1 active BgSlot at rest; standby BgSlot pre-decodes Frame 0 of incoming
      // image or video before atomic swap (zero black gap, zero outgoing aspect jump).
      const bgLayer = document.createElement("div");
      bgLayer.className = "stage-bg-layer";

      const createBgSlot = (idx, label) => {
        const slotEl = document.createElement("div");
        slotEl.className = "stage-bg-slot";
        slotEl.dataset.slot = label;
        slotEl.style.display = "none";

        const bv = this._createStageVideoElement("layout-bg-video", "fill");
        const bi = document.createElement("img");
        bi.className = "layout-bg-image";
        bi.decoding = "async";
        bi.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;object-fit:cover;z-index:0;pointer-events:none;display:none;";
        bi.onerror = () => { bi.style.display = "none"; };

        const slot = {
          idx,
          el: slotEl,
          videoEl: bv,
          imgEl: bi,
          fitMode: "fill",
          videoWidth: 1920,
          videoHeight: 1080,
          contentRect: null,
          pinnedRect: null,
          fgBox: null,
          bridgePreviewActive: false,
          bridgeObjectUrl: "",
          bridgeZIndex: ""
        };

        const onNaturalResize = () => {
          // When streaming via `bgMseChannel`, segment dimensions & fitMode are committed atomically
          // on `requestVideoFrameCallback`, preventing early demuxer `resize` events (e.g. 3840 -> 1920)
          // from stretching the outgoing frame before the spliced video frame presents!
          if (idx === 0 && this.bgMseChannel && this.bgMseChannel.mediaSource) {
            return;
          }
          if (bv.videoWidth > 1 && bv.videoHeight > 1) {
            slot.videoWidth = bv.videoWidth;
            slot.videoHeight = bv.videoHeight;
            if (this.activeBgSlotIdx === idx && this.activeBgMode === "video") {
              this._displayedBgVideoWidth = bv.videoWidth;
              this._displayedBgVideoHeight = bv.videoHeight;
            }
            this._syncBgSlotElementStyles(slot);
          }
        };
        bv.addEventListener("loadedmetadata", onNaturalResize);
        bv.addEventListener("resize", onNaturalResize);

        slotEl.appendChild(bv);
        slotEl.appendChild(bi);
        return slot;
      };

      const bgSlotA = createBgSlot(0, "A");
      const bgSlotB = createBgSlot(1, "B");

      const bgFreezeCanvas = document.createElement("canvas");
      bgFreezeCanvas.className = "layout-bg-freeze";
      bgFreezeCanvas.width = 1;
      bgFreezeCanvas.height = 1;
      bgFreezeCanvas.style.cssText = "position:absolute;left:0;top:0;width:100%;height:100%;z-index:0;pointer-events:none;display:none;";

      bgLayer.appendChild(bgSlotA.el);
      bgLayer.appendChild(bgSlotB.el);
      bgLayer.appendChild(bgFreezeCanvas);

      // ── Layer 2: Foreground Layer (slideImage box + text/metadata widgets) ──
      const widgetsLayer = document.createElement("div");
      widgetsLayer.className = "stage-widgets-layer";

      // ── Layer 3: Persistent Timers Layer (60 FPS clocks/countdowns/stopwatches) ──
      const timersLayer = document.createElement("div");
      timersLayer.className = "stage-timers-layer";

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

      this.canvasEl.appendChild(bgLayer);
      this.canvasEl.appendChild(widgetsLayer);
      this.canvasEl.appendChild(timersLayer);
      this.canvasEl.appendChild(lockTopLeft);
      this.canvasEl.appendChild(lockCenter);

      this.bgLayerEl = bgLayer;
      this.bgSlots = [bgSlotA, bgSlotB];
      this.activeBgSlotIdx = -1;
      this.standbyBgSlotIdx = -1;
      this.bgVideoEls = [bgSlotA.videoEl, bgSlotB.videoEl];
      this.bgVideoEl = bgSlotA.videoEl;
      this.bgMseChannel = this.useHttpMedia ? null : this._createMseChannel(bgSlotA.videoEl);
      this.bgFreezeCanvasEl = bgFreezeCanvas;
      this.bgImageEl = bgSlotA.imgEl;
      this.widgetsLayerEl = widgetsLayer;
      this.timersLayerEl = timersLayer;
      this.underlayLockEls = [lockTopLeft, lockCenter];
      this.activeBgVideoIdx = -1;
      this.standbyBgVideoIdx = -1;
      this.activeBgMode = "none";
      this.displayedBgSrc = "";
      this.displayedBgMediaId = "";
      this.targetBgSrc = "";
      this.targetBgMediaId = "";
      this._syncPinnedBgElementStyles();
    }

    _resetBgSlot(slot, teardownMse) {
      if (!slot) return;
      slot.bridgePreviewActive = false;
      slot.bridgeZIndex = "";
      if (slot.bridgeObjectUrl) {
        try { URL.revokeObjectURL(slot.bridgeObjectUrl); } catch (_) {}
        slot.bridgeObjectUrl = "";
      }
      if (slot.imgEl) {
        slot.imgEl.style.transform = "";
        slot.imgEl.style.transformOrigin = "";
        if (slot.imgEl.style.display !== "none") {
          slot.imgEl.style.display = "none";
        }
        if (slot.imgEl.getAttribute("src") !== null) {
          slot.imgEl.removeAttribute("src");
        }
      }
      if (slot.idx === 0 && teardownMse && this.bgMseChannel) {
        this._teardownMseChannel(this.bgMseChannel);
      }
      if (slot.videoEl) {
        this._resetVideoElement(slot.videoEl);
      }
      slot.contentRect = null;
      slot.pinnedRect = null;
      slot.fgBox = null;
      if (slot.el) {
        slot.el.style.left = "0";
        slot.el.style.top = "0";
        slot.el.style.width = "100%";
        slot.el.style.height = "100%";
        slot.el.style.overflow = "";
        slot.el.style.borderRadius = "";
        slot.el.style.zIndex = "";
        slot.el.style.opacity = "";
        slot.el.style.backgroundColor = "";
        if (slot.el.style.display !== "none") {
          slot.el.style.display = "none";
        }
      }
    }

    _clearBackgroundElements() {
      this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
      this._cancelPendingSceneCommit();
      this._targetBgFitMode = "fill";
      this._displayedBgFitMode = "fill";
      this._unpinBgGeometry();
      this._bgImgGen = (this._bgImgGen || 0) + 1;
      this._bgMediaGen = (this._bgMediaGen || 0) + 1;
      this._hideFreezeCanvas(this.bgFreezeCanvasEl);
      for (const slot of this.bgSlots) {
        slot.fitMode = "fill";
        this._resetBgSlot(slot, true);
      }
      this.activeBgSlotIdx = -1;
      this.standbyBgSlotIdx = -1;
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
      if (record.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg" &&
          !this.activeBgMediaId && !this.targetBgMediaId) {
        this._clearBackgroundElements();
      }
      record._imgGen = (record._imgGen || 0) + 1;
      record._mediaGen = (record._mediaGen || 0) + 1;
      if (record.imgEl) {
        record.imgEl.style.display = "none";
        record.imgEl.removeAttribute("src");
      }
      this._hideFreezeCanvas(record.freezeCanvasEl);
      this._teardownMseChannel(record.mseChannel);
      record._mseGeomKey = "";
      this._commitSlideMseGeometry(record, null);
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
        this.widgetsLayerEl.style.visibility = "";
      }
      if (this.timersLayerEl) {
        this.timersLayerEl.textContent = "";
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

    _hasActiveForegroundVideoDecoder() {
      for (const record of this.widgetDomMap.values()) {
        if (!record || !record.spec || record.spec.kind !== "slideImage" || !Array.isArray(record.videoEls)) continue;
        if (record.el.style.display === "none") continue;
        for (const v of record.videoEls) {
          if (v && v.style.display === "block" && (v._loadedSrc || v.currentSrc)) {
            return true;
          }
        }
      }
      return false;
    }

    _hasActiveStageVideo() {
      if (this.canvasEl.style.display === "none") return false;
      if (this._pendingScene && (this._pendingScene.bgId || this._pendingScene.fgId)) {
        return true;
      }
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

    _encodeMediaUrl(mediaId, rev) {
      if (!mediaId) return "";
      const normalized = String(mediaId).replace(/\\/g, "/").replace(/^\/+/, "");
      const encoded = normalized.split("/").map((seg) => encodeURIComponent(seg)).join("/");
      const effectiveRev = (rev !== undefined && rev !== null && rev !== "")
        ? String(rev)
        : (this.mediaRevs.get(mediaId) || "");
      return effectiveRev
        ? `/media/${encoded}?v=${encodeURIComponent(effectiveRev)}`
        : `/media/${encoded}`;
    }

    _handleMediaReadyMessage(msg) {
      if (!this.useHttpMedia || !msg || !msg.mediaId) return;
      const mediaId = String(msg.mediaId);
      if (msg.rev) {
        this._rememberMediaRev(mediaId, msg.rev);
      }

      const pendingBgId = (this._pendingLayoutMsg && !this._pendingLayoutMsg.disabled &&
                           this._pendingLayoutMsg.canvas && this._pendingLayoutMsg.canvas.backgroundImage) || "";
      const activeBgId = (this.layout && !this.layout.disabled &&
                          this.layout.canvas && this.layout.canvas.backgroundImage) || "";
      const bgCleared = Boolean(this.state && this.state.clearBackground);

      if ((mediaId === pendingBgId || mediaId === activeBgId) && !bgCleared) {
        const bgAlreadyHealthy =
          this.activeBgMode === "video" &&
          this.activeBgVideoIdx >= 0 &&
          this.displayedBgMediaId === mediaId &&
          this.bgVideoEls[this.activeBgVideoIdx] &&
          this.bgVideoEls[this.activeBgVideoIdx].readyState >= 2 &&
          !this.bgVideoEls[this.activeBgVideoIdx].error;
        if (!bgAlreadyHealthy) {
          if (this.displayedBgMediaId === mediaId) this.displayedBgSrc = "";
          if (this.targetBgMediaId === mediaId) this.targetBgSrc = "";
          const targetId = pendingBgId === mediaId ? pendingBgId : activeBgId;
          this._applyBackgroundMedia(targetId, false, () => {
            if (pendingBgId === mediaId) {
              this._flushPendingSceneCommit(true);
            }
          });
        }
      }

      const activeFgId = (this.state && !this.state.clearForeground && this.state.foregroundImage) || "";
      if (mediaId === activeFgId) {
        const startEpochMs = Number(this.state.foregroundMediaStartEpochMs) || 0;
        for (const record of this.widgetDomMap.values()) {
          if (!record || !record.spec || record.spec.kind !== "slideImage") continue;
          const fgAlreadyHealthy =
            record.activeMode === "video" &&
            record.activeVideoIdx >= 0 &&
            record.displayedMediaId === mediaId &&
            record.videoEls[record.activeVideoIdx] &&
            record.videoEls[record.activeVideoIdx].readyState >= 2 &&
            !record.videoEls[record.activeVideoIdx].error;
          if (!fgAlreadyHealthy) {
            if (record.displayedMediaId === mediaId) record.displayedMediaSrc = "";
            if (record.targetMediaId === mediaId) record.targetMediaSrc = "";
            this._applyForegroundMedia(record, activeFgId, startEpochMs);
          }
        }
      }
    }

    _handlePrefetchMessage(msg) {
      if (!this.useHttpMedia || !msg || !Array.isArray(msg.items)) return;
      for (const item of msg.items) {
        if (!item || !item.id) continue;
        const mediaId = String(item.id);
        if (item.rev) {
          this._rememberMediaRev(mediaId, item.rev);
        }
        const url = this._encodeMediaUrl(mediaId, item.rev);
        if (!url) continue;
        if (item.isVideo || isVideoFileId(mediaId)) {
          if (!this.prefetchedVideoUrls.has(url) && typeof fetch === "function") {
            this.prefetchedVideoUrls.add(url);
            while (this.prefetchedVideoUrls.size > 8) {
              const oldestUrl = this.prefetchedVideoUrls.values().next().value;
              this.prefetchedVideoUrls.delete(oldestUrl);
            }
            // Warm HTTP Keep-Alive + 64 KiB `+faststart` moov header (and trigger cold host remux if needed)
            fetch(url, { headers: { Range: "bytes=0-65535" } })
              .then((r) => r.arrayBuffer())
              .catch(() => {});
          }
        } else if (!this.prefetchedImages.has(url)) {
          const pre = new Image();
          pre.decoding = "async";
          pre.src = url;
          this.prefetchedImages.set(url, pre);
          while (this.prefetchedImages.size > 4) {
            const oldestKey = this.prefetchedImages.keys().next().value;
            this.prefetchedImages.delete(oldestKey);
          }
        }
      }
    }

    _resolveMediaEntry(mediaId) {
      if (!mediaId) return null;
      if (this.useHttpMedia) {
        return {
          url: this._encodeMediaUrl(mediaId),
          mimeType: "",
          isVideo: isVideoFileId(mediaId)
        };
      }
      if (this.mediaBlobs.has(mediaId)) {
        const info = this.mediaBlobs.get(mediaId);
        // Touch LRU
        this.mediaBlobs.delete(mediaId);
        this.mediaBlobs.set(mediaId, info);
        return {
          url: info.url || "",
          mimeType: info.mimeType || "",
          isVideo: String(info.mimeType || "").toLowerCase().startsWith("video/"),
          fmp4: info.fmp4 || null,
          mseVideo: info.mseVideo || null
        };
      }
      return null;
    }

    _ensureMediaBlobUrl(mediaId) {
      if (!mediaId || !this.mediaBlobs.has(mediaId)) return "";
      const info = this.mediaBlobs.get(mediaId);
      if (info.url) return info.url;
      let blob = info.blob || null;
      if (!blob) {
        if (info.fmp4 && info.fmp4.fullBytes) {
          blob = new Blob([info.fmp4.fullBytes], { type: info.mimeType || "video/mp4" });
        } else if (info.mseVideo && info.mseVideo.initBytes && Array.isArray(info.mseVideo.fragments)) {
          blob = new Blob([info.mseVideo.initBytes, ...info.mseVideo.fragments], { type: info.mimeType || "video/mp4" });
        }
      }
      if (!blob) return "";
      info.blob = blob;
      info.url = URL.createObjectURL(blob);
      return info.url;
    }

    async _upgradeBlobEntryToMseVideo(mediaId, onDone) {
      if (!mediaId || !this.mediaBlobs.has(mediaId)) {
        if (typeof onDone === "function") onDone(false);
        return;
      }
      const info = this.mediaBlobs.get(mediaId);
      if (info.mseVideo) {
        if (typeof onDone === "function") onDone(true);
        return;
      }
      if (info._mseUnsupported || !info.blob) {
        if (typeof onDone === "function") onDone(false);
        return;
      }
      if (!Array.isArray(info._mseUpgradeWaiters)) {
        info._mseUpgradeWaiters = [];
      }
      if (typeof onDone === "function") {
        info._mseUpgradeWaiters.push(onDone);
      }
      if (info._upgradingMse) return;
      info._upgradingMse = true;
      let upgraded = false;
      try {
        const ab = await info.blob.arrayBuffer();
        if (this.mediaBlobs.get(mediaId) === info) {
          const mseVideo = parseMseLoopVideoAsset(new Uint8Array(ab));
          if (mseVideo) {
            if (info.url) URL.revokeObjectURL(info.url);
            const oldSize = info.size || 0;
            info.url = "";
            info.blob = null;
            info.mseVideo = mseVideo;
            info.size = mseVideo.totalBytes || oldSize;
            this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - oldSize) + info.size;
            upgraded = true;
          } else {
            info._mseUnsupported = true;
          }
        }
      } catch (_) {
        info._mseUnsupported = true;
      } finally {
        info._upgradingMse = false;
        const waiters = info._mseUpgradeWaiters ? info._mseUpgradeWaiters.splice(0) : [];
        for (const fn of waiters) {
          try { fn(upgraded); } catch (_) {}
        }
      }
    }

    /**
     * Bridges a live-playing `bgMseChannel` video (`Plane -1`) to a 4K still fMP4 without pausing
     * or freezing the outgoing video for even 1 frame:
     * 1. Pre-decodes `fmp4.previewBlob` (1920x1080 JPEG) on `slotB.imgEl` (`Plane 0`) in a background
     *    GPU raster worker while `slotA.videoEl` (`Plane -1`) continues playing uninterrupted.
     * 2. Atomically reveals `slotB` (`z-index: 1`) + commits incoming deck DOM on the exact VSync decode finishes.
     * 3. Invisibly promotes the 3840x2160 4K fMP4 onto `bgMseChannel` (`Plane -1`) underneath `slotB`,
     *    then retires `slotB` 2 VSyncs after `SurfaceFlinger` latches the 4K hardware buffer.
     */
    _bridgeLiveVideoToStillMse(mediaId, fmp4, stillW, stillH, targetSlotConfig, targetBackdropColor, onBridgeCutCommitted, onFallback) {
      const slotA = this.bgSlots[0];
      const slotB = this.bgSlots[1];
      if (!slotA || !slotB || !fmp4 || !fmp4.previewBlob || !this.bgMseChannel || this.bgMseChannel.failed) {
        return false;
      }
      let previewUrl = "";
      try {
        previewUrl = URL.createObjectURL(fmp4.previewBlob);
      } catch (_) {
        return false;
      }

      const bridgeGen = (this._bgBridgeGen = (this._bgBridgeGen || 0) + 1);
      this._resetBgSlot(slotB, false);
      slotB.bridgePreviewActive = true;
      slotB.bridgeObjectUrl = previewUrl;
      slotB.videoWidth = stillW;
      slotB.videoHeight = stillH;
      slotB.contentRect = fmp4.contentRect || null;
      slotB.fitMode = targetSlotConfig.fitMode || "fill";
      slotB.fgBox = targetSlotConfig.fgBox || null;
      slotB.pinnedRect = null;
      this._syncBgSlotElementStyles(slotB);

      const onPreviewReady = () => {
        if (this._bgBridgeGen !== bridgeGen) return;

        // Prepare incoming 4K still geometry on `slotA` BEFORE `onBridgeCutCommitted` unpins geometry
        // so `_syncPinnedBgElementStyles` never recomputes `slotA` with stale outgoing video dimensions.
        slotA.fgBox = targetSlotConfig.fgBox || null;
        slotA.contentRect = fmp4.contentRect || null;
        slotA.videoWidth = stillW;
        slotA.videoHeight = stillH;
        slotA.fitMode = targetSlotConfig.fitMode || "fill";
        this._displayedBgVideoWidth = stillW;
        this._displayedBgVideoHeight = stillH;
        this._syncBgSlotElementStyles(slotA);
        slotA.el.style.zIndex = "0";
        slotA.el.style.display = "block";

        // Atomic Plane-0 cut over the still-moving Plane-1 video (zero frozen video frames!).
        // Using `opacity: 0.996` (254/255) prevents Chromium `viz::RemoveOverdrawQuads` from culling
        // `slotA.videoEl`'s `SurfaceControl` (`Plane -1`) quad during the ~200 ms 4K decode window,
        // eliminating `TextureOwner -> SurfaceControl` re-promotion blink when `slotB` retires.
        const isClippedSubBox = (slotB.el.style.width !== "100%" || slotB.el.style.height !== "100%");
        if (isClippedSubBox && this.bgFreezeCanvasEl) {
          this.bgFreezeCanvasEl.style.backgroundColor = targetBackdropColor || "#000000";
          this.bgFreezeCanvasEl.style.zIndex = "1";
          this.bgFreezeCanvasEl.style.opacity = "0.996";
          this.bgFreezeCanvasEl.style.display = "block";
          slotB.bridgeZIndex = "2";
        } else {
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          slotB.bridgeZIndex = "1";
        }
        slotB.el.style.backgroundColor = targetBackdropColor || "#000000";
        slotB.el.style.zIndex = slotB.bridgeZIndex;
        slotB.el.style.opacity = "0.996";
        slotB.imgEl.style.display = "block";
        slotB.el.style.display = "block";

        onBridgeCutCommitted();

        const releaseBridgeAfter4kLatch = () => {
          if (this._bgBridgeGen !== bridgeGen) return;
          const finishRetire = () => {
            if (this._bgBridgeGen !== bridgeGen) return;
            slotA.el.style.zIndex = "";
            this._hideFreezeCanvas(this.bgFreezeCanvasEl);
            this._resetBgSlot(slotB, false);
          };
          if (typeof requestAnimationFrame === "function") {
            requestAnimationFrame(() => requestAnimationFrame(finishRetire));
          } else {
            setTimeout(finishRetire, 34);
          }
        };

        const pushed = this._pushStillToMseChannel(
          this.bgMseChannel,
          mediaId,
          fmp4,
          "0",
          false,
          null,
          () => {
            if (this._bgBridgeGen !== bridgeGen) return;
            this._resetBgSlot(slotB, false);
            if (typeof onFallback === "function") onFallback();
          },
          () => {
            releaseBridgeAfter4kLatch();
          }
        );
        if (!pushed && this._bgBridgeGen === bridgeGen) {
          this._resetBgSlot(slotB, false);
          if (typeof onFallback === "function") onFallback();
        }
      };

      slotB.imgEl.src = previewUrl;
      if (typeof slotB.imgEl.decode === "function") {
        slotB.imgEl.decode().then(onPreviewReady, onPreviewReady);
      } else {
        slotB.imgEl.onload = () => {
          slotB.imgEl.onload = null;
          slotB.imgEl.onerror = null;
          onPreviewReady();
        };
        slotB.imgEl.onerror = () => {
          slotB.imgEl.onload = null;
          slotB.imgEl.onerror = null;
          onPreviewReady();
        };
      }
      return true;
    }

    _applyBackgroundMedia(bgMediaId, clearBg, onPresented) {
      const notifyPresented = () => {
        this._unpinBgGeometry();
        if (typeof onPresented === "function") onPresented();
      };
      if (this.bgSlots.length < 2) {
        notifyPresented();
        return;
      }
      if (!bgMediaId || clearBg) {
        this.activeBgMediaId = bgMediaId || "";
        // If `bgMseChannel` is currently rendering a foreground `slideImage` (`activeBgMode === "mse-fg"`),
        // an empty `canvas.backgroundImage` or `clearBackground` MUST NOT clobber the foreground image!
        if (this.activeBgMode === "mse-fg") {
          notifyPresented();
          return;
        }
        if (!bgMediaId) {
          this._clearBackgroundElements();
        } else {
          // Clear Background toggled ON: hide active slot without destroying warm active decoder/image
          this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          if (this.bgSlots[1] && this.bgSlots[1].bridgePreviewActive) {
            this._resetBgSlot(this.bgSlots[1], false);
          }
          if (this.standbyBgSlotIdx >= 0 && this.standbyBgSlotIdx !== this.activeBgSlotIdx) {
            this._bgImgGen = (this._bgImgGen || 0) + 1;
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetBgSlot(this.bgSlots[this.standbyBgSlotIdx], false);
            this.standbyBgSlotIdx = -1;
            this.standbyBgVideoIdx = -1;
          }
          if (this.activeBgSlotIdx >= 0) {
            const actSlot = this.bgSlots[this.activeBgSlotIdx];
            if (actSlot.imgEl) actSlot.imgEl.style.display = "none";
            if (actSlot.videoEl) {
              if (!actSlot.videoEl.paused) {
                try { actSlot.videoEl.pause(); } catch (_) {}
              }
              actSlot.videoEl.style.display = "none";
            }
            actSlot.el.style.display = "none";
          }
        }
        this._syncKeepAwakeVideoYield();
        notifyPresented();
        return;
      }

      const media = this._resolveMediaEntry(bgMediaId);
      if (!media || (!media.url && !media.fmp4 && !media.mseVideo)) {
        // Chunks still in transit over CastV2: keep outgoing background slot visible rather than flashing black,
        // cancel any superseded standby preload, and pre-yield keep-awake before MediaCodec starts.
        if (this.targetBgMediaId !== bgMediaId && this.standbyBgSlotIdx >= 0 && this.standbyBgSlotIdx !== this.activeBgSlotIdx) {
          this._bgImgGen = (this._bgImgGen || 0) + 1;
          this._bgMediaGen = (this._bgMediaGen || 0) + 1;
          this._resetBgSlot(this.bgSlots[this.standbyBgSlotIdx], false);
          this.standbyBgSlotIdx = -1;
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
      const incomingFitMode = (this._targetBgFitMode === "fit") ? "fit" : "fill";

      if (media.isVideo && this.bgSlots.length === 2) {
        this._bgImgGen = (this._bgImgGen || 0) + 1;

        const slotA = this.bgSlots[0];
        const slotB = this.bgSlots[1];
        const otherBgVisible =
          (this.activeBgMode === "image" && this.activeBgSlotIdx >= 0 &&
           this.bgSlots[this.activeBgSlotIdx].imgEl.style.display === "block") ||
          (this.activeBgMode === "video" && this.activeBgSlotIdx === 1 &&
           slotB.videoEl.style.display === "block");

        // 0a. Fast zero-flicker MSE live-stream path for 4K still-image backgrounds (!isVideoFileId)
        if (media.fmp4 && !isVideoFileId(bgMediaId) && this.bgMseChannel && !this.bgMseChannel.failed) {
          this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
          if (this.standbyBgSlotIdx === 1 && this.activeBgSlotIdx !== 1) {
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetBgSlot(slotB, false);
            this.standbyBgSlotIdx = -1;
            this.standbyBgVideoIdx = -1;
          }
          const stillW = media.fmp4.width || 3840;
          const stillH = media.fmp4.height || 2160;
          const hasLiveUnderlay = Boolean(this.displayedBgMediaId || this.activeBgMode === "mse-fg");
          const hadOpenBgMse = Boolean(
            this.bgMseChannel.mediaSource &&
            this.bgMseChannel.mediaSource.readyState !== "ended" &&
            !otherBgVisible
          );
          const mseSrcId = media.url || ("mse:" + bgMediaId);

          // When transitioning FROM a live-playing background video TO a still background image,
          // pre-decode `FOHPREV1` on Plane-0 `slotB` while keeping the video playing at full FPS,
          // cut atomically with zero frozen video frames, and invisibly promote 4K fMP4 underneath!
          if (hadOpenBgMse && this.bgMseChannel.streamKind === "loopVideo" && media.fmp4.previewBlob) {
            const effBackdrop = ((this._pendingScene && this._pendingScene.layoutMsg &&
                                  this._pendingScene.layoutMsg.canvas && this._pendingScene.layoutMsg.canvas.backgroundColor) ||
                                 (this.layout && this.layout.canvas && this.layout.canvas.backgroundColor) || "#000000");
            this.targetBgSrc = mseSrcId;
            this.targetBgMediaId = bgMediaId;
            if (this._bridgeLiveVideoToStillMse(
              bgMediaId,
              media.fmp4,
              stillW,
              stillH,
              { fitMode: incomingFitMode, fgBox: null },
              effBackdrop,
              () => {
                this.bgVideoEl = slotA.videoEl;
                this.bgImageEl = slotA.imgEl;
                this.activeBgMode = "mse";
                this.activeBgSlotIdx = 0;
                this.standbyBgSlotIdx = -1;
                this.activeBgVideoIdx = 0;
                this.standbyBgVideoIdx = -1;
                this.displayedBgSrc = mseSrcId;
                this.displayedBgMediaId = bgMediaId;
                this.targetBgSrc = mseSrcId;
                this.targetBgMediaId = bgMediaId;
                if (!slotB.bridgePreviewActive) {
                  this._hideFreezeCanvas(this.bgFreezeCanvasEl);
                }
                if (slotA.imgEl.style.display !== "none") {
                  slotA.imgEl.style.display = "none";
                  slotA.imgEl.removeAttribute("src");
                }
                this._syncKeepAwakeVideoYield();
                notifyPresented();
              },
              () => {
                this._ensureMediaBlobUrl(bgMediaId);
                this._applyBackgroundMedia(bgMediaId, clearBg, onPresented);
              }
            )) {
              this._syncKeepAwakeVideoYield();
              return;
            }
          }

          if (!hasLiveUnderlay || this.activeBgSlotIdx !== 0) {
            slotA.fgBox = null;
            slotA.contentRect = media.fmp4.contentRect || null;
            slotA.videoWidth = stillW;
            slotA.videoHeight = stillH;
            slotA.fitMode = incomingFitMode;
            if (!hasLiveUnderlay) {
              this._displayedBgVideoWidth = stillW;
              this._displayedBgVideoHeight = stillH;
            }
            this._syncBgSlotElementStyles(slotA);
          }
          slotA.el.style.display = "block";
          let notifiedForStill = false;
          const commitStillPresented = () => {
            if (notifiedForStill) return;
            notifiedForStill = true;
            slotA.fgBox = null;
            slotA.contentRect = media.fmp4.contentRect || null;
            slotA.videoWidth = stillW;
            slotA.videoHeight = stillH;
            slotA.fitMode = incomingFitMode;
            this._displayedBgVideoWidth = stillW;
            this._displayedBgVideoHeight = stillH;
            this._resetBgSlot(slotB, false);
            slotA.el.style.zIndex = "";
            slotA.el.style.display = "block";
            notifyPresented();
          };
          const ok = this._pushStillToMseChannel(
            this.bgMseChannel,
            bgMediaId,
            media.fmp4,
            "0",
            otherBgVisible,
            () => {
              this.bgVideoEl = slotA.videoEl;
              this.bgImageEl = slotA.imgEl;
              this.activeBgMode = "mse";
              this.activeBgSlotIdx = 0;
              this.standbyBgSlotIdx = -1;
              this.activeBgVideoIdx = 0;
              this.standbyBgVideoIdx = -1;
              this.displayedBgSrc = mseSrcId;
              this.displayedBgMediaId = bgMediaId;
              this.targetBgSrc = mseSrcId;
              this.targetBgMediaId = bgMediaId;
              this._hideFreezeCanvas(this.bgFreezeCanvasEl);
              if (slotA.imgEl.style.display !== "none") {
                slotA.imgEl.style.display = "none";
                slotA.imgEl.removeAttribute("src");
              }
              slotA.el.style.display = "block";
              this._syncKeepAwakeVideoYield();
              if (!hadOpenBgMse) {
                commitStillPresented();
              }
            },
            () => {
              this._ensureMediaBlobUrl(bgMediaId);
              this._applyBackgroundMedia(bgMediaId, clearBg, onPresented);
            },
            () => {
              if (hadOpenBgMse) {
                commitStillPresented();
              }
            }
          );
          if (ok) {
            this._syncKeepAwakeVideoYield();
            return;
          }
        }

        // 0b. Zero-flicker single-`<video>` MSE looping & live-splice path for H.264 `.mp4` background videos!
        //     Keeps ONE persistent `<video>` locked permanently on Android TV's 4K hardware SurfaceControl underlay,
        //     eliminating delayed TextureOwner -> SurfaceControl plane-promotion flicker across deck transitions.
        const rawBgInfo = this.mediaBlobs.get(bgMediaId);
        if (!media.mseVideo && isVideoFileId(bgMediaId) && media.mimeType === "video/mp4" &&
            this.bgMseChannel && !this.bgMseChannel.failed && !this.useHttpMedia &&
            rawBgInfo && rawBgInfo.blob && !rawBgInfo._mseUnsupported) {
          // Wait for in-RAM fMP4 remux BEFORE starting MediaCodec so prefetched videos never
          // start a competing Blob <video> on bgSlotB and restart 200 ms later on bgMseChannel!
          this._upgradeBlobEntryToMseVideo(bgMediaId, () => {
            if (this.activeBgMediaId === bgMediaId) {
              const bgCleared = Boolean(this.state && this.state.clearBackground);
              this._applyBackgroundMedia(bgMediaId, bgCleared, onPresented);
            }
          });
          return;
        }

        if (media.mseVideo && isVideoFileId(bgMediaId) && this.bgMseChannel && !this.bgMseChannel.failed) {
          this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
          if (this.standbyBgSlotIdx === 1 && this.activeBgSlotIdx !== 1) {
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetBgSlot(slotB, false);
            this.standbyBgSlotIdx = -1;
            this.standbyBgVideoIdx = -1;
          }
          const loopW = media.mseVideo.width || 1920;
          const loopH = media.mseVideo.height || 1080;
          const loopRect = media.mseVideo.contentRect || null;
          const hasLiveUnderlay = Boolean(this.displayedBgMediaId || this.activeBgMode === "mse-fg");
          if (!hasLiveUnderlay || this.activeBgSlotIdx !== 0) {
            slotA.fgBox = null;
            slotA.contentRect = loopRect;
            slotA.videoWidth = loopW;
            slotA.videoHeight = loopH;
            slotA.fitMode = incomingFitMode;
            if (!hasLiveUnderlay) {
              this._displayedBgVideoWidth = loopW;
              this._displayedBgVideoHeight = loopH;
            }
            this._syncBgSlotElementStyles(slotA);
          }
          slotA.el.style.display = "block";
          const mseLoopSrcId = media.url || ("mse:" + bgMediaId);
          this.targetBgSrc = mseLoopSrcId;
          this.targetBgMediaId = bgMediaId;
          const ok = this._pushLoopingVideoToMseChannel(
            this.bgMseChannel,
            bgMediaId,
            media.mseVideo,
            "0",
            otherBgVisible,
            () => {
              this.bgVideoEl = slotA.videoEl;
              this.bgImageEl = slotA.imgEl;
              this.activeBgMode = "mse";
              this.activeBgSlotIdx = 0;
              this.standbyBgSlotIdx = -1;
              this.activeBgVideoIdx = 0;
              this.standbyBgVideoIdx = -1;
              this.displayedBgSrc = mseLoopSrcId;
              this.displayedBgMediaId = bgMediaId;
              this.targetBgSrc = mseLoopSrcId;
              this.targetBgMediaId = bgMediaId;
              slotA.fgBox = null;
              slotA.contentRect = loopRect;
              slotA.videoWidth = loopW;
              slotA.videoHeight = loopH;
              slotA.fitMode = incomingFitMode;
              this._displayedBgVideoWidth = loopW;
              this._displayedBgVideoHeight = loopH;
              this._hideFreezeCanvas(this.bgFreezeCanvasEl);
              if (slotA.imgEl.style.display !== "none") {
                slotA.imgEl.style.display = "none";
                slotA.imgEl.removeAttribute("src");
              }
              this._resetBgSlot(slotB, false);
              slotA.el.style.zIndex = "";
              slotA.el.style.display = "block";
              this._syncKeepAwakeVideoYield();
              notifyPresented();
            },
            () => {
              this._ensureMediaBlobUrl(bgMediaId);
              this._applyBackgroundMedia(bgMediaId, clearBg, onPresented);
            }
          );
          if (ok) {
            this._syncKeepAwakeVideoYield();
            return;
          }
        }

        if (!media.url) {
          media.url = this._ensureMediaBlobUrl(bgMediaId);
          if (!media.url) return;
        }

        // Real background video file (or non-MSE fallback): if switching from MSE on slot 0, play on slot 1 first
        if (this.activeBgMode === "mse") {
          this.activeBgMode = "video";
          this.activeBgSlotIdx = 0;
          this.activeBgVideoIdx = 0;
        }
        const shouldLoop = true;

        // 1. Same background video already active (e.g. un-clearing background or slide advance within deck)
        if (this.activeBgMode === "video" &&
            this.activeBgSlotIdx >= 0 &&
            this.bgSlots[this.activeBgSlotIdx].videoEl._loadedSrc === media.url &&
            this.displayedBgSrc === media.url &&
            this.displayedBgMediaId === bgMediaId) {
          if (this.standbyBgSlotIdx >= 0 && this.standbyBgSlotIdx !== this.activeBgSlotIdx) {
            this._bgMediaGen = (this._bgMediaGen || 0) + 1;
            this._resetBgSlot(this.bgSlots[this.standbyBgSlotIdx], false);
            this.standbyBgSlotIdx = -1;
            this.standbyBgVideoIdx = -1;
          }
          this.targetBgSrc = media.url;
          this.targetBgMediaId = bgMediaId;
          const actSlot = this.bgSlots[this.activeBgSlotIdx];
          const activeVid = actSlot.videoEl;
          actSlot.fitMode = incomingFitMode;
          if (activeVid.videoWidth > 1 && activeVid.videoHeight > 1) {
            actSlot.videoWidth = activeVid.videoWidth;
            actSlot.videoHeight = activeVid.videoHeight;
            this._displayedBgVideoWidth = activeVid.videoWidth;
            this._displayedBgVideoHeight = activeVid.videoHeight;
          }
          this._syncBgSlotElementStyles(actSlot);
          activeVid.loop = shouldLoop;
          const wasHidden = (activeVid.style.display === "none" || actSlot.el.style.display === "none");
          this._yieldKeepAwakeVideoNow();
          actSlot.el.style.display = "block";
          activeVid.style.zIndex = "0";
          activeVid.style.opacity = "1";
          activeVid.style.display = "block";
          if (activeVid.paused && (!activeVid.ended || wasHidden || shouldLoop)) {
            if (activeVid.ended) {
              try { activeVid.currentTime = 0; } catch (_) {}
            }
            this._safePlayVideo(activeVid);
          }
          this._syncKeepAwakeVideoYield();
          notifyPresented();
          return;
        }

        // 2. Already pre-decoding this exact background video in standby slot
        if (this.standbyBgSlotIdx >= 0 &&
            this.activeBgMode !== "none" &&
            this.targetBgSrc === media.url &&
            this.targetBgMediaId === bgMediaId) {
          this.bgSlots[this.standbyBgSlotIdx].fitMode = incomingFitMode;
          this._syncBgSlotElementStyles(this.bgSlots[this.standbyBgSlotIdx]);
          return;
        }

        // 3. Cold start (nothing currently displayed on background layer): start bgSlotA directly
        const hasOutgoingBg =
          this.activeBgSlotIdx >= 0 &&
          this.bgSlots[this.activeBgSlotIdx].el.style.display !== "none" &&
          ((this.activeBgMode === "video" && this.bgSlots[this.activeBgSlotIdx].videoEl.style.display === "block") ||
           (this.activeBgMode === "image" && this.bgSlots[this.activeBgSlotIdx].imgEl.style.display === "block"));

        if (!hasOutgoingBg) {
          this._bgMediaGen = (this._bgMediaGen || 0) + 1;
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          this._resetBgSlot(slotB, false);
          if (slotA.imgEl.style.display !== "none") {
            slotA.imgEl.style.display = "none";
            slotA.imgEl.removeAttribute("src");
          }
          slotA.fitMode = incomingFitMode;
          slotA.pinnedRect = null;
          this._syncBgSlotElementStyles(slotA);
          slotA.el.style.display = "block";

          const vid = slotA.videoEl;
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
          this._safePlayVideo(vid);

          this.bgVideoEl = vid;
          this.bgImageEl = slotA.imgEl;
          this.activeBgMode = "video";
          this.activeBgSlotIdx = 0;
          this.standbyBgSlotIdx = -1;
          this.activeBgVideoIdx = 0;
          this.standbyBgVideoIdx = -1;
          this.displayedBgSrc = media.url;
          this.displayedBgMediaId = bgMediaId;
          this.targetBgSrc = media.url;
          this.targetBgMediaId = bgMediaId;
          this._syncKeepAwakeVideoYield();
          notifyPresented();
          return;
        }

        // 4. Seamless bgSlotA <-> bgSlotB transition (Video -> Video or Image -> Video):
        //    Keep activeSlot untouched at its latched fitMode/pinnedRect while standbySlot decodes Frame 0.
        const prevIdx = this.activeBgSlotIdx;
        const nextIdx = (prevIdx === 0) ? 1 : 0;
        const standbySlot = this.bgSlots[nextIdx];
        const standbyVid = standbySlot.videoEl;
        const gen = (this._bgMediaGen = (this._bgMediaGen || 0) + 1);

        if (standbySlot.imgEl.style.display !== "none") {
          standbySlot.imgEl.style.display = "none";
          standbySlot.imgEl.removeAttribute("src");
        }
        standbySlot.fitMode = incomingFitMode;
        standbySlot.pinnedRect = null;
        this._syncBgSlotElementStyles(standbySlot);
        standbySlot.el.style.display = "block";

        this.standbyBgSlotIdx = nextIdx;
        this.standbyBgVideoIdx = nextIdx;
        this.targetBgSrc = media.url;
        this.targetBgMediaId = bgMediaId;

        this._disarmVideoReadyWait(standbyVid);
        this._yieldKeepAwakeVideoNow();

        if (prevIdx >= 0 && this.activeBgMode === "video") {
          this.bgSlots[prevIdx].videoEl.style.zIndex = "0";
          this.bgSlots[prevIdx].videoEl.style.opacity = "1";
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
          standbySlot.el.style.display = "block";
          standbyVid.style.zIndex = "0";
          standbyVid.style.opacity = "1";
          standbyVid.style.display = "block";
          this.bgVideoEl = standbyVid;
          this.bgImageEl = standbySlot.imgEl;

          if (standbyVid.videoWidth > 1 && standbyVid.videoHeight > 1) {
            standbySlot.videoWidth = standbyVid.videoWidth;
            standbySlot.videoHeight = standbyVid.videoHeight;
            this._displayedBgVideoWidth = standbyVid.videoWidth;
            this._displayedBgVideoHeight = standbyVid.videoHeight;
          }
          const outgoingIdx = this.activeBgSlotIdx;
          this.activeBgMode = "video";
          this.activeBgSlotIdx = nextIdx;
          this.standbyBgSlotIdx = -1;
          this.activeBgVideoIdx = nextIdx;
          this.standbyBgVideoIdx = -1;
          this.displayedBgSrc = media.url;
          this.displayedBgMediaId = bgMediaId;

          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
          if (outgoingIdx >= 0 && outgoingIdx !== nextIdx) {
            const outgoingSlot = this.bgSlots[outgoingIdx];
            const outgoingVid = outgoingSlot.videoEl;
            this._disarmVideoReadyWait(outgoingVid);
            if (outgoingSlot.imgEl.style.display !== "none") {
              outgoingSlot.imgEl.style.display = "none";
              outgoingSlot.imgEl.removeAttribute("src");
            }
            outgoingVid.style.display = "none";
            outgoingVid.style.opacity = "0";
            outgoingSlot.el.style.display = "none";
            outgoingSlot.pinnedRect = null;
            setTimeout(() => {
              if (this._bgMediaGen === gen && this.activeBgSlotIdx !== outgoingIdx && this.standbyBgSlotIdx !== outgoingIdx) {
                if (outgoingIdx === 0 && this.bgMseChannel && this.bgMseChannel.mediaSource) {
                  this._teardownMseChannel(this.bgMseChannel);
                } else {
                  this._resetVideoElement(outgoingVid);
                }
              }
            }, 0);
          }
          this._syncKeepAwakeVideoYield();
          notifyPresented();
        };

        const handleBgDecodeFail = () => {
          if (this._bgMediaGen !== gen) return;
          // Single-decoder hardware fallback: freeze outgoing frame to canvas, release decoder, and retry
          if (!retriedSingleDecoder && this.activeBgMode === "video" && this.activeBgSlotIdx >= 0 && this.activeBgSlotIdx !== nextIdx) {
            retriedSingleDecoder = true;
            const outgoingSlot = this.bgSlots[this.activeBgSlotIdx];
            const outgoingVid = outgoingSlot.videoEl;
            const freezeObjFit = (outgoingSlot.fitMode === "fit") ? "contain" : "cover";
            if (this._snapshotVideoToCanvas(outgoingVid, this.bgFreezeCanvasEl, freezeObjFit)) {
              this.bgFreezeCanvasEl.style.display = "block";
            }
            this._resetBgSlot(outgoingSlot, outgoingSlot.idx === 0);
            this.activeBgSlotIdx = -1;
            this.activeBgVideoIdx = -1;
            this._armVideoFirstFrame(standbyVid, commitBgSwap, handleBgDecodeFail, 0);
            standbyVid._loadedSrc = media.url;
            standbyVid.src = media.url;
            try { standbyVid.load(); } catch (_) {}
            this._safePlayVideo(standbyVid);
            return;
          }
          console.warn("FOHMedia Receiver: Background video element error", standbyVid.error);
          this._resetBgSlot(standbySlot, false);
          if (this.standbyBgSlotIdx === nextIdx) {
            this.standbyBgSlotIdx = -1;
            this.standbyBgVideoIdx = -1;
          }
          this._syncKeepAwakeVideoYield();
          notifyFgPresented();
        };

        this._armVideoFirstFrame(standbyVid, commitBgSwap, handleBgDecodeFail, 700);
        standbyVid._loadedSrc = media.url;
        standbyVid.src = media.url;
        try { standbyVid.load(); } catch (_) {}
        this._safePlayVideo(standbyVid);
        this._syncKeepAwakeVideoYield();
        return;
      }

      // Image path (translucent PNG overlays or Web Display HTTP images):
      // Pre-decode incoming image onto standby BgSlot BEFORE hiding outgoing BgSlot (<video> or <img>)
      // so Video -> Image and Image -> Image swaps across different fitModes/geometries never flash or jump.
      this._bgImgGen = (this._bgImgGen || 0) + 1;
      this._bgMediaGen = (this._bgMediaGen || 0) + 1;
      const gen = this._bgImgGen;

      if (this.standbyBgSlotIdx >= 0 && this.standbyBgSlotIdx !== this.activeBgSlotIdx) {
        this._resetBgSlot(this.bgSlots[this.standbyBgSlotIdx], false);
        this.standbyBgSlotIdx = -1;
        this.standbyBgVideoIdx = -1;
      }

      // Already showing this exact image on activeBgSlot (e.g. un-clearing background or slide step within deck)
      if (this.activeBgMode === "image" &&
          this.activeBgSlotIdx >= 0 &&
          this.displayedBgSrc === media.url &&
          this.displayedBgMediaId === bgMediaId) {
        const actSlot = this.bgSlots[this.activeBgSlotIdx];
        actSlot.fitMode = incomingFitMode;
        this._syncBgSlotElementStyles(actSlot);
        if (actSlot.imgEl.getAttribute("src") !== media.url) {
          actSlot.imgEl.src = media.url;
        }
        actSlot.imgEl.style.display = "block";
        actSlot.el.style.display = "block";
        this.bgImageEl = actSlot.imgEl;
        this._syncKeepAwakeVideoYield();
        notifyPresented();
        return;
      }

      const hasOutgoingBg =
        this.activeBgSlotIdx >= 0 &&
        this.bgSlots[this.activeBgSlotIdx].el.style.display !== "none" &&
        (((this.activeBgMode === "video" || this.activeBgMode === "mse") &&
          this.bgSlots[this.activeBgSlotIdx].videoEl.style.display === "block") ||
         (this.activeBgMode === "image" &&
          this.bgSlots[this.activeBgSlotIdx].imgEl.style.display === "block" &&
          this.bgSlots[this.activeBgSlotIdx].imgEl.complete &&
          this.bgSlots[this.activeBgSlotIdx].imgEl.naturalWidth > 0));

      const nextIdx = hasOutgoingBg ? ((this.activeBgSlotIdx === 0) ? 1 : 0) : 0;
      const incomingSlot = this.bgSlots[nextIdx];
      this.standbyBgSlotIdx = hasOutgoingBg ? nextIdx : -1;
      this.targetBgSrc = media.url;
      this.targetBgMediaId = bgMediaId;

      this._resetVideoElement(incomingSlot.videoEl);
      incomingSlot.fitMode = incomingFitMode;
      incomingSlot.pinnedRect = null;
      this._syncBgSlotElementStyles(incomingSlot);

      const commitBgImg = () => {
        if (this._bgImgGen !== gen) return;
        if (incomingSlot.imgEl.getAttribute("src") !== media.url) {
          incomingSlot.imgEl.src = media.url;
        }
        incomingSlot.imgEl.style.display = "block";
        incomingSlot.el.style.display = "block";
        this.bgImageEl = incomingSlot.imgEl;
        this.bgVideoEl = incomingSlot.videoEl;

        const outgoingIdx = this.activeBgSlotIdx;
        this.activeBgMode = "image";
        this.activeBgSlotIdx = nextIdx;
        this.standbyBgSlotIdx = -1;
        this.activeBgVideoIdx = -1;
        this.standbyBgVideoIdx = -1;
        this.displayedBgSrc = media.url;
        this.displayedBgMediaId = bgMediaId;
        this.targetBgSrc = media.url;
        this.targetBgMediaId = bgMediaId;

        this._hideFreezeCanvas(this.bgFreezeCanvasEl);
        if (outgoingIdx >= 0 && outgoingIdx !== nextIdx) {
          const outgoingSlot = this.bgSlots[outgoingIdx];
          const outgoingVid = outgoingSlot.videoEl;
          this._disarmVideoReadyWait(outgoingVid);
          if (outgoingSlot.imgEl.style.display !== "none") {
            outgoingSlot.imgEl.style.display = "none";
            outgoingSlot.imgEl.removeAttribute("src");
          }
          outgoingVid.style.display = "none";
          outgoingVid.style.opacity = "0";
          outgoingSlot.el.style.display = "none";
          outgoingSlot.pinnedRect = null;
          setTimeout(() => {
            if (this._bgImgGen === gen && this.activeBgSlotIdx !== outgoingIdx && this.standbyBgSlotIdx !== outgoingIdx) {
              if (outgoingIdx === 0 && this.bgMseChannel && this.bgMseChannel.mediaSource) {
                this._teardownMseChannel(this.bgMseChannel);
              } else {
                this._resetVideoElement(outgoingVid);
              }
            }
          }, 0);
        } else if (nextIdx === 0 && this.bgMseChannel && this.bgMseChannel.mediaSource) {
          setTimeout(() => {
            if (this._bgImgGen === gen && this.activeBgMode === "image") {
              this._teardownMseChannel(this.bgMseChannel);
            }
          }, 0);
        }
        this._syncKeepAwakeVideoYield();
        notifyPresented();
      };

      if (hasOutgoingBg) {
        incomingSlot.imgEl.src = media.url;
        if (typeof incomingSlot.imgEl.decode === "function") {
          incomingSlot.imgEl.decode().then(commitBgImg, commitBgImg);
        } else {
          const pre = new Image();
          pre.onload = commitBgImg;
          pre.onerror = commitBgImg;
          pre.src = media.url;
        }
      } else {
        commitBgImg();
      }
    }

    _isOpaqueBlackLayoutCanvas(layoutObj, clearBg) {
      const canvas = (layoutObj && layoutObj.canvas) || {};
      if (!clearBg && canvas.backgroundImage) {
        return false;
      }
      const rawBg = canvas.backgroundColor || "#000000";
      const norm = String(rawBg).trim().toLowerCase().replace(/\s+/g, "");
      if (clearBg) {
        const isTrans =
          norm === "transparent" ||
          norm === "#00000000" ||
          /^rgba\(\d+,\d+,\d+,0(?:\.0+)?\)$/.test(norm);
        return !isTrans;
      }
      return (
        norm === "#000000" ||
        norm === "#000" ||
        norm === "#000000ff" ||
        norm === "black" ||
        norm === "rgb(0,0,0)" ||
        norm === "rgba(0,0,0,1)" ||
        norm === "rgba(0,0,0,1.0)"
      );
    }

    _applyUnderlayForegroundStill(record, spec, layoutObj, mediaId, media, onPresented) {
      let notified = false;
      const notifyReady = () => {
        if (notified) return;
        notified = true;
        if (typeof onPresented === "function") onPresented();
      };
      if (!media || !media.fmp4 || !this.bgMseChannel || this.bgMseChannel.failed || this.bgSlots.length < 2) {
        notifyReady();
        return false;
      }

      const slotA = this.bgSlots[0];
      const slotB = this.bgSlots[1];
      this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
      if (this.standbyBgSlotIdx === 1 && this.activeBgSlotIdx !== 1) {
        this._bgMediaGen = (this._bgMediaGen || 0) + 1;
        this._resetBgSlot(slotB, false);
        this.standbyBgSlotIdx = -1;
        this.standbyBgVideoIdx = -1;
      }

      const otherBgVisible =
        (this.activeBgMode === "image" && this.activeBgSlotIdx >= 0 &&
         this.bgSlots[this.activeBgSlotIdx].imgEl.style.display === "block") ||
        (this.activeBgMode === "video" && this.activeBgSlotIdx === 1 &&
         slotB.videoEl.style.display === "block");
      const hadOpenBgMse = Boolean(
        this.bgMseChannel.mediaSource &&
        this.bgMseChannel.mediaSource.readyState !== "ended" &&
        !otherBgVisible
      );

      const stillW = media.fmp4.width || 3840;
      const stillH = media.fmp4.height || 2160;
      const effLayout = layoutObj || this.layout || {};
      const canvas = effLayout.canvas || {};
      const clearBg = Boolean(this.state && this.state.clearBackground);
      const buildFgBox = (rectOverride) => ({
        x: spec ? (spec.x || 0) : 0,
        y: spec ? (spec.y || 0) : 0,
        w: (spec && spec.w > 0) ? spec.w : (canvas.width > 0 ? canvas.width : 1920),
        h: (spec && spec.h > 0) ? spec.h : (canvas.height > 0 ? canvas.height : 1080),
        fitMode: (spec && spec.fitMode) ? spec.fitMode : "fit",
        cornerRadius: (spec && spec.cornerRadius > 0) ? spec.cornerRadius : 0,
        contentRect: rectOverride !== undefined ? rectOverride : (media.fmp4.contentRect || null),
        canvasW: canvas.width > 0 ? canvas.width : 1920,
        canvasH: canvas.height > 0 ? canvas.height : 1080,
        opaqueBlackStage: !(spec && spec.borderWidth > 0) && this._isOpaqueBlackLayoutCanvas(effLayout, clearBg),
        pinnedCanvasRect: null
      });

      const applyFgRecordState = () => {
        const mseFgSrcId = media.url || ("mse-fg:" + mediaId);
        this.bgVideoEl = slotA.videoEl;
        this.bgImageEl = slotA.imgEl;
        this.activeBgMode = "mse-fg";
        this.activeBgSlotIdx = 0;
        this.standbyBgSlotIdx = -1;
        this.activeBgVideoIdx = 0;
        this.standbyBgVideoIdx = -1;
        this.activeBgMediaId = "";
        this.displayedBgSrc = "";
        this.displayedBgMediaId = "";
        this.targetBgSrc = "";
        this.targetBgMediaId = "";
        if (!slotB.bridgePreviewActive) {
          this._hideFreezeCanvas(this.bgFreezeCanvasEl);
        }
        if (slotA.imgEl.style.display !== "none") {
          slotA.imgEl.style.display = "none";
          slotA.imgEl.removeAttribute("src");
        }
        if (record) {
          if (record.imgEl && record.imgEl.style.display !== "none") {
            record.imgEl.style.display = "none";
            record.imgEl.removeAttribute("src");
          }
          this._hideFreezeCanvas(record.freezeCanvasEl);
          if (record.mseChannel && record.mseChannel.mediaSource) {
            this._teardownMseChannel(record.mseChannel);
          }
          if (Array.isArray(record.videoEls)) {
            for (const v of record.videoEls) this._resetVideoElement(v);
          }
          record.activeMode = "underlay-mse";
          record.activeVideoIdx = -1;
          record.standbyVideoIdx = -1;
          record.displayedMediaSrc = mseFgSrcId;
          record.displayedMediaId = mediaId;
          record.targetMediaSrc = mseFgSrcId;
          record.targetMediaId = mediaId;
          record.lastMediaSrc = mseFgSrcId;
          record.lastMediaId = mediaId;
          record.el.style.display = (spec && spec.borderWidth > 0) ? "block" : "none";
        }
        this._syncKeepAwakeVideoYield();
        notifyReady();
      };

      // Live Video -> Foreground Image bridge: keep outgoing video playing until Plane-0 preview cuts in,
      // then invisibly promote the 3840x2160 4K still fMP4 onto `bgMseChannel` underneath!
      if (hadOpenBgMse && this.bgMseChannel.streamKind === "loopVideo" && media.fmp4.previewBlob) {
        if (this._bridgeLiveVideoToStillMse(
          mediaId,
          media.fmp4,
          stillW,
          stillH,
          { fitMode: "fit", fgBox: buildFgBox(media.fmp4.contentRect || null) },
          canvas.backgroundColor || "#000000",
          applyFgRecordState,
          () => {
            this._ensureMediaBlobUrl(mediaId);
            if (record) {
              this._applyForegroundMedia(record, mediaId, 0, onPresented);
            } else {
              notifyReady();
            }
          }
        )) {
          this._syncKeepAwakeVideoYield();
          return true;
        }
      }

      if (!hadOpenBgMse && !this.displayedBgMediaId && this.activeBgMode !== "mse-fg" || this.activeBgSlotIdx !== 0) {
        slotA.videoWidth = stillW;
        slotA.videoHeight = stillH;
        slotA.fgBox = buildFgBox(media.fmp4.contentRect || null);
        this._syncBgSlotElementStyles(slotA);
      } else if (slotA.fgBox && !slotA.fgBox.pinnedCanvasRect && this._appliedCanvasRect) {
        slotA.fgBox.pinnedCanvasRect = { ...this._appliedCanvasRect };
      }
      slotA.el.style.display = "block";

      const commitFgOnUnderlay = (rect) => {
        slotA.videoWidth = stillW;
        slotA.videoHeight = stillH;
        this._displayedBgVideoWidth = stillW;
        this._displayedBgVideoHeight = stillH;
        slotA.fgBox = buildFgBox(rect !== undefined ? rect : (media.fmp4.contentRect || null));
        this._syncBgSlotElementStyles(slotA);
        this._resetBgSlot(slotB, false);
        slotA.el.style.zIndex = "";
        slotA.el.style.display = "block";
        applyFgRecordState();
      };

      const ok = this._pushStillToMseChannel(
        this.bgMseChannel,
        mediaId,
        media.fmp4,
        "0",
        otherBgVisible,
        () => {
          if (!hadOpenBgMse) {
            commitFgOnUnderlay(media.fmp4.contentRect || null);
          }
        },
        () => {
          this._ensureMediaBlobUrl(mediaId);
          if (record) {
            this._applyForegroundMedia(record, mediaId, 0, onPresented);
          } else {
            notifyReady();
          }
        },
        (rect) => {
          if (hadOpenBgMse) {
            commitFgOnUnderlay(rect);
          }
        }
      );
      if (ok) {
        this._syncKeepAwakeVideoYield();
      }
      return ok;
    }

    _applyForegroundMedia(record, mediaId, startEpochMs, onPresented) {
      let notifiedFg = false;
      const notifyFgPresented = () => {
        if (notifiedFg) return;
        notifiedFg = true;
        if (typeof onPresented === "function") onPresented();
      };
      if (!record || (!record.imgEl && !Array.isArray(record.videoEls))) {
        notifyFgPresented();
        return;
      }
      const fgStartEpochMs = (typeof startEpochMs === "number" && Number.isFinite(startEpochMs) && startEpochMs > 0)
        ? startEpochMs
        : 0;
      if (!mediaId) {
        if (record.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg") {
          const isClearFgHold = Boolean(this.state && this.state.clearForeground);
          if (isClearFgHold && this.bgSlots[0]) {
            this._bgBridgeGen = (this._bgBridgeGen || 0) + 1;
            this._hideFreezeCanvas(this.bgFreezeCanvasEl);
            if (this.bgSlots[1] && this.bgSlots[1].bridgePreviewActive) {
              this._resetBgSlot(this.bgSlots[1], false);
            }
            this.bgSlots[0].videoEl.style.display = "none";
            this.bgSlots[0].el.style.display = "none";
          } else {
            this._clearBackgroundElements();
            record.activeMode = "none";
            record.displayedMediaId = "";
            record.displayedMediaSrc = "";
          }
        } else {
          this._releaseRecordMedia(record);
        }
        record.el.style.display = "none";
        this._syncKeepAwakeVideoYield();
        notifyFgPresented();
        return;
      }

      const media = this._resolveMediaEntry(mediaId);
      if (!media || (!media.url && !media.fmp4 && !media.mseVideo)) {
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

        const hasActiveBgMedia = Boolean(
          this.layout && !this.layout.disabled &&
          this.layout.canvas && this.layout.canvas.backgroundImage &&
          !(this.state && this.state.clearBackground)
        );
        // When there is NO background media on this layout, route 4K still fMP4 foreground slides directly
        // onto `this.bgMseChannel` (`SurfaceControl` Plane -1) so Chromecast keeps strictly ONE hardware underlay
        // across the entire show (zero `TextureOwner <-> SurfaceControl` black flashes!).
        if (!this.useHttpMedia && !hasActiveBgMedia && media.fmp4 && !isVideoFileId(mediaId) &&
            this.bgMseChannel && !this.bgMseChannel.failed) {
          if (this._applyUnderlayForegroundStill(record, record.spec, this.layout, mediaId, media, notifyFgPresented)) {
            return;
          }
        }
        if (record.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg") {
          this._clearBackgroundElements();
          record.activeMode = "none";
        }

        // Primary broadcast-grade path for 4K still-image fMP4s (!isVideoFileId):
        // Append pure `moof + mdat` fragments into ONE persistent open `MediaSource` `<video>` stream
        // locked permanently on Android TV's 4K hardware underlay (zero MediaCodec churn, zero plane flicker).
        if (media.fmp4 && !isVideoFileId(mediaId) && record.mseChannel && !record.mseChannel.failed) {
          const otherFgVisible =
            record.el.style.display !== "none" &&
            ((record.activeMode === "image" && record.imgEl && record.imgEl.style.display === "block") ||
             (record.activeMode === "video" && record.activeVideoIdx === 1 && record.videoEls[1].style.display === "block"));
          const hadOpenMse = Boolean(
            record.mseChannel.mediaSource &&
            record.mseChannel.mediaSource.readyState !== "ended" &&
            !otherFgVisible
          );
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
              const mseFgSrcId = media.url || ("mse:" + mediaId);
              record.videoEl = record.videoEls[0];
              record.activeMode = "mse";
              record.activeVideoIdx = 0;
              record.standbyVideoIdx = -1;
              record.displayedMediaSrc = mseFgSrcId;
              record.displayedMediaId = mediaId;
              record.targetMediaSrc = mseFgSrcId;
              record.targetMediaId = mediaId;
              record.lastMediaSrc = mseFgSrcId;
              record.lastMediaId = mediaId;
              record.el.style.display = "block";
              this._hideFreezeCanvas(record.freezeCanvasEl);
              if (record.imgEl && record.imgEl.style.display !== "none") {
                record.imgEl.style.display = "none";
                record.imgEl.removeAttribute("src");
              }
              this._resetVideoElement(record.videoEls[1]);
              this._syncKeepAwakeVideoYield();
              if (!hadOpenMse) {
                notifyFgPresented();
              }
            },
            () => {
              this._ensureMediaBlobUrl(mediaId);
              this._applyForegroundMedia(record, mediaId, fgStartEpochMs, onPresented);
            },
            (rect) => {
              this._commitSlideMseGeometry(record, rect);
              if (hadOpenMse) {
                notifyFgPresented();
              }
            }
          );
          if (ok) {
            this._syncKeepAwakeVideoYield();
            return;
          }
        }

        if (!media.url) {
          media.url = this._ensureMediaBlobUrl(mediaId);
          if (!media.url) return;
        }

        // Real foreground video clips (.mp4/.mov/.webm) or non-MSE fallback:
        if (record.activeMode === "mse") {
          record.activeMode = "video";
          record.activeVideoIdx = 0;
        } else if (record.activeVideoIdx !== 0) {
          record._mseGeomKey = "";
          this._commitSlideMseGeometry(record, null);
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
          if (!shouldLoopFg && fgStartEpochMs > 0) {
            if (activeVid._targetStartEpochMs !== fgStartEpochMs) {
              activeVid._targetStartEpochMs = fgStartEpochMs;
              if (activeVid.readyState >= 1) {
                try { activeVid.currentTime = 0; } catch (_) {}
              }
            }
            this._syncForegroundVideoTime(activeVid, true);
          } else if (activeVid.paused && shouldLoopFg) {
            this._safePlayVideo(activeVid);
          }
          this._syncKeepAwakeVideoYield();
          notifyFgPresented();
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

        // 3. Cold start (first image/video shown when slideImage was empty): load on slot 0
        if (!hasOutgoingFrame) {
          const gen = (record._mediaGen = (record._mediaGen || 0) + 1);
          if (record.imgEl) {
            record.imgEl.style.display = "none";
            record.imgEl.removeAttribute("src");
          }
          this._hideFreezeCanvas(record.freezeCanvasEl);
          this._resetVideoElement(record.videoEls[1]);

          this._yieldKeepAwakeVideoNow();
          record._mseGeomKey = "";
          this._commitSlideMseGeometry(record, null);
          if (record.mseClipEl) record.mseClipEl.style.zIndex = "2";
          const vid = record.videoEls[0];
          this._disarmVideoReadyWait(vid);
          vid.muted = true;
          vid.defaultMuted = true;
          vid.volume = 0;
          vid.loop = shouldLoopFg;
          vid.style.zIndex = "2";
          const holdOutgoing = !this.useHttpMedia && this._hasLiveStageScene();
          vid.style.opacity = holdOutgoing ? "0.004" : "1";
          vid.style.display = "block";
          record.el.style.display = "block";
          if (holdOutgoing) {
            record.standbyVideoIdx = 0;
            record.targetMediaSrc = media.url;
            record.targetMediaId = mediaId;
            this._armVideoFirstFrame(
              vid,
              () => {
                if (record._mediaGen !== gen) return;
                vid.style.opacity = "1";
                record.videoEl = vid;
                record.activeMode = "video";
                record.activeVideoIdx = 0;
                record.standbyVideoIdx = -1;
                record.displayedMediaSrc = media.url;
                record.displayedMediaId = mediaId;
                record.lastMediaSrc = media.url;
                record.lastMediaId = mediaId;
                this._syncKeepAwakeVideoYield();
                notifyFgPresented();
              },
              () => {
                if (record._mediaGen !== gen) return;
                notifyFgPresented();
              },
              this.activeBgSlotIdx >= 0 ? 850 : 0
            );
          } else {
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
          }
          vid._loadedSrc = media.url;
          vid.src = media.url;
          try { vid.load(); } catch (_) {}
          if (!shouldLoopFg) {
            this._attachForegroundVideoClockSync(vid, fgStartEpochMs);
          } else {
            this._safePlayVideo(vid);
          }
          this._syncKeepAwakeVideoYield();
          if (!holdOutgoing) {
            notifyFgPresented();
          }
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
          if (prevIdx === 0 && record.mseClipEl) record.mseClipEl.style.zIndex = "2";
        }
        if (nextIdx === 0) {
          record._mseGeomKey = "";
          this._commitSlideMseGeometry(record, null);
          if (record.mseClipEl) record.mseClipEl.style.zIndex = "1";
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
          if (nextIdx === 0 && record.mseClipEl) record.mseClipEl.style.zIndex = "2";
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
            if (outgoingIdx === 0 && record.mseClipEl) record.mseClipEl.style.zIndex = "1";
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
          notifyFgPresented();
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
            if (!shouldLoopFg) {
              this._attachForegroundVideoClockSync(standbyVid, fgStartEpochMs);
            } else {
              this._safePlayVideo(standbyVid);
            }
            return;
          }
          console.warn("FOHMedia Receiver: Foreground video element error", standbyVid.error);
          this._resetVideoElement(standbyVid);
          if (record.standbyVideoIdx === nextIdx) {
            record.standbyVideoIdx = -1;
          }
          this._syncKeepAwakeVideoYield();
          notifyFgPresented();
        };

        this._armVideoFirstFrame(standbyVid, commitFgSwap, handleFgDecodeFail, 700);
        standbyVid._loadedSrc = media.url;
        standbyVid.src = media.url;
        try { standbyVid.load(); } catch (_) {}
        if (!shouldLoopFg) {
          this._attachForegroundVideoClockSync(standbyVid, fgStartEpochMs);
        } else {
          this._safePlayVideo(standbyVid);
        }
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
            (record.el.style.display !== "none" &&
             ((record.imgEl.style.display === "block" && record.imgEl.complete && record.imgEl.naturalWidth > 0) ||
              ((record.activeMode === "video" || record.activeMode === "mse") && record.activeVideoIdx >= 0))) ||
            (!this.useHttpMedia && this._hasLiveStageScene());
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
            notifyFgPresented();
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
          notifyFgPresented();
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
        if (this._pendingScene && !this._pendingScene.awaitingStatePair &&
            (mediaId === this._pendingScene.bgId || mediaId === this._pendingScene.fgId)) {
          this._refreshPendingSceneSafetyTimer(this._pendingScene, 1200);
        }
      }

      if (entry.received >= entry.total) {
        this.pendingMediaChunks.delete(mediaId);
        const decodeGen = (this._mediaDecodeGen.get(mediaId) || 0) + 1;
        this._mediaDecodeGen.set(mediaId, decodeGen);
        const chunksSnapshot = entry.b64Chunks;
        const mimeSnapshot = entry.mimeType;

        try {
          const pendingSceneBgId = (this._pendingScene && (this._pendingScene.bgId ||
            (this._pendingScene.layoutMsg && this._pendingScene.layoutMsg.canvas && this._pendingScene.layoutMsg.canvas.backgroundImage))) || "";
          const pendingSceneFgId = (this._pendingScene && (this._pendingScene.fgId ||
            (this._pendingScene.stateMsg && this._pendingScene.stateMsg.foregroundImage))) || "";
          const pendingBgId = pendingSceneBgId ||
            ((this._pendingLayoutMsg && this._pendingLayoutMsg.canvas && this._pendingLayoutMsg.canvas.backgroundImage) || "");
          const activeBgId = pendingBgId || (this.layout && this.layout.canvas && this.layout.canvas.backgroundImage) || "";
          const activeFgId = pendingSceneFgId || (this.state && this.state.foregroundImage) || "";
          const canUseMse = (typeof MediaSource === "function");
          const isStillMp4 = (mimeSnapshot === "video/mp4" && !isVideoFileId(mediaId) && canUseMse);
          // Remux Cast `.mp4` videos into closed-GOP MSE fragments AT UPLOAD / PREFETCH TIME (while the stage is
          // idle on the current slide) so clicking from an Image deck to a prefetched Video deck has 0 ms remux
          // latency and 0 V8 GC pressure during playback startup!
          const isCastMseMp4 = (!this.useHttpMedia && mimeSnapshot === "video/mp4" && isVideoFileId(mediaId) &&
                                canUseMse && this.bgMseChannel && !this.bgMseChannel.failed);

          let blob = null;
          let blobUrl = "";
          let rawByteLen = 0;
          let fmp4 = null;
          let mseVideo = null;
          let accountedBytes = 0;

          if (isStillMp4 || isCastMseMp4) {
            // Single-pass Base64 -> Uint8Array decode (progressively freeing Base64 strings) with ZERO duplicate Blob allocation!
            let rawBytes = await decodeBase64ChunksToUint8Array(chunksSnapshot, true);
            rawByteLen = rawBytes.byteLength;
            if (isStillMp4 && rawByteLen > 64 && rawByteLen <= 4 * 1024 * 1024) {
              fmp4 = parseFmp4Segments(rawBytes);
              accountedBytes = rawByteLen;
            } else if (isCastMseMp4 && rawByteLen > 64 && rawByteLen <= 48 * 1024 * 1024) {
              mseVideo = parseMseLoopVideoAsset(rawBytes);
              accountedBytes = mseVideo ? (mseVideo.totalBytes || rawByteLen) : rawByteLen;
            }
            if (!fmp4 && !mseVideo) {
              blob = new Blob([rawBytes], { type: mimeSnapshot });
              blobUrl = URL.createObjectURL(blob);
              accountedBytes = blob.size;
            }
            rawBytes = null;
          } else {
            // PNGs, JPEGs, WebMs, and non-looping foreground video clips keep strictly ONE Blob copy in RAM.
            blob = await decodeBase64ChunksToBlob(chunksSnapshot, mimeSnapshot, true);
            rawByteLen = blob.size;
            blobUrl = URL.createObjectURL(blob);
            accountedBytes = blob.size;
          }

          if (this._mediaDecodeGen.get(mediaId) !== decodeGen) {
            if (blobUrl) URL.revokeObjectURL(blobUrl);
            return; // Superseded by a newer upload of the same mediaId
          }

          const existing = this.mediaBlobs.get(mediaId);
          if (existing && existing.blobSize === rawByteLen && existing.mimeType === mimeSnapshot) {
            if (blobUrl) URL.revokeObjectURL(blobUrl);
            if (fmp4 && !existing.fmp4) existing.fmp4 = fmp4;
            if (mseVideo && !existing.mseVideo) existing.mseVideo = mseVideo;
            this.mediaBlobs.delete(mediaId);
            this.mediaBlobs.set(mediaId, existing);
          } else {
            if (existing) {
              if (existing.url) URL.revokeObjectURL(existing.url);
              this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - (existing.size || 0));
              this.mediaBlobs.delete(mediaId);
            }
            this.mediaBlobs.set(mediaId, {
              url: blobUrl,
              blob,
              mimeType: mimeSnapshot,
              blobSize: rawByteLen,
              size: accountedBytes,
              fmp4,
              mseVideo
            });
            this.mediaBlobTotalBytes += accountedBytes;
          }

          const kMaxEntries = 24;
          const kMaxBlobBytes = 160 * 1024 * 1024;
          if (this.mediaBlobs.size > kMaxEntries || this.mediaBlobTotalBytes > kMaxBlobBytes) {
            for (const [key, info] of this.mediaBlobs.entries()) {
              if (this.mediaBlobs.size <= kMaxEntries && this.mediaBlobTotalBytes <= kMaxBlobBytes) break;
              if (key === mediaId || key === activeBgId || key === activeFgId) continue;
              if (info.url) URL.revokeObjectURL(info.url);
              this.mediaBlobTotalBytes = Math.max(0, this.mediaBlobTotalBytes - (info.size || 0));
              this.mediaBlobs.delete(key);
            }
          }

          // Refresh any pending scene, pending layout, or active background / slideImage elements referencing this mediaId
          if (this._pendingScene && !this._pendingScene.awaitingStatePair &&
              (mediaId === this._pendingScene.bgId || mediaId === this._pendingScene.fgId)) {
            this._refreshPendingSceneSafetyTimer(this._pendingScene, 1100);
            this._drivePendingScenePreload(this._pendingScene);
            return;
          }
          if (this._pendingLayoutMsg && !this._pendingLayoutMsg.disabled && pendingBgId === mediaId) {
            const bgCleared = Boolean(this.state && this.state.clearBackground);
            this._applyBackgroundMedia(pendingBgId, bgCleared, () => {
              this._flushPendingSceneCommit(true);
            });
          } else if (this.layout && !this.layout.disabled && activeBgId === mediaId) {
            const bgCleared = Boolean(this.state && this.state.clearBackground);
            this._applyBackgroundMedia(activeBgId, bgCleared, () => {
              this._unpinBgGeometry();
            });
          }
          if (activeFgId === mediaId) {
            const fgCleared = Boolean(this.state && this.state.clearForeground);
            if (!fgCleared) {
              const fgEpoch = (this.state && Number(this.state.foregroundMediaStartEpochMs)) || 0;
              for (const record of this.widgetDomMap.values()) {
                if (record.spec.kind === "slideImage") {
                  this._applyForegroundMedia(record, activeFgId, fgEpoch);
                }
              }
            }
          }
        } catch (err) {
          console.warn("FOHMedia Receiver: Failed to decode media", mediaId, err);
        }
      }
    }

    _handleIncomingLayoutMessage(layoutMsg) {
      this._ensureCanvasLayers();
      const canvas = (layoutMsg && layoutMsg.canvas) || {};
      if (canvas.backgroundImage && canvas.backgroundMediaRev) {
        this._rememberMediaRev(canvas.backgroundImage, canvas.backgroundMediaRev);
      }

      // Chromecast ready-gated atomic deck cut:
      // Pair incoming `layout` + `state` and keep the ENTIRE outgoing slide deck live and untouched
      // until the incoming deck's background and/or foreground media has arrived and decoded Frame 0.
      if (!this.useHttpMedia && layoutMsg && !layoutMsg.disabled && this._hasLiveStageScene()) {
        this._cancelPendingSceneCommit();
        const gen = (this._pendingSceneGen = (this._pendingSceneGen || 0) + 1);
        const now = performance.now();
        const scene = {
          gen,
          layoutMsg,
          stateMsg: null,
          awaitingStatePair: true,
          pairTimer: null,
          safetyTimer: null,
          hardDeadlineMs: now + 5500,
          bgId: "",
          bgFitMode: "fill",
          slideImgSpec: null,
          fgId: "",
          bgStarted: false,
          fgStarted: false,
          bgReady: false,
          fgReady: false
        };
        this._pendingScene = scene;
        scene.pairTimer = setTimeout(() => {
          if (this._pendingScene === scene && scene.awaitingStatePair) {
            this._beginPendingScenePreload(scene);
          }
        }, 24);
        return;
      }

      const nextBgId = (layoutMsg && !layoutMsg.disabled) ? (canvas.backgroundImage || "") : "";
      const nextBgFitMode = (layoutMsg && !layoutMsg.disabled && canvas.backgroundFitMode === "fit") ? "fit" : "fill";
      this._targetBgFitMode = nextBgFitMode;
      const clearBg = Boolean(this.state && this.state.clearBackground);
      const hasVisibleOutgoingBg =
        Boolean(this.displayedBgMediaId) &&
        !clearBg &&
        this.canvasEl &&
        this.canvasEl.style.display !== "none";

      // Web Display cross-deck background hold:
      // Hold outgoing `#stage-canvas` geometry & widgets untouched until incoming background presents Frame 0.
      if (hasVisibleOutgoingBg && nextBgId && nextBgId !== this.displayedBgMediaId) {
        this._cancelPendingSceneCommit();
        this._pendingLayoutMsg = layoutMsg;
        const isCachedBg = Boolean(this._resolveMediaEntry(nextBgId));
        this._pendingSceneTimer = setTimeout(() => {
          this._flushPendingSceneCommit(false);
        }, isCachedBg ? 650 : 900);
        this._applyBackgroundMedia(nextBgId, clearBg, () => {
          this._flushPendingSceneCommit(true);
        });
        return;
      }

      this._cancelPendingSceneCommit();
      this._unpinBgGeometry();
      this._applyLayout(layoutMsg, false);
      if (this.state) {
        this._applyState(this.state, false);
      }
    }

    _handleIncomingStateMessage(stateMsg) {
      if (stateMsg && stateMsg.foregroundImage && stateMsg.foregroundMediaRev) {
        this._rememberMediaRev(stateMsg.foregroundImage, stateMsg.foregroundMediaRev);
      }
      if (stateMsg && Array.isArray(stateMsg.timers)) {
        this.timersById.clear();
        for (const t of stateMsg.timers) {
          if (t && t.id) this.timersById.set(t.id, t);
        }
      }

      if (this._pendingScene) {
        const scene = this._pendingScene;
        scene.stateMsg = stateMsg;
        if (Boolean(stateMsg && (stateMsg.clearBackground || stateMsg.clearForeground))) {
          this._commitPendingScene(true);
          return;
        }
        if (scene.awaitingStatePair) {
          this._beginPendingScenePreload(scene);
        } else {
          // Newer state arrived while waiting on pending deck preload: re-evaluate required media cleanly
          const prevBgId = scene.bgId;
          const prevFgId = scene.fgId;
          const effLayout = scene.layoutMsg || this.layout;
          const widgets = (effLayout && Array.isArray(effLayout.widgets)) ? effLayout.widgets : [];
          let slideImgSpec = null;
          for (const w of widgets) {
            if (w && w.kind === "slideImage") { slideImgSpec = w; break; }
          }
          const nextFgId = (slideImgSpec && stateMsg && !stateMsg.clearForeground) ? (stateMsg.foregroundImage || "") : "";
          if (nextFgId !== prevFgId || !prevBgId) {
            scene.fgId = nextFgId;
            scene.slideImgSpec = slideImgSpec;
            scene.fgStarted = false;
            scene.fgReady = !nextFgId;
          }
          this._drivePendingScenePreload(scene);
        }
        return;
      }

      if (this._pendingLayoutMsg) {
        this.state = stateMsg;
        if (Boolean(stateMsg.clearBackground)) {
          this._flushPendingSceneCommit(true);
        }
        return;
      }

      // Chromecast intra-deck state updates requiring a new foreground image/video:
      // Hold outgoing slide text/frame until incoming foreground media decodes Frame 0 so mixed decks cut atomically.
      if (!this.useHttpMedia && stateMsg && !stateMsg.clearForeground &&
          stateMsg.foregroundImage && this._hasLiveStageScene()) {
        let slideRec = null;
        for (const rec of this.widgetDomMap.values()) {
          if (rec && rec.spec && rec.spec.kind === "slideImage") {
            slideRec = rec;
            break;
          }
        }
        if (slideRec && slideRec.displayedMediaId !== stateMsg.foregroundImage) {
          const gen = (this._pendingSceneGen = (this._pendingSceneGen || 0) + 1);
          const now = performance.now();
          const scene = {
            gen,
            layoutMsg: null,
            stateMsg,
            awaitingStatePair: false,
            pairTimer: null,
            safetyTimer: null,
            hardDeadlineMs: now + 5500,
            bgId: "",
            bgFitMode: this._displayedBgFitMode,
            slideImgSpec: slideRec.spec,
            fgId: stateMsg.foregroundImage,
            bgStarted: false,
            fgStarted: false,
            bgReady: true,
            fgReady: false
          };
          this._pendingScene = scene;
          const fgCached = Boolean(this._resolveMediaEntry(scene.fgId));
          this._refreshPendingSceneSafetyTimer(scene, fgCached ? 950 : 2400);
          this._drivePendingScenePreload(scene);
          return;
        }
      }

      this._applyState(stateMsg, false);
    }

    _createSlideImageWidgetRecord(w, zIdx, targetLayerEl, deferBorder) {
      const objFit = w.fitMode === "fill" ? "cover" : (w.fitMode === "stretch" ? "fill" : "contain");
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
      if (!deferBorder && w.borderWidth > 0) {
        el.style.border = `${scaledPx(w.borderWidth)} solid ${w.borderColor || "#ffffff"}`;
      }

      const mseClipEl = document.createElement("div");
      mseClipEl.className = "stage-slide-mse-clip";
      mseClipEl.style.cssText = "position:absolute;left:0%;top:0%;width:100%;height:100%;overflow:hidden;z-index:2;pointer-events:none;";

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

      mseClipEl.appendChild(videoA);
      el.appendChild(mseClipEl);
      el.appendChild(videoB);
      el.appendChild(freezeCanvas);
      el.appendChild(img);
      targetLayerEl.appendChild(el);
      const record = {
        spec: w,
        el,
        innerEl: el,
        mseClipEl,
        imgEl: img,
        videoEl: videoA,
        videoEls: [videoA, videoB],
        mseChannel: this.useHttpMedia ? null : this._createMseChannel(videoA, mseClipEl),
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
        _mseGeomKey: "",
        _mediaGen: 0,
        _imgGen: 0
      };
      this.widgetDomMap.set(w.id, record);
      return record;
    }

    _applyLayout(layoutMsg, skipBgMedia) {
      this._ensureCanvasLayers();
      this.layout = layoutMsg;
      const canvas = layoutMsg.canvas || {};
      if (canvas.backgroundImage && canvas.backgroundMediaRev) {
        this._rememberMediaRev(canvas.backgroundImage, canvas.backgroundMediaRev);
      }
      const nextBgFitMode = (!layoutMsg.disabled && canvas.backgroundFitMode === "fit") ? "fit" : "fill";
      this._targetBgFitMode = nextBgFitMode;
      if (!this._pinnedBgViewportRect) {
        this._displayedBgFitMode = nextBgFitMode;
      }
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
      if (this.timersLayerEl) {
        this.timersLayerEl.textContent = "";
      }
      this.widgetDomMap.clear();
      this.timerDomEntries = [];
      this._syncTimerLoopState();

      if (layoutMsg.disabled) {
        this._applyBackgroundMedia("", false);
        return;
      }

      // Layer 1: Unified Background Layer (bgSlotA / bgSlotB, z-index: 0)
      const bgMediaId = canvas.backgroundImage || "";
      if (!skipBgMedia) {
        if (bgMediaId) {
          this._yieldKeepAwakeVideoNow();
        }
        const bgCleared = Boolean(this.state && this.state.clearBackground);
        this._applyBackgroundMedia(bgMediaId, bgCleared);
      }

      // Layer 2 (Foreground: .stage-widgets-layer) vs Layer 3 (Timers: .stage-timers-layer)
      const fgTargetEl = this.widgetsLayerEl || this.canvasEl;
      const timersTargetEl = this.timersLayerEl || fgTargetEl;
      let minFgZ = 0;
      let minTimerZ = 0;
      for (const w of widgets) {
        if (!w || typeof w.z !== "number") continue;
        if (w.kind === "timer") {
          if (w.z < minTimerZ) minTimerZ = w.z;
        } else if (w.z < minFgZ) {
          minFgZ = w.z;
        }
      }
      const fgZOffset = 1 - minFgZ;       // Foreground widgets stay at z-index >= 1 above background (z-index 0)
      const timerZOffset = 6000 - minTimerZ; // Timers Layer sits above Foreground Layer and below underlay locks (9998)

      for (const w of widgets) {
        const isTimer = (w.kind === "timer");
        const rawZ = (typeof w.z === "number") ? w.z : 0;
        const zIdx = String(rawZ + (isTimer ? timerZOffset : fgZOffset));
        const targetLayerEl = isTimer ? timersTargetEl : fgTargetEl;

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
            if (preservedSlideRecord.videoEls[1]) {
              preservedSlideRecord.videoEls[1].style.objectFit = objFit;
            }
            if (preservedSlideRecord.imgEl) {
              preservedSlideRecord.imgEl.style.objectFit = objFit;
            }
            preservedSlideRecord.spec = w;
            preservedSlideRecord._mseGeomKey = "";
            this._commitSlideMseGeometry(
              preservedSlideRecord,
              preservedSlideRecord.activeMode === "mse" && preservedSlideRecord.mseChannel
                ? preservedSlideRecord.mseChannel.activeContentRect
                : null
            );
            this.widgetDomMap.set(w.id, preservedSlideRecord);
            preservedSlideRecord = null;
            continue;
          }

          this._createSlideImageWidgetRecord(w, zIdx, targetLayerEl, false);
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
          targetLayerEl.appendChild(el);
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
        targetLayerEl.appendChild(el);

        const record = { spec: w, el, innerEl: inner, lastRenderedText: null };
        this.widgetDomMap.set(w.id, record);
        if (w.kind === "timer") {
          this.timerDomEntries.push(record);
        }
      }
      this._syncTimerLoopState();
    }

    _applyState(stateMsg, skipBgMedia, skipFgIfAlreadyReady) {
      this.state = stateMsg;
      if (stateMsg && stateMsg.foregroundImage && stateMsg.foregroundMediaRev) {
        this._rememberMediaRev(stateMsg.foregroundImage, stateMsg.foregroundMediaRev);
      }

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
      if (!skipBgMedia) {
        this._applyBackgroundMedia(canvas.backgroundImage || "", clearBg);
      }

      if (this.widgetsLayerEl) {
        this.widgetsLayerEl.style.visibility = clearFg ? "hidden" : "";
      }

      for (const record of this.widgetDomMap.values()) {
        const kind = record.spec.kind;
        if (kind === "timer") {
          continue;
        }
        record.el.style.visibility = clearFg ? "hidden" : "";
        switch (kind) {
          case "slideImage": {
            if (record.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg" && this.bgSlots[0] && this.bgSlots[0].fgBox) {
              this.bgSlots[0].fgBox.x = record.spec.x || 0;
              this.bgSlots[0].fgBox.y = record.spec.y || 0;
              this.bgSlots[0].fgBox.w = record.spec.w > 0 ? record.spec.w : this.canvasWidth;
              this.bgSlots[0].fgBox.h = record.spec.h > 0 ? record.spec.h : this.canvasHeight;
              this.bgSlots[0].fgBox.fitMode = record.spec.fitMode || "fit";
              this.bgSlots[0].fgBox.cornerRadius = record.spec.cornerRadius > 0 ? record.spec.cornerRadius : 0;
              this.bgSlots[0].fgBox.canvasW = this.canvasWidth;
              this.bgSlots[0].fgBox.canvasH = this.canvasHeight;
              this.bgSlots[0].fgBox.opaqueBlackStage = !(record.spec.borderWidth > 0) && this._isOpaqueBlackLayoutCanvas(this.layout, clearBg);
              this._syncBgSlotElementStyles(this.bgSlots[0]);
            } else if (record.activeMode === "mse" && record.mseChannel) {
              this._commitSlideMseGeometry(record, record.mseChannel.activeContentRect);
            }
            const mediaId = clearFg ? "" : (stateMsg.foregroundImage || "");
            if (skipFgIfAlreadyReady && mediaId && record.displayedMediaId === mediaId &&
                (record.el.style.display !== "none" ||
                 (record.activeMode === "underlay-mse" && this.activeBgMode === "mse-fg" &&
                  this.bgSlots[0] && this.bgSlots[0].el.style.display !== "none"))) {
              break;
            }
            const fgStartEpochMs = clearFg ? 0 : (Number(stateMsg.foregroundMediaStartEpochMs) || 0);
            this._applyForegroundMedia(record, mediaId, fgStartEpochMs);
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
            record.el.style.visibility = (!clearFg && txt) ? "" : "hidden";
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
        renderer.resumeBlockedVideos();
        const el = document.documentElement;
        if (el.requestFullscreen) el.requestFullscreen().catch(() => {});
        else if (el.webkitRequestFullscreen) el.webkitRequestFullscreen();
      });
      document.addEventListener("fullscreenchange", updateFullscreenBtn);
      document.addEventListener("webkitfullscreenchange", updateFullscreenBtn);
      window.addEventListener("pointerdown", () => {
        renderer.resumeBlockedVideos();
        updateFullscreenBtn();
      });
      window.addEventListener("keydown", () => {
        renderer.resumeBlockedVideos();
      });
      window.addEventListener("mousemove", updateFullscreenBtn);
      updateFullscreenBtn();
    }

    const suppressOverlay =
      params.get("headless") === "1" ||
      params.get("obs") === "1" ||
      Boolean(window.obsstudio);
    renderer.enableHttpMediaMode({ suppressAutoplayOverlay: suppressOverlay });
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

    function handleTabWake() {
      if (document.visibilityState && document.visibilityState !== "visible") {
        return;
      }
      renderer.onPageVisible();
      if (activeSocket && activeSocket.readyState === WebSocket.OPEN) {
        const resyncHello = Object.assign({}, renderer.getHelloPayload(), { resync: true });
        try { activeSocket.send(JSON.stringify(resyncHello)); } catch (_) {}
      } else if (activeScreen && (!activeSocket || activeSocket.readyState === WebSocket.CLOSED)) {
        backoffMs = 250;
        connectToScreen(activeScreen);
      }
    }
    document.addEventListener("visibilitychange", handleTabWake);
    window.addEventListener("pageshow", handleTabWake);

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
              renderer.resumeBlockedVideos();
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

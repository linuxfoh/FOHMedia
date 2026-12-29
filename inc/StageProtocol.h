#pragma once

#include <QByteArray>
#include <QColor>
#include <QFile>
#include <QJsonObject>
#include <QList>
#include <QString>

#include "FontFileResolver.h"
#include "SlideLayout.h"

namespace StageProtocol {

struct FontSpec {
    QString family;
    bool bold = false;
    bool italic = false;

    bool operator==(const FontSpec& other) const {
        return family.compare(other.family, Qt::CaseInsensitive) == 0 &&
               bold == other.bold &&
               italic == other.italic;
    }
};

/// Pre-serialized layout snapshot shared by N Chromecasts and M Web/Tablet viewers (zero duplicate encoding).
struct LayoutPayload {
    QString layoutName;
    QByteArray compactJsonUtf8;
    QList<FontSpec> requiredFonts;
    bool hasSlideImageWidget = false;
    QString backgroundImage;

    bool isValid() const { return !compactJsonUtf8.isEmpty(); }
};

/// Streaming CastV2 media descriptor: holds either a disk file reference (zero multi-MB RAM readAll)
/// or small in-memory re-encoded image bytes, and produces 42 KiB -> ~56 KiB JSON `media_chunk` slices on demand.
struct PreparedCastMedia {
    static constexpr qsizetype kRawChunkBytes = 42 * 1024;

    QString mediaId;
    QString mimeType;
    QString diskFilePath;
    QByteArray inMemoryBytes;
    qint64 totalRawBytes = 0;
    int totalChunks = 0;
    QByteArray jsonPrefixUtf8;

    bool isValid() const { return totalRawBytes > 0 && totalChunks > 0 && !mimeType.isEmpty(); }
    bool isDiskBacked() const { return !diskFilePath.isEmpty(); }

    /// Build a single `media_chunk` UTF-8 JSON payload for `chunkIndex` in `[0, totalChunks)`.
    QByteArray buildChunkPayload(int chunkIndex, QFile* reusableOpenFile = nullptr) const;
};

/// Shared 3-sample minimum-RTT NTP-lite clock sync tracker (used identically by CastV2 and WebSocket).
struct ClockSyncTracker {
    static constexpr int kTargetSamples = 3;

    int seq = 0;
    int samplesReceived = 0;
    bool inFlight = false;
    double bestRttMs = 1e9;
    double bestEpochAtPerfZero = 0.0;

    void reset();
    QJsonObject beginNextPing(qint64 hostNowEpochMs);
    /// Processes an incoming `time_sync_ack`. Sets `outAccepted=true` if seq matched;
    /// returns true when all kTargetSamples are complete and anchor is ready to send.
    bool processAck(const QJsonObject& ackObj, qint64 hostNowEpochMs, bool& outAccepted);
    QJsonObject buildAnchorMessage() const;
};

QString toCssColor(const QColor& c);
bool isBuiltinOrGenericFont(const QString& family);
bool isVideoFilePath(const QString& path);
/// Inspect ISO-BMFF boxes of an `.mp4`/`.m4v` file to verify an 8-bit 4:2:0 H.264 (`avcC`) track within `maxLevelIdc`.
bool isCastCompatibleAvcMp4(const QString& mp4Path, int maxLevelIdc = 52);
QByteArray serializeCompactJson(const QJsonObject& obj);

/// Build the layout JSON object and collect referenced fonts.
QJsonObject buildLayoutObject(const SlideLayout& layout,
                              const QString& layoutName,
                              bool disabled,
                              QList<FontSpec>& outFonts,
                              const QString& backgroundOverride = QString());

/// Build a pre-serialized LayoutPayload once for fan-out across Chromecasts + Web viewers.
LayoutPayload buildLayoutPayload(const SlideLayout& layout,
                                 const QString& layoutName,
                                 bool disabled = false,
                                 const QString& backgroundOverride = QString());

/// Pre-serialize all `font_chunk` UTF-8 JSON payloads for a resolved font once.
QList<QByteArray> buildFontChunkPayloads(const ResolvedFont& resolved);

/// Thread-safe: prepare a streaming Cast media descriptor without loading multi-MB video files into host RAM.
PreparedCastMedia prepareCastMediaSource(const QString& mediaId,
                                         const QString& filePath,
                                         int maxDim = 3840,
                                         bool cover16x9 = false);

/// Thread-safe: prepare an image or video asset into `media_chunk` UTF-8 JSON payloads for CastV2:
/// - Opaque still images encode once to a disk-cached H.264 `.mp4` (`video/mp4`) capped within
///   the 16:9 UHD hardware decoder envelope (`<= 3840x2160`, H.264 Level <= 5.1) so Chromecast /
///   Google TV renders them on the native 4K hardware `<video>` plane without Level 6.0 rejections.
///   When `cover16x9` is true (full-bleed backgrounds), non-16:9 images center-crop to 16:9 first
///   so 3:2 / 4:3 photos render at full 1:1 `3840x2160` sharpness matching `PreserveAspectCrop`.
/// - Translucent-alpha images stay lossless `image/png` (raw disk passthrough when unscaled).
/// - Videos stream directly when Cast-compatible (`.mp4`/`.m4v` 8-bit H.264 Level <= 5.2 or `.webm`, <= 48 MiB, `maxDim >= 3840`),
///   or transcode once to a disk-cached silent VBR H.264 `.mp4` sized to fit Chromecast RAM.
QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim = 3840,
                                          bool cover16x9 = false);

/// Asynchronously pre-encode or pre-transcode `filePathOrMediaId` into the persistent Cast MP4
/// disk cache on a low-priority single-worker background pool so `.mov` videos and 4K images
/// are already cached on disk before live presentation reaches them.
void prewarmCastMediaCacheAsync(const QString& filePathOrMediaId,
                                int maxDim = 0,
                                bool cover16x9 = false);

/// Enable/disable background editor Cast disk-cache pre-warming (automatically disabled on pure
/// native-display setups with zero Chromecast screens configured so 100% of CPU/GPU stays dedicated to native output).
void setCastPrewarmEnabled(bool enabled);
bool isCastPrewarmEnabled();

/// Sync active `chromecastMaxImageDim` so background pre-warming builds the exact configured target resolution.
void setCastPrewarmMaxDim(int maxDim);
int castPrewarmMaxDim();

} // namespace StageProtocol

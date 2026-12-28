#pragma once

#include <QByteArray>
#include <QColor>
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

/// Thread-safe: prepare an image or video asset into `media_chunk` UTF-8 JSON payloads for CastV2:
/// - Opaque still images encode once to a disk-cached H.264 `.mp4` (`video/mp4`) capped within
///   the 16:9 UHD hardware decoder envelope (`<= 3840x2160`, H.264 Level <= 5.1) so Chromecast /
///   Google TV renders them on the native 4K hardware `<video>` plane without Level 6.0 rejections.
///   When `cover16x9` is true (full-bleed backgrounds), non-16:9 images center-crop to 16:9 first
///   so 3:2 / 4:3 photos render at full 1:1 `3840x2160` sharpness matching `PreserveAspectCrop`.
/// - Translucent-alpha images stay lossless `image/png` (raw disk passthrough when unscaled).
/// - Videos stream directly when Cast-compatible (`.mp4`/`.m4v`/`.webm`, <= 48 MiB, `maxDim >= 3840`),
///   or transcode once to a disk-cached silent VBR H.264 `.mp4` sized to fit Chromecast RAM.
QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim = 3840,
                                          bool cover16x9 = false);

/// Asynchronously pre-encode or pre-transcode `filePathOrMediaId` into the persistent Cast MP4
/// disk cache on a low-priority single-worker background pool so `.mov` videos and 4K images
/// are already cached on disk before live presentation reaches them.
void prewarmCastMediaCacheAsync(const QString& filePathOrMediaId,
                                int maxDim = 3840,
                                bool cover16x9 = false);

/// Enable/disable background editor Cast disk-cache pre-warming (automatically disabled on pure
/// native-display setups with zero Chromecast screens configured so 100% of CPU/GPU stays dedicated to native output).
void setCastPrewarmEnabled(bool enabled);
bool isCastPrewarmEnabled();

} // namespace StageProtocol

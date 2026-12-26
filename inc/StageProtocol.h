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
QByteArray serializeCompactJson(const QJsonObject& obj);

/// Build the layout JSON object and collect referenced fonts.
QJsonObject buildLayoutObject(const SlideLayout& layout,
                              const QString& layoutName,
                              bool disabled,
                              QList<FontSpec>& outFonts);

/// Build a pre-serialized LayoutPayload once for fan-out across Chromecasts + Web viewers.
LayoutPayload buildLayoutPayload(const SlideLayout& layout,
                                 const QString& layoutName,
                                 bool disabled = false);

/// Pre-serialize all `font_chunk` UTF-8 JSON payloads for a resolved font once.
QList<QByteArray> buildFontChunkPayloads(const ResolvedFont& resolved);

/// Thread-safe: load, optionally downscale, encode (JPEG opaque / PNG alpha or lossless), and base64-chunk
/// an image file into `media_chunk` UTF-8 JSON payloads for Cast V2 delivery.
QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim = 1280,
                                          int jpegQuality = 95,
                                          bool forceLosslessPng = false);

} // namespace StageProtocol

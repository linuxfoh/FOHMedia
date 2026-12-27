#include "../inc/StageProtocol.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <algorithm>

namespace StageProtocol {

QString toCssColor(const QColor& c) {
    if (!c.isValid()) {
        return QStringLiteral("rgba(255, 255, 255, 1)");
    }
    const double alpha = static_cast<double>(c.alpha()) / 255.0;
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(c.red())
        .arg(c.green())
        .arg(c.blue())
        .arg(alpha, 0, 'f', 4);
}

bool isBuiltinOrGenericFont(const QString& family) {
    const QString lower = family.trimmed().toLower();
    static const QSet<QString> kBuiltins = {
        QStringLiteral("arial"),
        QStringLiteral("helvetica"),
        QStringLiteral("helvetica neue"),
        QStringLiteral("roboto"),
        QStringLiteral("noto sans"),
        QStringLiteral("sans"),
        QStringLiteral("sans-serif"),
        QStringLiteral("serif"),
        QStringLiteral("monospace"),
        QStringLiteral("courier"),
        QStringLiteral("courier new"),
        QStringLiteral("times"),
        QStringLiteral("times new roman"),
        QStringLiteral("georgia"),
        QStringLiteral("system-ui"),
        QStringLiteral(".applesystemuifont")
    };
    return kBuiltins.contains(lower);
}

QByteArray serializeCompactJson(const QJsonObject& obj) {
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

QJsonObject buildLayoutObject(const SlideLayout& layout,
                              const QString& layoutName,
                              bool disabled,
                              QList<FontSpec>& outFonts) {
    outFonts.clear();
    auto trackFont = [&](const QString& family, bool bold, bool italic) {
        const QString trimmed = family.trimmed();
        if (trimmed.isEmpty()) return;
        FontSpec spec{trimmed, bold, italic};
        if (!outFonts.contains(spec)) {
            outFonts.append(spec);
        }
    };

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("layout");
    msg[QStringLiteral("layoutName")] = layoutName;
    msg[QStringLiteral("disabled")] = disabled;

    QJsonObject canvas;
    canvas[QStringLiteral("width")] = layout.width > 0 ? layout.width : 1920;
    canvas[QStringLiteral("height")] = layout.height > 0 ? layout.height : 1080;
    canvas[QStringLiteral("backgroundColor")] = disabled
        ? QStringLiteral("rgba(0, 0, 0, 1)")
        : toCssColor(layout.backgroundColor);
    canvas[QStringLiteral("backgroundImage")] = disabled ? QString() : layout.backgroundImage;
    msg[QStringLiteral("canvas")] = canvas;

    QJsonArray widgets;
    if (!disabled) {
        // 0. Slide Image widget (optional)
        if (layout.hasSlideImage) {
            QJsonObject w;
            w[QStringLiteral("id")] = QStringLiteral("slideImage");
            w[QStringLiteral("kind")] = QStringLiteral("slideImage");
            w[QStringLiteral("x")] = layout.slideImageBounds.x();
            w[QStringLiteral("y")] = layout.slideImageBounds.y();
            w[QStringLiteral("w")] = layout.slideImageBounds.width();
            w[QStringLiteral("h")] = layout.slideImageBounds.height();
            w[QStringLiteral("z")] = layout.slideImageZOrder;
            w[QStringLiteral("fitMode")] = layout.slideImageFitMode.isEmpty()
                ? QStringLiteral("fit") : layout.slideImageFitMode;
            w[QStringLiteral("cornerRadius")] = layout.slideImageCornerRadius;
            w[QStringLiteral("borderWidth")] = layout.slideImageBorderWidth;
            w[QStringLiteral("borderColor")] = toCssColor(layout.slideImageBorderColor);
            widgets.append(w);
        }

        // 1. Main Text widget (optional, default enabled)
        if (layout.hasMainText) {
            const QString fam = layout.fontFamily.isEmpty() ? QStringLiteral("Bebas Neue") : layout.fontFamily;
            trackFont(fam, layout.isBold, layout.isItalic);

            QJsonObject w;
            w[QStringLiteral("id")] = QStringLiteral("mainText");
            w[QStringLiteral("kind")] = QStringLiteral("mainText");
            w[QStringLiteral("x")] = layout.textBounds.x();
            w[QStringLiteral("y")] = layout.textBounds.y();
            w[QStringLiteral("w")] = layout.textBounds.width();
            w[QStringLiteral("h")] = layout.textBounds.height();
            w[QStringLiteral("z")] = layout.mainTextZOrder;
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = layout.fontSize > 0 ? layout.fontSize : 90;
            w[QStringLiteral("fontColor")] = toCssColor(layout.fontColor);
            w[QStringLiteral("bold")] = layout.isBold;
            w[QStringLiteral("italic")] = layout.isItalic;
            w[QStringLiteral("allCaps")] = layout.allCaps;
            w[QStringLiteral("alignment")] = static_cast<int>(layout.alignment);
            w[QStringLiteral("shadowEnabled")] = layout.shadowEnabled;
            w[QStringLiteral("shadowColor")] = toCssColor(layout.shadowColor);
            w[QStringLiteral("shadowBlur")] = layout.shadowBlur;
            w[QStringLiteral("shadowOffsetX")] = layout.shadowOffsetX;
            w[QStringLiteral("shadowOffsetY")] = layout.shadowOffsetY;
            widgets.append(w);
        }

        // 2. Next Text widget (optional)
        if (layout.hasNextText) {
            const QString fam = layout.nextFontFamily.isEmpty() ? QStringLiteral("Bebas Neue") : layout.nextFontFamily;
            trackFont(fam, layout.nextIsBold, layout.nextIsItalic);

            QJsonObject w;
            w[QStringLiteral("id")] = QStringLiteral("nextText");
            w[QStringLiteral("kind")] = QStringLiteral("nextText");
            w[QStringLiteral("x")] = layout.nextTextBounds.x();
            w[QStringLiteral("y")] = layout.nextTextBounds.y();
            w[QStringLiteral("w")] = layout.nextTextBounds.width();
            w[QStringLiteral("h")] = layout.nextTextBounds.height();
            w[QStringLiteral("z")] = layout.nextTextZOrder;
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = layout.nextFontSize > 0 ? layout.nextFontSize : 60;
            w[QStringLiteral("fontColor")] = toCssColor(layout.nextFontColor);
            w[QStringLiteral("bold")] = layout.nextIsBold;
            w[QStringLiteral("italic")] = layout.nextIsItalic;
            w[QStringLiteral("allCaps")] = layout.nextAllCaps;
            w[QStringLiteral("alignment")] = static_cast<int>(layout.nextAlignment);
            w[QStringLiteral("shadowEnabled")] = layout.nextShadowEnabled;
            w[QStringLiteral("shadowColor")] = toCssColor(layout.nextShadowColor);
            w[QStringLiteral("shadowBlur")] = layout.nextShadowBlur;
            w[QStringLiteral("shadowOffsetX")] = layout.nextShadowOffsetX;
            w[QStringLiteral("shadowOffsetY")] = layout.nextShadowOffsetY;
            widgets.append(w);
        }

        // 3. Timers & Clocks
        for (int i = 0; i < layout.timers.size(); ++i) {
            const auto& t = layout.timers.at(i);
            const QString fam = t.fontFamily.isEmpty() ? QStringLiteral("Bebas Neue") : t.fontFamily;
            trackFont(fam, t.isBold, t.isItalic);

            QJsonObject w;
            w[QStringLiteral("id")] = QStringLiteral("timer_%1_%2").arg(t.timerId).arg(i);
            w[QStringLiteral("kind")] = QStringLiteral("timer");
            w[QStringLiteral("timerId")] = t.timerId;
            w[QStringLiteral("x")] = t.bounds.x();
            w[QStringLiteral("y")] = t.bounds.y();
            w[QStringLiteral("w")] = t.bounds.width();
            w[QStringLiteral("h")] = t.bounds.height();
            w[QStringLiteral("z")] = t.zOrder;
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = t.fontSize > 0 ? t.fontSize : 60;
            w[QStringLiteral("fontColor")] = toCssColor(t.fontColor);
            w[QStringLiteral("bold")] = t.isBold;
            w[QStringLiteral("italic")] = t.isItalic;
            w[QStringLiteral("alignment")] = static_cast<int>(t.alignment);
            w[QStringLiteral("shadowEnabled")] = t.shadowEnabled;
            w[QStringLiteral("shadowColor")] = toCssColor(t.shadowColor);
            w[QStringLiteral("shadowBlur")] = t.shadowBlur;
            w[QStringLiteral("shadowOffsetX")] = t.shadowOffsetX;
            w[QStringLiteral("shadowOffsetY")] = t.shadowOffsetY;
            widgets.append(w);
        }

        // 4. Custom Elements (SlideCount, GroupSlideCount, ComponentName, NextComponentName, ShowProgress, Minimap)
        for (const auto& el : layout.customElements) {
            const QString kind = el.elementId.section(QLatin1Char('_'), 0, 0);

            QJsonObject w;
            w[QStringLiteral("id")] = el.elementId;
            w[QStringLiteral("kind")] = kind;
            w[QStringLiteral("x")] = el.bounds.x();
            w[QStringLiteral("y")] = el.bounds.y();
            w[QStringLiteral("w")] = el.bounds.width();
            w[QStringLiteral("h")] = el.bounds.height();
            w[QStringLiteral("z")] = el.zOrder;

            if (kind != QLatin1String("Minimap")) {
                const QString fam = el.fontFamily.isEmpty() ? QStringLiteral("Bebas Neue") : el.fontFamily;
                trackFont(fam, el.isBold, el.isItalic);

                w[QStringLiteral("fontFamily")] = fam;
                w[QStringLiteral("fontSize")] = el.fontSize > 0 ? el.fontSize : 60;
                w[QStringLiteral("fontColor")] = toCssColor(el.fontColor);
                w[QStringLiteral("bold")] = el.isBold;
                w[QStringLiteral("italic")] = el.isItalic;
                w[QStringLiteral("allCaps")] = el.allCaps;
                w[QStringLiteral("alignment")] = static_cast<int>(el.alignment);
                w[QStringLiteral("shadowEnabled")] = el.shadowEnabled;
                w[QStringLiteral("shadowColor")] = toCssColor(el.shadowColor);
                w[QStringLiteral("shadowBlur")] = el.shadowBlur;
                w[QStringLiteral("shadowOffsetX")] = el.shadowOffsetX;
                w[QStringLiteral("shadowOffsetY")] = el.shadowOffsetY;
            }
            widgets.append(w);
        }
    }

    msg[QStringLiteral("widgets")] = widgets;
    return msg;
}

LayoutPayload buildLayoutPayload(const SlideLayout& layout,
                                 const QString& layoutName,
                                 bool disabled) {
    LayoutPayload payload;
    payload.layoutName = layoutName;
    payload.hasSlideImageWidget = !disabled && layout.hasSlideImage;
    payload.backgroundImage = disabled ? QString() : layout.backgroundImage;
    const QJsonObject obj = buildLayoutObject(layout, layoutName, disabled, payload.requiredFonts);
    payload.compactJsonUtf8 = serializeCompactJson(obj);
    return payload;
}

QList<QByteArray> buildFontChunkPayloads(const ResolvedFont& resolved) {
    QList<QByteArray> out;
    if (!resolved.valid || resolved.rawBytes.isEmpty()) {
        return out;
    }
    const QStringList chunks = FontFileResolver::chunkFontBase64(resolved.rawBytes);
    const int totalChunks = static_cast<int>(chunks.size());
    out.reserve(totalChunks);

    for (int idx = 0; idx < totalChunks; ++idx) {
        QJsonObject chunkMsg;
        chunkMsg[QStringLiteral("type")] = QStringLiteral("font_chunk");
        chunkMsg[QStringLiteral("fontId")] = resolved.fontId;
        chunkMsg[QStringLiteral("family")] = resolved.family;
        chunkMsg[QStringLiteral("weight")] = resolved.weight;
        chunkMsg[QStringLiteral("style")] = resolved.style;
        chunkMsg[QStringLiteral("chunkIndex")] = idx;
        chunkMsg[QStringLiteral("totalChunks")] = totalChunks;
        chunkMsg[QStringLiteral("data")] = chunks.at(idx);
        out.append(serializeCompactJson(chunkMsg));
    }
    return out;
}

namespace {
bool imageHasEffectiveTransparency(const QImage& src) {
    if (!src.hasAlphaChannel()) {
        return false;
    }
    const QImage argb = (src.format() == QImage::Format_ARGB32 || src.format() == QImage::Format_ARGB32_Premultiplied)
        ? src
        : src.convertToFormat(QImage::Format_ARGB32);
    const int h = argb.height();
    const int w = argb.width();
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if (qAlpha(line[x]) < 255) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim,
                                          int jpegQuality,
                                          bool forceLosslessPng) {
    QList<QByteArray> out;
    if (mediaId.isEmpty() || filePath.isEmpty()) {
        return out;
    }

    const int clampedQuality = std::clamp(jpegQuality, 50, 100);

    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        return out;
    }

    const QByteArray srcFormat = reader.format().toLower();
    const QSize rawSize = reader.size();
    const bool noExifTransform = (reader.transformation() == QImageIOHandler::TransformationNone);
    const bool fitsWithinMaxDim = (maxDim <= 0) ||
                                  (rawSize.isValid() && rawSize.width() <= maxDim && rawSize.height() <= maxDim);

    QByteArray encoded;
    QString mimeType;

    // Zero-generation-loss passthrough: when the source file already fits within maxDim, needs no
    // EXIF orientation rotation, and matches the target container at high quality (>= 95% JPEG or lossless PNG),
    // stream the original file bytes untouched to avoid second-generation DCT re-compression artifacts.
    if (noExifTransform && fitsWithinMaxDim) {
        const QFileInfo fi(filePath);
        const qint64 fileBytes = fi.size();
        if (!forceLosslessPng && clampedQuality >= 95 &&
            (srcFormat == "jpeg" || srcFormat == "jpg") &&
            fileBytes > 0 && fileBytes <= 16LL * 1024 * 1024) {
            QFile rawFile(filePath);
            if (rawFile.open(QIODevice::ReadOnly)) {
                encoded = rawFile.readAll();
                if (!encoded.isEmpty()) {
                    mimeType = QStringLiteral("image/jpeg");
                }
            }
        } else if (forceLosslessPng && srcFormat == "png" &&
                   fileBytes > 0 && fileBytes <= 24LL * 1024 * 1024) {
            QFile rawFile(filePath);
            if (rawFile.open(QIODevice::ReadOnly)) {
                encoded = rawFile.readAll();
                if (!encoded.isEmpty()) {
                    mimeType = QStringLiteral("image/png");
                }
            }
        }
    }

    if (encoded.isEmpty()) {
        if (maxDim > 0 && rawSize.isValid()) {
            const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
            const QSize displayOrig = rot90 ? rawSize.transposed() : rawSize;
            if (displayOrig.width() > maxDim || displayOrig.height() > maxDim) {
                const QSize scaled = displayOrig.scaled(maxDim, maxDim, Qt::KeepAspectRatio);
                reader.setScaledSize(rot90 ? scaled.transposed() : scaled);
            }
        }

        QImage img = reader.read();
        if (img.isNull()) {
            return out;
        }

        if (maxDim > 0 && (img.width() > maxDim || img.height() > maxDim)) {
            img = img.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }

        // Use PNG when lossless mode is requested or when the image actually contains translucent pixels
        const bool usePng = forceLosslessPng || imageHasEffectiveTransparency(img);
        QBuffer buffer(&encoded);
        buffer.open(QIODevice::WriteOnly);
        bool saved = false;
        if (usePng) {
            QImageWriter writer(&buffer, "png");
            saved = writer.write(img);
            mimeType = QStringLiteral("image/png");
        } else {
            QImageWriter writer(&buffer, "jpeg");
            writer.setQuality(clampedQuality);
            writer.setOptimizedWrite(true);
            saved = writer.write(img);
            mimeType = QStringLiteral("image/jpeg");
        }
        buffer.close();

        if (!saved || encoded.isEmpty()) {
            return out;
        }
    }

    // Cast V2 max message payload is 64 KB; 42 KB raw -> 56 KB base64 + JSON envelope stays safely under limit.
    constexpr qsizetype kRawChunkBytes = 42 * 1024;
    static_assert(kRawChunkBytes % 3 == 0, "Raw chunk size must be divisible by 3 to avoid mid-stream base64 padding");
    const int totalChunks = static_cast<int>((encoded.size() + kRawChunkBytes - 1) / kRawChunkBytes);
    out.reserve(totalChunks);

    for (int idx = 0; idx < totalChunks; ++idx) {
        const qsizetype offset = static_cast<qsizetype>(idx) * kRawChunkBytes;
        const QByteArray slice = encoded.mid(offset, kRawChunkBytes);
        QJsonObject chunkMsg;
        chunkMsg[QStringLiteral("type")] = QStringLiteral("media_chunk");
        chunkMsg[QStringLiteral("mediaId")] = mediaId;
        chunkMsg[QStringLiteral("mimeType")] = mimeType;
        chunkMsg[QStringLiteral("chunkIndex")] = idx;
        chunkMsg[QStringLiteral("totalChunks")] = totalChunks;
        chunkMsg[QStringLiteral("data")] = QString::fromLatin1(slice.toBase64());
        out.append(serializeCompactJson(chunkMsg));
    }
    return out;
}

void ClockSyncTracker::reset() {
    samplesReceived = 0;
    inFlight = false;
    bestRttMs = 1e9;
    bestEpochAtPerfZero = 0.0;
}

QJsonObject ClockSyncTracker::beginNextPing(qint64 hostNowEpochMs) {
    inFlight = true;
    ++seq;
    QJsonObject ping;
    ping[QStringLiteral("type")] = QStringLiteral("time_sync");
    ping[QStringLiteral("seq")] = seq;
    ping[QStringLiteral("t0")] = static_cast<double>(hostNowEpochMs);
    return ping;
}

bool ClockSyncTracker::processAck(const QJsonObject& ackObj, qint64 hostNowEpochMs, bool& outAccepted) {
    outAccepted = false;
    const int ackSeq = ackObj.value(QStringLiteral("seq")).toInt(-1);
    if (!inFlight || ackSeq != seq) {
        return false;
    }

    inFlight = false;
    outAccepted = true;

    const double t0 = ackObj.value(QStringLiteral("t0")).toDouble();
    const double castPerfMs = ackObj.value(QStringLiteral("castPerfMs")).toDouble();
    const double t2 = static_cast<double>(hostNowEpochMs);
    const double rttMs = std::max(0.0, t2 - t0);
    const double epochAtPerfZero = (t0 + rttMs * 0.5) - castPerfMs;

    if (rttMs < bestRttMs) {
        bestRttMs = rttMs;
        bestEpochAtPerfZero = epochAtPerfZero;
    }

    ++samplesReceived;
    return samplesReceived >= kTargetSamples;
}

QJsonObject ClockSyncTracker::buildAnchorMessage() const {
    QJsonObject anchor;
    anchor[QStringLiteral("type")] = QStringLiteral("clock_anchor");
    anchor[QStringLiteral("epochAtPerfZero")] = bestEpochAtPerfZero;
    anchor[QStringLiteral("rttMs")] = bestRttMs;
    return anchor;
}

} // namespace StageProtocol

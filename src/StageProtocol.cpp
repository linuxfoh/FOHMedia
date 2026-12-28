#include "../inc/StageProtocol.h"
#include "../inc/Library.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaPlayer>
#include <QMediaRecorder>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QRunnable>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoFrameInput>
#include <QVideoSink>
#include <algorithm>
#include <atomic>
#include <cstring>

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

bool isVideoFilePath(const QString& path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("mp4") ||
           ext == QLatin1String("m4v") ||
           ext == QLatin1String("mov") ||
           ext == QLatin1String("webm") ||
           ext == QLatin1String("avi") ||
           ext == QLatin1String("mkv");
}

QByteArray serializeCompactJson(const QJsonObject& obj) {
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

QJsonObject buildLayoutObject(const SlideLayout& layout,
                              const QString& layoutName,
                              bool disabled,
                              QList<FontSpec>& outFonts,
                              const QString& backgroundOverride) {
    outFonts.clear();
    auto trackFont = [&](const QString& family, bool bold, bool italic) {
        const QString trimmed = family.trimmed();
        if (trimmed.isEmpty()) return;
        FontSpec spec{trimmed, bold, italic};
        if (!outFonts.contains(spec)) {
            outFonts.append(spec);
        }
    };

    const QString effectiveBg = disabled
        ? QString()
        : (!backgroundOverride.isEmpty() ? backgroundOverride : layout.backgroundImage);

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
    canvas[QStringLiteral("backgroundImage")] = effectiveBg;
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
                                 bool disabled,
                                 const QString& backgroundOverride) {
    LayoutPayload payload;
    payload.layoutName = layoutName;
    payload.hasSlideImageWidget = !disabled && layout.hasSlideImage;
    payload.backgroundImage = disabled
        ? QString()
        : (!backgroundOverride.isEmpty() ? backgroundOverride : layout.backgroundImage);
    const QJsonObject obj = buildLayoutObject(layout, layoutName, disabled, payload.requiredFonts, backgroundOverride);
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
constexpr qint64 kMaxDirectCastVideoBytes = 48LL * 1024 * 1024;  // 48 MiB zero-transcode threshold
constexpr qint64 kMaxCastVideoCeilingBytes = 64LL * 1024 * 1024; // 64 MiB hard ceiling for Cast RAM Blobs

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

QString castMediaCacheDir() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString dirPath = (base.isEmpty() ? QDir::tempPath() : base) + QStringLiteral("/cast_media_cache");
    QDir().mkpath(dirPath);
    return dirPath;
}

QString buildCastCacheMp4Path(const QFileInfo& fi, int maxDim, const char* tag) {
    const QString canonical = fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath();
    const QString sig = QStringLiteral("%1|%2|%3|%4|%5")
                            .arg(QLatin1String(tag))
                            .arg(canonical)
                            .arg(fi.size())
                            .arg(fi.lastModified().toMSecsSinceEpoch())
                            .arg(maxDim);
    const QByteArray digest = QCryptographicHash::hash(sig.toUtf8(), QCryptographicHash::Sha256).toHex().left(32);
    return castMediaCacheDir() + QLatin1Char('/') + QString::fromLatin1(digest) + QStringLiteral(".mp4");
}

QString findFfmpegExecutable() {
    QString exe = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!exe.isEmpty()) return exe;
#ifdef Q_OS_MACOS
    static const char* kCandidates[] = {"/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"};
    for (const char* cand : kCandidates) {
        const QFileInfo fi(QString::fromLatin1(cand));
        if (fi.exists() && fi.isExecutable()) {
            return fi.absoluteFilePath();
        }
    }
#endif
    return {};
}

double probeVideoDurationSeconds(const QString& ffmpegPath, const QString& videoPath) {
    if (!ffmpegPath.isEmpty()) {
        const QFileInfo ffInfo(ffmpegPath);
        QString ffprobePath = ffInfo.dir().filePath(
#ifdef Q_OS_WIN
            QStringLiteral("ffprobe.exe")
#else
            QStringLiteral("ffprobe")
#endif
        );
        if (!QFileInfo::exists(ffprobePath)) {
            ffprobePath = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
        }
        if (!ffprobePath.isEmpty() && QFileInfo(ffprobePath).isExecutable()) {
            QProcess probe;
            probe.start(ffprobePath, {
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-show_entries"), QStringLiteral("format=duration"),
                QStringLiteral("-of"), QStringLiteral("default=noprint_wrappers=1:nokey=1"),
                videoPath
            });
            if (probe.waitForFinished(4000) && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0) {
                bool ok = false;
                const double sec = QString::fromUtf8(probe.readAllStandardOutput()).trimmed().toDouble(&ok);
                if (ok && sec > 0.1) {
                    return sec;
                }
            }
        }
    }
    return 0.0;
}

bool commitTempCacheFile(const QString& tmpPath, const QString& finalPath) {
    const QFileInfo tmpInfo(tmpPath);
    if (!tmpInfo.exists() || tmpInfo.size() <= 256) {
        QFile::remove(tmpPath);
        return false;
    }
    if (QFileInfo::exists(finalPath) && QFileInfo(finalPath).size() > 256) {
        QFile::remove(tmpPath);
        return true;
    }
    QFile::remove(finalPath);
    if (QFile::rename(tmpPath, finalPath)) {
        return true;
    }
    if (QFile::copy(tmpPath, finalPath)) {
        QFile::remove(tmpPath);
        return true;
    }
    QFile::remove(tmpPath);
    return QFileInfo::exists(finalPath) && QFileInfo(finalPath).size() > 256;
}

bool isMp4WithinCastHardwareLevel(const QString& mp4Path) {
    QFile f(mp4Path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    auto checkBuf = [](const QByteArray& buf) -> int {
        const qsizetype idx = buf.indexOf(QByteArrayLiteral("avcC"));
        if (idx >= 4 && idx + 8 <= buf.size()) {
            return static_cast<unsigned char>(buf.at(idx + 7));
        }
        return -1;
    };
    const QByteArray head = f.read(64 * 1024);
    int level = checkBuf(head);
    if (level < 0 && f.size() > 64 * 1024) {
        f.seek(std::max<qint64>(0, f.size() - 64 * 1024));
        level = checkBuf(f.read(64 * 1024));
    }
    return level <= 0 || level <= 52;
}

QSize maxEnvelopeForCastDim(int maxDim) {
    const int effMax = std::clamp(maxDim > 0 ? maxDim : 3840, 640, 3840);
    const int maxW = std::max(640, effMax & ~1);
    const int maxH = std::max(360, ((maxW * 9) / 16) & ~1);
    return QSize(maxW, maxH);
}

QSize compute16x9CoverCropSize(const QSize& sz) {
    if (!sz.isValid() || sz.width() <= 0 || sz.height() <= 0) return sz;
    const qint64 w = sz.width();
    const qint64 h = sz.height();
    if (w * 9 > h * 16) {
        const int cropW = std::max(1, static_cast<int>((h * 16 + 4) / 9));
        return QSize(std::min(sz.width(), cropW), sz.height());
    }
    if (w * 9 < h * 16) {
        const int cropH = std::max(1, static_cast<int>((w * 9 + 8) / 16));
        return QSize(sz.width(), std::min(sz.height(), cropH));
    }
    return sz;
}

/// Encode a still QImage into a short (~1.6s, 24-frame @ 15fps) H.264 `.mp4` using Qt6 Multimedia
/// so Chromecast / Google TV decodes it on the native 4K hardware `<video>` overlay plane.
bool encodeStillImageToMp4(const QImage& srcImg, const QString& finalCachePath) {
    if (srcImg.isNull()) return false;

    // Hardware H.264 decoders on 4K Google TV / Chromecast support up to H.264 Level 5.1/5.2
    // (max 36,864 macroblocks = 3840x2160) and reject >2160-tall Level 6.0 streams.
    // Hardware encoders also require even YUV 4:2:0 dimensions >= 128 px on an edge.
    QSize targetSize = srcImg.size();
    if (targetSize.width() > 3840 || targetSize.height() > 2160) {
        targetSize = targetSize.scaled(3840, 2160, Qt::KeepAspectRatio);
    }
    if (targetSize.width() < 128 || targetSize.height() < 128) {
        const double factor = 128.0 / static_cast<double>(std::min(targetSize.width(), targetSize.height()));
        targetSize = QSize(qRound(targetSize.width() * factor), qRound(targetSize.height() * factor));
    }
    const int evenW = std::clamp(targetSize.width() & ~1, 128, 3840);
    const int evenH = std::clamp(targetSize.height() & ~1, 128, 2160);

    QImage prepared = srcImg;
    if (prepared.width() != evenW || prepared.height() != evenH) {
        prepared = prepared.scaled(evenW, evenH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (prepared.format() != QImage::Format_RGBA8888) {
        prepared = prepared.convertToFormat(QImage::Format_RGBA8888);
    }

    const QString tmpPath = finalCachePath + QLatin1Char('.') +
                            QUuid::createUuid().toString(QUuid::Id128).left(12) +
                            QStringLiteral(".tmp.mp4");

    auto makeVideoFrame = [&prepared](int frameIndex, qint64 frameDurUs) -> QVideoFrame {
        QVideoFrameFormat fmt(prepared.size(), QVideoFrameFormat::Format_RGBA8888);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        fmt.setStreamFrameRate(15.0);
#else
        fmt.setFrameRate(15.0);
#endif
        QVideoFrame frame(fmt);
        if (frame.map(QVideoFrame::WriteOnly)) {
            uchar* dst = frame.bits(0);
            const int dstStride = frame.bytesPerLine(0);
            const size_t rowBytes = static_cast<size_t>(prepared.width()) * 4;
            for (int y = 0; y < prepared.height(); ++y) {
                std::memcpy(dst + static_cast<qsizetype>(y) * dstStride,
                            prepared.constScanLine(y),
                            rowBytes);
            }
            frame.unmap();
        }
        frame.setStartTime(static_cast<qint64>(frameIndex) * frameDurUs);
        frame.setEndTime(static_cast<qint64>(frameIndex + 1) * frameDurUs);
        return frame;
    };

    {
        QEventLoop loop;
        QMediaCaptureSession session;
        QVideoFrameInput videoInput;
        QMediaRecorder recorder;

        session.setVideoFrameInput(&videoInput);
        session.setRecorder(&recorder);

        QMediaFormat mediaFmt(QMediaFormat::FileFormat::MPEG4);
        mediaFmt.setVideoCodec(QMediaFormat::VideoCodec::H264);
        mediaFmt.setAudioCodec(QMediaFormat::AudioCodec::Unspecified);
        recorder.setMediaFormat(mediaFmt);
        recorder.setQuality(QMediaRecorder::VeryHighQuality);
        recorder.setVideoResolution(prepared.size());
        recorder.setVideoFrameRate(15.0);
        recorder.setOutputLocation(QUrl::fromLocalFile(tmpPath));

        // 24 identical frames (~1.6s @ 15fps): identical P-frames add <0.5 KB total while ensuring
        // deep-pipelined Android TV hardware MediaCodec decoders always output frames cleanly.
        constexpr int kTotalFrames = 24;
        constexpr qint64 kFrameDurUs = 66667;
        int framesSent = 0;
        bool stopping = false;
        bool failed = false;

        auto pumpFrames = [&]() {
            if (stopping || failed) return;
            if (recorder.recorderState() != QMediaRecorder::RecordingState) return;
            while (framesSent < kTotalFrames) {
                QVideoFrame frame = makeVideoFrame(framesSent, kFrameDurUs);
                if (!videoInput.sendVideoFrame(frame)) {
                    break;
                }
                ++framesSent;
            }
            if (framesSent >= kTotalFrames && !stopping) {
                stopping = true;
                recorder.stop();
            }
        };

        QObject::connect(&videoInput, &QVideoFrameInput::readyToSendVideoFrame, &loop, pumpFrames);
        QObject::connect(&recorder, &QMediaRecorder::recorderStateChanged, &loop,
                         [&](QMediaRecorder::RecorderState state) {
                             if (state == QMediaRecorder::RecordingState) {
                                 pumpFrames();
                             } else if (state == QMediaRecorder::StoppedState && (stopping || failed)) {
                                 loop.quit();
                             }
                         });
        QObject::connect(&recorder, &QMediaRecorder::errorOccurred, &loop,
                         [&](QMediaRecorder::Error, const QString&) {
                             failed = true;
                             loop.quit();
                         });

        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
            failed = true;
            loop.quit();
        });
        timeout.start(8000);

        recorder.record();
        if (recorder.recorderState() == QMediaRecorder::RecordingState) {
            pumpFrames();
        }
        if (!failed && !(stopping && recorder.recorderState() == QMediaRecorder::StoppedState)) {
            loop.exec();
        }
    }

    return commitTempCacheFile(tmpPath, finalCachePath);
}

/// Transcode an oversized, non-MP4/WebM, or resolution-capped video into a silent VBR H.264 `.mp4`
/// sized to fit safely in Chromecast's Blob RAM budget (even for 7+ minute videos).
bool transcodeVideoToCastMp4(const QString& inVideoPath, int maxDim, const QString& finalCachePath) {
    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();
    const QString tmpPath = finalCachePath + QLatin1Char('.') +
                            QUuid::createUuid().toString(QUuid::Id128).left(12) +
                            QStringLiteral(".tmp.mp4");

    // 1. Prefer ffmpeg when installed (20-40x realtime, exact bitrate ceiling, strips audio with -an)
    const QString ffmpegExe = findFfmpegExecutable();
    if (!ffmpegExe.isEmpty()) {
        const double durSec = probeVideoDurationSeconds(ffmpegExe, inVideoPath);
        // Target <= ~40 MiB total output so multi-minute videos always fit cleanly in Cast Blob RAM
        int maxRateKbps = (maxW >= 3000) ? 10000 : (maxW >= 1800 ? 6000 : 3500);
        if (durSec > 1.0) {
            const int budgetKbps = static_cast<int>((40LL * 1024 * 8) / std::max(1.0, durSec));
            maxRateKbps = std::clamp(budgetKbps, 400, maxRateKbps);
        }
        const int bufSizeKbps = maxRateKbps * 2;
        const QString vfExpr = QStringLiteral(
            "scale='min(%1,iw)':'min(%2,ih)':force_original_aspect_ratio=decrease,"
            "scale=trunc(iw/2)*2:trunc(ih/2)*2").arg(maxW).arg(maxH);

        QProcess proc;
        proc.start(ffmpegExe, {
            QStringLiteral("-nostdin"),
            QStringLiteral("-y"),
            QStringLiteral("-i"), inVideoPath,
            QStringLiteral("-an"),
            QStringLiteral("-vf"), vfExpr,
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-preset"), QStringLiteral("veryfast"),
            QStringLiteral("-crf"), QStringLiteral("23"),
            QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
            QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
            QStringLiteral("-movflags"), QStringLiteral("+faststart"),
            tmpPath
        });
        // Allow up to 180s for long 4K multi-minute transcodes on first cache build
        if (proc.waitForFinished(180000) &&
            proc.exitStatus() == QProcess::NormalExit &&
            proc.exitCode() == 0 &&
            QFileInfo(tmpPath).size() > 256) {
            return commitTempCacheFile(tmpPath, finalCachePath);
        }
        QFile::remove(tmpPath);
    }

#ifdef Q_OS_MACOS
    // 2. Built-in macOS hardware VideoToolbox fallback (/usr/bin/avconvert is present on every Mac)
    const QString avconvertExe = QStringLiteral("/usr/bin/avconvert");
    if (QFileInfo(avconvertExe).isExecutable()) {
        QStringList presets;
        if (maxW >= 3000) {
            presets << QStringLiteral("Preset3840x2160")
                    << QStringLiteral("Preset1920x1080")
                    << QStringLiteral("Preset1280x720");
        } else if (maxW >= 1800) {
            presets << QStringLiteral("Preset1920x1080")
                    << QStringLiteral("Preset1280x720");
        } else {
            presets << QStringLiteral("Preset1280x720")
                    << QStringLiteral("Preset960x540");
        }

        for (const QString& preset : presets) {
            QFile::remove(tmpPath);
            QProcess proc;
            proc.start(avconvertExe, {
                QStringLiteral("--source"), inVideoPath,
                QStringLiteral("--output"), tmpPath,
                QStringLiteral("--preset"), preset,
                QStringLiteral("--replace")
            });
            if (proc.waitForFinished(180000) &&
                proc.exitStatus() == QProcess::NormalExit &&
                proc.exitCode() == 0) {
                const qint64 outBytes = QFileInfo(tmpPath).size();
                if (outBytes > 256 &&
                    ((outBytes <= kMaxCastVideoCeilingBytes && isMp4WithinCastHardwareLevel(tmpPath)) ||
                     preset == presets.last())) {
                    return commitTempCacheFile(tmpPath, finalCachePath);
                }
            }
        }
        QFile::remove(tmpPath);
    }
#endif

    // 3. Cross-platform Qt6 Multimedia decode -> H.264 encode fallback (e.g. Windows/Linux without ffmpeg CLI)
    {
        QEventLoop loop;
        QMediaPlayer player;
        QVideoSink sink;
        player.setAudioOutput(nullptr);
        player.setVideoSink(&sink);

        QMediaCaptureSession session;
        QVideoFrameInput videoInput;
        QMediaRecorder recorder;
        session.setVideoFrameInput(&videoInput);
        session.setRecorder(&recorder);

        QMediaFormat mediaFmt(QMediaFormat::FileFormat::MPEG4);
        mediaFmt.setVideoCodec(QMediaFormat::VideoCodec::H264);
        recorder.setMediaFormat(mediaFmt);
        recorder.setQuality(QMediaRecorder::NormalQuality);
        recorder.setOutputLocation(QUrl::fromLocalFile(tmpPath));

        bool recorderStarted = false;
        bool stopping = false;
        bool failed = false;

        QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop, [&](const QVideoFrame& frame) {
            if (!frame.isValid() || stopping || failed) return;
            QImage img = frame.toImage();
            if (img.isNull()) return;
            if (img.width() > maxW || img.height() > maxH) {
                img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            const int evenW = std::clamp(img.width() & ~1, 128, 3840);
            const int evenH = std::clamp(img.height() & ~1, 128, 2160);
            if (img.width() != evenW || img.height() != evenH) {
                img = img.scaled(evenW, evenH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
            if (img.format() != QImage::Format_RGBA8888) {
                img = img.convertToFormat(QImage::Format_RGBA8888);
            }

            if (!recorderStarted) {
                recorderStarted = true;
                recorder.setVideoResolution(img.size());
                recorder.record();
            }
            if (recorder.recorderState() == QMediaRecorder::RecordingState) {
                QVideoFrameFormat fmt(img.size(), QVideoFrameFormat::Format_RGBA8888);
                QVideoFrame outFrame(fmt);
                if (outFrame.map(QVideoFrame::WriteOnly)) {
                    uchar* dst = outFrame.bits(0);
                    const int dstStride = outFrame.bytesPerLine(0);
                    const size_t rowBytes = static_cast<size_t>(img.width()) * 4;
                    for (int y = 0; y < img.height(); ++y) {
                        std::memcpy(dst + static_cast<qsizetype>(y) * dstStride, img.constScanLine(y), rowBytes);
                    }
                    outFrame.unmap();
                }
                outFrame.setStartTime(frame.startTime());
                outFrame.setEndTime(frame.endTime());
                videoInput.sendVideoFrame(outFrame);
            }
        });

        QObject::connect(&player, &QMediaPlayer::mediaStatusChanged, &loop, [&](QMediaPlayer::MediaStatus status) {
            if (status == QMediaPlayer::EndOfMedia) {
                if (recorderStarted && !stopping) {
                    stopping = true;
                    recorder.stop();
                } else {
                    loop.quit();
                }
            } else if (status == QMediaPlayer::InvalidMedia) {
                failed = true;
                loop.quit();
            }
        });
        QObject::connect(&recorder, &QMediaRecorder::recorderStateChanged, &loop,
                         [&](QMediaRecorder::RecorderState state) {
                             if (state == QMediaRecorder::StoppedState && (stopping || failed)) {
                                 loop.quit();
                             }
                         });
        QObject::connect(&recorder, &QMediaRecorder::errorOccurred, &loop,
                         [&](QMediaRecorder::Error, const QString&) {
                             failed = true;
                             loop.quit();
                         });

        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, [&]() {
            failed = true;
            loop.quit();
        });
        timeout.start(180000);

        player.setSource(QUrl::fromLocalFile(inVideoPath));
        player.setPlaybackRate(4.0);
        player.play();
        loop.exec();
        player.stop();
    }

    return commitTempCacheFile(tmpPath, finalCachePath);
}

QByteArray escapeJsonStringContent(const QString& str) {
    // Serialize {"v":str} via Qt's RFC-8259 serializer and slice out the inner escaped string content
    QJsonObject wrapper;
    wrapper.insert(QStringLiteral("v"), str);
    const QByteArray compact = QJsonDocument(wrapper).toJson(QJsonDocument::Compact);
    // Format is always: {"v":"<escaped>"}
    if (compact.size() >= 8) {
        return compact.mid(6, compact.size() - 8);
    }
    return str.toUtf8();
}

QList<QByteArray> chunkEncodedBytes(const QString& mediaId,
                                    const QString& mimeType,
                                    const QByteArray& encoded) {
    QList<QByteArray> out;
    if (encoded.isEmpty()) return out;

    // Cast V2 max message payload is 64 KB; 42 KB raw -> 56 KB base64 + JSON envelope stays safely under limit.
    constexpr qsizetype kRawChunkBytes = 42 * 1024;
    static_assert(kRawChunkBytes % 3 == 0, "Raw chunk size must be divisible by 3 to avoid mid-stream base64 padding");
    const int totalChunks = static_cast<int>((encoded.size() + kRawChunkBytes - 1) / kRawChunkBytes);
    out.reserve(totalChunks);

    // Pre-build static UTF-8 JSON prefix once (avoids per-chunk UTF-16 QString + QJsonObject round-trips)
    QByteArray prefix;
    prefix.reserve(96 + mediaId.size() + mimeType.size());
    prefix.append("{\"type\":\"media_chunk\",\"mediaId\":\"");
    prefix.append(escapeJsonStringContent(mediaId));
    prefix.append("\",\"mimeType\":\"");
    prefix.append(escapeJsonStringContent(mimeType));
    prefix.append("\",\"totalChunks\":");
    prefix.append(QByteArray::number(totalChunks));
    prefix.append(",\"chunkIndex\":");

    const char* rawPtr = encoded.constData();
    const qsizetype totalSize = encoded.size();

    for (int idx = 0; idx < totalChunks; ++idx) {
        const qsizetype offset = static_cast<qsizetype>(idx) * kRawChunkBytes;
        const qsizetype sliceLen = std::min<qsizetype>(kRawChunkBytes, totalSize - offset);
        const QByteArray b64 = QByteArray::fromRawData(rawPtr + offset, sliceLen).toBase64();

        QByteArray chunkJson;
        chunkJson.reserve(prefix.size() + b64.size() + 24);
        chunkJson.append(prefix);
        chunkJson.append(QByteArray::number(idx));
        chunkJson.append(",\"data\":\"");
        chunkJson.append(b64);
        chunkJson.append("\"}");
        out.append(std::move(chunkJson));
    }
    return out;
}
} // namespace

QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim,
                                          bool cover16x9) {
    if (mediaId.isEmpty() || filePath.isEmpty()) {
        return {};
    }

    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        return {};
    }

    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();

    // ── Path 1: Video Assets (Background loops & Foreground Media Slide videos) ──
    if (isVideoFilePath(filePath)) {
        const QString ext = fi.suffix().toLower();
        const bool isCastNativeContainer =
            (ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("webm"));

        // Fast zero-transcode passthrough when already Cast-native, within 48 MiB, and at 4K maxDim
        if (isCastNativeContainer && fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840) {
            QFile rawVideo(filePath);
            if (rawVideo.open(QIODevice::ReadOnly)) {
                const QString mime = (ext == QLatin1String("webm"))
                    ? QStringLiteral("video/webm")
                    : QStringLiteral("video/mp4");
                return chunkEncodedBytes(mediaId, mime, rawVideo.readAll());
            }
        }

        // Check persistent disk cache for transcoded/compressed Cast MP4
        const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "cast_vid_v2");
        if (!QFileInfo::exists(cacheMp4) || QFileInfo(cacheMp4).size() <= 256) {
            transcodeVideoToCastMp4(filePath, maxW, cacheMp4);
        }
        if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
            QFile cachedFile(cacheMp4);
            if (cachedFile.open(QIODevice::ReadOnly)) {
                return chunkEncodedBytes(mediaId, QStringLiteral("video/mp4"), cachedFile.readAll());
            }
        }

        // Last-resort passthrough if transcoding tools were unavailable on a Cast-native container
        if (isCastNativeContainer && fi.size() <= 110LL * 1024 * 1024) {
            QFile rawVideo(filePath);
            if (rawVideo.open(QIODevice::ReadOnly)) {
                const QString mime = (ext == QLatin1String("webm"))
                    ? QStringLiteral("video/webm")
                    : QStringLiteral("video/mp4");
                return chunkEncodedBytes(mediaId, mime, rawVideo.readAll());
            }
        }
        return {};
    }

    // ── Path 2: Still Image Assets ──
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        return {};
    }

    const QByteArray srcFormat = reader.format().toLower();
    const QSize rawSize = reader.size();
    const bool noExifTransform = (reader.transformation() == QImageIOHandler::TransformationNone);
    const bool fitsWithinMaxBox = rawSize.isValid() &&
                                  rawSize.width() <= maxW &&
                                  rawSize.height() <= maxH;

    // Formats that cannot carry alpha (JPEG/BMP) can hit the persistent 4K MP4 disk cache
    // immediately without even decoding the source image on repeat presentations!
    const bool formatNeverHasAlpha =
        (srcFormat == "jpeg" || srcFormat == "jpg" || srcFormat == "bmp");
    const char* stillCacheTag = cover16x9 ? "cast_img_mp4_v3_bg" : "cast_img_mp4_v3_fg";
    const QString stillCacheMp4 = buildCastCacheMp4Path(fi, maxW, stillCacheTag);

    if (formatNeverHasAlpha && QFileInfo::exists(stillCacheMp4) && QFileInfo(stillCacheMp4).size() > 256) {
        QFile cachedFile(stillCacheMp4);
        if (cachedFile.open(QIODevice::ReadOnly)) {
            return chunkEncodedBytes(mediaId, QStringLiteral("video/mp4"), cachedFile.readAll());
        }
    }

    if (rawSize.isValid()) {
        const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
        const QSize displayOrig = rot90 ? rawSize.transposed() : rawSize;
        if (cover16x9) {
            const QSize visCrop = compute16x9CoverCropSize(displayOrig);
            if (visCrop.width() > maxW || visCrop.height() > maxH) {
                const double scale = std::min(static_cast<double>(maxW) / std::max(1, visCrop.width()),
                                              static_cast<double>(maxH) / std::max(1, visCrop.height()));
                const QSize preScaled(std::max(1, qRound(displayOrig.width() * scale)),
                                      std::max(1, qRound(displayOrig.height() * scale)));
                reader.setScaledSize(rot90 ? preScaled.transposed() : preScaled);
            }
        } else if (displayOrig.width() > maxW || displayOrig.height() > maxH) {
            const QSize scaled = displayOrig.scaled(maxW, maxH, Qt::KeepAspectRatio);
            reader.setScaledSize(rot90 ? scaled.transposed() : scaled);
        }
    }

    QImage img = reader.read();
    if (img.isNull()) {
        return {};
    }

    const bool hasAlpha = !formatNeverHasAlpha && imageHasEffectiveTransparency(img);
    if (hasAlpha) {
        // Part 1 Speed Fix: stream unscaled translucent PNGs straight from disk (< 1 ms, zero libpng stall)
        if (noExifTransform && fitsWithinMaxBox && srcFormat == "png" && fi.size() <= 24LL * 1024 * 1024) {
            QFile rawPng(filePath);
            if (rawPng.open(QIODevice::ReadOnly)) {
                const QByteArray rawBytes = rawPng.readAll();
                if (!rawBytes.isEmpty()) {
                    return chunkEncodedBytes(mediaId, QStringLiteral("image/png"), rawBytes);
                }
            }
        }
        if (img.width() > maxW || img.height() > maxH) {
            img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        QByteArray pngBytes;
        QBuffer buffer(&pngBytes);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, "png");
        writer.setQuality(70); // Fast zlib level 3 (~4x faster than default level 6/9)
        const bool saved = writer.write(img);
        buffer.close();
        return saved ? chunkEncodedBytes(mediaId, QStringLiteral("image/png"), pngBytes) : QList<QByteArray>{};
    }

    if (cover16x9) {
        const QSize visCrop = compute16x9CoverCropSize(img.size());
        if (visCrop.width() < img.width() || visCrop.height() < img.height()) {
            const int cropX = (img.width() - visCrop.width()) / 2;
            const int cropY = (img.height() - visCrop.height()) / 2;
            img = img.copy(cropX, cropY, visCrop.width(), visCrop.height());
        }
    }
    if (img.width() > maxW || img.height() > maxH) {
        img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    // Opaque still image -> Option B disk-cached H.264 MP4 for native 4K hardware <video> plane
    if (!QFileInfo::exists(stillCacheMp4) || QFileInfo(stillCacheMp4).size() <= 256) {
        encodeStillImageToMp4(img, stillCacheMp4);
    }
    if (QFileInfo::exists(stillCacheMp4) && QFileInfo(stillCacheMp4).size() > 256) {
        QFile cachedFile(stillCacheMp4);
        if (cachedFile.open(QIODevice::ReadOnly)) {
            return chunkEncodedBytes(mediaId, QStringLiteral("video/mp4"), cachedFile.readAll());
        }
    }

    // Graceful fallback if H.264 encoder is unavailable in a minimal headless environment
    QByteArray jpgBytes;
    QBuffer buffer(&jpgBytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "jpeg");
    writer.setQuality(95);
    writer.setOptimizedWrite(true);
    const bool saved = writer.write(img);
    buffer.close();
    return saved ? chunkEncodedBytes(mediaId, QStringLiteral("image/jpeg"), jpgBytes) : QList<QByteArray>{};
}

namespace {
std::atomic<bool>& castPrewarmEnabledFlag() {
    static std::atomic<bool> flag{true};
    return flag;
}
QMutex& prewarmMutex() {
    static QMutex m;
    return m;
}
QSet<QString>& inFlightPrewarms() {
    static QSet<QString> s;
    return s;
}
QThreadPool& prewarmPool() {
    static QThreadPool* pool = []() {
        auto* p = new QThreadPool();
        p->setMaxThreadCount(1); // Single low-impact background worker; never starves live Cast encodes
        p->setExpiryTimeout(15000);
        return p;
    }();
    return *pool;
}

void warmCastMediaDiskCacheSync(const QString& fullPath, int maxDim, bool cover16x9) {
    if (QCoreApplication::closingDown()) return;
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) return;

    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();

    if (isVideoFilePath(fullPath)) {
        const QString ext = fi.suffix().toLower();
        const bool isCastNative =
            (ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("webm"));
        if (isCastNative && fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840) {
            return; // Streams directly from disk in <1 ms
        }
        const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "cast_vid_v2");
        if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
            return;
        }
        transcodeVideoToCastMp4(fullPath, maxW, cacheMp4);
        return;
    }

    QImageReader reader(fullPath);
    reader.setAutoTransform(true);
    if (!reader.canRead()) return;

    const QByteArray srcFormat = reader.format().toLower();
    const bool formatNeverHasAlpha =
        (srcFormat == "jpeg" || srcFormat == "jpg" || srcFormat == "bmp");
    const char* stillCacheTag = cover16x9 ? "cast_img_mp4_v3_bg" : "cast_img_mp4_v3_fg";
    const QString stillCacheMp4 = buildCastCacheMp4Path(fi, maxW, stillCacheTag);
    if (QFileInfo::exists(stillCacheMp4) && QFileInfo(stillCacheMp4).size() > 256) {
        return;
    }

    const QSize rawSize = reader.size();
    if (rawSize.isValid()) {
        const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
        const QSize displayOrig = rot90 ? rawSize.transposed() : rawSize;
        if (cover16x9) {
            const QSize visCrop = compute16x9CoverCropSize(displayOrig);
            if (visCrop.width() > maxW || visCrop.height() > maxH) {
                const double scale = std::min(static_cast<double>(maxW) / std::max(1, visCrop.width()),
                                              static_cast<double>(maxH) / std::max(1, visCrop.height()));
                const QSize preScaled(std::max(1, qRound(displayOrig.width() * scale)),
                                      std::max(1, qRound(displayOrig.height() * scale)));
                reader.setScaledSize(rot90 ? preScaled.transposed() : preScaled);
            }
        } else if (displayOrig.width() > maxW || displayOrig.height() > maxH) {
            const QSize scaled = displayOrig.scaled(maxW, maxH, Qt::KeepAspectRatio);
            reader.setScaledSize(rot90 ? scaled.transposed() : scaled);
        }
    }

    QImage img = reader.read();
    if (img.isNull()) return;
    if (!formatNeverHasAlpha && imageHasEffectiveTransparency(img)) {
        return; // Translucent PNG streams as image/png without MP4 encode
    }

    if (cover16x9) {
        const QSize visCrop = compute16x9CoverCropSize(img.size());
        if (visCrop.width() < img.width() || visCrop.height() < img.height()) {
            const int cropX = (img.width() - visCrop.width()) / 2;
            const int cropY = (img.height() - visCrop.height()) / 2;
            img = img.copy(cropX, cropY, visCrop.width(), visCrop.height());
        }
    }
    if (img.width() > maxW || img.height() > maxH) {
        img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    encodeStillImageToMp4(img, stillCacheMp4);
}
} // namespace

void setCastPrewarmEnabled(bool enabled) {
    castPrewarmEnabledFlag().store(enabled, std::memory_order_relaxed);
}

bool isCastPrewarmEnabled() {
    return castPrewarmEnabledFlag().load(std::memory_order_relaxed);
}

void prewarmCastMediaCacheAsync(const QString& filePathOrMediaId, int maxDim, bool cover16x9) {
    if (!isCastPrewarmEnabled() || filePathOrMediaId.isEmpty() || QCoreApplication::closingDown()) return;

    QString fullPath = filePathOrMediaId;
    if (fullPath.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        fullPath = QUrl(fullPath).toLocalFile();
    }
    if (!QFileInfo(fullPath).isAbsolute()) {
        fullPath = QDir(Library::mediaDir()).filePath(fullPath);
    }
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) return;

    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();

    // Fast non-blocking check so already-cached or direct-passthrough files cost <0.02 ms
    QString targetCachePath;
    if (isVideoFilePath(fullPath)) {
        const QString ext = fi.suffix().toLower();
        const bool isCastNative =
            (ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("webm"));
        if (isCastNative && fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840) {
            return;
        }
        targetCachePath = buildCastCacheMp4Path(fi, maxW, "cast_vid_v2");
    } else {
        targetCachePath = buildCastCacheMp4Path(fi, maxW, cover16x9 ? "cast_img_mp4_v3_bg" : "cast_img_mp4_v3_fg");
    }
    if (QFileInfo::exists(targetCachePath) && QFileInfo(targetCachePath).size() > 256) {
        return;
    }

    {
        QMutexLocker lock(&prewarmMutex());
        if (inFlightPrewarms().contains(targetCachePath)) {
            return;
        }
        inFlightPrewarms().insert(targetCachePath);
    }

    class PrewarmRunnable : public QRunnable {
    public:
        QString path;
        QString key;
        int dim;
        bool cover;
        PrewarmRunnable(QString p, QString k, int d, bool c)
            : path(std::move(p)), key(std::move(k)), dim(d), cover(c) {}
        void run() override {
            warmCastMediaDiskCacheSync(path, dim, cover);
            QMutexLocker lock(&prewarmMutex());
            inFlightPrewarms().remove(key);
        }
    };
    prewarmPool().start(new PrewarmRunnable(fullPath, targetCachePath, maxW, cover16x9));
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

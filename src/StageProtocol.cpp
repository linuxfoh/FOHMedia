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
#include <QPainter>
#include <QProcess>
#include <QQueue>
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
#include <QWaitCondition>
#include <algorithm>
#include <atomic>
#include <cstring>
#if defined(Q_OS_LINUX)
#include <unistd.h>
#endif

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

QString normalizeRemoteMediaId(const QString& rawPath) {
    if (rawPath.isEmpty()) {
        return QString();
    }
    QString path = rawPath;
    if (path.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        path = QUrl(path).toLocalFile();
    }
    const QFileInfo fi(path);
    if (!fi.isAbsolute()) {
        return QDir::fromNativeSeparators(path);
    }

    const QDir mediaBase(Library::mediaDir());
    const QString absBase = QDir::cleanPath(mediaBase.absolutePath());
    const QString cleanPath = QDir::cleanPath(path);
    if (!absBase.isEmpty() && cleanPath.startsWith(absBase + QLatin1Char('/'))) {
        return cleanPath.mid(absBase.size() + 1);
    }

    const QString canonBase = mediaBase.canonicalPath();
    const QString canonFile = fi.canonicalFilePath();
    if (!canonBase.isEmpty() && !canonFile.isEmpty() && canonFile.startsWith(canonBase + QLatin1Char('/'))) {
        return canonFile.mid(canonBase.size() + 1);
    }
    return path;
}

QByteArray serializeCompactJson(const QJsonObject& obj) {
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

QJsonObject buildLayoutObject(const SlideLayout& layout,
                              const QString& layoutName,
                              bool disabled,
                              QList<FontSpec>& outFonts,
                              const QString& backgroundOverride,
                              const QString& backgroundFitMode) {
    outFonts.clear();
    auto trackFont = [&](const QString& family, bool bold, bool italic) {
        const QString trimmed = family.trimmed();
        if (trimmed.isEmpty()) return;
        FontSpec spec{trimmed, bold, italic};
        if (!outFonts.contains(spec)) {
            outFonts.append(spec);
        }
    };

    const bool useDeckBg = !disabled && layout.allowDeckBackground && !backgroundOverride.isEmpty();
    const QString rawEffectiveBg = disabled
        ? QString()
        : (useDeckBg ? backgroundOverride : layout.backgroundImage);
    const QString effectiveBg = normalizeRemoteMediaId(rawEffectiveBg);
    const QString effectiveBgFit =
        (useDeckBg &&
         backgroundFitMode.trimmed().compare(QLatin1String("fit"), Qt::CaseInsensitive) == 0)
            ? QStringLiteral("fit")
            : QStringLiteral("fill");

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
    canvas[QStringLiteral("backgroundFitMode")] = effectiveBgFit;
    canvas[QStringLiteral("backgroundMediaRev")] = effectiveBg.isEmpty()
        ? QString()
        : computeMediaRevisionToken(effectiveBg);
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
                                 const QString& backgroundOverride,
                                 const QString& backgroundFitMode) {
    LayoutPayload payload;
    payload.layoutName = layoutName;
    payload.hasSlideImageWidget = !disabled && layout.hasSlideImage;
    const bool useDeckBg = !disabled && layout.allowDeckBackground && !backgroundOverride.isEmpty();
    payload.backgroundImage = disabled
        ? QString()
        : normalizeRemoteMediaId(useDeckBg ? backgroundOverride : layout.backgroundImage);
    payload.backgroundFitMode =
        (useDeckBg &&
         backgroundFitMode.trimmed().compare(QLatin1String("fit"), Qt::CaseInsensitive) == 0)
            ? QStringLiteral("fit")
            : QStringLiteral("fill");
    const QJsonObject obj = buildLayoutObject(layout, layoutName, disabled, payload.requiredFonts, backgroundOverride, backgroundFitMode);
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
    const QImage::Format fmt = src.format();
    if (fmt == QImage::Format_RGBA8888 || fmt == QImage::Format_RGBA8888_Premultiplied) {
        const int h = src.height();
        const int w = src.width();
        for (int y = 0; y < h; ++y) {
            const uchar* row = src.constScanLine(y);
            for (int x = 0; x < w; ++x) {
                if (row[x * 4 + 3] < 255) {
                    return true;
                }
            }
        }
        return false;
    }
    const QImage argb = (fmt == QImage::Format_ARGB32 || fmt == QImage::Format_ARGB32_Premultiplied)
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

void pruneCastMediaCacheOnce() {
    static std::atomic<bool> s_prunedOnce{false};
    if (s_prunedOnce.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    constexpr qint64 kMaxCacheBytes = 2LL * 1024 * 1024 * 1024;     // 2 GiB cap
    constexpr qint64 kTargetCacheBytes = 1536LL * 1024 * 1024;      // Prune down to 1.5 GiB
    QDir dir(castMediaCacheDir());
    QFileInfoList entries = dir.entryInfoList({QStringLiteral("*.mp4")}, QDir::Files, QDir::Time | QDir::Reversed);
    qint64 totalBytes = 0;
    for (const QFileInfo& fi : std::as_const(entries)) {
        totalBytes += fi.size();
    }
    if (totalBytes <= kMaxCacheBytes) {
        return;
    }
    for (const QFileInfo& fi : std::as_const(entries)) {
        if (totalBytes <= kTargetCacheBytes) break;
        const qint64 sz = fi.size();
        if (QFile::remove(fi.absoluteFilePath())) {
            totalBytes -= sz;
        }
    }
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
    auto probeOnce = []() -> QString {
        if (QCoreApplication::instance()) {
            const QString appDir = QCoreApplication::applicationDirPath();
#if defined(Q_OS_WIN)
            const QStringList bundledCandidates = {appDir + QStringLiteral("/ffmpeg.exe")};
#elif defined(Q_OS_MACOS)
            const QStringList bundledCandidates = {
                appDir + QStringLiteral("/ffmpeg"),
                appDir + QStringLiteral("/../Resources/ffmpeg")
            };
#else
            const QStringList bundledCandidates = {appDir + QStringLiteral("/ffmpeg")};
#endif
            for (const QString& cand : bundledCandidates) {
                const QFileInfo fi(cand);
                if (fi.exists() && fi.isExecutable()) {
                    return fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath();
                }
            }
        }
        QString exe = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (!exe.isEmpty()) return exe;
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#if defined(Q_OS_MACOS)
        static const char* kCandidates[] = {
            "/opt/homebrew/bin/ffmpeg",
            "/usr/local/bin/ffmpeg",
            "/opt/local/bin/ffmpeg"
        };
#else
        static const char* kCandidates[] = {"/usr/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/snap/bin/ffmpeg"};
#endif
        for (const char* cand : kCandidates) {
            const QFileInfo fi(QString::fromLatin1(cand));
            if (fi.exists() && fi.isExecutable()) {
                return fi.absoluteFilePath();
            }
        }
#endif
        return {};
    };
    static const QString s_cachedExe = probeOnce();
    return s_cachedExe.isEmpty() ? probeOnce() : s_cachedExe;
}

#if defined(Q_OS_LINUX)
bool isLinuxHwVideoEnabled() {
    const QByteArray env = qgetenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES").trimmed();
    return env != ",";
}

QString findLinuxVaapiRenderNode() {
    if (!isLinuxHwVideoEnabled()) {
        return {};
    }
    static const QString s_node = []() -> QString {
        for (int idx = 128; idx < 136; ++idx) {
            const QString candidate = QStringLiteral("/dev/dri/renderD%1").arg(idx);
            const QByteArray pathBytes = candidate.toLocal8Bit();
            if (::access(pathBytes.constData(), R_OK | W_OK) == 0) {
                return candidate;
            }
        }
        return {};
    }();
    return s_node;
}

bool hasLinuxNvidiaDevice() {
    if (!isLinuxHwVideoEnabled()) {
        return false;
    }
    static const bool s_hasNvidia = (::access("/dev/nvidia0", R_OK | W_OK) == 0);
    return s_hasNvidia;
}
#endif

void probeVideoStreamInfo(const QString& ffmpegPath,
                          const QString& videoPath,
                          double* outDurationSec,
                          QSize* outVideoSize);
bool inspectIsoBmffAvcInfo(const QString& mp4Path,
                           int maxLevelIdc,
                           bool* outFoundAvcC = nullptr,
                           bool* outFastStart = nullptr,
                           QSize* outCodedSize = nullptr,
                           bool* outHasAudio = nullptr,
                           bool* outSingleLongGop = nullptr);

void probeVideoStreamInfo(const QString& ffmpegPath,
                          const QString& videoPath,
                          double* outDurationSec,
                          QSize* outVideoSize) {
    if (outDurationSec) *outDurationSec = 0.0;
    if (outVideoSize) {
        *outVideoSize = QSize();
        inspectIsoBmffAvcInfo(videoPath, 62, nullptr, nullptr, outVideoSize);
    }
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
                QStringLiteral("-select_streams"), QStringLiteral("v:0"),
                QStringLiteral("-show_entries"), QStringLiteral("stream=width,height,duration"),
                QStringLiteral("-show_entries"), QStringLiteral("format=duration"),
                QStringLiteral("-of"), QStringLiteral("default=noprint_wrappers=1"),
                videoPath
            });
            if (probe.waitForFinished(4000) && probe.exitStatus() == QProcess::NormalExit && probe.exitCode() == 0) {
                int w = 0;
                int h = 0;
                double streamDur = 0.0;
                double fmtDur = 0.0;
                const QStringList lines = QString::fromUtf8(probe.readAllStandardOutput())
                                              .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                for (const QString& rawLine : lines) {
                    const QString line = rawLine.trimmed();
                    const qsizetype eq = line.indexOf(QLatin1Char('='));
                    if (eq <= 0) continue;
                    const QString key = line.left(eq).trimmed();
                    const QString val = line.mid(eq + 1).trimmed();
                    if (key == QLatin1String("width")) {
                        const int v = val.toInt();
                        if (v > 0) w = v;
                    } else if (key == QLatin1String("height")) {
                        const int v = val.toInt();
                        if (v > 0) h = v;
                    } else if (key == QLatin1String("duration")) {
                        bool ok = false;
                        const double d = val.toDouble(&ok);
                        if (ok && d > 0.1) {
                            if (streamDur <= 0.0) streamDur = d;
                            else fmtDur = d;
                        }
                    }
                }
                if (outVideoSize && w > 0 && h > 0) {
                    *outVideoSize = QSize(w, h);
                }
                if (outDurationSec) {
                    *outDurationSec = (streamDur > 0.1) ? streamDur : fmtDur;
                }
            }
        }
    }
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

QMutex& cacheBuildSyncMutex() {
    static QMutex m;
    return m;
}

QWaitCondition& cacheBuildSyncCond() {
    static QWaitCondition cv;
    return cv;
}

QSet<QString>& activeCacheBuilds() {
    static QSet<QString> s;
    return s;
}

/// Deduplicate concurrent disk-cache MP4 builds across prewarmPool and multiple ChromecastDisplayOutput
/// workers so the same target cache file is never encoded twice at the same time.
template <typename BuilderFn>
void ensureCachedMp4BuiltOnce(const QString& finalCachePath, BuilderFn&& builder) {
    {
        QMutexLocker lock(&cacheBuildSyncMutex());
        while (activeCacheBuilds().contains(finalCachePath)) {
            cacheBuildSyncCond().wait(&cacheBuildSyncMutex(), 30000);
        }
        if (QFileInfo::exists(finalCachePath) && QFileInfo(finalCachePath).size() > 256) {
            return;
        }
        activeCacheBuilds().insert(finalCachePath);
    }

    struct ReleaseGuard {
        QString key;
        ~ReleaseGuard() {
            QMutexLocker lock(&cacheBuildSyncMutex());
            activeCacheBuilds().remove(key);
            cacheBuildSyncCond().wakeAll();
        }
    } releaseGuard{finalCachePath};

    builder();
}

bool inspectIsoBmffAvcInfo(const QString& mp4Path,
                           int maxLevelIdc,
                           bool* outFoundAvcC,
                           bool* outFastStart,
                           QSize* outCodedSize,
                           bool* outHasAudio,
                           bool* outSingleLongGop) {
    if (outFoundAvcC) *outFoundAvcC = false;
    if (outFastStart) *outFastStart = false;
    if (outCodedSize) *outCodedSize = QSize();
    if (outHasAudio) *outHasAudio = false;
    if (outSingleLongGop) *outSingleLongGop = false;
    QFile f(mp4Path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const qint64 fileSize = f.size();
    if (fileSize < 16) return false;

    auto readBe32 = [](const uchar* p) -> quint32 {
        return (static_cast<quint32>(p[0]) << 24) |
               (static_cast<quint32>(p[1]) << 16) |
               (static_cast<quint32>(p[2]) << 8)  |
               static_cast<quint32>(p[3]);
    };
    auto readBe64 = [&](const uchar* p) -> qint64 {
        const quint64 hi = readBe32(p);
        const quint64 lo = readBe32(p + 4);
        return static_cast<qint64>((hi << 32) | lo);
    };

    qint64 pos = 0;
    qint64 firstMdatOffset = -1;
    qint64 moovOffset = -1;
    QByteArray moovBytes;
    while (pos + 8 <= fileSize) {
        if (!f.seek(pos)) break;
        uchar hdr[16]{};
        const qint64 got = f.read(reinterpret_cast<char*>(hdr), 16);
        if (got < 8) break;

        const quint32 sz32 = readBe32(hdr);
        const QByteArray boxType(reinterpret_cast<const char*>(hdr + 4), 4);
        qint64 boxSize = 0;
        qint64 hdrLen = 8;
        if (sz32 == 1) {
            if (got < 16) break;
            boxSize = readBe64(hdr + 8);
            hdrLen = 16;
        } else if (sz32 == 0) {
            boxSize = fileSize - pos;
        } else {
            boxSize = static_cast<qint64>(sz32);
        }

        if (boxSize < hdrLen || pos + boxSize > fileSize) {
            break;
        }
        if (boxType == QByteArrayLiteral("mdat") && firstMdatOffset < 0) {
            firstMdatOffset = pos;
        }
        if (boxType == QByteArrayLiteral("moov") && (boxSize - hdrLen) <= 32LL * 1024 * 1024) {
            moovOffset = pos;
            if (f.seek(pos + hdrLen)) {
                moovBytes = f.read(boxSize - hdrLen);
            }
            break;
        }
        pos += boxSize;
    }

    if (moovBytes.isEmpty()) {
        return false;
    }

    if (outFastStart) {
        *outFastStart = (moovOffset >= 0 && (firstMdatOffset < 0 || moovOffset < firstMdatOffset));
    }
    if (outHasAudio) {
        *outHasAudio = moovBytes.contains(QByteArrayLiteral("mp4a")) ||
                       moovBytes.contains(QByteArrayLiteral("ac-3")) ||
                       moovBytes.contains(QByteArrayLiteral("Opus"));
    }
    if (outSingleLongGop) {
        quint32 sampleCount = 0;
        const qsizetype stszIdx = moovBytes.indexOf(QByteArrayLiteral("stsz"));
        if (stszIdx >= 4 && stszIdx + 16 <= moovBytes.size()) {
            const auto* stszBase = reinterpret_cast<const uchar*>(moovBytes.constData() + (stszIdx - 4));
            if (readBe32(stszBase) >= 20) {
                sampleCount = readBe32(stszBase + 16);
            }
        }
        const qsizetype stssIdx = moovBytes.indexOf(QByteArrayLiteral("stss"));
        if (sampleCount > 60 && stssIdx >= 4 && stssIdx + 12 <= moovBytes.size()) {
            const auto* stssBase = reinterpret_cast<const uchar*>(moovBytes.constData() + (stssIdx - 4));
            if (readBe32(stssBase) >= 16) {
                const quint32 syncCount = readBe32(stssBase + 12);
                if (syncCount <= 1) {
                    *outSingleLongGop = true;
                }
            }
        }
    }

    if (outCodedSize) {
        for (const QByteArray& sampleTag : {QByteArrayLiteral("avc1"), QByteArrayLiteral("avc3")}) {
            qsizetype sPos = 0;
            while (true) {
                const qsizetype idx = moovBytes.indexOf(sampleTag, sPos);
                if (idx < 4 || idx + 82 > moovBytes.size()) {
                    break;
                }
                const auto* boxBase = reinterpret_cast<const uchar*>(moovBytes.constData() + (idx - 4));
                const quint32 entrySize = readBe32(boxBase);
                if (entrySize >= 86 && (idx - 4 + static_cast<qsizetype>(entrySize)) <= moovBytes.size()) {
                    const int w = (static_cast<int>(boxBase[32]) << 8) | static_cast<int>(boxBase[33]);
                    const int h = (static_cast<int>(boxBase[34]) << 8) | static_cast<int>(boxBase[35]);
                    if (w > 0 && h > 0) {
                        *outCodedSize = QSize(w, h);
                        break;
                    }
                }
                sPos = idx + 4;
            }
            if (!outCodedSize->isEmpty()) {
                break;
            }
        }
    }

    qsizetype searchFrom = 0;
    while (true) {
        const qsizetype idx = moovBytes.indexOf(QByteArrayLiteral("avcC"), searchFrom);
        if (idx < 4 || idx + 8 > moovBytes.size()) {
            break;
        }
        const auto* base = reinterpret_cast<const uchar*>(moovBytes.constData() + (idx - 4));
        const quint32 avccSize = readBe32(base);
        if (avccSize >= 15 && (idx - 4 + static_cast<qsizetype>(avccSize)) <= moovBytes.size()) {
            const int configVersion = static_cast<int>(base[8]);
            const int profileIdc = static_cast<int>(base[9]);
            const int levelIdc = static_cast<int>(base[11]);
            if (configVersion == 1 && levelIdc > 0) {
                if (outFoundAvcC) *outFoundAvcC = true;
                // Reject 10-bit / 4:2:2 / 4:4:4 H.264 profiles unsupported by 8-bit hardware decoders
                const bool unsupportedChromaOrBitDepth =
                    (profileIdc == 44 || profileIdc == 110 || profileIdc == 122 || profileIdc == 244);
                return !unsupportedChromaOrBitDepth && (levelIdc <= maxLevelIdc);
            }
        }
        searchFrom = idx + 4;
    }
    return false;
}

bool inspectMp4AvcStream(const QString& mp4Path, int maxLevelIdc, bool* outFoundAvcC = nullptr) {
    return inspectIsoBmffAvcInfo(mp4Path, maxLevelIdc, outFoundAvcC, nullptr, nullptr);
}

bool isMp4WithinCastHardwareLevel(const QString& mp4Path, int maxLevelIdc = 52) {
    bool hasAvc = false;
    const bool ok = inspectMp4AvcStream(mp4Path, maxLevelIdc, &hasAvc);
    return hasAvc && ok;
}

/// Convert an even-dimension QImage once into contiguous BT.709 limited-range NV12 planes (Y followed by UV).
/// Feeding Format_NV12 (4:2:0) instead of Format_RGBA8888 (4:4:4) enables hardware VA-API / NVENC / VideoToolbox
/// encoding across Linux, macOS, and Windows while cutting per-frame memory bandwidth by 62.5%.
QByteArray convertImageToBt709Nv12(const QImage& srcImg) {
    const int w = srcImg.width() & ~1;
    const int h = srcImg.height() & ~1;
    if (w <= 0 || h <= 0) return {};

    const QImage rgbx = (srcImg.format() == QImage::Format_RGBX8888 ||
                         srcImg.format() == QImage::Format_RGBA8888)
        ? srcImg
        : srcImg.convertToFormat(QImage::Format_RGBX8888);

    const qsizetype yBytes = static_cast<qsizetype>(w) * static_cast<qsizetype>(h);
    const qsizetype uvBytes = yBytes / 2;
    QByteArray nv12;
    nv12.resize(yBytes + uvBytes);

    auto* yBase = reinterpret_cast<uint8_t*>(nv12.data());
    auto* uvBase = yBase + yBytes;

    for (int y = 0; y < h; y += 2) {
        const uint8_t* srcRow0 = rgbx.constScanLine(y);
        const uint8_t* srcRow1 = rgbx.constScanLine(y + 1);
        uint8_t* dstY0 = yBase + static_cast<qsizetype>(y) * w;
        uint8_t* dstY1 = dstY0 + w;
        uint8_t* dstUV = uvBase + static_cast<qsizetype>(y / 2) * w;

        for (int x = 0; x < w; x += 2) {
            const int o0 = x * 4;
            const int o1 = o0 + 4;

            const int r00 = srcRow0[o0],     g00 = srcRow0[o0 + 1], b00 = srcRow0[o0 + 2];
            const int r01 = srcRow0[o1],     g01 = srcRow0[o1 + 1], b01 = srcRow0[o1 + 2];
            const int r10 = srcRow1[o0],     g10 = srcRow1[o0 + 1], b10 = srcRow1[o0 + 2];
            const int r11 = srcRow1[o1],     g11 = srcRow1[o1 + 1], b11 = srcRow1[o1 + 2];

            // BT.709 studio range: Y in [16, 235], Cb/Cr in [16, 240]
            dstY0[x]     = static_cast<uint8_t>(((47 * r00 + 157 * g00 + 16 * b00 + 128) >> 8) + 16);
            dstY0[x + 1] = static_cast<uint8_t>(((47 * r01 + 157 * g01 + 16 * b01 + 128) >> 8) + 16);
            dstY1[x]     = static_cast<uint8_t>(((47 * r10 + 157 * g10 + 16 * b10 + 128) >> 8) + 16);
            dstY1[x + 1] = static_cast<uint8_t>(((47 * r11 + 157 * g11 + 16 * b11 + 128) >> 8) + 16);

            const int rAvg = (r00 + r01 + r10 + r11 + 2) >> 2;
            const int gAvg = (g00 + g01 + g10 + g11 + 2) >> 2;
            const int bAvg = (b00 + b01 + b10 + b11 + 2) >> 2;

            dstUV[x]     = static_cast<uint8_t>(((-26 * rAvg -  87 * gAvg + 113 * bAvg + 128) >> 8) + 128);
            dstUV[x + 1] = static_cast<uint8_t>(((113 * rAvg - 102 * gAvg -  11 * bAvg + 128) >> 8) + 128);
        }
    }
    return nv12;
}

QVideoFrame buildVideoFrameFromNv12(const QSize& frameSize,
                                    const QByteArray& nv12Bytes,
                                    double fps,
                                    qint64 startUs,
                                    qint64 endUs) {
    const int w = frameSize.width();
    const int h = frameSize.height();
    QVideoFrameFormat fmt(frameSize, QVideoFrameFormat::Format_NV12);
    fmt.setColorSpace(QVideoFrameFormat::ColorSpace_BT709);
    fmt.setColorRange(QVideoFrameFormat::ColorRange_Video);
    if (fps > 0.0) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        fmt.setStreamFrameRate(fps);
#else
        fmt.setFrameRate(fps);
#endif
    }
    QVideoFrame frame(fmt);
    if (frame.map(QVideoFrame::WriteOnly)) {
        const auto* srcY = reinterpret_cast<const uint8_t*>(nv12Bytes.constData());
        const qsizetype yPlaneBytes = static_cast<qsizetype>(w) * static_cast<qsizetype>(h);
        const auto* srcUV = srcY + yPlaneBytes;

        uchar* dstY = frame.bits(0);
        const int dstStrideY = frame.bytesPerLine(0);
        const size_t rowBytes = static_cast<size_t>(w);
        if (dstStrideY == w) {
            std::memcpy(dstY, srcY, static_cast<size_t>(yPlaneBytes));
        } else {
            for (int y = 0; y < h; ++y) {
                std::memcpy(dstY + static_cast<qsizetype>(y) * dstStrideY,
                            srcY + static_cast<qsizetype>(y) * w,
                            rowBytes);
            }
        }

        uchar* dstUV = frame.bits(1);
        const int dstStrideUV = frame.bytesPerLine(1);
        const int uvRows = h / 2;
        if (dstStrideUV == w) {
            std::memcpy(dstUV, srcUV, static_cast<size_t>(yPlaneBytes / 2));
        } else {
            for (int y = 0; y < uvRows; ++y) {
                std::memcpy(dstUV + static_cast<qsizetype>(y) * dstStrideUV,
                            srcUV + static_cast<qsizetype>(y) * w,
                            rowBytes);
            }
        }
        frame.unmap();
    }
    frame.setStartTime(startUs);
    frame.setEndTime(endUs);
    return frame;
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

/// Normalize any opaque still image onto a fixed even-dimension `(maxW, maxH)` 16:9 canvas
/// (e.g. `3840x2160` at 4K, `1920x1080` at 1080p, `1280x720` at 720p) while recording the exact
/// even-aligned active content sub-rectangle `(cx, cy, cw, ch)` inside `(canvasW, canvasH)`.
/// Keeping coded H.264 frame dimensions constant across every slide in a presentation prevents
/// mid-stream `MediaCodec` resolution downsize -> upsize re-allocations (e.g. `3378x2160` -> `848x848`
/// -> `3378x2160`), ensuring every transition appends pure `moof + mdat` with zero `kConfigChanged`.
QImage prepareUniformCastStillCanvas(const QImage& srcImg,
                                     const QSize& canvasSize,
                                     bool cover16x9,
                                     QRect* outContentRect) {
    if (srcImg.isNull()) return {};

    const int canvasW = std::clamp(canvasSize.width() & ~1, 128, 3840);
    const int canvasH = std::clamp(canvasSize.height() & ~1, 128, 2160);

    if (cover16x9) {
        QImage cropped = srcImg;
        const QSize visCrop = compute16x9CoverCropSize(cropped.size());
        if (visCrop.isValid() && (visCrop.width() < cropped.width() || visCrop.height() < cropped.height())) {
            const int cropX = (cropped.width() - visCrop.width()) / 2;
            const int cropY = (cropped.height() - visCrop.height()) / 2;
            cropped = cropped.copy(cropX, cropY, visCrop.width(), visCrop.height());
        }
        if (cropped.width() != canvasW || cropped.height() != canvasH) {
            cropped = cropped.scaled(canvasW, canvasH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        if (cropped.format() != QImage::Format_RGBX8888 && cropped.format() != QImage::Format_RGBA8888) {
            cropped = cropped.convertToFormat(QImage::Format_RGBX8888);
        }
        if (outContentRect) {
            *outContentRect = QRect(0, 0, canvasW, canvasH);
        }
        return cropped;
    }

    const double scale = std::min(static_cast<double>(canvasW) / std::max(1, srcImg.width()),
                                  static_cast<double>(canvasH) / std::max(1, srcImg.height()));
    const int cw = std::clamp(qRound(srcImg.width() * scale) & ~1, 2, canvasW);
    const int ch = std::clamp(qRound(srcImg.height() * scale) & ~1, 2, canvasH);
    const int cx = ((canvasW - cw) / 2) & ~1;
    const int cy = ((canvasH - ch) / 2) & ~1;

    if (outContentRect) {
        *outContentRect = QRect(cx, cy, cw, ch);
    }

    QImage scaled = (srcImg.width() == cw && srcImg.height() == ch)
        ? srcImg
        : srcImg.scaled(cw, ch, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    if (cw == canvasW && ch == canvasH) {
        if (scaled.format() != QImage::Format_RGBX8888 && scaled.format() != QImage::Format_RGBA8888) {
            scaled = scaled.convertToFormat(QImage::Format_RGBX8888);
        }
        return scaled;
    }

    QImage canvas(canvasW, canvasH, QImage::Format_RGBX8888);
    canvas.fill(Qt::black);
    QPainter painter(&canvas);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(cx, cy, scaled);
    painter.end();
    return canvas;
}

/// Append a 32-byte ISO/IEC 14496-12 top-level `free` box (`FOHRECT1`) after `mdat` carrying the
/// active image sub-rectangle `(cx, cy, cw, ch)` inside `(frameW, frameH)`.
/// Standard MP4 players ignore `free` boxes, `initBytes` (`ftyp + moov`) stays 100% identical across
/// mixed-aspect slides, and `receiver.js` strips trailing boxes before `SourceBuffer.appendBuffer()`.
void appendCastContentRectBox(const QString& mp4Path, const QSize& frameSize, const QRect& contentRect) {
    QFile f(mp4Path);
    if (!f.open(QIODevice::Append)) return;

    const quint16 fw = static_cast<quint16>(std::clamp(frameSize.width(), 0, 65535));
    const quint16 fh = static_cast<quint16>(std::clamp(frameSize.height(), 0, 65535));
    const QRect eff = contentRect.isValid() ? contentRect : QRect(0, 0, fw, fh);
    const quint16 cx = static_cast<quint16>(std::clamp(eff.x(), 0, 65535));
    const quint16 cy = static_cast<quint16>(std::clamp(eff.y(), 0, 65535));
    const quint16 cw = static_cast<quint16>(std::clamp(eff.width(), 0, 65535));
    const quint16 ch = static_cast<quint16>(std::clamp(eff.height(), 0, 65535));

    uint8_t box[32] = {
        0x00, 0x00, 0x00, 0x20,                         // size = 32
        'f',  'r',  'e',  'e',                          // ISO-BMFF Free Space Box
        'F',  'O',  'H',  'R',  'E',  'C',  'T',  '1',  // FOHMedia content-rect v1 magic
        static_cast<uint8_t>((fw >> 8) & 0xff), static_cast<uint8_t>(fw & 0xff),
        static_cast<uint8_t>((fh >> 8) & 0xff), static_cast<uint8_t>(fh & 0xff),
        static_cast<uint8_t>((cx >> 8) & 0xff), static_cast<uint8_t>(cx & 0xff),
        static_cast<uint8_t>((cy >> 8) & 0xff), static_cast<uint8_t>(cy & 0xff),
        static_cast<uint8_t>((cw >> 8) & 0xff), static_cast<uint8_t>(cw & 0xff),
        static_cast<uint8_t>((ch >> 8) & 0xff), static_cast<uint8_t>(ch & 0xff),
        0x00, 0x00, 0x00, 0x00
    };
    f.write(reinterpret_cast<const char*>(box), sizeof(box));
    f.flush();
}

/// Append a trailing ISO/IEC 14496-12 top-level `free` box (`FOHPREV1`) containing a fast-decode
/// <= 1920x1080 Q=88 JPEG of the exact uniform 16:9 still canvas.
/// When Chromecast switches FROM a live-playing background video (`Plane -1`) TO a 4K still fMP4,
/// `receiver.js` pre-decodes `FOHPREV1` on `Plane 0` while the video continues playing uninterrupted,
/// cuts cleanly on a single VSync with zero frozen video frames, and invisibly promotes the 4K fMP4
/// onto `SurfaceControl` (`Plane -1`) underneath before retiring the temporary `Plane 0` bridge.
void appendCastPreviewJpegBox(const QString& mp4Path, const QImage& uniformCanvasImg) {
    if (uniformCanvasImg.isNull()) return;
    QImage previewImg = uniformCanvasImg;
    if (previewImg.width() > 1920 || previewImg.height() > 1080) {
        previewImg = previewImg.scaled(1920, 1080, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QByteArray jpgBytes;
    {
        QBuffer buf(&jpgBytes);
        if (!buf.open(QIODevice::WriteOnly)) return;
        QImageWriter writer(&buf, "jpeg");
        writer.setQuality(88);
        writer.setOptimizedWrite(true);
        if (!writer.write(previewImg)) return;
    }
    if (jpgBytes.isEmpty() || jpgBytes.size() > 8 * 1024 * 1024) return;

    QFile f(mp4Path);
    if (!f.open(QIODevice::Append)) return;

    const quint32 boxSize = static_cast<quint32>(16 + jpgBytes.size());
    const uint8_t header[16] = {
        static_cast<uint8_t>((boxSize >> 24) & 0xff),
        static_cast<uint8_t>((boxSize >> 16) & 0xff),
        static_cast<uint8_t>((boxSize >> 8) & 0xff),
        static_cast<uint8_t>(boxSize & 0xff),
        'f', 'r', 'e', 'e',
        'F', 'O', 'H', 'P', 'R', 'E', 'V', '1'
    };
    f.write(reinterpret_cast<const char*>(header), sizeof(header));
    f.write(jpgBytes);
    f.flush();
}

/// Encode a pre-sized uniform-canvas still QImage into a W3C MSE fragmented BT.709 H.264 `.mp4`
/// (`ftyp + moov + moof + mdat` + 32-byte `FOHRECT1` `free` metadata box, 18 frames @ 60fps = 0.30s,
/// `-bf 0 -g 60`) so Chromecast / Google TV appends every slide of any aspect ratio onto ONE persistent
/// open `MediaSource` `<video>` stream on the 4K hardware underlay with bit-for-bit identical `ftyp + moov`.
bool encodeStillImageToMp4(const QImage& srcImg, const QRect& contentRect, const QString& finalCachePath) {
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
    const QSize targetEvenSize(evenW, evenH);
    const QRect effectiveRect = contentRect.isValid() ? contentRect : QRect(0, 0, evenW, evenH);
    const QByteArray nv12Bytes = convertImageToBt709Nv12(prepared);
    if (nv12Bytes.isEmpty()) return false;

    const QString tmpPath = finalCachePath + QLatin1Char('.') +
                            QUuid::createUuid().toString(QUuid::Id128).left(12) +
                            QStringLiteral(".tmp.mp4");

    auto finalizeStillMp4 = [&]() -> bool {
        appendCastContentRectBox(tmpPath, targetEvenSize, effectiveRect);
        appendCastPreviewJpegBox(tmpPath, prepared);
        return commitTempCacheFile(tmpPath, finalCachePath);
    };

    // 1. Primary path when ffmpeg is available: encode an 18-frame (0.30s @ 60fps) zero-B-frame (`-bf 0 -g 60`)
    //    BT.709 fragmented MP4 (`ftyp + moov + moof + mdat`, `+skip_trailer`).
    //    - 18 frames (> H.264 MaxDpbFrames = 16 and Chromium kMaxVideoFrames = 4) guarantees immediate preroll
    //      and Frame-0 output on every Android TV hardware MediaCodec without calling MediaSource.endOfStream().
    //    - Uniform `(maxW, maxH)` canvas + deterministic SPS/PPS produces bit-for-bit identical `ftyp + moov`
    //      headers across mixed-aspect / mixed-size images, allowing receiver.js to append pure `moof + mdat`
    //      fragments with zero `DemuxerStream::kConfigChanged` and zero `MediaCodec` reconfiguration.
    const QString ffmpegExe = findFfmpegExecutable();
    if (!ffmpegExe.isEmpty()) {
        const QString sizeArg = QStringLiteral("%1x%2").arg(evenW).arg(evenH);
        const QString padFilter = QStringLiteral("tpad=stop=17:stop_mode=clone");
        auto runFfmpegStill = [&](const QStringList& extraPreArgs, const QStringList& encodeArgs) -> bool {
            QFile::remove(tmpPath);
            QStringList args;
            args << QStringLiteral("-v") << QStringLiteral("error") << QStringLiteral("-y");
            args << extraPreArgs;
            args << QStringLiteral("-f") << QStringLiteral("rawvideo")
                 << QStringLiteral("-pix_fmt") << QStringLiteral("nv12")
                 << QStringLiteral("-color_range") << QStringLiteral("tv")
                 << QStringLiteral("-colorspace") << QStringLiteral("bt709")
                 << QStringLiteral("-color_primaries") << QStringLiteral("bt709")
                 << QStringLiteral("-color_trc") << QStringLiteral("bt709")
                 << QStringLiteral("-s") << sizeArg
                 << QStringLiteral("-r") << QStringLiteral("60")
                 << QStringLiteral("-i") << QStringLiteral("pipe:0");
            args << encodeArgs;
            args << QStringLiteral("-color_range") << QStringLiteral("tv")
                 << QStringLiteral("-colorspace") << QStringLiteral("bt709")
                 << QStringLiteral("-color_primaries") << QStringLiteral("bt709")
                 << QStringLiteral("-color_trc") << QStringLiteral("bt709")
                 << QStringLiteral("-movflags")
                 << QStringLiteral("+frag_keyframe+empty_moov+default_base_moof+skip_trailer")
                 << tmpPath;

            QProcess proc;
            proc.start(ffmpegExe, args);
            if (!proc.waitForStarted(3000)) {
                return false;
            }
            proc.write(nv12Bytes);
            proc.closeWriteChannel();
            return proc.waitForFinished(15000) &&
                   proc.exitStatus() == QProcess::NormalExit &&
                   proc.exitCode() == 0 &&
                   QFileInfo(tmpPath).size() > 256 &&
                   isMp4WithinCastHardwareLevel(tmpPath, 51);
        };

#if defined(Q_OS_LINUX)
        const QString vaapiNode = findLinuxVaapiRenderNode();
        if (!vaapiNode.isEmpty()) {
            if (runFfmpegStill(
                    {QStringLiteral("-vaapi_device"), vaapiNode},
                    {QStringLiteral("-vf"), padFilter + QStringLiteral(",hwupload"),
                     QStringLiteral("-c:v"), QStringLiteral("h264_vaapi"),
                     QStringLiteral("-bf"), QStringLiteral("0"),
                     QStringLiteral("-g"), QStringLiteral("60"),
                     QStringLiteral("-qp"), QStringLiteral("18"),
                     QStringLiteral("-level:v"), QStringLiteral("5.1")})) {
                return finalizeStillMp4();
            }
        }
        if (hasLinuxNvidiaDevice()) {
            if (runFfmpegStill(
                    {},
                    {QStringLiteral("-vf"), padFilter,
                     QStringLiteral("-c:v"), QStringLiteral("h264_nvenc"),
                     QStringLiteral("-bf"), QStringLiteral("0"),
                     QStringLiteral("-g"), QStringLiteral("60"),
                     QStringLiteral("-preset"), QStringLiteral("p4"),
                     QStringLiteral("-rc"), QStringLiteral("constqp"),
                     QStringLiteral("-qp"), QStringLiteral("18"),
                     QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                     QStringLiteral("-level:v"), QStringLiteral("5.1")})) {
                return finalizeStillMp4();
            }
        }
#endif
        // Deterministic software `libx264` (`pic_init_qp_minus26 = 0`, `max_num_reorder_frames = 0`,
        // `pic_order_cnt_type = 2`) runs in ~85 ms for 1 frame + 17 `P_SKIP` clones on Apple Silicon / x86_64
        // and guarantees bit-for-bit identical `ftyp + moov` across all slides (unlike `h264_videotoolbox`,
        // which varies PPS QP/level per image and omits VUI bitstream reorder restrictions).
        if (runFfmpegStill(
                {},
                {QStringLiteral("-vf"), padFilter,
                 QStringLiteral("-c:v"), QStringLiteral("libx264"),
                 QStringLiteral("-threads"), QStringLiteral("2"),
                 QStringLiteral("-bf"), QStringLiteral("0"),
                 QStringLiteral("-g"), QStringLiteral("60"),
                 QStringLiteral("-preset"), QStringLiteral("veryfast"),
                 QStringLiteral("-crf"), QStringLiteral("18"),
                 QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                 QStringLiteral("-level:v"), QStringLiteral("5.1")})) {
            return finalizeStillMp4();
        }
#if defined(Q_OS_MACOS)
        // Secondary macOS fallback only if a custom `ffmpeg` binary was compiled without `libx264`
        if (runFfmpegStill(
                {},
                {QStringLiteral("-vf"), padFilter,
                 QStringLiteral("-c:v"), QStringLiteral("h264_videotoolbox"),
                 QStringLiteral("-realtime"), QStringLiteral("1"),
                 QStringLiteral("-allow_sw"), QStringLiteral("1"),
                 QStringLiteral("-bf"), QStringLiteral("0"),
                 QStringLiteral("-g"), QStringLiteral("60"),
                 QStringLiteral("-q:v"), QStringLiteral("75"),
                 QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                 QStringLiteral("-level:v"), QStringLiteral("5.1")})) {
            return finalizeStillMp4();
        }
#endif
        QFile::remove(tmpPath);
    }

    // 2. Fallback when standalone host does not have ffmpeg CLI installed: in-process Qt6 Multimedia
    //    hardware encode using 4:2:0 Format_NV12 (`receiver.js` remuxes standard MP4 -> MSE fMP4 in RAM).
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
        recorder.setVideoResolution(targetEvenSize);
        recorder.setVideoFrameRate(30.0);
        recorder.setOutputLocation(QUrl::fromLocalFile(tmpPath));

        constexpr int kTotalFrames = 18;
        constexpr qint64 kFrameDurUs = 33333;
        int framesSent = 0;
        bool stopping = false;
        bool failed = false;

        auto pumpFrames = [&]() {
            if (stopping || failed) return;
            if (recorder.recorderState() != QMediaRecorder::RecordingState) return;
            while (framesSent < kTotalFrames) {
                const qint64 startUs = static_cast<qint64>(framesSent) * kFrameDurUs;
                QVideoFrame frame = buildVideoFrameFromNv12(
                    targetEvenSize, nv12Bytes, 0.0, startUs, startUs + kFrameDurUs);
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

    if (QFileInfo::exists(tmpPath) && QFileInfo(tmpPath).size() > 256 &&
        isMp4WithinCastHardwareLevel(tmpPath, 51)) {
        return finalizeStillMp4();
    }
    QFile::remove(tmpPath);
    return false;
}

/// Verify whether an `.mp4`/`.m4v` video is already normalized for direct zero-transcode Cast MSE splicing:
/// - 8-bit 4:2:0 H.264 Level <= `maxLevelIdc`
/// - Exact 16:9 coded frame aspect ratio (so Android TV `SurfaceControl` never stretches between 16:9 stills and letterbox videos)
/// - Silent (no audio track skewing duration or wasting CastV2 bandwidth) and multi-keyframe GOP cadence.
bool isDirectCastNormalizedMp4(const QString& mp4Path, int maxLevelIdc = 52) {
    bool hasAvc = false;
    QSize codedSize;
    bool hasAudio = false;
    bool singleLongGop = false;
    const bool avcOk = inspectIsoBmffAvcInfo(mp4Path, maxLevelIdc, &hasAvc, nullptr, &codedSize, &hasAudio, &singleLongGop);
    if (!avcOk || !hasAvc || hasAudio || singleLongGop) {
        return false;
    }
    if (!codedSize.isEmpty() && std::abs(codedSize.width() * 9 - codedSize.height() * 16) > 18) {
        return false;
    }
    return true;
}

/// Transcode an oversized, non-16:9, non-BT.709, audio-carrying, or non-MP4/WebM video into a silent VBR H.264 `.mp4`
/// sized to fit safely in Chromecast's Blob RAM budget (even for 7+ minute videos).
/// When `normalizeTo16x9Canvas` is true (Chromecast), non-16:9 videos (e.g. `1920x640` letterbox loops) are centered
/// onto an exact 16:9 BT.709 studio-range canvas with a `FOHRECT1` active-content box so Chromecast's single
/// `<video>` `SurfaceControl` underlay stays permanently at `scale(1, 1)` + `BT.709` with zero aspect-stretch or CSC flash!
bool transcodeVideoToCastMp4(const QString& inVideoPath,
                             int maxDim,
                             const QString& finalCachePath,
                             bool normalizeTo16x9Canvas = true) {
    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();
    const QString tmpPath = finalCachePath + QLatin1Char('.') +
                            QUuid::createUuid().toString(QUuid::Id128).left(12) +
                            QStringLiteral(".tmp.mp4");

    // 1. Prefer ffmpeg when installed (20-40x realtime, exact bitrate ceiling, strips audio with -an)
    const QString ffmpegExe = findFfmpegExecutable();
    QSize probedSize;
    double durSec = 0.0;
    probeVideoStreamInfo(ffmpegExe, inVideoPath, &durSec, &probedSize);

    int canvasW = maxW;
    int canvasH = maxH;
    QRect activeRect(0, 0, canvasW, canvasH);
    bool hasKnownActiveRect = false;
    if (normalizeTo16x9Canvas && probedSize.isValid() && probedSize.width() > 0 && probedSize.height() > 0) {
        const int srcW = probedSize.width();
        const int srcH = probedSize.height();
        const int neededW = std::max(srcW, ((srcH * 16) + 8) / 9);
        const int maxUnits = std::max(20, maxW / 32);
        const int unit = std::clamp((neededW + 31) / 32, 20, maxUnits);
        canvasW = unit * 32; // Exact even 16:9 width (e.g. 1920 for 1920x640, 1280 for 1280x720, 3840 for 4K)
        canvasH = unit * 18; // Exact even 16:9 height (e.g. 1080, 720, 2160)
        const double s = std::min(static_cast<double>(canvasW) / srcW,
                                  static_cast<double>(canvasH) / srcH);
        const int cw = std::clamp(qRound(srcW * s) & ~1, 2, canvasW);
        const int ch = std::clamp(qRound(srcH * s) & ~1, 2, canvasH);
        const int cx = ((canvasW - cw) / 2) & ~1;
        const int cy = ((canvasH - ch) / 2) & ~1;
        activeRect = QRect(cx, cy, cw, ch);
        hasKnownActiveRect = true;
    }

    auto finalizeCastVideo = [&]() -> bool {
        if (normalizeTo16x9Canvas && hasKnownActiveRect) {
            appendCastContentRectBox(tmpPath, QSize(canvasW, canvasH), activeRect);
        }
        return commitTempCacheFile(tmpPath, finalCachePath);
    };

    if (!ffmpegExe.isEmpty()) {
        // Target <= ~40 MiB total output so multi-minute videos always fit cleanly in Cast Blob RAM
        const int effBitrateW = normalizeTo16x9Canvas ? canvasW : maxW;
        int maxRateKbps = (effBitrateW >= 3000) ? 10000 : (effBitrateW >= 1800 ? 6000 : 3500);
        if (durSec > 1.0) {
            const int budgetKbps = static_cast<int>((40LL * 1024 * 8) / std::max(1.0, durSec));
            maxRateKbps = std::clamp(budgetKbps, 400, maxRateKbps);
        }
        const int bufSizeKbps = maxRateKbps * 2;
        const int targetRateKbps = std::max(350, (maxRateKbps * 4) / 5);
        const QString vfExpr = normalizeTo16x9Canvas
            ? QStringLiteral(
                  "scale='min(%1,iw)':'min(%2,ih)':force_original_aspect_ratio=decrease:out_color_matrix=bt709:out_range=tv,"
                  "scale=trunc(iw/2)*2:trunc(ih/2)*2,"
                  "pad=%1:%2:(ow-iw)/2:(oh-ih)/2:black,"
                  "setsar=1,"
                  "setparams=range=tv:colorspace=bt709:color_primaries=bt709:color_trc=bt709")
                  .arg(canvasW).arg(canvasH)
            : QStringLiteral(
                  "scale='min(%1,iw)':'min(%2,ih)':force_original_aspect_ratio=decrease,"
                  "scale=trunc(iw/2)*2:trunc(ih/2)*2").arg(maxW).arg(maxH);

#if defined(Q_OS_LINUX)
        // 1a. Linux GPU hardware transcoding (VA-API for Intel/AMD, NVENC for NVIDIA) keeps CPU near 0%
        //     during live 60/120 Hz presentations while matching exact Cast VBR & Level <= 5.1/5.2 caps.
        const QString vaapiNode = findLinuxVaapiRenderNode();
        if (!vaapiNode.isEmpty()) {
            QFile::remove(tmpPath);
            QProcess hwProc;
            hwProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-vaapi_device"), vaapiNode,
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-map"), QStringLiteral("0:v:0"),
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr + QStringLiteral(",format=nv12,hwupload"),
                QStringLiteral("-c:v"), QStringLiteral("h264_vaapi"),
                QStringLiteral("-g"), QStringLiteral("30"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-color_range"), QStringLiteral("tv"),
                QStringLiteral("-colorspace"), QStringLiteral("bt709"),
                QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
                QStringLiteral("-color_trc"), QStringLiteral("bt709"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (hwProc.waitForFinished(180000) &&
                hwProc.exitStatus() == QProcess::NormalExit &&
                hwProc.exitCode() == 0) {
                const qint64 outBytes = QFileInfo(tmpPath).size();
                if (outBytes > 256 && outBytes <= kMaxCastVideoCeilingBytes &&
                    isMp4WithinCastHardwareLevel(tmpPath)) {
                    return finalizeCastVideo();
                }
            }
            QFile::remove(tmpPath);
        }

        if (hasLinuxNvidiaDevice()) {
            QFile::remove(tmpPath);
            QProcess nvProc;
            nvProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-map"), QStringLiteral("0:v:0"),
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), QStringLiteral("h264_nvenc"),
                QStringLiteral("-g"), QStringLiteral("30"),
                QStringLiteral("-preset"), QStringLiteral("p4"),
                QStringLiteral("-rc"), QStringLiteral("vbr"),
                QStringLiteral("-cq"), QStringLiteral("23"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-color_range"), QStringLiteral("tv"),
                QStringLiteral("-colorspace"), QStringLiteral("bt709"),
                QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
                QStringLiteral("-color_trc"), QStringLiteral("bt709"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (nvProc.waitForFinished(180000) &&
                nvProc.exitStatus() == QProcess::NormalExit &&
                nvProc.exitCode() == 0) {
                const qint64 outBytes = QFileInfo(tmpPath).size();
                if (outBytes > 256 && outBytes <= kMaxCastVideoCeilingBytes &&
                    isMp4WithinCastHardwareLevel(tmpPath)) {
                    return finalizeCastVideo();
                }
            }
            QFile::remove(tmpPath);
        }
#elif defined(Q_OS_MACOS)
        // 1a. macOS Apple Silicon / Intel hardware VideoToolbox transcoding keeps CPU near 0% during live shows
        {
            QFile::remove(tmpPath);
            QProcess vtProc;
            vtProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("videotoolbox"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-map"), QStringLiteral("0:v:0"),
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), QStringLiteral("h264_videotoolbox"),
                QStringLiteral("-g"), QStringLiteral("30"),
                QStringLiteral("-realtime"), QStringLiteral("0"),
                QStringLiteral("-allow_sw"), QStringLiteral("1"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-color_range"), QStringLiteral("tv"),
                QStringLiteral("-colorspace"), QStringLiteral("bt709"),
                QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
                QStringLiteral("-color_trc"), QStringLiteral("bt709"),
                QStringLiteral("-profile:v"), QStringLiteral("high"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (vtProc.waitForFinished(180000) &&
                vtProc.exitStatus() == QProcess::NormalExit &&
                vtProc.exitCode() == 0) {
                const qint64 outBytes = QFileInfo(tmpPath).size();
                if (outBytes > 256 && outBytes <= kMaxCastVideoCeilingBytes &&
                    isMp4WithinCastHardwareLevel(tmpPath)) {
                    return finalizeCastVideo();
                }
            }
            QFile::remove(tmpPath);
        }
#elif defined(Q_OS_WIN)
        // 1a. Windows GPU hardware transcoding (NVIDIA NVENC, Intel QSV, AMD AMF)
        for (const QString& hwCodec : {QStringLiteral("h264_nvenc"), QStringLiteral("h264_qsv"), QStringLiteral("h264_amf")}) {
            QFile::remove(tmpPath);
            QProcess hwProc;
            hwProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-map"), QStringLiteral("0:v:0"),
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), hwCodec,
                QStringLiteral("-g"), QStringLiteral("30"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-color_range"), QStringLiteral("tv"),
                QStringLiteral("-colorspace"), QStringLiteral("bt709"),
                QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
                QStringLiteral("-color_trc"), QStringLiteral("bt709"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (hwProc.waitForFinished(180000) &&
                hwProc.exitStatus() == QProcess::NormalExit &&
                hwProc.exitCode() == 0) {
                const qint64 outBytes = QFileInfo(tmpPath).size();
                if (outBytes > 256 && outBytes <= kMaxCastVideoCeilingBytes &&
                    isMp4WithinCastHardwareLevel(tmpPath)) {
                    return finalizeCastVideo();
                }
            }
            QFile::remove(tmpPath);
        }
#endif

        QProcess proc;
        proc.start(ffmpegExe, {
            QStringLiteral("-nostdin"),
            QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-y"),
            QStringLiteral("-i"), inVideoPath,
            QStringLiteral("-map"), QStringLiteral("0:v:0"),
            QStringLiteral("-an"),
            QStringLiteral("-vf"), vfExpr,
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-threads"), QStringLiteral("2"),
            QStringLiteral("-g"), QStringLiteral("30"),
            QStringLiteral("-preset"), QStringLiteral("veryfast"),
            QStringLiteral("-crf"), QStringLiteral("23"),
            QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
            QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
            QStringLiteral("-color_range"), QStringLiteral("tv"),
            QStringLiteral("-colorspace"), QStringLiteral("bt709"),
            QStringLiteral("-color_primaries"), QStringLiteral("bt709"),
            QStringLiteral("-color_trc"), QStringLiteral("bt709"),
            QStringLiteral("-level:v"), QStringLiteral("5.1"),
            QStringLiteral("-movflags"), QStringLiteral("+faststart"),
            tmpPath
        });
        // Allow up to 180s for long 4K multi-minute transcodes on first cache build
        if (proc.waitForFinished(180000) &&
            proc.exitStatus() == QProcess::NormalExit &&
            proc.exitCode() == 0 &&
            QFileInfo(tmpPath).size() > 256) {
            return finalizeCastVideo();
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
        bool playerEnded = false;
        bool pausedForBackpressure = false;
        bool stopping = false;
        bool failed = false;
        QSize targetSize;
        qint64 lastEndUs = 0;
        QQueue<QVideoFrame> pendingFrames;

        auto pumpFrames = [&]() {
            if (stopping || failed) return;
            if (recorder.recorderState() != QMediaRecorder::RecordingState) return;
            while (!pendingFrames.isEmpty()) {
                if (!videoInput.sendVideoFrame(pendingFrames.head())) {
                    break;
                }
                pendingFrames.dequeue();
            }
            if (pausedForBackpressure && !playerEnded && pendingFrames.size() <= 4) {
                pausedForBackpressure = false;
                player.play();
            }
            if (playerEnded && pendingFrames.isEmpty() && recorderStarted && !stopping) {
                stopping = true;
                recorder.stop();
            }
        };

        QObject::connect(&videoInput, &QVideoFrameInput::readyToSendVideoFrame, &loop, pumpFrames);

        QObject::connect(&sink, &QVideoSink::videoFrameChanged, &loop, [&](const QVideoFrame& frame) {
            if (!frame.isValid() || stopping || failed) return;
            QImage img = frame.toImage();
            if (img.isNull()) return;
            if (img.width() > maxW || img.height() > maxH) {
                img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            const int evenW = std::clamp(img.width() & ~1, 128, 3840);
            const int evenH = std::clamp(img.height() & ~1, 128, 2160);
            if (!recorderStarted) {
                if (normalizeTo16x9Canvas) {
                    const int neededW = std::max(evenW, ((evenH * 16) + 8) / 9);
                    const int maxUnits = std::max(20, maxW / 32);
                    const int unit = std::clamp((neededW + 31) / 32, 20, maxUnits);
                    canvasW = unit * 32;
                    canvasH = unit * 18;
                    targetSize = QSize(canvasW, canvasH);
                } else {
                    targetSize = QSize(evenW, evenH);
                }
            }
            if (normalizeTo16x9Canvas && img.size() != targetSize) {
                const double s = std::min(static_cast<double>(targetSize.width()) / std::max(1, img.width()),
                                          static_cast<double>(targetSize.height()) / std::max(1, img.height()));
                const int cw = std::clamp(qRound(img.width() * s) & ~1, 2, targetSize.width());
                const int ch = std::clamp(qRound(img.height() * s) & ~1, 2, targetSize.height());
                const int cx = ((targetSize.width() - cw) / 2) & ~1;
                const int cy = ((targetSize.height() - ch) / 2) & ~1;
                activeRect = QRect(cx, cy, cw, ch);
                hasKnownActiveRect = true;
                QImage scaled = (img.width() == cw && img.height() == ch)
                    ? img
                    : img.scaled(cw, ch, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                QImage padded(targetSize, QImage::Format_RGBX8888);
                padded.fill(Qt::black);
                QPainter p(&padded);
                p.setCompositionMode(QPainter::CompositionMode_Source);
                p.drawImage(cx, cy, scaled);
                p.end();
                img = std::move(padded);
            } else if (img.size() != targetSize) {
                img = img.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
            const QByteArray nv12 = convertImageToBt709Nv12(img);
            if (nv12.isEmpty()) return;

            qint64 startUs = frame.startTime();
            qint64 endUs = frame.endTime();
            if (startUs < 0 || startUs < lastEndUs) {
                startUs = lastEndUs;
            }
            if (endUs <= startUs) {
                endUs = startUs + 33333;
            }
            lastEndUs = endUs;

            pendingFrames.enqueue(buildVideoFrameFromNv12(targetSize, nv12, 0.0, startUs, endUs));

            if (!recorderStarted) {
                recorderStarted = true;
                recorder.setVideoResolution(targetSize);
                recorder.setVideoFrameRate(30.0);
                recorder.record();
            }
            pumpFrames();
            if (!playerEnded && !pausedForBackpressure && pendingFrames.size() >= 12) {
                pausedForBackpressure = true;
                player.pause();
            }
        });

        QObject::connect(&player, &QMediaPlayer::mediaStatusChanged, &loop, [&](QMediaPlayer::MediaStatus status) {
            if (status == QMediaPlayer::EndOfMedia) {
                playerEnded = true;
                if (!recorderStarted) {
                    loop.quit();
                } else {
                    pumpFrames();
                }
            } else if (status == QMediaPlayer::InvalidMedia) {
                failed = true;
                loop.quit();
            }
        });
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
        timeout.start(180000);

        player.setSource(QUrl::fromLocalFile(inVideoPath));
        player.setPlaybackRate(4.0);
        player.play();
        loop.exec();
        player.stop();
    }

    return finalizeCastVideo();
}

/// Remux or hardware-transcode any video (`.mov`, `.mkv`, `.avi`, non-faststart `.mp4`, or oversized clip)
/// into a silent (`-an`) `+faststart` 8-bit 4:2:0 H.264 `.mp4` capped within `maxDim` for HTTP Range streaming.
/// Unlike Cast's 40 MiB RAM-Blob budget, Web views stream via 256 KiB HTTP Range requests with zero file-size cap.
bool transcodeVideoToWebMp4(const QString& inVideoPath, int maxDim, const QString& finalCachePath) {
    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();
    const QString tmpPath = finalCachePath + QLatin1Char('.') +
                            QUuid::createUuid().toString(QUuid::Id128).left(12) +
                            QStringLiteral(".tmp.mp4");

    const QString ffmpegExe = findFfmpegExecutable();
    if (!ffmpegExe.isEmpty()) {
        // 0. Zero-reencode lossless remux fast-path (<100 ms, 0% encoder load) when the source container
        //    (e.g. macOS `.mov` or non-faststart `.mp4`) already holds an 8-bit 4:2:0 H.264 stream <= (maxW, maxH).
        bool srcHasAvc = false;
        bool srcFastStart = false;
        QSize srcCodedSize;
        const bool srcAvcCompatible =
            inspectIsoBmffAvcInfo(inVideoPath, 52, &srcHasAvc, &srcFastStart, &srcCodedSize);
        if (srcAvcCompatible && srcHasAvc &&
            !srcCodedSize.isEmpty() &&
            srcCodedSize.width() <= maxW &&
            srcCodedSize.height() <= maxH) {
            QFile::remove(tmpPath);
            QProcess copyProc;
            copyProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-map"), QStringLiteral("0:v:0"),
                QStringLiteral("-an"),
                QStringLiteral("-c:v"), QStringLiteral("copy"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (copyProc.waitForFinished(60000) &&
                copyProc.exitStatus() == QProcess::NormalExit &&
                copyProc.exitCode() == 0 &&
                QFileInfo(tmpPath).size() > 256) {
                bool remuxHasAvc = false;
                bool remuxFast = false;
                if (inspectIsoBmffAvcInfo(tmpPath, 52, &remuxHasAvc, &remuxFast, nullptr) &&
                    remuxHasAvc && remuxFast) {
                    return commitTempCacheFile(tmpPath, finalCachePath);
                }
            }
            QFile::remove(tmpPath);
        }

        const int targetRateKbps = (maxW >= 3000) ? 14000 : (maxW >= 2400 ? 8500 : (maxW >= 1800 ? 5500 : 3000));
        const int maxRateKbps    = (maxW >= 3000) ? 18000 : (maxW >= 2400 ? 11000 : (maxW >= 1800 ? 7500 : 4200));
        const int bufSizeKbps    = maxRateKbps * 2;
        const QString vfExpr = QStringLiteral(
            "scale='min(%1,iw)':'min(%2,ih)':force_original_aspect_ratio=decrease,"
            "scale=trunc(iw/2)*2:trunc(ih/2)*2").arg(maxW).arg(maxH);

        auto verifyWebMp4 = [&]() -> bool {
            if (QFileInfo(tmpPath).size() <= 256) return false;
            bool outHasAvc = false;
            bool outFast = false;
            return inspectIsoBmffAvcInfo(tmpPath, 52, &outHasAvc, &outFast, nullptr) && outHasAvc && outFast;
        };

#if defined(Q_OS_LINUX)
        const QString vaapiNode = findLinuxVaapiRenderNode();
        if (!vaapiNode.isEmpty()) {
            QFile::remove(tmpPath);
            QProcess hwProc;
            hwProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-vaapi_device"), vaapiNode,
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr + QStringLiteral(",format=nv12,hwupload"),
                QStringLiteral("-c:v"), QStringLiteral("h264_vaapi"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (hwProc.waitForFinished(180000) &&
                hwProc.exitStatus() == QProcess::NormalExit &&
                hwProc.exitCode() == 0 &&
                verifyWebMp4()) {
                return commitTempCacheFile(tmpPath, finalCachePath);
            }
            QFile::remove(tmpPath);
        }

        if (hasLinuxNvidiaDevice()) {
            QFile::remove(tmpPath);
            QProcess nvProc;
            nvProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), QStringLiteral("h264_nvenc"),
                QStringLiteral("-preset"), QStringLiteral("p4"),
                QStringLiteral("-rc"), QStringLiteral("vbr"),
                QStringLiteral("-cq"), QStringLiteral("22"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (nvProc.waitForFinished(180000) &&
                nvProc.exitStatus() == QProcess::NormalExit &&
                nvProc.exitCode() == 0 &&
                verifyWebMp4()) {
                return commitTempCacheFile(tmpPath, finalCachePath);
            }
            QFile::remove(tmpPath);
        }
#elif defined(Q_OS_MACOS)
        {
            QFile::remove(tmpPath);
            QProcess vtProc;
            vtProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("videotoolbox"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), QStringLiteral("h264_videotoolbox"),
                QStringLiteral("-realtime"), QStringLiteral("0"),
                QStringLiteral("-allow_sw"), QStringLiteral("1"),
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-profile:v"), QStringLiteral("high"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (vtProc.waitForFinished(180000) &&
                vtProc.exitStatus() == QProcess::NormalExit &&
                vtProc.exitCode() == 0 &&
                verifyWebMp4()) {
                return commitTempCacheFile(tmpPath, finalCachePath);
            }
            QFile::remove(tmpPath);
        }
#elif defined(Q_OS_WIN)
        for (const QString& hwCodec : {QStringLiteral("h264_nvenc"), QStringLiteral("h264_qsv"), QStringLiteral("h264_amf")}) {
            QFile::remove(tmpPath);
            QProcess hwProc;
            hwProc.start(ffmpegExe, {
                QStringLiteral("-nostdin"),
                QStringLiteral("-v"), QStringLiteral("error"),
                QStringLiteral("-y"),
                QStringLiteral("-hwaccel"), QStringLiteral("auto"),
                QStringLiteral("-i"), inVideoPath,
                QStringLiteral("-an"),
                QStringLiteral("-vf"), vfExpr,
                QStringLiteral("-c:v"), hwCodec,
                QStringLiteral("-b:v"), QStringLiteral("%1k").arg(targetRateKbps),
                QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
                QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
                QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
                QStringLiteral("-level:v"), QStringLiteral("5.1"),
                QStringLiteral("-movflags"), QStringLiteral("+faststart"),
                tmpPath
            });
            if (hwProc.waitForFinished(180000) &&
                hwProc.exitStatus() == QProcess::NormalExit &&
                hwProc.exitCode() == 0 &&
                verifyWebMp4()) {
                return commitTempCacheFile(tmpPath, finalCachePath);
            }
            QFile::remove(tmpPath);
        }
#endif

        QProcess proc;
        proc.start(ffmpegExe, {
            QStringLiteral("-nostdin"),
            QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-y"),
            QStringLiteral("-i"), inVideoPath,
            QStringLiteral("-an"),
            QStringLiteral("-vf"), vfExpr,
            QStringLiteral("-c:v"), QStringLiteral("libx264"),
            QStringLiteral("-threads"), QStringLiteral("2"),
            QStringLiteral("-preset"), QStringLiteral("veryfast"),
            QStringLiteral("-crf"), QStringLiteral("22"),
            QStringLiteral("-maxrate"), QStringLiteral("%1k").arg(maxRateKbps),
            QStringLiteral("-bufsize"), QStringLiteral("%1k").arg(bufSizeKbps),
            QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"),
            QStringLiteral("-level:v"), QStringLiteral("5.1"),
            QStringLiteral("-movflags"), QStringLiteral("+faststart"),
            tmpPath
        });
        if (proc.waitForFinished(180000) &&
            proc.exitStatus() == QProcess::NormalExit &&
            proc.exitCode() == 0 &&
            verifyWebMp4()) {
            return commitTempCacheFile(tmpPath, finalCachePath);
        }
        QFile::remove(tmpPath);
    }

    // Fallback to shared Cast/Qt6 Multimedia encoder cascade (avconvert on macOS / Qt6 QMediaRecorder)
    return transcodeVideoToCastMp4(inVideoPath, maxDim, finalCachePath, /*normalizeTo16x9Canvas=*/false);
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

QByteArray buildMediaChunkJsonPrefix(const QString& mediaId,
                                     const QString& mimeType,
                                     int totalChunks) {
    QByteArray prefix;
    prefix.reserve(96 + mediaId.size() + mimeType.size());
    prefix.append("{\"type\":\"media_chunk\",\"mediaId\":\"");
    prefix.append(escapeJsonStringContent(mediaId));
    prefix.append("\",\"mimeType\":\"");
    prefix.append(escapeJsonStringContent(mimeType));
    prefix.append("\",\"totalChunks\":");
    prefix.append(QByteArray::number(totalChunks));
    prefix.append(",\"chunkIndex\":");
    return prefix;
}

PreparedCastMedia makeDiskPreparedMedia(const QString& mediaId,
                                        const QString& mimeType,
                                        const QString& diskPath) {
    const QFileInfo fi(diskPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        return {};
    }
    static_assert(PreparedCastMedia::kRawChunkBytes % 3 == 0,
                  "Raw chunk size must be divisible by 3 to avoid mid-stream base64 padding");
    PreparedCastMedia out;
    out.mediaId = mediaId;
    out.mimeType = mimeType;
    out.diskFilePath = diskPath;
    out.totalRawBytes = fi.size();
    out.totalChunks = static_cast<int>(
        (out.totalRawBytes + PreparedCastMedia::kRawChunkBytes - 1) / PreparedCastMedia::kRawChunkBytes);
    out.jsonPrefixUtf8 = buildMediaChunkJsonPrefix(mediaId, mimeType, out.totalChunks);
    return out;
}

PreparedCastMedia makeInMemoryPreparedMedia(const QString& mediaId,
                                            const QString& mimeType,
                                            QByteArray&& bytes) {
    if (bytes.isEmpty()) {
        return {};
    }
    PreparedCastMedia out;
    out.mediaId = mediaId;
    out.mimeType = mimeType;
    out.totalRawBytes = bytes.size();
    out.inMemoryBytes = std::move(bytes);
    out.totalChunks = static_cast<int>(
        (out.totalRawBytes + PreparedCastMedia::kRawChunkBytes - 1) / PreparedCastMedia::kRawChunkBytes);
    out.jsonPrefixUtf8 = buildMediaChunkJsonPrefix(mediaId, mimeType, out.totalChunks);
    return out;
}
} // namespace

bool isCastCompatibleAvcMp4(const QString& mp4Path, int maxLevelIdc) {
    bool hasAvc = false;
    const bool ok = inspectMp4AvcStream(mp4Path, maxLevelIdc, &hasAvc);
    return hasAvc && ok;
}

bool isWebDirectStreamableVideo(const QString& videoPath, int maxDim) {
    const QFileInfo fi(videoPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        return false;
    }
    const QSize maxEnv = maxEnvelopeForCastDim(maxDim > 0 ? maxDim : 1920);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();
    const QString ext = fi.suffix().toLower();

    if (ext == QLatin1String("mp4") || ext == QLatin1String("m4v")) {
        bool hasAvc = false;
        bool fastStart = false;
        QSize codedSize;
        const bool avcOk = inspectIsoBmffAvcInfo(videoPath, 52, &hasAvc, &fastStart, &codedSize);
        if (!avcOk || !hasAvc || !fastStart) {
            return false;
        }
        if (!codedSize.isEmpty() && (codedSize.width() > maxW || codedSize.height() > maxH)) {
            return false;
        }
        return true;
    }

    if (ext == QLatin1String("webm")) {
        // Direct-stream compact WebM clips or when Web Max Resolution is uncapped 4K
        return maxW >= 3840 || fi.size() <= 24LL * 1024 * 1024;
    }

    return false;
}

bool tryResolveReadyWebVideo(const QString& sourcePath,
                             int maxDim,
                             QString* outServePath,
                             QByteArray* outMimeType) {
    const QFileInfo fi(sourcePath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        return false;
    }
    const int effMaxDim = (maxDim > 0) ? maxDim : webVideoPrewarmMaxDim();
    const int maxW = maxEnvelopeForCastDim(effMaxDim).width();

    if (isWebDirectStreamableVideo(sourcePath, maxW)) {
        if (outServePath) *outServePath = sourcePath;
        if (outMimeType) {
            *outMimeType = (fi.suffix().compare(QLatin1String("webm"), Qt::CaseInsensitive) == 0)
                ? QByteArrayLiteral("video/webm")
                : QByteArrayLiteral("video/mp4");
        }
        return true;
    }

    const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "web_vid_v1");
    if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
        if (outServePath) *outServePath = cacheMp4;
        if (outMimeType) *outMimeType = QByteArrayLiteral("video/mp4");
        return true;
    }
    return false;
}

QString ensureWebVideoCachedSync(const QString& sourcePath,
                                 int maxDim,
                                 QByteArray* outMimeType) {
    QString readyPath;
    QByteArray readyMime;
    if (tryResolveReadyWebVideo(sourcePath, maxDim, &readyPath, &readyMime)) {
        if (outMimeType) *outMimeType = readyMime;
        return readyPath;
    }

    const QFileInfo fi(sourcePath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) {
        return {};
    }

    pruneCastMediaCacheOnce();

    const int effMaxDim = (maxDim > 0) ? maxDim : webVideoPrewarmMaxDim();
    const int maxW = maxEnvelopeForCastDim(effMaxDim).width();
    const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "web_vid_v1");

    ensureCachedMp4BuiltOnce(cacheMp4, [&]() {
        transcodeVideoToWebMp4(sourcePath, maxW, cacheMp4);
    });

    if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
        if (outMimeType) *outMimeType = QByteArrayLiteral("video/mp4");
        return cacheMp4;
    }

    // Graceful raw fallback if no H.264 encoder is installed on a minimal host
    if (outMimeType) {
        const QString ext = fi.suffix().toLower();
        if (ext == QLatin1String("webm")) *outMimeType = QByteArrayLiteral("video/webm");
        else if (ext == QLatin1String("mov")) *outMimeType = QByteArrayLiteral("video/quicktime");
        else if (ext == QLatin1String("avi")) *outMimeType = QByteArrayLiteral("video/x-msvideo");
        else if (ext == QLatin1String("mkv")) *outMimeType = QByteArrayLiteral("video/x-matroska");
        else *outMimeType = QByteArrayLiteral("video/mp4");
    }
    return sourcePath;
}

QByteArray PreparedCastMedia::buildChunkPayload(int chunkIndex, QFile* reusableOpenFile) const {
    if (!isValid() || chunkIndex < 0 || chunkIndex >= totalChunks) {
        return {};
    }

    const qint64 offset = static_cast<qint64>(chunkIndex) * static_cast<qint64>(kRawChunkBytes);
    if (offset >= totalRawBytes) {
        return {};
    }
    const qsizetype sliceLen = static_cast<qsizetype>(
        std::min<qint64>(kRawChunkBytes, totalRawBytes - offset));

    QByteArray b64;
    if (!diskFilePath.isEmpty()) {
        QFile localFile;
        QFile* f = reusableOpenFile ? reusableOpenFile : &localFile;
        if (!f->isOpen()) {
            f->setFileName(diskFilePath);
            if (!f->open(QIODevice::ReadOnly)) {
                return {};
            }
        }
        if (f->pos() != offset && !f->seek(offset)) {
            return {};
        }
        const QByteArray rawSlice = f->read(sliceLen);
        if (rawSlice.isEmpty()) {
            return {};
        }
        b64 = rawSlice.toBase64();
    } else {
        if (offset + sliceLen > inMemoryBytes.size()) {
            return {};
        }
        b64 = QByteArray::fromRawData(inMemoryBytes.constData() + offset, sliceLen).toBase64();
    }

    QByteArray chunkJson;
    chunkJson.reserve(jsonPrefixUtf8.size() + b64.size() + 24);
    chunkJson.append(jsonPrefixUtf8);
    chunkJson.append(QByteArray::number(chunkIndex));
    chunkJson.append(",\"data\":\"");
    chunkJson.append(b64);
    chunkJson.append("\"}");
    return chunkJson;
}

PreparedCastMedia prepareCastMediaSource(const QString& mediaId,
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

    pruneCastMediaCacheOnce();

    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();

    // ── Path 1: Video Assets (Background loops & Foreground Media Slide videos) ──
    if (isVideoFilePath(filePath)) {
        const QString ext = fi.suffix().toLower();
        const bool isWebm = (ext == QLatin1String("webm"));
        const bool isMp4Container = (ext == QLatin1String("mp4") || ext == QLatin1String("m4v"));

        // Fast zero-transcode passthrough ONLY when already normalized to silent 16:9 8-bit H.264 (or WebM),
        // within 48 MiB, and at 4K maxDim — non-16:9 clips (e.g. 1920x640 letterbox) normalize once into `cast_vid_v3`!
        if (fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840) {
            if (isWebm) {
                return makeDiskPreparedMedia(mediaId, QStringLiteral("video/webm"), filePath);
            }
            if (isMp4Container && isDirectCastNormalizedMp4(filePath, 52)) {
                return makeDiskPreparedMedia(mediaId, QStringLiteral("video/mp4"), filePath);
            }
        }

        // Check persistent disk cache for 16:9 BT.709 silent Cast MP4 (+ `FOHRECT1` active content box)
        const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "cast_vid_v3");
        if (!QFileInfo::exists(cacheMp4) || QFileInfo(cacheMp4).size() <= 256) {
            ensureCachedMp4BuiltOnce(cacheMp4, [&]() {
                transcodeVideoToCastMp4(filePath, maxW, cacheMp4, /*normalizeTo16x9Canvas=*/true);
            });
        }
        if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
            return makeDiskPreparedMedia(mediaId, QStringLiteral("video/mp4"), cacheMp4);
        }

        // Last-resort passthrough if transcoding tools were unavailable on a Cast-native container
        if ((isWebm || isMp4Container) && fi.size() <= 110LL * 1024 * 1024) {
            const QString mime = isWebm ? QStringLiteral("video/webm") : QStringLiteral("video/mp4");
            return makeDiskPreparedMedia(mediaId, mime, filePath);
        }
        return {};
    }

    // ── Path 2: Still Image Assets ──
    const char* stillCacheTag = cover16x9 ? "cast_img_mp4_v8_bg" : "cast_img_mp4_v8_fg";
    const QString stillCacheMp4 = buildCastCacheMp4Path(fi, maxW, stillCacheTag);

    // Any existing cached MP4 for this exact (canonicalPath, size, mtime, maxW, bg/fg) was already
    // verified opaque when encoded — return immediately in <0.1 ms for JPEGs, BMPs, AND opaque PNGs/WebPs!
    if (QFileInfo::exists(stillCacheMp4) && QFileInfo(stillCacheMp4).size() > 256) {
        return makeDiskPreparedMedia(mediaId, QStringLiteral("video/mp4"), stillCacheMp4);
    }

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
    const bool formatNeverHasAlpha =
        (srcFormat == "jpeg" || srcFormat == "jpg" || srcFormat == "bmp");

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
        // Stream unscaled translucent PNGs straight from disk (< 1 ms, zero libpng stall)
        if (noExifTransform && fitsWithinMaxBox && srcFormat == "png" && fi.size() <= 24LL * 1024 * 1024) {
            return makeDiskPreparedMedia(mediaId, QStringLiteral("image/png"), filePath);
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
        return saved ? makeInMemoryPreparedMedia(mediaId, QStringLiteral("image/png"), std::move(pngBytes))
                     : PreparedCastMedia{};
    }

    // Opaque still image -> disk-cached uniform-canvas H.264 fMP4 for native 4K hardware <video> plane
    if (!QFileInfo::exists(stillCacheMp4) || QFileInfo(stillCacheMp4).size() <= 256) {
        QRect contentRect;
        const QImage uniformCanvas = prepareUniformCastStillCanvas(img, maxEnv, cover16x9, &contentRect);
        if (!uniformCanvas.isNull()) {
            ensureCachedMp4BuiltOnce(stillCacheMp4, [&]() {
                encodeStillImageToMp4(uniformCanvas, contentRect, stillCacheMp4);
            });
        }
    }
    if (QFileInfo::exists(stillCacheMp4) && QFileInfo(stillCacheMp4).size() > 256) {
        return makeDiskPreparedMedia(mediaId, QStringLiteral("video/mp4"), stillCacheMp4);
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
    return saved ? makeInMemoryPreparedMedia(mediaId, QStringLiteral("image/jpeg"), std::move(jpgBytes))
                 : PreparedCastMedia{};
}

QList<QByteArray> buildMediaChunkPayloads(const QString& mediaId,
                                          const QString& filePath,
                                          int maxDim,
                                          bool cover16x9) {
    const PreparedCastMedia src = prepareCastMediaSource(mediaId, filePath, maxDim, cover16x9);
    if (!src.isValid()) {
        return {};
    }
    QList<QByteArray> out;
    out.reserve(src.totalChunks);
    QFile openFile;
    for (int i = 0; i < src.totalChunks; ++i) {
        QByteArray chunk = src.buildChunkPayload(i, src.isDiskBacked() ? &openFile : nullptr);
        if (chunk.isEmpty()) {
            return {};
        }
        out.append(std::move(chunk));
    }
    return out;
}

namespace {
std::atomic<bool>& castPrewarmEnabledFlag() {
    static std::atomic<bool> flag{true};
    return flag;
}
std::atomic<int>& castPrewarmMaxDimValue() {
    static std::atomic<int> dim{3840};
    return dim;
}
std::atomic<bool>& webVideoPrewarmEnabledFlag() {
    static std::atomic<bool> flag{false};
    return flag;
}
std::atomic<int>& webVideoPrewarmMaxDimValue() {
    static std::atomic<int> dim{1920};
    return dim;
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
        p->setThreadPriority(QThread::LowPriority);
        p->setExpiryTimeout(15000);
        return p;
    }();
    return *pool;
}

void warmCastMediaDiskCacheSync(const QString& fullPath, int maxDim, bool cover16x9) {
    if (QCoreApplication::closingDown()) return;
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) return;

    pruneCastMediaCacheOnce();

    const QSize maxEnv = maxEnvelopeForCastDim(maxDim);
    const int maxW = maxEnv.width();
    const int maxH = maxEnv.height();

    if (isVideoFilePath(fullPath)) {
        const QString ext = fi.suffix().toLower();
        const bool isWebm = (ext == QLatin1String("webm"));
        const bool isMp4Container = (ext == QLatin1String("mp4") || ext == QLatin1String("m4v"));
        if (fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840 &&
            (isWebm || (isMp4Container && isDirectCastNormalizedMp4(fullPath, 52)))) {
            return; // Streams directly from disk in <1 ms
        }
        const QString cacheMp4 = buildCastCacheMp4Path(fi, maxW, "cast_vid_v3");
        if (QFileInfo::exists(cacheMp4) && QFileInfo(cacheMp4).size() > 256) {
            return;
        }
        ensureCachedMp4BuiltOnce(cacheMp4, [&]() {
            transcodeVideoToCastMp4(fullPath, maxW, cacheMp4, /*normalizeTo16x9Canvas=*/true);
        });
        return;
    }

    QImageReader reader(fullPath);
    reader.setAutoTransform(true);
    if (!reader.canRead()) return;

    const QByteArray srcFormat = reader.format().toLower();
    const bool formatNeverHasAlpha =
        (srcFormat == "jpeg" || srcFormat == "jpg" || srcFormat == "bmp");
    const char* stillCacheTag = cover16x9 ? "cast_img_mp4_v8_bg" : "cast_img_mp4_v8_fg";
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

    QRect contentRect;
    const QImage uniformCanvas = prepareUniformCastStillCanvas(img, maxEnv, cover16x9, &contentRect);
    if (uniformCanvas.isNull()) return;
    ensureCachedMp4BuiltOnce(stillCacheMp4, [&]() {
        encodeStillImageToMp4(uniformCanvas, contentRect, stillCacheMp4);
    });
}
} // namespace

void setCastPrewarmEnabled(bool enabled) {
    castPrewarmEnabledFlag().store(enabled, std::memory_order_relaxed);
}

bool isCastPrewarmEnabled() {
    return castPrewarmEnabledFlag().load(std::memory_order_relaxed);
}

void setCastPrewarmMaxDim(int maxDim) {
    const int clamped = std::clamp(maxDim > 0 ? maxDim : 3840, 640, 3840);
    castPrewarmMaxDimValue().store(clamped, std::memory_order_relaxed);
}

int castPrewarmMaxDim() {
    return castPrewarmMaxDimValue().load(std::memory_order_relaxed);
}

void setWebVideoPrewarmEnabled(bool enabled) {
    webVideoPrewarmEnabledFlag().store(enabled, std::memory_order_relaxed);
}

bool isWebVideoPrewarmEnabled() {
    return webVideoPrewarmEnabledFlag().load(std::memory_order_relaxed);
}

void setWebVideoPrewarmMaxDim(int maxDim) {
    const int clamped = std::clamp(maxDim > 0 ? maxDim : 1920, 640, 3840);
    webVideoPrewarmMaxDimValue().store(clamped, std::memory_order_relaxed);
}

int webVideoPrewarmMaxDim() {
    return webVideoPrewarmMaxDimValue().load(std::memory_order_relaxed);
}

QString computeMediaRevisionToken(const QString& mediaIdOrPath, int webVideoMaxDim) {
    const QString norm = normalizeRemoteMediaId(mediaIdOrPath);
    if (norm.isEmpty()) {
        return QString();
    }
    const QString fullPath = QFileInfo(norm).isAbsolute()
        ? norm
        : QDir(Library::mediaDir()).filePath(norm);
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile()) {
        return QString();
    }
    const QString base = QStringLiteral("%1-%2")
                             .arg(fi.size())
                             .arg(fi.lastModified().toMSecsSinceEpoch());
    if (isVideoFilePath(fullPath)) {
        const int effDim = (webVideoMaxDim > 0) ? webVideoMaxDim : webVideoPrewarmMaxDim();
        const int maxW = maxEnvelopeForCastDim(effDim).width();
        return QStringLiteral("%1-%2").arg(base).arg(maxW);
    }
    return base;
}

void prewarmWebVideoCacheAsync(const QString& filePathOrMediaId, int maxDim, bool force) {
    if ((!force && !isWebVideoPrewarmEnabled()) || filePathOrMediaId.isEmpty() || QCoreApplication::closingDown()) return;

    QString fullPath = filePathOrMediaId;
    if (fullPath.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        fullPath = QUrl(fullPath).toLocalFile();
    }
    if (!QFileInfo(fullPath).isAbsolute()) {
        fullPath = QDir(Library::mediaDir()).filePath(fullPath);
    }
    if (!isVideoFilePath(fullPath)) return;
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) return;

    const int effMaxDim = (maxDim > 0) ? maxDim : webVideoPrewarmMaxDim();
    const int maxW = maxEnvelopeForCastDim(effMaxDim).width();
    if (tryResolveReadyWebVideo(fullPath, maxW, nullptr, nullptr)) {
        return;
    }

    const QString targetCachePath = buildCastCacheMp4Path(fi, maxW, "web_vid_v1");
    {
        QMutexLocker lock(&prewarmMutex());
        if (inFlightPrewarms().contains(targetCachePath)) {
            return;
        }
        inFlightPrewarms().insert(targetCachePath);
    }

    class WebPrewarmRunnable : public QRunnable {
    public:
        QString path;
        QString key;
        int dim;
        WebPrewarmRunnable(QString p, QString k, int d)
            : path(std::move(p)), key(std::move(k)), dim(d) {}
        void run() override {
            if (!QCoreApplication::closingDown()) {
                ensureWebVideoCachedSync(path, dim, nullptr);
            }
            QMutexLocker lock(&prewarmMutex());
            inFlightPrewarms().remove(key);
        }
    };
    prewarmPool().start(new WebPrewarmRunnable(fullPath, targetCachePath, maxW));
}

void prewarmCastMediaCacheAsync(const QString& filePathOrMediaId, int maxDim, bool cover16x9) {
    if (filePathOrMediaId.isEmpty() || QCoreApplication::closingDown()) return;
    const bool castEnabled = isCastPrewarmEnabled();
    const bool webEnabled = isWebVideoPrewarmEnabled();
    if (!castEnabled && !webEnabled) return;

    if (webEnabled) {
        prewarmWebVideoCacheAsync(filePathOrMediaId);
    }
    if (!castEnabled) return;
    const int effMaxDim = (maxDim > 0) ? maxDim : castPrewarmMaxDim();

    QString fullPath = filePathOrMediaId;
    if (fullPath.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        fullPath = QUrl(fullPath).toLocalFile();
    }
    if (!QFileInfo(fullPath).isAbsolute()) {
        fullPath = QDir(Library::mediaDir()).filePath(fullPath);
    }
    const QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0) return;

    const QSize maxEnv = maxEnvelopeForCastDim(effMaxDim);
    const int maxW = maxEnv.width();

    // Fast non-blocking check so already-cached or direct-passthrough files cost <0.02 ms
    QString targetCachePath;
    if (isVideoFilePath(fullPath)) {
        const QString ext = fi.suffix().toLower();
        const bool isWebm = (ext == QLatin1String("webm"));
        const bool isMp4Container = (ext == QLatin1String("mp4") || ext == QLatin1String("m4v"));
        if (fi.size() <= kMaxDirectCastVideoBytes && maxW >= 3840 &&
            (isWebm || (isMp4Container && isCastCompatibleAvcMp4(fullPath, 52)))) {
            return;
        }
        targetCachePath = buildCastCacheMp4Path(fi, maxW, "cast_vid_v2");
    } else {
        targetCachePath = buildCastCacheMp4Path(fi, maxW, cover16x9 ? "cast_img_mp4_v7_bg" : "cast_img_mp4_v7_fg");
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

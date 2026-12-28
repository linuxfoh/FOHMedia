#include "MediaImageProvider.h"
#include <QFileInfo>
#include <QImageReader>
#include <QRunnable>
#include <QScopeGuard>
#include <QUrl>
#include <QtGlobal>

namespace {
constexpr int kMaxCacheCostKiB = 256 * 1024; // 256 MiB RAM budget
constexpr int kMaxPreloadWidth = 1920;
constexpr int kMaxPreloadHeight = 1080;

/// Normalize decoded images on MediaImageProvider's background worker threads into QRhi's native
/// 32-bit RGBA layout (RGBA8888_Premultiplied for translucent, RGBX8888 for opaque) so Qt Quick's
/// 60/120 Hz QSGRenderThread uploads directly via memcpy without per-pixel swizzle/premultiply stalls.
QImage normalizeForRhiUpload(QImage img) {
    if (img.isNull()) return img;
    if (img.hasAlphaChannel()) {
        if (img.format() != QImage::Format_RGBA8888_Premultiplied) {
            img = std::move(img).convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        }
    } else {
        if (img.format() != QImage::Format_RGBX8888 &&
            img.format() != QImage::Format_RGBA8888 &&
            img.format() != QImage::Format_RGBA8888_Premultiplied) {
            img = std::move(img).convertToFormat(QImage::Format_RGBX8888);
        }
    }
    return img;
}
} // namespace

QMutex MediaImageProvider::s_instanceMutex;
MediaImageProvider* MediaImageProvider::s_instance = nullptr;

MediaImageProvider::MediaImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
    , m_cache(kMaxCacheCostKiB)
{
    m_preloadPool.setMaxThreadCount(2);
    QMutexLocker lock(&s_instanceMutex);
    s_instance = this;
}

MediaImageProvider::~MediaImageProvider() {
    {
        QMutexLocker lock(&s_instanceMutex);
        if (s_instance == this) {
            s_instance = nullptr;
        }
    }
    m_preloadPool.clear();
    m_preloadPool.waitForDone();
}

MediaImageProvider* MediaImageProvider::instance() {
    QMutexLocker lock(&s_instanceMutex);
    return s_instance;
}

int MediaImageProvider::imageCostKiB(const QImage &img) {
    const qsizetype bytes = img.sizeInBytes();
    const qint64 kib = (static_cast<qint64>(bytes) + 1023) / 1024;
    return static_cast<int>(qBound(qint64(1), kib, qint64(kMaxCacheCostKiB)));
}

void MediaImageProvider::preloadImage(const QString &path) {
    if (path.isEmpty()) return;
    {
        QMutexLocker lock(&m_mutex);
        if (m_cache.contains(path) || m_inFlightPreloads.contains(path)) return;
        m_inFlightPreloads.insert(path);
    }

    class PreloadTask : public QRunnable {
    public:
        QString m_path;
        explicit PreloadTask(const QString& p) : m_path(p) {}
        void run() override {
            const auto clearInFlight = qScopeGuard([this]() {
                QMutexLocker instLock(&MediaImageProvider::s_instanceMutex);
                if (MediaImageProvider* inst = MediaImageProvider::s_instance) {
                    QMutexLocker lock(&inst->m_mutex);
                    inst->m_inFlightPreloads.remove(m_path);
                }
            });

            {
                QMutexLocker instLock(&MediaImageProvider::s_instanceMutex);
                MediaImageProvider* inst = MediaImageProvider::s_instance;
                if (!inst) return;
                QMutexLocker lock(&inst->m_mutex);
                if (inst->m_cache.contains(m_path)) return;
            }

            QImageReader reader(m_path);
            reader.setAutoTransform(true);
            if (!reader.canRead()) return;

            const QSize rawSize = reader.size();
            if (rawSize.isValid()) {
                const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
                const QSize displaySize = rot90 ? rawSize.transposed() : rawSize;
                if (displaySize.width() > kMaxPreloadWidth || displaySize.height() > kMaxPreloadHeight) {
                    const QSize capped = displaySize.scaled(kMaxPreloadWidth, kMaxPreloadHeight, Qt::KeepAspectRatio);
                    reader.setScaledSize(rot90 ? capped.transposed() : capped);
                }
            }

            QImage img = normalizeForRhiUpload(reader.read());
            if (img.isNull()) return;

            QMutexLocker instLock(&MediaImageProvider::s_instanceMutex);
            if (MediaImageProvider* inst = MediaImageProvider::s_instance) {
                QMutexLocker lock(&inst->m_mutex);
                inst->m_cache.insert(m_path, new QImage(img), MediaImageProvider::imageCostKiB(img));
            }
        }
    };
    m_preloadPool.start(new PreloadTask(path));
}

QImage MediaImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const bool expandToFill = id.startsWith(QLatin1String("fill/"));
    const QString encoded = expandToFill ? id.mid(5) : id;
    const QString path = QUrl::fromPercentEncoding(encoded.toUtf8());
    if (path.isEmpty()) {
        return {};
    }

    const Qt::AspectRatioMode aspectMode = expandToFill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio;
    const QString scaledKey = requestedSize.isValid()
        ? QStringLiteral("%1@%2x%3%4")
              .arg(path)
              .arg(requestedSize.width())
              .arg(requestedSize.height())
              .arg(expandToFill ? QStringLiteral("f") : QString())
        : QString();

    // 1. Check exact scaled cache entry or full-resolution cache entry
    {
        QMutexLocker lock(&m_mutex);
        if (!scaledKey.isEmpty()) {
            if (const QImage* cachedScaled = m_cache.object(scaledKey)) {
                if (size) *size = cachedScaled->size();
                return *cachedScaled;
            }
        }
        if (const QImage* cachedFull = m_cache.object(path)) {
            const QImage fullCopy = *cachedFull;
            lock.unlock();
            if (size) *size = fullCopy.size();
            if (requestedSize.isValid()) {
                const QSize target = fullCopy.size().scaled(requestedSize, aspectMode);
                if (target.width() < fullCopy.width() || target.height() < fullCopy.height()) {
                    const QImage scaled = normalizeForRhiUpload(
                        fullCopy.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
                    if (!scaledKey.isEmpty()) {
                        QMutexLocker relock(&m_mutex);
                        m_cache.insert(scaledKey, new QImage(scaled), imageCostKiB(scaled));
                    }
                    return scaled;
                }
            }
            return fullCopy;
        }
    }

    // 2. Decode from disk with EXIF auto-transform and scaled read when downscaling
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        return {};
    }

    const QSize rawSize = reader.size();
    const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
    const QSize displayOrig = rawSize.isValid() ? (rot90 ? rawSize.transposed() : rawSize) : QSize();

    bool decodedScaled = false;
    if (requestedSize.isValid() && displayOrig.isValid()) {
        const QSize target = displayOrig.scaled(requestedSize, aspectMode);
        if (target.width() > 0 && target.height() > 0 &&
            (target.width() < displayOrig.width() || target.height() < displayOrig.height())) {
            reader.setScaledSize(rot90 ? target.transposed() : target);
            decodedScaled = true;
        }
    }

    QImage img = reader.read();
    if (img.isNull()) {
        return {};
    }

    if (size) {
        *size = displayOrig.isValid() ? displayOrig : img.size();
    }

    // If format didn't honor setScaledSize (or size() was unknown), scale now before caching
    if (requestedSize.isValid()) {
        const QSize target = img.size().scaled(requestedSize, aspectMode);
        if (target.width() > 0 && target.height() > 0 &&
            (target.width() < img.width() || target.height() < img.height())) {
            img = img.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            decodedScaled = true;
        }
    }

    img = normalizeForRhiUpload(std::move(img));

    {
        QMutexLocker lock(&m_mutex);
        const QString& insertKey = (decodedScaled && !scaledKey.isEmpty()) ? scaledKey : path;
        m_cache.insert(insertKey, new QImage(img), imageCostKiB(img));
    }

    return img;
}

void MediaImageProvider::invalidatePath(const QString &path) {
    if (path.isEmpty()) return;
    QMutexLocker lock(&m_mutex);
    const QString scaledPrefix = path + QLatin1Char('@');
    const QList<QString> keys = m_cache.keys();
    for (const QString &key : keys) {
        if (key == path || key.startsWith(scaledPrefix)) {
            m_cache.remove(key);
        }
    }
}

void MediaImageProvider::clearCache() {
    QMutexLocker lock(&m_mutex);
    m_cache.clear();
}

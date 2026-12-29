#include "../inc/MediaViewModel.h"
#include "../inc/Library.h"
#include "../inc/MediaImageProvider.h"
#include "../inc/StageProtocol.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaPlayer>
#include <QMetaObject>
#include <QRunnable>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVideoFrame>
#include <QVideoSink>

namespace {
constexpr int kThumbMaxW = 480;
constexpr int kThumbMaxH = 270;
constexpr int kThumbTimeoutMs = 3000;
} // namespace

MediaViewModel::MediaViewModel(const QString& initialFilter, QObject* parent)
    : QAbstractListModel(parent)
    , m_mediaTypeFilter(initialFilter.isEmpty() ? QStringLiteral("images") : initialFilter)
{
    m_thumbTimeoutTimer = new QTimer(this);
    m_thumbTimeoutTimer->setSingleShot(true);
    m_thumbTimeoutTimer->setInterval(kThumbTimeoutMs);
    connect(m_thumbTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_thumbBusy) {
            finishCurrentThumbnailJob(QImage(), 0, false);
        }
    });

    refresh();
}

MediaViewModel::~MediaViewModel() {
    cancelPendingThumbnails();
    flushDurationIndex();
}

int MediaViewModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_files.size());
}

QVariant MediaViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_files.size()) {
        return QVariant();
    }

    const QFileInfo& info = m_files[index.row()];

    switch (role) {
        case FileNameRole: return info.fileName();
        case FilePathRole: return info.absoluteFilePath();
        case FileUrlRole: return QUrl::fromLocalFile(info.absoluteFilePath());
        case IsVideoRole: return isVideo(info);
        case ThumbnailPathRole: {
            auto it = m_thumbCache.constFind(info.absoluteFilePath());
            return (it != m_thumbCache.constEnd()) ? it->thumbPath : QString();
        }
        case DurationMsRole: {
            auto it = m_thumbCache.constFind(info.absoluteFilePath());
            return (it != m_thumbCache.constEnd()) ? it->durationMs : qint64(0);
        }
        default: return QVariant();
    }
}

QHash<int, QByteArray> MediaViewModel::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[FileNameRole] = "fileName";
    roles[FilePathRole] = "filePath";
    roles[FileUrlRole] = "fileUrl";
    roles[IsVideoRole] = "isVideo";
    roles[ThumbnailPathRole] = "thumbnailPath";
    roles[DurationMsRole] = "durationMs";
    return roles;
}

QString MediaViewModel::mediaTypeFilter() const {
    return m_mediaTypeFilter;
}

void MediaViewModel::setMediaTypeFilter(const QString& filter) {
    if (m_mediaTypeFilter != filter) {
        m_mediaTypeFilter = filter;
        emit mediaTypeFilterChanged();
        refresh();
    }
}

void MediaViewModel::refresh() {
    QDir mediaDir(Library::mediaDir());
    const QFileInfoList allFiles = mediaDir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);

    QList<QFileInfo> filtered;
    filtered.reserve(allFiles.size());
    for (const QFileInfo& info : allFiles) {
        if (m_mediaTypeFilter == QLatin1String("images") && isImage(info)) {
            filtered.append(info);
        } else if (m_mediaTypeFilter == QLatin1String("videos") && isVideo(info)) {
            filtered.append(info);
        } else if (m_mediaTypeFilter == QLatin1String("all") && (isImage(info) || isVideo(info))) {
            filtered.append(info);
        }
    }

    // Avoid full model reset (and grid delegate teardown) when directory contents are unchanged
    if (filtered.size() == m_files.size()) {
        bool identical = true;
        for (int i = 0; i < filtered.size(); ++i) {
            if (filtered[i].fileName() != m_files[i].fileName() ||
                filtered[i].size() != m_files[i].size() ||
                filtered[i].lastModified() != m_files[i].lastModified()) {
                identical = false;
                break;
            }
        }
        if (identical) {
            return;
        }
    }

    beginResetModel();
    m_files = std::move(filtered);
    endResetModel();
}

void MediaViewModel::importFiles(const QList<QUrl>& urls) {
    if (urls.isEmpty()) return;

    QStringList srcPaths;
    srcPaths.reserve(urls.size());
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const QString localPath = url.toLocalFile();
        if (!localPath.isEmpty()) {
            srcPaths.append(localPath);
        }
    }
    if (srcPaths.isEmpty()) return;

    const QString destDirPath = Library::mediaDir();
    const bool wasImporting = isImporting();
    ++m_activeImports;
    if (!wasImporting) {
        emit isImportingChanged();
    }

    QPointer<MediaViewModel> self(this);

    class ImportTask : public QRunnable {
    public:
        QPointer<MediaViewModel> m_target;
        QStringList m_sources;
        QString m_destDir;

        ImportTask(QPointer<MediaViewModel> target, QStringList sources, QString destDir)
            : m_target(std::move(target))
            , m_sources(std::move(sources))
            , m_destDir(std::move(destDir))
        {}

        void run() override {
            bool changed = false;
            QDir().mkpath(m_destDir);
            for (const QString& srcPath : m_sources) {
                QFileInfo srcInfo(srcPath);
                if (!srcInfo.exists() || !srcInfo.isFile()) continue;
                const QString destPath = Library::uniqueDestPath(m_destDir, srcInfo.fileName());
                if (QFile::copy(srcInfo.absoluteFilePath(), destPath)) {
                    changed = true;
                    if (StageProtocol::isVideoFilePath(destPath)) {
                        StageProtocol::prewarmCastMediaCacheAsync(destPath, StageProtocol::castPrewarmMaxDim(), false);
                    }
                }
            }

            if (m_target) {
                QMetaObject::invokeMethod(m_target, [target = m_target, changed]() {
                    if (!target) return;
                    target->m_activeImports = qMax(0, target->m_activeImports - 1);
                    if (target->m_activeImports == 0) {
                        emit target->isImportingChanged();
                    }
                    if (changed) {
                        target->refresh();
                    }
                }, Qt::QueuedConnection);
            }
        }
    };

    QThreadPool::globalInstance()->start(new ImportTask(self, std::move(srcPaths), destDirPath));
}

void MediaViewModel::renameFile(int index, const QString& newName) {
    if (index < 0 || index >= m_files.size()) return;
    
    const QFileInfo info = m_files[index];
    const QString oldPath = info.absoluteFilePath();
    QDir dir = info.absoluteDir();
    QString newPath = dir.filePath(newName);
    
    // Check if new name doesn't have extension, append old one
    if (QFileInfo(newPath).suffix().isEmpty()) {
        newPath += "." + info.suffix();
    }

    if (QFile::exists(newPath)) return; // Prevent overwriting

    if (QFile::rename(oldPath, newPath)) {
        if (MediaImageProvider::instance()) {
            MediaImageProvider::instance()->invalidatePath(oldPath);
        }
        if (m_thumbCache.contains(oldPath)) {
            const VideoThumbInfo cached = m_thumbCache.take(oldPath);
            m_thumbCache.insert(QFileInfo(newPath).absoluteFilePath(), cached);
        }
        m_failedThumbPaths.remove(oldPath);
        refresh();
    }
}

void MediaViewModel::deleteFile(int index) {
    if (index < 0 || index >= m_files.size()) return;

    const QFileInfo info = m_files[index];
    const QString oldPath = info.absoluteFilePath();
    if (QFile::remove(oldPath)) {
        if (MediaImageProvider::instance()) {
            MediaImageProvider::instance()->invalidatePath(oldPath);
        }
        m_thumbCache.remove(oldPath);
        m_failedThumbPaths.remove(oldPath);
        beginRemoveRows(QModelIndex(), index, index);
        m_files.removeAt(index);
        endRemoveRows();
    }
}

QSize MediaViewModel::getImageDimensions(const QString& filePath) const {
    if (filePath.isEmpty()) return QSize();
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    const QSize raw = reader.size();
    if (!raw.isValid()) return QSize();
    const bool rot90 = (reader.transformation() & QImageIOHandler::TransformationRotate90) != 0;
    return rot90 ? raw.transposed() : raw;
}

QString MediaViewModel::thumbnailPathForFile(const QString& filePath) {
    if (filePath.isEmpty()) return QString();
    // Fast O(1) lookup before touching QDir / QFileInfo path canonicalization
    auto directIt = m_thumbCache.constFind(filePath);
    if (directIt != m_thumbCache.constEnd()) {
        return directIt->thumbPath;
    }

    QString resolved = filePath;
    if (resolved.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        resolved = QUrl(resolved).toLocalFile();
    } else if (!QFileInfo(resolved).isAbsolute()) {
        resolved = QDir(Library::mediaDir()).filePath(resolved);
    }
    const QString absPath = QFileInfo(resolved).absoluteFilePath();
    auto it = m_thumbCache.constFind(absPath);
    if (it != m_thumbCache.constEnd()) {
        return it->thumbPath;
    }
    requestThumbnail(absPath);
    it = m_thumbCache.constFind(absPath);
    return (it != m_thumbCache.constEnd()) ? it->thumbPath : QString();
}

int MediaViewModel::findRowByPath(const QString& filePath) const {
    for (int i = 0; i < m_files.size(); ++i) {
        if (m_files[i].absoluteFilePath() == filePath) {
            return i;
        }
    }
    return -1;
}

QString MediaViewModel::thumbCacheDir() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString dirPath = (base.isEmpty() ? QDir::tempPath() : base) + QStringLiteral("/video_thumbs");
    QDir().mkpath(dirPath);
    return dirPath;
}

QString MediaViewModel::computeThumbHash(const QFileInfo& info) {
    const QString sig = QStringLiteral("%1|%2|%3")
                            .arg(info.absoluteFilePath())
                            .arg(info.size())
                            .arg(info.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(QCryptographicHash::hash(sig.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
}

void MediaViewModel::ensureDurationIndexLoaded() {
    if (m_durationIndexLoaded) return;
    m_durationIndexLoaded = true;

    const QString indexPath = thumbCacheDir() + QStringLiteral("/durations.json");
    QFile file(indexPath);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        m_durationIndex.insert(it.key(), static_cast<qint64>(it.value().toDouble(0)));
    }
}

void MediaViewModel::flushDurationIndex() {
    if (!m_durationIndexDirty) return;
    m_durationIndexDirty = false;

    QJsonObject obj;
    for (auto it = m_durationIndex.constBegin(); it != m_durationIndex.constEnd(); ++it) {
        obj.insert(it.key(), static_cast<double>(it.value()));
    }
    const QString indexPath = thumbCacheDir() + QStringLiteral("/durations.json");
    QSaveFile file(indexPath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void MediaViewModel::requestThumbnail(const QString& filePath) {
    if (filePath.isEmpty()) return;
    if (m_thumbCache.contains(filePath) || m_failedThumbPaths.contains(filePath)) return;
    if (m_queuedThumbPaths.contains(filePath) || m_currentThumbPath == filePath) return;

    const int row = findRowByPath(filePath);
    const QFileInfo info = (row >= 0) ? m_files[row] : QFileInfo(filePath);
    if (!info.exists() || !isVideo(info)) return;

    ensureDurationIndexLoaded();
    const QString hash = computeThumbHash(info);
    const QString cachedThumbFile = thumbCacheDir() + QLatin1Char('/') + hash + QStringLiteral(".jpg");
    if (QFileInfo::exists(cachedThumbFile)) {
        const qint64 dur = m_durationIndex.value(hash, 0);
        m_thumbCache.insert(filePath, VideoThumbInfo{cachedThumbFile, dur});
        if (row >= 0) {
            const QModelIndex idx = index(row, 0);
            emit dataChanged(idx, idx, {ThumbnailPathRole, DurationMsRole});
        }
        return;
    }

    m_queuedThumbPaths.insert(filePath);
    m_thumbQueue.enqueue(filePath);
    if (!m_thumbBusy) {
        startNextThumbnailJob();
    }
}

void MediaViewModel::cancelPendingThumbnails() {
    m_thumbQueue.clear();
    m_queuedThumbPaths.clear();
    m_currentThumbPath.clear();
    m_currentThumbHash.clear();
    m_thumbBusy = false;
    if (m_thumbTimeoutTimer) {
        m_thumbTimeoutTimer->stop();
    }
    releaseThumbnailDecoder();
    flushDurationIndex();
}

void MediaViewModel::releaseThumbnailDecoder() {
    if (m_thumbSink) {
        disconnect(m_thumbSink, nullptr, this, nullptr);
        m_thumbSink->deleteLater();
        m_thumbSink = nullptr;
    }
    if (m_thumbPlayer) {
        disconnect(m_thumbPlayer, nullptr, this, nullptr);
        m_thumbPlayer->stop();
        m_thumbPlayer->setVideoOutput(nullptr);
        m_thumbPlayer->setSource(QUrl());
        m_thumbPlayer->deleteLater();
        m_thumbPlayer = nullptr;
    }
}

void MediaViewModel::startNextThumbnailJob() {
    if (m_thumbBusy) return;

    while (!m_thumbQueue.isEmpty()) {
        const QString nextPath = m_thumbQueue.dequeue();
        m_queuedThumbPaths.remove(nextPath);
        if (m_thumbCache.contains(nextPath) || m_failedThumbPaths.contains(nextPath)) {
            continue;
        }
        const QFileInfo info(nextPath);
        if (!info.exists()) continue;

        m_currentThumbPath = nextPath;
        m_currentThumbHash = computeThumbHash(info);
        m_thumbBusy = true;

        if (!m_thumbPlayer) {
            m_thumbPlayer = new QMediaPlayer(this);
            m_thumbSink = new QVideoSink(this);
            m_thumbPlayer->setAudioOutput(nullptr);
            m_thumbPlayer->setVideoSink(m_thumbSink);

            connect(m_thumbSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
                if (!m_thumbBusy || !frame.isValid()) return;
                const QImage img = frame.toImage();
                if (img.isNull()) return;
                const qint64 durMs = m_thumbPlayer ? m_thumbPlayer->duration() : 0;
                finishCurrentThumbnailJob(img, durMs, true);
            });

            connect(m_thumbPlayer, &QMediaPlayer::errorOccurred, this,
                    [this](QMediaPlayer::Error, const QString&) {
                        if (m_thumbBusy) {
                            finishCurrentThumbnailJob(QImage(), 0, false);
                        }
                    });
        }

        m_thumbTimeoutTimer->start();
        m_thumbPlayer->setSource(QUrl::fromLocalFile(nextPath));
        m_thumbPlayer->play();
        return;
    }

    // Queue drained: release decoder so zero FFmpeg/HW decode memory remains allocated at rest
    releaseThumbnailDecoder();
    flushDurationIndex();
}

void MediaViewModel::finishCurrentThumbnailJob(const QImage& frameImg, qint64 durationMs, bool succeeded) {
    if (!m_thumbBusy) return;
    m_thumbBusy = false;
    if (m_thumbTimeoutTimer) {
        m_thumbTimeoutTimer->stop();
    }

    const QString path = m_currentThumbPath;
    const QString hash = m_currentThumbHash;
    m_currentThumbPath.clear();
    m_currentThumbHash.clear();

    if (m_thumbPlayer) {
        m_thumbPlayer->stop();
        m_thumbPlayer->setSource(QUrl());
    }

    if (succeeded && !frameImg.isNull() && !path.isEmpty() && !hash.isEmpty()) {
        // Offload 4K -> 480x270 SmoothTransformation downscale and JPEG disk write to QThreadPool
        // so live Native Display 60/120 Hz presentation never stalls on the Main GUI Thread.
        QPointer<MediaViewModel> guard(this);
        const QString outDir = thumbCacheDir();
        QThreadPool::globalInstance()->start([guard, frameImg, path, hash, durationMs, outDir]() {
            QImage scaled = frameImg;
            if (scaled.width() > kThumbMaxW || scaled.height() > kThumbMaxH) {
                scaled = scaled.scaled(kThumbMaxW, kThumbMaxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            const QString outFile = outDir + QLatin1Char('/') + hash + QStringLiteral(".jpg");
            const bool saved = scaled.save(outFile, "JPEG", 82);
            if (!guard) return;
            QMetaObject::invokeMethod(guard, [guard, path, hash, outFile, durationMs, saved]() {
                if (!guard) return;
                if (saved) {
                    guard->m_thumbCache.insert(path, VideoThumbInfo{outFile, durationMs});
                    if (durationMs > 0) {
                        guard->m_durationIndex.insert(hash, durationMs);
                        guard->m_durationIndexDirty = true;
                    }
                    const int row = guard->findRowByPath(path);
                    if (row >= 0) {
                        const QModelIndex idx = guard->index(row, 0);
                        emit guard->dataChanged(idx, idx, {ThumbnailPathRole, DurationMsRole});
                    }
                    emit guard->thumbnailReady(path);
                } else {
                    guard->m_failedThumbPaths.insert(path);
                }
                if (!guard->m_thumbBusy && guard->m_thumbQueue.isEmpty()) {
                    guard->flushDurationIndex();
                }
            }, Qt::QueuedConnection);
        });
    } else if (!path.isEmpty()) {
        m_failedThumbPaths.insert(path);
    }

    QTimer::singleShot(0, this, &MediaViewModel::startNextThumbnailJob);
}

bool MediaViewModel::isVideo(const QFileInfo& fileInfo) const {
    const QString ext = fileInfo.suffix().toLower();
    return ext == QLatin1String("mp4") || ext == QLatin1String("m4v") || ext == QLatin1String("mov") ||
           ext == QLatin1String("avi") || ext == QLatin1String("mkv") || ext == QLatin1String("webm");
}

bool MediaViewModel::isImage(const QFileInfo& fileInfo) const {
    const QString ext = fileInfo.suffix().toLower();
    return ext == QLatin1String("png") || ext == QLatin1String("jpg") || ext == QLatin1String("jpeg") ||
           ext == QLatin1String("gif") || ext == QLatin1String("bmp") || ext == QLatin1String("webp");
}

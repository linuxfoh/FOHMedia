#ifndef MEDIAVIEWMODEL_H
#define MEDIAVIEWMODEL_H

#include <QAbstractListModel>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <QUrl>

class QMediaPlayer;
class QVideoSink;
class QVideoFrame;

class MediaViewModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString mediaTypeFilter READ mediaTypeFilter WRITE setMediaTypeFilter NOTIFY mediaTypeFilterChanged)
    Q_PROPERTY(bool isImporting READ isImporting NOTIFY isImportingChanged)

public:
    enum MediaRoles {
        FileNameRole = Qt::UserRole + 1,
        FilePathRole,
        FileUrlRole,
        IsVideoRole,
        ThumbnailPathRole,
        DurationMsRole
    };

    explicit MediaViewModel(const QString& initialFilter = QStringLiteral("images"), QObject* parent = nullptr);
    ~MediaViewModel() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString mediaTypeFilter() const;
    void setMediaTypeFilter(const QString& filter);
    bool isImporting() const { return m_activeImports > 0; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void importFiles(const QList<QUrl>& urls);
    Q_INVOKABLE void renameFile(int index, const QString& newName);
    Q_INVOKABLE void deleteFile(int index);
    Q_INVOKABLE QSize getImageDimensions(const QString& filePath) const;
    Q_INVOKABLE QString thumbnailPathForFile(const QString& filePath);
    Q_INVOKABLE void requestThumbnail(const QString& filePath);
    Q_INVOKABLE void cancelPendingThumbnails();

signals:
    void mediaTypeFilterChanged();
    void isImportingChanged();
    void thumbnailReady(const QString& filePath);

private:
    struct VideoThumbInfo {
        QString thumbPath;
        qint64 durationMs = 0;
    };

    QString m_mediaTypeFilter; // "images" or "videos"
    QList<QFileInfo> m_files;
    int m_activeImports = 0;

    // Serialized single-decoder video thumbnail & duration cache
    QHash<QString, VideoThumbInfo> m_thumbCache; // filePath -> cached info
    QHash<QString, qint64> m_durationIndex;      // thumbHash -> durationMs (persisted)
    bool m_durationIndexLoaded = false;
    bool m_durationIndexDirty = false;
    QQueue<QString> m_thumbQueue;
    QSet<QString> m_queuedThumbPaths;
    QSet<QString> m_failedThumbPaths;
    QString m_currentThumbPath;
    QString m_currentThumbHash;
    bool m_thumbBusy = false;
    QMediaPlayer* m_thumbPlayer = nullptr;
    QVideoSink* m_thumbSink = nullptr;
    QTimer* m_thumbTimeoutTimer = nullptr;

    bool isVideo(const QFileInfo& fileInfo) const;
    bool isImage(const QFileInfo& fileInfo) const;
    int findRowByPath(const QString& filePath) const;

    static QString thumbCacheDir();
    static QString computeThumbHash(const QFileInfo& info);
    void ensureDurationIndexLoaded();
    void flushDurationIndex();
    void startNextThumbnailJob();
    void finishCurrentThumbnailJob(const QImage& frameImg, qint64 durationMs, bool succeeded);
    void releaseThumbnailDecoder();
};

#endif // MEDIAVIEWMODEL_H

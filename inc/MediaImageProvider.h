#pragma once
#include <QQuickImageProvider>
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QThreadPool>

class MediaImageProvider : public QQuickImageProvider {
public:
    MediaImageProvider();
    ~MediaImageProvider() override;
    
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
    
    static MediaImageProvider* instance();
    
    void preloadImage(const QString &path);
    void invalidatePath(const QString &path);
    void clearCache();

private:
    static int imageCostKiB(const QImage &img);

    // Byte-budgeted LRU cache (cost in KiB, capped at 256 MiB)
    QCache<QString, QImage> m_cache;
    QSet<QString> m_inFlightPreloads;
    QThreadPool m_preloadPool;
    QMutex m_mutex;
    static QMutex s_instanceMutex;
    static MediaImageProvider* s_instance;
};

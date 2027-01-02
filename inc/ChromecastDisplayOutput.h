#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <memory>

#include "CastV2Client.h"
#include "ScreenModel.h"
#include "StageProtocol.h"

class ChromecastManager;

class ChromecastDisplayOutput : public QObject {
    Q_OBJECT

public:
    explicit ChromecastDisplayOutput(const ScreenConfig& config,
                                     const QString& appId,
                                     ChromecastManager* manager,
                                     QObject* parent = nullptr);
    ~ChromecastDisplayOutput() override;

    QString screenName() const { return m_config.name; }
    bool hasLayout() const { return m_lastLayout.isValid(); }
    QString currentLayoutName() const { return m_lastLayout.layoutName; }
    QString currentBackgroundImage() const { return m_lastLayout.backgroundImage; }
    QString currentBackgroundFitMode() const { return m_lastLayout.backgroundFitMode; }
    bool hasSlideImageWidget() const { return m_lastLayout.hasSlideImageWidget; }
    bool isRunning() const { return m_running; }
    int clientCount() const { return static_cast<int>(m_clients.size()); }
    int readyClientCount() const;

    /// Connect all assigned Chromecast targets for this logical screen.
    bool start();

    /// Disconnect all Chromecast targets (optionally sending STOP to return TVs to Ambient Mode).
    void stop(bool sendStopToReceiver = true);

    /// Broadcast a pre-serialized LayoutPayload (+ paced custom fonts & background image) to all ready Chromecasts.
    void updateLayout(const StageProtocol::LayoutPayload& payload);

    struct PrefetchMediaItem {
        QString mediaId;
        bool isSlideImage = true;

        bool operator==(const PrefetchMediaItem& other) const {
            return mediaId == other.mediaId && isSlideImage == other.isSlideImage;
        }
    };

    /// Broadcast a pre-serialized compact UTF-8 state snapshot (+ paced slide image if needed) to all ready Chromecasts.
    void updateState(const QByteArray& compactStateJsonUtf8, const QString& foregroundImage);

    /// Queue lookahead slide & upcoming-deck media to preload silently in the background (low priority, after active slide & fonts).
    void setPrefetchMediaItems(const QList<PrefetchMediaItem>& items);
    void setPrefetchSlideImages(const QStringList& mediaIds);

    /// Configure CastV2 media resolution bound; live-refreshes active media if changed while running.
    void setMaxMediaDim(int maxDim);
    int maxMediaDim() const { return m_maxImageDim; }
    int maxImageDim() const { return m_maxImageDim; }

    /// Send an identify overlay banner to a specific target device (if connected).
    bool identifyDevice(const QString& host, quint16 port);

signals:
    void warningOccurred(const QString& message);

private slots:
    void onDiscoveryUpdated();

private:
    struct PendingChunk {
        bool isSlideImage = false;
        QString mediaId;
        QByteArray payload;
        std::shared_ptr<const StageProtocol::PreparedCastMedia> streamSource;
        std::shared_ptr<QFile> openFile;
        int nextChunkIndex = 0;
    };

    struct ClientEntry {
        ChromecastTarget target;
        CastV2Client* client = nullptr;
        QQueue<PendingChunk> pendingPayloads;       // High priority: fonts, layout background, active slide media
        QQueue<PendingChunk> prefetchPayloads;      // Low priority: lookahead slide media
        QStringList uploadedMediaOrder;             // LRU-capped at 20 entries & 140 MiB (below receiver's 24 / 160 MiB)
        QHash<QString, qsizetype> uploadedMediaSizes;
        qsizetype uploadedMediaTotalBytes = 0;
        int unackedChunks = 0;
        qint64 lastChunkSentMs = 0;
    };

    void syncClientFontsAndPush(CastV2Client* client);
    void launchClientForTarget(const ChromecastTarget& target);
    void enqueueMissingFonts(ClientEntry& entry);
    void ensureMediaEnqueued(const QString& mediaId, bool isSlideImage, CastV2Client* onlyClient = nullptr, bool isPrefetch = false);
    void enqueueMediaChunksForClient(ClientEntry& entry, const QString& mediaId, const QList<QByteArray>& chunks, bool isSlideImage, bool isPrefetch = false);
    void enqueueStreamingMediaForClient(ClientEntry& entry, const QString& mediaId, const std::shared_ptr<const StageProtocol::PreparedCastMedia>& streamSrc, bool isSlideImage, bool isPrefetch = false);
    void trimClientUploadedLru(ClientEntry& entry);
    void pumpNextPrefetch();
    void drainNextFontChunk();

    ScreenConfig m_config;
    QString m_appId;
    ChromecastManager* m_manager = nullptr;
    bool m_running = false;
    bool m_drainingChunks = false;
    int m_maxImageDim = 3840;

    QList<ClientEntry> m_clients;
    QList<ChromecastTarget> m_blockedTargets; // Targets blocked by DHCP swap awaiting real UUID appearance on mDNS
    QMetaObject::Connection m_discoveryConn;
    QTimer* m_fontPaceTimer = nullptr;
    QTimer* m_prefetchQuietTimer = nullptr;
    StageProtocol::LayoutPayload m_lastLayout;
    QByteArray m_lastStateUtf8;
    QString m_lastForegroundImage;
    QList<PrefetchMediaItem> m_prefetchMediaItems;
    QString m_prefetchEncodeKey;

    // In-process byte-budgeted LRU cache of encoded media chunks (keyed by mediaId + mtime + size)
    QHash<QString, QList<QByteArray>> m_encodedMediaCache;
    QHash<QString, qsizetype> m_encodedMediaChunkBytes;
    QStringList m_encodedMediaCacheOrder;
    qsizetype m_encodedMediaCacheBytes = 0;
    QSet<QString> m_encodingInFlight;
    std::shared_ptr<std::atomic<quint64>> m_slideEncodeGen = std::make_shared<std::atomic<quint64>>(0);
};

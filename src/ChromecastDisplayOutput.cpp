#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ChromecastManager.h"
#include "../inc/FontFileResolver.h"
#include "../inc/Library.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>

ChromecastDisplayOutput::ChromecastDisplayOutput(const ScreenConfig& config,
                                                 const QString& appId,
                                                 ChromecastManager* manager,
                                                 QObject* parent)
    : QObject(parent)
    , m_config(config)
    , m_appId(appId.trimmed())
    , m_manager(manager)
{
    m_fontPaceTimer = new QTimer(this);
    m_fontPaceTimer->setInterval(20); // Pace large font/media chunks (~2 MB/s) to avoid CastV2 ingress bursts
    connect(m_fontPaceTimer, &QTimer::timeout, this, &ChromecastDisplayOutput::drainNextFontChunk);
}

ChromecastDisplayOutput::~ChromecastDisplayOutput() {
    stop(false);
}

int ChromecastDisplayOutput::readyClientCount() const {
    int count = 0;
    for (const auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            ++count;
        }
    }
    return count;
}

bool ChromecastDisplayOutput::start() {
    if (m_running) return true;
    if (m_appId.isEmpty()) return false;

    m_running = true;
    if (m_manager) {
        m_manager->registerActiveOutput(this);
    }

    for (const auto& target : m_config.chromecastTargets) {
        if (target.host.trimmed().isEmpty()) continue;

        auto* client = new CastV2Client(target.host, target.port, m_appId, this);
        ClientEntry entry{target, client, {}, {}, {}};
        m_clients.append(entry);

        connect(client, &CastV2Client::stateChanged, this,
                [this, target](CastV2Client::State state, const QString& label, double rttMs, const QString& err) {
                    if (m_manager) {
                        m_manager->updateDeviceStatus(target.host, target.port,
                                                      static_cast<int>(state), label, rttMs, err);
                    }
                });

        connect(client, &CastV2Client::readyForContent, this, [this, client]() {
            syncClientFontsAndPush(client);
        });

        client->connectToDevice();
    }

    return true;
}

void ChromecastDisplayOutput::stop(bool sendStopToReceiver) {
    if (!m_running && m_clients.isEmpty()) return;
    m_running = false;
    if (m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }

    if (m_manager) {
        m_manager->unregisterActiveOutput(this);
    }

    for (auto& entry : m_clients) {
        if (entry.client) {
            entry.client->disconnectFromDevice(sendStopToReceiver);
            if (m_manager) {
                m_manager->updateDeviceStatus(entry.target.host, entry.target.port,
                                              static_cast<int>(CastV2Client::State::Disconnected),
                                              QStringLiteral("Disconnected"), -1.0, QString());
            }
            entry.client->deleteLater();
        }
    }
    m_clients.clear();
    m_prefetchMediaIds.clear();
    m_prefetchEncodeKey.clear();
    m_slideEncodeGen->fetch_add(1, std::memory_order_relaxed);
    m_encodedMediaCache.clear();
    m_encodedMediaChunkBytes.clear();
    m_encodedMediaCacheOrder.clear();
    m_encodedMediaCacheBytes = 0;
    m_encodingInFlight.clear();
}

void ChromecastDisplayOutput::updateLayout(const StageProtocol::LayoutPayload& payload) {
    const bool bgChanged = (m_lastLayout.backgroundImage != payload.backgroundImage);
    m_lastLayout = payload;

    if (bgChanged) {
        // Preempt any queued chunks for the superseded background image
        for (auto& entry : m_clients) {
            QQueue<PendingChunk> kept;
            QSet<QString> droppedBgMedia;
            while (!entry.pendingPayloads.isEmpty()) {
                PendingChunk c = entry.pendingPayloads.dequeue();
                if (c.isSlideImage || c.mediaId.isEmpty() || c.mediaId == m_lastLayout.backgroundImage) {
                    kept.enqueue(std::move(c));
                } else {
                    droppedBgMedia.insert(c.mediaId);
                }
            }
            entry.pendingPayloads = std::move(kept);
            for (const QString& droppedId : droppedBgMedia) {
                entry.uploadedMediaOrder.removeAll(droppedId);
            }
        }
    }

    for (auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            // Send pre-serialized layout bytes first (<2 KB) for instant render, then pace custom fonts & media
            entry.client->sendStageRawJson(m_lastLayout.compactJsonUtf8);
            enqueueMissingFonts(entry);
        }
    }

    if (!m_lastLayout.backgroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastLayout.backgroundImage, false, nullptr, false);
    }
    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastForegroundImage, true, nullptr, false);
    }
}

void ChromecastDisplayOutput::updateState(const QByteArray& compactStateJsonUtf8, const QString& foregroundImage) {
    m_lastStateUtf8 = compactStateJsonUtf8;
    const bool fgChanged = (m_lastForegroundImage != foregroundImage);
    m_lastForegroundImage = foregroundImage;
    if (fgChanged) {
        m_slideEncodeGen->fetch_add(1, std::memory_order_relaxed);
    }

    for (auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            entry.client->sendStageRawJson(m_lastStateUtf8);
        }
    }

    if (fgChanged || !m_lastLayout.hasSlideImageWidget || m_lastForegroundImage.isEmpty()) {
        // Latest-wins preemption: drop queued chunks for superseded slide images
        // and remove aborted mediaIds from uploadedMediaOrder so revisiting them re-uploads cleanly.
        const QString activeSlideMedia = m_lastLayout.hasSlideImageWidget ? m_lastForegroundImage : QString();
        for (auto& entry : m_clients) {
            QQueue<PendingChunk> kept;
            QSet<QString> droppedSlideMedia;
            while (!entry.pendingPayloads.isEmpty()) {
                PendingChunk c = entry.pendingPayloads.dequeue();
                if (!c.isSlideImage || (!activeSlideMedia.isEmpty() && c.mediaId == activeSlideMedia)) {
                    kept.enqueue(std::move(c));
                } else if (!c.mediaId.isEmpty()) {
                    droppedSlideMedia.insert(c.mediaId);
                }
            }
            entry.pendingPayloads = std::move(kept);
            for (const QString& droppedId : droppedSlideMedia) {
                entry.uploadedMediaOrder.removeAll(droppedId);
            }
        }
    }

    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        // If this slide image was already queued in the low-priority prefetch lane,
        // promote its remaining chunks immediately into the high-priority lane.
        bool promotedAny = false;
        for (auto& entry : m_clients) {
            if (entry.prefetchPayloads.isEmpty()) continue;
            QQueue<PendingChunk> remainingPrefetch;
            while (!entry.prefetchPayloads.isEmpty()) {
                PendingChunk c = entry.prefetchPayloads.dequeue();
                if (c.isSlideImage && c.mediaId == m_lastForegroundImage) {
                    entry.pendingPayloads.enqueue(std::move(c));
                    promotedAny = true;
                } else {
                    remainingPrefetch.enqueue(std::move(c));
                }
            }
            entry.prefetchPayloads = std::move(remainingPrefetch);
        }
        if (promotedAny && m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
            m_fontPaceTimer->start();
        }
        ensureMediaEnqueued(m_lastForegroundImage, true, nullptr, false);
    }
}

void ChromecastDisplayOutput::setPrefetchSlideImages(const QStringList& mediaIds) {
    if (!m_running) {
        m_prefetchMediaIds = mediaIds;
        return;
    }

    if (m_prefetchMediaIds != mediaIds) {
        m_prefetchMediaIds = mediaIds;
        const QSet<QString> wanted(mediaIds.cbegin(), mediaIds.cend());

        // Drop any queued prefetch chunks that are no longer in the lookahead window
        for (auto& entry : m_clients) {
            if (entry.prefetchPayloads.isEmpty()) continue;
            QQueue<PendingChunk> kept;
            QSet<QString> dropped;
            while (!entry.prefetchPayloads.isEmpty()) {
                PendingChunk c = entry.prefetchPayloads.dequeue();
                if (!c.mediaId.isEmpty() && wanted.contains(c.mediaId)) {
                    kept.enqueue(std::move(c));
                } else if (!c.mediaId.isEmpty()) {
                    dropped.insert(c.mediaId);
                }
            }
            entry.prefetchPayloads = std::move(kept);
            for (const QString& id : dropped) {
                if (id != m_lastForegroundImage && id != m_lastLayout.backgroundImage) {
                    entry.uploadedMediaOrder.removeAll(id);
                }
            }
        }
    }

    pumpNextPrefetch();
}

bool ChromecastDisplayOutput::identifyDevice(const QString& host, quint16 port) {
    for (const auto& entry : m_clients) {
        if (entry.target.host.compare(host, Qt::CaseInsensitive) == 0 && entry.target.port == port) {
            if (entry.client && entry.client->isReady()) {
                QJsonObject msg;
                msg[QStringLiteral("type")] = QStringLiteral("identify");
                msg[QStringLiteral("screenName")] = m_config.name;
                msg[QStringLiteral("deviceName")] = entry.target.name.isEmpty() ? entry.target.host : entry.target.name;
                msg[QStringLiteral("host")] = entry.target.host;
                msg[QStringLiteral("durationMs")] = 4000;
                return entry.client->sendStageMessage(msg);
            }
        }
    }
    return false;
}

void ChromecastDisplayOutput::syncClientFontsAndPush(CastV2Client* client) {
    if (!client || !client->isReady()) return;

    // 1. Send pre-serialized layout + state FIRST so the TV displays immediately (<50 ms)
    if (m_lastLayout.isValid()) {
        client->sendStageRawJson(m_lastLayout.compactJsonUtf8);
    }
    if (!m_lastStateUtf8.isEmpty()) {
        client->sendStageRawJson(m_lastStateUtf8);
    }

    // 2. Queue missing custom fonts paced at 20 ms/chunk; Chromium repaints automatically when FontFace loads
    for (auto& entry : m_clients) {
        if (entry.client == client) {
            entry.pendingPayloads.clear();
            entry.prefetchPayloads.clear();
            entry.uploadedMediaOrder.clear();
            enqueueMissingFonts(entry);
            break;
        }
    }

    // 3. Queue fixed layout background image and active slide image if applicable
    if (!m_lastLayout.backgroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastLayout.backgroundImage, false, client, false);
    }
    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastForegroundImage, true, client, false);
    }
    pumpNextPrefetch();
}

void ChromecastDisplayOutput::enqueueMissingFonts(ClientEntry& entry) {
    CastV2Client* client = entry.client;
    if (!client || !m_manager) return;

    FontFileResolver& resolver = m_manager->fontResolver();
    const auto& bundled = client->receiverBundledFonts();
    const auto& uploaded = client->uploadedFonts();

    for (const auto& spec : m_lastLayout.requiredFonts) {
        if (StageProtocol::isBuiltinOrGenericFont(spec.family)) {
            continue;
        }
        if (!spec.bold && !spec.italic && bundled.contains(spec.family.trimmed().toLower())) {
            continue;
        }

        const QString fontId = FontFileResolver::makeFontId(spec.family, spec.bold, spec.italic);
        if (uploaded.contains(fontId)) {
            continue;
        }

        const ResolvedFont resolved = resolver.resolveFont(spec.family, spec.bold, spec.italic);
        const QList<QByteArray> chunks = StageProtocol::buildFontChunkPayloads(resolved);
        for (const QByteArray& chunkJson : chunks) {
            entry.pendingPayloads.enqueue(PendingChunk{false, QString(), chunkJson});
        }
        if (!chunks.isEmpty()) {
            client->markFontUploaded(fontId);
        }
    }

    if (!entry.pendingPayloads.isEmpty() && m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void ChromecastDisplayOutput::enqueueMediaChunksForClient(ClientEntry& entry,
                                                          const QString& mediaId,
                                                          const QList<QByteArray>& chunks,
                                                          bool isSlideImage,
                                                          bool isPrefetch) {
    if (!entry.client || !entry.client->isReady() || chunks.isEmpty()) return;
    if (entry.uploadedMediaOrder.contains(mediaId)) {
        if (!isPrefetch) {
            entry.uploadedMediaOrder.removeAll(mediaId);
            entry.uploadedMediaOrder.append(mediaId);
        }
        return;
    }

    QQueue<PendingChunk>& targetQueue = isPrefetch ? entry.prefetchPayloads : entry.pendingPayloads;
    for (const QByteArray& chunk : chunks) {
        targetQueue.enqueue(PendingChunk{isSlideImage, mediaId, chunk});
    }
    entry.uploadedMediaOrder.append(mediaId);
    constexpr int kMaxClientMediaLru = 20; // Strictly below receiver.js's 24-entry Blob URL LRU
    while (entry.uploadedMediaOrder.size() > kMaxClientMediaLru) {
        int evictIdx = 0;
        while (evictIdx < entry.uploadedMediaOrder.size() &&
               (entry.uploadedMediaOrder.at(evictIdx) == m_lastForegroundImage ||
                entry.uploadedMediaOrder.at(evictIdx) == m_lastLayout.backgroundImage)) {
            ++evictIdx;
        }
        if (evictIdx >= entry.uploadedMediaOrder.size()) break;
        entry.uploadedMediaOrder.removeAt(evictIdx);
    }
    if (m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void ChromecastDisplayOutput::pumpNextPrefetch() {
    if (!m_running || m_prefetchMediaIds.isEmpty()) return;
    if (!m_prefetchEncodeKey.isEmpty()) return;

    bool anyReady = false;
    for (const auto& entry : m_clients) {
        if (!entry.client || !entry.client->isReady()) continue;
        anyReady = true;
        // Stream one prefetched image at a time so CPU and CastV2 bandwidth stay smooth
        if (!entry.prefetchPayloads.isEmpty()) {
            return;
        }
    }
    if (!anyReady) return;

    for (const QString& mediaId : m_prefetchMediaIds) {
        if (mediaId.isEmpty() || mediaId == m_lastForegroundImage) continue;

        bool anyNeeds = false;
        for (const auto& entry : m_clients) {
            if (!entry.client || !entry.client->isReady()) continue;
            if (!entry.uploadedMediaOrder.contains(mediaId)) {
                anyNeeds = true;
                break;
            }
        }
        if (!anyNeeds) continue;

        ensureMediaEnqueued(mediaId, true, nullptr, true);
        // Stop once one image is either encoding in-flight or queued into prefetchPayloads
        if (!m_prefetchEncodeKey.isEmpty()) {
            return;
        }
        for (const auto& entry : m_clients) {
            if (entry.client && entry.client->isReady() && !entry.prefetchPayloads.isEmpty()) {
                return;
            }
        }
    }
}

void ChromecastDisplayOutput::ensureMediaEnqueued(const QString& mediaId,
                                                  bool isSlideImage,
                                                  CastV2Client* onlyClient,
                                                  bool isPrefetch) {
    if (mediaId.isEmpty() || !m_running) return;

    bool anyNeeds = false;
    for (auto& entry : m_clients) {
        if (!entry.client || !entry.client->isReady()) continue;
        if (onlyClient && entry.client != onlyClient) continue;
        if (!entry.uploadedMediaOrder.contains(mediaId)) {
            anyNeeds = true;
        } else if (!isPrefetch) {
            // Keep sender LRU order aligned with receiver LRU touch on cache hit
            entry.uploadedMediaOrder.removeAll(mediaId);
            entry.uploadedMediaOrder.append(mediaId);
        }
    }
    if (!anyNeeds) return;

    QString fullPath = mediaId;
    if (!QFileInfo(fullPath).isAbsolute()) {
        fullPath = QDir(Library::mediaDir()).filePath(mediaId);
    }
    QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile()) return;

    const QString cacheKey = mediaId + QLatin1Char('|') +
                             QString::number(fi.lastModified().toMSecsSinceEpoch()) +
                             QLatin1Char('|') + QString::number(fi.size());

    auto it = m_encodedMediaCache.constFind(cacheKey);
    if (it != m_encodedMediaCache.constEnd()) {
        m_encodedMediaCacheOrder.removeAll(cacheKey);
        m_encodedMediaCacheOrder.append(cacheKey);
        for (auto& entry : m_clients) {
            if (onlyClient && entry.client != onlyClient) continue;
            enqueueMediaChunksForClient(entry, mediaId, it.value(), isSlideImage, isPrefetch);
        }
        return;
    }

    if (m_encodingInFlight.contains(cacheKey)) {
        return;
    }
    m_encodingInFlight.insert(cacheKey);
    if (isPrefetch) {
        m_prefetchEncodeKey = cacheKey;
    }

    QPointer<ChromecastDisplayOutput> guard(this);
    const auto genCounter = m_slideEncodeGen;
    const quint64 expectedGen = genCounter->load(std::memory_order_relaxed);
    QThreadPool::globalInstance()->start([guard, genCounter, expectedGen, cacheKey, mediaId, fullPath, isSlideImage, isPrefetch]() {
        // Abort obsolete active slide encodes BEFORE hitting disk/decoder during rapid scrubbing
        if (isSlideImage && !isPrefetch && genCounter->load(std::memory_order_relaxed) != expectedGen) {
            if (QCoreApplication* app = QCoreApplication::instance()) {
                QMetaObject::invokeMethod(app, [guard, cacheKey]() {
                    if (guard) guard->m_encodingInFlight.remove(cacheKey);
                }, Qt::QueuedConnection);
            }
            return;
        }

        const QList<QByteArray> chunks = StageProtocol::buildMediaChunkPayloads(mediaId, fullPath, 1280);
        QCoreApplication* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [guard, cacheKey, mediaId, isSlideImage, chunks]() {
            if (!guard) return;
            guard->m_encodingInFlight.remove(cacheKey);
            if (guard->m_prefetchEncodeKey == cacheKey) {
                guard->m_prefetchEncodeKey.clear();
            }
            if (chunks.isEmpty() || !guard->m_running) {
                if (guard->m_running) guard->pumpNextPrefetch();
                return;
            }

            qsizetype entryBytes = 0;
            for (const QByteArray& c : chunks) {
                entryBytes += c.size();
            }

            if (guard->m_encodedMediaChunkBytes.contains(cacheKey)) {
                guard->m_encodedMediaCacheBytes -= guard->m_encodedMediaChunkBytes.value(cacheKey);
            }
            guard->m_encodedMediaCache.insert(cacheKey, chunks);
            guard->m_encodedMediaChunkBytes.insert(cacheKey, entryBytes);
            guard->m_encodedMediaCacheBytes += entryBytes;
            guard->m_encodedMediaCacheOrder.removeAll(cacheKey);
            guard->m_encodedMediaCacheOrder.append(cacheKey);

            constexpr qsizetype kMaxMediaCacheBytes = 24 * 1024 * 1024;
            while ((guard->m_encodedMediaCacheOrder.size() > 24 ||
                    guard->m_encodedMediaCacheBytes > kMaxMediaCacheBytes) &&
                   guard->m_encodedMediaCacheOrder.size() > 1) {
                const QString evicted = guard->m_encodedMediaCacheOrder.takeFirst();
                guard->m_encodedMediaCache.remove(evicted);
                guard->m_encodedMediaCacheBytes -= guard->m_encodedMediaChunkBytes.take(evicted);
            }

            const bool matchesSlide = guard->m_lastLayout.hasSlideImageWidget && guard->m_lastForegroundImage == mediaId;
            const bool matchesBg = guard->m_lastLayout.backgroundImage == mediaId;
            const bool matchesPrefetch = guard->m_prefetchMediaIds.contains(mediaId);
            if (!matchesSlide && !matchesBg && !matchesPrefetch) {
                guard->pumpNextPrefetch();
                return;
            }

            const bool enqueueAsPrefetch = !matchesSlide && !matchesBg;
            const bool effectiveIsSlide = enqueueAsPrefetch ? true : (isSlideImage ? matchesSlide : !matchesBg);
            for (auto& entry : guard->m_clients) {
                guard->enqueueMediaChunksForClient(entry, mediaId, chunks, effectiveIsSlide, enqueueAsPrefetch);
            }
            guard->pumpNextPrefetch();
        }, Qt::QueuedConnection);
    });
}

void ChromecastDisplayOutput::drainNextFontChunk() {
    bool anyRemaining = false;
    bool anyPrefetchPending = false;
    for (auto& entry : m_clients) {
        if (entry.pendingPayloads.isEmpty() && entry.prefetchPayloads.isEmpty()) continue;
        if (!entry.client || !entry.client->isReady()) {
            entry.pendingPayloads.clear();
            entry.prefetchPayloads.clear();
            continue;
        }
        // Always prioritize active fonts/background/current slide over lookahead prefetch
        QQueue<PendingChunk>& srcQueue = !entry.pendingPayloads.isEmpty()
            ? entry.pendingPayloads
            : entry.prefetchPayloads;
        const PendingChunk chunk = srcQueue.dequeue();
        if (!entry.client->sendStageRawJson(chunk.payload) && !chunk.mediaId.isEmpty()) {
            // Send failed: allow retry on next state/layout push rather than assuming uploaded
            entry.uploadedMediaOrder.removeAll(chunk.mediaId);
        }
        if (!entry.pendingPayloads.isEmpty() || !entry.prefetchPayloads.isEmpty()) {
            anyRemaining = true;
        }
        if (!entry.prefetchPayloads.isEmpty()) {
            anyPrefetchPending = true;
        }
    }
    if (!anyRemaining && m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }
    if (!anyPrefetchPending) {
        pumpNextPrefetch();
    }
}

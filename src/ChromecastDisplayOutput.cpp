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
        ClientEntry entry{target, client, {}, {}};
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
        ensureMediaEnqueued(m_lastLayout.backgroundImage, false);
    }
    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastForegroundImage, true);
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
        ensureMediaEnqueued(m_lastForegroundImage, true);
    }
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
            entry.uploadedMediaOrder.clear();
            enqueueMissingFonts(entry);
            break;
        }
    }

    // 3. Queue fixed layout background image and active slide image if applicable
    if (!m_lastLayout.backgroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastLayout.backgroundImage, false, client);
    }
    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastForegroundImage, true, client);
    }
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
                                                          bool isSlideImage) {
    if (!entry.client || !entry.client->isReady() || chunks.isEmpty()) return;
    if (entry.uploadedMediaOrder.contains(mediaId)) {
        entry.uploadedMediaOrder.removeAll(mediaId);
        entry.uploadedMediaOrder.append(mediaId);
        return;
    }

    for (const QByteArray& chunk : chunks) {
        entry.pendingPayloads.enqueue(PendingChunk{isSlideImage, mediaId, chunk});
    }
    entry.uploadedMediaOrder.append(mediaId);
    while (entry.uploadedMediaOrder.size() > 16) {
        entry.uploadedMediaOrder.removeFirst();
    }
    if (m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void ChromecastDisplayOutput::ensureMediaEnqueued(const QString& mediaId,
                                                  bool isSlideImage,
                                                  CastV2Client* onlyClient) {
    if (mediaId.isEmpty() || !m_running) return;

    bool anyNeeds = false;
    for (auto& entry : m_clients) {
        if (!entry.client || !entry.client->isReady()) continue;
        if (onlyClient && entry.client != onlyClient) continue;
        if (!entry.uploadedMediaOrder.contains(mediaId)) {
            anyNeeds = true;
        } else {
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
            enqueueMediaChunksForClient(entry, mediaId, it.value(), isSlideImage);
        }
        return;
    }

    if (m_encodingInFlight.contains(cacheKey)) {
        return;
    }
    m_encodingInFlight.insert(cacheKey);

    QPointer<ChromecastDisplayOutput> guard(this);
    const auto genCounter = m_slideEncodeGen;
    const quint64 expectedGen = genCounter->load(std::memory_order_relaxed);
    QThreadPool::globalInstance()->start([guard, genCounter, expectedGen, cacheKey, mediaId, fullPath, isSlideImage]() {
        // Abort obsolete slide image encodes BEFORE hitting disk/decoder during rapid scrubbing
        if (isSlideImage && genCounter->load(std::memory_order_relaxed) != expectedGen) {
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
            if (chunks.isEmpty() || !guard->m_running) return;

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
            if (!matchesSlide && !matchesBg) return;

            const bool effectiveIsSlide = isSlideImage ? matchesSlide : !matchesBg;
            for (auto& entry : guard->m_clients) {
                guard->enqueueMediaChunksForClient(entry, mediaId, chunks, effectiveIsSlide);
            }
        }, Qt::QueuedConnection);
    });
}

void ChromecastDisplayOutput::drainNextFontChunk() {
    bool anyRemaining = false;
    for (auto& entry : m_clients) {
        if (entry.pendingPayloads.isEmpty()) continue;
        if (!entry.client || !entry.client->isReady()) {
            entry.pendingPayloads.clear();
            continue;
        }
        const PendingChunk chunk = entry.pendingPayloads.dequeue();
        if (!entry.client->sendStageRawJson(chunk.payload) && !chunk.mediaId.isEmpty()) {
            // Send failed: allow retry on next state/layout push rather than assuming uploaded
            entry.uploadedMediaOrder.removeAll(chunk.mediaId);
        }
        if (!entry.pendingPayloads.isEmpty()) {
            anyRemaining = true;
        }
    }
    if (!anyRemaining && m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }
}

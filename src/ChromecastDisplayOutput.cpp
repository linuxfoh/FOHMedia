#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ChromecastManager.h"
#include "../inc/FontFileResolver.h"
#include "../inc/Library.h"
#include "../inc/SettingsManager.h"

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
    m_fontPaceTimer->setTimerType(Qt::PreciseTimer);
    m_fontPaceTimer->setInterval(3); // Smooth 3 ms micro-pacing + receiver chunk_ack credit window
    connect(m_fontPaceTimer, &QTimer::timeout, this, &ChromecastDisplayOutput::drainNextFontChunk);

    m_prefetchQuietTimer = new QTimer(this);
    m_prefetchQuietTimer->setSingleShot(true);
    m_prefetchQuietTimer->setInterval(750); // 750 ms post-switch quiet window so Cast ARM CPU & MediaCodec start Frame 0 uncontested
    connect(m_prefetchQuietTimer, &QTimer::timeout, this, [this]() {
        drainNextFontChunk();
        pumpNextPrefetch();
    });

    if (m_manager && m_manager->settingsManager()) {
        m_maxImageDim = qBound(640, m_manager->settingsManager()->chromecastMaxImageDim(), 3840);
    }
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

void ChromecastDisplayOutput::launchClientForTarget(const ChromecastTarget& target) {
    const quint16 normPort = target.effectivePort();
    auto* client = new CastV2Client(target.host.trimmed(), normPort, m_appId, this);
    ChromecastTarget normalizedTarget = target;
    normalizedTarget.host = target.host.trimmed();
    normalizedTarget.port = normPort;
    ClientEntry entry{normalizedTarget, client, {}, {}, {}, {}, 0, 0, 0};
    m_clients.append(entry);

    // QueuedConnection prevents synchronous re-entry into drainNextFontChunk() from inside QSslSocket::flush()
    connect(client, &CastV2Client::socketBytesWritten, this, [this](qint64) {
        drainNextFontChunk();
    }, Qt::QueuedConnection);

    connect(client, &CastV2Client::stageMessageReceived, this, [this, client](const QJsonObject& msg) {
        if (msg.value(QStringLiteral("type")).toString() == QLatin1String("chunk_ack")) {
            const int acked = std::max(1, msg.value(QStringLiteral("count")).toInt(1));
            for (auto& e : m_clients) {
                if (e.client == client) {
                    e.unackedChunks = std::max(0, e.unackedChunks - acked);
                    break;
                }
            }
            drainNextFontChunk();
        }
    });

    connect(client, &CastV2Client::stateChanged, this,
            [this, host = normalizedTarget.host, normPort](CastV2Client::State state, const QString& label, double rttMs, const QString& err) {
                if (m_manager) {
                    m_manager->updateDeviceStatus(host, normPort,
                                                  static_cast<int>(state), label, rttMs, err);
                }
            });

    connect(client, &CastV2Client::readyForContent, this, [this, client]() {
        syncClientFontsAndPush(client);
    });

    client->connectToDevice();
}

bool ChromecastDisplayOutput::start() {
    if (m_running) return true;
    if (m_appId.isEmpty()) return false;

    m_running = true;
    m_blockedTargets.clear();
    if (m_manager) {
        m_manager->registerActiveOutput(this);
        if (m_manager->discoveryModel()) {
            // Ensure passive mDNS scan is active when casting non-manual targets
            bool hasNonManual = false;
            for (const auto& t : m_config.chromecastTargets) {
                if (!t.isManual && !t.host.trimmed().isEmpty()) {
                    hasNonManual = true;
                    break;
                }
            }
            if (hasNonManual && !m_manager->discoveryModel()->isScanning()) {
                m_manager->setPassiveDiscoveryRequired(true);
            }
            m_discoveryConn = connect(m_manager->discoveryModel(), &ChromecastDiscovery::devicesChanged,
                                      this, &ChromecastDisplayOutput::onDiscoveryUpdated);
        }
    }

    const QList<DiscoveredChromecast> discovered =
        (m_manager && m_manager->discoveryModel()) ? m_manager->discoveryModel()->devices()
                                                   : QList<DiscoveredChromecast>{};

    for (const auto& rawTarget : m_config.chromecastTargets) {
        if (rawTarget.host.trimmed().isEmpty()) continue;

        ChromecastTarget target = rawTarget;
        target.host = rawTarget.host.trimmed();
        target.port = rawTarget.effectivePort();

        if (!target.isManual && m_manager && m_manager->discoveryModel()) {
            // Case 1: Target was saved with a synthetic "host:port" fallback ID before mDNS TXT arrived.
            // Do NOT trigger a false-positive mismatch; upgrade its saved ID if mDNS now knows the real UUID.
            if (!target.hasHardwareId()) {
                for (const auto& dev : discovered) {
                    const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                    if (dev.host.compare(target.host, Qt::CaseInsensitive) == 0 &&
                        devPort == target.port &&
                        !ChromecastTarget::isSyntheticEndpointId(dev.id)) {
                        target.id = dev.id.trimmed();
                        if (m_manager->screenModel()) {
                            m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                                m_config.name, target.host, target.port, target.id, target.host, target.port);
                        }
                        break;
                    }
                }
            } else {
                // Case 2: Target has a real hardware UUID. First check if mDNS sees that exact UUID (even at a new DHCP IP!).
                bool foundTargetUuid = false;
                for (const auto& dev : discovered) {
                    if (!ChromecastTarget::isSyntheticEndpointId(dev.id) &&
                        dev.id.compare(target.id.trimmed(), Qt::CaseInsensitive) == 0) {
                        foundTargetUuid = true;
                        const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                        if (dev.host.compare(target.host, Qt::CaseInsensitive) != 0 || devPort != target.port) {
                            qInfo() << "ChromecastDisplayOutput: Auto-following Chromecast" << target.name
                                    << "(" << target.id << ") from" << target.host << "to new DHCP IP" << dev.host;
                            if (m_manager->screenModel()) {
                                m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                                    m_config.name, target.host, target.port, dev.id, dev.host, devPort);
                            }
                            target.host = dev.host.trimmed();
                            target.port = devPort;
                        }
                        break;
                    }
                }

                // Case 3: Target UUID is not currently seen on mDNS — guard against DHCP IP swap if ANOTHER device UUID is at target.host:port!
                if (!foundTargetUuid) {
                    bool ipMismatch = false;
                    QString conflictingDeviceName;
                    for (const auto& dev : discovered) {
                        const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                        if (dev.host.compare(target.host, Qt::CaseInsensitive) == 0 &&
                            devPort == target.port &&
                            !ChromecastTarget::isSyntheticEndpointId(dev.id) &&
                            dev.id.compare(target.id.trimmed(), Qt::CaseInsensitive) != 0) {
                            ipMismatch = true;
                            conflictingDeviceName = dev.friendlyName.isEmpty() ? dev.id : dev.friendlyName;
                            break;
                        }
                    }
                    if (ipMismatch) {
                        const QString err = QStringLiteral("IP reassigned to '%1' — re-select device in Displays")
                                                .arg(conflictingDeviceName);
                        qWarning() << "ChromecastDisplayOutput: Refusing to cast" << m_config.name
                                   << "to" << target.host << ":" << target.port
                                   << "expected id" << target.id << "but mDNS reports" << conflictingDeviceName;
                        m_manager->updateDeviceStatus(target.host, target.port,
                                                      static_cast<int>(CastV2Client::State::Error),
                                                      QStringLiteral("Device ID Mismatch"), -1.0, err);
                        m_blockedTargets.append(target);
                        emit warningOccurred(QStringLiteral("Chromecast '%1' (%2): %3")
                                                 .arg(m_config.name,
                                                      target.name.isEmpty() ? target.host : target.name,
                                                      err));
                        continue;
                    }
                }
            }
        }

        launchClientForTarget(target);
    }

    return true;
}

void ChromecastDisplayOutput::onDiscoveryUpdated() {
    if (!m_running || !m_manager || !m_manager->discoveryModel()) return;
    const QList<DiscoveredChromecast> discovered = m_manager->discoveryModel()->devices();
    if (discovered.isEmpty()) return;

    // 1. Check active/connecting clients for late-arriving mDNS ID mismatches or DHCP IP changes
    QList<ChromecastTarget> targetsToRelaunch;
    for (qsizetype i = m_clients.size() - 1; i >= 0; --i) {
        ClientEntry& entry = m_clients[i];
        if (entry.target.isManual) continue;
        const quint16 curPort = entry.target.effectivePort();

        if (!entry.target.hasHardwareId()) {
            // Upgrade synthetic "host:port" ID once TXT arrives for this endpoint
            for (const auto& dev : discovered) {
                const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                if (dev.host.compare(entry.target.host, Qt::CaseInsensitive) == 0 &&
                    devPort == curPort &&
                    !ChromecastTarget::isSyntheticEndpointId(dev.id)) {
                    entry.target.id = dev.id.trimmed();
                    if (m_manager->screenModel()) {
                        m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                            m_config.name, entry.target.host, curPort, entry.target.id, entry.target.host, curPort);
                    }
                    break;
                }
            }
            continue;
        }

        // Check if mDNS sees our exact hardware UUID at a DIFFERENT IP
        const DiscoveredChromecast* movedDev = nullptr;
        const DiscoveredChromecast* conflictAtOldEndpoint = nullptr;
        for (const auto& dev : discovered) {
            if (ChromecastTarget::isSyntheticEndpointId(dev.id)) continue;
            const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
            if (dev.id.compare(entry.target.id.trimmed(), Qt::CaseInsensitive) == 0) {
                if (dev.host.compare(entry.target.host, Qt::CaseInsensitive) != 0 || devPort != curPort) {
                    movedDev = &dev;
                }
            } else if (dev.host.compare(entry.target.host, Qt::CaseInsensitive) == 0 && devPort == curPort) {
                conflictAtOldEndpoint = &dev;
            }
        }

        if (conflictAtOldEndpoint) {
            // Late mDNS response proved another Chromecast owns this IP: abort connection immediately!
            if (entry.client) {
                entry.client->disconnect(this);
                entry.client->disconnectFromDevice(false);
                entry.client->deleteLater();
                entry.client = nullptr;
            }
            ChromecastTarget savedTarget = entry.target;
            m_clients.removeAt(i);

            if (movedDev) {
                const quint16 newPort = (movedDev->port == 0 ? 8009 : movedDev->port);
                if (m_manager->screenModel()) {
                    m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                        m_config.name, savedTarget.host, curPort, movedDev->id, movedDev->host, newPort);
                }
                savedTarget.host = movedDev->host.trimmed();
                savedTarget.port = newPort;
                targetsToRelaunch.append(savedTarget);
            } else {
                const QString conflictName = conflictAtOldEndpoint->friendlyName.isEmpty()
                    ? conflictAtOldEndpoint->id
                    : conflictAtOldEndpoint->friendlyName;
                const QString err = QStringLiteral("IP reassigned to '%1' — re-select device in Displays").arg(conflictName);
                m_manager->updateDeviceStatus(savedTarget.host, curPort,
                                              static_cast<int>(CastV2Client::State::Error),
                                              QStringLiteral("Device ID Mismatch"), -1.0, err);
                m_blockedTargets.append(savedTarget);
                emit warningOccurred(QStringLiteral("Chromecast '%1' (%2): %3")
                                         .arg(m_config.name,
                                              savedTarget.name.isEmpty() ? savedTarget.host : savedTarget.name,
                                              err));
            }
        } else if (movedDev && (!entry.client || !entry.client->isReady())) {
            // Old IP is dead/unconnected and mDNS found our exact hardware UUID at a new DHCP IP
            if (entry.client) {
                entry.client->disconnect(this);
                entry.client->disconnectFromDevice(false);
                m_manager->updateDeviceStatus(entry.target.host, curPort,
                                              static_cast<int>(CastV2Client::State::Disconnected),
                                              QStringLiteral("Disconnected"), -1.0, QString());
                entry.client->deleteLater();
                entry.client = nullptr;
            }
            ChromecastTarget movedTarget = entry.target;
            const quint16 newPort = (movedDev->port == 0 ? 8009 : movedDev->port);
            if (m_manager->screenModel()) {
                m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                    m_config.name, movedTarget.host, curPort, movedDev->id, movedDev->host, newPort);
            }
            movedTarget.host = movedDev->host.trimmed();
            movedTarget.port = newPort;
            m_clients.removeAt(i);
            targetsToRelaunch.append(movedTarget);
        }
    }

    // 2. Auto-recover any previously blocked target if its real hardware UUID appears on mDNS
    for (qsizetype i = m_blockedTargets.size() - 1; i >= 0; --i) {
        const ChromecastTarget& blocked = m_blockedTargets[i];
        if (!blocked.hasHardwareId()) continue;
        for (const auto& dev : discovered) {
            if (!ChromecastTarget::isSyntheticEndpointId(dev.id) &&
                dev.id.compare(blocked.id.trimmed(), Qt::CaseInsensitive) == 0) {
                ChromecastTarget healed = blocked;
                const quint16 newPort = (dev.port == 0 ? 8009 : dev.port);
                if (m_manager->screenModel()) {
                    m_manager->screenModel()->syncChromecastTargetFromDiscovery(
                        m_config.name, blocked.host, blocked.effectivePort(), dev.id, dev.host, newPort);
                }
                healed.host = dev.host.trimmed();
                healed.port = newPort;
                m_blockedTargets.removeAt(i);
                targetsToRelaunch.append(healed);
                break;
            }
        }
    }

    for (const ChromecastTarget& t : targetsToRelaunch) {
        launchClientForTarget(t);
    }
}

void ChromecastDisplayOutput::stop(bool sendStopToReceiver) {
    if (!m_running && m_clients.isEmpty() && m_blockedTargets.isEmpty()) return;
    m_running = false;
    if (m_discoveryConn) {
        disconnect(m_discoveryConn);
        m_discoveryConn = QMetaObject::Connection();
    }
    m_blockedTargets.clear();
    if (m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }
    if (m_prefetchQuietTimer) {
        m_prefetchQuietTimer->stop();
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
    m_prefetchMediaItems.clear();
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

    // Always reserve a quiet CastV2/CPU window across every layout/deck switch — even when the
    // incoming video or image is already cached in receiver RAM — so in-flight lookahead prefetches
    // never hammer Chromecast's single JS thread while MSE splices and starts MediaCodec playback.
    if (m_prefetchQuietTimer) {
        m_prefetchQuietTimer->start();
    }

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
                if (entry.uploadedMediaOrder.removeAll(droppedId) > 0) {
                    entry.uploadedMediaTotalBytes = std::max<qsizetype>(0, entry.uploadedMediaTotalBytes - entry.uploadedMediaSizes.take(droppedId));
                }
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
        // If this background asset was already streaming in the low-priority prefetch lane,
        // promote its remaining chunks immediately into the high-priority active lane so
        // refreshChromecastPrefetch() never drops half-uploaded active background media.
        bool promotedBg = false;
        for (auto& entry : m_clients) {
            if (entry.prefetchPayloads.isEmpty()) continue;
            QQueue<PendingChunk> remainingPrefetch;
            while (!entry.prefetchPayloads.isEmpty()) {
                PendingChunk c = entry.prefetchPayloads.dequeue();
                if (!c.mediaId.isEmpty() && c.mediaId == m_lastLayout.backgroundImage) {
                    entry.pendingPayloads.enqueue(std::move(c));
                    promotedBg = true;
                } else {
                    remainingPrefetch.enqueue(std::move(c));
                }
            }
            entry.prefetchPayloads = std::move(remainingPrefetch);
        }
        if (promotedBg) {
            drainNextFontChunk();
        }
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
        if (m_prefetchQuietTimer && !m_lastForegroundImage.isEmpty()) {
            m_prefetchQuietTimer->start();
        }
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
                if (entry.uploadedMediaOrder.removeAll(droppedId) > 0) {
                    entry.uploadedMediaTotalBytes = std::max<qsizetype>(0, entry.uploadedMediaTotalBytes - entry.uploadedMediaSizes.take(droppedId));
                }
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
        if (promotedAny) {
            drainNextFontChunk();
        }
        ensureMediaEnqueued(m_lastForegroundImage, true, nullptr, false);
    }
}

void ChromecastDisplayOutput::setPrefetchMediaItems(const QList<PrefetchMediaItem>& items) {
    if (!m_running) {
        m_prefetchMediaItems = items;
        return;
    }

    if (m_prefetchMediaItems != items) {
        m_prefetchMediaItems = items;
        QSet<QString> wanted;
        wanted.reserve(items.size());
        for (const auto& item : items) {
            if (!item.mediaId.isEmpty()) {
                wanted.insert(item.mediaId);
            }
        }

        // Drop any queued prefetch chunks that are no longer in the lookahead window
        for (auto& entry : m_clients) {
            if (entry.prefetchPayloads.isEmpty()) continue;
            QQueue<PendingChunk> kept;
            QSet<QString> dropped;
            while (!entry.prefetchPayloads.isEmpty()) {
                PendingChunk c = entry.prefetchPayloads.dequeue();
                if (!c.mediaId.isEmpty() &&
                    (c.mediaId == m_lastLayout.backgroundImage ||
                     (m_lastLayout.hasSlideImageWidget && c.mediaId == m_lastForegroundImage))) {
                    entry.pendingPayloads.enqueue(std::move(c));
                } else if (!c.mediaId.isEmpty() && wanted.contains(c.mediaId)) {
                    kept.enqueue(std::move(c));
                } else if (!c.mediaId.isEmpty()) {
                    dropped.insert(c.mediaId);
                }
            }
            entry.prefetchPayloads = std::move(kept);
            for (const QString& id : dropped) {
                if (id != m_lastForegroundImage && id != m_lastLayout.backgroundImage) {
                    if (entry.uploadedMediaOrder.removeAll(id) > 0) {
                        entry.uploadedMediaTotalBytes = std::max<qsizetype>(0, entry.uploadedMediaTotalBytes - entry.uploadedMediaSizes.take(id));
                    }
                }
            }
        }
    }

    pumpNextPrefetch();
}

void ChromecastDisplayOutput::setPrefetchSlideImages(const QStringList& mediaIds) {
    QList<PrefetchMediaItem> items;
    items.reserve(mediaIds.size());
    for (const QString& id : mediaIds) {
        if (!id.isEmpty()) {
            items.append(PrefetchMediaItem{id, true});
        }
    }
    setPrefetchMediaItems(items);
}

void ChromecastDisplayOutput::setMaxMediaDim(int maxDim) {
    const int clampedDim = qBound(640, maxDim, 3840);
    if (m_maxImageDim == clampedDim) {
        return;
    }

    m_maxImageDim = clampedDim;
    if (!m_running) {
        return;
    }

    m_slideEncodeGen->fetch_add(1, std::memory_order_relaxed);
    m_prefetchEncodeKey.clear();

    // Retain any queued font chunks, drop superseded media chunks, and re-push active media at the new resolution
    for (auto& entry : m_clients) {
        QQueue<PendingChunk> keptFonts;
        while (!entry.pendingPayloads.isEmpty()) {
            PendingChunk c = entry.pendingPayloads.dequeue();
            if (c.mediaId.isEmpty()) {
                keptFonts.enqueue(std::move(c));
            }
        }
        entry.pendingPayloads = std::move(keptFonts);
        entry.prefetchPayloads.clear();
        entry.uploadedMediaOrder.clear();
        entry.uploadedMediaSizes.clear();
        entry.uploadedMediaTotalBytes = 0;
    }

    if (!m_lastLayout.backgroundImage.isEmpty()) {
        // If this background asset was already streaming in the low-priority prefetch lane,
        // promote its remaining chunks immediately into the high-priority active lane so
        // refreshChromecastPrefetch() never drops half-uploaded active background media.
        bool promotedBg = false;
        for (auto& entry : m_clients) {
            if (entry.prefetchPayloads.isEmpty()) continue;
            QQueue<PendingChunk> remainingPrefetch;
            while (!entry.prefetchPayloads.isEmpty()) {
                PendingChunk c = entry.prefetchPayloads.dequeue();
                if (!c.mediaId.isEmpty() && c.mediaId == m_lastLayout.backgroundImage) {
                    entry.pendingPayloads.enqueue(std::move(c));
                    promotedBg = true;
                } else {
                    remainingPrefetch.enqueue(std::move(c));
                }
            }
            entry.prefetchPayloads = std::move(remainingPrefetch);
        }
        if (promotedBg) {
            drainNextFontChunk();
        }
        ensureMediaEnqueued(m_lastLayout.backgroundImage, false, nullptr, false);
    }
    if (m_lastLayout.hasSlideImageWidget && !m_lastForegroundImage.isEmpty()) {
        ensureMediaEnqueued(m_lastForegroundImage, true, nullptr, false);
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
            entry.uploadedMediaSizes.clear();
            entry.uploadedMediaTotalBytes = 0;
            entry.unackedChunks = 0;
            entry.lastChunkSentMs = 0;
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
            entry.pendingPayloads.enqueue(PendingChunk{false, QString(), chunkJson, nullptr, nullptr, 0});
        }
        if (!chunks.isEmpty()) {
            client->markFontUploaded(fontId);
        }
    }

    if (!entry.pendingPayloads.isEmpty()) {
        drainNextFontChunk();
    }
}

void ChromecastDisplayOutput::trimClientUploadedLru(ClientEntry& entry) {
    // Strictly below receiver.js's 24-entry & 160 MiB media LRU caps so sender & receiver caches stay aligned
    constexpr int kMaxClientMediaLru = 20;
    constexpr qsizetype kMaxClientMediaBytes = 140 * 1024 * 1024;
    while (entry.uploadedMediaOrder.size() > kMaxClientMediaLru ||
           (entry.uploadedMediaTotalBytes > kMaxClientMediaBytes && entry.uploadedMediaOrder.size() > 1)) {
        int evictIdx = 0;
        while (evictIdx < entry.uploadedMediaOrder.size() &&
               (entry.uploadedMediaOrder.at(evictIdx) == m_lastForegroundImage ||
                entry.uploadedMediaOrder.at(evictIdx) == m_lastLayout.backgroundImage)) {
            ++evictIdx;
        }
        if (evictIdx >= entry.uploadedMediaOrder.size()) break;
        const QString evictedId = entry.uploadedMediaOrder.takeAt(evictIdx);
        entry.uploadedMediaTotalBytes = std::max<qsizetype>(0, entry.uploadedMediaTotalBytes - entry.uploadedMediaSizes.take(evictedId));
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

    qsizetype approxDecodedBytes = 0;
    QQueue<PendingChunk>& targetQueue = isPrefetch ? entry.prefetchPayloads : entry.pendingPayloads;
    for (const QByteArray& chunk : chunks) {
        approxDecodedBytes += (chunk.size() * 3) / 4;
        targetQueue.enqueue(PendingChunk{isSlideImage, mediaId, chunk, nullptr, nullptr, 0});
    }
    entry.uploadedMediaOrder.append(mediaId);
    entry.uploadedMediaSizes.insert(mediaId, approxDecodedBytes);
    entry.uploadedMediaTotalBytes += approxDecodedBytes;
    trimClientUploadedLru(entry);
    drainNextFontChunk();
}

void ChromecastDisplayOutput::enqueueStreamingMediaForClient(
    ClientEntry& entry,
    const QString& mediaId,
    const std::shared_ptr<const StageProtocol::PreparedCastMedia>& streamSrc,
    bool isSlideImage,
    bool isPrefetch) {
    if (!entry.client || !entry.client->isReady() || !streamSrc || !streamSrc->isValid()) return;
    if (entry.uploadedMediaOrder.contains(mediaId)) {
        if (!isPrefetch) {
            entry.uploadedMediaOrder.removeAll(mediaId);
            entry.uploadedMediaOrder.append(mediaId);
        }
        return;
    }

    QQueue<PendingChunk>& targetQueue = isPrefetch ? entry.prefetchPayloads : entry.pendingPayloads;
    PendingChunk streamItem;
    streamItem.isSlideImage = isSlideImage;
    streamItem.mediaId = mediaId;
    streamItem.streamSource = streamSrc;
    streamItem.openFile = streamSrc->isDiskBacked() ? std::make_shared<QFile>() : nullptr;
    streamItem.nextChunkIndex = 0;
    targetQueue.enqueue(std::move(streamItem));

    const qsizetype rawBytes = static_cast<qsizetype>(streamSrc->totalRawBytes);
    entry.uploadedMediaOrder.append(mediaId);
    entry.uploadedMediaSizes.insert(mediaId, rawBytes);
    entry.uploadedMediaTotalBytes += rawBytes;
    trimClientUploadedLru(entry);
    drainNextFontChunk();
}

void ChromecastDisplayOutput::pumpNextPrefetch() {
    if (!m_running || m_prefetchMediaItems.isEmpty()) return;
    if (!m_prefetchEncodeKey.isEmpty()) return;
    if (m_prefetchQuietTimer && m_prefetchQuietTimer->isActive()) return;

    bool anyReady = false;
    for (const auto& entry : m_clients) {
        if (!entry.client || !entry.client->isReady()) continue;
        anyReady = true;
        // Yield background prefetch while active scene chunks are draining, and stream one prefetched asset at a time
        if (!entry.pendingPayloads.isEmpty() || !entry.prefetchPayloads.isEmpty()) {
            return;
        }
    }
    if (!anyReady) return;

    for (const PrefetchMediaItem& item : std::as_const(m_prefetchMediaItems)) {
        const QString& mediaId = item.mediaId;
        if (mediaId.isEmpty() || mediaId == m_lastForegroundImage || mediaId == m_lastLayout.backgroundImage) {
            continue;
        }

        bool anyNeeds = false;
        for (const auto& entry : m_clients) {
            if (!entry.client || !entry.client->isReady()) continue;
            if (!entry.uploadedMediaOrder.contains(mediaId)) {
                anyNeeds = true;
                break;
            }
        }
        if (!anyNeeds) continue;

        ensureMediaEnqueued(mediaId, item.isSlideImage, nullptr, true);
        // Stop once one asset is either encoding in-flight or queued into prefetchPayloads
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
    if (fullPath.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        fullPath = QUrl(fullPath).toLocalFile();
    }
    if (!QFileInfo(fullPath).isAbsolute()) {
        fullPath = QDir(Library::mediaDir()).filePath(fullPath);
    }
    QFileInfo fi(fullPath);
    if (!fi.exists() || !fi.isFile()) return;

    const int encodeMaxDim = m_maxImageDim;
    const bool cover16x9 = !isSlideImage;

    const QString cacheKey = mediaId + QLatin1Char('|') +
                             QString::number(fi.lastModified().toMSecsSinceEpoch()) +
                             QLatin1Char('|') + QString::number(fi.size()) +
                             QLatin1Char('|') + QString::number(encodeMaxDim) +
                             (cover16x9 ? QStringLiteral("|bg") : QStringLiteral("|fg"));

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

    // Dedicated bounded low-priority Cast pool so transcoding/encoding never competes with
    // MediaImageProvider native display / UI image decode workers on QThreadPool::globalInstance().
    static QThreadPool* s_castEncodePool = []() {
        auto* p = new QThreadPool();
        p->setMaxThreadCount(2);
        p->setThreadPriority(QThread::LowPriority);
        p->setExpiryTimeout(15000);
        return p;
    }();

    QPointer<ChromecastDisplayOutput> guard(this);
    const auto genCounter = m_slideEncodeGen;
    const quint64 expectedGen = genCounter->load(std::memory_order_relaxed);
    s_castEncodePool->start([guard, genCounter, expectedGen, cacheKey, mediaId, fullPath,
                             isSlideImage, isPrefetch, encodeMaxDim, cover16x9]() {
        // Abort obsolete active slide encodes BEFORE hitting disk/decoder during rapid scrubbing
        if (isSlideImage && !isPrefetch && genCounter->load(std::memory_order_relaxed) != expectedGen) {
            if (QCoreApplication* app = QCoreApplication::instance()) {
                QMetaObject::invokeMethod(app, [guard, cacheKey]() {
                    if (guard) guard->m_encodingInFlight.remove(cacheKey);
                }, Qt::QueuedConnection);
            }
            return;
        }

        StageProtocol::PreparedCastMedia prepared =
            StageProtocol::prepareCastMediaSource(mediaId, fullPath, encodeMaxDim, cover16x9);

        // Materialize small assets (<= 2 MiB: 4K still fMP4s ~300 KB and small PNGs) into RAM chunks for
        // fast LRU reuse; stream > 2 MiB assets (e.g. 48 MiB videos) directly in 42 KiB slices on demand
        // so host RAM stays < 128 KiB instead of spiking to 114 MiB!
        constexpr qint64 kMaxInMemoryChunkAssetBytes = 2LL * 1024 * 1024;
        QList<QByteArray> chunks;
        std::shared_ptr<const StageProtocol::PreparedCastMedia> streamSrc;
        if (prepared.isValid()) {
            if (prepared.isDiskBacked() && prepared.totalRawBytes > kMaxInMemoryChunkAssetBytes) {
                streamSrc = std::make_shared<StageProtocol::PreparedCastMedia>(std::move(prepared));
            } else {
                chunks.reserve(prepared.totalChunks);
                QFile openFile;
                for (int i = 0; i < prepared.totalChunks; ++i) {
                    QByteArray c = prepared.buildChunkPayload(i, prepared.isDiskBacked() ? &openFile : nullptr);
                    if (c.isEmpty()) {
                        chunks.clear();
                        break;
                    }
                    chunks.append(std::move(c));
                }
            }
        }

        QCoreApplication* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [guard, cacheKey, mediaId, isSlideImage, chunks, streamSrc, encodeMaxDim]() {
            if (!guard) return;
            guard->m_encodingInFlight.remove(cacheKey);
            if (guard->m_prefetchEncodeKey == cacheKey) {
                guard->m_prefetchEncodeKey.clear();
            }
            if ((chunks.isEmpty() && !streamSrc) || !guard->m_running) {
                if (guard->m_running) guard->pumpNextPrefetch();
                return;
            }

            if (!chunks.isEmpty()) {
                qsizetype entryBytes = 0;
                for (const QByteArray& c : chunks) {
                    entryBytes += c.size();
                }

                constexpr qsizetype kMaxMediaCacheBytes = 64 * 1024 * 1024;
                constexpr qsizetype kMaxSingleCachedEntryBytes = 4 * 1024 * 1024;
                if (guard->m_encodedMediaChunkBytes.contains(cacheKey)) {
                    guard->m_encodedMediaCacheBytes -= guard->m_encodedMediaChunkBytes.take(cacheKey);
                    guard->m_encodedMediaCache.remove(cacheKey);
                    guard->m_encodedMediaCacheOrder.removeAll(cacheKey);
                }
                if (entryBytes <= kMaxSingleCachedEntryBytes) {
                    guard->m_encodedMediaCache.insert(cacheKey, chunks);
                    guard->m_encodedMediaChunkBytes.insert(cacheKey, entryBytes);
                    guard->m_encodedMediaCacheBytes += entryBytes;
                    guard->m_encodedMediaCacheOrder.append(cacheKey);

                    while ((guard->m_encodedMediaCacheOrder.size() > 20 ||
                            guard->m_encodedMediaCacheBytes > kMaxMediaCacheBytes) &&
                           guard->m_encodedMediaCacheOrder.size() > 1) {
                        const QString evicted = guard->m_encodedMediaCacheOrder.takeFirst();
                        guard->m_encodedMediaCache.remove(evicted);
                        guard->m_encodedMediaCacheBytes -= guard->m_encodedMediaChunkBytes.take(evicted);
                    }
                }
            }

            if (guard->m_maxImageDim != encodeMaxDim) {
                guard->pumpNextPrefetch();
                return;
            }

            const bool matchesSlide = guard->m_lastLayout.hasSlideImageWidget && guard->m_lastForegroundImage == mediaId;
            const bool matchesBg = guard->m_lastLayout.backgroundImage == mediaId;
            bool matchesPrefetch = false;
            for (const auto& pItem : std::as_const(guard->m_prefetchMediaItems)) {
                if (pItem.mediaId == mediaId) {
                    matchesPrefetch = true;
                    break;
                }
            }
            if (!matchesSlide && !matchesBg && !matchesPrefetch) {
                guard->pumpNextPrefetch();
                return;
            }

            const bool enqueueAsPrefetch = !matchesSlide && !matchesBg;
            const bool effectiveIsSlide = enqueueAsPrefetch ? true : (isSlideImage ? matchesSlide : !matchesBg);
            for (auto& entry : guard->m_clients) {
                if (streamSrc) {
                    guard->enqueueStreamingMediaForClient(entry, mediaId, streamSrc, effectiveIsSlide, enqueueAsPrefetch);
                } else {
                    guard->enqueueMediaChunksForClient(entry, mediaId, chunks, effectiveIsSlide, enqueueAsPrefetch);
                }
            }
            guard->pumpNextPrefetch();
        }, Qt::QueuedConnection);
    });
}

void ChromecastDisplayOutput::drainNextFontChunk() {
    if (m_drainingChunks) return;
    m_drainingChunks = true;

    constexpr qint64 kMaxSocketInFlightBytes = 1024 * 1024; // 1 MiB TLS socket buffer cap
    constexpr int kMaxUnackedChunks = 24;                   // ~1 MiB raw credit window flow-controlled by receiver chunk_ack
    constexpr int kMaxBurstPerTick = 4;                     // Smooth 4-chunk / 3ms pacing (~56 MB/s ceiling, zero multi-MB spike)
    constexpr qint64 kLegacyNoAckPaceMs = 4;                // Safe ~10.5 MB/s fallback if receiver lacks chunk_ack

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const bool prefetchPaused = (m_prefetchQuietTimer && m_prefetchQuietTimer->isActive());
    bool anyHighPriorityPending = false;
    bool anyPrefetchPending = false;
    bool sentHighPriorityThisTurn = false;

    for (auto& entry : m_clients) {
        if (entry.pendingPayloads.isEmpty() && entry.prefetchPayloads.isEmpty()) continue;
        if (!entry.client || !entry.client->isReady()) {
            entry.pendingPayloads.clear();
            entry.prefetchPayloads.clear();
            entry.unackedChunks = 0;
            continue;
        }

        const bool hasAckFlowControl = entry.client->receiverSupportsChunkAck();
        // Safety self-heal if an ACK were ever delayed > 400 ms on congested Wi-Fi
        if (hasAckFlowControl && entry.unackedChunks >= kMaxUnackedChunks &&
            entry.lastChunkSentMs > 0 && (nowMs - entry.lastChunkSentMs) > 400) {
            entry.unackedChunks = 0;
        }

        int sentThisTurn = 0;
        while ((!entry.pendingPayloads.isEmpty() || (!prefetchPaused && !entry.prefetchPayloads.isEmpty())) &&
               sentThisTurn < kMaxBurstPerTick &&
               entry.client->bytesToWrite() < kMaxSocketInFlightBytes) {
            if (hasAckFlowControl) {
                if (entry.unackedChunks >= kMaxUnackedChunks) {
                    break;
                }
            } else {
                if (sentThisTurn > 0 || (entry.lastChunkSentMs > 0 && (nowMs - entry.lastChunkSentMs) < kLegacyNoAckPaceMs)) {
                    break;
                }
            }

            const bool fromHighPriority = !entry.pendingPayloads.isEmpty();
            QQueue<PendingChunk>& srcQueue = fromHighPriority
                ? entry.pendingPayloads
                : entry.prefetchPayloads;
            PendingChunk& front = srcQueue.head();
            QByteArray payloadToSend;
            if (front.streamSource) {
                payloadToSend = front.streamSource->buildChunkPayload(front.nextChunkIndex, front.openFile.get());
            } else {
                payloadToSend = front.payload;
            }
            if (payloadToSend.isEmpty() || !entry.client->sendStageRawJson(payloadToSend)) {
                const QString failedMediaId = front.mediaId;
                srcQueue.dequeue();
                if (!failedMediaId.isEmpty() && entry.uploadedMediaOrder.removeAll(failedMediaId) > 0) {
                    entry.uploadedMediaTotalBytes = std::max<qsizetype>(
                        0, entry.uploadedMediaTotalBytes - entry.uploadedMediaSizes.take(failedMediaId));
                }
                break;
            }
            if (front.streamSource) {
                ++front.nextChunkIndex;
                if (front.nextChunkIndex >= front.streamSource->totalChunks) {
                    srcQueue.dequeue();
                }
            } else {
                srcQueue.dequeue();
            }
            ++sentThisTurn;
            if (fromHighPriority) {
                sentHighPriorityThisTurn = true;
            }
            entry.lastChunkSentMs = nowMs;
            if (hasAckFlowControl) {
                ++entry.unackedChunks;
            }
        }

        if (!entry.pendingPayloads.isEmpty()) {
            anyHighPriorityPending = true;
        }
        if (!entry.prefetchPayloads.isEmpty()) {
            anyPrefetchPending = true;
        }
    }

    if (sentHighPriorityThisTurn && m_prefetchQuietTimer) {
        m_prefetchQuietTimer->start();
    }

    if (m_fontPaceTimer) {
        const bool shouldPaceNow = anyHighPriorityPending || (anyPrefetchPending && !prefetchPaused);
        if (shouldPaceNow && !m_fontPaceTimer->isActive()) {
            m_fontPaceTimer->start();
        } else if (!shouldPaceNow && m_fontPaceTimer->isActive()) {
            m_fontPaceTimer->stop();
        }
    }
    m_drainingChunks = false;

    if (!anyHighPriorityPending && !anyPrefetchPending &&
        (!m_prefetchQuietTimer || !m_prefetchQuietTimer->isActive())) {
        pumpNextPrefetch();
    }
}

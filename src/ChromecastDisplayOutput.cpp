#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ChromecastManager.h"
#include "../inc/FontFileResolver.h"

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
    m_fontPaceTimer->setInterval(20); // Pace large font chunks (~2 MB/s) to avoid CastV2 ingress bursts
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
        ClientEntry entry{target, client, {}};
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
}

void ChromecastDisplayOutput::updateLayout(const StageProtocol::LayoutPayload& payload) {
    m_lastLayout = payload;

    for (auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            // Send pre-serialized layout bytes first (<2 KB) for instant render, then pace custom fonts
            entry.client->sendStageRawJson(m_lastLayout.compactJsonUtf8);
            enqueueMissingFonts(entry);
        }
    }
}

void ChromecastDisplayOutput::updateState(const QByteArray& compactStateJsonUtf8) {
    m_lastStateUtf8 = compactStateJsonUtf8;

    for (const auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            entry.client->sendStageRawJson(m_lastStateUtf8);
        }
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
            entry.pendingFontPayloads.clear();
            enqueueMissingFonts(entry);
            break;
        }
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
            entry.pendingFontPayloads.enqueue(chunkJson);
        }
        if (!chunks.isEmpty()) {
            client->markFontUploaded(fontId);
        }
    }

    if (!entry.pendingFontPayloads.isEmpty() && m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void ChromecastDisplayOutput::drainNextFontChunk() {
    bool anyRemaining = false;
    for (auto& entry : m_clients) {
        if (entry.pendingFontPayloads.isEmpty()) continue;
        if (!entry.client || !entry.client->isReady()) {
            entry.pendingFontPayloads.clear();
            continue;
        }
        entry.client->sendStageRawJson(entry.pendingFontPayloads.dequeue());
        if (!entry.pendingFontPayloads.isEmpty()) {
            anyRemaining = true;
        }
    }
    if (!anyRemaining && m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }
}

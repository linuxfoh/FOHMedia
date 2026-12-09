#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ChromecastManager.h"
#include "../inc/FontFileResolver.h"

#include <QJsonArray>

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

QString ChromecastDisplayOutput::toCssColor(const QColor& c) {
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

QJsonObject ChromecastDisplayOutput::buildLayoutMessage(const SlideLayout& layout,
                                                        const QString& layoutName,
                                                        bool disabled,
                                                        QList<FontSpec>& outFonts) {
    outFonts.clear();
    auto trackFont = [&](const QString& family, bool bold, bool italic) {
        const QString trimmed = family.trimmed();
        if (trimmed.isEmpty()) return;
        FontSpec spec{trimmed, bold, italic};
        if (!outFonts.contains(spec)) {
            outFonts.append(spec);
        }
    };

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
    msg[QStringLiteral("canvas")] = canvas;

    QJsonArray widgets;
    if (!disabled) {
        // 1. Main Text widget
        {
            const QString fam = layout.fontFamily.isEmpty() ? QStringLiteral("Bebas Neue") : layout.fontFamily;
            trackFont(fam, layout.isBold, layout.isItalic);

            QJsonObject w;
            w[QStringLiteral("id")] = QStringLiteral("mainText");
            w[QStringLiteral("kind")] = QStringLiteral("mainText");
            w[QStringLiteral("x")] = layout.textBounds.x();
            w[QStringLiteral("y")] = layout.textBounds.y();
            w[QStringLiteral("w")] = layout.textBounds.width();
            w[QStringLiteral("h")] = layout.textBounds.height();
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = layout.fontSize > 0 ? layout.fontSize : 90;
            w[QStringLiteral("fontColor")] = toCssColor(layout.fontColor);
            w[QStringLiteral("bold")] = layout.isBold;
            w[QStringLiteral("italic")] = layout.isItalic;
            w[QStringLiteral("allCaps")] = layout.allCaps;
            w[QStringLiteral("alignment")] = static_cast<int>(layout.alignment);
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
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = layout.nextFontSize > 0 ? layout.nextFontSize : 60;
            w[QStringLiteral("fontColor")] = toCssColor(layout.nextFontColor);
            w[QStringLiteral("bold")] = layout.nextIsBold;
            w[QStringLiteral("italic")] = layout.nextIsItalic;
            w[QStringLiteral("allCaps")] = layout.nextAllCaps;
            w[QStringLiteral("alignment")] = static_cast<int>(layout.nextAlignment);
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
            w[QStringLiteral("fontFamily")] = fam;
            w[QStringLiteral("fontSize")] = t.fontSize > 0 ? t.fontSize : 60;
            w[QStringLiteral("fontColor")] = toCssColor(t.fontColor);
            w[QStringLiteral("bold")] = t.isBold;
            w[QStringLiteral("italic")] = t.isItalic;
            w[QStringLiteral("alignment")] = static_cast<int>(t.alignment);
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
            }
            widgets.append(w);
        }
    }

    msg[QStringLiteral("widgets")] = widgets;
    return msg;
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

void ChromecastDisplayOutput::updateLayout(const SlideLayout& layout, const QString& layoutName, bool disabled) {
    m_currentLayoutName = layoutName;
    m_lastLayoutJson = buildLayoutMessage(layout, layoutName, disabled, m_requiredFonts);

    for (auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            // Always send layout first (<2 KB) for instant render, then stream custom fonts paced
            entry.client->sendStageMessage(m_lastLayoutJson);
            enqueueMissingFonts(entry);
        }
    }
}

void ChromecastDisplayOutput::updateState(const QJsonObject& stateJson) {
    m_lastStateJson = stateJson;

    for (const auto& entry : m_clients) {
        if (entry.client && entry.client->isReady()) {
            entry.client->sendStageMessage(m_lastStateJson);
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

bool ChromecastDisplayOutput::isBuiltinOrGenericFont(const QString& family) {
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

void ChromecastDisplayOutput::syncClientFontsAndPush(CastV2Client* client) {
    if (!client || !client->isReady()) return;

    // 1. Send layout + state FIRST so the TV displays immediately (<50 ms)
    if (!m_lastLayoutJson.isEmpty()) {
        client->sendStageMessage(m_lastLayoutJson);
    }
    if (!m_lastStateJson.isEmpty()) {
        client->sendStageMessage(m_lastStateJson);
    }

    // 2. Queue any missing custom fonts paced at 20 ms/chunk; Chromium repaints automatically when FontFace loads
    for (auto& entry : m_clients) {
        if (entry.client == client) {
            entry.pendingFontChunks.clear();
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

    for (const auto& spec : m_requiredFonts) {
        if (isBuiltinOrGenericFont(spec.family)) {
            continue;
        }

        // Skip fonts already bundled in the Custom Web Receiver
        if (!spec.bold && !spec.italic && bundled.contains(spec.family.trimmed().toLower())) {
            continue;
        }

        const QString fontId = FontFileResolver::makeFontId(spec.family, spec.bold, spec.italic);
        if (uploaded.contains(fontId)) {
            continue;
        }

        const ResolvedFont resolved = resolver.resolveFont(spec.family, spec.bold, spec.italic);
        if (!resolved.valid || resolved.rawBytes.isEmpty()) {
            continue;
        }

        const QStringList chunks = FontFileResolver::chunkFontBase64(resolved.rawBytes);
        const int totalChunks = static_cast<int>(chunks.size());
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
            entry.pendingFontChunks.enqueue(chunkMsg);
        }

        client->markFontUploaded(fontId);
    }

    if (!entry.pendingFontChunks.isEmpty() && m_fontPaceTimer && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void ChromecastDisplayOutput::drainNextFontChunk() {
    bool anyRemaining = false;
    for (auto& entry : m_clients) {
        if (entry.pendingFontChunks.isEmpty()) continue;
        if (!entry.client || !entry.client->isReady()) {
            entry.pendingFontChunks.clear();
            continue;
        }
        const QJsonObject chunk = entry.pendingFontChunks.dequeue();
        entry.client->sendStageMessage(chunk);
        if (!entry.pendingFontChunks.isEmpty()) {
            anyRemaining = true;
        }
    }
    if (!anyRemaining && m_fontPaceTimer) {
        m_fontPaceTimer->stop();
    }
}

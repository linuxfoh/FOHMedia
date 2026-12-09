#include "../inc/CastV2Client.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <algorithm>
#include <iostream>

namespace {
constexpr int kHeartbeatIntervalMs = 5000;
constexpr qint64 kHeartbeatTimeoutMs = 15000;
constexpr int kClockSyncSamplesTarget = 3;
constexpr int kClockSyncRetryIntervalMs = 450;
constexpr int kClockSyncMaxRetries = 20;
constexpr int kPeriodicResyncIntervalMs = 5 * 60 * 1000; // 5 minutes
constexpr int kKeepaliveIntervalMs = 30 * 1000;        // 30 seconds stage-channel keepalive
constexpr int kMaxReconnectBackoffMs = 15000;
} // namespace

CastV2Client::CastV2Client(const QString& host, quint16 port, const QString& appId, QObject* parent)
    : QObject(parent)
    , m_host(host.trimmed())
    , m_port(port == 0 ? 8009 : port)
    , m_appId(appId.trimmed())
    , m_senderId(QStringLiteral("sender-fohmedia-") + QUuid::createUuid().toString(QUuid::Id128).left(8))
{
    m_receiverBundledFonts.insert(QStringLiteral("bebas neue"));

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(kHeartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &CastV2Client::onHeartbeatTick);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &CastV2Client::onReconnectTimeout);

    m_clockSyncRetryTimer = new QTimer(this);
    m_clockSyncRetryTimer->setSingleShot(true);
    connect(m_clockSyncRetryTimer, &QTimer::timeout, this, &CastV2Client::onClockSyncRetryTimeout);

    m_periodicResyncTimer = new QTimer(this);
    m_periodicResyncTimer->setInterval(kPeriodicResyncIntervalMs);
    connect(m_periodicResyncTimer, &QTimer::timeout, this, &CastV2Client::onPeriodicClockResync);

    m_keepaliveTimer = new QTimer(this);
    m_keepaliveTimer->setInterval(kKeepaliveIntervalMs);
    connect(m_keepaliveTimer, &QTimer::timeout, this, &CastV2Client::onKeepaliveTick);
}

CastV2Client::~CastV2Client() {
    disconnectFromDevice(false);
}

QString CastV2Client::stateLabel() const {
    switch (m_state) {
        case State::Disconnected:  return QStringLiteral("Disconnected");
        case State::ConnectingTls: return QStringLiteral("Connecting...");
        case State::LaunchingApp:  return QStringLiteral("Launching Receiver...");
        case State::ConnectingApp: return QStringLiteral("Joining Session...");
        case State::SyncingClock:  return QStringLiteral("Syncing Clock...");
        case State::Ready:
            if (m_lastRttMs >= 0.0) {
                return QStringLiteral("Connected (%1 ms)").arg(qRound(m_lastRttMs));
            }
            return QStringLiteral("Connected");
        case State::Error:
            return m_lastError.isEmpty() ? QStringLiteral("Connection Error") : m_lastError;
    }
    return QStringLiteral("Unknown");
}

void CastV2Client::setState(State newState, const QString& error) {
    const bool changed = (m_state != newState) || (!error.isEmpty() && m_lastError != error);
    m_state = newState;
    if (!error.isEmpty()) {
        m_lastError = error;
    } else if (newState != State::Error) {
        m_lastError.clear();
    }
    if (changed) {
        emit stateChanged(m_state, stateLabel(), m_lastRttMs, m_lastError);
    }
}

void CastV2Client::connectToDevice() {
    if (m_host.isEmpty()) {
        setState(State::Error, QStringLiteral("Empty Chromecast host"));
        return;
    }
    if (m_appId.isEmpty()) {
        setState(State::Error, QStringLiteral("Cast Receiver App ID not configured"));
        return;
    }

    m_active = true;
    m_reconnectTimer->stop();
    cleanupSocket();

    m_launchSent = false;
    m_transportId.clear();
    m_sessionId.clear();
    m_readBuffer.clear();
    m_lastInboundMs = QDateTime::currentMSecsSinceEpoch();

    m_socket = new QSslSocket(this);
    m_socket->setPeerVerifyMode(QSslSocket::VerifyNone);

    connect(m_socket, &QSslSocket::encrypted, this, &CastV2Client::onEncrypted);
    connect(m_socket, &QIODevice::readyRead, this, &CastV2Client::onReadyRead);
    connect(m_socket, &QAbstractSocket::disconnected, this, &CastV2Client::onDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &CastV2Client::onSocketError);
    connect(m_socket, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
            this, &CastV2Client::onSslErrors);

    setState(State::ConnectingTls);
    m_socket->connectToHostEncrypted(m_host, m_port);
}

void CastV2Client::disconnectFromDevice(bool sendStopToReceiver) {
    m_active = false;
    m_reconnectTimer->stop();
    m_heartbeatTimer->stop();
    m_clockSyncRetryTimer->stop();
    m_periodicResyncTimer->stop();
    m_keepaliveTimer->stop();

    if (sendStopToReceiver && m_socket && m_socket->isEncrypted()) {
        if (!m_sessionId.isEmpty()) {
            QJsonObject stopObj;
            stopObj[QStringLiteral("type")] = QStringLiteral("STOP");
            stopObj[QStringLiteral("requestId")] = ++m_requestId;
            stopObj[QStringLiteral("sessionId")] = m_sessionId;
            sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kReceiverNamespace), stopObj);
        }
        if (!m_transportId.isEmpty()) {
            QJsonObject closeObj;
            closeObj[QStringLiteral("type")] = QStringLiteral("CLOSE");
            sendJson(m_transportId, QString::fromLatin1(kConnectionNamespace), closeObj);
        }
        QJsonObject closeRecv;
        closeRecv[QStringLiteral("type")] = QStringLiteral("CLOSE");
        sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kConnectionNamespace), closeRecv);
        m_socket->flush();
    }

    cleanupSocket();
    m_transportId.clear();
    m_sessionId.clear();
    m_uploadedFonts.clear();
    m_lastRttMs = -1.0;
    setState(State::Disconnected);
}

void CastV2Client::cleanupSocket() {
    m_heartbeatTimer->stop();
    m_clockSyncRetryTimer->stop();
    m_periodicResyncTimer->stop();
    m_keepaliveTimer->stop();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_readBuffer.clear();
}

bool CastV2Client::sendStageMessage(const QJsonObject& payload) {
    if (!m_socket || !m_socket->isEncrypted() || m_transportId.isEmpty()) {
        return false;
    }
    sendJson(m_transportId, QString::fromLatin1(kStageNamespace), payload);
    return true;
}

void CastV2Client::sendJson(const QString& destinationId, const QString& namespaceName, const QJsonObject& obj) {
    if (!m_socket || !m_socket->isEncrypted()) {
        return;
    }
    CastMessage msg;
    msg.protocolVersion = CastMessage::ProtocolVersion::CastV2_1_0;
    msg.sourceId = m_senderId;
    msg.destinationId = destinationId;
    msg.namespaceName = namespaceName;
    msg.payloadType = CastMessage::PayloadType::String;
    msg.payloadUtf8 = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));

    const QByteArray framed = CastMessageCodec::framePacket(msg);
    m_socket->write(framed);
}

void CastV2Client::onEncrypted() {
    if (!m_active || !m_socket) return;

    m_reconnectBackoffMs = 2000;
    m_lastInboundMs = QDateTime::currentMSecsSinceEpoch();

    // 1. Virtual connection to receiver-0
    QJsonObject connectObj;
    connectObj[QStringLiteral("type")] = QStringLiteral("CONNECT");
    sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kConnectionNamespace), connectObj);

    // 2. Start 5-second heartbeat loop
    m_heartbeatTimer->start();

    // 3. Query current status first (reuse existing app session if already running)
    setState(State::LaunchingApp);
    QJsonObject statusObj;
    statusObj[QStringLiteral("type")] = QStringLiteral("GET_STATUS");
    statusObj[QStringLiteral("requestId")] = ++m_requestId;
    sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kReceiverNamespace), statusObj);
}

void CastV2Client::onSslErrors(const QList<QSslError>&) {
    if (m_socket) {
        // Chromecasts present device-local self-signed TLS certificates on port 8009.
        m_socket->ignoreSslErrors();
    }
}

void CastV2Client::onReadyRead() {
    if (!m_socket) return;

    m_lastInboundMs = QDateTime::currentMSecsSinceEpoch();
    m_readBuffer.append(m_socket->readAll());

    CastMessage msg;
    QString err;
    while (CastMessageCodec::tryUnframePacket(m_readBuffer, msg, &err)) {
        handleCastMessage(msg);
    }

    if (!err.isEmpty()) {
        std::cerr << "CastV2Client (" << m_host.toStdString() << ") framing error: "
                  << err.toStdString() << std::endl;
        cleanupSocket();
        setState(State::Error, err);
        scheduleReconnect();
    }
}

void CastV2Client::handleCastMessage(const CastMessage& msg) {
    if (msg.payloadType != CastMessage::PayloadType::String) {
        return;
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(msg.payloadUtf8.toUtf8(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (msg.namespaceName == QLatin1String(kHeartbeatNamespace)) {
        if (type == QLatin1String("PING")) {
            QJsonObject pong;
            pong[QStringLiteral("type")] = QStringLiteral("PONG");
            sendJson(msg.sourceId, QString::fromLatin1(kHeartbeatNamespace), pong);
        }
        return;
    }

    if (msg.namespaceName == QLatin1String(kConnectionNamespace)) {
        if (type == QLatin1String("CLOSE") && !m_transportId.isEmpty() && msg.sourceId == m_transportId) {
            // Receiver application closed; clear transport and re-launch if still active
            m_transportId.clear();
            m_sessionId.clear();
            m_uploadedFonts.clear();
            m_launchSent = false;
            m_clockSyncRetryTimer->stop();
            m_periodicResyncTimer->stop();
            m_keepaliveTimer->stop();
            if (m_active) {
                setState(State::LaunchingApp);
                QJsonObject launchObj;
                launchObj[QStringLiteral("type")] = QStringLiteral("LAUNCH");
                launchObj[QStringLiteral("requestId")] = ++m_requestId;
                launchObj[QStringLiteral("appId")] = m_appId;
                m_launchSent = true;
                sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kReceiverNamespace), launchObj);
            }
        }
        return;
    }

    if (msg.namespaceName == QLatin1String(kReceiverNamespace)) {
        if (type == QLatin1String("RECEIVER_STATUS")) {
            handleReceiverStatus(obj);
        } else if (type == QLatin1String("LAUNCH_ERROR")) {
            const QString reason = obj.value(QStringLiteral("reason")).toString(QStringLiteral("LAUNCH_ERROR"));
            setState(State::Error, QStringLiteral("Launch failed: %1").arg(reason));
            cleanupSocket();
            scheduleReconnect();
        }
        return;
    }

    if (msg.namespaceName == QLatin1String(kStageNamespace)) {
        handleStageMessage(obj);
    }
}

void CastV2Client::handleReceiverStatus(const QJsonObject& obj) {
    const QJsonObject status = obj.value(QStringLiteral("status")).toObject();
    const QJsonArray apps = status.value(QStringLiteral("applications")).toArray();

    QString foundTransportId;
    QString foundSessionId;

    for (const QJsonValue& val : apps) {
        const QJsonObject app = val.toObject();
        if (app.value(QStringLiteral("appId")).toString() == m_appId) {
            foundTransportId = app.value(QStringLiteral("transportId")).toString();
            foundSessionId = app.value(QStringLiteral("sessionId")).toString();
            break;
        }
    }

    if (!foundTransportId.isEmpty()) {
        if (foundTransportId != m_transportId) {
            if (foundSessionId != m_sessionId) {
                m_uploadedFonts.clear();
            }
            m_transportId = foundTransportId;
            m_sessionId = foundSessionId;

            setState(State::ConnectingApp);
            QJsonObject connectObj;
            connectObj[QStringLiteral("type")] = QStringLiteral("CONNECT");
            sendJson(m_transportId, QString::fromLatin1(kConnectionNamespace), connectObj);

            startClockSync();
        }
        return;
    }

    // If we previously had an active session and RECEIVER_STATUS reports our app is no longer running
    // (e.g., TV entered Ambient Mode / screensaver), reset transport and immediately re-launch!
    if (!m_transportId.isEmpty() && m_active) {
        m_transportId.clear();
        m_sessionId.clear();
        m_uploadedFonts.clear();
        m_launchSent = false;
        m_clockSyncRetryTimer->stop();
        m_periodicResyncTimer->stop();
        m_keepaliveTimer->stop();
    }

    // Target app is not currently running -> send LAUNCH once
    if (!m_launchSent && m_active) {
        m_launchSent = true;
        setState(State::LaunchingApp);
        QJsonObject launchObj;
        launchObj[QStringLiteral("type")] = QStringLiteral("LAUNCH");
        launchObj[QStringLiteral("requestId")] = ++m_requestId;
        launchObj[QStringLiteral("appId")] = m_appId;
        sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kReceiverNamespace), launchObj);
    }
}

void CastV2Client::startClockSync() {
    m_syncSamplesReceived = 0;
    m_syncRetryAttempts = 0;
    m_syncSampleInFlight = false;
    m_bestRttMs = 1e9;
    m_bestEpochAtPerfZero = 0.0;

    if (m_state != State::Ready) {
        setState(State::SyncingClock);
        // Give the receiver a brief 150ms window to send its `hello` message first
        // (avoiding sending ping #1 before Chromium finishes registering listeners).
        m_clockSyncRetryTimer->start(150);
    } else {
        // Periodic re-sync while already Ready: receiver is guaranteed awake
        sendNextClockSyncPing();
    }
}

void CastV2Client::sendNextClockSyncPing() {
    if (!m_active || m_transportId.isEmpty() || !m_socket || !m_socket->isEncrypted()) {
        return;
    }

    m_syncSampleInFlight = true;
    ++m_syncSeq;
    QJsonObject ping;
    ping[QStringLiteral("type")] = QStringLiteral("time_sync");
    ping[QStringLiteral("seq")] = m_syncSeq;
    ping[QStringLiteral("t0")] = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
    sendStageMessage(ping);

    m_clockSyncRetryTimer->start(kClockSyncRetryIntervalMs);
}

void CastV2Client::onClockSyncRetryTimeout() {
    if (!m_active) return;

    if (!m_syncSampleInFlight) {
        // Initial hello grace timer elapsed without hello -> start pings now
        sendNextClockSyncPing();
        return;
    }

    ++m_syncRetryAttempts;
    if (m_syncRetryAttempts >= kClockSyncMaxRetries) {
        // Fallback: receiver might be an older version or slow to reply; proceed with zero offset if not yet Ready
        m_syncSampleInFlight = false;
        if (m_state != State::Ready) {
            setState(State::Ready);
            m_periodicResyncTimer->start();
            m_keepaliveTimer->start();
            emit readyForContent();
        }
        return;
    }
    sendNextClockSyncPing();
}

void CastV2Client::onPeriodicClockResync() {
    if (m_active && m_state == State::Ready && !m_syncSampleInFlight) {
        startClockSync();
    }
}

void CastV2Client::onKeepaliveTick() {
    if (m_active && m_state == State::Ready && !m_transportId.isEmpty()) {
        QJsonObject ka;
        ka[QStringLiteral("type")] = QStringLiteral("keepalive");
        ka[QStringLiteral("t")] = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
        sendStageMessage(ka);
    }
}

void CastV2Client::handleStageMessage(const QJsonObject& obj) {
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("hello")) {
        const QJsonArray bundled = obj.value(QStringLiteral("bundledFonts")).toArray();
        if (!bundled.isEmpty()) {
            m_receiverBundledFonts.clear();
            for (const QJsonValue& v : bundled) {
                m_receiverBundledFonts.insert(v.toString().trimmed().toLower());
            }
        }
        // Receiver is definitely alive; kick off clock sync immediately if not already in flight
        if (m_state == State::SyncingClock && m_syncSamplesReceived == 0 && !m_syncSampleInFlight) {
            m_clockSyncRetryTimer->stop();
            sendNextClockSyncPing();
        }
        emit stageMessageReceived(obj);
        return;
    }

    if (type == QLatin1String("time_sync_ack")) {
        const int seq = obj.value(QStringLiteral("seq")).toInt(-1);
        if (!m_syncSampleInFlight || seq != m_syncSeq) {
            return;
        }
        m_clockSyncRetryTimer->stop();
        m_syncSampleInFlight = false;

        const double t0 = obj.value(QStringLiteral("t0")).toDouble();
        const double castPerfMs = obj.value(QStringLiteral("castPerfMs")).toDouble();
        const double t2 = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
        const double rttMs = std::max(0.0, t2 - t0);
        const double hostAtCastPerf = t0 + (rttMs * 0.5);
        const double epochAtPerfZero = hostAtCastPerf - castPerfMs;

        if (rttMs < m_bestRttMs) {
            m_bestRttMs = rttMs;
            m_bestEpochAtPerfZero = epochAtPerfZero;
        }

        ++m_syncSamplesReceived;
        if (m_syncSamplesReceived < kClockSyncSamplesTarget) {
            QTimer::singleShot(40, this, [this]() {
                if (m_active && !m_transportId.isEmpty()) {
                    sendNextClockSyncPing();
                }
            });
        } else {
            m_lastRttMs = m_bestRttMs;
            QJsonObject anchor;
            anchor[QStringLiteral("type")] = QStringLiteral("clock_anchor");
            anchor[QStringLiteral("epochAtPerfZero")] = m_bestEpochAtPerfZero;
            anchor[QStringLiteral("rttMs")] = m_bestRttMs;
            sendStageMessage(anchor);

            const bool wasReady = (m_state == State::Ready);
            setState(State::Ready);
            emit stateChanged(m_state, stateLabel(), m_lastRttMs, m_lastError);
            m_periodicResyncTimer->start();
            m_keepaliveTimer->start();
            if (!wasReady) {
                emit readyForContent();
            }
        }
        return;
    }

    emit stageMessageReceived(obj);
}

void CastV2Client::onHeartbeatTick() {
    if (!m_socket || !m_socket->isEncrypted()) return;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs - m_lastInboundMs > kHeartbeatTimeoutMs) {
        std::cerr << "CastV2Client (" << m_host.toStdString() << ") heartbeat timeout; reconnecting..." << std::endl;
        cleanupSocket();
        setState(State::Error, QStringLiteral("Heartbeat timeout"));
        scheduleReconnect();
        return;
    }

    QJsonObject ping;
    ping[QStringLiteral("type")] = QStringLiteral("PING");
    sendJson(QStringLiteral("receiver-0"), QString::fromLatin1(kHeartbeatNamespace), ping);
}

void CastV2Client::onDisconnected() {
    if (!m_active) {
        return;
    }
    cleanupSocket();
    setState(State::Error, QStringLiteral("Disconnected from device"));
    scheduleReconnect();
}

void CastV2Client::onSocketError(QAbstractSocket::SocketError) {
    if (!m_active) return;
    const QString errStr = m_socket ? m_socket->errorString() : QStringLiteral("Socket error");
    cleanupSocket();
    setState(State::Error, errStr);
    scheduleReconnect();
}

void CastV2Client::scheduleReconnect() {
    if (!m_active || !m_reconnectEnabled) return;
    m_reconnectTimer->start(m_reconnectBackoffMs);
    m_reconnectBackoffMs = std::min(m_reconnectBackoffMs * 2, kMaxReconnectBackoffMs);
}

void CastV2Client::onReconnectTimeout() {
    if (m_active) {
        connectToDevice();
    }
}

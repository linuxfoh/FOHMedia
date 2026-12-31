#include "../inc/ControlServer.h"
#include "../inc/ChromecastManager.h"
#include "../inc/DisplayEngine.h"
#include "../inc/MediaViewModel.h"
#include "../inc/ScreenModel.h"
#include "../inc/SettingsManager.h"
#include "../inc/Show.h"
#include "../inc/ShowViewModel.h"
#include "../inc/SlideDeck.h"
#include "../inc/SlideDeckViewModel.h"
#include "../inc/StageProtocol.h"
#include "../inc/TimerManager.h"
#include "../inc/WebStageServer.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QUrlQuery>
#include <QtEndian>
#include "../inc/Library.h"
#include <algorithm>
#include <cstring>

namespace {
constexpr int kWsPingIntervalMs = 20000;
constexpr int kUnauthSocketTimeoutMs = 5000;
constexpr int kMaxControlClients = 32;
constexpr qsizetype kMaxHttpHeaderBytes = 16384;
constexpr qsizetype kMaxHttpBodyBytes = 128 * 1024;
constexpr quint64 kMaxWsPayloadBytes = 256 * 1024;
constexpr qint64 kMaxClientWriteBufferBytes = 1024 * 1024;

QString firstLineOf(const QString& text) {
    const qsizetype nl = text.indexOf(QLatin1Char('\n'));
    return (nl >= 0 ? text.left(nl) : text).trimmed();
}
} // namespace

ControlServer::ControlServer(QObject* parent)
    : QObject(parent)
{
    m_wsPingTimer = new QTimer(this);
    m_wsPingTimer->setInterval(kWsPingIntervalMs);
    connect(m_wsPingTimer, &QTimer::timeout, this, &ControlServer::onWsPingTick);

    m_stopArmTimer = new QTimer(this);
    m_stopArmTimer->setSingleShot(true);
    connect(m_stopArmTimer, &QTimer::timeout, this, &ControlServer::onStopArmTimeout);
}

ControlServer::~ControlServer() {
    stop();
}

void ControlServer::setDisplayEngine(DisplayEngine* engine) {
    m_displayEngine = engine;
    if (!m_displayEngine) return;

    connect(m_displayEngine, &DisplayEngine::isRunningChanged, this, [this]() {
        if (!m_displayEngine->isRunning()) {
            disarmStop(false);
        }
        scheduleBroadcast(DirtyPresentation | DirtyDisplays);
    });
    connect(m_displayEngine, &DisplayEngine::currentSlideChanged, this, [this]() {
        scheduleBroadcast(DirtySlide);
    });
    connect(m_displayEngine, &DisplayEngine::deckChanged, this, [this]() {
        scheduleBroadcast(DirtyShow | DirtySlide);
    });
    connect(m_displayEngine, &DisplayEngine::globalBackgroundMediaChanged, this, [this]() {
        scheduleBroadcast(DirtyShow);
    });
    connect(m_displayEngine, &DisplayEngine::globalBackgroundFitModeChanged, this, [this]() {
        scheduleBroadcast(DirtyShow);
    });
    connect(m_displayEngine, &DisplayEngine::screenControlsRevisionChanged, this, [this]() {
        scheduleBroadcast(DirtyDisplays);
    });
    connect(m_displayEngine, &DisplayEngine::transitionTypeChanged, this, [this]() {
        scheduleBroadcast(DirtyTransition);
    });
    connect(m_displayEngine, &DisplayEngine::transitionDurationMsChanged, this, [this]() {
        scheduleBroadcast(DirtyTransition);
    });
}

void ControlServer::setShowViewModel(ShowViewModel* showModel) {
    m_showModel = showModel;
    if (!m_showModel) return;

    auto pushShow = [this]() {
        scheduleBroadcast(DirtyShow);
    };
    connect(m_showModel, &ShowViewModel::activeIndexChanged, this, pushShow);
    connect(m_showModel, &ShowViewModel::showsChanged, this, pushShow);
    connect(m_showModel, &ShowViewModel::loadedShowsChanged, this, pushShow);
    connect(m_showModel, &ShowViewModel::showNameChanged, this, pushShow);
    connect(m_showModel, &ShowViewModel::showProgressTextChanged, this, pushShow);
}

void ControlServer::setSlideDeckViewModel(SlideDeckViewModel* deckModel) {
    m_deckModel = deckModel;
    if (!m_deckModel) return;

    auto pushShowAndSlide = [this]() {
        scheduleBroadcast(DirtyShow | DirtySlide);
    };
    connect(m_deckModel, &SlideDeckViewModel::deckChanged, this, pushShowAndSlide);
    connect(m_deckModel, &SlideDeckViewModel::slidesRebuilt, this, pushShowAndSlide);
    connect(m_deckModel, &SlideDeckViewModel::slidesUpdated, this, [this]() {
        scheduleBroadcast(DirtySlide);
    });
}

void ControlServer::setTimerManager(TimerManager* timerManager) {
    m_timerManager = timerManager;
    if (!m_timerManager) return;

    auto pushTimers = [this]() {
        scheduleBroadcast(DirtyTimers);
    };
    connect(m_timerManager, &TimerManager::timerStateChanged, this, pushTimers);
    connect(m_timerManager, &TimerManager::timersChanged, this, pushTimers);
}

void ControlServer::setScreenModel(ScreenModel* screenModel) {
    m_screenModel = screenModel;
    if (!m_screenModel) return;

    connect(m_screenModel, &ScreenModel::screensChanged, this, [this]() {
        scheduleBroadcast(DirtyDisplays);
    });
}

void ControlServer::setSettingsManager(SettingsManager* settingsManager) {
    m_settingsManager = settingsManager;
    if (!m_settingsManager) return;

    connect(m_settingsManager, &SettingsManager::lyricsColorChanged, this, [this]() {
        scheduleBroadcast(DirtyShow | DirtySlide);
    });
}

void ControlServer::setWebStageServer(WebStageServer* webServer) {
    m_webStageServer = webServer;
    if (!m_webStageServer) return;

    connect(m_webStageServer, &WebStageServer::clientsChanged, this, [this]() {
        scheduleBroadcast(DirtyDisplays);
    });
}

void ControlServer::setChromecastManager(ChromecastManager* castManager) {
    m_chromecastManager = castManager;
}

void ControlServer::setMediaModels(MediaViewModel* imageModel, MediaViewModel* videoModel) {
    m_imageMediaModel = imageModel;
    m_videoMediaModel = videoModel;
    auto wireModel = [this](MediaViewModel* model) {
        if (!model) return;
        auto pushMedia = [this]() {
            scheduleBroadcast(DirtyMedia);
        };
        connect(model, &QAbstractItemModel::modelReset, this, pushMedia);
        connect(model, &QAbstractItemModel::rowsInserted, this, pushMedia);
        connect(model, &QAbstractItemModel::rowsRemoved, this, pushMedia);
    };
    wireModel(m_imageMediaModel);
    wireModel(m_videoMediaModel);
}

QString ControlServer::bindAddress() const {
    if (!m_lanAccess) {
        return QStringLiteral("127.0.0.1");
    }
    if (m_webStageServer) {
        return m_webStageServer->primaryLanIp();
    }
    return QStringLiteral("0.0.0.0");
}

int ControlServer::connectedClientCount() const {
    int count = 0;
    for (const ClientConn* c : m_clients) {
        if (c && c->isWebSocket && c->authenticated) {
            count++;
        }
    }
    return count;
}

void ControlServer::copyAuthTokenToClipboard() const {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(m_authToken);
    }
}

bool ControlServer::start(int port, bool lanAccess, const QString& authToken) {
    const int targetPort = (port == 0) ? 0 : qBound(1024, port, 65535);
    if (m_server && m_server->isListening() &&
        m_lanAccess == lanAccess &&
        (targetPort != 0 && static_cast<int>(m_server->serverPort()) == targetPort)) {
        setAuthToken(authToken);
        return true;
    }

    m_authToken = authToken.trimmed();
    stop();

    m_port = targetPort;
    m_lanAccess = lanAccess;
    m_lastError.clear();

    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &ControlServer::onNewConnection);

    const QHostAddress bindAddr = m_lanAccess ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost;
    if (!m_server->listen(bindAddr, static_cast<quint16>(targetPort))) {
        m_lastError = m_server->errorString();
        m_server->deleteLater();
        m_server = nullptr;
        emit serverStateChanged();
        return false;
    }

    m_port = static_cast<int>(m_server->serverPort());
    emit serverStateChanged();
    return true;
}

void ControlServer::stop() {
    m_wsPingTimer->stop();
    m_pendingBroadcastFlags = DirtyNone;
    m_broadcastFlushScheduled = false;
    disarmStop(false);

    const bool hadClients = !m_clients.isEmpty();
    const auto clientsCopy = m_clients;
    m_clients.clear();
    for (ClientConn* conn : clientsCopy) {
        if (conn->authTimeoutTimer) {
            conn->authTimeoutTimer->stop();
            conn->authTimeoutTimer->deleteLater();
        }
        if (conn->socket) {
            conn->socket->disconnect(this);
            conn->socket->abort();
            conn->socket->deleteLater();
        }
        delete conn;
    }

    const bool wasListening = isListening();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }

    if (hadClients) {
        emit clientsChanged();
    }
    if (wasListening) {
        emit serverStateChanged();
    }
}

void ControlServer::setAuthToken(const QString& authToken) {
    const QString trimmed = authToken.trimmed();
    if (m_authToken == trimmed) {
        return;
    }
    m_authToken = trimmed;
    // Evict existing sessions whenever a non-empty token is set or rotated so previously
    // open/unauthenticated connections cannot retain control without presenting the new token.
    if (!m_authToken.isEmpty() && !m_clients.isEmpty()) {
        const auto clientsCopy = m_clients;
        bool revokedAnyAuth = false;
        for (ClientConn* conn : clientsCopy) {
            if (!conn || !conn->socket) continue;
            if (conn->isWebSocket) {
                if (conn->authenticated) {
                    conn->authenticated = false;
                    revokedAnyAuth = true;
                }
                sendWebSocketClose(conn, 4001, "Auth token updated");
            } else {
                conn->socket->disconnectFromHost();
            }
        }
        if (revokedAnyAuth) {
            emit clientsChanged();
        }
    }
}

bool ControlServer::constantTimeEquals(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

bool ControlServer::verifyToken(const QString& provided) const {
    if (m_authToken.isEmpty()) {
        return true;
    }
    // Compare 32-byte SHA-256 digests in constant time so neither content nor token length leaks
    const QByteArray d1 = QCryptographicHash::hash(provided.trimmed().toUtf8(), QCryptographicHash::Sha256);
    const QByteArray d2 = QCryptographicHash::hash(m_authToken.toUtf8(), QCryptographicHash::Sha256);
    return constantTimeEquals(d1, d2);
}

bool ControlServer::isAllowedOrigin(const QByteArray& originHeader, bool hasValidNonEmptyToken) const {
    const QByteArray trimmed = originHeader.trimmed();
    if (trimmed.isEmpty()) {
        // Native non-browser clients (Bitfocus Companion Node.js, CLI scripts, C++ sockets) do not send Origin
        return true;
    }
    if (hasValidNonEmptyToken) {
        return true;
    }
    // When no Auth Token is configured, block cross-origin browser requests (CSRF / WS hijacking protection)
    const QUrl originUrl(QString::fromUtf8(trimmed));
    if (!originUrl.isValid()) return false;
    const QString scheme = originUrl.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")) return false;
    const QString host = originUrl.host().toLower();
    const bool isLoopbackHost = (host == QLatin1String("127.0.0.1") ||
                                 host == QLatin1String("localhost") ||
                                 host == QLatin1String("::1"));
    return isLoopbackHost && originUrl.port() == port();
}

void ControlServer::onNewConnection() {
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* sock = m_server->nextPendingConnection();
        if (!sock) continue;
        if (m_clients.size() >= kMaxControlClients) {
            sock->abort();
            sock->deleteLater();
            continue;
        }
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        auto* conn = new ClientConn();
        conn->socket = sock;
        conn->authTimeoutTimer = new QTimer(this);
        conn->authTimeoutTimer->setSingleShot(true);
        conn->authTimeoutTimer->setInterval(kUnauthSocketTimeoutMs);
        connect(conn->authTimeoutTimer, &QTimer::timeout, this, [this, conn]() {
            if (!m_clients.contains(conn) || !conn->socket) return;
            if (!conn->isWebSocket || !conn->authenticated) {
                if (conn->isWebSocket) {
                    sendWebSocketClose(conn, 4001, "Authentication timeout");
                } else {
                    conn->socket->disconnectFromHost();
                }
            }
        });
        conn->authTimeoutTimer->start();
        m_clients.append(conn);

        connect(sock, &QTcpSocket::readyRead, this, [this, conn]() {
            handleClientReadyRead(conn);
        });
        connect(sock, &QTcpSocket::disconnected, this, [this, conn]() {
            handleClientDisconnected(conn);
        });
    }
}

void ControlServer::handleClientDisconnected(ClientConn* conn) {
    const bool wasAuthWs = conn && conn->isWebSocket && conn->authenticated;
    m_clients.removeOne(conn);
    if (conn) {
        if (conn->authTimeoutTimer) {
            conn->authTimeoutTimer->stop();
            conn->authTimeoutTimer->deleteLater();
        }
        if (conn->socket) {
            conn->socket->deleteLater();
        }
        delete conn;
    }
    if (m_clients.isEmpty()) {
        m_wsPingTimer->stop();
    }
    if (wasAuthWs) {
        emit clientsChanged();
    }
}

void ControlServer::handleClientReadyRead(ClientConn* conn) {
    if (!conn || !conn->socket) return;
    conn->rxBuffer.append(conn->socket->readAll());

    if (!conn->isWebSocket) {
        const qsizetype headerEnd = conn->rxBuffer.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (conn->rxBuffer.size() > kMaxHttpHeaderBytes) {
                conn->socket->disconnectFromHost();
            }
            return;
        }

        const QByteArray headerBlock = conn->rxBuffer.left(headerEnd);
        qsizetype contentLength = 0;
        const QList<QByteArray> lines = headerBlock.split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const qsizetype colon = lines[i].indexOf(':');
            if (colon > 0) {
                const QByteArray key = lines[i].left(colon).trimmed().toLower();
                if (key == "content-length") {
                    contentLength = lines[i].mid(colon + 1).trimmed().toLongLong();
                    break;
                }
            }
        }
        if (contentLength < 0 || contentLength > kMaxHttpBodyBytes) {
            sendHttpJson(conn->socket, 413, "Payload Too Large",
                         {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("Payload too large")}});
            return;
        }

        const qsizetype bodyStart = headerEnd + 4;
        if (conn->rxBuffer.size() < bodyStart + contentLength) {
            return; // Wait for full HTTP body
        }

        const QByteArray body = conn->rxBuffer.mid(bodyStart, contentLength);
        conn->rxBuffer.remove(0, bodyStart + contentLength);
        handleHttpRequest(conn, headerBlock, body);
        return;
    }

    handleWebSocketFrames(conn);
}

void ControlServer::handleHttpRequest(ClientConn* conn, const QByteArray& headerBlock, const QByteArray& body) {
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        conn->socket->disconnectFromHost();
        return;
    }

    const QList<QByteArray> reqParts = lines.first().trimmed().split(' ');
    if (reqParts.size() < 2) {
        conn->socket->disconnectFromHost();
        return;
    }

    const QByteArray method = reqParts[0].toUpper();
    const QByteArray rawTarget = reqParts[1];

    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines[i].indexOf(':');
        if (colon > 0) {
            headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
        }
    }

    const QUrl url = QUrl::fromEncoded("http://localhost" + rawTarget);
    const QString path = url.path();
    const QUrlQuery query(url);

    // Extract optional auth token from Authorization: Bearer <tok>, X-Auth-Token, or ?token=...
    QString providedToken;
    const QByteArray authHdr = headers.value("authorization");
    if (authHdr.toLower().startsWith("bearer ")) {
        providedToken = QString::fromUtf8(authHdr.mid(7).trimmed());
    } else if (headers.contains("x-auth-token")) {
        providedToken = QString::fromUtf8(headers.value("x-auth-token").trimmed());
    } else if (query.hasQueryItem(QStringLiteral("token"))) {
        providedToken = query.queryItemValue(QStringLiteral("token"));
    }

    const QByteArray originHdr = headers.value("origin").trimmed();
    const bool hasValidExplicitToken = !m_authToken.isEmpty() && !providedToken.isEmpty() && verifyToken(providedToken);
    if (!isAllowedOrigin(originHdr, hasValidExplicitToken)) {
        sendHttpJson(conn->socket, 403, "Forbidden", {
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Cross-origin browser requests are blocked without an auth token")}
        });
        return;
    }
    const QByteArray echoedOrigin = originHdr;

    // 1. WebSocket Upgrade on /ws or /
    const bool isWsUpgrade = headers.value("upgrade").toLower() == "websocket" &&
                             headers.contains("sec-websocket-key") &&
                             (path == QLatin1String("/ws") || path == QLatin1String("/"));
    if (isWsUpgrade) {
        const QByteArray acceptKey = WebStageServer::computeWebSocketAcceptKey(headers.value("sec-websocket-key"));
        QByteArray resp;
        resp.reserve(256);
        resp.append("HTTP/1.1 101 Switching Protocols\r\n");
        resp.append("Upgrade: websocket\r\n");
        resp.append("Connection: Upgrade\r\n");
        resp.append("Sec-WebSocket-Accept: ");
        resp.append(acceptKey);
        resp.append("\r\n\r\n");
        conn->socket->write(resp);
        conn->isWebSocket = true;

        if (!m_wsPingTimer->isActive()) {
            m_wsPingTimer->start();
        }

        if (m_authToken.isEmpty() || verifyToken(providedToken)) {
            conn->authenticated = true;
            if (conn->authTimeoutTimer) conn->authTimeoutTimer->stop();
            emit clientsChanged();
            sendWebSocketJson(conn, {
                {QStringLiteral("type"), QStringLiteral("hello")},
                {QStringLiteral("protocolVersion"), 1},
                {QStringLiteral("app"), QStringLiteral("FOHMedia")},
                {QStringLiteral("authenticated"), true}
            });
            sendWebSocketJson(conn, {
                {QStringLiteral("type"), QStringLiteral("event")},
                {QStringLiteral("event"), QStringLiteral("state.full")},
                {QStringLiteral("data"), buildFullStateJson()}
            });
        } else if (!providedToken.isEmpty()) {
            // Token was supplied on upgrade and was wrong
            sendWebSocketJson(conn, {
                {QStringLiteral("type"), QStringLiteral("auth_result")},
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Invalid authentication token")}
            });
            sendWebSocketClose(conn, 4001, "Invalid token");
            return;
        } else {
            // Allow interactive {"type":"auth","token":"..."} handshake as first message
            sendWebSocketJson(conn, {
                {QStringLiteral("type"), QStringLiteral("auth_required")},
                {QStringLiteral("protocolVersion"), 1},
                {QStringLiteral("app"), QStringLiteral("FOHMedia")}
            });
        }

        if (!conn->rxBuffer.isEmpty()) {
            handleWebSocketFrames(conn);
        }
        return;
    }

    // 2. CORS preflight (only reached when Origin passed isAllowedOrigin)
    if (method == "OPTIONS") {
        sendHttpOptions(conn->socket, echoedOrigin);
        return;
    }

    // 3. HTTP REST Auth check
    if (!verifyToken(providedToken)) {
        sendHttpJson(conn->socket, 401, "Unauthorized", {
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Unauthorized: valid auth token required")}
        }, echoedOrigin);
        return;
    }

    // 4. GET /api/v1/status
    if (method == "GET" && (path == QLatin1String("/api/v1/status") || path == QLatin1String("/status"))) {
        sendHttpJson(conn->socket, 200, "OK", {
            {QStringLiteral("ok"), true},
            {QStringLiteral("data"), buildFullStateJson()}
        }, echoedOrigin);
        return;
    }

    // 5. POST /api/v1/command
    if (method == "POST" && (path == QLatin1String("/api/v1/command") || path == QLatin1String("/command"))) {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            sendHttpJson(conn->socket, 400, "Bad Request", {
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Invalid JSON body")}
            }, echoedOrigin);
            return;
        }
        const QJsonObject reqObj = doc.object();
        const QString cmd = reqObj.value(QStringLiteral("cmd")).toString();
        const QJsonObject params = reqObj.value(QStringLiteral("params")).toObject();
        bool ok = false;
        const QJsonObject result = executeCommand(cmd, params, &ok);
        sendHttpJson(conn->socket, ok ? 200 : 400, ok ? "OK" : "Bad Request", result, echoedOrigin);
        return;
    }

    sendHttpJson(conn->socket, 404, "Not Found", {
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("Not Found")}
    }, echoedOrigin);
}

void ControlServer::handleWebSocketFrames(ClientConn* conn) {
    while (conn && conn->socket && conn->rxBuffer.size() >= 2) {
        const auto* data = reinterpret_cast<const uchar*>(conn->rxBuffer.constData());
        const bool fin = (data[0] & 0x80) != 0;
        const quint8 opcode = data[0] & 0x0F;
        const bool masked = (data[1] & 0x80) != 0;
        quint64 payloadLen = data[1] & 0x7F;
        qsizetype headerLen = 2;

        if (payloadLen == 126) {
            if (conn->rxBuffer.size() < 4) return;
            payloadLen = qFromBigEndian<quint16>(data + 2);
            headerLen = 4;
        } else if (payloadLen == 127) {
            if (conn->rxBuffer.size() < 10) return;
            payloadLen = qFromBigEndian<quint64>(data + 2);
            headerLen = 10;
        }

        if (payloadLen > kMaxWsPayloadBytes) {
            sendWebSocketClose(conn, 1009, "Message too big");
            return;
        }

        const qsizetype maskLen = masked ? 4 : 0;
        const qsizetype totalLen = headerLen + maskLen + static_cast<qsizetype>(payloadLen);
        if (conn->rxBuffer.size() < totalLen) {
            return;
        }

        uchar maskKey[4] = {0, 0, 0, 0};
        if (masked) {
            std::memcpy(maskKey, data + headerLen, 4);
        }

        QByteArray payload = conn->rxBuffer.mid(headerLen + maskLen, static_cast<qsizetype>(payloadLen));
        if (masked) {
            for (qsizetype i = 0; i < payload.size(); ++i) {
                payload[i] = static_cast<char>(static_cast<uchar>(payload[i]) ^ maskKey[i & 3]);
            }
        }
        conn->rxBuffer.remove(0, totalLen);

        if (opcode == 0x08) { // Close
            conn->socket->write(WebStageServer::encodeWebSocketFrame(0x08, QByteArray()));
            conn->socket->flush();
            conn->socket->disconnectFromHost();
            return;
        }
        if (opcode == 0x09) { // Ping -> Pong
            conn->socket->write(WebStageServer::encodeWebSocketFrame(0x0A, payload));
            continue;
        }
        if (opcode == 0x0A) { // Pong
            continue;
        }

        if (opcode == 0x01 || opcode == 0x02) {
            conn->fragOpcode = opcode;
            conn->fragBuffer = payload;
        } else if (opcode == 0x00) {
            if (conn->fragOpcode == 0) {
                sendWebSocketClose(conn, 1002, "Unexpected continuation frame");
                return;
            }
            conn->fragBuffer.append(payload);
            if (static_cast<quint64>(conn->fragBuffer.size()) > kMaxWsPayloadBytes) {
                conn->fragBuffer.clear();
                conn->fragOpcode = 0;
                sendWebSocketClose(conn, 1009, "Message too big");
                return;
            }
        } else {
            continue;
        }

        if (fin) {
            const quint8 completedOpcode = conn->fragOpcode;
            QByteArray completedPayload;
            completedPayload.swap(conn->fragBuffer);
            conn->fragOpcode = 0;
            if (completedOpcode == 0x01) {
                QJsonParseError err;
                const QJsonDocument doc = QJsonDocument::fromJson(completedPayload, &err);
                if (err.error == QJsonParseError::NoError && doc.isObject()) {
                    handleWebSocketMessage(conn, doc.object());
                } else {
                    sendWebSocketJson(conn, {
                        {QStringLiteral("type"), QStringLiteral("response")},
                        {QStringLiteral("ok"), false},
                        {QStringLiteral("error"), QStringLiteral("Invalid JSON message")}
                    });
                }
                if (!m_clients.contains(conn)) {
                    return;
                }
            }
        }
    }
}

void ControlServer::handleWebSocketMessage(ClientConn* conn, const QJsonObject& obj) {
    const QString msgType = obj.value(QStringLiteral("type")).toString();

    if (!conn->authenticated) {
        if (msgType == QLatin1String("auth")) {
            const QString token = obj.value(QStringLiteral("token")).toString();
            if (verifyToken(token)) {
                conn->authenticated = true;
                if (conn->authTimeoutTimer) conn->authTimeoutTimer->stop();
                emit clientsChanged();
                sendWebSocketJson(conn, {
                    {QStringLiteral("type"), QStringLiteral("auth_result")},
                    {QStringLiteral("ok"), true}
                });
                sendWebSocketJson(conn, {
                    {QStringLiteral("type"), QStringLiteral("event")},
                    {QStringLiteral("event"), QStringLiteral("state.full")},
                    {QStringLiteral("data"), buildFullStateJson()}
                });
            } else {
                sendWebSocketJson(conn, {
                    {QStringLiteral("type"), QStringLiteral("auth_result")},
                    {QStringLiteral("ok"), false},
                    {QStringLiteral("error"), QStringLiteral("Invalid authentication token")}
                });
                sendWebSocketClose(conn, 4001, "Invalid token");
            }
        } else {
            sendWebSocketJson(conn, {
                {QStringLiteral("type"), QStringLiteral("response")},
                {QStringLiteral("id"), obj.value(QStringLiteral("id"))},
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Authentication required")}
            });
        }
        return;
    }

    if (msgType == QLatin1String("ping")) {
        sendWebSocketJson(conn, {
            {QStringLiteral("type"), QStringLiteral("pong")},
            {QStringLiteral("ts"), static_cast<double>(QDateTime::currentMSecsSinceEpoch())}
        });
        return;
    }

    const QString cmd = obj.value(QStringLiteral("cmd")).toString();
    const QJsonObject params = obj.value(QStringLiteral("params")).toObject();
    const QJsonValue reqId = obj.value(QStringLiteral("id"));

    bool ok = false;
    QJsonObject result = executeCommand(cmd, params, &ok);
    result[QStringLiteral("type")] = QStringLiteral("response");
    if (!reqId.isUndefined() && !reqId.isNull()) {
        result[QStringLiteral("id")] = reqId;
    }
    sendWebSocketJson(conn, result);
}

void ControlServer::sendHttpJson(QTcpSocket* sock,
                                 int statusCode,
                                 const QByteArray& statusText,
                                 const QJsonObject& obj,
                                 const QByteArray& allowedOrigin) {
    if (!sock) return;
    const QByteArray body = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QByteArray resp;
    resp.reserve(256 + body.size());
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(statusText);
    resp.append("\r\nContent-Type: application/json; charset=utf-8\r\n");
    resp.append("Content-Length: ");
    resp.append(QByteArray::number(body.size()));
    resp.append("\r\n");
    if (!allowedOrigin.isEmpty()) {
        resp.append("Access-Control-Allow-Origin: ");
        resp.append(allowedOrigin);
        resp.append("\r\nVary: Origin\r\n");
    }
    resp.append("Cache-Control: no-store\r\nConnection: close\r\n\r\n");
    resp.append(body);
    sock->write(resp);
    sock->disconnectFromHost();
}

void ControlServer::sendHttpOptions(QTcpSocket* sock, const QByteArray& allowedOrigin) {
    if (!sock) return;
    QByteArray resp;
    resp.reserve(256);
    resp.append("HTTP/1.1 204 No Content\r\n");
    if (!allowedOrigin.isEmpty()) {
        resp.append("Access-Control-Allow-Origin: ");
        resp.append(allowedOrigin);
        resp.append("\r\nVary: Origin\r\n");
    }
    resp.append("Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                "Access-Control-Allow-Headers: Content-Type, Authorization, X-Auth-Token\r\n"
                "Content-Length: 0\r\nConnection: close\r\n\r\n");
    sock->write(resp);
    sock->disconnectFromHost();
}

void ControlServer::sendWebSocketJson(ClientConn* conn, const QJsonObject& obj) {
    if (!conn || !conn->socket || !conn->isWebSocket) return;
    if (conn->socket->state() != QAbstractSocket::ConnectedState) return;
    if (conn->socket->bytesToWrite() > kMaxClientWriteBufferBytes) return;
    const QByteArray json = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    conn->socket->write(WebStageServer::encodeWebSocketFrame(0x01, json));
}

void ControlServer::sendWebSocketClose(ClientConn* conn, quint16 code, const QByteArray& reason) {
    if (!conn || !conn->socket) return;
    QByteArray payload;
    payload.resize(2);
    qToBigEndian<quint16>(code, reinterpret_cast<uchar*>(payload.data()));
    payload.append(reason);
    conn->socket->write(WebStageServer::encodeWebSocketFrame(0x08, payload));
    conn->socket->flush();
    conn->socket->disconnectFromHost();
}

bool ControlServer::hasAuthenticatedWsClients() const {
    if (!isListening() || m_clients.isEmpty()) return false;
    for (const ClientConn* conn : std::as_const(m_clients)) {
        if (conn && conn->isWebSocket && conn->authenticated &&
            conn->socket && conn->socket->state() == QAbstractSocket::ConnectedState) {
            return true;
        }
    }
    return false;
}

void ControlServer::scheduleBroadcast(quint32 flags) {
    if (flags == DirtyNone || !hasAuthenticatedWsClients()) {
        return;
    }
    m_pendingBroadcastFlags |= flags;
    if (!m_broadcastFlushScheduled) {
        m_broadcastFlushScheduled = true;
        QMetaObject::invokeMethod(this, &ControlServer::flushPendingBroadcasts, Qt::QueuedConnection);
    }
}

void ControlServer::flushPendingBroadcasts() {
    m_broadcastFlushScheduled = false;
    const quint32 flags = m_pendingBroadcastFlags;
    m_pendingBroadcastFlags = DirtyNone;
    if (flags == DirtyNone || !hasAuthenticatedWsClients()) {
        return;
    }
    if (flags & DirtyPresentation) broadcastEvent(QStringLiteral("state.presentation"), buildPresentationStateJson());
    if (flags & DirtyShow)         broadcastEvent(QStringLiteral("state.show"), buildShowStateJson());
    if (flags & DirtySlide)        broadcastEvent(QStringLiteral("state.slide"), buildSlideStateJson());
    if (flags & DirtyDisplays)     broadcastEvent(QStringLiteral("state.displays"), buildDisplaysStateJson());
    if (flags & DirtyTimers)       broadcastEvent(QStringLiteral("state.timers"), buildTimersStateJson());
    if (flags & DirtyTransition)   broadcastEvent(QStringLiteral("state.transition"), buildTransitionStateJson());
    if (flags & DirtyMedia)        broadcastEvent(QStringLiteral("state.media"), buildMediaStateJson());
}

void ControlServer::broadcastEvent(const QString& eventName, const QJsonObject& data) {
    if (!hasAuthenticatedWsClients()) return;
    QJsonObject envelope;
    envelope[QStringLiteral("type")] = QStringLiteral("event");
    envelope[QStringLiteral("event")] = eventName;
    envelope[QStringLiteral("data")] = data;
    const QByteArray frame = WebStageServer::encodeWebSocketFrame(
        0x01, QJsonDocument(envelope).toJson(QJsonDocument::Compact));

    for (ClientConn* conn : std::as_const(m_clients)) {
        if (!conn || !conn->socket || !conn->isWebSocket || !conn->authenticated) continue;
        if (conn->socket->state() != QAbstractSocket::ConnectedState) continue;
        if (conn->socket->bytesToWrite() > kMaxClientWriteBufferBytes) continue;
        conn->socket->write(frame);
    }
}

void ControlServer::onWsPingTick() {
    const QByteArray pingFrame = WebStageServer::encodeWebSocketFrame(0x09, QByteArrayLiteral("foh"));
    for (ClientConn* conn : std::as_const(m_clients)) {
        if (conn && conn->socket && conn->isWebSocket && conn->authenticated &&
            conn->socket->state() == QAbstractSocket::ConnectedState) {
            conn->socket->write(pingFrame);
        }
    }
}

void ControlServer::onStopArmTimeout() {
    disarmStop(true);
}

void ControlServer::disarmStop(bool broadcast) {
    if (!m_stopArmed) return;
    m_stopArmed = false;
    m_stopArmedExpiresAt = 0;
    m_stopArmTimer->stop();
    if (broadcast && hasAuthenticatedWsClients()) {
        broadcastEvent(QStringLiteral("state.presentation"), buildPresentationStateJson());
    }
}

// ─── State Builders ─────────────────────────────────────────────────────────

QJsonObject ControlServer::buildPresentationStateJson() const {
    QJsonObject obj;
    obj[QStringLiteral("isRunning")] = m_displayEngine ? m_displayEngine->isRunning() : false;
    obj[QStringLiteral("stopArmed")] = m_stopArmed;
    obj[QStringLiteral("stopArmedExpiresAt")] = static_cast<double>(m_stopArmedExpiresAt);
    return obj;
}

QJsonObject ControlServer::buildSlideStateJson() const {
    QJsonObject obj;
    const int slideNum = m_displayEngine ? m_displayEngine->currentSlideNumber() : 0;
    const int totalSlides = m_displayEngine ? m_displayEngine->totalSlideCount() : 0;
    const QString slideText = m_displayEngine ? m_displayEngine->currentSlideText() : QString();
    const QString nextText = m_displayEngine ? m_displayEngine->currentNextSlideText() : QString();
    const QString sectionName = m_displayEngine ? m_displayEngine->currentComponentGroupName() : QString();
    const QString nextSectionName = m_displayEngine ? m_displayEngine->nextComponentGroupName() : QString();
    const QString fgImg = m_displayEngine ? m_displayEngine->currentForegroundImage() : QString();

    QColor secColor(QStringLiteral("#2d2d2d"));
    if (m_componentColorResolver && !sectionName.isEmpty()) {
        secColor = m_componentColorResolver(sectionName, secColor);
    }

    obj[QStringLiteral("slideIndex")] = (totalSlides > 0) ? slideNum : 0;
    obj[QStringLiteral("slideCount")] = totalSlides;
    obj[QStringLiteral("slideText")] = slideText;
    obj[QStringLiteral("slideFirstLine")] = firstLineOf(slideText);
    obj[QStringLiteral("nextSlideText")] = nextText;
    obj[QStringLiteral("nextSlideFirstLine")] = firstLineOf(nextText);
    obj[QStringLiteral("sectionName")] = sectionName;
    obj[QStringLiteral("nextSectionName")] = nextSectionName;
    obj[QStringLiteral("sectionColor")] = secColor.name(QColor::HexRgb);
    obj[QStringLiteral("groupSlideIndex")] = m_displayEngine ? m_displayEngine->currentGroupSlideIndex() : 0;
    obj[QStringLiteral("groupSlideCount")] = m_displayEngine ? m_displayEngine->totalGroupSlideCount() : 0;
    obj[QStringLiteral("hasForegroundImage")] = !fgImg.isEmpty();
    obj[QStringLiteral("isFirstSlide")] = (totalSlides == 0 || slideNum <= 1);
    obj[QStringLiteral("isLastSlide")] = (totalSlides == 0 || slideNum >= totalSlides);
    return obj;
}

QJsonObject ControlServer::buildShowStateJson() const {
    QJsonObject obj;
    const int deckCount = m_showModel ? m_showModel->rowCount() : 0;
    const int activeIdx = m_showModel ? m_showModel->activeIndex() : -1;
    SlideDeck* activeDeck = m_showModel ? m_showModel->activeDeck() : nullptr;
    Show* activeShowPtr = m_showModel ? m_showModel->activeShow() : nullptr;

    const QList<QObject*> showsObjs = m_showModel ? m_showModel->showsList() : QList<QObject*>{};
    int activeShowIdx = -1;
    QJsonArray loadedShowsArr;
    for (int i = 0; i < showsObjs.size(); ++i) {
        auto* s = qobject_cast<Show*>(showsObjs[i]);
        if (!s) continue;
        const bool isAct = (s == activeShowPtr);
        if (isAct) activeShowIdx = i;
        QJsonObject so;
        so[QStringLiteral("index")] = i + 1;
        so[QStringLiteral("name")] = s->name();
        so[QStringLiteral("deckCount")] = s->deckCount();
        so[QStringLiteral("isActive")] = isAct;
        loadedShowsArr.append(so);
    }

    QJsonArray availShowsArr;
    if (m_showModel) {
        const QVariantList avail = m_showModel->getAvailableShows();
        for (const QVariant& v : avail) {
            const QVariantMap m = v.toMap();
            QJsonObject ao;
            ao[QStringLiteral("title")] = m.value(QStringLiteral("title")).toString();
            ao[QStringLiteral("path")] = m.value(QStringLiteral("path")).toString();
            availShowsArr.append(ao);
        }
    }

    obj[QStringLiteral("showName")] = m_showModel ? m_showModel->showName() : QString();
    obj[QStringLiteral("showIndex")] = (activeShowIdx >= 0) ? (activeShowIdx + 1) : 0;
    obj[QStringLiteral("showCount")] = static_cast<int>(showsObjs.size());
    obj[QStringLiteral("isFirstShow")] = (showsObjs.isEmpty() || activeShowIdx <= 0);
    obj[QStringLiteral("isLastShow")] = (showsObjs.isEmpty() || activeShowIdx >= showsObjs.size() - 1);
    obj[QStringLiteral("loadedShows")] = loadedShowsArr;
    obj[QStringLiteral("availableShows")] = availShowsArr;
    obj[QStringLiteral("deckName")] = activeDeck ? activeDeck->name() : QString();
    obj[QStringLiteral("deckIndex")] = (activeIdx >= 0) ? (activeIdx + 1) : 0;
    obj[QStringLiteral("deckCount")] = deckCount;
    obj[QStringLiteral("showProgress")] = m_showModel ? m_showModel->showProgressText() : QString();
    obj[QStringLiteral("isFirstDeck")] = (deckCount == 0 || activeIdx <= 0);
    obj[QStringLiteral("isLastDeck")] = (deckCount == 0 || activeIdx >= deckCount - 1);
    obj[QStringLiteral("activeArrangement")] = activeDeck ? activeDeck->activeArrangementName() : QString();
    obj[QStringLiteral("globalBackgroundMedia")] = m_displayEngine ? m_displayEngine->globalBackgroundMedia() : QString();
    obj[QStringLiteral("globalBackgroundFitMode")] = m_displayEngine ? m_displayEngine->globalBackgroundFitMode() : QStringLiteral("fill");

    QJsonArray decksArr;
    if (m_showModel) {
        for (int i = 0; i < deckCount; ++i) {
            const QModelIndex idx = m_showModel->index(i, 0);
            QJsonObject d;
            d[QStringLiteral("index")] = i + 1;
            d[QStringLiteral("name")] = m_showModel->data(idx, ShowViewModel::NameRole).toString();
            d[QStringLiteral("showName")] = m_showModel->data(idx, ShowViewModel::ShowNameRole).toString();
            d[QStringLiteral("isActive")] = (i == activeIdx);
            decksArr.append(d);
        }
    }
    obj[QStringLiteral("decks")] = decksArr;

    QJsonArray sectionsArr;
    if (m_deckModel && activeDeck) {
        const QStringList comps = activeDeck->componentNames();
        for (const QString& comp : comps) {
            const int firstIdx = m_deckModel->firstSlideIndexOfComponent(comp);
            if (firstIdx < 0) continue;
            QColor c(QStringLiteral("#2d2d2d"));
            if (m_componentColorResolver) {
                c = m_componentColorResolver(comp, c);
            }
            QJsonObject s;
            s[QStringLiteral("name")] = comp;
            s[QStringLiteral("firstSlideIndex")] = firstIdx + 1;
            s[QStringLiteral("color")] = c.name(QColor::HexRgb);
            sectionsArr.append(s);
        }
    }
    obj[QStringLiteral("sections")] = sectionsArr;

    QJsonArray arrNames;
    if (activeDeck) {
        for (const QString& a : activeDeck->arrangementNames()) {
            arrNames.append(a);
        }
    }
    obj[QStringLiteral("arrangements")] = arrNames;
    return obj;
}

QJsonObject ControlServer::buildDisplaysStateJson() const {
    QJsonArray arr;
    if (m_screenModel) {
        const auto screens = m_screenModel->screens();
        for (const ScreenConfig& cfg : screens) {
            QJsonObject d;
            d[QStringLiteral("id")] = cfg.id;
            d[QStringLiteral("name")] = cfg.name;
            QString outState = QStringLiteral("live");
            if (cfg.disabled) outState = QStringLiteral("disabled");
            else if (cfg.presentationDisabled) outState = QStringLiteral("monitor_only");
            d[QStringLiteral("outputState")] = outState;
            d[QStringLiteral("clearForeground")] = m_displayEngine ? m_displayEngine->isScreenForegroundCleared(cfg.name) : false;
            d[QStringLiteral("clearBackground")] = m_displayEngine ? m_displayEngine->isScreenBackgroundCleared(cfg.name) : false;
            d[QStringLiteral("locked")] = m_displayEngine ? m_displayEngine->isScreenLocked(cfg.name) : false;
            d[QStringLiteral("webClients")] = m_webStageServer ? m_webStageServer->connectedClientCount(cfg.name) : 0;
            d[QStringLiteral("castTargetCount")] = cfg.chromecastTargets.size();
            arr.append(d);
        }
    }
    QJsonObject obj;
    obj[QStringLiteral("displays")] = arr;
    return obj;
}

QJsonObject ControlServer::buildTimersStateJson() const {
    QJsonObject obj;
    obj[QStringLiteral("serverEpochMs")] = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
    QJsonArray arr;
    if (m_timerManager) {
        const QJsonArray castTimers = m_timerManager->toChromecastTimersJson();
        for (int i = 0; i < castTimers.size(); ++i) {
            QJsonObject t = castTimers[i].toObject();
            t[QStringLiteral("index")] = i + 1;
            const QString id = t.value(QStringLiteral("id")).toString();
            t[QStringLiteral("currentString")] = m_timerManager->getTimerString(id);
            const QModelIndex rowIdx = m_timerManager->index(i, 0);
            t[QStringLiteral("isNegative")] = m_timerManager->data(rowIdx, TimerManager::IsNegativeRole).toBool();
            arr.append(t);
        }
    }
    obj[QStringLiteral("timers")] = arr;
    return obj;
}

QJsonObject ControlServer::buildTransitionStateJson() const {
    QJsonObject obj;
    obj[QStringLiteral("type")] = m_displayEngine ? m_displayEngine->transitionType() : QStringLiteral("Cut");
    obj[QStringLiteral("durationMs")] = m_displayEngine ? m_displayEngine->transitionDurationMs() : 0;
    return obj;
}

QJsonObject ControlServer::buildMediaStateJson() const {
    QJsonArray images;
    if (m_imageMediaModel) {
        for (int i = 0; i < m_imageMediaModel->rowCount(); ++i) {
            images.append(m_imageMediaModel->data(m_imageMediaModel->index(i, 0), MediaViewModel::FileNameRole).toString());
        }
    }
    QJsonArray videos;
    if (m_videoMediaModel) {
        for (int i = 0; i < m_videoMediaModel->rowCount(); ++i) {
            videos.append(m_videoMediaModel->data(m_videoMediaModel->index(i, 0), MediaViewModel::FileNameRole).toString());
        }
    }
    QJsonObject obj;
    obj[QStringLiteral("images")] = images;
    obj[QStringLiteral("videos")] = videos;
    return obj;
}

QJsonObject ControlServer::buildFullStateJson() const {
    QJsonObject obj;
    obj[QStringLiteral("presentation")] = buildPresentationStateJson();
    obj[QStringLiteral("slide")] = buildSlideStateJson();
    obj[QStringLiteral("show")] = buildShowStateJson();
    obj[QStringLiteral("displays")] = buildDisplaysStateJson().value(QStringLiteral("displays"));
    obj[QStringLiteral("timers")] = buildTimersStateJson();
    obj[QStringLiteral("transition")] = buildTransitionStateJson();
    obj[QStringLiteral("media")] = buildMediaStateJson();
    return obj;
}

// ─── Command Helpers ────────────────────────────────────────────────────────

QString ControlServer::resolveTimerId(const QJsonObject& params, QString* outError) const {
    if (!m_timerManager) {
        if (outError) *outError = QStringLiteral("TimerManager unavailable");
        return {};
    }
    const QString id = params.value(QStringLiteral("id")).toString().trimmed();
    if (!id.isEmpty()) {
        for (int i = 0; i < m_timerManager->rowCount(); ++i) {
            if (m_timerManager->data(m_timerManager->index(i, 0), TimerManager::IdRole).toString() == id) {
                return id;
            }
        }
    }
    const QString name = params.value(QStringLiteral("name")).toString().trimmed();
    if (!name.isEmpty()) {
        for (int i = 0; i < m_timerManager->rowCount(); ++i) {
            const QModelIndex row = m_timerManager->index(i, 0);
            if (m_timerManager->data(row, TimerManager::NameRole).toString().compare(name, Qt::CaseInsensitive) == 0) {
                return m_timerManager->data(row, TimerManager::IdRole).toString();
            }
        }
    }
    if (params.contains(QStringLiteral("index"))) {
        const int idx1 = params.value(QStringLiteral("index")).toInt(0);
        if (idx1 >= 1 && idx1 <= m_timerManager->rowCount()) {
            return m_timerManager->data(m_timerManager->index(idx1 - 1, 0), TimerManager::IdRole).toString();
        }
    }
    if (outError) *outError = QStringLiteral("Timer not found");
    return {};
}

int ControlServer::findScreenIndex(const QString& screenName) const {
    if (!m_screenModel || screenName.trimmed().isEmpty()) return -1;
    const auto screens = m_screenModel->screens();
    for (int i = 0; i < screens.size(); ++i) {
        if (screens[i].name.compare(screenName.trimmed(), Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

// ─── Command Dispatcher ─────────────────────────────────────────────────────

QJsonObject ControlServer::executeCommand(const QString& cmd, const QJsonObject& params, bool* outOk) {
    auto okResp = [&](const QJsonObject& data = QJsonObject()) {
        if (outOk) *outOk = true;
        QJsonObject r;
        r[QStringLiteral("ok")] = true;
        if (!data.isEmpty()) r[QStringLiteral("data")] = data;
        return r;
    };
    auto errResp = [&](const QString& msg) {
        if (outOk) *outOk = false;
        return QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("error"), msg}};
    };

    const QString c = cmd.trimmed();
    if (c.isEmpty()) {
        return errResp(QStringLiteral("Missing 'cmd'"));
    }

    if (c == QLatin1String("state.get")) {
        return okResp(buildFullStateJson());
    }

    // ── Tier 1: Slide Navigation ────────────────────────────────────────────
    if (c == QLatin1String("slide.next")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const bool crossDeck = params.value(QStringLiteral("crossDeck")).toBool(true);
        const int curIdx = m_displayEngine->currentSlideNumber() - 1;
        const int total = m_displayEngine->totalSlideCount();
        if (total > 0 && curIdx + 1 < total) {
            m_displayEngine->jumpToSlide(static_cast<size_t>(curIdx + 1));
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(curIdx + 1);
            return okResp(buildSlideStateJson());
        }
        if (crossDeck && m_showModel && m_showModel->activeIndex() >= 0 &&
            m_showModel->activeIndex() + 1 < m_showModel->rowCount() &&
            m_showModel->isSameShow(m_showModel->activeIndex(), m_showModel->activeIndex() + 1)) {
            m_displayEngine->setPendingDeckInitialSlide(0);
            m_showModel->setActiveIndex(m_showModel->activeIndex() + 1);
            if (m_displayEngine->totalSlideCount() > 0 && m_displayEngine->currentSlideNumber() != 1) {
                m_displayEngine->jumpToSlide(0);
            }
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
            return okResp(buildSlideStateJson());
        }
        return okResp(buildSlideStateJson());
    }

    if (c == QLatin1String("slide.previous")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const bool crossDeck = params.value(QStringLiteral("crossDeck")).toBool(true);
        const int curIdx = m_displayEngine->currentSlideNumber() - 1;
        if (curIdx > 0) {
            m_displayEngine->jumpToSlide(static_cast<size_t>(curIdx - 1));
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(curIdx - 1);
            return okResp(buildSlideStateJson());
        }
        if (crossDeck && m_showModel && m_showModel->activeIndex() > 0 &&
            m_showModel->isSameShow(m_showModel->activeIndex(), m_showModel->activeIndex() - 1)) {
            m_displayEngine->setPendingDeckInitialSlide(-1);
            m_showModel->setActiveIndex(m_showModel->activeIndex() - 1);
            const int lastIdx = std::max(0, m_displayEngine->totalSlideCount() - 1);
            if (m_displayEngine->totalSlideCount() > 0 && (m_displayEngine->currentSlideNumber() - 1) != lastIdx) {
                m_displayEngine->jumpToSlide(static_cast<size_t>(lastIdx));
            }
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(lastIdx);
            return okResp(buildSlideStateJson());
        }
        return okResp(buildSlideStateJson());
    }

    if (c == QLatin1String("slide.jump")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const int total = m_displayEngine->totalSlideCount();
        if (total <= 0) return errResp(QStringLiteral("Active deck has no slides"));

        int targetZeroBased = -1;
        const QString targetStr = params.value(QStringLiteral("target")).toString().trimmed().toLower();
        if (targetStr == QLatin1String("first")) {
            targetZeroBased = 0;
        } else if (targetStr == QLatin1String("last")) {
            targetZeroBased = total - 1;
        } else if (params.contains(QStringLiteral("index"))) {
            targetZeroBased = params.value(QStringLiteral("index")).toInt(1) - 1;
        }
        if (targetZeroBased < 0 || targetZeroBased >= total) {
            return errResp(QStringLiteral("Slide index out of range (1..%1)").arg(total));
        }
        m_displayEngine->jumpToSlide(static_cast<size_t>(targetZeroBased));
        if (m_deckModel) m_deckModel->setSelectedSlideIndex(targetZeroBased);
        return okResp(buildSlideStateJson());
    }

    if (c == QLatin1String("slide.jumpSection")) {
        if (!m_displayEngine || !m_deckModel) return errResp(QStringLiteral("Deck model unavailable"));
        int slideIdx = -1;
        if (params.contains(QStringLiteral("arrangementIndex"))) {
            slideIdx = m_deckModel->firstSlideIndexOfArrangementIndex(params.value(QStringLiteral("arrangementIndex")).toInt(-1));
        } else {
            const QString sec = params.value(QStringLiteral("section")).toString().trimmed();
            if (!sec.isEmpty()) {
                slideIdx = m_deckModel->firstSlideIndexOfComponent(sec);
                if (slideIdx < 0 && m_deckModel->deck()) {
                    // Case-insensitive match fallback
                    for (const QString& comp : m_deckModel->deck()->componentNames()) {
                        if (comp.compare(sec, Qt::CaseInsensitive) == 0) {
                            slideIdx = m_deckModel->firstSlideIndexOfComponent(comp);
                            break;
                        }
                    }
                }
            }
        }
        if (slideIdx < 0) return errResp(QStringLiteral("Section not found in active deck"));
        m_displayEngine->jumpToSlide(static_cast<size_t>(slideIdx));
        m_deckModel->setSelectedSlideIndex(slideIdx);
        return okResp(buildSlideStateJson());
    }

    if (c == QLatin1String("slide.jumpBlank")) {
        if (!m_displayEngine || !m_deckModel) return errResp(QStringLiteral("DisplayEngine unavailable"));
        int blankIdx = -1;
        if (m_deckModel->deck()) {
            for (const QString& comp : m_deckModel->deck()->componentNames()) {
                if (comp.compare(QLatin1String("Blank"), Qt::CaseInsensitive) == 0) {
                    blankIdx = m_deckModel->firstSlideIndexOfComponent(comp);
                    break;
                }
            }
        }
        if (blankIdx >= 0) {
            m_displayEngine->jumpToSlide(static_cast<size_t>(blankIdx));
            m_deckModel->setSelectedSlideIndex(blankIdx);
            return okResp(buildSlideStateJson());
        }
        const QString fallbackScreen = params.value(QStringLiteral("fallbackClearScreen")).toString().trimmed();
        if (!fallbackScreen.isEmpty()) {
            if (fallbackScreen.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0) {
                m_displayEngine->setAllScreensClear(true, false);
            } else if (!m_displayEngine->setScreenClearForeground(fallbackScreen, true)) {
                return errResp(QStringLiteral("Display '%1' is locked").arg(fallbackScreen));
            }
            return okResp(buildDisplaysStateJson());
        }
        return errResp(QStringLiteral("No [Blank] section in active deck"));
    }

    // ── Tier 1: Deck & Show Navigation ──────────────────────────────────────
    if (c == QLatin1String("deck.next")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        m_showModel->selectNextDeck();
        if (params.value(QStringLiteral("jumpToFirst")).toBool(true) && m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
            m_displayEngine->jumpToSlide(0);
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("deck.previous")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        m_showModel->selectPreviousDeck();
        if (params.value(QStringLiteral("jumpToFirst")).toBool(true) && m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
            m_displayEngine->jumpToSlide(0);
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("deck.select")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const int count = m_showModel->rowCount();
        int targetIdx = -1;
        if (params.contains(QStringLiteral("index"))) {
            targetIdx = params.value(QStringLiteral("index")).toInt(0) - 1;
        } else if (params.contains(QStringLiteral("name"))) {
            const QString targetName = params.value(QStringLiteral("name")).toString().trimmed();
            for (int i = 0; i < count; ++i) {
                const QString n = m_showModel->data(m_showModel->index(i, 0), ShowViewModel::NameRole).toString();
                if (n.compare(targetName, Qt::CaseInsensitive) == 0) {
                    targetIdx = i;
                    break;
                }
            }
        }
        if (targetIdx < 0 || targetIdx >= count) {
            return errResp(QStringLiteral("Deck not found"));
        }
        m_showModel->setActiveIndex(targetIdx);
        const int slideIdx1 = params.value(QStringLiteral("slideIndex")).toInt(1);
        if (m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
            const int clamped = qBound(0, slideIdx1 - 1, m_displayEngine->totalSlideCount() - 1);
            m_displayEngine->jumpToSlide(static_cast<size_t>(clamped));
            if (m_deckModel) m_deckModel->setSelectedSlideIndex(clamped);
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("deck.setArrangement")) {
        if (!m_showModel || !m_showModel->activeDeck()) return errResp(QStringLiteral("No active deck"));
        const QString name = params.value(QStringLiteral("name")).toString().trimmed();
        SlideDeck* deck = m_showModel->activeDeck();
        QString matched;
        for (const QString& arrName : deck->arrangementNames()) {
            if (arrName.compare(name, Qt::CaseInsensitive) == 0) {
                matched = arrName;
                break;
            }
        }
        if (matched.isEmpty()) return errResp(QStringLiteral("Arrangement '%1' not found").arg(name));
        deck->setActiveArrangement(matched);
        return okResp(buildShowStateJson());
    }

    // ── Tier 1: Multi-Show / Service Navigation & Load/Unload ───────────────
    if (c == QLatin1String("show.next")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const QList<QObject*> showsObjs = m_showModel->showsList();
        if (showsObjs.isEmpty()) return errResp(QStringLiteral("No shows loaded"));

        Show* activeShowPtr = m_showModel->activeShow();
        int curShowIdx = -1;
        for (int i = 0; i < showsObjs.size(); ++i) {
            if (showsObjs[i] == activeShowPtr) {
                curShowIdx = i;
                break;
            }
        }
        for (int i = curShowIdx + 1; i < showsObjs.size(); ++i) {
            auto* nextShow = qobject_cast<Show*>(showsObjs[i]);
            if (nextShow && nextShow->deckCount() > 0) {
                const int flatIdx = m_showModel->flatIndexForShowDeck(nextShow, 0);
                m_showModel->setActiveIndex(flatIdx);
                if (params.value(QStringLiteral("jumpToFirstSlide")).toBool(true) &&
                    m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
                    m_displayEngine->jumpToSlide(0);
                    if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
                }
                return okResp(buildShowStateJson());
            }
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("show.previous")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const QList<QObject*> showsObjs = m_showModel->showsList();
        if (showsObjs.isEmpty()) return errResp(QStringLiteral("No shows loaded"));

        Show* activeShowPtr = m_showModel->activeShow();
        int curShowIdx = static_cast<int>(showsObjs.size());
        for (int i = 0; i < showsObjs.size(); ++i) {
            if (showsObjs[i] == activeShowPtr) {
                curShowIdx = i;
                break;
            }
        }
        const QString targetDeck = params.value(QStringLiteral("targetDeck")).toString(QStringLiteral("last")).trimmed().toLower();
        for (int i = curShowIdx - 1; i >= 0; --i) {
            auto* prevShow = qobject_cast<Show*>(showsObjs[i]);
            if (prevShow && prevShow->deckCount() > 0) {
                const int deckIdx = (targetDeck == QLatin1String("first")) ? 0 : (prevShow->deckCount() - 1);
                const int flatIdx = m_showModel->flatIndexForShowDeck(prevShow, deckIdx);
                m_showModel->setActiveIndex(flatIdx);
                if (params.value(QStringLiteral("jumpToFirstSlide")).toBool(true) &&
                    m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
                    m_displayEngine->jumpToSlide(0);
                    if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
                }
                return okResp(buildShowStateJson());
            }
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("show.select")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const QList<QObject*> showsObjs = m_showModel->showsList();
        Show* targetShow = nullptr;
        if (params.contains(QStringLiteral("index"))) {
            const int idx0 = params.value(QStringLiteral("index")).toInt(0) - 1;
            if (idx0 >= 0 && idx0 < showsObjs.size()) {
                targetShow = qobject_cast<Show*>(showsObjs[idx0]);
            }
        } else if (params.contains(QStringLiteral("name"))) {
            const QString targetName = params.value(QStringLiteral("name")).toString().trimmed();
            for (QObject* o : showsObjs) {
                auto* s = qobject_cast<Show*>(o);
                if (s && s->name().compare(targetName, Qt::CaseInsensitive) == 0) {
                    targetShow = s;
                    break;
                }
            }
        }
        if (!targetShow) return errResp(QStringLiteral("Loaded show not found"));
        if (targetShow->deckCount() > 0) {
            const QString targetDeck = params.value(QStringLiteral("targetDeck")).toString(QStringLiteral("first")).trimmed().toLower();
            const int deckIdx = (targetDeck == QLatin1String("last")) ? (targetShow->deckCount() - 1) : 0;
            const int flatIdx = m_showModel->flatIndexForShowDeck(targetShow, deckIdx);
            m_showModel->setActiveIndex(flatIdx);
            if (m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
                m_displayEngine->jumpToSlide(0);
                if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
            }
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("show.load")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const QString requested = params.value(QStringLiteral("name")).toString().trimmed();
        if (requested.isEmpty()) return errResp(QStringLiteral("Missing show 'name'"));
        const bool activate = params.value(QStringLiteral("activate")).toBool(true);

        // If already loaded, optionally activate without duplicating
        for (QObject* o : m_showModel->showsList()) {
            auto* existing = qobject_cast<Show*>(o);
            if (existing && existing->name().compare(requested, Qt::CaseInsensitive) == 0) {
                if (activate && existing->deckCount() > 0) {
                    const int flatIdx = m_showModel->flatIndexForShowDeck(existing, 0);
                    m_showModel->setActiveIndex(flatIdx);
                    if (m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
                        m_displayEngine->jumpToSlide(0);
                        if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
                    }
                }
                return okResp(buildShowStateJson());
            }
        }

        // Resolve by saved show title (supporting spaces), basename, filename, or full path
        QString matchedPath;
        const QVariantList avail = m_showModel->getAvailableShows();
        QString normalizedReq = requested;
        normalizedReq.replace(QLatin1Char('_'), QLatin1Char(' '));

        for (const QVariant& v : avail) {
            const QVariantMap m = v.toMap();
            const QString title = m.value(QStringLiteral("title")).toString().trimmed();
            const QString path = m.value(QStringLiteral("path")).toString();
            const QFileInfo fi(path);
            QString baseSpaces = fi.completeBaseName();
            baseSpaces.replace(QLatin1Char('_'), QLatin1Char(' '));

            if (title.compare(requested, Qt::CaseInsensitive) == 0 ||
                fi.fileName().compare(requested, Qt::CaseInsensitive) == 0 ||
                fi.completeBaseName().compare(requested, Qt::CaseInsensitive) == 0 ||
                baseSpaces.compare(normalizedReq, Qt::CaseInsensitive) == 0 ||
                path.compare(requested, Qt::CaseInsensitive) == 0) {
                matchedPath = path;
                break;
            }
        }

        if (matchedPath.isEmpty()) {
            // Strictly confine relative filename lookups to Library::showsDir() (no arbitrary filesystem probing)
            const QDir showsBase(Library::showsDir());
            const QString canonicalBase = showsBase.canonicalPath();
            if (!canonicalBase.isEmpty() && !requested.contains(QLatin1Char('/')) && !requested.contains(QLatin1Char('\\'))) {
                const QFileInfo candidateFi(showsBase.filePath(requested));
                const QString canonicalFile = candidateFi.canonicalFilePath();
                const QString suffix = candidateFi.suffix().toLower();
                if (!canonicalFile.isEmpty() && candidateFi.isFile() &&
                    canonicalFile.startsWith(canonicalBase + QLatin1Char('/')) &&
                    (suffix == QLatin1String("fohs") || suffix == QLatin1String("yaml"))) {
                    matchedPath = canonicalFile;
                }
            }
        }
        if (matchedPath.isEmpty()) {
            return errResp(QStringLiteral("Show/Service '%1' not found").arg(requested));
        }

        const int beforeCount = static_cast<int>(m_showModel->showsList().size());
        m_showModel->loadShow(matchedPath);
        const QList<QObject*> afterShows = m_showModel->showsList();
        if (afterShows.size() <= beforeCount) {
            return errResp(QStringLiteral("Failed to load show '%1'").arg(requested));
        }

        if (activate) {
            if (auto* loadedShow = qobject_cast<Show*>(afterShows.last())) {
                if (loadedShow->deckCount() > 0) {
                    const int flatIdx = m_showModel->flatIndexForShowDeck(loadedShow, 0);
                    m_showModel->setActiveIndex(flatIdx);
                    if (m_displayEngine && m_displayEngine->totalSlideCount() > 0) {
                        m_displayEngine->jumpToSlide(0);
                        if (m_deckModel) m_deckModel->setSelectedSlideIndex(0);
                    }
                }
            }
        }
        return okResp(buildShowStateJson());
    }

    if (c == QLatin1String("show.unload")) {
        if (!m_showModel) return errResp(QStringLiteral("ShowViewModel unavailable"));
        const QString requested = params.value(QStringLiteral("name")).toString().trimmed();
        QString targetName;
        if (requested.isEmpty()) {
            if (Show* activeShowPtr = m_showModel->activeShow()) {
                targetName = activeShowPtr->name();
            } else {
                return errResp(QStringLiteral("No active show to unload"));
            }
        } else {
            for (QObject* o : m_showModel->showsList()) {
                auto* s = qobject_cast<Show*>(o);
                if (s && s->name().compare(requested, Qt::CaseInsensitive) == 0) {
                    targetName = s->name();
                    break;
                }
            }
            if (targetName.isEmpty()) {
                return errResp(QStringLiteral("Loaded show '%1' not found").arg(requested));
            }
        }
        m_showModel->unloadShow(targetName);
        return okResp(buildShowStateJson());
    }

    // ── Tier 1: Presentation Live State (with Press-Twice Stop Safety) ──────
    if (c == QLatin1String("presentation.start")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        disarmStop(false);
        m_displayEngine->start();
        return okResp(buildPresentationStateJson());
    }

    if (c == QLatin1String("presentation.stop")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        if (!m_displayEngine->isRunning()) {
            disarmStop(true);
            return okResp(buildPresentationStateJson());
        }
        const bool confirmed = params.value(QStringLiteral("confirm")).toBool(false);
        if (confirmed || m_stopArmed) {
            disarmStop(false);
            m_displayEngine->stop();
            QJsonObject data = buildPresentationStateJson();
            data[QStringLiteral("stopped")] = true;
            return okResp(data);
        }
        // First press: arm 3-second confirmation window
        m_stopArmed = true;
        m_stopArmedExpiresAt = QDateTime::currentMSecsSinceEpoch() + kStopArmWindowMs;
        m_stopArmTimer->start(kStopArmWindowMs);
        if (hasAuthenticatedWsClients()) {
            broadcastEvent(QStringLiteral("state.presentation"), buildPresentationStateJson());
        }
        QJsonObject data = buildPresentationStateJson();
        data[QStringLiteral("armed")] = true;
        data[QStringLiteral("expiresInMs")] = kStopArmWindowMs;
        return okResp(data);
    }

    if (c == QLatin1String("presentation.toggle")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        if (!m_displayEngine->isRunning()) {
            disarmStop(false);
            m_displayEngine->start();
            return okResp(buildPresentationStateJson());
        }
        return executeCommand(QStringLiteral("presentation.stop"), params, outOk);
    }

    // ── Tier 2: Timers ──────────────────────────────────────────────────────
    if (c == QLatin1String("timer.start") || c == QLatin1String("timer.stop") ||
        c == QLatin1String("timer.toggle") || c == QLatin1String("timer.reset")) {
        QString err;
        const QString id = resolveTimerId(params, &err);
        if (id.isEmpty()) return errResp(err);
        if (c == QLatin1String("timer.start")) {
            m_timerManager->startTimer(id);
        } else if (c == QLatin1String("timer.stop")) {
            m_timerManager->stopTimer(id);
        } else if (c == QLatin1String("timer.reset")) {
            m_timerManager->resetTimer(id);
        } else {
            const QJsonObject t = m_timerManager->getTimer(id);
            if (t.value(QStringLiteral("state")).toInt() == TimerManager::Running) {
                m_timerManager->stopTimer(id);
            } else {
                m_timerManager->startTimer(id);
            }
        }
        return okResp(buildTimersStateJson());
    }

    if (c == QLatin1String("timer.startAll") || c == QLatin1String("timer.stopAll") || c == QLatin1String("timer.resetAll")) {
        if (!m_timerManager) return errResp(QStringLiteral("TimerManager unavailable"));
        for (int i = 0; i < m_timerManager->rowCount(); ++i) {
            const QModelIndex idx = m_timerManager->index(i, 0);
            if (m_timerManager->data(idx, TimerManager::TypeRole).toInt() == TimerManager::Clock) continue;
            const QString id = m_timerManager->data(idx, TimerManager::IdRole).toString();
            if (c == QLatin1String("timer.startAll")) m_timerManager->startTimer(id);
            else if (c == QLatin1String("timer.stopAll")) m_timerManager->stopTimer(id);
            else m_timerManager->resetTimer(id);
        }
        return okResp(buildTimersStateJson());
    }

    if (c == QLatin1String("timer.adjust")) {
        QString err;
        const QString id = resolveTimerId(params, &err);
        if (id.isEmpty()) return errResp(err);
        const qint64 deltaMs = params.contains(QStringLiteral("deltaMs"))
            ? static_cast<qint64>(params.value(QStringLiteral("deltaMs")).toDouble(0))
            : static_cast<qint64>(params.value(QStringLiteral("deltaSeconds")).toDouble(0) * 1000.0);
        if (!m_timerManager->adjustTimerDuration(id, deltaMs)) {
            return errResp(QStringLiteral("Timer is not a CountdownDuration timer"));
        }
        return okResp(buildTimersStateJson());
    }

    if (c == QLatin1String("timer.setDuration")) {
        QString err;
        const QString id = resolveTimerId(params, &err);
        if (id.isEmpty()) return errResp(err);
        const QJsonObject t = m_timerManager->getTimer(id);
        const qint64 durationMs = params.contains(QStringLiteral("durationMs"))
            ? static_cast<qint64>(params.value(QStringLiteral("durationMs")).toDouble(0))
            : static_cast<qint64>(params.value(QStringLiteral("durationSeconds")).toDouble(0) * 1000.0);
        m_timerManager->updateTimer(id, t.value(QStringLiteral("name")).toString(),
                                    TimerManager::CountdownDuration, std::max<qint64>(0, durationMs), QDateTime());
        return okResp(buildTimersStateJson());
    }

    if (c == QLatin1String("timer.setTargetTime")) {
        QString err;
        const QString id = resolveTimerId(params, &err);
        if (id.isEmpty()) return errResp(err);

        QTime parsedTime;
        const QString rawTime = params.value(QStringLiteral("time")).toString().trimmed();
        if (!rawTime.isEmpty()) {
            const QString upper = rawTime.toUpper().simplified();
            static const QStringList kFormats = {
                QStringLiteral("h:mm:ss AP"),
                QStringLiteral("hh:mm:ss AP"),
                QStringLiteral("h:mm AP"),
                QStringLiteral("hh:mm AP"),
                QStringLiteral("h:mm:ssAP"),
                QStringLiteral("hh:mm:ssAP"),
                QStringLiteral("h:mmAP"),
                QStringLiteral("hh:mmAP"),
                QStringLiteral("h AP"),
                QStringLiteral("hAP"),
                QStringLiteral("HH:mm:ss"),
                QStringLiteral("H:mm:ss"),
                QStringLiteral("HH:mm"),
                QStringLiteral("H:mm")
            };
            for (const QString& fmt : kFormats) {
                const QTime candidate = QTime::fromString(upper, fmt);
                if (candidate.isValid()) {
                    parsedTime = candidate;
                    break;
                }
            }
        } else if (params.contains(QStringLiteral("hour"))) {
            int hour = params.value(QStringLiteral("hour")).toInt(-1);
            const int minute = params.value(QStringLiteral("minute")).toInt(0);
            const int second = params.value(QStringLiteral("second")).toInt(0);
            const QString period = params.value(QStringLiteral("period")).toString().trimmed().toUpper();
            if (period == QLatin1String("AM")) {
                if (hour == 12) hour = 0;
            } else if (period == QLatin1String("PM")) {
                if (hour >= 1 && hour < 12) hour += 12;
            }
            parsedTime = QTime(hour, minute, second);
        }

        if (!parsedTime.isValid()) {
            return errResp(QStringLiteral("Invalid target time '%1' (expected hh:mm:ss AM/PM or HH:mm:ss)").arg(rawTime));
        }

        const QDateTime now = QDateTime::currentDateTime();
        QDateTime target(now.date(), parsedTime);
        if (target <= now) {
            target = target.addDays(1);
        }

        const QJsonObject t = m_timerManager->getTimer(id);
        m_timerManager->updateTimer(id, t.value(QStringLiteral("name")).toString(),
                                    TimerManager::CountdownToTime, 0, target);
        if (params.value(QStringLiteral("autoStart")).toBool(true)) {
            m_timerManager->startTimer(id);
        }
        return okResp(buildTimersStateJson());
    }

    if (c == QLatin1String("timer.setTargetPreset")) {
        QString err;
        const QString id = resolveTimerId(params, &err);
        if (id.isEmpty()) return errResp(err);
        const QString preset = params.value(QStringLiteral("preset")).toString().trimmed().toLower();
        QDateTime now = QDateTime::currentDateTime();
        QDateTime target = now;
        if (preset == QLatin1String("next_hour")) {
            target = QDateTime(now.date(), QTime(now.time().hour(), 0, 0)).addSecs(3600);
        } else if (preset == QLatin1String("next_half") || preset == QLatin1String("next_half_hour")) {
            if (now.time().minute() < 30) {
                target = QDateTime(now.date(), QTime(now.time().hour(), 30, 0));
            } else {
                target = QDateTime(now.date(), QTime(now.time().hour(), 0, 0)).addSecs(3600);
            }
        } else if (preset == QLatin1String("+5m")) {
            target = now.addSecs(5 * 60);
        } else if (preset == QLatin1String("+10m")) {
            target = now.addSecs(10 * 60);
        } else if (preset == QLatin1String("+15m")) {
            target = now.addSecs(15 * 60);
        } else {
            return errResp(QStringLiteral("Unknown target preset '%1'").arg(preset));
        }
        const QJsonObject t = m_timerManager->getTimer(id);
        m_timerManager->updateTimer(id, t.value(QStringLiteral("name")).toString(),
                                    TimerManager::CountdownToTime, 0, target);
        if (params.value(QStringLiteral("autoStart")).toBool(true)) {
            m_timerManager->startTimer(id);
        }
        return okResp(buildTimersStateJson());
    }

    // ── Tier 2: Transitions ─────────────────────────────────────────────────
    if (c == QLatin1String("transition.setType")) {
        const QString type = params.value(QStringLiteral("type")).toString().trimmed();
        if (type.isEmpty()) return errResp(QStringLiteral("Missing transition 'type'"));
        if (m_settingsManager) {
            m_settingsManager->selectTransitionType(type);
        } else if (m_displayEngine) {
            m_displayEngine->setTransitionType(type);
        }
        return okResp(buildTransitionStateJson());
    }

    if (c == QLatin1String("transition.setDuration")) {
        const int ms = qBound(0, params.value(QStringLiteral("durationMs")).toInt(0), 3000);
        if (m_settingsManager) {
            m_settingsManager->setTransitionDurationMs(ms);
        } else if (m_displayEngine) {
            m_displayEngine->setTransitionDurationMs(ms);
        }
        return okResp(buildTransitionStateJson());
    }

    // ── Tier 3: Per-Display Clear Foreground / Clear Background / Lock ──────
    if (c == QLatin1String("display.setClearForeground") || c == QLatin1String("display.toggleClearForeground")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const QString screen = params.value(QStringLiteral("screen")).toString().trimmed();
        if (screen.isEmpty()) return errResp(QStringLiteral("Missing 'screen'"));

        if (screen.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0) {
            const QStringList names = m_screenModel ? m_screenModel->getScreenNames()
                                                    : QStringList{QStringLiteral("Audience"), QStringLiteral("Stage")};
            for (const QString& n : names) {
                if (m_displayEngine->isScreenLocked(n)) continue;
                if (c == QLatin1String("display.toggleClearForeground")) {
                    m_displayEngine->toggleScreenClearForeground(n);
                } else {
                    m_displayEngine->setScreenClearForeground(n, params.value(QStringLiteral("cleared")).toBool(true));
                }
            }
            return okResp(buildDisplaysStateJson());
        }

        const bool applied = (c == QLatin1String("display.toggleClearForeground"))
            ? m_displayEngine->toggleScreenClearForeground(screen)
            : m_displayEngine->setScreenClearForeground(screen, params.value(QStringLiteral("cleared")).toBool(true));
        if (!applied) {
            return errResp(QStringLiteral("Display '%1' is locked").arg(screen));
        }
        return okResp(buildDisplaysStateJson());
    }

    if (c == QLatin1String("display.setClearBackground") || c == QLatin1String("display.toggleClearBackground")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const QString screen = params.value(QStringLiteral("screen")).toString().trimmed();
        if (screen.isEmpty()) return errResp(QStringLiteral("Missing 'screen'"));

        if (screen.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0) {
            const QStringList names = m_screenModel ? m_screenModel->getScreenNames()
                                                    : QStringList{QStringLiteral("Audience"), QStringLiteral("Stage")};
            for (const QString& n : names) {
                if (m_displayEngine->isScreenLocked(n)) continue;
                if (c == QLatin1String("display.toggleClearBackground")) {
                    m_displayEngine->toggleScreenClearBackground(n);
                } else {
                    m_displayEngine->setScreenClearBackground(n, params.value(QStringLiteral("cleared")).toBool(true));
                }
            }
            return okResp(buildDisplaysStateJson());
        }

        const bool applied = (c == QLatin1String("display.toggleClearBackground"))
            ? m_displayEngine->toggleScreenClearBackground(screen)
            : m_displayEngine->setScreenClearBackground(screen, params.value(QStringLiteral("cleared")).toBool(true));
        if (!applied) {
            return errResp(QStringLiteral("Display '%1' is locked").arg(screen));
        }
        return okResp(buildDisplaysStateJson());
    }

    if (c == QLatin1String("display.setLocked") || c == QLatin1String("display.toggleLocked")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const QString screen = params.value(QStringLiteral("screen")).toString().trimmed();
        if (screen.isEmpty()) return errResp(QStringLiteral("Missing 'screen'"));

        if (screen.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0) {
            if (c == QLatin1String("display.toggleLocked")) {
                const QStringList names = m_screenModel ? m_screenModel->getScreenNames()
                                                        : QStringList{QStringLiteral("Audience"), QStringLiteral("Stage")};
                for (const QString& n : names) {
                    m_displayEngine->toggleScreenLocked(n);
                }
            } else {
                m_displayEngine->setAllScreensLocked(params.value(QStringLiteral("locked")).toBool(true));
            }
            return okResp(buildDisplaysStateJson());
        }

        if (c == QLatin1String("display.toggleLocked")) {
            m_displayEngine->toggleScreenLocked(screen);
        } else {
            m_displayEngine->setScreenLocked(screen, params.value(QStringLiteral("locked")).toBool(true));
        }
        return okResp(buildDisplaysStateJson());
    }

    if (c == QLatin1String("display.blackout") || c == QLatin1String("display.restore")) {
        if (!m_displayEngine) return errResp(QStringLiteral("DisplayEngine unavailable"));
        const bool clear = (c == QLatin1String("display.blackout"));
        const QString screen = params.value(QStringLiteral("screen")).toString(QStringLiteral("all")).trimmed();
        if (screen.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0) {
            m_displayEngine->setAllScreensClear(clear, clear);
            return okResp(buildDisplaysStateJson());
        }
        if (!m_displayEngine->setScreenClearBoth(screen, clear, clear)) {
            return errResp(QStringLiteral("Display '%1' is locked").arg(screen));
        }
        return okResp(buildDisplaysStateJson());
    }

    if (c == QLatin1String("display.setOutputState")) {
        if (!m_screenModel) return errResp(QStringLiteral("ScreenModel unavailable"));
        const QString screen = params.value(QStringLiteral("screen")).toString().trimmed();
        const int idx = findScreenIndex(screen);
        if (idx < 0) return errResp(QStringLiteral("Screen '%1' not found").arg(screen));
        const QString st = params.value(QStringLiteral("state")).toString().trimmed().toLower();
        if (st == QLatin1String("live")) {
            m_screenModel->setScreenOutputState(idx, false, false);
        } else if (st == QLatin1String("monitor_only")) {
            m_screenModel->setScreenOutputState(idx, false, true);
        } else if (st == QLatin1String("disabled")) {
            m_screenModel->setScreenOutputState(idx, true, true);
        } else {
            return errResp(QStringLiteral("Invalid output state '%1' (expected live, monitor_only, disabled)").arg(st));
        }
        return okResp(buildDisplaysStateJson());
    }

    if (c == QLatin1String("display.identify")) {
        const QString screen = params.value(QStringLiteral("screen")).toString().trimmed();
        if (screen.isEmpty()) return errResp(QStringLiteral("Missing 'screen'"));
        if (m_webStageServer) {
            m_webStageServer->identifyScreen(screen);
        }
        if (m_screenModel && m_chromecastManager) {
            const int idx = findScreenIndex(screen);
            if (idx >= 0) {
                const ScreenConfig cfg = m_screenModel->screens().at(idx);
                for (const ChromecastTarget& t : cfg.chromecastTargets) {
                    m_chromecastManager->identifyDevice(cfg.name, t.name, t.host, t.port);
                }
            }
        }
        return okResp({{QStringLiteral("identified"), screen}});
    }

    // ── Tier 3: Global Background Media ─────────────────────────────────────
    if (c == QLatin1String("background.set") || c == QLatin1String("background.clear")) {
        const QString media = (c == QLatin1String("background.clear"))
            ? QString()
            : params.value(QStringLiteral("media")).toString().trimmed();
        if (m_showModel && m_showModel->activeDeck()) {
            m_showModel->activeDeck()->setGlobalBackgroundMedia(media);
        } else if (m_displayEngine) {
            m_displayEngine->setGlobalBackgroundMedia(media);
        }
        return okResp(buildShowStateJson());
    }

    return errResp(QStringLiteral("Unknown command '%1'").arg(c));
}

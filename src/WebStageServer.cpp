#include "../inc/WebStageServer.h"
#include "../inc/FontFileResolver.h"
#include "../inc/Library.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QUrl>
#include <QUrlQuery>
#include <QtEndian>
#include <algorithm>
#include <cstring>

namespace {
constexpr int kWsPingIntervalMs = 20000;
constexpr int kPeriodicResyncMs = 5 * 60 * 1000;
constexpr qint64 kLanIpCacheTtlMs = 5000;
constexpr qsizetype kMaxHttpHeaderBytes = 16384;
constexpr quint64 kMaxWsPayloadBytes = 256 * 1024;
constexpr qint64 kMaxClientWriteBufferBytes = 2 * 1024 * 1024; // 2 MiB backpressure cap
} // namespace

WebStageServer::WebStageServer(QObject* parent)
    : QObject(parent)
{
    m_fontPaceTimer = new QTimer(this);
    m_fontPaceTimer->setInterval(20);
    connect(m_fontPaceTimer, &QTimer::timeout, this, &WebStageServer::onFontPaceTick);

    m_wsPingTimer = new QTimer(this);
    m_wsPingTimer->setInterval(kWsPingIntervalMs);
    connect(m_wsPingTimer, &QTimer::timeout, this, &WebStageServer::onWsPingTick);

    m_periodicResyncTimer = new QTimer(this);
    m_periodicResyncTimer->setInterval(kPeriodicResyncMs);
    connect(m_periodicResyncTimer, &QTimer::timeout, this, &WebStageServer::onPeriodicResyncTick);
}

WebStageServer::~WebStageServer() {
    stop();
}

QString WebStageServer::normalizeScreenKey(const QString& screenName) {
    return screenName.trimmed().toLower();
}

QByteArray WebStageServer::computeWebSocketAcceptKey(const QByteArray& clientKey) {
    static const QByteArray kGuid = QByteArrayLiteral("258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    const QByteArray digest = QCryptographicHash::hash(clientKey.trimmed() + kGuid, QCryptographicHash::Sha1);
    return digest.toBase64();
}

QByteArray WebStageServer::encodeWebSocketFrame(quint8 opcode, const QByteArray& payload) {
    QByteArray frame;
    const quint64 len = static_cast<quint64>(payload.size());
    frame.reserve(10 + payload.size());

    // FIN = 1, RSV = 0, opcode (lower 4 bits)
    frame.append(static_cast<char>(0x80 | (opcode & 0x0F)));

    if (len <= 125) {
        frame.append(static_cast<char>(len));
    } else if (len <= 65535) {
        frame.append(static_cast<char>(126));
        char lenBytes[2];
        qToBigEndian<quint16>(static_cast<quint16>(len), reinterpret_cast<uchar*>(lenBytes));
        frame.append(lenBytes, 2);
    } else {
        frame.append(static_cast<char>(127));
        char lenBytes[8];
        qToBigEndian<quint64>(len, reinterpret_cast<uchar*>(lenBytes));
        frame.append(lenBytes, 8);
    }

    frame.append(payload);
    return frame;
}

QString WebStageServer::primaryLanIp() const {
    if (m_lanIpCacheTimer.isValid() && m_lanIpCacheTimer.elapsed() < kLanIpCacheTtlMs && !m_cachedLanIp.isEmpty()) {
        return m_cachedLanIp;
    }

    QString fallbackIp;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : ifaces) {
        if (!iface.isValid()) continue;
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) ||
            !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString name = iface.name().toLower();
        const bool isVirtualBridge =
            name.startsWith(QLatin1String("virbr")) ||
            name.startsWith(QLatin1String("docker")) ||
            name.startsWith(QLatin1String("veth")) ||
            name.startsWith(QLatin1String("podman")) ||
            name.startsWith(QLatin1String("utun")) ||
            name.startsWith(QLatin1String("awdl"));

        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol || addr.isLoopback() || addr.isLinkLocal()) {
                continue;
            }
            const QString ipStr = addr.toString();
            if (!isVirtualBridge) {
                m_cachedLanIp = ipStr;
                m_lanIpCacheTimer.restart();
                return m_cachedLanIp;
            }
            if (fallbackIp.isEmpty()) {
                fallbackIp = ipStr;
            }
        }
    }
    m_cachedLanIp = fallbackIp.isEmpty() ? QStringLiteral("127.0.0.1") : fallbackIp;
    m_lanIpCacheTimer.restart();
    return m_cachedLanIp;
}

QString WebStageServer::screenUrl(const QString& screenName) const {
    const QString ip = primaryLanIp();
    const int activePort = port();
    const QString encodedScreen = QString::fromUtf8(QUrl::toPercentEncoding(screenName));
    return QStringLiteral("http://%1:%2/?screen=%3").arg(ip).arg(activePort).arg(encodedScreen);
}

int WebStageServer::connectedClientCount(const QString& screenName) const {
    const QString key = normalizeScreenKey(screenName);
    int count = 0;
    for (const ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && conn->screenKey == key) {
            ++count;
        }
    }
    return count;
}

void WebStageServer::copyUrlToClipboard(const QString& screenName) const {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(screenUrl(screenName));
    }
}

bool WebStageServer::start(int targetPort) {
    if (m_server && m_server->isListening()) {
        if (targetPort == 0 || static_cast<int>(m_server->serverPort()) == targetPort) {
            return true;
        }
        stop();
    }

    m_port = (targetPort >= 0 && targetPort <= 65535) ? targetPort : kDefaultPort;
    m_lastError.clear();

    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &WebStageServer::onNewConnection);
    }

    if (!m_server->listen(QHostAddress::AnyIPv4, static_cast<quint16>(m_port))) {
        m_lastError = m_server->errorString();
        emit serverStateChanged();
        return false;
    }

    m_lanIpCacheTimer.invalidate();
    updateClientTimers();
    emit serverStateChanged();
    return true;
}

void WebStageServer::updateClientTimers() {
    bool hasWsClient = false;
    bool hasPendingFonts = false;
    for (const ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket) {
            hasWsClient = true;
            if (!conn->pendingFontWsFrames.isEmpty()) {
                hasPendingFonts = true;
            }
        }
    }
    if (hasWsClient && isListening()) {
        if (!m_wsPingTimer->isActive()) m_wsPingTimer->start();
        if (!m_periodicResyncTimer->isActive()) m_periodicResyncTimer->start();
    } else {
        m_wsPingTimer->stop();
        m_periodicResyncTimer->stop();
    }
    if (!hasPendingFonts) {
        m_fontPaceTimer->stop();
    }
}

void WebStageServer::stop() {
    if (!m_server && m_clients.isEmpty()) {
        return;
    }

    m_fontPaceTimer->stop();
    m_wsPingTimer->stop();
    m_periodicResyncTimer->stop();

    for (ClientConn* conn : m_clients) {
        if (conn->socket) {
            conn->socket->disconnect(this);
            if (conn->isWebSocket && conn->socket->state() == QAbstractSocket::ConnectedState) {
                conn->socket->write(encodeWebSocketFrame(0x08, QByteArray()));
                conn->socket->flush();
            }
            conn->socket->abort();
            conn->socket->deleteLater();
        }
        delete conn;
    }
    const bool hadClients = !m_clients.isEmpty();
    m_clients.clear();

    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }

    if (hadClients) {
        ++m_clientRevision;
        emit clientsChanged();
    }
    emit serverStateChanged();
}

void WebStageServer::setEnabledScreenNames(const QStringList& screenNames) {
    m_enabledScreenNames = screenNames;
}

void WebStageServer::updateScreenLayout(const QString& screenName, const StageProtocol::LayoutPayload& payload) {
    const QString key = normalizeScreenKey(screenName);
    ScreenCache& cache = m_screenCaches[key];
    cache.screenName = screenName;
    cache.layout = payload;
    cache.layoutWsFrame = encodeWebSocketFrame(0x01, payload.compactJsonUtf8);
    cache.hasLiveContent = true;

    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && conn->screenKey == key) {
            sendWebSocketFrame(conn, cache.layoutWsFrame);
            enqueueMissingFonts(conn, cache.layout.requiredFonts);
        }
    }
}

void WebStageServer::updateScreenState(const QString& screenName, const QByteArray& compactStateJsonUtf8) {
    const QString key = normalizeScreenKey(screenName);
    ScreenCache& cache = m_screenCaches[key];
    cache.screenName = screenName;
    cache.stateWsFrame = encodeWebSocketFrame(0x01, compactStateJsonUtf8);
    cache.hasLiveContent = true;

    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && conn->screenKey == key) {
            sendWebSocketFrame(conn, cache.stateWsFrame);
        }
    }
}

void WebStageServer::clearLiveScreen(const QString& screenName) {
    const QString key = normalizeScreenKey(screenName);
    auto it = m_screenCaches.find(key);
    if (it != m_screenCaches.end()) {
        it->hasLiveContent = false;
        it->layout = StageProtocol::LayoutPayload{};
        it->layoutWsFrame.clear();
        it->stateWsFrame.clear();
    }

    QJsonObject waitingMsg;
    waitingMsg[QStringLiteral("type")] = QStringLiteral("waiting");
    waitingMsg[QStringLiteral("message")] = QStringLiteral("Waiting for presentation to start...");
    const QByteArray waitingFrame = encodeWebSocketFrame(0x01, StageProtocol::serializeCompactJson(waitingMsg));

    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && conn->screenKey == key) {
            conn->pendingFontWsFrames.clear();
            sendWebSocketFrame(conn, waitingFrame);
        }
    }
}

void WebStageServer::clearLiveScreens() {
    for (auto it = m_screenCaches.begin(); it != m_screenCaches.end(); ++it) {
        it->hasLiveContent = false;
        it->layout = StageProtocol::LayoutPayload{};
        it->layoutWsFrame.clear();
        it->stateWsFrame.clear();
    }

    QJsonObject waitingMsg;
    waitingMsg[QStringLiteral("type")] = QStringLiteral("waiting");
    waitingMsg[QStringLiteral("message")] = QStringLiteral("Waiting for presentation to start...");
    const QByteArray waitingFrame = encodeWebSocketFrame(0x01, StageProtocol::serializeCompactJson(waitingMsg));

    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket) {
            conn->pendingFontWsFrames.clear();
            sendWebSocketFrame(conn, waitingFrame);
        }
    }
}

void WebStageServer::identifyScreen(const QString& screenName) {
    const QString key = normalizeScreenKey(screenName);
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("identify");
    msg[QStringLiteral("screenName")] = screenName;
    msg[QStringLiteral("deviceName")] = QStringLiteral("Web / Tablet Viewer");
    msg[QStringLiteral("host")] = primaryLanIp();
    msg[QStringLiteral("durationMs")] = 4000;
    const QByteArray frame = encodeWebSocketFrame(0x01, StageProtocol::serializeCompactJson(msg));

    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && conn->screenKey == key) {
            sendWebSocketFrame(conn, frame);
        }
    }
}

void WebStageServer::onNewConnection() {
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* sock = m_server->nextPendingConnection();
        if (!sock) continue;
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1); // TCP_NODELAY for low-latency slide updates

        auto* conn = new ClientConn();
        conn->socket = sock;
        conn->bundledFonts.insert(QStringLiteral("bebas neue"));
        m_clients.append(conn);

        connect(sock, &QIODevice::readyRead, this, [this, conn]() {
            handleClientReadyRead(conn);
        });
        connect(sock, &QAbstractSocket::disconnected, this, [this, conn]() {
            handleClientDisconnected(conn);
        });
    }
}

void WebStageServer::handleClientReadyRead(ClientConn* conn) {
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
        const QByteArray rawRequest = conn->rxBuffer.left(headerEnd + 4);
        conn->rxBuffer.remove(0, headerEnd + 4);
        handleHttpRequest(conn, rawRequest);
        // If upgraded to WebSocket, parse any trailing bytes already buffered
        if (conn->isWebSocket && !conn->rxBuffer.isEmpty()) {
            handleWebSocketFrames(conn);
        }
    } else {
        handleWebSocketFrames(conn);
    }
}

void WebStageServer::handleClientDisconnected(ClientConn* conn) {
    if (!conn) return;
    const bool wasWs = conn->isWebSocket;
    m_clients.removeAll(conn);
    if (conn->socket) {
        conn->socket->deleteLater();
        conn->socket = nullptr;
    }
    delete conn;
    if (wasWs) {
        updateClientTimers();
        ++m_clientRevision;
        emit clientsChanged();
    }
}

void WebStageServer::sendHttpResponse(QTcpSocket* sock,
                                      int statusCode,
                                      const QByteArray& statusText,
                                      const QByteArray& contentType,
                                      const QByteArray& body) {
    if (!sock) return;
    QByteArray resp;
    resp.reserve(256 + body.size());
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(statusText);
    resp.append("\r\nContent-Type: ");
    resp.append(contentType);
    resp.append("\r\nContent-Length: ");
    resp.append(QByteArray::number(body.size()));
    resp.append("\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n");
    resp.append(body);
    sock->write(resp);
    sock->flush();
    sock->disconnectFromHost();
}

void WebStageServer::handleHttpRequest(ClientConn* conn, const QByteArray& rawRequest) {
    const QList<QByteArray> lines = rawRequest.split('\n');
    if (lines.isEmpty()) {
        conn->socket->disconnectFromHost();
        return;
    }

    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() < 2) {
        sendHttpResponse(conn->socket, 400, "Bad Request", "text/plain", "Bad Request");
        return;
    }

    const QByteArray method = reqLine.at(0);
    const QUrl url = QUrl::fromEncoded(reqLine.at(1), QUrl::StrictMode);
    if (!url.isValid()) {
        sendHttpResponse(conn->socket, 400, "Bad Request", "text/plain", "Bad Request");
        return;
    }
    const QString path = url.path(QUrl::FullyDecoded);

    QHash<QByteArray, QByteArray> headers;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const qsizetype colon = line.indexOf(':');
        if (colon > 0) {
            headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
        }
    }

    // 1. WebSocket upgrade on /ws
    if (path == QLatin1String("/ws") &&
        headers.value("upgrade").toLower() == "websocket" &&
        headers.contains("sec-websocket-key")) {
        const QByteArray acceptKey = computeWebSocketAcceptKey(headers.value("sec-websocket-key"));
        QByteArray handshake;
        handshake.append("HTTP/1.1 101 Switching Protocols\r\n");
        handshake.append("Upgrade: websocket\r\n");
        handshake.append("Connection: Upgrade\r\n");
        handshake.append("Sec-WebSocket-Accept: ");
        handshake.append(acceptKey);
        handshake.append("\r\n\r\n");
        conn->socket->write(handshake);
        conn->socket->flush();

        const QUrlQuery query(url);
        QString requestedScreen = query.queryItemValue(QStringLiteral("screen"), QUrl::FullyDecoded).trimmed();
        if (requestedScreen.isEmpty()) {
            requestedScreen = m_enabledScreenNames.isEmpty() ? QStringLiteral("Stage") : m_enabledScreenNames.first();
        }

        conn->isWebSocket = true;
        conn->screenName = requestedScreen;
        conn->screenKey = normalizeScreenKey(requestedScreen);

        updateClientTimers();
        ++m_clientRevision;
        emit clientsChanged();

        pushCachedScreenToClient(conn);
        startClockSync(conn);
        return;
    }

    if (method != "GET" && method != "HEAD") {
        sendHttpResponse(conn->socket, 405, "Method Not Allowed", "text/plain", "Method Not Allowed");
        return;
    }

    // 2. JSON screen list endpoint for tablet screen-picker landing page
    if (path == QLatin1String("/api/screens")) {
        QJsonArray arr;
        for (const QString& name : m_enabledScreenNames) {
            arr.append(name);
        }
        const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("screens"), arr}}).toJson(QJsonDocument::Compact);
        sendHttpResponse(conn->socket, 200, "OK", "application/json; charset=utf-8", method == "HEAD" ? QByteArray() : body);
        return;
    }

    // 2b. Media endpoint for layout fixed background images & slide images (cached via ETag, streamed asynchronously)
    if (path.startsWith(QLatin1String("/media/"))) {
        const QString relPath = path.mid(7);
        bool invalidPath = relPath.isEmpty() ||
                           relPath.startsWith(QLatin1Char('/')) ||
                           relPath.contains(QChar(0)) ||
                           relPath.contains(QLatin1Char('\\'));
        if (!invalidPath) {
            const QStringList segments = relPath.split(QLatin1Char('/'));
            for (const QString& seg : segments) {
                if (seg == QLatin1String("..") || seg == QLatin1String(".")) {
                    invalidPath = true;
                    break;
                }
            }
        }
        if (invalidPath) {
            sendHttpResponse(conn->socket, 403, "Forbidden", "text/plain", "Forbidden");
            return;
        }

        const QDir mediaBase(Library::mediaDir());
        const QString canonicalBase = mediaBase.canonicalPath();
        const QFileInfo fi(mediaBase.filePath(relPath));
        const QString canonicalFile = fi.canonicalFilePath();
        if (canonicalBase.isEmpty() || canonicalFile.isEmpty() || !fi.exists() || !fi.isFile() ||
            !canonicalFile.startsWith(canonicalBase + QLatin1Char('/'))) {
            sendHttpResponse(conn->socket, 404, "Not Found", "text/plain", "Not Found");
            return;
        }

        const QString suffix = fi.suffix().toLower();
        QByteArray mime;
        bool isVideoAsset = false;
        if (suffix == QLatin1String("png")) mime = "image/png";
        else if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg")) mime = "image/jpeg";
        else if (suffix == QLatin1String("webp")) mime = "image/webp";
        else if (suffix == QLatin1String("bmp")) mime = "image/bmp";
        else if (suffix == QLatin1String("gif")) mime = "image/gif";
        else if (suffix == QLatin1String("mp4") || suffix == QLatin1String("m4v")) { mime = "video/mp4"; isVideoAsset = true; }
        else if (suffix == QLatin1String("webm")) { mime = "video/webm"; isVideoAsset = true; }
        else if (suffix == QLatin1String("mov")) { mime = "video/quicktime"; isVideoAsset = true; }
        else if (suffix == QLatin1String("avi")) { mime = "video/x-msvideo"; isVideoAsset = true; }
        else if (suffix == QLatin1String("mkv")) { mime = "video/x-matroska"; isVideoAsset = true; }
        else {
            sendHttpResponse(conn->socket, 415, "Unsupported Media Type", "text/plain", "Unsupported Media Type");
            return;
        }

        const qint64 kMaxMediaBytes = isVideoAsset ? (2LL * 1024 * 1024 * 1024) : (50LL * 1024 * 1024);
        if (fi.size() <= 0) {
            sendHttpResponse(conn->socket, 404, "Not Found", "text/plain", "Not Found");
            return;
        }
        if (fi.size() > kMaxMediaBytes) {
            sendHttpResponse(conn->socket, 413, "Payload Too Large", "text/plain", "Payload Too Large");
            return;
        }

        const QByteArray etag = "\"" + QByteArray::number(fi.size()) + "-" +
                                QByteArray::number(fi.lastModified().toMSecsSinceEpoch()) + "\"";
        const QByteArray ifNoneMatch = headers.value("if-none-match").trimmed();
        bool etagMatched = false;
        if (!ifNoneMatch.isEmpty() && !headers.contains("range")) {
            if (ifNoneMatch == "*") {
                etagMatched = true;
            } else {
                const QList<QByteArray> candidates = ifNoneMatch.split(',');
                for (QByteArray cand : candidates) {
                    cand = cand.trimmed();
                    if (cand.startsWith("W/")) {
                        cand = cand.mid(2).trimmed();
                    }
                    if (cand == etag) {
                        etagMatched = true;
                        break;
                    }
                }
            }
        }
        if (etagMatched) {
            QByteArray resp;
            resp.append("HTTP/1.1 304 Not Modified\r\nETag: ");
            resp.append(etag);
            resp.append("\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n");
            conn->socket->write(resp);
            conn->socket->disconnectFromHost();
            return;
        }

        auto* mediaFile = new QFile(canonicalFile, conn->socket);
        if (!mediaFile->open(QIODevice::ReadOnly)) {
            mediaFile->deleteLater();
            sendHttpResponse(conn->socket, 404, "Not Found", "text/plain", "Not Found");
            return;
        }
        const qint64 actualSize = mediaFile->size();
        if (actualSize <= 0 || actualSize > kMaxMediaBytes) {
            mediaFile->close();
            mediaFile->deleteLater();
            sendHttpResponse(conn->socket, actualSize <= 0 ? 404 : 413,
                             actualSize <= 0 ? "Not Found" : "Payload Too Large",
                             "text/plain",
                             actualSize <= 0 ? "Not Found" : "Payload Too Large");
            return;
        }

        qint64 rangeStart = 0;
        qint64 rangeEnd = actualSize - 1;
        bool isPartial = false;
        const QByteArray rangeHeader = headers.value("range").trimmed();
        if (rangeHeader.startsWith("bytes=")) {
            const QByteArray spec = rangeHeader.mid(6).split(',').first().trimmed();
            const qsizetype dash = spec.indexOf('-');
            if (dash >= 0) {
                const QByteArray startPart = spec.left(dash).trimmed();
                const QByteArray endPart = spec.mid(dash + 1).trimmed();
                bool okStart = false;
                bool okEnd = false;
                if (startPart.isEmpty() && !endPart.isEmpty()) {
                    const qint64 suffixLen = endPart.toLongLong(&okEnd);
                    if (okEnd && suffixLen > 0) {
                        rangeStart = std::max<qint64>(0, actualSize - suffixLen);
                        rangeEnd = actualSize - 1;
                        isPartial = true;
                    }
                } else if (!startPart.isEmpty()) {
                    const qint64 parsedStart = startPart.toLongLong(&okStart);
                    if (okStart && parsedStart >= 0 && parsedStart < actualSize) {
                        rangeStart = parsedStart;
                        if (!endPart.isEmpty()) {
                            const qint64 parsedEnd = endPart.toLongLong(&okEnd);
                            if (okEnd && parsedEnd >= rangeStart) {
                                rangeEnd = std::min<qint64>(actualSize - 1, parsedEnd);
                            }
                        }
                        isPartial = true;
                    } else if (okStart && parsedStart >= actualSize) {
                        mediaFile->close();
                        mediaFile->deleteLater();
                        QByteArray errHdr("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */");
                        errHdr.append(QByteArray::number(actualSize));
                        errHdr.append("\r\nConnection: close\r\n\r\n");
                        conn->socket->write(errHdr);
                        conn->socket->disconnectFromHost();
                        return;
                    }
                }
            }
        }

        if (isPartial && !mediaFile->seek(rangeStart)) {
            isPartial = false;
            rangeStart = 0;
            rangeEnd = actualSize - 1;
            mediaFile->seek(0);
        }
        const qint64 bytesToSend = (rangeEnd - rangeStart) + 1;

        QByteArray hdr;
        hdr.reserve(320);
        hdr.append(isPartial ? "HTTP/1.1 206 Partial Content\r\nContent-Type: "
                             : "HTTP/1.1 200 OK\r\nContent-Type: ");
        hdr.append(mime);
        hdr.append("\r\nAccept-Ranges: bytes\r\nContent-Length: ");
        hdr.append(QByteArray::number(bytesToSend));
        if (isPartial) {
            hdr.append("\r\nContent-Range: bytes ");
            hdr.append(QByteArray::number(rangeStart));
            hdr.append('-');
            hdr.append(QByteArray::number(rangeEnd));
            hdr.append('/');
            hdr.append(QByteArray::number(actualSize));
        }
        hdr.append("\r\nETag: ");
        hdr.append(etag);
        hdr.append("\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n");
        conn->socket->write(hdr);

        if (method == "HEAD") {
            mediaFile->close();
            mediaFile->deleteLater();
            conn->socket->disconnectFromHost();
            return;
        }

        // Stream requested byte range in 64 KB chunks driven by bytesWritten to avoid RAM spikes & UI stalls
        QTcpSocket* sock = conn->socket;
        auto remainingPtr = std::make_shared<qint64>(bytesToSend);
        auto pumpChunks = [sock, mediaFile, remainingPtr]() {
            if (!mediaFile->isOpen()) return;
            constexpr qint64 kChunkSize = 64 * 1024;
            constexpr qint64 kMaxBuffered = 256 * 1024;
            while (sock->bytesToWrite() < kMaxBuffered && *remainingPtr > 0 && !mediaFile->atEnd()) {
                const qint64 toRead = std::min<qint64>(kChunkSize, *remainingPtr);
                const QByteArray chunk = mediaFile->read(toRead);
                if (chunk.isEmpty()) break;
                if (sock->write(chunk) < 0) {
                    mediaFile->close();
                    mediaFile->deleteLater();
                    sock->abort();
                    return;
                }
                *remainingPtr -= chunk.size();
            }
            if (*remainingPtr <= 0 || mediaFile->atEnd()) {
                mediaFile->close();
                mediaFile->deleteLater();
                sock->disconnectFromHost();
            }
        };

        connect(sock, &QTcpSocket::bytesWritten, mediaFile, [pumpChunks](qint64) {
            pumpChunks();
        });
        pumpChunks();
        return;
    }

    // 3. Static files from Qt embedded resources (100% offline capable)
    QString qrcPath;
    QByteArray contentType;
    if (path == QLatin1String("/") || path == QLatin1String("/index.html")) {
        qrcPath = QStringLiteral(":/fohmedia/cast/index.html");
        contentType = "text/html; charset=utf-8";
    } else if (path == QLatin1String("/styles.css")) {
        qrcPath = QStringLiteral(":/fohmedia/cast/styles.css");
        contentType = "text/css; charset=utf-8";
    } else if (path == QLatin1String("/receiver.js")) {
        qrcPath = QStringLiteral(":/fohmedia/cast/receiver.js");
        contentType = "application/javascript; charset=utf-8";
    } else if (path == QLatin1String("/manifest.json")) {
        qrcPath = QStringLiteral(":/fohmedia/cast/manifest.json");
        contentType = "application/manifest+json; charset=utf-8";
    } else if (path == QLatin1String("/fonts/BebasNeue-Regular.ttf")) {
        qrcPath = QStringLiteral(":/fohmedia/fonts/BebasNeue-Regular.ttf");
        contentType = "font/ttf";
    } else {
        sendHttpResponse(conn->socket, 404, "Not Found", "text/plain", "Not Found");
        return;
    }

    QFile file(qrcPath);
    if (!file.open(QIODevice::ReadOnly)) {
        sendHttpResponse(conn->socket, 404, "Not Found", "text/plain", "Resource Not Found");
        return;
    }
    const QByteArray body = file.readAll();
    sendHttpResponse(conn->socket, 200, "OK", contentType, method == "HEAD" ? QByteArray() : body);
}

void WebStageServer::handleWebSocketFrames(ClientConn* conn) {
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
            conn->socket->disconnectFromHost();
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
            conn->socket->write(encodeWebSocketFrame(0x08, QByteArray()));
            conn->socket->flush();
            conn->socket->disconnectFromHost();
            return;
        }
        if (opcode == 0x09) { // Ping -> Pong
            conn->socket->write(encodeWebSocketFrame(0x0A, payload));
            continue;
        }
        if (opcode == 0x0A) { // Pong
            continue;
        }

        if (opcode == 0x01 || opcode == 0x02) {
            conn->fragOpcode = opcode;
            conn->fragBuffer = payload;
        } else if (opcode == 0x00) { // Continuation
            conn->fragBuffer.append(payload);
        } else {
            continue;
        }

        if (fin && conn->fragOpcode == 0x01) {
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(conn->fragBuffer, &err);
            conn->fragBuffer.clear();
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                handleWebSocketJson(conn, doc.object());
            }
        }
    }
}

void WebStageServer::handleWebSocketJson(ClientConn* conn, const QJsonObject& obj) {
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("hello")) {
        const QJsonArray bundled = obj.value(QStringLiteral("bundledFonts")).toArray();
        if (!bundled.isEmpty()) {
            conn->bundledFonts.clear();
            for (const QJsonValue& v : bundled) {
                conn->bundledFonts.insert(v.toString().trimmed().toLower());
            }
        }
        return;
    }

    if (type == QLatin1String("time_sync_ack")) {
        bool accepted = false;
        const bool complete = conn->clockSync.processAck(obj, QDateTime::currentMSecsSinceEpoch(), accepted);
        if (!accepted) {
            return;
        }

        if (!complete) {
            QTimer::singleShot(40, this, [this, conn]() {
                if (m_clients.contains(conn) && conn->isWebSocket) {
                    sendNextClockSyncPing(conn);
                }
            });
        } else {
            sendWebSocketJson(conn, conn->clockSync.buildAnchorMessage());
        }
    }
}

void WebStageServer::sendWebSocketFrame(ClientConn* conn, const QByteArray& preEncodedFrame) {
    if (!conn || !conn->socket || !conn->isWebSocket || preEncodedFrame.isEmpty() ||
        conn->socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    // Backpressure guard: drop frames if a slow/dead client has accumulated > 2 MiB of unsent data
    if (conn->socket->bytesToWrite() > kMaxClientWriteBufferBytes) {
        return;
    }
    conn->socket->write(preEncodedFrame);
    conn->socket->flush();
}

void WebStageServer::sendWebSocketJson(ClientConn* conn, const QJsonObject& obj) {
    sendWebSocketFrame(conn, encodeWebSocketFrame(0x01, StageProtocol::serializeCompactJson(obj)));
}

void WebStageServer::startClockSync(ClientConn* conn) {
    if (!conn) return;
    conn->clockSync.reset();
    sendNextClockSyncPing(conn);
}

void WebStageServer::sendNextClockSyncPing(ClientConn* conn) {
    if (!conn || !conn->isWebSocket) return;
    sendWebSocketJson(conn, conn->clockSync.beginNextPing(QDateTime::currentMSecsSinceEpoch()));
}

void WebStageServer::pushCachedScreenToClient(ClientConn* conn) {
    if (!conn || !conn->isWebSocket) return;
    const auto it = m_screenCaches.constFind(conn->screenKey);
    if (it != m_screenCaches.constEnd() && it->hasLiveContent) {
        if (!it->layoutWsFrame.isEmpty()) {
            sendWebSocketFrame(conn, it->layoutWsFrame);
        }
        if (!it->stateWsFrame.isEmpty()) {
            sendWebSocketFrame(conn, it->stateWsFrame);
        }
        enqueueMissingFonts(conn, it->layout.requiredFonts);
    } else {
        QJsonObject waitingMsg;
        waitingMsg[QStringLiteral("type")] = QStringLiteral("waiting");
        waitingMsg[QStringLiteral("message")] = QStringLiteral("Connected to \"%1\" — waiting for presentation...")
            .arg(conn->screenName);
        sendWebSocketJson(conn, waitingMsg);
    }
}

void WebStageServer::enqueueMissingFonts(ClientConn* conn,
                                         const QList<StageProtocol::FontSpec>& fonts) {
    if (!conn || !m_fontResolver) return;

    for (const auto& spec : fonts) {
        if (StageProtocol::isBuiltinOrGenericFont(spec.family)) continue;
        if (!spec.bold && !spec.italic && conn->bundledFonts.contains(spec.family.trimmed().toLower())) {
            continue;
        }
        const QString fontId = FontFileResolver::makeFontId(spec.family, spec.bold, spec.italic);
        if (conn->uploadedFonts.contains(fontId)) continue;

        const ResolvedFont resolved = m_fontResolver->resolveFont(spec.family, spec.bold, spec.italic);
        const QList<QByteArray> chunks = StageProtocol::buildFontChunkPayloads(resolved);
        for (const QByteArray& chunkJson : chunks) {
            conn->pendingFontWsFrames.enqueue(encodeWebSocketFrame(0x01, chunkJson));
        }
        if (!chunks.isEmpty()) {
            conn->uploadedFonts.insert(fontId);
        }
    }

    if (!conn->pendingFontWsFrames.isEmpty() && !m_fontPaceTimer->isActive()) {
        m_fontPaceTimer->start();
    }
}

void WebStageServer::onFontPaceTick() {
    bool anyRemaining = false;
    for (ClientConn* conn : m_clients) {
        if (!conn || conn->pendingFontWsFrames.isEmpty()) continue;
        if (!conn->isWebSocket || !conn->socket || conn->socket->state() != QAbstractSocket::ConnectedState) {
            conn->pendingFontWsFrames.clear();
            continue;
        }
        sendWebSocketFrame(conn, conn->pendingFontWsFrames.dequeue());
        if (!conn->pendingFontWsFrames.isEmpty()) {
            anyRemaining = true;
        }
    }
    if (!anyRemaining) {
        m_fontPaceTimer->stop();
    }
}

void WebStageServer::onWsPingTick() {
    const QByteArray pingFrame = encodeWebSocketFrame(0x09, QByteArrayLiteral("foh"));
    for (ClientConn* conn : m_clients) {
        sendWebSocketFrame(conn, pingFrame);
    }
}

void WebStageServer::onPeriodicResyncTick() {
    for (ClientConn* conn : m_clients) {
        if (conn && conn->isWebSocket && !conn->clockSync.inFlight) {
            startClockSync(conn);
        }
    }
}

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <atomic>
#include <memory>

#include "StageProtocol.h"

class FontFileResolver;

class WebStageServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isListening READ isListening NOTIFY serverStateChanged)
    Q_PROPERTY(int port READ port NOTIFY serverStateChanged)
    Q_PROPERTY(QString primaryLanIp READ primaryLanIp NOTIFY serverStateChanged)
    Q_PROPERTY(int clientRevision READ clientRevision NOTIFY clientsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY serverStateChanged)

public:
    static constexpr int kDefaultPort = 8090;

    explicit WebStageServer(QObject* parent = nullptr);
    ~WebStageServer() override;

    void setFontResolver(FontFileResolver* resolver) { m_fontResolver = resolver; }

    bool isListening() const { return m_server && m_server->isListening(); }
    int port() const { return m_server && m_server->isListening() ? static_cast<int>(m_server->serverPort()) : m_port; }
    QString primaryLanIp() const;
    int clientRevision() const { return m_clientRevision; }
    QString lastError() const { return m_lastError; }

    /// Start listening on all IPv4 interfaces on `port` (0 = ephemeral port for tests).
    bool start(int port = kDefaultPort);
    void stop();

    /// Update the set of screens that are currently web-enabled (for root screen-picker page).
    void setEnabledScreenNames(const QStringList& screenNames);

    /// Configure the maximum Web video output resolution (e.g. 1280, 1920, 2560, 3840; default 1920).
    void setMaxVideoDim(int maxDim);
    int maxVideoDim() const { return m_maxVideoDim; }

    /// Update cached layout for a screen (pre-serialized once) and broadcast 1 pre-encoded WS frame to all viewers.
    void updateScreenLayout(const QString& screenName, const StageProtocol::LayoutPayload& payload);

    /// Update cached live state for a screen (pre-serialized once) and broadcast 1 pre-encoded WS frame to all viewers.
    void updateScreenState(const QString& screenName, const QByteArray& compactStateJsonUtf8);

    /// Update cached lookahead prefetch hint list for a screen and broadcast 1 pre-encoded WS frame when changed.
    void updateScreenPrefetch(const QString& screenName, const QByteArray& compactPrefetchJsonUtf8);

    /// Notify all connected WebSocket viewers that an asynchronously transcoded/remuxed video is now cached & ready.
    void broadcastMediaReady(const QString& mediaId, const QString& rev);

    /// Clear active presentation state (tells connected browsers to return to waiting screen).
    void clearLiveScreens();
    void clearLiveScreen(const QString& screenName);

    /// QML helpers
    Q_INVOKABLE QString screenUrl(const QString& screenName) const;
    Q_INVOKABLE int connectedClientCount(const QString& screenName) const;
    Q_INVOKABLE void copyUrlToClipboard(const QString& screenName) const;
    Q_INVOKABLE void identifyScreen(const QString& screenName);

    /// Static RFC 6455 helpers (exposed for unit tests)
    static QByteArray computeWebSocketAcceptKey(const QByteArray& clientKey);
    static QByteArray encodeWebSocketFrame(quint8 opcode, const QByteArray& payload);

signals:
    void serverStateChanged();
    void clientsChanged();

private slots:
    void onNewConnection();
    void onFontPaceTick();
    void onWsPingTick();
    void onPeriodicResyncTick();

private:
    struct ScreenCache {
        QString screenName;
        StageProtocol::LayoutPayload layout;
        QByteArray layoutWsFrame;   // Pre-encoded RFC 6455 frame shared by all viewers of this screen
        QByteArray stateWsFrame;    // Pre-encoded RFC 6455 frame shared by all viewers of this screen
        QByteArray lastPrefetchJson;
        QByteArray prefetchWsFrame; // Pre-encoded RFC 6455 lookahead prefetch frame
        bool hasLiveContent = false;
    };

    struct ClientConn {
        quint64 connId = 0;
        QTcpSocket* socket = nullptr;
        bool isWebSocket = false;
        bool httpResponseInFlight = false;
        bool httpKeepAlive = false;
        QTimer* keepAliveIdleTimer = nullptr;
        QMetaObject::Connection streamBytesWrittenConn;
        std::shared_ptr<std::atomic<bool>> streamAbort;
        QString screenKey;   // lowercase screen name
        QString screenName;
        QByteArray rxBuffer;
        QByteArray fragBuffer;
        quint8 fragOpcode = 0;

        // Shared 3-sample NTP-lite clock sync tracker
        StageProtocol::ClockSyncTracker clockSync;

        QSet<QString> bundledFonts;
        QSet<QString> uploadedFonts;
        QQueue<QByteArray> pendingFontWsFrames;
    };

    void handleClientReadyRead(ClientConn* conn);
    void processBufferedHttpRequests(ClientConn* conn);
    void finishHttpResponse(ClientConn* conn, bool keepAlive);
    void handleClientDisconnected(ClientConn* conn);
    void handleHttpRequest(ClientConn* conn, const QByteArray& rawRequest);
    void startAsyncMediaStream(ClientConn* conn,
                               const QString& serveFilePath,
                               const QByteArray& mime,
                               const QByteArray& etag,
                               const QByteArray& cacheControl,
                               const QByteArray& method,
                               const QHash<QByteArray, QByteArray>& headers,
                               qint64 maxAllowedBytes,
                               bool keepAlive);
    void handleWebSocketFrames(ClientConn* conn);
    void handleWebSocketJson(ClientConn* conn, const QJsonObject& obj);

    void sendHttpResponse(ClientConn* conn,
                          int statusCode,
                          const QByteArray& statusText,
                          const QByteArray& contentType,
                          const QByteArray& body,
                          bool keepAlive = false);
    void sendWebSocketFrame(ClientConn* conn, const QByteArray& preEncodedFrame);
    void sendWebSocketJson(ClientConn* conn, const QJsonObject& obj);
    void startClockSync(ClientConn* conn);
    void sendNextClockSyncPing(ClientConn* conn);
    void pushCachedScreenToClient(ClientConn* conn);
    void enqueueMissingFonts(ClientConn* conn, const QList<StageProtocol::FontSpec>& fonts);
    void updateClientTimers();

    static QString normalizeScreenKey(const QString& screenName);

    QTcpServer* m_server = nullptr;
    FontFileResolver* m_fontResolver = nullptr;
    int m_port = kDefaultPort;
    int m_maxVideoDim = 1920;
    QString m_lastError;

    QStringList m_enabledScreenNames;
    QHash<QString, ScreenCache> m_screenCaches;
    QList<ClientConn*> m_clients;
    QHash<quint64, ClientConn*> m_clientsById;
    quint64 m_nextConnId = 0;
    int m_clientRevision = 0;

    mutable QString m_cachedLanIp;
    mutable QElapsedTimer m_lanIpCacheTimer;

    QTimer* m_fontPaceTimer = nullptr;
    QTimer* m_wsPingTimer = nullptr;
    QTimer* m_periodicResyncTimer = nullptr;
};

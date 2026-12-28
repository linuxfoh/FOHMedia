#pragma once

#include <QObject>
#include <QString>
#include <QSet>
#include <QJsonObject>
#include <QSslSocket>
#include <QTimer>

#include "CastMessageCodec.h"
#include "StageProtocol.h"

class CastV2Client : public QObject {
    Q_OBJECT

public:
    enum class State {
        Disconnected = 0,
        ConnectingTls = 1,
        LaunchingApp = 2,
        ConnectingApp = 3,
        SyncingClock = 4,
        Ready = 5,
        Error = 6
    };
    Q_ENUM(State)

    static constexpr const char* kConnectionNamespace = "urn:x-cast:com.google.cast.tp.connection";
    static constexpr const char* kHeartbeatNamespace  = "urn:x-cast:com.google.cast.tp.heartbeat";
    static constexpr const char* kReceiverNamespace   = "urn:x-cast:com.google.cast.receiver";
    static constexpr const char* kStageNamespace      = "urn:x-cast:org.fohmedia.stage";

    explicit CastV2Client(const QString& host, quint16 port, const QString& appId, QObject* parent = nullptr);
    ~CastV2Client() override;

    QString host() const { return m_host; }
    quint16 port() const { return m_port; }
    QString appId() const { return m_appId; }
    State state() const { return m_state; }
    QString stateLabel() const;
    QString lastError() const { return m_lastError; }
    double lastRttMs() const { return m_lastRttMs; }
    bool isReady() const { return m_state == State::Ready; }

    const QSet<QString>& uploadedFonts() const { return m_uploadedFonts; }
    const QSet<QString>& receiverBundledFonts() const { return m_receiverBundledFonts; }
    bool receiverSupportsChunkAck() const { return m_receiverSupportsChunkAck; }
    void markFontUploaded(const QString& fontId) { m_uploadedFonts.insert(fontId); }

    /// Begin connecting to the Chromecast, launching appId, syncing clocks, and staying connected.
    void connectToDevice();

    /// Disconnect from the Chromecast; optionally send STOP to return device to Ambient Mode.
    void disconnectFromDevice(bool sendStopToReceiver = false);

    /// Send a JSON message on our custom stage namespace to the running receiver app.
    bool sendStageMessage(const QJsonObject& payload);

    /// Fast-path: send a pre-serialized compact UTF-8 JSON payload (zero re-serialization across N devices).
    bool sendStageRawJson(const QByteArray& compactJsonUtf8);

    /// Pending unencrypted + encrypted TLS socket write buffer bytes.
    qint64 bytesToWrite() const {
        return m_socket ? (m_socket->bytesToWrite() + m_socket->encryptedBytesToWrite()) : 0;
    }

    /// Override reconnect backoff (useful for tests).
    void setReconnectEnabled(bool enabled) { m_reconnectEnabled = enabled; }

signals:
    void stateChanged(CastV2Client::State state, const QString& label, double rttMs, const QString& error);
    void readyForContent();
    void stageMessageReceived(const QJsonObject& payload);
    void socketBytesWritten(qint64 bytes);

private slots:
    void onEncrypted();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError socketError);
    void onSslErrors(const QList<QSslError>& errors);
    void onHeartbeatTick();
    void onReconnectTimeout();
    void onClockSyncRetryTimeout();
    void onPeriodicClockResync();
    void onKeepaliveTick();

private:
    void setState(State newState, const QString& error = QString());
    void sendJson(const QString& destinationId, const QString& namespaceName, const QJsonObject& obj);
    void sendRawUtf8(const QByteArray& destinationIdUtf8, const QByteArray& namespaceUtf8, const QByteArray& payloadUtf8);
    void handleCastMessage(const CastMessage& msg);
    void handleReceiverStatus(const QJsonObject& obj);
    void handleStageMessage(const QJsonObject& obj);
    void startClockSync();
    void sendNextClockSyncPing();
    void scheduleReconnect();
    void cleanupSocket();

    QString m_host;
    quint16 m_port = 8009;
    QString m_appId;
    QString m_senderId;
    QByteArray m_senderIdUtf8;

    QSslSocket* m_socket = nullptr;
    QByteArray m_readBuffer;

    State m_state = State::Disconnected;
    QString m_lastError;
    bool m_active = false;
    bool m_reconnectEnabled = true;
    int m_reconnectBackoffMs = 2000;

    int m_requestId = 0;
    bool m_launchSent = false;
    QString m_transportId;
    QByteArray m_transportIdUtf8;
    QString m_sessionId;

    QTimer* m_heartbeatTimer = nullptr;
    QTimer* m_reconnectTimer = nullptr;
    QTimer* m_clockSyncRetryTimer = nullptr;
    QTimer* m_periodicResyncTimer = nullptr;
    QTimer* m_keepaliveTimer = nullptr;
    qint64 m_lastInboundMs = 0;

    // Shared NTP-lite 3-sample clock sync state
    StageProtocol::ClockSyncTracker m_clockSync;
    int m_syncRetryAttempts = 0;
    double m_lastRttMs = -1.0;

    QSet<QString> m_uploadedFonts;
    QSet<QString> m_receiverBundledFonts;
    bool m_receiverSupportsChunkAck = false;
};

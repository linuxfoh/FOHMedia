#pragma once

#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <functional>

class DisplayEngine;
class ShowViewModel;
class SlideDeckViewModel;
class TimerManager;
class ScreenModel;
class SettingsManager;
class WebStageServer;
class ChromecastManager;
class MediaViewModel;

class ControlServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isListening READ isListening NOTIFY serverStateChanged)
    Q_PROPERTY(int port READ port NOTIFY serverStateChanged)
    Q_PROPERTY(QString bindAddress READ bindAddress NOTIFY serverStateChanged)
    Q_PROPERTY(int connectedClientCount READ connectedClientCount NOTIFY clientsChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY serverStateChanged)

public:
    static constexpr int kDefaultPort = 8091;
    static constexpr int kStopArmWindowMs = 3000;

    explicit ControlServer(QObject* parent = nullptr);
    ~ControlServer() override;

    void setDisplayEngine(DisplayEngine* engine);
    void setShowViewModel(ShowViewModel* showModel);
    void setSlideDeckViewModel(SlideDeckViewModel* deckModel);
    void setTimerManager(TimerManager* timerManager);
    void setScreenModel(ScreenModel* screenModel);
    void setSettingsManager(SettingsManager* settingsManager);
    void setWebStageServer(WebStageServer* webServer);
    void setChromecastManager(ChromecastManager* castManager);
    void setMediaModels(MediaViewModel* imageModel, MediaViewModel* videoModel);
    void setComponentColorResolver(std::function<QColor(const QString&, const QColor&)> resolver) {
        m_componentColorResolver = std::move(resolver);
    }

    bool isListening() const { return m_server && m_server->isListening(); }
    int port() const { return m_server && m_server->isListening() ? static_cast<int>(m_server->serverPort()) : m_port; }
    QString bindAddress() const;
    int connectedClientCount() const;
    QString lastError() const { return m_lastError; }
    bool isStopArmed() const { return m_stopArmed; }

    /// Start listening on 127.0.0.1 (lanAccess=false) or 0.0.0.0 (lanAccess=true). port=0 uses ephemeral port.
    bool start(int port = kDefaultPort, bool lanAccess = false, const QString& authToken = QString());
    void stop();
    void setAuthToken(const QString& authToken);

    Q_INVOKABLE void copyAuthTokenToClipboard() const;

    /// Build full state snapshot JSON (also exposed for HTTP GET /api/v1/status and unit tests).
    QJsonObject buildFullStateJson() const;

    /// Dispatch a single control command (used by both WebSocket and HTTP POST /api/v1/command).
    QJsonObject executeCommand(const QString& cmd, const QJsonObject& params, bool* outOk = nullptr);

signals:
    void serverStateChanged();
    void clientsChanged();

private slots:
    void onNewConnection();
    void onWsPingTick();
    void onStopArmTimeout();
    void flushPendingBroadcasts();

private:
    enum DirtyEventFlag : quint32 {
        DirtyNone         = 0u,
        DirtyPresentation = 1u << 0,
        DirtySlide        = 1u << 1,
        DirtyShow         = 1u << 2,
        DirtyDisplays     = 1u << 3,
        DirtyTimers       = 1u << 4,
        DirtyTransition   = 1u << 5,
        DirtyMedia        = 1u << 6
    };

    struct ClientConn {
        QTcpSocket* socket = nullptr;
        QTimer* authTimeoutTimer = nullptr;
        bool isWebSocket = false;
        bool authenticated = false;
        QByteArray rxBuffer;
        QByteArray fragBuffer;
        quint8 fragOpcode = 0;
    };

    void handleClientReadyRead(ClientConn* conn);
    void handleClientDisconnected(ClientConn* conn);
    void handleHttpRequest(ClientConn* conn, const QByteArray& headerBlock, const QByteArray& body);
    void handleWebSocketFrames(ClientConn* conn);
    void handleWebSocketMessage(ClientConn* conn, const QJsonObject& obj);

    bool hasAuthenticatedWsClients() const;
    void scheduleBroadcast(quint32 flags);
    bool isAllowedOrigin(const QByteArray& originHeader, bool hasValidNonEmptyToken) const;
    bool verifyToken(const QString& provided) const;
    static bool constantTimeEquals(const QByteArray& a, const QByteArray& b);

    void sendHttpJson(QTcpSocket* sock, int statusCode, const QByteArray& statusText, const QJsonObject& obj, const QByteArray& allowedOrigin = QByteArray());
    void sendHttpOptions(QTcpSocket* sock, const QByteArray& allowedOrigin);
    void sendWebSocketJson(ClientConn* conn, const QJsonObject& obj);
    void sendWebSocketClose(ClientConn* conn, quint16 code, const QByteArray& reason = QByteArray());
    void broadcastEvent(const QString& eventName, const QJsonObject& data);

    QJsonObject buildPresentationStateJson() const;
    QJsonObject buildSlideStateJson() const;
    QJsonObject buildShowStateJson() const;
    QJsonObject buildDisplaysStateJson() const;
    QJsonObject buildTimersStateJson() const;
    QJsonObject buildTransitionStateJson() const;
    QJsonObject buildMediaStateJson() const;

    QString resolveTimerId(const QJsonObject& params, QString* outError = nullptr) const;
    int findScreenIndex(const QString& screenName) const;
    void disarmStop(bool broadcast);

    QTcpServer* m_server = nullptr;
    int m_port = kDefaultPort;
    bool m_lanAccess = false;
    QString m_authToken;
    QString m_lastError;

    QList<ClientConn*> m_clients;
    QTimer* m_wsPingTimer = nullptr;

    bool m_stopArmed = false;
    qint64 m_stopArmedExpiresAt = 0;
    QTimer* m_stopArmTimer = nullptr;

    quint32 m_pendingBroadcastFlags = DirtyNone;
    bool m_broadcastFlushScheduled = false;

    QPointer<DisplayEngine> m_displayEngine;
    QPointer<ShowViewModel> m_showModel;
    QPointer<SlideDeckViewModel> m_deckModel;
    QPointer<TimerManager> m_timerManager;
    QPointer<ScreenModel> m_screenModel;
    QPointer<SettingsManager> m_settingsManager;
    QPointer<WebStageServer> m_webStageServer;
    QPointer<ChromecastManager> m_chromecastManager;
    QPointer<MediaViewModel> m_imageMediaModel;
    QPointer<MediaViewModel> m_videoMediaModel;
    std::function<QColor(const QString&, const QColor&)> m_componentColorResolver;
};

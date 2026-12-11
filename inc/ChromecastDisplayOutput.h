#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QTimer>

#include "CastV2Client.h"
#include "ScreenModel.h"
#include "StageProtocol.h"

class ChromecastManager;

class ChromecastDisplayOutput : public QObject {
    Q_OBJECT

public:
    explicit ChromecastDisplayOutput(const ScreenConfig& config,
                                     const QString& appId,
                                     ChromecastManager* manager,
                                     QObject* parent = nullptr);
    ~ChromecastDisplayOutput() override;

    QString screenName() const { return m_config.name; }
    QString currentLayoutName() const { return m_lastLayout.layoutName; }
    bool isRunning() const { return m_running; }
    int clientCount() const { return static_cast<int>(m_clients.size()); }
    int readyClientCount() const;

    /// Connect all assigned Chromecast targets for this logical screen.
    bool start();

    /// Disconnect all Chromecast targets (optionally sending STOP to return TVs to Ambient Mode).
    void stop(bool sendStopToReceiver = true);

    /// Broadcast a pre-serialized LayoutPayload (+ paced custom fonts) to all ready Chromecasts.
    void updateLayout(const StageProtocol::LayoutPayload& payload);

    /// Broadcast a pre-serialized compact UTF-8 state snapshot to all ready Chromecasts.
    void updateState(const QByteArray& compactStateJsonUtf8);

    /// Send an identify overlay banner to a specific target device (if connected).
    bool identifyDevice(const QString& host, quint16 port);

private:
    struct ClientEntry {
        ChromecastTarget target;
        CastV2Client* client = nullptr;
        QQueue<QByteArray> pendingFontPayloads;
    };

    void syncClientFontsAndPush(CastV2Client* client);
    void enqueueMissingFonts(ClientEntry& entry);
    void drainNextFontChunk();

    ScreenConfig m_config;
    QString m_appId;
    ChromecastManager* m_manager = nullptr;
    bool m_running = false;

    QList<ClientEntry> m_clients;
    QTimer* m_fontPaceTimer = nullptr;
    StageProtocol::LayoutPayload m_lastLayout;
    QByteArray m_lastStateUtf8;
};

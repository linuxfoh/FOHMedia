#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QTimer>
#include <memory>

#include "CastV2Client.h"
#include "ScreenModel.h"
#include "SlideLayout.h"

class ChromecastManager;

class ChromecastDisplayOutput : public QObject {
    Q_OBJECT

public:
    struct FontSpec {
        QString family;
        bool bold = false;
        bool italic = false;

        bool operator==(const FontSpec& other) const {
            return family.compare(other.family, Qt::CaseInsensitive) == 0 &&
                   bold == other.bold &&
                   italic == other.italic;
        }
    };

    explicit ChromecastDisplayOutput(const ScreenConfig& config,
                                     const QString& appId,
                                     ChromecastManager* manager,
                                     QObject* parent = nullptr);
    ~ChromecastDisplayOutput() override;

    QString screenName() const { return m_config.name; }
    QString currentLayoutName() const { return m_currentLayoutName; }
    bool isRunning() const { return m_running; }
    int clientCount() const { return static_cast<int>(m_clients.size()); }
    int readyClientCount() const;

    /// Connect all assigned Chromecast targets for this logical screen.
    bool start();

    /// Disconnect all Chromecast targets (optionally sending STOP to return TVs to Ambient Mode).
    void stop(bool sendStopToReceiver = true);

    /// Serialize and broadcast a layout update (+ any required custom fonts) to all ready clients.
    void updateLayout(const SlideLayout& layout, const QString& layoutName, bool disabled = false);

    /// Broadcast a stateless live state snapshot to all ready clients.
    void updateState(const QJsonObject& stateJson);

    /// Send an identify overlay banner to a specific target device (if connected).
    bool identifyDevice(const QString& host, quint16 port);

    /// Pure serialization helpers (exposed for unit testing).
    static QString toCssColor(const QColor& c);
    static QJsonObject buildLayoutMessage(const SlideLayout& layout,
                                          const QString& layoutName,
                                          bool disabled,
                                          QList<FontSpec>& outFonts);

private:
    struct ClientEntry {
        ChromecastTarget target;
        CastV2Client* client = nullptr;
        QQueue<QJsonObject> pendingFontChunks;
    };

    void syncClientFontsAndPush(CastV2Client* client);
    void enqueueMissingFonts(ClientEntry& entry);
    void drainNextFontChunk();
    static bool isBuiltinOrGenericFont(const QString& family);

    ScreenConfig m_config;
    QString m_appId;
    ChromecastManager* m_manager = nullptr;
    bool m_running = false;

    QList<ClientEntry> m_clients;
    QTimer* m_fontPaceTimer = nullptr;
    QString m_currentLayoutName;
    QJsonObject m_lastLayoutJson;
    QJsonObject m_lastStateJson;
    QList<FontSpec> m_requiredFonts;
};

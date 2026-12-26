#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

#include "ChromecastDiscovery.h"
#include "FontFileResolver.h"

class ChromecastDisplayOutput;
class ScreenModel;
class SettingsManager;

class ChromecastManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(ChromecastDiscovery* discoveryModel READ discoveryModel CONSTANT)
    Q_PROPERTY(int statusRevision READ statusRevision NOTIFY deviceStatusesChanged)

public:
    struct DeviceStatus {
        int state = 0; // CastV2Client::State
        QString label = QStringLiteral("Disconnected");
        double rttMs = -1.0;
        QString error;
    };

    explicit ChromecastManager(QObject* parent = nullptr);
    ~ChromecastManager() override;

    ChromecastDiscovery* discoveryModel() const { return m_discovery; }
    FontFileResolver& fontResolver() { return m_fontResolver; }
    int statusRevision() const { return m_statusRevision; }

    void setSettingsManager(SettingsManager* settings);
    SettingsManager* settingsManager() const { return m_settingsManager; }
    void setScreenModel(ScreenModel* screenModel);
    ScreenModel* screenModel() const { return m_screenModel; }

    /// Keeps lightweight background mDNS discovery active whenever non-manual Chromecast targets are configured.
    void setPassiveDiscoveryRequired(bool required);
    bool isPassiveDiscoveryRequired() const { return m_passiveDiscoveryRequired; }

    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();
    Q_INVOKABLE void refreshDiscovery();

    Q_INVOKABLE QVariantMap getDeviceStatus(const QString& host, int port = 8009) const;
    Q_INVOKABLE void identifyDevice(const QString& screenName,
                                    const QString& deviceName,
                                    const QString& host,
                                    int port = 8009);

    void updateDeviceStatus(const QString& host,
                            quint16 port,
                            int state,
                            const QString& label,
                            double rttMs,
                            const QString& error);

    void registerActiveOutput(ChromecastDisplayOutput* output);
    void unregisterActiveOutput(ChromecastDisplayOutput* output);

signals:
    void deviceStatusesChanged();

private:
    static QString makeEndpointKey(const QString& host, quint16 port);

    ChromecastDiscovery* m_discovery = nullptr;
    FontFileResolver m_fontResolver;
    QPointer<SettingsManager> m_settingsManager;
    QPointer<ScreenModel> m_screenModel;
    bool m_uiDiscoveryActive = false;
    bool m_passiveDiscoveryRequired = false;

    QHash<QString, DeviceStatus> m_statuses;
    QList<QPointer<ChromecastDisplayOutput>> m_activeOutputs;
    int m_statusRevision = 0;
};

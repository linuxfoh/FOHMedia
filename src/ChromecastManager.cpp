#include "../inc/ChromecastManager.h"
#include "../inc/CastV2Client.h"
#include "../inc/ChromecastDisplayOutput.h"
#include "../inc/ScreenModel.h"
#include "../inc/SettingsManager.h"

#include <QJsonObject>
#include <QTimer>

ChromecastManager::ChromecastManager(QObject* parent)
    : QObject(parent)
    , m_discovery(new ChromecastDiscovery(this))
{
}

ChromecastManager::~ChromecastManager() {
    stopDiscovery();
}

void ChromecastManager::setSettingsManager(SettingsManager* settings) {
    m_settingsManager = settings;
}

void ChromecastManager::setScreenModel(ScreenModel* screenModel) {
    m_screenModel = screenModel;
}

QString ChromecastManager::makeEndpointKey(const QString& host, quint16 port) {
    return QStringLiteral("%1:%2").arg(host.trimmed().toLower()).arg(port == 0 ? 8009 : port);
}

void ChromecastManager::setPassiveDiscoveryRequired(bool required) {
    if (m_passiveDiscoveryRequired == required) return;
    m_passiveDiscoveryRequired = required;
    if (!m_discovery) return;
    if (m_passiveDiscoveryRequired) {
        if (!m_discovery->isScanning()) {
            m_discovery->start();
        }
    } else if (!m_uiDiscoveryActive) {
        m_discovery->stop();
    }
}

void ChromecastManager::startDiscovery() {
    m_uiDiscoveryActive = true;
    if (m_discovery) {
        m_discovery->start();
    }
}

void ChromecastManager::stopDiscovery() {
    m_uiDiscoveryActive = false;
    if (!m_passiveDiscoveryRequired && m_discovery) {
        m_discovery->stop();
    }
}

void ChromecastManager::refreshDiscovery() {
    if (m_discovery) {
        m_discovery->scanNow();
    }
}

void ChromecastManager::updateDeviceStatus(const QString& host,
                                           quint16 port,
                                           int state,
                                           const QString& label,
                                           double rttMs,
                                           const QString& error) {
    const QString key = makeEndpointKey(host, port);
    const auto existingIt = m_statuses.constFind(key);
    if (existingIt != m_statuses.constEnd()) {
        const DeviceStatus& prev = existingIt.value();
        const bool sameRtt = (prev.rttMs < 0.0 && rttMs < 0.0) ||
                             (prev.rttMs >= 0.0 && rttMs >= 0.0 && qRound(prev.rttMs) == qRound(rttMs));
        if (prev.state == state &&
            prev.label == label &&
            prev.error == error &&
            sameRtt) {
            return;
        }
    }

    DeviceStatus status;
    status.state = state;
    status.label = label;
    status.rttMs = rttMs;
    status.error = error;

    m_statuses.insert(key, status);
    ++m_statusRevision;
    emit deviceStatusesChanged();
}

QVariantMap ChromecastManager::getDeviceStatus(const QString& host, int port) const {
    const QString key = makeEndpointKey(host, static_cast<quint16>(port > 0 ? port : 8009));
    const DeviceStatus status = m_statuses.value(key);

    QVariantMap map;
    map[QStringLiteral("state")] = status.state;
    map[QStringLiteral("label")] = status.label;
    map[QStringLiteral("rttMs")] = status.rttMs;
    map[QStringLiteral("error")] = status.error;
    return map;
}

void ChromecastManager::registerActiveOutput(ChromecastDisplayOutput* output) {
    if (output && !m_activeOutputs.contains(output)) {
        m_activeOutputs.append(output);
    }
}

void ChromecastManager::unregisterActiveOutput(ChromecastDisplayOutput* output) {
    m_activeOutputs.removeAll(output);
}

void ChromecastManager::identifyDevice(const QString& screenName,
                                       const QString& deviceName,
                                       const QString& host,
                                       int port) {
    QString effectiveHost = host.trimmed();
    quint16 targetPort = static_cast<quint16>(port > 0 ? port : 8009);

    // Guard against DHCP IP swaps on Identify: verify or auto-follow hardware UUID if configured
    if (m_screenModel && m_discovery && !effectiveHost.isEmpty()) {
        ChromecastTarget matchedTarget;
        bool foundTarget = false;
        for (const ScreenConfig& s : m_screenModel->screens()) {
            if (!screenName.isEmpty() && s.name.compare(screenName, Qt::CaseInsensitive) != 0) continue;
            for (const ChromecastTarget& t : s.chromecastTargets) {
                if (t.host.compare(effectiveHost, Qt::CaseInsensitive) == 0 && t.effectivePort() == targetPort) {
                    matchedTarget = t;
                    foundTarget = true;
                    break;
                }
            }
            if (foundTarget) break;
        }

        if (foundTarget && matchedTarget.hasHardwareId()) {
            const QList<DiscoveredChromecast> discovered = m_discovery->devices();
            bool foundByUuid = false;
            QString conflictingName;
            for (const auto& dev : discovered) {
                if (!ChromecastTarget::isSyntheticEndpointId(dev.id) &&
                    dev.id.compare(matchedTarget.id.trimmed(), Qt::CaseInsensitive) == 0) {
                    foundByUuid = true;
                    const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                    if (dev.host.compare(effectiveHost, Qt::CaseInsensitive) != 0 || devPort != targetPort) {
                        m_screenModel->syncChromecastTargetFromDiscovery(
                            screenName, effectiveHost, targetPort, dev.id, dev.host, devPort);
                        effectiveHost = dev.host.trimmed();
                        targetPort = devPort;
                    }
                    break;
                }
            }
            if (!foundByUuid) {
                for (const auto& dev : discovered) {
                    const quint16 devPort = (dev.port == 0 ? 8009 : dev.port);
                    if (dev.host.compare(effectiveHost, Qt::CaseInsensitive) == 0 &&
                        devPort == targetPort &&
                        !ChromecastTarget::isSyntheticEndpointId(dev.id) &&
                        dev.id.compare(matchedTarget.id.trimmed(), Qt::CaseInsensitive) != 0) {
                        conflictingName = dev.friendlyName.isEmpty() ? dev.id : dev.friendlyName;
                        break;
                    }
                }
                if (!conflictingName.isEmpty()) {
                    const QString err = QStringLiteral("IP reassigned to '%1' — re-select device in Displays")
                                            .arg(conflictingName);
                    updateDeviceStatus(effectiveHost, targetPort, static_cast<int>(CastV2Client::State::Error),
                                       QStringLiteral("Device ID Mismatch"), -1.0, err);
                    return;
                }
            }
        }
    }

    // 1. Try active presentation outputs first
    for (const auto& out : m_activeOutputs) {
        if (out && out->identifyDevice(effectiveHost, targetPort)) {
            return;
        }
    }

    // 2. Otherwise perform a temporary one-shot identify session if App ID is configured
    const QString appId = m_settingsManager ? m_settingsManager->chromecastAppId().trimmed() : QString();
    if (appId.isEmpty() || effectiveHost.isEmpty()) {
        updateDeviceStatus(effectiveHost, targetPort, static_cast<int>(CastV2Client::State::Error),
                           QStringLiteral("Configure Cast App ID in Settings"), -1.0,
                           QStringLiteral("Configure Cast App ID in Settings"));
        return;
    }

    auto* probe = new CastV2Client(effectiveHost, targetPort, appId, this);
    probe->setReconnectEnabled(false);

    connect(probe, &CastV2Client::stateChanged, this,
            [this, effectiveHost, targetPort](CastV2Client::State state, const QString& label, double rttMs, const QString& err) {
                updateDeviceStatus(effectiveHost, targetPort, static_cast<int>(state), label, rttMs, err);
            });

    connect(probe, &CastV2Client::readyForContent, probe,
            [this, probe, screenName, deviceName, effectiveHost, targetPort]() {
                QJsonObject msg;
                msg[QStringLiteral("type")] = QStringLiteral("identify");
                msg[QStringLiteral("screenName")] = screenName;
                msg[QStringLiteral("deviceName")] = deviceName.isEmpty() ? effectiveHost : deviceName;
                msg[QStringLiteral("host")] = effectiveHost;
                msg[QStringLiteral("durationMs")] = 4000;
                probe->sendStageMessage(msg);

                QTimer::singleShot(5000, probe, [this, probe, effectiveHost, targetPort]() {
                    probe->disconnectFromDevice(false);
                    updateDeviceStatus(effectiveHost, targetPort, static_cast<int>(CastV2Client::State::Disconnected),
                                       QStringLiteral("Disconnected"), -1.0, QString());
                    probe->deleteLater();
                });
            });

    // Safety cleanup if device is unreachable
    QTimer::singleShot(12000, probe, [probe]() {
        if (probe->state() != CastV2Client::State::Ready) {
            probe->disconnectFromDevice(false);
            probe->deleteLater();
        }
    });

    probe->connectToDevice();
}

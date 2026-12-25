#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QList>
#include <QJsonObject>
#include <QJsonArray>
#include <QVariant>
#include <QUuid>
#include <QtQml/qqmlregistration.h>

struct ChromecastTarget {
    QString id;
    QString name;
    QString host;
    quint16 port = 8009;
    bool isManual = false;

    static bool isSyntheticEndpointId(const QString& candidateId) {
        const QString trimmed = candidateId.trimmed();
        return trimmed.isEmpty() || trimmed.contains(QLatin1Char(':'));
    }
    bool hasHardwareId() const {
        return !isManual && !isSyntheticEndpointId(id);
    }
    quint16 effectivePort() const {
        return port == 0 ? 8009 : port;
    }

    QJsonObject toJson() const;
    static ChromecastTarget fromJson(const QJsonObject& json);
};

struct ScreenConfig {
    static constexpr int UnassignedDisplay = -1;
    static constexpr int DisabledDisplay   = -2;
    static constexpr int VirtualObsDisplay = -3;
    static constexpr int ChromecastDisplay = -4;
    static constexpr int WebDisplay        = -5;

    QString id;
    QString name;
    int hardwareDisplayIndex = UnassignedDisplay;
    int width = 1920;
    int height = 1080;
    bool isFullscreen = false;
    bool isLocked = false;
    bool monitorEnabled = true;
    bool disabled = false;
    bool presentationDisabled = false;
    bool webMirrorEnabled = false;
    QList<ChromecastTarget> chromecastTargets;

    bool isVirtualObsDisplay() const { return hardwareDisplayIndex == VirtualObsDisplay; }
    bool isChromecastDisplay() const { return hardwareDisplayIndex == ChromecastDisplay; }
    bool isWebDisplay() const { return hardwareDisplayIndex == WebDisplay; }
    bool servesWebViewers() const { return isWebDisplay() || webMirrorEnabled; }

    QJsonObject toJson() const;
    static ScreenConfig fromJson(const QJsonObject& json);
};

class ScreenModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

public:
    enum ScreenRoles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        HardwareDisplayIndexRole,
        WidthRole,
        HeightRole,
        IsFullscreenRole,
        IsLockedRole,
        MonitorEnabledRole,
        DisabledRole,
        PresentationDisabledRole,
        ChromecastTargetsRole,
        WebMirrorEnabledRole
    };

    explicit ScreenModel(QObject* parent = nullptr);
    ~ScreenModel() override = default;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    QHash<int, QByteArray> roleNames() const override;

    void setScreens(const QList<ScreenConfig>& screens);
    QList<ScreenConfig> screens() const;

    Q_INVOKABLE void addScreen(const QString& name);
    Q_INVOKABLE void removeScreen(int index);
    Q_INVOKABLE void updateScreen(int index, const QString& name, int displayIndex, int width, int height, bool isFullscreen, bool monitorEnabled, bool disabled = false, bool presentationDisabled = false);

    // Returns a list of strings for UI combobox: ["Unassigned", "Virtual Display (OBS)", "Chromecast", "Display 1 (1920x1080)", ...]
    Q_INVOKABLE QStringList getHardwareDisplays() const;

    // Maps between ScreenConfig::hardwareDisplayIndex (-1, -3, -4, 0..N-1) and the UI ComboBox index
    Q_INVOKABLE int comboIndexForHardwareDisplay(int hardwareDisplayIndex) const;
    Q_INVOKABLE int hardwareDisplayForComboIndex(int comboIndex) const;

    // Manage assigned Chromecast target devices for a logical screen (1-to-many)
    Q_INVOKABLE bool addChromecastTarget(int screenIndex,
                                         const QString& id,
                                         const QString& name,
                                         const QString& host,
                                         int port = 8009,
                                         bool isManual = false);
    Q_INVOKABLE void removeChromecastTarget(int screenIndex, int targetIndex);
    bool syncChromecastTargetFromDiscovery(const QString& screenName,
                                           const QString& oldHost,
                                           quint16 oldPort,
                                           const QString& resolvedId,
                                           const QString& newHost,
                                           quint16 newPort);
    
    // Updates the width and height of the screen to match the hardware display's native resolution
    Q_INVOKABLE void applyHardwareDisplayGeometry(int screenIndex, int hardwareDisplayIndex);

    // Batch update helpers (single dataChanged + single screensChanged)
    Q_INVOKABLE void setScreenSize(int screenIndex, int width, int height);
    Q_INVOKABLE void setScreenMode(int screenIndex, int hardwareDisplayIndex);
    Q_INVOKABLE void setScreenOutputState(int screenIndex, bool disabled, bool presentationDisabled);
    Q_INVOKABLE void setScreenDisabled(int screenIndex, bool disabled);
    Q_INVOKABLE void setScreenPresentationDisabled(int screenIndex, bool presentationDisabled);
    Q_INVOKABLE void setScreenName(int screenIndex, const QString& name);
    Q_INVOKABLE void setScreenFullscreen(int screenIndex, bool isFullscreen);
    Q_INVOKABLE void setScreenMonitorEnabled(int screenIndex, bool enabled);
    Q_INVOKABLE void setScreenWebMirrorEnabled(int screenIndex, bool enabled);

    // Snapshot of a single screen row for single-inspector UI views
    Q_INVOKABLE QVariantMap screenAt(int screenIndex) const;

    Q_INVOKABLE QStringList getScreenNames() const;

signals:
    void screensChanged(); // Emitted when a screen is added/removed/updated

private:
    QList<ScreenConfig> m_screens;
};

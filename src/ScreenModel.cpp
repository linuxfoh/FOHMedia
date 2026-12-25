#include "../inc/ScreenModel.h"
#include <QGuiApplication>
#include <QScreen>
#include <QJsonObject>
#include <QUuid>
#include <QVariantList>
#include <QVariantMap>

QJsonObject ChromecastTarget::toJson() const {
    QJsonObject json;
    json["id"] = id;
    json["name"] = name;
    json["host"] = host;
    json["port"] = static_cast<int>(port);
    json["isManual"] = isManual;
    return json;
}

ChromecastTarget ChromecastTarget::fromJson(const QJsonObject& json) {
    ChromecastTarget t;
    t.id = json["id"].toString();
    t.name = json["name"].toString();
    t.host = json["host"].toString().trimmed();
    const int p = json["port"].toInt(8009);
    t.port = static_cast<quint16>((p > 0 && p <= 65535) ? p : 8009);
    t.isManual = json["isManual"].toBool(false);
    if (t.id.isEmpty() && !t.host.isEmpty()) {
        t.id = QStringLiteral("%1:%2").arg(t.host).arg(t.port);
    }
    if (t.name.isEmpty()) {
        t.name = t.host;
    }
    return t;
}

QJsonObject ScreenConfig::toJson() const {
    QJsonObject json;
    json["id"] = id;
    json["name"] = name;
    json["hardwareDisplayIndex"] = hardwareDisplayIndex;
    json["width"] = width;
    json["height"] = height;
    json["isFullscreen"] = isFullscreen;
    json["isLocked"] = isLocked;
    json["monitorEnabled"] = monitorEnabled;
    json["disabled"] = disabled;
    json["presentationDisabled"] = presentationDisabled;
    json["webMirrorEnabled"] = webMirrorEnabled;

    QJsonArray ccArr;
    for (const auto& t : chromecastTargets) {
        ccArr.append(t.toJson());
    }
    json["chromecastTargets"] = ccArr;
    return json;
}

ScreenConfig ScreenConfig::fromJson(const QJsonObject& json) {
    ScreenConfig config;
    config.id = json["id"].toString(QUuid::createUuid().toString(QUuid::WithoutBraces));
    config.name = json["name"].toString("Unnamed Screen");
    config.hardwareDisplayIndex = json["hardwareDisplayIndex"].toInt(-1);
    config.width = json["width"].toInt(1920);
    config.height = json["height"].toInt(1080);
    config.isFullscreen = json["isFullscreen"].toBool(false);
    config.isLocked = json["isLocked"].toBool(false);
    config.monitorEnabled = json["monitorEnabled"].toBool(true);
    config.disabled = json["disabled"].toBool(false);
    config.presentationDisabled = json["presentationDisabled"].toBool(false);
    config.webMirrorEnabled = json["webMirrorEnabled"].toBool(false);
    if (json.contains("chromecastTargets") && json["chromecastTargets"].isArray()) {
        const QJsonArray arr = json["chromecastTargets"].toArray();
        for (const QJsonValue& val : arr) {
            if (val.isObject()) {
                ChromecastTarget t = ChromecastTarget::fromJson(val.toObject());
                if (!t.host.isEmpty()) {
                    config.chromecastTargets.append(t);
                }
            }
        }
    }
    // Enforce business logic on load
    if (config.disabled) {
        config.presentationDisabled = true;
    } else if (!config.presentationDisabled) {
        config.disabled = false;
    }
    return config;
}

ScreenModel::ScreenModel(QObject* parent) : QAbstractListModel(parent) {
}

int ScreenModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_screens.size());
}

QVariant ScreenModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_screens.size()) return QVariant();

    const ScreenConfig& screen = m_screens.at(index.row());

    switch (role) {
        case IdRole: return screen.id;
        case NameRole: return screen.name;
        case HardwareDisplayIndexRole: return screen.hardwareDisplayIndex;
        case WidthRole: return screen.width;
        case HeightRole: return screen.height;
        case IsFullscreenRole: return screen.isFullscreen;
        case IsLockedRole: return screen.isLocked;
        case MonitorEnabledRole: return screen.monitorEnabled;
        case DisabledRole: return screen.disabled;
        case PresentationDisabledRole: return screen.presentationDisabled;
        case ChromecastTargetsRole: {
            QVariantList list;
            for (const auto& t : screen.chromecastTargets) {
                QVariantMap m;
                m["id"] = t.id;
                m["name"] = t.name;
                m["host"] = t.host;
                m["port"] = static_cast<int>(t.port);
                m["isManual"] = t.isManual;
                list.append(m);
            }
            return list;
        }
        case WebMirrorEnabledRole: return screen.webMirrorEnabled;
    }
    return QVariant();
}

bool ScreenModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid() || index.row() >= m_screens.size()) return false;

    ScreenConfig& screen = m_screens[index.row()];
    bool changed = false;

    switch (role) {
        case NameRole:
            if (screen.name != value.toString()) {
                screen.name = value.toString();
                changed = true;
            }
            break;
        case HardwareDisplayIndexRole:
            if (screen.hardwareDisplayIndex != value.toInt()) {
                screen.hardwareDisplayIndex = value.toInt();
                changed = true;
            }
            break;
        case WidthRole:
            if (screen.width != value.toInt()) {
                screen.width = value.toInt();
                changed = true;
            }
            break;
        case HeightRole:
            if (screen.height != value.toInt()) {
                screen.height = value.toInt();
                changed = true;
            }
            break;
        case IsFullscreenRole:
            if (screen.isFullscreen != value.toBool()) {
                screen.isFullscreen = value.toBool();
                changed = true;
            }
            break;
        case MonitorEnabledRole:
            if (screen.monitorEnabled != value.toBool()) {
                screen.monitorEnabled = value.toBool();
                changed = true;
            }
            break;
        case PresentationDisabledRole:
            if (screen.presentationDisabled != value.toBool()) {
                screen.presentationDisabled = value.toBool();
                changed = true;
            }
            break;
        case DisabledRole:
            if (screen.disabled != value.toBool()) {
                screen.disabled = value.toBool();
                changed = true;
            }
            break;
        case WebMirrorEnabledRole:
            if (screen.webMirrorEnabled != value.toBool()) {
                screen.webMirrorEnabled = value.toBool();
                changed = true;
            }
            break;
    }

    if (changed) {
        emit dataChanged(index, index, {role});
        emit screensChanged();
        return true;
    }
    return false;
}

QHash<int, QByteArray> ScreenModel::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[IdRole] = "id";
    roles[NameRole] = "name";
    roles[HardwareDisplayIndexRole] = "hardwareDisplayIndex";
    roles[WidthRole] = "width";
    roles[HeightRole] = "height";
    roles[IsFullscreenRole] = "isFullscreen";
    roles[IsLockedRole] = "isLocked";
    roles[MonitorEnabledRole] = "monitorEnabled";
    roles[DisabledRole] = "disabled";
    roles[PresentationDisabledRole] = "presentationDisabled";
    roles[ChromecastTargetsRole] = "chromecastTargets";
    roles[WebMirrorEnabledRole] = "webMirrorEnabled";
    return roles;
}

void ScreenModel::setScreens(const QList<ScreenConfig>& screens) {
    beginResetModel();
    m_screens = screens;
    endResetModel();
    emit screensChanged();
}

QList<ScreenConfig> ScreenModel::screens() const {
    return m_screens;
}

void ScreenModel::addScreen(const QString& name) {
    const int insertRow = static_cast<int>(m_screens.size());
    beginInsertRows(QModelIndex(), insertRow, insertRow);
    ScreenConfig config;
    config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    config.name = name;
    m_screens.append(config);
    endInsertRows();
    emit screensChanged();
}

void ScreenModel::removeScreen(int index) {
    if (index < 0 || index >= m_screens.size()) return;
    if (m_screens[index].isLocked) return;

    beginRemoveRows(QModelIndex(), index, index);
    m_screens.removeAt(index);
    endRemoveRows();
    emit screensChanged();
}

void ScreenModel::updateScreen(int index, const QString& name, int displayIndex, int width, int height, bool isFullscreen, bool monitorEnabled, bool disabled, bool presentationDisabled) {
    if (index < 0 || index >= m_screens.size()) return;
    
    ScreenConfig& screen = m_screens[index];
    screen.name = name;
    
    screen.hardwareDisplayIndex = displayIndex;
    screen.width = width;
    screen.height = height;
    screen.isFullscreen = isFullscreen;
    screen.monitorEnabled = monitorEnabled;
    screen.disabled = disabled;
    screen.presentationDisabled = presentationDisabled;
    if (screen.disabled) {
        screen.presentationDisabled = true;
    } else if (!screen.presentationDisabled) {
        screen.disabled = false;
    }
    
    emit dataChanged(this->index(index, 0), this->index(index, 0));
    emit screensChanged();
}

QStringList ScreenModel::getHardwareDisplays() const {
    QStringList displayNames;
    displayNames << "Unassigned";            // cbIndex 0 -> hardwareDisplayIndex -1
    displayNames << "Virtual Display (OBS)"; // cbIndex 1 -> hardwareDisplayIndex -3
    displayNames << "Chromecast";            // cbIndex 2 -> hardwareDisplayIndex -4
    displayNames << "Web Display";           // cbIndex 3 -> hardwareDisplayIndex -5
    
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        QScreen* screen = screens.at(i);
        displayNames << QString("Display %1 (%2x%3)").arg(i + 1).arg(screen->geometry().width()).arg(screen->geometry().height());
    }
    return displayNames;
}

int ScreenModel::comboIndexForHardwareDisplay(int hardwareDisplayIndex) const {
    if (hardwareDisplayIndex == ScreenConfig::VirtualObsDisplay) {
        return 1;
    }
    if (hardwareDisplayIndex == ScreenConfig::ChromecastDisplay) {
        return 2;
    }
    if (hardwareDisplayIndex == ScreenConfig::WebDisplay) {
        return 3;
    }
    if (hardwareDisplayIndex >= 0) {
        const QList<QScreen*> screens = QGuiApplication::screens();
        if (hardwareDisplayIndex < screens.size()) {
            return hardwareDisplayIndex + 4;
        }
    }
    return 0; // Unassigned (-1) or out-of-range
}

int ScreenModel::hardwareDisplayForComboIndex(int comboIndex) const {
    if (comboIndex == 1) {
        return ScreenConfig::VirtualObsDisplay;
    }
    if (comboIndex == 2) {
        return ScreenConfig::ChromecastDisplay;
    }
    if (comboIndex == 3) {
        return ScreenConfig::WebDisplay;
    }
    if (comboIndex >= 4) {
        return comboIndex - 4;
    }
    return ScreenConfig::UnassignedDisplay;
}

bool ScreenModel::addChromecastTarget(int screenIndex,
                                      const QString& id,
                                      const QString& name,
                                      const QString& host,
                                      int port,
                                      bool isManual) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return false;
    const QString trimmedHost = host.trimmed();
    if (trimmedHost.isEmpty()) return false;

    const quint16 normalizedPort = static_cast<quint16>((port > 0 && port <= 65535) ? port : 8009);
    ScreenConfig& screen = m_screens[screenIndex];

    // Deduplicate by host:port
    for (auto& existing : screen.chromecastTargets) {
        if (existing.host.compare(trimmedHost, Qt::CaseInsensitive) == 0 && existing.port == normalizedPort) {
            if (!name.trimmed().isEmpty()) {
                existing.name = name.trimmed();
                emit dataChanged(this->index(screenIndex, 0), this->index(screenIndex, 0), {ChromecastTargetsRole});
                emit screensChanged();
            }
            return false;
        }
    }

    ChromecastTarget target;
    target.host = trimmedHost;
    target.port = normalizedPort;
    target.id = id.trimmed().isEmpty() ? QStringLiteral("%1:%2").arg(trimmedHost).arg(normalizedPort) : id.trimmed();
    target.name = name.trimmed().isEmpty() ? trimmedHost : name.trimmed();
    target.isManual = isManual;

    screen.chromecastTargets.append(target);
    emit dataChanged(this->index(screenIndex, 0), this->index(screenIndex, 0), {ChromecastTargetsRole});
    emit screensChanged();
    return true;
}

void ScreenModel::removeChromecastTarget(int screenIndex, int targetIndex) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    ScreenConfig& screen = m_screens[screenIndex];
    if (targetIndex < 0 || targetIndex >= screen.chromecastTargets.size()) return;

    screen.chromecastTargets.removeAt(targetIndex);
    emit dataChanged(this->index(screenIndex, 0), this->index(screenIndex, 0), {ChromecastTargetsRole});
    emit screensChanged();
}

bool ScreenModel::syncChromecastTargetFromDiscovery(const QString& screenName,
                                                    const QString& oldHost,
                                                    quint16 oldPort,
                                                    const QString& resolvedId,
                                                    const QString& newHost,
                                                    quint16 newPort) {
    const QString trimmedNewHost = newHost.trimmed();
    if (trimmedNewHost.isEmpty()) return false;
    const quint16 normOldPort = (oldPort == 0 ? 8009 : oldPort);
    const quint16 normNewPort = (newPort == 0 ? 8009 : newPort);
    const QString trimmedId = resolvedId.trimmed();
    const bool hasRealId = !ChromecastTarget::isSyntheticEndpointId(trimmedId);

    for (int sIdx = 0; sIdx < m_screens.size(); ++sIdx) {
        ScreenConfig& screen = m_screens[sIdx];
        if (!screenName.isEmpty() && screen.name.compare(screenName, Qt::CaseInsensitive) != 0) {
            continue;
        }
        for (ChromecastTarget& t : screen.chromecastTargets) {
            if (t.isManual) continue;
            const bool idMatch = hasRealId && t.hasHardwareId() &&
                                 t.id.compare(trimmedId, Qt::CaseInsensitive) == 0;
            const bool endpointMatch = !oldHost.trimmed().isEmpty() &&
                                       t.host.compare(oldHost.trimmed(), Qt::CaseInsensitive) == 0 &&
                                       t.effectivePort() == normOldPort &&
                                       (!t.hasHardwareId() || idMatch);
            if (!idMatch && !endpointMatch) continue;

            bool changed = false;
            if (t.host != trimmedNewHost) {
                t.host = trimmedNewHost;
                changed = true;
            }
            if (t.port != normNewPort) {
                t.port = normNewPort;
                changed = true;
            }
            if (hasRealId && ChromecastTarget::isSyntheticEndpointId(t.id)) {
                t.id = trimmedId;
                changed = true;
            }
            if (changed) {
                emit dataChanged(this->index(sIdx, 0), this->index(sIdx, 0), {ChromecastTargetsRole});
                emit screensChanged();
            }
            return changed;
        }
    }
    return false;
}

void ScreenModel::applyHardwareDisplayGeometry(int screenIndex, int hardwareDisplayIndex) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    if (hardwareDisplayIndex < 0) return;

    const QList<QScreen*> screens = QGuiApplication::screens();
    if (hardwareDisplayIndex < screens.size()) {
        QScreen* hwScreen = screens.at(hardwareDisplayIndex);
        setScreenSize(screenIndex, hwScreen->geometry().width(), hwScreen->geometry().height());
    }
}

void ScreenModel::setScreenSize(int screenIndex, int width, int height) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    ScreenConfig& screen = m_screens[screenIndex];
    QList<int> roles;
    if (screen.width != width) {
        screen.width = width;
        roles.append(WidthRole);
    }
    if (screen.height != height) {
        screen.height = height;
        roles.append(HeightRole);
    }
    if (!roles.isEmpty()) {
        const QModelIndex idx = this->index(screenIndex, 0);
        emit dataChanged(idx, idx, roles);
        emit screensChanged();
    }
}

void ScreenModel::setScreenMode(int screenIndex, int hardwareDisplayIndex) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    ScreenConfig& screen = m_screens[screenIndex];
    QList<int> roles;
    if (screen.hardwareDisplayIndex != hardwareDisplayIndex) {
        screen.hardwareDisplayIndex = hardwareDisplayIndex;
        roles.append(HardwareDisplayIndexRole);
    }
    if (hardwareDisplayIndex < ScreenConfig::UnassignedDisplay && screen.isFullscreen) {
        screen.isFullscreen = false;
        roles.append(IsFullscreenRole);
    }
    if (hardwareDisplayIndex >= 0) {
        const QList<QScreen*> screens = QGuiApplication::screens();
        if (hardwareDisplayIndex < screens.size()) {
            const QRect geom = screens.at(hardwareDisplayIndex)->geometry();
            if (screen.width != geom.width()) {
                screen.width = geom.width();
                roles.append(WidthRole);
            }
            if (screen.height != geom.height()) {
                screen.height = geom.height();
                roles.append(HeightRole);
            }
        }
    }
    if (!roles.isEmpty()) {
        const QModelIndex idx = this->index(screenIndex, 0);
        emit dataChanged(idx, idx, roles);
        emit screensChanged();
    }
}

void ScreenModel::setScreenOutputState(int screenIndex, bool disabled, bool presentationDisabled) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    if (disabled) {
        presentationDisabled = true;
    }
    ScreenConfig& screen = m_screens[screenIndex];
    QList<int> roles;
    if (screen.disabled != disabled) {
        screen.disabled = disabled;
        roles.append(DisabledRole);
    }
    if (screen.presentationDisabled != presentationDisabled) {
        screen.presentationDisabled = presentationDisabled;
        roles.append(PresentationDisabledRole);
    }
    if (!roles.isEmpty()) {
        const QModelIndex idx = this->index(screenIndex, 0);
        emit dataChanged(idx, idx, roles);
        emit screensChanged();
    }
}

void ScreenModel::setScreenDisabled(int screenIndex, bool disabled) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    ScreenConfig& screen = m_screens[screenIndex];
    QList<int> roles;
    if (screen.disabled != disabled) {
        screen.disabled = disabled;
        roles.append(DisabledRole);
    }
    if (disabled && !screen.presentationDisabled) {
        screen.presentationDisabled = true;
        roles.append(PresentationDisabledRole);
    }
    if (!roles.isEmpty()) {
        const QModelIndex idx = this->index(screenIndex, 0);
        emit dataChanged(idx, idx, roles);
        emit screensChanged();
    }
}

void ScreenModel::setScreenPresentationDisabled(int screenIndex, bool presentationDisabled) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    ScreenConfig& screen = m_screens[screenIndex];
    QList<int> roles;
    if (screen.presentationDisabled != presentationDisabled) {
        screen.presentationDisabled = presentationDisabled;
        roles.append(PresentationDisabledRole);
    }
    if (!presentationDisabled && screen.disabled) {
        screen.disabled = false;
        roles.append(DisabledRole);
    }
    if (!roles.isEmpty()) {
        const QModelIndex idx = this->index(screenIndex, 0);
        emit dataChanged(idx, idx, roles);
        emit screensChanged();
    }
}

void ScreenModel::setScreenName(int screenIndex, const QString& name) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    setData(this->index(screenIndex, 0), name, NameRole);
}

void ScreenModel::setScreenFullscreen(int screenIndex, bool isFullscreen) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    setData(this->index(screenIndex, 0), isFullscreen, IsFullscreenRole);
}

void ScreenModel::setScreenMonitorEnabled(int screenIndex, bool enabled) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    setData(this->index(screenIndex, 0), enabled, MonitorEnabledRole);
}

void ScreenModel::setScreenWebMirrorEnabled(int screenIndex, bool enabled) {
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return;
    setData(this->index(screenIndex, 0), enabled, WebMirrorEnabledRole);
}

QVariantMap ScreenModel::screenAt(int screenIndex) const {
    QVariantMap m;
    if (screenIndex < 0 || screenIndex >= m_screens.size()) return m;
    const ScreenConfig& s = m_screens.at(screenIndex);
    m[QStringLiteral("id")] = s.id;
    m[QStringLiteral("name")] = s.name;
    m[QStringLiteral("hardwareDisplayIndex")] = s.hardwareDisplayIndex;
    m[QStringLiteral("width")] = s.width;
    m[QStringLiteral("height")] = s.height;
    m[QStringLiteral("isFullscreen")] = s.isFullscreen;
    m[QStringLiteral("isLocked")] = s.isLocked;
    m[QStringLiteral("monitorEnabled")] = s.monitorEnabled;
    m[QStringLiteral("disabled")] = s.disabled;
    m[QStringLiteral("presentationDisabled")] = s.presentationDisabled;
    m[QStringLiteral("webMirrorEnabled")] = s.webMirrorEnabled;
    QVariantList ccList;
    ccList.reserve(s.chromecastTargets.size());
    for (const auto& t : s.chromecastTargets) {
        QVariantMap tm;
        tm[QStringLiteral("id")] = t.id;
        tm[QStringLiteral("name")] = t.name;
        tm[QStringLiteral("host")] = t.host;
        tm[QStringLiteral("port")] = static_cast<int>(t.port);
        tm[QStringLiteral("isManual")] = t.isManual;
        ccList.append(tm);
    }
    m[QStringLiteral("chromecastTargets")] = ccList;
    return m;
}

QStringList ScreenModel::getScreenNames() const {
    QStringList names;
    for (const auto& screen : m_screens) {
        names << screen.name;
    }
    return names;
}

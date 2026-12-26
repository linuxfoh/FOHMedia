#include "SettingsManager.h"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QScopeGuard>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QDebug>

namespace {
constexpr int kSaveDebounceMs = 300;
}

SettingsManager::SettingsManager(QObject* parent) : QObject(parent) {
    applyDefaults();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDebounceMs);
    connect(&m_saveTimer, &QTimer::timeout, this, &SettingsManager::saveSettings);
    if (auto* app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, &SettingsManager::flushPendingSave);
    }
}

SettingsManager::~SettingsManager() {
    flushPendingSave();
}

void SettingsManager::scheduleSave() {
    if (m_isLoading) {
        return;
    }
    m_dirty = true;
    m_saveTimer.start();
}

void SettingsManager::flushPendingSave() {
    if (m_dirty || m_saveTimer.isActive()) {
        saveSettings();
    }
}

QString SettingsManager::getSettingsFilePath() const {
    // $HOME/.config/FOHMedia/settings.json
    QString configPath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir dir(configPath);
    if (!dir.exists()) {
        dir.mkpath(".");
    }
    return dir.absoluteFilePath("settings.json");
}

void SettingsManager::applyDefaults() {
    m_globalTransition = 0;
    m_transitionType = QStringLiteral("Cut");
    m_transitionDurationMs = 0;
    m_practiceDelayMs = 273;
    m_screensJson = QJsonArray();
    m_disableHwVideo = false;
    m_disableSplash = false;
    m_hidePointer = true;
    m_activeControllers.clear();
    m_timersJson = QJsonArray();
    m_arrangementPrefix = "<YYYY>-<MM>-<DD> <LEADER-NAME>";
    m_leaderNames.clear();
    m_servicesZoom = 1.0;
    m_slideDecksZoom = 0.75;
    m_chromecastAppId = QStringLiteral("059248BC");
    m_chromecastStopOnEnd = true;
    m_chromecastMaxImageDim = 3840;
    m_chromecastImageQuality = 95;
    m_chromecastLosslessImages = false;
    m_webDisplayPort = 8090;
    m_controlServerEnabled = true;
    m_controlServerPort = 8091;
    m_controlServerLanAccess = false;
    m_controlServerAuthToken.clear();
    m_lyricsEditorFontFamily.clear();
    m_lyricsEditorFontSize = 0;
}

void SettingsManager::loadSettings() {
    QString filePath = getSettingsFilePath();
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Could not open settings file for reading:" << filePath;
        return;
    }

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    
    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "Failed to parse settings.json:" << parseError.errorString();
        return;
    }

    if (doc.isObject()) {
        m_isLoading = true;
        const auto resetLoading = qScopeGuard([this]() { m_isLoading = false; });
        QJsonObject root = doc.object();
        
        // Read timers first so any intermediate saveSettings calls don't overwrite them with empty array
        if (root.contains("timers") && root["timers"].isArray()) {
            m_timersJson = root["timers"].toArray();
        }

        if (root.contains("globalTransition")) {
            setGlobalTransition(root["globalTransition"].toInt());
        }
        if (root.contains("practiceDelayMs")) {
            setPracticeDelayMs(root["practiceDelayMs"].toInt());
        }
        if (root.contains("screens") && root["screens"].isArray()) {
            m_screensJson = root["screens"].toArray();
        }
        if (root.contains("disableHwVideo")) {
            setDisableHwVideo(root["disableHwVideo"].toBool());
        }
        if (root.contains("disableSplash")) {
            setDisableSplash(root["disableSplash"].toBool());
        }
        if (root.contains("hidePointer")) {
            setHidePointer(root["hidePointer"].toBool(true));
        }
        if (root.contains("arrangementPrefix")) {
            setArrangementPrefix(root["arrangementPrefix"].toString());
        }
        if (root.contains("servicesZoom") && root["servicesZoom"].isDouble()) {
            setServicesZoom(root["servicesZoom"].toDouble(1.0));
        }
        if (root.contains("slideDecksZoom") && root["slideDecksZoom"].isDouble()) {
            setSlideDecksZoom(root["slideDecksZoom"].toDouble(0.75));
        }
        if (root.contains("chromecastAppId")) {
            const QString loadedId = root["chromecastAppId"].toString().trimmed();
            if (!loadedId.isEmpty()) {
                setChromecastAppId(loadedId);
            }
        }
        if (root.contains("chromecastStopOnEnd")) {
            setChromecastStopOnEnd(root["chromecastStopOnEnd"].toBool(true));
        }
        if (root.contains("chromecastMaxImageDim")) {
            setChromecastMaxImageDim(root["chromecastMaxImageDim"].toInt(3840));
        }
        if (root.contains("chromecastImageQuality")) {
            setChromecastImageQuality(root["chromecastImageQuality"].toInt(95));
        }
        if (root.contains("chromecastLosslessImages")) {
            setChromecastLosslessImages(root["chromecastLosslessImages"].toBool(false));
        }
        if (root.contains("webDisplayPort")) {
            setWebDisplayPort(root["webDisplayPort"].toInt(8090));
        }
        if (root.contains("controlServerEnabled")) {
            setControlServerEnabled(root["controlServerEnabled"].toBool(true));
        }
        if (root.contains("controlServerPort")) {
            setControlServerPort(root["controlServerPort"].toInt(8091));
        }
        if (root.contains("controlServerLanAccess")) {
            setControlServerLanAccess(root["controlServerLanAccess"].toBool(false));
        }
        if (root.contains("controlServerAuthToken") && root["controlServerAuthToken"].isString()) {
            setControlServerAuthToken(root["controlServerAuthToken"].toString());
        }
        if (root.contains("lyricsEditorFontFamily") && root["lyricsEditorFontFamily"].isString()) {
            setLyricsEditorFontFamily(root["lyricsEditorFontFamily"].toString());
        }
        if (root.contains("lyricsEditorFontSize")) {
            setLyricsEditorFontSize(root["lyricsEditorFontSize"].toInt(0));
        }
        if (root.contains("transitionType") && root["transitionType"].isString()) {
            setTransitionType(root["transitionType"].toString());
        }
        if (root.contains("transitionDurationMs")) {
            setTransitionDurationMs(root["transitionDurationMs"].toInt(0));
        }
        if (root.contains("leaderNames") && root["leaderNames"].isArray()) {
            QStringList names;
            QJsonArray arr = root["leaderNames"].toArray();
            for (const QJsonValue& val : arr) {
                names.append(val.toString());
            }
            setLeaderNames(names);
        }
        auto loadColor = [&root](const QString& key, std::function<void(const QColor&)> setter) {
            if (root.contains(key)) {
                QJsonValue val = root[key];
                if (val.isString()) {
                    QColor c(val.toString());
                    if (c.isValid()) setter(c);
                }
            }
        };

        loadColor("lyricsIntroComponentColor", [this](const QColor& c){ setIntroComponentColor(c); });
        loadColor("lyricsVerseComponentColor", [this](const QColor& c){ setVerseComponentColor(c); });
        loadColor("lyricsPrechorusComponentColor", [this](const QColor& c){ setPrechorusComponentColor(c); });
        loadColor("lyricsChorusComponentColor", [this](const QColor& c){ setChorusComponentColor(c); });
        loadColor("lyricsBridgeComponentColor", [this](const QColor& c){ setBridgeComponentColor(c); });
        loadColor("lyricsTagComponentColor", [this](const QColor& c){ setTagComponentColor(c); });
        loadColor("lyricsInterludeComponentColor", [this](const QColor& c){ setInterludeComponentColor(c); });
        loadColor("lyricsRefrainComponentColor", [this](const QColor& c){ setRefrainComponentColor(c); });
        loadColor("lyricsInstrumentalComponentColor", [this](const QColor& c){ setInstrumentalComponentColor(c); });
        loadColor("lyricsVampComponentColor", [this](const QColor& c){ setVampComponentColor(c); });
        loadColor("lyricsTurnaroundComponentColor", [this](const QColor& c){ setTurnaroundComponentColor(c); });
        loadColor("lyricsPassthroughComponentColor", [this](const QColor& c){ setPassthroughComponentColor(c); });
        loadColor("lyricsEndingComponentColor", [this](const QColor& c){ setEndingComponentColor(c); });
        loadColor("lyricsOutroComponentColor", [this](const QColor& c){ setOutroComponentColor(c); });
        loadColor("lyricsBlankComponentColor", [this](const QColor& c){ setBlankComponentColor(c); });
        if (root.contains("activeControllers") && root["activeControllers"].isArray()) {
            QVariantList controllers;
            QJsonArray arr = root["activeControllers"].toArray();
            for (const QJsonValue& val : arr) {
                controllers.append(val.toVariant());
            }
            setActiveControllers(controllers);
        }
    }
    emit settingsLoaded();
}

void SettingsManager::saveSettings() {
    if (m_isLoading) {
        return;
    }
    m_saveTimer.stop();
    m_dirty = false;
    const QString filePath = getSettingsFilePath();
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Could not open settings file for writing:" << filePath;
        return;
    }

    QJsonObject root;
    root["globalTransition"] = m_globalTransition;
    root["transitionType"] = m_transitionType;
    root["transitionDurationMs"] = m_transitionDurationMs;
    root["practiceDelayMs"] = m_practiceDelayMs;
    root["screens"] = m_screensJson;
    root["disableHwVideo"] = m_disableHwVideo;
    root["disableSplash"] = m_disableSplash;
    root["hidePointer"] = m_hidePointer;
    root["arrangementPrefix"] = m_arrangementPrefix;
    root["servicesZoom"] = m_servicesZoom;
    root["slideDecksZoom"] = m_slideDecksZoom;
    root["chromecastAppId"] = m_chromecastAppId;
    root["chromecastStopOnEnd"] = m_chromecastStopOnEnd;
    root["chromecastMaxImageDim"] = m_chromecastMaxImageDim;
    root["chromecastImageQuality"] = m_chromecastImageQuality;
    root["chromecastLosslessImages"] = m_chromecastLosslessImages;
    root["webDisplayPort"] = m_webDisplayPort;
    root["controlServerEnabled"] = m_controlServerEnabled;
    root["controlServerPort"] = m_controlServerPort;
    root["controlServerLanAccess"] = m_controlServerLanAccess;
    root["controlServerAuthToken"] = m_controlServerAuthToken;
    root["lyricsEditorFontFamily"] = m_lyricsEditorFontFamily;
    root["lyricsEditorFontSize"] = m_lyricsEditorFontSize;
    QJsonArray leadersArray;
    for (const QString& name : m_leaderNames) {
        leadersArray.append(name);
    }
    root["leaderNames"] = leadersArray;
    root["lyricsIntroComponentColor"] = m_introComponentColor.name(QColor::HexArgb);
    root["lyricsVerseComponentColor"] = m_verseComponentColor.name(QColor::HexArgb);
    root["lyricsPrechorusComponentColor"] = m_prechorusComponentColor.name(QColor::HexArgb);
    root["lyricsChorusComponentColor"] = m_chorusComponentColor.name(QColor::HexArgb);
    root["lyricsBridgeComponentColor"] = m_bridgeComponentColor.name(QColor::HexArgb);
    root["lyricsTagComponentColor"] = m_tagComponentColor.name(QColor::HexArgb);
    root["lyricsInterludeComponentColor"] = m_interludeComponentColor.name(QColor::HexArgb);
    root["lyricsRefrainComponentColor"] = m_refrainComponentColor.name(QColor::HexArgb);
    root["lyricsInstrumentalComponentColor"] = m_instrumentalComponentColor.name(QColor::HexArgb);
    root["lyricsVampComponentColor"] = m_vampComponentColor.name(QColor::HexArgb);
    root["lyricsTurnaroundComponentColor"] = m_turnaroudComponentColor.name(QColor::HexArgb);
    root["lyricsPassthroughComponentColor"] = m_passthroughComponentColor.name(QColor::HexArgb);
    root["lyricsEndingComponentColor"] = m_endingComponentColor.name(QColor::HexArgb);
    root["lyricsOutroComponentColor"] = m_outroComponentColor.name(QColor::HexArgb);
    root["lyricsBlankComponentColor"] = m_blankComponentColor.name(QColor::HexArgb);

    QJsonArray controllersArray;
    for (const QVariant& var : m_activeControllers) {
        controllersArray.append(QJsonValue::fromVariant(var));
    }
    root["activeControllers"] = controllersArray;
    
    root["timers"] = m_timersJson;

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        qWarning() << "Failed writing settings file:" << filePath;
        return;
    }
    if (!file.commit()) {
        qWarning() << "Failed committing settings file:" << filePath;
    }
}

void SettingsManager::setGlobalTransition(int transition) {
    if (m_globalTransition != transition) {
        m_globalTransition = transition;
        emit globalTransitionChanged();
        scheduleSave();
    }
}

void SettingsManager::setTransitionType(const QString& type) {
    const QString trimmed = type.trimmed();
    const QString effective = trimmed.isEmpty() ? QStringLiteral("Cut") : trimmed;
    if (m_transitionType != effective) {
        m_transitionType = effective;
        emit transitionTypeChanged();
        scheduleSave();
    }
}

void SettingsManager::setTransitionDurationMs(int ms) {
    const int clamped = qBound(0, ms, 3000);
    if (m_transitionDurationMs != clamped) {
        m_transitionDurationMs = clamped;
        emit transitionDurationMsChanged();
        scheduleSave();
    }
}

void SettingsManager::selectTransitionType(const QString& type) {
    const QString trimmed = type.trimmed();
    const QString effective = trimmed.isEmpty() ? QStringLiteral("Cut") : trimmed;
    setTransitionType(effective);
    if (effective == QLatin1String("Cut")) {
        setTransitionDurationMs(0);
    } else if (m_transitionDurationMs <= 0) {
        setTransitionDurationMs(500);
    }
}

void SettingsManager::setPracticeDelayMs(int ms) {
    if (m_practiceDelayMs != ms) {
        m_practiceDelayMs = ms;
        emit practiceDelayMsChanged();
        scheduleSave();
    }
}

void SettingsManager::setScreensJson(const QJsonArray& screens) {
    if (m_screensJson != screens) {
        m_screensJson = screens;
        emit screensJsonChanged();
        scheduleSave();
    }
}

void SettingsManager::setDisableHwVideo(bool disable) {
    if (m_disableHwVideo != disable) {
        m_disableHwVideo = disable;
        emit disableHwVideoChanged();
        scheduleSave();
    }
}

void SettingsManager::setDisableSplash(bool disable) {
    if (m_disableSplash != disable) {
        m_disableSplash = disable;
        emit disableSplashChanged();
        scheduleSave();
    }
}

void SettingsManager::setHidePointer(bool hide) {
    if (m_hidePointer != hide) {
        m_hidePointer = hide;
        emit hidePointerChanged();
        scheduleSave();
    }
}

void SettingsManager::setActiveControllers(const QVariantList& controllers) {
    if (m_activeControllers != controllers) {
        m_activeControllers = controllers;
        emit activeControllersChanged();
    }
}

void SettingsManager::setTimersJson(const QJsonArray& timers) {
    if (m_timersJson != timers) {
        m_timersJson = timers;
        scheduleSave();
    }
}

void SettingsManager::setArrangementPrefix(const QString& prefix) {
    if (m_arrangementPrefix != prefix) {
        m_arrangementPrefix = prefix;
        emit arrangementPrefixChanged();
        scheduleSave();
    }
}

void SettingsManager::setLeaderNames(const QStringList& names) {
    if (m_leaderNames != names) {
        m_leaderNames = names;
        emit leaderNamesChanged();
        scheduleSave();
    }
}

void SettingsManager::setChromecastAppId(const QString& appId) {
    const QString trimmed = appId.trimmed();
    if (m_chromecastAppId != trimmed) {
        m_chromecastAppId = trimmed;
        emit chromecastAppIdChanged();
        scheduleSave();
    }
}

void SettingsManager::setChromecastStopOnEnd(bool stopOnEnd) {
    if (m_chromecastStopOnEnd != stopOnEnd) {
        m_chromecastStopOnEnd = stopOnEnd;
        emit chromecastStopOnEndChanged();
        scheduleSave();
    }
}

void SettingsManager::setChromecastMaxImageDim(int maxDim) {
    const int clamped = qBound(640, maxDim, 3840);
    if (m_chromecastMaxImageDim != clamped) {
        m_chromecastMaxImageDim = clamped;
        emit chromecastMaxImageDimChanged();
        scheduleSave();
    }
}

void SettingsManager::setChromecastImageQuality(int quality) {
    const int clamped = qBound(50, quality, 100);
    if (m_chromecastImageQuality != clamped) {
        m_chromecastImageQuality = clamped;
        emit chromecastImageQualityChanged();
        scheduleSave();
    }
}

void SettingsManager::setChromecastLosslessImages(bool lossless) {
    if (m_chromecastLosslessImages != lossless) {
        m_chromecastLosslessImages = lossless;
        emit chromecastLosslessImagesChanged();
        scheduleSave();
    }
}

void SettingsManager::setWebDisplayPort(int port) {
    const int clamped = qBound(1024, port, 65535);
    if (m_webDisplayPort != clamped) {
        m_webDisplayPort = clamped;
        emit webDisplayPortChanged();
        scheduleSave();
    }
}

void SettingsManager::setControlServerEnabled(bool enabled) {
    if (m_controlServerEnabled != enabled) {
        m_controlServerEnabled = enabled;
        emit controlServerEnabledChanged();
        scheduleSave();
    }
}

void SettingsManager::setControlServerPort(int port) {
    const int clamped = qBound(1024, port, 65535);
    if (m_controlServerPort != clamped) {
        m_controlServerPort = clamped;
        emit controlServerPortChanged();
        scheduleSave();
    }
}

void SettingsManager::setControlServerLanAccess(bool lanAccess) {
    if (m_controlServerLanAccess != lanAccess) {
        m_controlServerLanAccess = lanAccess;
        emit controlServerLanAccessChanged();
        scheduleSave();
    }
}

void SettingsManager::setControlServerAuthToken(const QString& token) {
    const QString trimmed = token.trimmed();
    if (m_controlServerAuthToken != trimmed) {
        m_controlServerAuthToken = trimmed;
        emit controlServerAuthTokenChanged();
        scheduleSave();
    }
}

QString SettingsManager::generateControlServerToken() {
    static constexpr char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
    constexpr int kAlphaLen = static_cast<int>(sizeof(kAlphabet) - 1);
    QString token;
    token.reserve(16);
    auto* rng = QRandomGenerator::system();
    for (int i = 0; i < 16; ++i) {
        token.append(QLatin1Char(kAlphabet[rng->bounded(kAlphaLen)]));
    }
    setControlServerAuthToken(token);
    return token;
}

void SettingsManager::setLyricsEditorFontFamily(const QString& family) {
    const QString trimmed = family.trimmed();
    if (m_lyricsEditorFontFamily != trimmed) {
        m_lyricsEditorFontFamily = trimmed;
        emit lyricsEditorFontFamilyChanged();
        scheduleSave();
    }
}

void SettingsManager::setLyricsEditorFontSize(int size) {
    const int normalized = (size <= 0) ? 0 : qBound(10, size, 32);
    if (m_lyricsEditorFontSize != normalized) {
        m_lyricsEditorFontSize = normalized;
        emit lyricsEditorFontSizeChanged();
        scheduleSave();
    }
}

void SettingsManager::addLeaderName(const QString& name) {
    if (!m_leaderNames.contains(name)) {
        m_leaderNames.append(name);
        emit leaderNamesChanged();
        scheduleSave();
    }
}

void SettingsManager::removeLeaderName(const QString& name) {
    if (m_leaderNames.removeOne(name)) {
        emit leaderNamesChanged();
        scheduleSave();
    }
}

void SettingsManager::setServicesZoom(double zoom) {
    const double clamped = qBound(0.5, zoom, 2.5);
    if (!qFuzzyCompare(m_servicesZoom, clamped)) {
        m_servicesZoom = clamped;
        emit servicesZoomChanged();
        scheduleSave();
    }
}

void SettingsManager::setSlideDecksZoom(double zoom) {
    const double clamped = qBound(0.5, zoom, 2.5);
    if (!qFuzzyCompare(m_slideDecksZoom, clamped)) {
        m_slideDecksZoom = clamped;
        emit slideDecksZoomChanged();
        scheduleSave();
    }
}

void SettingsManager::resetComponentColors() {
    auto assignIfChanged = [](QColor& target, const QColor& def) -> bool {
        if (target != def) {
            target = def;
            return true;
        }
        return false;
    };

    bool anyChanged = false;
    anyChanged |= assignIfChanged(m_introComponentColor, QColor("#BDB76B"));
    anyChanged |= assignIfChanged(m_verseComponentColor, QColor("#0072C6"));
    anyChanged |= assignIfChanged(m_prechorusComponentColor, QColor("#E75480"));
    anyChanged |= assignIfChanged(m_chorusComponentColor, QColor("#D8005A"));
    anyChanged |= assignIfChanged(m_bridgeComponentColor, QColor("#8A2BE2"));
    anyChanged |= assignIfChanged(m_tagComponentColor, QColor("#FF0000"));
    anyChanged |= assignIfChanged(m_interludeComponentColor, QColor("#32CD32"));
    anyChanged |= assignIfChanged(m_refrainComponentColor, QColor("#1db825"));
    anyChanged |= assignIfChanged(m_instrumentalComponentColor, QColor("#f1df2c"));
    anyChanged |= assignIfChanged(m_vampComponentColor, QColor("#32CD32"));
    anyChanged |= assignIfChanged(m_turnaroudComponentColor, QColor("#32CD32"));
    anyChanged |= assignIfChanged(m_passthroughComponentColor, QColor("#000000"));
    anyChanged |= assignIfChanged(m_endingComponentColor, QColor("#BDB76B"));
    anyChanged |= assignIfChanged(m_outroComponentColor, QColor("#777132"));
    anyChanged |= assignIfChanged(m_blankComponentColor, QColor("#000000"));

    if (anyChanged) {
        emit lyricsColorChanged();
        scheduleSave();
    }
}

// Lyrics Colors Getters and Setters
QColor SettingsManager::introComponentColor() const { return m_introComponentColor; }
void SettingsManager::setIntroComponentColor(const QColor& color) {
    if (m_introComponentColor != color) { 
        m_introComponentColor = color; 
        emit lyricsColorChanged(); 
        scheduleSave();
    }
}

QColor SettingsManager::verseComponentColor() const { return m_verseComponentColor; }
void SettingsManager::setVerseComponentColor(const QColor& color) {
    if (m_verseComponentColor != color) {
        m_verseComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}

QColor SettingsManager::prechorusComponentColor() const { return m_prechorusComponentColor; }
void SettingsManager::setPrechorusComponentColor(const QColor& color) {
    if (m_prechorusComponentColor != color) {
        m_prechorusComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::chorusComponentColor() const { return m_chorusComponentColor; }
void SettingsManager::setChorusComponentColor(const QColor& color) {
    if (m_chorusComponentColor != color) {
        m_chorusComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::bridgeComponentColor() const { return m_bridgeComponentColor; }
void SettingsManager::setBridgeComponentColor(const QColor& color) {
    if (m_bridgeComponentColor != color) {
        m_bridgeComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::tagComponentColor() const { return m_tagComponentColor; }
void SettingsManager::setTagComponentColor(const QColor& color) {
    if (m_tagComponentColor != color) {
        m_tagComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::interludeComponentColor() const { return m_interludeComponentColor; }
void SettingsManager::setInterludeComponentColor(const QColor& color) {
    if (m_interludeComponentColor != color) {
        m_interludeComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::refrainComponentColor() const { return m_refrainComponentColor; }
void SettingsManager::setRefrainComponentColor(const QColor& color) {
    if (m_refrainComponentColor != color) {
        m_refrainComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::instrumentalComponentColor() const { return m_instrumentalComponentColor; }
void SettingsManager::setInstrumentalComponentColor(const QColor& color) {
    if (m_instrumentalComponentColor != color) {
        m_instrumentalComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::vampComponentColor() const { return m_vampComponentColor; }
void SettingsManager::setVampComponentColor(const QColor& color) {
    if (m_vampComponentColor != color) {
        m_vampComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::turnaroundComponentColor() const { return m_turnaroudComponentColor; }
void SettingsManager::setTurnaroundComponentColor(const QColor& color) {
    if (m_turnaroudComponentColor != color) {
        m_turnaroudComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::passthroughComponentColor() const { return m_passthroughComponentColor; }
void SettingsManager::setPassthroughComponentColor(const QColor& color) {
    if (m_passthroughComponentColor != color) {
        m_passthroughComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::endingComponentColor() const { return m_endingComponentColor; }
void SettingsManager::setEndingComponentColor(const QColor& color) {
    if (m_endingComponentColor != color) {
        m_endingComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::outroComponentColor() const { return m_outroComponentColor; }
void SettingsManager::setOutroComponentColor(const QColor& color) {
    if (m_outroComponentColor != color) {
        m_outroComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
QColor SettingsManager::blankComponentColor() const { return m_blankComponentColor; }
void SettingsManager::setBlankComponentColor(const QColor& color) {
    if (m_blankComponentColor != color) {
        m_blankComponentColor = color;
        emit lyricsColorChanged();
        scheduleSave();
    }
}
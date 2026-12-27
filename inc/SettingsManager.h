#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QVariantList>

struct CustomComponentType {
    QString name;
    QColor color;

    bool operator==(const CustomComponentType& other) const {
        return name == other.name && color == other.color;
    }
    bool operator!=(const CustomComponentType& other) const {
        return !(*this == other);
    }
};

class SettingsManager : public QObject {
    Q_OBJECT
    
    Q_PROPERTY(int globalTransition READ globalTransition WRITE setGlobalTransition NOTIFY globalTransitionChanged)
    Q_PROPERTY(QString transitionType READ transitionType WRITE setTransitionType NOTIFY transitionTypeChanged)
    Q_PROPERTY(int transitionDurationMs READ transitionDurationMs WRITE setTransitionDurationMs NOTIFY transitionDurationMsChanged)
    Q_PROPERTY(int practiceDelayMs READ practiceDelayMs WRITE setPracticeDelayMs NOTIFY practiceDelayMsChanged)
    Q_PROPERTY(QJsonArray screensJson READ screensJson WRITE setScreensJson NOTIFY screensJsonChanged)
    Q_PROPERTY(QVariantList activeControllers READ activeControllers WRITE setActiveControllers NOTIFY activeControllersChanged)
    Q_PROPERTY(bool disableHwVideo READ disableHwVideo WRITE setDisableHwVideo NOTIFY disableHwVideoChanged)
    Q_PROPERTY(bool disableSplash READ disableSplash WRITE setDisableSplash NOTIFY disableSplashChanged)
    Q_PROPERTY(bool hidePointer READ hidePointer WRITE setHidePointer NOTIFY hidePointerChanged)
    Q_PROPERTY(QString arrangementPrefix READ arrangementPrefix WRITE setArrangementPrefix NOTIFY arrangementPrefixChanged)
    Q_PROPERTY(bool arrangementPrefixEnabled READ arrangementPrefixEnabled WRITE setArrangementPrefixEnabled NOTIFY arrangementPrefixEnabledChanged)
    Q_PROPERTY(QStringList leaderNames READ leaderNames WRITE setLeaderNames NOTIFY leaderNamesChanged)
    Q_PROPERTY(double servicesZoom READ servicesZoom WRITE setServicesZoom NOTIFY servicesZoomChanged)
    Q_PROPERTY(double slideDecksZoom READ slideDecksZoom WRITE setSlideDecksZoom NOTIFY slideDecksZoomChanged)
    Q_PROPERTY(QString chromecastAppId READ chromecastAppId WRITE setChromecastAppId NOTIFY chromecastAppIdChanged)
    Q_PROPERTY(bool chromecastStopOnEnd READ chromecastStopOnEnd WRITE setChromecastStopOnEnd NOTIFY chromecastStopOnEndChanged)
    Q_PROPERTY(int chromecastMaxImageDim READ chromecastMaxImageDim WRITE setChromecastMaxImageDim NOTIFY chromecastMaxImageDimChanged)
    Q_PROPERTY(int chromecastImageQuality READ chromecastImageQuality WRITE setChromecastImageQuality NOTIFY chromecastImageQualityChanged)
    Q_PROPERTY(bool chromecastLosslessImages READ chromecastLosslessImages WRITE setChromecastLosslessImages NOTIFY chromecastLosslessImagesChanged)
    Q_PROPERTY(int webDisplayPort READ webDisplayPort WRITE setWebDisplayPort NOTIFY webDisplayPortChanged)
    Q_PROPERTY(bool controlServerEnabled READ controlServerEnabled WRITE setControlServerEnabled NOTIFY controlServerEnabledChanged)
    Q_PROPERTY(int controlServerPort READ controlServerPort WRITE setControlServerPort NOTIFY controlServerPortChanged)
    Q_PROPERTY(bool controlServerLanAccess READ controlServerLanAccess WRITE setControlServerLanAccess NOTIFY controlServerLanAccessChanged)
    Q_PROPERTY(QString controlServerAuthToken READ controlServerAuthToken WRITE setControlServerAuthToken NOTIFY controlServerAuthTokenChanged)
    Q_PROPERTY(QString lyricsEditorFontFamily READ lyricsEditorFontFamily WRITE setLyricsEditorFontFamily NOTIFY lyricsEditorFontFamilyChanged)
    Q_PROPERTY(int lyricsEditorFontSize READ lyricsEditorFontSize WRITE setLyricsEditorFontSize NOTIFY lyricsEditorFontSizeChanged)

    // Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY activeLayoutChanged)
    Q_PROPERTY(QColor introComponentColor READ introComponentColor WRITE setIntroComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor verseComponentColor READ verseComponentColor WRITE setVerseComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor prechorusComponentColor READ prechorusComponentColor WRITE setPrechorusComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor chorusComponentColor READ chorusComponentColor WRITE setChorusComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor bridgeComponentColor READ bridgeComponentColor WRITE setBridgeComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor tagComponentColor READ tagComponentColor WRITE setTagComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor interludeComponentColor READ interludeComponentColor WRITE setInterludeComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor refrainComponentColor READ refrainComponentColor WRITE setRefrainComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor instrumentalComponentColor READ instrumentalComponentColor WRITE setInstrumentalComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor vampComponentColor READ vampComponentColor WRITE setVampComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor turnaroundComponentColor READ turnaroundComponentColor WRITE setTurnaroundComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor passthroughComponentColor READ passthroughComponentColor WRITE setPassthroughComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor endingComponentColor READ endingComponentColor WRITE setEndingComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor outroComponentColor READ outroComponentColor WRITE setOutroComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QColor blankComponentColor READ blankComponentColor WRITE setBlankComponentColor NOTIFY lyricsColorChanged)
    Q_PROPERTY(QVariantList customComponentTypes READ customComponentTypes NOTIFY customComponentTypesChanged)
    Q_PROPERTY(QStringList customComponentNames READ customComponentNames NOTIFY customComponentNamesChanged)
    Q_PROPERTY(int customComponentCount READ customComponentCount NOTIFY customComponentNamesChanged)
    Q_PROPERTY(QStringList masterComponentNames READ masterComponentNames NOTIFY customComponentNamesChanged)


public:
    explicit SettingsManager(QObject* parent = nullptr);
    ~SettingsManager() override;

    void loadSettings();
    void saveSettings();
    void flushPendingSave();
    Q_INVOKABLE void resetComponentColors();

    int globalTransition() const { return m_globalTransition; }
    void setGlobalTransition(int transition);

    QString transitionType() const { return m_transitionType; }
    void setTransitionType(const QString& type);

    int transitionDurationMs() const { return m_transitionDurationMs; }
    void setTransitionDurationMs(int ms);

    /// Updates transitionType and applies duration auto-rules:
    /// Cut -> 0 ms; non-Cut while duration is 0 ms -> 500 ms (otherwise preserves duration).
    Q_INVOKABLE void selectTransitionType(const QString& type);

    int practiceDelayMs() const { return m_practiceDelayMs; }
    void setPracticeDelayMs(int ms);

    QJsonArray screensJson() const { return m_screensJson; }
    void setScreensJson(const QJsonArray& screens);

    bool disableHwVideo() const { return m_disableHwVideo; }
    void setDisableHwVideo(bool disable);

    bool disableSplash() const { return m_disableSplash; }
    void setDisableSplash(bool disable);

    bool hidePointer() const { return m_hidePointer; }
    void setHidePointer(bool hide);

    QVariantList activeControllers() const { return m_activeControllers; }
    void setActiveControllers(const QVariantList& controllers);

    QString arrangementPrefix() const { return m_arrangementPrefix; }
    void setArrangementPrefix(const QString& prefix);

    bool arrangementPrefixEnabled() const { return m_arrangementPrefixEnabled; }
    void setArrangementPrefixEnabled(bool enabled);

    QStringList leaderNames() const { return m_leaderNames; }
    void setLeaderNames(const QStringList& names);
    Q_INVOKABLE void addLeaderName(const QString& name);
    Q_INVOKABLE void removeLeaderName(const QString& name);

    double servicesZoom() const { return m_servicesZoom; }
    void setServicesZoom(double zoom);

    double slideDecksZoom() const { return m_slideDecksZoom; }
    void setSlideDecksZoom(double zoom);

    QString chromecastAppId() const { return m_chromecastAppId; }
    void setChromecastAppId(const QString& appId);

    bool chromecastStopOnEnd() const { return m_chromecastStopOnEnd; }
    void setChromecastStopOnEnd(bool stopOnEnd);

    int chromecastMaxImageDim() const { return m_chromecastMaxImageDim; }
    void setChromecastMaxImageDim(int maxDim);

    int chromecastImageQuality() const { return m_chromecastImageQuality; }
    void setChromecastImageQuality(int quality);

    bool chromecastLosslessImages() const { return m_chromecastLosslessImages; }
    void setChromecastLosslessImages(bool lossless);

    int webDisplayPort() const { return m_webDisplayPort; }
    void setWebDisplayPort(int port);

    bool controlServerEnabled() const { return m_controlServerEnabled; }
    void setControlServerEnabled(bool enabled);

    int controlServerPort() const { return m_controlServerPort; }
    void setControlServerPort(int port);

    bool controlServerLanAccess() const { return m_controlServerLanAccess; }
    void setControlServerLanAccess(bool lanAccess);

    QString controlServerAuthToken() const { return m_controlServerAuthToken; }
    void setControlServerAuthToken(const QString& token);
    Q_INVOKABLE QString generateControlServerToken();

    QString lyricsEditorFontFamily() const { return m_lyricsEditorFontFamily; }
    void setLyricsEditorFontFamily(const QString& family);

    int lyricsEditorFontSize() const { return m_lyricsEditorFontSize; }
    void setLyricsEditorFontSize(int size);


    QJsonArray getTimersJson() const { return m_timersJson; }
    void setTimersJson(const QJsonArray& timers);

    QColor introComponentColor() const;
    void setIntroComponentColor(const QColor& color);

    QColor verseComponentColor() const;
    void setVerseComponentColor(const QColor& color);

    QColor prechorusComponentColor() const;
    void setPrechorusComponentColor(const QColor& color);

    QColor chorusComponentColor() const;
    void setChorusComponentColor(const QColor& color);

    QColor bridgeComponentColor() const;
    void setBridgeComponentColor(const QColor& color);

    QColor tagComponentColor() const;
    void setTagComponentColor(const QColor& color);

    QColor interludeComponentColor() const;
    void setInterludeComponentColor(const QColor& color);

    QColor refrainComponentColor() const;
    void setRefrainComponentColor(const QColor& color);

    QColor instrumentalComponentColor() const;
    void setInstrumentalComponentColor(const QColor& color);

    QColor vampComponentColor() const;
    void setVampComponentColor(const QColor& color);

    QColor turnaroundComponentColor() const;
    void setTurnaroundComponentColor(const QColor& color);

    QColor passthroughComponentColor() const;
    void setPassthroughComponentColor(const QColor& color);

    QColor endingComponentColor() const;
    void setEndingComponentColor(const QColor& color);

    QColor outroComponentColor() const;
    void setOutroComponentColor(const QColor& color);

    QColor blankComponentColor() const;
    void setBlankComponentColor(const QColor& color);

    QVariantList customComponentTypes() const;
    const QList<CustomComponentType>& customComponents() const { return m_customComponentTypes; }
    QStringList customComponentNames() const;
    int customComponentCount() const { return static_cast<int>(m_customComponentTypes.size()); }
    QStringList masterComponentNames() const;
    static const QStringList& defaultMasterComponentNames();
    static QString sanitizeComponentName(const QString& name);
    static bool isBuiltInComponentType(const QString& name);

    Q_INVOKABLE QColor customComponentColor(const QString& name) const;
    Q_INVOKABLE QString validateCustomComponentName(const QString& name) const;
    Q_INVOKABLE QString validateCustomComponentRename(const QString& oldName, const QString& newName) const;
    Q_INVOKABLE bool addCustomComponentType(const QString& name, const QColor& color);
    Q_INVOKABLE bool renameCustomComponentType(const QString& oldName, const QString& newName);
    Q_INVOKABLE bool setCustomComponentColor(const QString& name, const QColor& color);
    Q_INVOKABLE bool removeCustomComponentType(const QString& name);
    QColor resolveComponentColor(const QString& name, const QColor& fallbackColor) const;



signals:
    void globalTransitionChanged();
    void transitionTypeChanged();
    void transitionDurationMsChanged();
    void practiceDelayMsChanged();
    void screensJsonChanged();
    void activeControllersChanged();
    void disableHwVideoChanged();
    void disableSplashChanged();
    void hidePointerChanged();
    void arrangementPrefixChanged();
    void arrangementPrefixEnabledChanged();
    void leaderNamesChanged();
    void servicesZoomChanged();
    void slideDecksZoomChanged();
    void chromecastAppIdChanged();
    void chromecastStopOnEndChanged();
    void chromecastMaxImageDimChanged();
    void chromecastImageQualityChanged();
    void chromecastLosslessImagesChanged();
    void webDisplayPortChanged();
    void controlServerEnabledChanged();
    void controlServerPortChanged();
    void controlServerLanAccessChanged();
    void controlServerAuthTokenChanged();
    void lyricsEditorFontFamilyChanged();
    void lyricsEditorFontSizeChanged();
    void settingsLoaded();
    void lyricsColorChanged();
    void customComponentTypesChanged();
    void customComponentNamesChanged();

private:
    QString getSettingsFilePath() const;
    void applyDefaults();
    void scheduleSave();

    bool m_isLoading = false;
    bool m_dirty = false;
    QTimer m_saveTimer;
    int m_globalTransition = 0; // Legacy transition index
    QString m_transitionType = QStringLiteral("Cut");
    int m_transitionDurationMs = 0;
    int m_practiceDelayMs = 273; // Audience practice latency delay (ms)
    QJsonArray m_screensJson;
    bool m_disableHwVideo = false;
    bool m_disableSplash = false;
    bool m_hidePointer = true;
    bool m_arrangementPrefixEnabled = true;
    QVariantList m_activeControllers;
    QJsonArray m_timersJson;
    QString m_arrangementPrefix;
    QStringList m_leaderNames;
    double m_servicesZoom = 1.0;
    double m_slideDecksZoom = 0.75;
    QString m_chromecastAppId = QStringLiteral("059248BC");
    bool m_chromecastStopOnEnd = true;
    int m_chromecastMaxImageDim = 3840;
    int m_chromecastImageQuality = 95;
    bool m_chromecastLosslessImages = false;
    int m_webDisplayPort = 8090;
    bool m_controlServerEnabled = true;
    int m_controlServerPort = 8091;
    bool m_controlServerLanAccess = false;
    QString m_controlServerAuthToken;
    QString m_lyricsEditorFontFamily;
    int m_lyricsEditorFontSize = 0;

    QColor m_introComponentColor = QColor("#BDB76B");
    QColor m_verseComponentColor = QColor("#0072C6");
    QColor m_prechorusComponentColor = QColor("#E75480");
    QColor m_chorusComponentColor = QColor("#D8005A");
    QColor m_bridgeComponentColor = QColor("#8A2BE2");
    QColor m_tagComponentColor = QColor("#FF0000");
    QColor m_interludeComponentColor = QColor("#32CD32");
    QColor m_refrainComponentColor = QColor("#1db825");
    QColor m_instrumentalComponentColor = QColor("#f1df2c");
    QColor m_vampComponentColor = QColor("#32CD32");
    QColor m_turnaroudComponentColor = QColor("#32CD32");
    QColor m_passthroughComponentColor = QColor("#000000");
    QColor m_endingComponentColor = QColor("#BDB76B");
    QColor m_outroComponentColor = QColor("#777132");
    QColor m_blankComponentColor = QColor("#000000");
    QList<CustomComponentType> m_customComponentTypes;
    mutable QHash<QString, QColor> m_resolvedColorCache;
};

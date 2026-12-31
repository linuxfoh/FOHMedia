#include <QtQml/qqmlregistration.h>
#pragma once

#include <QObject>
#include <QString>
#include <QList>
#include <QPointer>
#include <QQuickView>
#include <functional>
#include <memory>

#include "../inc/SlideDeck.h"
#include "../inc/SlideLayout.h"
#include "../inc/VirtualDisplayOutput.h"
#include "../inc/ChromecastDisplayOutput.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QQuickItem>
class ScreenModel;
class ChromecastManager;
class WebStageServer;
class TimerManager;
class ShowViewModel;
class SettingsManager;
struct ScreenConfig;

struct DisplayOptions {
    int screenWidth = 1920;
    int screenHeight = 1080;
    uint32_t slideLatency = 0;
    int primaryDisplayIndex = -1; // -1 = use auto-detect logic
    int stageDisplayIndex   = -1; // -1 = use auto-detect logic, -2 = disabled
    int audienceDelayMs     = 273; // 273ms latency for main audience display (simulates SDI/switcher/LED wall)
};

class QQmlEngine;

class DisplayEngine : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool currentNextAllCaps READ currentNextAllCaps NOTIFY currentLayoutChanged)
    Q_PROPERTY(int currentNextAlignment READ currentNextAlignment NOTIFY currentLayoutChanged)

    Q_PROPERTY(QString currentLayoutName READ currentLayoutName NOTIFY currentSlideChanged)
    Q_PROPERTY(QString currentStageLayoutName READ currentStageLayoutName NOTIFY currentSlideChanged)
    Q_PROPERTY(QString currentSlideText READ currentSlideText NOTIFY currentSlideChanged)
    Q_PROPERTY(QString currentNextSlideText READ currentNextSlideText NOTIFY currentSlideChanged)

    Q_PROPERTY(int currentSlideNumber READ currentSlideNumber NOTIFY currentSlideChanged)
    Q_PROPERTY(int totalSlideCount READ totalSlideCount NOTIFY currentSlideChanged)
    Q_PROPERTY(QString currentComponentGroupName READ currentComponentGroupName NOTIFY currentSlideChanged)
    Q_PROPERTY(QString nextComponentGroupName READ nextComponentGroupName NOTIFY currentSlideChanged)
    Q_PROPERTY(int currentGroupSlideIndex READ currentGroupSlideIndex NOTIFY currentSlideChanged)
    Q_PROPERTY(int totalGroupSlideCount READ totalGroupSlideCount NOTIFY currentSlideChanged)
    Q_PROPERTY(QJsonArray minimapData READ minimapData NOTIFY currentSlideChanged)
    Q_PROPERTY(QStringList minimapTypes READ minimapTypes NOTIFY deckChanged)

    Q_PROPERTY(int audienceDelayMs READ audienceDelayMs WRITE setAudienceDelayMs NOTIFY audienceDelayMsChanged)
    Q_PROPERTY(bool hidePointer READ hidePointer WRITE setHidePointer NOTIFY hidePointerChanged)
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY isRunningChanged)
    Q_PROPERTY(QString transitionType READ transitionType WRITE setTransitionType NOTIFY transitionTypeChanged)
    Q_PROPERTY(int transitionDurationMs READ transitionDurationMs WRITE setTransitionDurationMs NOTIFY transitionDurationMsChanged)
    Q_PROPERTY(QString globalBackgroundMedia READ globalBackgroundMedia WRITE setGlobalBackgroundMedia NOTIFY globalBackgroundMediaChanged)
    Q_PROPERTY(QString globalBackgroundFitMode READ globalBackgroundFitMode WRITE setGlobalBackgroundFitMode NOTIFY globalBackgroundFitModeChanged)
    Q_PROPERTY(int screenControlsRevision READ screenControlsRevision NOTIFY screenControlsRevisionChanged)

public:
    enum class TransitionType { Cut, Dissolve, Fade, SlideLeft, SlideRight, SlideUp, SlideDown };
    Q_ENUM(TransitionType)

    struct ScreenControlState {
        bool clearForeground = false;
        bool clearBackground = false;
        bool locked = false;

        QString frozenLayoutName;
        QString frozenSlideText;
        QString frozenNextSlideText;
        QString frozenForegroundMedia;
        qint64 frozenForegroundMediaStartEpochMs = 0;
        QString frozenGlobalBackgroundMedia;
        QString frozenGlobalBackgroundFitMode = QStringLiteral("fill");
        int frozenSlideIndex = -1;
        bool frozenClearForeground = false;
        bool frozenClearBackground = false;
        QString frozenSlideCountText;
        QString frozenGroupSlideCountText;
        QString frozenComponentName;
        QString frozenNextComponentName;
        QString frozenShowProgressHtml;
        QJsonObject frozenShowProgressJson;
        QStringList frozenMinimapTypes;
        QJsonArray frozenMinimapJson;
    };

    explicit DisplayEngine(const DisplayOptions& opts, QObject* parent = nullptr);
    ~DisplayEngine() override;

    int audienceDelayMs() const { return m_audienceDelayMs; }
    void setAudienceDelayMs(int delay);

    bool hidePointer() const { return m_hidePointer; }
    void setHidePointer(bool hide);

    bool currentNextAllCaps() const;
    int currentNextAlignment() const;

    QString currentLayoutName() const;
    QString currentStageLayoutName() const;
    QString currentSlideText() const;
    QString currentNextSlideText() const;

    int currentSlideNumber() const { return m_currentSlideIndex + 1; }
    int totalSlideCount() const { return static_cast<int>(m_deck.size()); }
    QString currentComponentGroupName() const;
    QString nextComponentGroupName() const;
    int currentGroupSlideIndex() const;
    int totalGroupSlideCount() const;
    QJsonArray minimapData() const;
    QStringList minimapTypes() const { return m_minimapTypes; }

    Q_INVOKABLE QJsonArray getLayoutTimers(const QString& layoutName) const;

    bool isRunning() const { return m_running; }
    uint32_t slideLatency() const { return m_opts.slideLatency; }
    
    QString transitionType() const;
    void setTransitionType(const QString& type);
    
    int transitionDurationMs() const { return m_transitionDurationMs; }
    void setTransitionDurationMs(int duration);

    QString globalBackgroundMedia() const { return m_globalBackgroundMedia; }
    void setGlobalBackgroundMedia(const QString& media, bool updateContext = true);

    QString globalBackgroundFitMode() const { return m_globalBackgroundFitMode; }
    void setGlobalBackgroundFitMode(const QString& mode, bool updateContext = true);

    int screenControlsRevision() const { return m_screenControlsRevision; }
    Q_INVOKABLE bool isScreenForegroundCleared(const QString& screenName) const;
    Q_INVOKABLE bool isScreenBackgroundCleared(const QString& screenName) const;
    Q_INVOKABLE bool isScreenLocked(const QString& screenName) const;
    Q_INVOKABLE QVariantMap screenEffectivePreviewState(const QString& screenName) const;
    Q_INVOKABLE bool setScreenClearForeground(const QString& screenName, bool cleared);
    Q_INVOKABLE bool setScreenClearBackground(const QString& screenName, bool cleared);
    Q_INVOKABLE bool setScreenClearBoth(const QString& screenName, bool clearForeground, bool clearBackground);
    Q_INVOKABLE void setScreenLocked(const QString& screenName, bool locked);
    Q_INVOKABLE bool toggleScreenClearForeground(const QString& screenName);
    Q_INVOKABLE bool toggleScreenClearBackground(const QString& screenName);
    Q_INVOKABLE void toggleScreenLocked(const QString& screenName);
    Q_INVOKABLE void setAllScreensClear(bool clearForeground, bool clearBackground);
    Q_INVOKABLE void restoreAllScreens();
    Q_INVOKABLE void setAllScreensLocked(bool locked);
    QString currentForegroundImage() const;

    void setQmlEngine(QQmlEngine* engine);
    void setScreenModel(ScreenModel* model);
    void setChromecastManager(ChromecastManager* manager);
    void setWebStageServer(WebStageServer* server);
    void setTimerManager(TimerManager* timerManager);
    void setShowViewModel(ShowViewModel* showViewModel);
    void setSettingsManager(SettingsManager* settingsManager);
    void setComponentColorResolver(std::function<QColor(const QString&, const QColor&)> resolver) {
        m_componentColorResolver = std::move(resolver);
    }

    int activeOutputCount() const { return static_cast<int>(m_screenViews.size()); }
    int activeVirtualOutputCount() const;
    VirtualDisplayOutput* virtualOutputForScreen(const QString& screenName) const;
    int activeChromecastOutputCount() const;
    ChromecastDisplayOutput* chromecastOutputForScreen(const QString& screenName) const;
    int activeWebScreenCount() const { return static_cast<int>(m_activeWebScreens.size()); }

public slots:
    void setPrimaryDisplayIndex(int index) { m_opts.primaryDisplayIndex = index; }
    void setStageDisplayIndex(int index)   { m_opts.stageDisplayIndex = index; }

    /// Create the Qt Quick windows and start rendering
    void start();

    /// Tear down the Qt Quick windows and stop rendering
    void stop();

    /// Replace the current slide deck with new content
    void setSlidesContent(const QList<SlideData>& slides);

    /// Specify the initial slide index for the next setSlidesContent() call (-1 = last slide, >= 0 = target index)
    Q_INVOKABLE void setPendingDeckInitialSlide(int index) { m_pendingDeckInitialSlide = index; }

    /// Update the current slide deck without resetting the index (or optionally setting a new slide index)
    void updateSlidesContent(const QList<SlideData>& slides, int newSlideIndex = -1);

    /// Clear the layout cache to force reloading from disk
    Q_INVOKABLE void clearLayoutCache();

    /// Refresh a specific layout on any active Chromecast outputs (called on LayoutEditor save)
    void onLayoutSaved(const QString& layoutName);

    /// Push latest stateless snapshot (timers/setlist/colors) to all active Chromecast outputs
    void pushChromecastState();

    /// Navigation
    void advanceSlides(int count);
    void retreatSlides(int count);

    /// Jump directly to a specific slide
    void jumpToSlide(size_t index);

signals:
    void started();
    void stopped();
    void isRunningChanged();
    void slideIndexChanged(int index);
    void reachedEndOfDeck();
    void reachedBeginningOfDeck();
    void errorOccurred(const QString& errorMessage);
    void currentLayoutChanged();
    void currentSlideChanged();
    void deckChanged();
    void transitionTypeChanged();
    void transitionDurationMsChanged();
    void globalBackgroundMediaChanged();
    void globalBackgroundFitModeChanged();
    void audienceDelayMsChanged();
    void hidePointerChanged();
    void screenControlsRevisionChanged();
    void screenControlStateChanged(const QString& screenName);
    void advanceSlideRequested();
    void retreatSlideRequested();

public slots:
    void requestAdvanceSlide() { emit advanceSlideRequested(); }
    void requestRetreatSlide() { emit retreatSlideRequested(); }

private:
    struct ScreenViewInfo {
        QString screenName;
        int hardwareDisplayIndex = -1;
        QPointer<QQuickView> view;
        std::shared_ptr<VirtualDisplayOutput> virtualOutput;
        std::shared_ptr<ChromecastDisplayOutput> chromecastOutput;

        QQuickItem* rootObject() const {
            if (view && view->rootObject()) return view->rootObject();
            if (virtualOutput && virtualOutput->rootObject()) return virtualOutput->rootObject();
            return nullptr;
        }
    };

    void updateQmlContext(bool immediate = false);
    void applyAudienceUpdate();
    void applySingleScreenUpdate(const QString& screenName);
    void reconcileActiveOutputs();
    bool setScreenClearFlags(const QString& screenName, bool setFg, bool clearFg, bool setBg, bool clearBg, bool emitSignals = true);
    void setScreenLockedInternal(const QString& screenName, bool locked, bool emitSignals = true);
    QJsonObject buildShowProgressJson() const;
    QJsonArray buildMinimapJsonForTypes(const QStringList& types, int activeIdx) const;
    void applyLiveRootMetadata(QQuickItem* root) const;
    void resetUnlockedScreenClears();
    void resetAllScreenControls();
    bool hasAssociatedLayouts() const;
    bool shouldSuppressDeckBackground(const QString& screenName, const QString& layoutName) const;
    QString resolveLayoutForScreen(const QString& screenName, const SlideData& slide) const;
    QJsonObject buildChromecastStateJsonForScreen(const QString& screenName, const QJsonObject& baseState) const;
    static QString normalizeScreenKey(const QString& screenName);
    void syncTransitionPropertiesToViews();
    void rebuildMinimapTypes();
    QString resolveDefaultLayoutFile(const QString& screenName, bool defaultToStage) const;
    void updateCursorWatchTimerState();
    void syncChromecastImageConfig();
    void syncWebVideoConfig();
    void refreshForegroundVideoEpoch(bool forceRestart = false);
    void updateChromecastOutputs(bool forceLayoutRefresh = false);
    void refreshChromecastPrefetch();
    const StageProtocol::LayoutPayload& getCachedLayoutPayload(const QString& layoutName,
                                                               const QString& screenName,
                                                               const QString& deckBgMedia,
                                                               const QString& deckBgFitMode = QStringLiteral("fill")) const;
    QJsonObject buildChromecastStateJson() const;
    QString resolveLayoutForChromecastScreen(const QString& screenName, const SlideData& currentSlide) const;
    SlideLayout loadSlideLayout(const QString& layoutName) const;
    void setupView(QQuickView* view, const ScreenConfig& config, bool isStage, int screenIndex = 0);
    void updateCursorVisibility();
    bool eventFilter(QObject* watched, QEvent* event) override;

    DisplayOptions m_opts;
    bool m_running = false;
    bool m_cursorOverridden = false;
    QPointer<QQuickView> m_hoveredDisplayView;
    
    QList<SlideData> m_deck;
    QStringList m_minimapTypes;
    mutable QHash<QString, QString> m_defaultLayoutFileCache;
    mutable QHash<QString, StageProtocol::LayoutPayload> m_cachedLayoutPayloads;
    mutable quint64 m_cachedLayoutPayloadsGen = 0;
    int m_currentSlideIndex = 0;
    int m_pendingDeckInitialSlide = -2;
    int m_activeFgVideoSlideIndex = -1;
    QString m_activeFgVideoMedia;
    qint64 m_foregroundMediaStartEpochMs = 0;
    
    QString m_transitionType = "Cut";
    int m_transitionDurationMs = 0;
    QString m_globalBackgroundMedia;
    QString m_globalBackgroundFitMode = QStringLiteral("fill");
    int m_audienceDelayMs = 273;
    bool m_hidePointer = true;
    uint64_t m_runGeneration = 0;
    QTimer* m_audienceTimer = nullptr;
    QTimer* m_cursorWatchTimer = nullptr;
    QTimer* m_chromecastPrefetchTimer = nullptr;

    QList<ScreenViewInfo> m_screenViews;
    QHash<QString, QString> m_activeWebScreens; // screenName -> current layoutName
    QHash<QString, ScreenControlState> m_screenControls; // normalized screenName -> per-screen override
    int m_screenControlsRevision = 0;
    QPointer<QQmlEngine> m_qmlEngine;
    QPointer<ScreenModel> m_screenModel;
    QMetaObject::Connection m_screenModelConn;
    QPointer<ChromecastManager> m_chromecastManager;
    QPointer<WebStageServer> m_webStageServer;
    QPointer<TimerManager> m_timerManager;
    QPointer<ShowViewModel> m_showViewModel;
    QList<QMetaObject::Connection> m_showViewModelConns;
    bool m_lastHadAssociatedLayouts = false;
    QMap<QString, QString> m_lastEmptyDeckDisplayLayouts;
    QPointer<SettingsManager> m_settingsManager;
    QList<QMetaObject::Connection> m_settingsManagerConns;
    std::function<QColor(const QString&, const QColor&)> m_componentColorResolver;
};

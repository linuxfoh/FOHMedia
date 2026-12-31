#include "../inc/DisplayEngine.h"
#include "../inc/ShowSerializer.h"
#include "../inc/ScreenModel.h"
#include "../inc/ChromecastManager.h"
#include "../inc/WebStageServer.h"
#include "../inc/StageProtocol.h"
#include "../inc/TimerManager.h"
#include "../inc/ShowViewModel.h"
#include "../inc/Show.h"
#include "../inc/SettingsManager.h"
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QGuiApplication>
#include <QScreen>
#include <QSurfaceFormat>
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QEvent>
#include <QCursor>
#include "../inc/Library.h"
#include <iostream>
#ifdef Q_OS_MACOS
#include <ApplicationServices/ApplicationServices.h>
#endif

QString DisplayEngine::transitionType() const {
    return m_transitionType;
}

bool DisplayEngine::hasAssociatedLayouts() const {
    if (m_showViewModel) {
        return m_showViewModel->hasShow() && m_showViewModel->activeDeck() != nullptr;
    }
    return !m_deck.isEmpty();
}

QString DisplayEngine::currentLayoutName() const {
    if (!hasAssociatedLayouts()) return QString();
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) {
        if (m_showViewModel) {
            QString layout = m_showViewModel->activeDeckLayoutForScreen(QStringLiteral("Audience"));
            if (layout.isEmpty()) layout = QStringLiteral("Default");
            if (layout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) layout.chop(5);
            return layout;
        }
        return QString();
    }
    QString layout = m_deck[m_currentSlideIndex].layouts.value("Audience", "Default.fohl");
    return layout.isEmpty() ? "Default" : layout.replace(".fohl", "");
}

QString DisplayEngine::currentStageLayoutName() const {
    if (!hasAssociatedLayouts()) return QString();
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) {
        if (m_showViewModel) {
            QString layout = m_showViewModel->activeDeckLayoutForScreen(QStringLiteral("Stage"));
            if (layout.isEmpty()) layout = QStringLiteral("StageDefault");
            if (layout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) layout.chop(5);
            return layout;
        }
        return QString();
    }
    QString layout = m_deck[m_currentSlideIndex].layouts.value("Stage", "StageDefault.fohl");
    return layout.isEmpty() ? "StageDefault" : layout.replace(".fohl", "");
}

QString DisplayEngine::currentSlideText() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return "";
    return m_deck[m_currentSlideIndex].lines.join("\n");
}

QString DisplayEngine::currentNextSlideText() const {
    if (m_deck.isEmpty() || m_currentSlideIndex + 1 >= m_deck.size()) return "";
    return m_deck[m_currentSlideIndex + 1].lines.join("\n");
}

QString DisplayEngine::currentForegroundImage() const {
    if (m_deck.isEmpty() || m_currentSlideIndex < 0 || m_currentSlideIndex >= m_deck.size()) return QString();
    return m_deck[m_currentSlideIndex].foregroundImage;
}

QString DisplayEngine::normalizeScreenKey(const QString& screenName) {
    return screenName.trimmed().toLower();
}

bool DisplayEngine::shouldSuppressDeckBackground(const QString& screenName, const QString& layoutName) const {
    if (screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0) {
        return true;
    }
    if (layoutName.isEmpty() || layoutName.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    const QVariantMap props = Library::getLayoutProperties(layoutName);
    if (!props.isEmpty() && !props.value(QStringLiteral("allowDeckBackground"), true).toBool()) {
        return true;
    }
    return false;
}

QString DisplayEngine::resolveLayoutForScreen(const QString& screenName, const SlideData& slide) const {
    if (!hasAssociatedLayouts()) {
        return QString();
    }
    QString layoutFile = slide.layouts.value(screenName);
    if (layoutFile.isEmpty() && slide.layouts.isEmpty() && m_showViewModel) {
        layoutFile = m_showViewModel->activeDeckLayoutForScreen(screenName);
    }
    if (layoutFile.isEmpty()) {
        const bool isStage = (screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0);
        layoutFile = resolveDefaultLayoutFile(screenName, isStage);
    }
    if (layoutFile.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        layoutFile.chop(5);
    }
    return layoutFile;
}

bool DisplayEngine::isScreenForegroundCleared(const QString& screenName) const {
    const auto it = m_screenControls.constFind(normalizeScreenKey(screenName));
    if (it == m_screenControls.constEnd()) return false;
    return it->locked ? it->frozenClearForeground : it->clearForeground;
}

bool DisplayEngine::isScreenBackgroundCleared(const QString& screenName) const {
    const auto it = m_screenControls.constFind(normalizeScreenKey(screenName));
    if (it == m_screenControls.constEnd()) return false;
    return it->locked ? it->frozenClearBackground : it->clearBackground;
}

bool DisplayEngine::isScreenLocked(const QString& screenName) const {
    const auto it = m_screenControls.constFind(normalizeScreenKey(screenName));
    return it != m_screenControls.constEnd() && it->locked;
}

void DisplayEngine::setQmlEngine(QQmlEngine* engine) {
    m_qmlEngine = engine;
}

void DisplayEngine::setScreenModel(ScreenModel* model) {
    if (m_screenModel == model) return;
    if (m_screenModelConn) {
        disconnect(m_screenModelConn);
        m_screenModelConn = QMetaObject::Connection();
    }
    m_screenModel = model;
    if (m_screenModel) {
        m_screenModelConn = connect(m_screenModel.data(), &ScreenModel::screensChanged,
                                    this, &DisplayEngine::reconcileActiveOutputs);
    }
}

void DisplayEngine::setChromecastManager(ChromecastManager* manager) {
    m_chromecastManager = manager;
}

void DisplayEngine::setWebStageServer(WebStageServer* server) {
    m_webStageServer = server;
    if (m_webStageServer && m_settingsManager) {
        m_webStageServer->setMaxVideoDim(m_settingsManager->webVideoMaxDim());
    }
}

void DisplayEngine::setTimerManager(TimerManager* timerManager) {
    m_timerManager = timerManager;
}

void DisplayEngine::setShowViewModel(ShowViewModel* showViewModel) {
    if (m_showViewModel == showViewModel) return;
    for (const auto& conn : std::as_const(m_showViewModelConns)) {
        disconnect(conn);
    }
    m_showViewModelConns.clear();
    m_showViewModel = showViewModel;
    m_lastHadAssociatedLayouts = hasAssociatedLayouts();
    m_lastEmptyDeckDisplayLayouts = (m_lastHadAssociatedLayouts && m_deck.isEmpty() && m_showViewModel)
        ? m_showViewModel->activeDeckDisplayLayouts()
        : QMap<QString, QString>();
    if (m_showViewModel) {
        auto syncAssociationBoundary = [this]() {
            const bool hasAssoc = hasAssociatedLayouts();
            if (hasAssoc == m_lastHadAssociatedLayouts) {
                return; // Normal deck switch or empty-to-empty: handled by setSlidesContent with zero extra signals
            }
            m_lastHadAssociatedLayouts = hasAssoc;
            m_lastEmptyDeckDisplayLayouts = (hasAssoc && m_deck.isEmpty() && m_showViewModel)
                ? m_showViewModel->activeDeckDisplayLayouts()
                : QMap<QString, QString>();
            if (!hasAssoc || m_deck.isEmpty()) {
                updateQmlContext(!hasAssoc);
                emit currentSlideChanged();
            }
        };
        m_showViewModelConns.append(connect(m_showViewModel.data(), &ShowViewModel::showsChanged,
                                            this, syncAssociationBoundary));
        m_showViewModelConns.append(connect(m_showViewModel.data(), &ShowViewModel::activeDeckChanged,
                                            this, [syncAssociationBoundary](SlideDeck*) { syncAssociationBoundary(); }));
        m_showViewModelConns.append(connect(m_showViewModel.data(), &ShowViewModel::activeScreenLayoutMappingsChanged,
                                            this, [this]() {
                                                // Only act when an active 0-slide deck's screen layouts changed (ignores slide_card_layout edits)
                                                if (!hasAssociatedLayouts() || !m_deck.isEmpty() || !m_showViewModel) {
                                                    if (m_running && m_chromecastPrefetchTimer) {
                                                        m_chromecastPrefetchTimer->start();
                                                    }
                                                    return;
                                                }
                                                const QMap<QString, QString> curMap = m_showViewModel->activeDeckDisplayLayouts();
                                                if (curMap == m_lastEmptyDeckDisplayLayouts) {
                                                    return;
                                                }
                                                m_lastEmptyDeckDisplayLayouts = curMap;
                                                updateQmlContext(false);
                                                emit currentSlideChanged();
                                            }));
        m_showViewModelConns.append(connect(m_showViewModel.data(), &ShowViewModel::loadedShowsChanged,
                                            this, [this]() {
                                                if (m_running && m_chromecastPrefetchTimer) {
                                                    m_chromecastPrefetchTimer->start();
                                                }
                                            }));
    }
}

void DisplayEngine::setSettingsManager(SettingsManager* settingsManager) {
    if (m_settingsManager == settingsManager) return;
    for (const auto& conn : std::as_const(m_settingsManagerConns)) {
        disconnect(conn);
    }
    m_settingsManagerConns.clear();
    m_settingsManager = settingsManager;
    if (m_settingsManager) {
        m_settingsManagerConns.append(connect(m_settingsManager.data(), &SettingsManager::chromecastMaxImageDimChanged,
                                              this, &DisplayEngine::syncChromecastImageConfig));
        m_settingsManagerConns.append(connect(m_settingsManager.data(), &SettingsManager::webVideoMaxDimChanged,
                                              this, &DisplayEngine::syncWebVideoConfig));
        m_settingsManagerConns.append(connect(m_settingsManager.data(), &SettingsManager::settingsLoaded,
                                              this, [this]() {
                                                  syncChromecastImageConfig();
                                                  syncWebVideoConfig();
                                              }));
        syncChromecastImageConfig();
        syncWebVideoConfig();
    }
}

void DisplayEngine::syncChromecastImageConfig() {
    if (!m_settingsManager) return;
    const int maxDim = m_settingsManager->chromecastMaxImageDim();
    StageProtocol::setCastPrewarmMaxDim(maxDim);
    for (const auto& item : m_screenViews) {
        if (item.chromecastOutput) {
            item.chromecastOutput->setMaxMediaDim(maxDim);
        }
    }
}

void DisplayEngine::syncWebVideoConfig() {
    if (!m_settingsManager) return;
    const int maxDim = m_settingsManager->webVideoMaxDim();
    StageProtocol::setWebVideoPrewarmMaxDim(maxDim);
    if (m_webStageServer) {
        m_webStageServer->setMaxVideoDim(maxDim);
    }
    m_cachedLayoutPayloads.clear();
    if (m_running && m_webStageServer && !m_activeWebScreens.isEmpty()) {
        updateChromecastOutputs(true);
    }
}

void DisplayEngine::refreshForegroundVideoEpoch(bool forceRestart) {
    const QString normFg =
        (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < static_cast<int>(m_deck.size()))
            ? StageProtocol::normalizeRemoteMediaId(m_deck[m_currentSlideIndex].foregroundImage)
            : QString();
    const bool isFgVideo = !normFg.isEmpty() && StageProtocol::isVideoFilePath(normFg);
    if (!m_running || !isFgVideo) {
        m_activeFgVideoSlideIndex = -1;
        m_activeFgVideoMedia.clear();
        m_foregroundMediaStartEpochMs = 0;
        return;
    }
    if (forceRestart ||
        m_foregroundMediaStartEpochMs <= 0 ||
        m_currentSlideIndex != m_activeFgVideoSlideIndex ||
        normFg != m_activeFgVideoMedia) {
        m_activeFgVideoSlideIndex = m_currentSlideIndex;
        m_activeFgVideoMedia = normFg;
        m_foregroundMediaStartEpochMs = QDateTime::currentMSecsSinceEpoch();
    }
}

QJsonObject DisplayEngine::buildShowProgressJson() const {
    QJsonObject showProgressObj;
    QJsonArray progressItems;
    if (m_showViewModel) {
        if (Show* activeShow = m_showViewModel->activeShow()) {
            const int showStartFlat = m_showViewModel->flatIndexForShowDeck(activeShow, 0);
            const int activeFlat = m_showViewModel->activeIndex();
            for (int i = 0; i < activeShow->deckCount(); ++i) {
                if (SlideDeck* deck = activeShow->deckAt(i)) {
                    QJsonObject item;
                    item[QStringLiteral("name")] = deck->name();
                    item[QStringLiteral("isActive")] = (showStartFlat + i == activeFlat);
                    progressItems.append(item);
                }
            }
        }
    }
    showProgressObj[QStringLiteral("items")] = progressItems;
    return showProgressObj;
}

QJsonArray DisplayEngine::buildMinimapJsonForTypes(const QStringList& types, int activeIdx) const {
    QJsonArray minimapArr;
    for (int i = 0; i < types.size(); ++i) {
        const QString& compName = types[i];
        QColor segColor(QStringLiteral("#2d2d2d"));
        if (m_componentColorResolver) {
            segColor = m_componentColorResolver(compName, segColor);
        }
        QJsonObject seg;
        seg[QStringLiteral("color")] = StageProtocol::toCssColor(segColor);
        seg[QStringLiteral("isActive")] = (i == activeIdx);
        minimapArr.append(seg);
    }
    return minimapArr;
}

void DisplayEngine::applyLiveRootMetadata(QQuickItem* root) const {
    if (!root) return;
    const int totalSlides = totalSlideCount();
    const QString slideCountStr = (totalSlides == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentSlideNumber()).arg(totalSlides);
    const int totalGroup = totalGroupSlideCount();
    const QString groupCountStr = (totalGroup == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentGroupSlideIndex()).arg(totalGroup);

    root->setProperty("slideCountText", slideCountStr);
    root->setProperty("groupSlideCountText", groupCountStr);
    root->setProperty("componentGroupName", currentComponentGroupName());
    root->setProperty("nextComponentGroupName", nextComponentGroupName());
    root->setProperty("showProgressHtml", m_showViewModel ? m_showViewModel->showProgressText() : QString());
    root->setProperty("minimapTypes", m_minimapTypes);
    root->setProperty("minimapActiveIndex", m_currentSlideIndex);
}

QVariantMap DisplayEngine::screenEffectivePreviewState(const QString& screenName) const {
    QVariantMap out;
    const QString key = normalizeScreenKey(screenName);
    const auto it = m_screenControls.constFind(key);

    if (it != m_screenControls.constEnd() && it->locked) {
        const bool suppressBg = shouldSuppressDeckBackground(screenName, it->frozenLayoutName);
        out[QStringLiteral("layoutName")] = it->frozenLayoutName;
        out[QStringLiteral("slideText")] = it->frozenSlideText;
        out[QStringLiteral("nextSlideText")] = it->frozenNextSlideText;
        out[QStringLiteral("foregroundMedia")] = it->frozenForegroundMedia;
        out[QStringLiteral("globalBackgroundMedia")] = suppressBg ? QString() : it->frozenGlobalBackgroundMedia;
        out[QStringLiteral("globalBackgroundFitMode")] = it->frozenGlobalBackgroundFitMode;
        out[QStringLiteral("clearForeground")] = it->frozenClearForeground;
        out[QStringLiteral("clearBackground")] = it->frozenClearBackground;
        out[QStringLiteral("locked")] = true;
        out[QStringLiteral("useExplicitMetadata")] = true;
        out[QStringLiteral("slideCountText")] = it->frozenSlideCountText;
        out[QStringLiteral("groupSlideCountText")] = it->frozenGroupSlideCountText;
        out[QStringLiteral("componentName")] = it->frozenComponentName;
        out[QStringLiteral("nextComponentName")] = it->frozenNextComponentName;
        out[QStringLiteral("showProgressHtml")] = it->frozenShowProgressHtml;
        out[QStringLiteral("minimapTypes")] = it->frozenMinimapTypes;
        out[QStringLiteral("minimapActiveIndex")] = it->frozenSlideIndex;
        return out;
    }

    SlideData currentSlide;
    if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        currentSlide = m_deck[m_currentSlideIndex];
    }

    const int totalSlides = totalSlideCount();
    const int totalGroup = totalGroupSlideCount();
    const QString resolvedLayout = resolveLayoutForScreen(screenName, currentSlide);
    const bool suppressBg = shouldSuppressDeckBackground(screenName, resolvedLayout);

    out[QStringLiteral("layoutName")] = resolvedLayout;
    out[QStringLiteral("slideText")] = currentSlideText();
    out[QStringLiteral("nextSlideText")] = currentNextSlideText();
    out[QStringLiteral("foregroundMedia")] = currentSlide.foregroundImage;
    out[QStringLiteral("globalBackgroundMedia")] = suppressBg ? QString() : m_globalBackgroundMedia;
    out[QStringLiteral("globalBackgroundFitMode")] = m_globalBackgroundFitMode;
    out[QStringLiteral("clearForeground")] = (it != m_screenControls.constEnd()) ? it->clearForeground : false;
    out[QStringLiteral("clearBackground")] = (it != m_screenControls.constEnd()) ? it->clearBackground : false;
    out[QStringLiteral("locked")] = false;
    out[QStringLiteral("useExplicitMetadata")] = true;
    out[QStringLiteral("slideCountText")] = (totalSlides == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentSlideNumber()).arg(totalSlides);
    out[QStringLiteral("groupSlideCountText")] = (totalGroup == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentGroupSlideIndex()).arg(totalGroup);
    out[QStringLiteral("componentName")] = currentComponentGroupName();
    out[QStringLiteral("nextComponentName")] = nextComponentGroupName();
    out[QStringLiteral("showProgressHtml")] = m_showViewModel ? m_showViewModel->showProgressText() : QString();
    out[QStringLiteral("minimapTypes")] = m_minimapTypes;
    out[QStringLiteral("minimapActiveIndex")] = m_currentSlideIndex;
    return out;
}

bool DisplayEngine::setScreenClearFlags(const QString& screenName,
                                        bool setFg,
                                        bool clearFg,
                                        bool setBg,
                                        bool clearBg,
                                        bool emitSignals) {
    const QString key = normalizeScreenKey(screenName);
    if (key.isEmpty()) return false;

    ScreenControlState& st = m_screenControls[key];
    if (st.locked) {
        return false; // Blocked while locked
    }

    bool changed = false;
    if (setFg && st.clearForeground != clearFg) {
        st.clearForeground = clearFg;
        changed = true;
    }
    if (setBg && st.clearBackground != clearBg) {
        st.clearBackground = clearBg;
        changed = true;
    }
    if (!changed) {
        return true;
    }

    applySingleScreenUpdate(screenName);
    if (emitSignals) {
        m_screenControlsRevision++;
        emit screenControlStateChanged(screenName);
        emit screenControlsRevisionChanged();
    }
    return true;
}

bool DisplayEngine::setScreenClearForeground(const QString& screenName, bool cleared) {
    return setScreenClearFlags(screenName, true, cleared, false, false, true);
}

bool DisplayEngine::setScreenClearBackground(const QString& screenName, bool cleared) {
    return setScreenClearFlags(screenName, false, false, true, cleared, true);
}

bool DisplayEngine::setScreenClearBoth(const QString& screenName, bool clearForeground, bool clearBackground) {
    return setScreenClearFlags(screenName, true, clearForeground, true, clearBackground, true);
}

void DisplayEngine::setScreenLockedInternal(const QString& screenName, bool locked, bool emitSignals) {
    const QString key = normalizeScreenKey(screenName);
    if (key.isEmpty()) return;

    ScreenControlState& st = m_screenControls[key];
    if (st.locked == locked) {
        return;
    }

    QQuickItem* matchingRoot = nullptr;
    for (const auto& item : m_screenViews) {
        if (normalizeScreenKey(item.screenName) == key) {
            matchingRoot = item.rootObject();
            if (matchingRoot) break;
        }
    }

    if (locked) {
        const bool isStage = (screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0);
        const bool delayedAudienceInFlight = m_running && !isStage && m_audienceTimer && m_audienceTimer->isActive();

        if (delayedAudienceInFlight && matchingRoot) {
            // Snapshot exact currently-displayed frame on the delayed Audience view so monitor preview & view never diverge
            st.frozenLayoutName = matchingRoot->property("layoutName").toString();
            st.frozenSlideText = matchingRoot->property("slideText").toString();
            st.frozenNextSlideText = matchingRoot->property("nextSlideText").toString();
            st.frozenForegroundMedia = matchingRoot->property("foregroundMedia").toString();
            st.frozenForegroundMediaStartEpochMs =
                StageProtocol::isVideoFilePath(st.frozenForegroundMedia) ? m_foregroundMediaStartEpochMs : 0;
            st.frozenGlobalBackgroundMedia = matchingRoot->property("globalBackgroundMedia").toString();
            st.frozenGlobalBackgroundFitMode = matchingRoot->property("globalBackgroundFitMode").toString();
            if (st.frozenGlobalBackgroundFitMode.isEmpty()) {
                st.frozenGlobalBackgroundFitMode = m_globalBackgroundFitMode;
            }
            st.frozenSlideIndex = matchingRoot->property("currentSlideIndex").toInt();
            st.frozenClearForeground = matchingRoot->property("clearForeground").toBool();
            st.frozenClearBackground = matchingRoot->property("clearBackground").toBool();
            st.frozenSlideCountText = matchingRoot->property("slideCountText").toString();
            st.frozenGroupSlideCountText = matchingRoot->property("groupSlideCountText").toString();
            st.frozenComponentName = matchingRoot->property("componentGroupName").toString();
            st.frozenNextComponentName = matchingRoot->property("nextComponentGroupName").toString();
            st.frozenShowProgressHtml = matchingRoot->property("showProgressHtml").toString();
            st.frozenShowProgressJson = buildShowProgressJson();
            st.frozenMinimapTypes = matchingRoot->property("minimapTypes").toStringList();
            st.frozenMinimapJson = buildMinimapJsonForTypes(st.frozenMinimapTypes, st.frozenSlideIndex);
        } else {
            SlideData currentSlide;
            if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
                currentSlide = m_deck[m_currentSlideIndex];
            }
            const int totalSlides = totalSlideCount();
            const int totalGroup = totalGroupSlideCount();

            st.frozenLayoutName = resolveLayoutForScreen(screenName, currentSlide);
            const bool suppressBg = shouldSuppressDeckBackground(screenName, st.frozenLayoutName);
            st.frozenSlideText = currentSlideText();
            st.frozenNextSlideText = currentNextSlideText();
            st.frozenForegroundMedia = currentSlide.foregroundImage;
            st.frozenForegroundMediaStartEpochMs =
                StageProtocol::isVideoFilePath(st.frozenForegroundMedia) ? m_foregroundMediaStartEpochMs : 0;
            st.frozenGlobalBackgroundMedia = suppressBg ? QString() : m_globalBackgroundMedia;
            st.frozenGlobalBackgroundFitMode = m_globalBackgroundFitMode;
            st.frozenSlideIndex = m_currentSlideIndex;
            st.frozenClearForeground = st.clearForeground;
            st.frozenClearBackground = st.clearBackground;
            st.frozenSlideCountText = (totalSlides == 0)
                ? QString()
                : QStringLiteral("%1 / %2").arg(currentSlideNumber()).arg(totalSlides);
            st.frozenGroupSlideCountText = (totalGroup == 0)
                ? QString()
                : QStringLiteral("%1 / %2").arg(currentGroupSlideIndex()).arg(totalGroup);
            st.frozenComponentName = currentComponentGroupName();
            st.frozenNextComponentName = nextComponentGroupName();
            st.frozenShowProgressHtml = m_showViewModel ? m_showViewModel->showProgressText() : QString();
            st.frozenShowProgressJson = buildShowProgressJson();
            st.frozenMinimapTypes = m_minimapTypes;
            st.frozenMinimapJson = buildMinimapJsonForTypes(m_minimapTypes, m_currentSlideIndex);
        }
        st.locked = true;
        if (matchingRoot) {
            matchingRoot->setProperty("screenLocked", true);
        }
    } else {
        // Unlocking resets pre-lock clear flags and immediately catches up to the live slide
        st.locked = false;
        st.clearForeground = false;
        st.clearBackground = false;
        st.frozenClearForeground = false;
        st.frozenClearBackground = false;
        if (matchingRoot) {
            matchingRoot->setProperty("screenLocked", false);
        }
        applySingleScreenUpdate(screenName);
    }

    if (emitSignals) {
        m_screenControlsRevision++;
        emit screenControlStateChanged(screenName);
        emit screenControlsRevisionChanged();
    }
}

void DisplayEngine::setScreenLocked(const QString& screenName, bool locked) {
    setScreenLockedInternal(screenName, locked, true);
}

bool DisplayEngine::toggleScreenClearForeground(const QString& screenName) {
    return setScreenClearForeground(screenName, !isScreenForegroundCleared(screenName));
}

bool DisplayEngine::toggleScreenClearBackground(const QString& screenName) {
    return setScreenClearBackground(screenName, !isScreenBackgroundCleared(screenName));
}

void DisplayEngine::toggleScreenLocked(const QString& screenName) {
    setScreenLocked(screenName, !isScreenLocked(screenName));
}

void DisplayEngine::setAllScreensClear(bool clearForeground, bool clearBackground) {
    QStringList names;
    if (m_screenModel) {
        names = m_screenModel->getScreenNames();
    } else {
        names << QStringLiteral("Audience") << QStringLiteral("Stage");
    }
    QStringList changedNames;
    for (const QString& name : names) {
        const QString key = normalizeScreenKey(name);
        const auto it = m_screenControls.constFind(key);
        if (it != m_screenControls.constEnd() && it->locked) continue;
        const bool prevFg = (it != m_screenControls.constEnd()) ? it->clearForeground : false;
        const bool prevBg = (it != m_screenControls.constEnd()) ? it->clearBackground : false;
        if (prevFg != clearForeground || prevBg != clearBackground) {
            if (setScreenClearFlags(name, true, clearForeground, true, clearBackground, false)) {
                changedNames.append(name);
            }
        }
    }
    if (!changedNames.isEmpty()) {
        m_screenControlsRevision++;
        for (const QString& name : changedNames) {
            emit screenControlStateChanged(name);
        }
        emit screenControlsRevisionChanged();
    }
}

void DisplayEngine::restoreAllScreens() {
    setAllScreensClear(false, false);
}

void DisplayEngine::setAllScreensLocked(bool locked) {
    QStringList names;
    if (m_screenModel) {
        names = m_screenModel->getScreenNames();
    } else {
        names << QStringLiteral("Audience") << QStringLiteral("Stage");
    }
    QStringList changedNames;
    for (const QString& name : names) {
        if (isScreenLocked(name) != locked) {
            setScreenLockedInternal(name, locked, false);
            changedNames.append(name);
        }
    }
    if (!changedNames.isEmpty()) {
        m_screenControlsRevision++;
        for (const QString& name : changedNames) {
            emit screenControlStateChanged(name);
        }
        emit screenControlsRevisionChanged();
    }
}

void DisplayEngine::resetUnlockedScreenClears() {
    QStringList changedKeys;
    for (auto it = m_screenControls.begin(); it != m_screenControls.end(); ++it) {
        if (!it->locked && (it->clearForeground || it->clearBackground)) {
            it->clearForeground = false;
            it->clearBackground = false;
            changedKeys.append(it.key());
        }
    }
    if (!changedKeys.isEmpty()) {
        m_screenControlsRevision++;
        for (const QString& key : changedKeys) {
            // Find canonical screen name if available
            QString canonical = key;
            if (m_screenModel) {
                for (const QString& sName : m_screenModel->getScreenNames()) {
                    if (normalizeScreenKey(sName) == key) {
                        canonical = sName;
                        break;
                    }
                }
            }
            emit screenControlStateChanged(canonical);
        }
        emit screenControlsRevisionChanged();
    }
}

void DisplayEngine::resetAllScreenControls() {
    if (m_screenControls.isEmpty()) return;
    bool anyActive = false;
    for (const auto& st : std::as_const(m_screenControls)) {
        if (st.clearForeground || st.clearBackground || st.locked) {
            anyActive = true;
            break;
        }
    }
    m_screenControls.clear();
    if (anyActive) {
        m_screenControlsRevision++;
        emit screenControlStateChanged(QString());
        emit screenControlsRevisionChanged();
    }
}

QString DisplayEngine::currentComponentGroupName() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return "";
    return m_deck[m_currentSlideIndex].componentName;
}

QString DisplayEngine::nextComponentGroupName() const {
    if (m_deck.isEmpty() || m_currentSlideIndex + 1 >= m_deck.size()) return "";
    return m_deck[m_currentSlideIndex + 1].componentName;
}

int DisplayEngine::currentGroupSlideIndex() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return 0;
    return m_deck[m_currentSlideIndex].groupSlideIndex + 1;
}

int DisplayEngine::totalGroupSlideCount() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return 0;
    return m_deck[m_currentSlideIndex].groupSlideCount;
}

QJsonArray DisplayEngine::minimapData() const {
    QJsonArray arr;
    for (int i = 0; i < m_deck.size(); ++i) {
        QJsonObject obj;
        obj["type"] = m_deck[i].componentName;
        obj["isActive"] = (i == m_currentSlideIndex);
        arr.append(obj);
    }
    return arr;
}

QJsonArray DisplayEngine::getLayoutTimers(const QString& layoutName) const {
    if (layoutName.isEmpty() ||
        layoutName.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
        return QJsonArray();
    }
    QString layoutFile = layoutName + ".fohl";
    QString layoutPath = QDir(Library::layoutsDir()).filePath(layoutFile);
    
    QFile file(layoutPath);
    if (file.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject()) {
            SlideLayout layout = SlideLayout::fromJson(doc.object());
            QJsonArray arr;
            for (const auto& timer : layout.timers) {
                arr.append(timer.toJson());
            }
            return arr;
        }
    }
    return QJsonArray();
}

bool DisplayEngine::currentNextAllCaps() const {
    if (m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        QString layoutName = m_deck[m_currentSlideIndex].layouts.value(QStringLiteral("Stage"), QStringLiteral("StageDefault"));
        if (layoutName.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) layoutName.chop(5);
        const QVariantMap props = Library::getLayoutProperties(layoutName);
        if (!props.isEmpty()) {
            return props.value(QStringLiteral("nextAllCaps"), false).toBool();
        }
    }
    return false;
}

int DisplayEngine::currentNextAlignment() const {
    if (m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        QString layoutName = m_deck[m_currentSlideIndex].layouts.value(QStringLiteral("Stage"), QStringLiteral("StageDefault"));
        if (layoutName.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) layoutName.chop(5);
        const QVariantMap props = Library::getLayoutProperties(layoutName);
        if (!props.isEmpty()) {
            return props.value(QStringLiteral("nextAlignment"), static_cast<int>(Qt::AlignCenter)).toInt();
        }
    }
    return Qt::AlignCenter;
}

void DisplayEngine::rebuildMinimapTypes() {
    QStringList nextTypes;
    nextTypes.reserve(m_deck.size());
    for (const auto& slide : m_deck) {
        nextTypes.append(slide.componentName);
    }
    if (m_minimapTypes != nextTypes) {
        m_minimapTypes = std::move(nextTypes);
        emit deckChanged();
    }
}

QString DisplayEngine::resolveDefaultLayoutFile(const QString& screenName, bool defaultToStage) const {
    const QString cacheKey = screenName + (defaultToStage ? QStringLiteral("|1") : QStringLiteral("|0"));
    auto it = m_defaultLayoutFileCache.constFind(cacheKey);
    if (it != m_defaultLayoutFileCache.constEnd()) {
        return it.value();
    }

    QString layoutFile;
    const QString dir = Library::layoutsDir();
    if (QFile::exists(dir + QLatin1Char('/') + screenName + QLatin1String(".fohl"))) {
        layoutFile = screenName + QLatin1String(".fohl");
    } else if (screenName.compare(QLatin1String("Overlay"), Qt::CaseInsensitive) == 0 &&
               QFile::exists(dir + QLatin1String("/LyricsOverlay.fohl"))) {
        layoutFile = QStringLiteral("LyricsOverlay.fohl");
    } else if (defaultToStage) {
        layoutFile = QStringLiteral("StageDefault.fohl");
    } else {
        layoutFile = QStringLiteral("Default.fohl");
    }
    m_defaultLayoutFileCache.insert(cacheKey, layoutFile);
    return layoutFile;
}

void DisplayEngine::syncTransitionPropertiesToViews() {
    if (!m_running) return;
    for (const auto& item : m_screenViews) {
        QQuickItem* root = item.rootObject();
        if (!root) continue;
        root->setProperty("transitionType", m_transitionType);
        root->setProperty("transitionDurationMs", m_transitionDurationMs);
    }
}

void DisplayEngine::updateCursorWatchTimerState() {
    if (!m_cursorWatchTimer) return;
    // Only tick the 250 ms watchdog while the cursor is actively hidden over a display window;
    // enter/leave/hide/close are handled synchronously in eventFilter() with 0 idle timer wakeups.
    const bool needWatchdog = m_running && m_hidePointer && m_cursorOverridden;
    if (needWatchdog) {
        if (!m_cursorWatchTimer->isActive()) {
            m_cursorWatchTimer->start();
        }
    } else if (m_cursorWatchTimer->isActive()) {
        m_cursorWatchTimer->stop();
    }
}

void DisplayEngine::setTransitionType(const QString& type) {
    if (m_transitionType != type) {
        m_transitionType = type;
        emit transitionTypeChanged();
        syncTransitionPropertiesToViews();
    }
}

void DisplayEngine::setTransitionDurationMs(int duration) {
    if (m_transitionDurationMs != duration) {
        m_transitionDurationMs = duration;
        emit transitionDurationMsChanged();
        syncTransitionPropertiesToViews();
    }
}

void DisplayEngine::setAudienceDelayMs(int delay) {
    if (m_audienceDelayMs != delay) {
        m_audienceDelayMs = delay;
        emit audienceDelayMsChanged();
    }
}

void DisplayEngine::setHidePointer(bool hide) {
    if (m_hidePointer != hide) {
        m_hidePointer = hide;
        for (const auto& item : m_screenViews) {
            if (item.view) {
                if (m_hidePointer) {
                    item.view->setCursor(QCursor(Qt::BlankCursor));
                } else {
                    item.view->unsetCursor();
                }
            }
        }
        updateCursorVisibility();
        updateCursorWatchTimerState();
        emit hidePointerChanged();
    }
}

void DisplayEngine::updateCursorVisibility() {
    bool shouldHide = false;
    if (m_running && m_hidePointer && m_hoveredDisplayView && m_hoveredDisplayView->isVisible()) {
        shouldHide = true;
    }

    if (shouldHide && !m_cursorOverridden) {
        QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
#ifdef Q_OS_MACOS
        CGDisplayHideCursor(kCGDirectMainDisplay);
#endif
        m_cursorOverridden = true;
        updateCursorWatchTimerState();
    } else if (!shouldHide && m_cursorOverridden) {
        QGuiApplication::restoreOverrideCursor();
#ifdef Q_OS_MACOS
        CGDisplayShowCursor(kCGDirectMainDisplay);
#endif
        m_cursorOverridden = false;
        updateCursorWatchTimerState();
    }
}

bool DisplayEngine::eventFilter(QObject* watched, QEvent* event) {
    QQuickView* view = qobject_cast<QQuickView*>(watched);
    if (view) {
        switch (event->type()) {
            case QEvent::Enter:
            case QEvent::HoverEnter:
            case QEvent::MouseMove:
            case QEvent::HoverMove:
                m_hoveredDisplayView = view;
                updateCursorVisibility();
                break;
            case QEvent::Leave:
            case QEvent::HoverLeave:
            case QEvent::Hide:
            case QEvent::Close:
                if (m_hoveredDisplayView == view) {
                    m_hoveredDisplayView.clear();
                }
                updateCursorVisibility();
                break;
            default:
                break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void DisplayEngine::setGlobalBackgroundMedia(const QString& media, bool updateContext) {
    if (m_globalBackgroundMedia != media) {
        m_globalBackgroundMedia = media;
        emit globalBackgroundMediaChanged();
        if (updateContext) {
            updateQmlContext();
        }
    }
}

void DisplayEngine::setGlobalBackgroundFitMode(const QString& mode, bool updateContext) {
    const QString normalized = (mode.trimmed().compare(QLatin1String("fit"), Qt::CaseInsensitive) == 0)
        ? QStringLiteral("fit")
        : QStringLiteral("fill");
    if (m_globalBackgroundFitMode != normalized) {
        m_globalBackgroundFitMode = normalized;
        emit globalBackgroundFitModeChanged();
        if (updateContext) {
            updateQmlContext();
        }
    }
}

// ─── Construction / Destruction ─────────────────────────────────────────────

DisplayEngine::DisplayEngine(const DisplayOptions& opts, QObject* parent)
    : QObject(parent), m_opts(opts), m_audienceDelayMs(opts.audienceDelayMs)
{
    m_audienceTimer = new QTimer(this);
    m_audienceTimer->setSingleShot(true);
    connect(m_audienceTimer, &QTimer::timeout, this, &DisplayEngine::applyAudienceUpdate);

    m_cursorWatchTimer = new QTimer(this);
    m_cursorWatchTimer->setInterval(250);
    connect(m_cursorWatchTimer, &QTimer::timeout, this, &DisplayEngine::updateCursorVisibility);

    m_chromecastPrefetchTimer = new QTimer(this);
    m_chromecastPrefetchTimer->setSingleShot(true);
    m_chromecastPrefetchTimer->setInterval(15);
    connect(m_chromecastPrefetchTimer, &QTimer::timeout, this, &DisplayEngine::refreshChromecastPrefetch);
}

DisplayEngine::~DisplayEngine() {
    stop();
}

// ─── Slide Data Access ──────────────────────────────────────────────────────

void DisplayEngine::setSlidesContent(const QList<SlideData>& slides)
{
    m_deck = slides;
    const int pendingInit = m_pendingDeckInitialSlide;
    m_pendingDeckInitialSlide = -2;
    if (m_deck.isEmpty()) {
        m_currentSlideIndex = 0;
    } else if (pendingInit == -1) {
        m_currentSlideIndex = static_cast<int>(m_deck.size()) - 1;
    } else if (pendingInit >= 0) {
        m_currentSlideIndex = qBound(0, pendingInit, static_cast<int>(m_deck.size()) - 1);
    } else {
        m_currentSlideIndex = 0;
    }
    const bool hasAssoc = hasAssociatedLayouts();
    m_lastHadAssociatedLayouts = hasAssoc;
    m_lastEmptyDeckDisplayLayouts = (hasAssoc && m_deck.isEmpty() && m_showViewModel)
        ? m_showViewModel->activeDeckDisplayLayouts()
        : QMap<QString, QString>();
    resetUnlockedScreenClears();
    rebuildMinimapTypes();
    refreshForegroundVideoEpoch(true);
    updateQmlContext(!hasAssoc);
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::updateSlidesContent(const QList<SlideData>& slides, int newSlideIndex)
{
    const bool hasAssoc = hasAssociatedLayouts();
    m_lastHadAssociatedLayouts = hasAssoc;
    if (slides.isEmpty()) {
        m_deck = slides;
        m_currentSlideIndex = 0;
        m_lastEmptyDeckDisplayLayouts = (hasAssoc && m_showViewModel)
            ? m_showViewModel->activeDeckDisplayLayouts()
            : QMap<QString, QString>();
        resetUnlockedScreenClears();
        rebuildMinimapTypes();
        refreshForegroundVideoEpoch(false);
        updateQmlContext(!hasAssoc);
        emit slideIndexChanged(m_currentSlideIndex);
        emit currentSlideChanged();
        return;
    }

    if (newSlideIndex >= 0) {
        m_deck = slides;
        m_currentSlideIndex = qBound(0, newSlideIndex, static_cast<int>(m_deck.size()) - 1);
        resetUnlockedScreenClears();
        rebuildMinimapTypes();
        refreshForegroundVideoEpoch(false);
        updateQmlContext();
        emit slideIndexChanged(m_currentSlideIndex);
        emit currentSlideChanged();
        return;
    }

    int oldIndex = m_currentSlideIndex;
    bool hasOldSlide = (oldIndex >= 0 && oldIndex < m_deck.size());
    SlideData oldSlide;
    if (hasOldSlide) {
        oldSlide = m_deck[oldIndex];
    }

    m_deck = slides;

    if (hasOldSlide) {
        int bestMatchIndex = -1;
        int minDistance = std::numeric_limits<int>::max();

        // 1. Match by same componentName AND same groupSlideIndex
        for (int i = 0; i < m_deck.size(); ++i) {
            if (m_deck[i].componentName == oldSlide.componentName &&
                m_deck[i].groupSlideIndex == oldSlide.groupSlideIndex) {
                int dist = std::abs(i - oldIndex);
                if (dist < minDistance) {
                    minDistance = dist;
                    bestMatchIndex = i;
                }
            }
        }

        // 2. Match by same componentName AND same slide lines
        if (bestMatchIndex == -1) {
            for (int i = 0; i < m_deck.size(); ++i) {
                if (m_deck[i].componentName == oldSlide.componentName &&
                    m_deck[i].lines == oldSlide.lines) {
                    int dist = std::abs(i - oldIndex);
                    if (dist < minDistance) {
                        minDistance = dist;
                        bestMatchIndex = i;
                    }
                }
            }
        }

        // 3. Match by same slide lines across any component
        const bool oldHasText = std::any_of(oldSlide.lines.cbegin(), oldSlide.lines.cend(),
                                            [](const QString& l) { return !l.isEmpty(); });
        if (bestMatchIndex == -1 && oldHasText) {
            for (int i = 0; i < m_deck.size(); ++i) {
                if (m_deck[i].lines == oldSlide.lines) {
                    int dist = std::abs(i - oldIndex);
                    if (dist < minDistance) {
                        minDistance = dist;
                        bestMatchIndex = i;
                    }
                }
            }
        }

        if (bestMatchIndex != -1) {
            m_currentSlideIndex = bestMatchIndex;
        } else {
            m_currentSlideIndex = qBound(0, oldIndex, static_cast<int>(m_deck.size()) - 1);
        }
    } else {
        m_currentSlideIndex = qBound(0, m_currentSlideIndex, static_cast<int>(m_deck.size()) - 1);
    }

    if (hasOldSlide && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        const QString oldFg = StageProtocol::normalizeRemoteMediaId(oldSlide.foregroundImage);
        const QString newFg = StageProtocol::normalizeRemoteMediaId(m_deck[m_currentSlideIndex].foregroundImage);
        if (!newFg.isEmpty() && oldFg == newFg && m_foregroundMediaStartEpochMs > 0) {
            m_activeFgVideoSlideIndex = m_currentSlideIndex;
        } else {
            refreshForegroundVideoEpoch(false);
        }
    } else {
        refreshForegroundVideoEpoch(false);
    }
    rebuildMinimapTypes();
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::advanceSlides(int count) {
    if (m_deck.isEmpty()) {
        m_currentSlideIndex = 0;
        return;
    }

    int newIndex = m_currentSlideIndex + count;

    if (newIndex < 0) {
        emit reachedBeginningOfDeck();
        return;
    }

    if (newIndex >= m_deck.size()) {
        emit reachedEndOfDeck();
        return;
    }

    m_currentSlideIndex = newIndex;
    resetUnlockedScreenClears();
    refreshForegroundVideoEpoch(false);
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::retreatSlides(int count) {
    if (m_deck.isEmpty()) {
        m_currentSlideIndex = 0;
        return;
    }
    if (m_currentSlideIndex < count) {
        emit reachedBeginningOfDeck();
        return;
    } else {
        m_currentSlideIndex -= count;
    }
    resetUnlockedScreenClears();
    refreshForegroundVideoEpoch(false);
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::jumpToSlide(size_t index) {
    if (m_deck.isEmpty() || static_cast<qsizetype>(index) >= m_deck.size()) return;

    m_currentSlideIndex = static_cast<int>(index);
    resetUnlockedScreenClears();
    refreshForegroundVideoEpoch(false);
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

const StageProtocol::LayoutPayload& DisplayEngine::getCachedLayoutPayload(const QString& layoutName,
                                                                          const QString& screenName,
                                                                          const QString& deckBgMedia,
                                                                          const QString& deckBgFitMode) const {
    const quint64 curGen = Library::layoutCacheGeneration();
    if (m_cachedLayoutPayloadsGen != curGen) {
        m_cachedLayoutPayloads.clear();
        m_cachedLayoutPayloadsGen = curGen;
    }

    const bool suppressBg = shouldSuppressDeckBackground(screenName, layoutName);
    const QString bgOverride = suppressBg ? QString() : deckBgMedia;
    const QString effFitMode =
        (!bgOverride.isEmpty() && deckBgFitMode.trimmed().compare(QLatin1String("fit"), Qt::CaseInsensitive) == 0)
            ? QStringLiteral("fit")
            : QStringLiteral("fill");
    const QString lowerName = layoutName.toLower();
    const QString key = lowerName + QLatin1Char('|') + bgOverride + QLatin1Char('|') + effFitMode;
    auto it = m_cachedLayoutPayloads.find(key);
    if (it == m_cachedLayoutPayloads.end()) {
        // Bound cache growth across hundreds of layout/background combinations
        if (m_cachedLayoutPayloads.size() > 128) {
            m_cachedLayoutPayloads.clear();
        }
        const bool isDisabled = lowerName.isEmpty() || (lowerName == QLatin1String("disabled"));
        it = m_cachedLayoutPayloads.insert(
            key,
            StageProtocol::buildLayoutPayload(loadSlideLayout(layoutName), layoutName, isDisabled, bgOverride, effFitMode));
    }
    return it.value();
}

void DisplayEngine::clearLayoutCache() {
    m_defaultLayoutFileCache.clear();
    m_cachedLayoutPayloads.clear();
}

void DisplayEngine::onLayoutSaved(const QString& layoutName) {
    m_defaultLayoutFileCache.clear();
    m_cachedLayoutPayloads.clear();
    if (!m_running || layoutName.isEmpty()) return;
    QString normalized = layoutName;
    if (normalized.endsWith(QLatin1String(".fohl"))) normalized.chop(5);

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        if (isScreenLocked(item.screenName)) continue;
        if (item.chromecastOutput->currentLayoutName().compare(normalized, Qt::CaseInsensitive) == 0) {
            item.chromecastOutput->updateLayout(getCachedLayoutPayload(normalized, item.screenName, m_globalBackgroundMedia, m_globalBackgroundFitMode));
        }
    }

    if (m_webStageServer && !m_activeWebScreens.isEmpty()) {
        for (auto it = m_activeWebScreens.begin(); it != m_activeWebScreens.end(); ++it) {
            if (isScreenLocked(it.key())) continue;
            const QString cachedLayout = it.value().section(QLatin1Char('|'), 0, 0);
            if (cachedLayout.compare(normalized, Qt::CaseInsensitive) == 0) {
                const auto& payload = getCachedLayoutPayload(normalized, it.key(), m_globalBackgroundMedia, m_globalBackgroundFitMode);
                m_webStageServer->updateScreenLayout(it.key(), payload);
                const QString bgRev = payload.backgroundImage.isEmpty()
                    ? QString()
                    : StageProtocol::computeMediaRevisionToken(payload.backgroundImage);
                it.value() = normalized + QLatin1Char('|') + payload.backgroundImage + QLatin1Char('|') + payload.backgroundFitMode + QLatin1Char('|') + bgRev;
            }
        }
    }
}

QJsonObject DisplayEngine::buildChromecastStateJsonForScreen(const QString& screenName, const QJsonObject& baseState) const {
    const auto it = m_screenControls.constFind(normalizeScreenKey(screenName));
    if (it == m_screenControls.constEnd() || (!it->clearForeground && !it->clearBackground && !it->locked)) {
        return baseState;
    }

    QJsonObject state = baseState;
    const bool effClearFg = it->locked ? it->frozenClearForeground : it->clearForeground;
    const bool effClearBg = it->locked ? it->frozenClearBackground : it->clearBackground;

    if (it->locked) {
        const QString lockedFg = effClearFg ? QString() : StageProtocol::normalizeRemoteMediaId(it->frozenForegroundMedia);
        state[QStringLiteral("slideText")] = effClearFg ? QString() : it->frozenSlideText;
        state[QStringLiteral("nextSlideText")] = effClearFg ? QString() : it->frozenNextSlideText;
        state[QStringLiteral("foregroundImage")] = lockedFg;
        state[QStringLiteral("foregroundMediaRev")] = lockedFg.isEmpty()
            ? QString()
            : StageProtocol::computeMediaRevisionToken(lockedFg);
        state[QStringLiteral("foregroundMediaStartEpochMs")] =
            (!lockedFg.isEmpty() && StageProtocol::isVideoFilePath(lockedFg))
                ? it->frozenForegroundMediaStartEpochMs
                : 0;
        state[QStringLiteral("slideCount")] = effClearFg ? QString() : it->frozenSlideCountText;
        state[QStringLiteral("groupSlideCount")] = effClearFg ? QString() : it->frozenGroupSlideCountText;
        state[QStringLiteral("componentName")] = effClearFg ? QString() : it->frozenComponentName;
        state[QStringLiteral("nextComponentName")] = effClearFg ? QString() : it->frozenNextComponentName;
        state[QStringLiteral("showProgress")] = it->frozenShowProgressJson;
        state[QStringLiteral("minimap")] = it->frozenMinimapJson;
    } else if (effClearFg) {
        state[QStringLiteral("slideText")] = QString();
        state[QStringLiteral("nextSlideText")] = QString();
        state[QStringLiteral("foregroundImage")] = QString();
        state[QStringLiteral("foregroundMediaRev")] = QString();
        state[QStringLiteral("foregroundMediaStartEpochMs")] = 0;
    }

    state[QStringLiteral("clearForeground")] = effClearFg;
    state[QStringLiteral("clearBackground")] = effClearBg;
    return state;
}

void DisplayEngine::pushChromecastState() {
    if (!m_running) return;
    bool hasAny = !m_activeWebScreens.isEmpty() && m_webStageServer != nullptr;
    if (!hasAny) {
        for (const auto& item : m_screenViews) {
            if (item.chromecastOutput) {
                hasAny = true;
                break;
            }
        }
    }
    if (!hasAny) return;

    // Serialize the base live state JSON ONCE for all default unlocked screens;
    // only build per-screen overrides for screens with clear/lock active.
    const QJsonObject baseStateObj = buildChromecastStateJson();
    const QByteArray baseStateUtf8 = StageProtocol::serializeCompactJson(baseStateObj);
    const QString currentForegroundImage =
        (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < static_cast<int>(m_deck.size()))
            ? StageProtocol::normalizeRemoteMediaId(m_deck[m_currentSlideIndex].foregroundImage)
            : QString();

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(item.screenName));
        const bool hasOverride = ctrlIt != m_screenControls.constEnd() &&
                                 (ctrlIt->clearForeground || ctrlIt->clearBackground || ctrlIt->locked);
        if (!hasOverride) {
            item.chromecastOutput->updateState(baseStateUtf8, currentForegroundImage);
        } else {
            const QJsonObject screenObj = buildChromecastStateJsonForScreen(item.screenName, baseStateObj);
            const QString effFg = screenObj.value(QStringLiteral("foregroundImage")).toString();
            item.chromecastOutput->updateState(StageProtocol::serializeCompactJson(screenObj), effFg);
        }
    }
    if (m_webStageServer) {
        for (auto it = m_activeWebScreens.constBegin(); it != m_activeWebScreens.constEnd(); ++it) {
            const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(it.key()));
            const bool hasOverride = ctrlIt != m_screenControls.constEnd() &&
                                     (ctrlIt->clearForeground || ctrlIt->clearBackground || ctrlIt->locked);
            if (!hasOverride) {
                m_webStageServer->updateScreenState(it.key(), baseStateUtf8);
            } else {
                const QJsonObject screenObj = buildChromecastStateJsonForScreen(it.key(), baseStateObj);
                m_webStageServer->updateScreenState(it.key(), StageProtocol::serializeCompactJson(screenObj));
            }
        }
    }
}

QString DisplayEngine::resolveLayoutForChromecastScreen(const QString& screenName, const SlideData& currentSlide) const {
    if (!hasAssociatedLayouts()) {
        return QString();
    }
    QString layoutFile = currentSlide.layouts.value(screenName);
    if (layoutFile.isEmpty() && currentSlide.layouts.isEmpty() && m_showViewModel) {
        layoutFile = m_showViewModel->activeDeckLayoutForScreen(screenName);
    }
    if (layoutFile.isEmpty()) {
        const bool defaultToStage = (screenName.compare(QLatin1String("Audience"), Qt::CaseInsensitive) != 0);
        layoutFile = resolveDefaultLayoutFile(screenName, defaultToStage);
    }
    if (layoutFile.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        layoutFile.chop(5);
    }
    return layoutFile;
}

SlideLayout DisplayEngine::loadSlideLayout(const QString& layoutName) const {
    if (layoutName.isEmpty() || layoutName.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
        return SlideLayout{};
    }
    QString filename = layoutName;
    if (!filename.endsWith(QLatin1String(".fohl")) && !filename.endsWith(QLatin1String(".json"))) {
        filename += QLatin1String(".fohl");
    }
    const QString path = QDir(Library::layoutsDir()).filePath(filename);
    if (QFile::exists(path)) {
        return ShowSerializer::loadLayoutFile(path);
    }
    return SlideLayout{};
}

QJsonObject DisplayEngine::buildChromecastStateJson() const {
    QJsonObject state;
    state[QStringLiteral("type")] = QStringLiteral("state");
    state[QStringLiteral("slideText")] = currentSlideText();
    state[QStringLiteral("nextSlideText")] = currentNextSlideText();

    const int totalSlides = totalSlideCount();
    state[QStringLiteral("slideCount")] = (totalSlides == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentSlideNumber()).arg(totalSlides);

    const int totalGroup = totalGroupSlideCount();
    state[QStringLiteral("groupSlideCount")] = (totalGroup == 0)
        ? QString()
        : QStringLiteral("%1 / %2").arg(currentGroupSlideIndex()).arg(totalGroup);

    state[QStringLiteral("componentName")] = currentComponentGroupName();
    state[QStringLiteral("nextComponentName")] = nextComponentGroupName();
    const QString normFg =
        (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size())
            ? StageProtocol::normalizeRemoteMediaId(m_deck[m_currentSlideIndex].foregroundImage)
            : QString();
    state[QStringLiteral("foregroundImage")] = normFg;
    state[QStringLiteral("foregroundMediaRev")] = normFg.isEmpty()
        ? QString()
        : StageProtocol::computeMediaRevisionToken(normFg);
    state[QStringLiteral("foregroundMediaStartEpochMs")] =
        (!normFg.isEmpty() && StageProtocol::isVideoFilePath(normFg))
            ? m_foregroundMediaStartEpochMs
            : 0;

    // ShowProgress (structured setlist matching ShowViewModel::showProgressText)
    state[QStringLiteral("showProgress")] = buildShowProgressJson();

    // Minimap with resolved component colors
    state[QStringLiteral("minimap")] = buildMinimapJsonForTypes(m_minimapTypes, m_currentSlideIndex);

    // Timers & Clocks
    if (m_timerManager) {
        state[QStringLiteral("timers")] = m_timerManager->toChromecastTimersJson();
    } else {
        state[QStringLiteral("timers")] = QJsonArray();
    }

    return state;
}

void DisplayEngine::updateChromecastOutputs(bool forceLayoutRefresh) {
    if (!m_running) return;

    SlideData currentSlide;
    if (!m_deck.isEmpty() && m_currentSlideIndex < static_cast<int>(m_deck.size())) {
        currentSlide = m_deck[m_currentSlideIndex];
    }

    bool hasAnyChromecast = false;
    for (const auto& item : m_screenViews) {
        if (item.chromecastOutput) {
            hasAnyChromecast = true;
            break;
        }
    }
    const bool hasAnyWeb = m_webStageServer != nullptr && !m_activeWebScreens.isEmpty();
    if (!hasAnyChromecast && !hasAnyWeb) return;

    // Build & serialize live state JSON ONCE and deduplicate layout disk reads + JSON encoding
    // across all Chromecasts and Web/Tablet viewers sharing the same layout.
    if (forceLayoutRefresh) {
        m_cachedLayoutPayloads.clear();
    }
    const QJsonObject baseStateObj = buildChromecastStateJson();
    const QByteArray stateUtf8 = StageProtocol::serializeCompactJson(baseStateObj);
    const QString normCurFg = StageProtocol::normalizeRemoteMediaId(currentSlide.foregroundImage);
    auto getOrBuildLayout = [&](const QString& layoutName, const QString& screenName) -> const StageProtocol::LayoutPayload& {
        return getCachedLayoutPayload(layoutName, screenName, m_globalBackgroundMedia, m_globalBackgroundFitMode);
    };

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        if (isScreenLocked(item.screenName)) continue; // Frozen: keep current layout & slide untouched

        const QString targetLayout = resolveLayoutForChromecastScreen(item.screenName, currentSlide);
        const StageProtocol::LayoutPayload& targetPayload = getOrBuildLayout(targetLayout, item.screenName);
        if (forceLayoutRefresh ||
            !item.chromecastOutput->hasLayout() ||
            item.chromecastOutput->currentLayoutName() != targetLayout ||
            item.chromecastOutput->currentBackgroundImage() != targetPayload.backgroundImage ||
            item.chromecastOutput->currentBackgroundFitMode() != targetPayload.backgroundFitMode) {
            item.chromecastOutput->updateLayout(targetPayload);
        }
        const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(item.screenName));
        const bool hasClear = ctrlIt != m_screenControls.constEnd() && (ctrlIt->clearForeground || ctrlIt->clearBackground);
        if (!hasClear) {
            item.chromecastOutput->updateState(stateUtf8, normCurFg);
        } else {
            const QJsonObject screenObj = buildChromecastStateJsonForScreen(item.screenName, baseStateObj);
            const QString effFg = screenObj.value(QStringLiteral("foregroundImage")).toString();
            item.chromecastOutput->updateState(StageProtocol::serializeCompactJson(screenObj), effFg);
        }
    }

    if (hasAnyChromecast || hasAnyWeb) {
        // Defer & coalesce cross-deck Cast & Web prefetch scanning off the synchronous keystroke hot path
        if (m_chromecastPrefetchTimer) {
            m_chromecastPrefetchTimer->start();
        } else {
            refreshChromecastPrefetch();
        }
    }

    if (hasAnyWeb) {
        for (auto it = m_activeWebScreens.begin(); it != m_activeWebScreens.end(); ++it) {
            if (isScreenLocked(it.key())) continue; // Frozen: keep current layout & slide untouched
            const QString targetLayout = resolveLayoutForChromecastScreen(it.key(), currentSlide);
            const StageProtocol::LayoutPayload& targetPayload = getOrBuildLayout(targetLayout, it.key());
            const QString bgRev = targetPayload.backgroundImage.isEmpty()
                ? QString()
                : StageProtocol::computeMediaRevisionToken(targetPayload.backgroundImage);
            const QString targetSig = targetLayout + QLatin1Char('|') + targetPayload.backgroundImage + QLatin1Char('|') + targetPayload.backgroundFitMode + QLatin1Char('|') + bgRev;
            if (forceLayoutRefresh || it.value() != targetSig) {
                m_webStageServer->updateScreenLayout(it.key(), targetPayload);
                it.value() = targetSig;
            }
            const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(it.key()));
            const bool hasClear = ctrlIt != m_screenControls.constEnd() && (ctrlIt->clearForeground || ctrlIt->clearBackground);
            if (!hasClear) {
                m_webStageServer->updateScreenState(it.key(), stateUtf8);
            } else {
                const QJsonObject screenObj = buildChromecastStateJsonForScreen(it.key(), baseStateObj);
                m_webStageServer->updateScreenState(it.key(), StageProtocol::serializeCompactJson(screenObj));
            }
        }
    }
}

void DisplayEngine::refreshChromecastPrefetch() {
    if (!m_running) return;

    bool hasAnyChromecast = false;
    for (const auto& item : m_screenViews) {
        if (item.chromecastOutput) {
            hasAnyChromecast = true;
            break;
        }
    }
    const bool hasAnyWeb = m_webStageServer != nullptr && !m_activeWebScreens.isEmpty();
    if (!hasAnyChromecast && !hasAnyWeb) return;

    SlideData currentSlide;
    if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < static_cast<int>(m_deck.size())) {
        currentSlide = m_deck[m_currentSlideIndex];
    }

    // Order within active deck: next 2 slides -> previous slide -> remaining forward -> earlier slides
    constexpr int kMaxChromecastPrefetch = 16;
    QList<int> lookaheadIndices;
    if (!m_deck.isEmpty()) {
        const int deckSize = static_cast<int>(m_deck.size());
        const int cur = qBound(0, static_cast<int>(m_currentSlideIndex), deckSize - 1);
        auto pushIdx = [&](int idx) {
            if (idx >= 0 && idx < deckSize && idx != cur && !lookaheadIndices.contains(idx)) {
                lookaheadIndices.append(idx);
            }
        };
        pushIdx(cur + 1);
        pushIdx(cur + 2);
        pushIdx(cur - 1);
        for (int i = cur + 3; i < deckSize; ++i) pushIdx(i);
        for (int i = cur - 2; i >= 0; --i) pushIdx(i);
    }

    // Order across active Show: upcoming decks after active deck, then earlier decks in the Show
    Show* activeShow = m_showViewModel ? m_showViewModel->activeShow() : nullptr;
    QList<int> lookaheadDeckIndices;
    if (activeShow && activeShow->deckCount() > 0 && m_showViewModel) {
        const int showStartFlat = m_showViewModel->flatIndexForShowDeck(activeShow, 0);
        const int activeDeckIdx = m_showViewModel->activeIndex() - showStartFlat;
        const int deckCount = activeShow->deckCount();
        for (int d = std::max(0, activeDeckIdx + 1); d < deckCount; ++d) {
            if (d != activeDeckIdx) lookaheadDeckIndices.append(d);
        }
        for (int d = std::min(deckCount - 1, activeDeckIdx - 1); d >= 0; --d) {
            if (d != activeDeckIdx && !lookaheadDeckIndices.contains(d)) lookaheadDeckIndices.append(d);
        }
    }

    auto getLayoutInfo = [&](const QString& layoutName,
                             const QString& screenName,
                             const QString& deckBgMedia,
                             const QString& deckBgFit = QStringLiteral("fill")) -> const StageProtocol::LayoutPayload& {
        return getCachedLayoutPayload(layoutName, screenName, deckBgMedia, deckBgFit);
    };

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        if (isScreenLocked(item.screenName)) continue;

        QList<ChromecastDisplayOutput::PrefetchMediaItem> prefetchItems;
        QSet<QString> seenMediaIds;

        const QString curBg = item.chromecastOutput->currentBackgroundImage();
        if (!curBg.isEmpty()) {
            seenMediaIds.insert(curBg);
        }
        const bool curHasSlideImage = item.chromecastOutput->hasSlideImageWidget();
        if (curHasSlideImage && !currentSlide.foregroundImage.isEmpty()) {
            seenMediaIds.insert(currentSlide.foregroundImage);
        }

        // Tier 1: Current deck lookahead slides
        const QString targetLayout = resolveLayoutForChromecastScreen(item.screenName, currentSlide);
        for (int idx : lookaheadIndices) {
            if (prefetchItems.size() >= kMaxChromecastPrefetch) break;
            const SlideData& slide = m_deck[idx];
            if (slide.foregroundImage.isEmpty() || seenMediaIds.contains(slide.foregroundImage)) {
                continue;
            }
            const QString slideLayout = resolveLayoutForChromecastScreen(item.screenName, slide);
            const bool slideShowsImage = (slideLayout == targetLayout)
                ? curHasSlideImage
                : getLayoutInfo(slideLayout, item.screenName, m_globalBackgroundMedia).hasSlideImageWidget;
            if (!slideShowsImage) {
                continue;
            }
            seenMediaIds.insert(slide.foregroundImage);
            prefetchItems.append({slide.foregroundImage, /*isSlideImage=*/true});
        }

        // Tier 2: Upcoming & other decks in the active Show (backgrounds + arranged media slides)
        if (activeShow && prefetchItems.size() < kMaxChromecastPrefetch) {
            const bool defaultToStage = (item.screenName.compare(QLatin1String("Audience"), Qt::CaseInsensitive) != 0);
            for (int dIdx : lookaheadDeckIndices) {
                if (prefetchItems.size() >= kMaxChromecastPrefetch) break;
                SlideDeck* otherDeck = activeShow->deckAt(dIdx);
                if (!otherDeck) continue;

                QString deckLayout = activeShow->deckLayoutForScreen(dIdx, item.screenName);
                if (deckLayout.isEmpty()) {
                    deckLayout = resolveDefaultLayoutFile(item.screenName, defaultToStage);
                }
                if (deckLayout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
                    deckLayout.chop(5);
                }
                if (deckLayout.isEmpty() || deckLayout.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
                    continue;
                }

                const StageProtocol::LayoutPayload& otherPayload =
                    getLayoutInfo(deckLayout, item.screenName, otherDeck->globalBackgroundMedia(), otherDeck->globalBackgroundFitMode());

                if (!otherPayload.backgroundImage.isEmpty() && !seenMediaIds.contains(otherPayload.backgroundImage)) {
                    seenMediaIds.insert(otherPayload.backgroundImage);
                    prefetchItems.append({otherPayload.backgroundImage, /*isSlideImage=*/false});
                }

                if (otherPayload.hasSlideImageWidget && prefetchItems.size() < kMaxChromecastPrefetch) {
                    Arrangement* arr = otherDeck->arrangement(otherDeck->activeArrangementName());
                    if (!arr && otherDeck->arrangementCount() > 0) {
                        arr = otherDeck->arrangementAt(0);
                    }
                    const QStringList seq = arr ? arr->sequence() : otherDeck->componentOrder();
                    const auto& comps = otherDeck->components();
                    for (const QString& compName : seq) {
                        if (prefetchItems.size() >= kMaxChromecastPrefetch) break;
                        const auto compIt = comps.constFind(compName);
                        if (compIt == comps.constEnd()) continue;
                        for (const SlideData& s : compIt.value()) {
                            if (prefetchItems.size() >= kMaxChromecastPrefetch) break;
                            if (!s.foregroundImage.isEmpty() && !seenMediaIds.contains(s.foregroundImage)) {
                                seenMediaIds.insert(s.foregroundImage);
                                prefetchItems.append({s.foregroundImage, /*isSlideImage=*/true});
                            }
                        }
                    }
                }
            }
        }

        item.chromecastOutput->setPrefetchMediaItems(prefetchItems);
    }

    if (hasAnyWeb) {
        constexpr int kMaxWebPrefetch = 3;
        const int webMaxDim = m_webStageServer->maxVideoDim();
        const QString normCurFg = StageProtocol::normalizeRemoteMediaId(currentSlide.foregroundImage);

        for (auto it = m_activeWebScreens.constBegin(); it != m_activeWebScreens.constEnd(); ++it) {
            const QString& screenName = it.key();
            if (isScreenLocked(screenName)) continue;

            QSet<QString> seenWebIds;
            const QString targetLayout = resolveLayoutForChromecastScreen(screenName, currentSlide);
            const StageProtocol::LayoutPayload& curPayload =
                getLayoutInfo(targetLayout, screenName, m_globalBackgroundMedia, m_globalBackgroundFitMode);
            if (!curPayload.backgroundImage.isEmpty()) {
                seenWebIds.insert(curPayload.backgroundImage);
                if (StageProtocol::isVideoFilePath(curPayload.backgroundImage)) {
                    StageProtocol::prewarmWebVideoCacheAsync(curPayload.backgroundImage, webMaxDim, true);
                }
            }
            if (curPayload.hasSlideImageWidget && !normCurFg.isEmpty()) {
                seenWebIds.insert(normCurFg);
                if (StageProtocol::isVideoFilePath(normCurFg)) {
                    StageProtocol::prewarmWebVideoCacheAsync(normCurFg, webMaxDim, true);
                }
            }

            QStringList upcomingIds;
            for (int idx : lookaheadIndices) {
                if (upcomingIds.size() >= kMaxWebPrefetch) break;
                const SlideData& slide = m_deck[idx];
                const QString normId = StageProtocol::normalizeRemoteMediaId(slide.foregroundImage);
                if (normId.isEmpty() || seenWebIds.contains(normId)) continue;
                const QString slideLayout = resolveLayoutForChromecastScreen(screenName, slide);
                const bool slideShowsImage = (slideLayout == targetLayout)
                    ? curPayload.hasSlideImageWidget
                    : getLayoutInfo(slideLayout, screenName, m_globalBackgroundMedia).hasSlideImageWidget;
                if (!slideShowsImage) continue;
                seenWebIds.insert(normId);
                upcomingIds.append(normId);
            }

            if (activeShow && upcomingIds.size() < kMaxWebPrefetch) {
                const bool defaultToStage = (screenName.compare(QLatin1String("Audience"), Qt::CaseInsensitive) != 0);
                for (int dIdx : lookaheadDeckIndices) {
                    if (upcomingIds.size() >= kMaxWebPrefetch) break;
                    SlideDeck* otherDeck = activeShow->deckAt(dIdx);
                    if (!otherDeck) continue;

                    QString deckLayout = activeShow->deckLayoutForScreen(dIdx, screenName);
                    if (deckLayout.isEmpty()) {
                        deckLayout = resolveDefaultLayoutFile(screenName, defaultToStage);
                    }
                    if (deckLayout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
                        deckLayout.chop(5);
                    }
                    if (deckLayout.isEmpty() || deckLayout.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0) {
                        continue;
                    }
                    const StageProtocol::LayoutPayload& otherPayload =
                        getLayoutInfo(deckLayout, screenName, otherDeck->globalBackgroundMedia(), otherDeck->globalBackgroundFitMode());
                    if (!otherPayload.backgroundImage.isEmpty() && !seenWebIds.contains(otherPayload.backgroundImage)) {
                        seenWebIds.insert(otherPayload.backgroundImage);
                        upcomingIds.append(otherPayload.backgroundImage);
                    }
                }
            }

            QJsonArray itemsArr;
            for (const QString& mediaId : upcomingIds) {
                const bool isVid = StageProtocol::isVideoFilePath(mediaId);
                if (isVid) {
                    StageProtocol::prewarmWebVideoCacheAsync(mediaId, webMaxDim, true);
                }
                QJsonObject entry;
                entry[QStringLiteral("id")] = mediaId;
                entry[QStringLiteral("rev")] = StageProtocol::computeMediaRevisionToken(mediaId, webMaxDim);
                entry[QStringLiteral("isVideo")] = isVid;
                itemsArr.append(entry);
            }
            QJsonObject prefetchMsg;
            prefetchMsg[QStringLiteral("type")] = QStringLiteral("prefetch");
            prefetchMsg[QStringLiteral("items")] = itemsArr;
            m_webStageServer->updateScreenPrefetch(screenName, StageProtocol::serializeCompactJson(prefetchMsg));
        }
    }
}

// ─── Start / Stop ───────────────────────────────────────────────────────────

void DisplayEngine::setupView(QQuickView* view, const ScreenConfig& config, bool isStage, int screenIndex) {
    QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.isEmpty()) return;

    QScreen* targetScreen = nullptr;
    if (config.hardwareDisplayIndex >= 0 && config.hardwareDisplayIndex < screens.size()) {
        targetScreen = screens[config.hardwareDisplayIndex];
    }

    const bool useFullscreenHardwareScanout = (targetScreen != nullptr && config.isFullscreen);
    QSurfaceFormat fmt = view->format();
    if (useFullscreenHardwareScanout) {
        // Fullscreen physical displays use an opaque XRGB8888 surface so Linux Wayland compositors
        // (Mutter/KWin) and X11 (_NET_WM_BYPASS_COMPOSITOR) engage direct KMS scanout with 0 alpha-blend pass.
        fmt.setAlphaBufferSize(0);
        view->setFormat(fmt);
        view->setColor(Qt::black);
    } else {
        // Windowed outputs retain an 8-bit alpha buffer for transparent desktop overlay workflows.
        fmt.setAlphaBufferSize(8);
        view->setFormat(fmt);
        view->setColor(QColor(0, 0, 0, 0));
    }

    view->setFlags(Qt::Window);
    view->setTitle("FOHMedia - " + config.name);
    view->setResizeMode(QQuickView::SizeRootObjectToView);

    if (m_hidePointer) {
        view->setCursor(QCursor(Qt::BlankCursor));
    } else {
        view->unsetCursor();
    }
    view->installEventFilter(this);

    // Load QML scene and bind role properties BEFORE mapping/showing the surface so Wayland/X11
    // never presents an uninitialized intermediate frame and avoids double binding evaluation.
    view->setSource(QUrl("qrc:/fohmedia/qml/LiveOutputWindow.qml"));
    if (view->status() == QQuickView::Error) {
        for (const auto& err : view->errors()) {
            std::cerr << "LiveOutputWindow QML Error (" << config.name.toStdString() << "): " << err.toString().toStdString() << std::endl;
        }
    }
    if (QQuickItem* root = view->rootObject()) {
        root->setProperty("isStage", isStage);
    }

    if (targetScreen) {
        view->setScreen(targetScreen);
        const QRect screenGeom = targetScreen->geometry();

        if (config.isFullscreen) {
            // Ensure QPlatformWindow exists before setScreen() + showFullScreen() so Wayland's
            // xdg_toplevel.set_fullscreen(wl_output) binds the exact target physical monitor.
            view->create();
            view->setScreen(targetScreen);
            view->setGeometry(screenGeom);
            view->showFullScreen();
        } else {
            int x = screenGeom.x() + (screenGeom.width() - config.width) / 2 + (screenIndex * 30);
            int y = screenGeom.y() + (screenGeom.height() - config.height) / 2 + (screenIndex * 30);
            view->setGeometry(x, y, config.width, config.height);
            view->show();
        }
    } else {
        // No hardware display assigned, open as window on primary screen
        QScreen* primary = QGuiApplication::primaryScreen();
        int px = primary ? primary->geometry().x() : 0;
        int py = primary ? primary->geometry().y() : 0;
        view->setGeometry(px + 50 + (screenIndex * 30), py + 50 + (screenIndex * 30), config.width, config.height);
        view->show();
    }
}

int DisplayEngine::activeVirtualOutputCount() const {
    int count = 0;
    for (const auto& item : m_screenViews) {
        if (item.virtualOutput && item.virtualOutput->isRunning()) {
            count++;
        }
    }
    return count;
}

VirtualDisplayOutput* DisplayEngine::virtualOutputForScreen(const QString& screenName) const {
    for (const auto& item : m_screenViews) {
        if (item.screenName == screenName && item.virtualOutput) {
            return item.virtualOutput.get();
        }
    }
    return nullptr;
}

int DisplayEngine::activeChromecastOutputCount() const {
    int count = 0;
    for (const auto& item : m_screenViews) {
        if (item.chromecastOutput && item.chromecastOutput->isRunning()) {
            count++;
        }
    }
    return count;
}

ChromecastDisplayOutput* DisplayEngine::chromecastOutputForScreen(const QString& screenName) const {
    for (const auto& item : m_screenViews) {
        if (item.screenName == screenName && item.chromecastOutput) {
            return item.chromecastOutput.get();
        }
    }
    return nullptr;
}

void DisplayEngine::start() {
    if (m_running) return;

    try {
        QList<QScreen*> screens = QGuiApplication::screens();

        for (auto& item : m_screenViews) {
            if (item.view) {
                item.view->close();
                item.view->deleteLater();
            }
            if (item.virtualOutput) {
                item.virtualOutput->stop();
                item.virtualOutput.reset();
            }
            if (item.chromecastOutput) {
                item.chromecastOutput->stop(false);
                item.chromecastOutput.reset();
            }
        }
        m_screenViews.clear();
    m_activeWebScreens.clear();
    if (m_webStageServer) {
        m_webStageServer->clearLiveScreens();
    }

        QList<ScreenConfig> screenConfigs;
        if (m_screenModel && !m_screenModel->screens().isEmpty()) {
            screenConfigs = m_screenModel->screens();
        } else {
            ScreenConfig aud;
            aud.name = "Audience";
            aud.hardwareDisplayIndex = m_opts.primaryDisplayIndex;
            ScreenConfig stg;
            stg.name = "Stage";
            stg.hardwareDisplayIndex = m_opts.stageDisplayIndex;
            screenConfigs.append(aud);
            if (stg.hardwareDisplayIndex != -2) {
                screenConfigs.append(stg);
            }
        }

        bool needsPhysicalDisplay = false;
        for (const auto& cfg : screenConfigs) {
            if (cfg.hardwareDisplayIndex == -2 || cfg.disabled || cfg.presentationDisabled) continue;
            if (!cfg.isVirtualObsDisplay() && !cfg.isChromecastDisplay() && !cfg.isWebDisplay()) {
                needsPhysicalDisplay = true;
                break;
            }
        }

        if (needsPhysicalDisplay && screens.isEmpty()) {
            throw std::runtime_error("No displays detected!");
        }

        m_activeWebScreens.clear();

        for (int i = 0; i < screenConfigs.size(); ++i) {
            const ScreenConfig& cfg = screenConfigs[i];
            if (cfg.hardwareDisplayIndex == -2 || cfg.disabled || cfg.presentationDisabled) continue; // Disabled screen

            if (cfg.servesWebViewers()) {
                m_activeWebScreens.insert(cfg.name, QStringLiteral("\x01__uninit__"));
                if (m_webStageServer && !m_webStageServer->isListening()) {
                    const int webPort = m_settingsManager ? m_settingsManager->webDisplayPort() : WebStageServer::kDefaultPort;
                    m_webStageServer->start(webPort);
                }
            }

            if (cfg.isWebDisplay()) {
                continue; // Pure headless web display; no local window or CastV2 client
            }

            bool isStage = (cfg.name.compare("Stage", Qt::CaseInsensitive) == 0);

            if (cfg.isVirtualObsDisplay()) {
                auto vOut = std::make_shared<VirtualDisplayOutput>(
                    m_qmlEngine, cfg.name, cfg.width, cfg.height, isStage, this);
                if (vOut->start()) {
                    m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, nullptr, vOut, nullptr});
                } else {
                    std::cerr << "DisplayEngine: Failed to start virtual display output for "
                              << cfg.name.toStdString() << std::endl;
                }
            } else if (cfg.isChromecastDisplay()) {
                const QString appId = m_settingsManager ? m_settingsManager->chromecastAppId().trimmed() : QString();
                if (appId.isEmpty()) {
                    emit errorOccurred(QStringLiteral("Chromecast screen '%1' requires a Custom Web Receiver App ID in Settings.")
                                           .arg(cfg.name));
                } else {
                    auto ccOut = std::make_shared<ChromecastDisplayOutput>(cfg, appId, m_chromecastManager, this);
                    if (m_settingsManager) {
                        ccOut->setMaxMediaDim(m_settingsManager->chromecastMaxImageDim());
                    }
                    connect(ccOut.get(), &ChromecastDisplayOutput::warningOccurred,
                            this, &DisplayEngine::errorOccurred);
                    if (ccOut->start()) {
                        m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, nullptr, nullptr, ccOut});
                    }
                }
            } else {
                QQuickView* view = m_qmlEngine ? new QQuickView(m_qmlEngine, nullptr) : new QQuickView();
                setupView(view, cfg, isStage, i);
                m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, view, nullptr, nullptr});
            }
        }

        m_running = true;
        m_runGeneration++;
        refreshForegroundVideoEpoch(true);
        updateCursorWatchTimerState();
        updateCursorVisibility();
        updateQmlContext(true); // Initial display is immediate
        
        emit started();
        emit isRunningChanged();
    } catch (const std::exception& e) {
        emit errorOccurred(QString::fromStdString(e.what()));
        stop();
    }
}

void DisplayEngine::stop() {
    m_runGeneration++;
    if (m_audienceTimer) {
        m_audienceTimer->stop();
    }
    if (m_cursorWatchTimer) {
        m_cursorWatchTimer->stop();
    }
    if (m_chromecastPrefetchTimer) {
        m_chromecastPrefetchTimer->stop();
    }
    const bool wasRunning = m_running;
    m_running = false;
    refreshForegroundVideoEpoch(false);
    m_hoveredDisplayView.clear();
    updateCursorVisibility();
    
    const bool stopChromecastApp = m_settingsManager ? m_settingsManager->chromecastStopOnEnd() : true;
    for (auto& item : m_screenViews) {
        if (item.view) {
            item.view->close();
            item.view->deleteLater();
        }
        if (item.virtualOutput) {
            item.virtualOutput->stop();
            item.virtualOutput.reset();
        }
        if (item.chromecastOutput) {
            item.chromecastOutput->stop(stopChromecastApp);
            item.chromecastOutput.reset();
        }
    }
    m_screenViews.clear();
    m_activeWebScreens.clear();
    if (m_webStageServer) {
        m_webStageServer->clearLiveScreens();
    }
    resetAllScreenControls();

    if (wasRunning) {
        emit stopped();
        emit isRunningChanged();
    }
}

void DisplayEngine::reconcileActiveOutputs() {
    if (!m_running || !m_screenModel) return;

    const QList<ScreenConfig> configs = m_screenModel->screens();
    const bool stopChromecastApp = m_settingsManager ? m_settingsManager->chromecastStopOnEnd() : true;

    QHash<QString, ScreenConfig> activeByKey;
    for (const ScreenConfig& cfg : configs) {
        if (cfg.hardwareDisplayIndex == ScreenConfig::DisabledDisplay || cfg.disabled || cfg.presentationDisabled) {
            continue;
        }
        activeByKey.insert(normalizeScreenKey(cfg.name), cfg);
    }

    // 1. Reconcile Web screens
    QStringList webToRemove;
    for (auto it = m_activeWebScreens.constBegin(); it != m_activeWebScreens.constEnd(); ++it) {
        const QString key = normalizeScreenKey(it.key());
        const auto cfgIt = activeByKey.constFind(key);
        if (cfgIt == activeByKey.constEnd() || !cfgIt->servesWebViewers()) {
            webToRemove.append(it.key());
        }
    }
    for (const QString& removedName : webToRemove) {
        m_activeWebScreens.remove(removedName);
        if (m_webStageServer) {
            m_webStageServer->clearLiveScreen(removedName);
        }
    }

    QStringList newlyAddedScreens;
    for (const ScreenConfig& cfg : configs) {
        if (cfg.hardwareDisplayIndex == ScreenConfig::DisabledDisplay || cfg.disabled || cfg.presentationDisabled) {
            continue;
        }
        if (cfg.servesWebViewers()) {
            bool exists = false;
            for (auto it = m_activeWebScreens.constBegin(); it != m_activeWebScreens.constEnd(); ++it) {
                if (normalizeScreenKey(it.key()) == normalizeScreenKey(cfg.name)) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                m_activeWebScreens.insert(cfg.name, QStringLiteral("\x01__uninit__"));
                if (m_webStageServer && !m_webStageServer->isListening()) {
                    const int webPort = m_settingsManager ? m_settingsManager->webDisplayPort() : WebStageServer::kDefaultPort;
                    m_webStageServer->start(webPort);
                }
                newlyAddedScreens.append(cfg.name);
            }
        }
    }

    // 2. Reconcile local & Chromecast outputs without disturbing unchanged active displays
    for (qsizetype i = m_screenViews.size() - 1; i >= 0; --i) {
        ScreenViewInfo& item = m_screenViews[i];
        const QString key = normalizeScreenKey(item.screenName);
        const auto cfgIt = activeByKey.constFind(key);
        const bool shouldExist = (cfgIt != activeByKey.constEnd()) &&
                                 !cfgIt->isWebDisplay() &&
                                 (cfgIt->hardwareDisplayIndex == item.hardwareDisplayIndex);
        if (!shouldExist) {
            if (item.view) {
                if (m_hoveredDisplayView == item.view) {
                    m_hoveredDisplayView.clear();
                }
                item.view->close();
                item.view->deleteLater();
            }
            if (item.virtualOutput) {
                item.virtualOutput->stop();
                item.virtualOutput.reset();
            }
            if (item.chromecastOutput) {
                item.chromecastOutput->stop(stopChromecastApp);
                item.chromecastOutput.reset();
            }
            m_screenViews.removeAt(i);
        }
    }

    const QList<QScreen*> hwScreens = QGuiApplication::screens();
    for (int i = 0; i < configs.size(); ++i) {
        const ScreenConfig& cfg = configs[i];
        if (cfg.hardwareDisplayIndex == ScreenConfig::DisabledDisplay || cfg.disabled || cfg.presentationDisabled) {
            continue;
        }
        if (cfg.isWebDisplay()) {
            continue;
        }
        const QString key = normalizeScreenKey(cfg.name);
        bool alreadyActive = false;
        for (const auto& item : m_screenViews) {
            if (normalizeScreenKey(item.screenName) == key) {
                alreadyActive = true;
                break;
            }
        }
        if (alreadyActive) continue;

        const bool isStage = (cfg.name.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0);
        if (cfg.isVirtualObsDisplay()) {
            auto vOut = std::make_shared<VirtualDisplayOutput>(
                m_qmlEngine, cfg.name, cfg.width, cfg.height, isStage, this);
            if (vOut->start()) {
                m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, nullptr, vOut, nullptr});
                newlyAddedScreens.append(cfg.name);
            }
        } else if (cfg.isChromecastDisplay()) {
            const QString appId = m_settingsManager ? m_settingsManager->chromecastAppId().trimmed() : QString();
            if (appId.isEmpty()) {
                emit errorOccurred(QStringLiteral("Chromecast screen '%1' requires a Custom Web Receiver App ID in Settings.")
                                       .arg(cfg.name));
            } else {
                auto ccOut = std::make_shared<ChromecastDisplayOutput>(cfg, appId, m_chromecastManager, this);
                if (m_settingsManager) {
                    ccOut->setMaxMediaDim(m_settingsManager->chromecastMaxImageDim());
                }
                connect(ccOut.get(), &ChromecastDisplayOutput::warningOccurred,
                        this, &DisplayEngine::errorOccurred);
                if (ccOut->start()) {
                    m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, nullptr, nullptr, ccOut});
                    newlyAddedScreens.append(cfg.name);
                }
            }
        } else if (!hwScreens.isEmpty()) {
            QQuickView* view = m_qmlEngine ? new QQuickView(m_qmlEngine, nullptr) : new QQuickView();
            setupView(view, cfg, isStage, i);
            m_screenViews.append({cfg.name, cfg.hardwareDisplayIndex, view, nullptr, nullptr});
            newlyAddedScreens.append(cfg.name);
        }
    }

    updateCursorWatchTimerState();
    updateCursorVisibility();

    for (const QString& addedName : newlyAddedScreens) {
        if (isScreenLocked(addedName)) {
            const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(addedName));
            if (ctrlIt == m_screenControls.constEnd()) continue;
            for (const auto& item : m_screenViews) {
                if (normalizeScreenKey(item.screenName) != normalizeScreenKey(addedName)) continue;
                if (QQuickItem* root = item.rootObject()) {
                    const bool suppressBg = shouldSuppressDeckBackground(item.screenName, ctrlIt->frozenLayoutName);
                    root->setProperty("layoutName", ctrlIt->frozenLayoutName);
                    root->setProperty("slideText", ctrlIt->frozenSlideText);
                    root->setProperty("nextSlideText", ctrlIt->frozenNextSlideText);
                    root->setProperty("transitionType", QStringLiteral("Cut"));
                    root->setProperty("transitionDurationMs", 0);
                    root->setProperty("globalBackgroundFitMode", ctrlIt->frozenGlobalBackgroundFitMode);
                    root->setProperty("globalBackgroundMedia", suppressBg ? QString() : ctrlIt->frozenGlobalBackgroundMedia);
                    root->setProperty("foregroundMedia", ctrlIt->frozenForegroundMedia);
                    root->setProperty("clearForeground", ctrlIt->frozenClearForeground);
                    root->setProperty("clearBackground", ctrlIt->frozenClearBackground);
                    root->setProperty("slideCountText", ctrlIt->frozenSlideCountText);
                    root->setProperty("groupSlideCountText", ctrlIt->frozenGroupSlideCountText);
                    root->setProperty("componentGroupName", ctrlIt->frozenComponentName);
                    root->setProperty("nextComponentGroupName", ctrlIt->frozenNextComponentName);
                    root->setProperty("showProgressHtml", ctrlIt->frozenShowProgressHtml);
                    root->setProperty("minimapTypes", ctrlIt->frozenMinimapTypes);
                    root->setProperty("minimapActiveIndex", ctrlIt->frozenSlideIndex);
                    root->setProperty("currentSlideIndex", ctrlIt->frozenSlideIndex);
                    root->setProperty("screenLocked", true);
                    QMetaObject::invokeMethod(root, "checkTransition", Qt::DirectConnection);
                    root->setProperty("transitionType", m_transitionType);
                    root->setProperty("transitionDurationMs", m_transitionDurationMs);
                    if (item.virtualOutput) item.virtualOutput->renderNextFrame();
                }
                if (item.chromecastOutput) {
                    item.chromecastOutput->updateLayout(getCachedLayoutPayload(ctrlIt->frozenLayoutName, item.screenName, ctrlIt->frozenGlobalBackgroundMedia, ctrlIt->frozenGlobalBackgroundFitMode));
                    const QJsonObject screenObj = buildChromecastStateJsonForScreen(item.screenName, buildChromecastStateJson());
                    item.chromecastOutput->updateState(StageProtocol::serializeCompactJson(screenObj), screenObj.value(QStringLiteral("foregroundImage")).toString());
                }
            }
            if (m_webStageServer) {
                for (auto it = m_activeWebScreens.begin(); it != m_activeWebScreens.end(); ++it) {
                    if (normalizeScreenKey(it.key()) != normalizeScreenKey(addedName)) continue;
                    const auto& payload = getCachedLayoutPayload(ctrlIt->frozenLayoutName, it.key(), ctrlIt->frozenGlobalBackgroundMedia, ctrlIt->frozenGlobalBackgroundFitMode);
                    m_webStageServer->updateScreenLayout(it.key(), payload);
                    const QString bgRev = payload.backgroundImage.isEmpty()
                        ? QString()
                        : StageProtocol::computeMediaRevisionToken(payload.backgroundImage);
                    it.value() = ctrlIt->frozenLayoutName + QLatin1Char('|') + payload.backgroundImage + QLatin1Char('|') + payload.backgroundFitMode + QLatin1Char('|') + bgRev;
                    const QJsonObject screenObj = buildChromecastStateJsonForScreen(it.key(), buildChromecastStateJson());
                    m_webStageServer->updateScreenState(it.key(), StageProtocol::serializeCompactJson(screenObj));
                }
            }
        } else {
            applySingleScreenUpdate(addedName);
        }
    }
}

void DisplayEngine::applySingleScreenUpdate(const QString& screenName) {
    if (!m_running) return;
    const QString targetKey = normalizeScreenKey(screenName);
    if (isScreenLocked(screenName)) return;

    SlideData currentSlide;
    QString nextSlideLines;
    if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < static_cast<int>(m_deck.size())) {
        currentSlide = m_deck[m_currentSlideIndex];
    }
    if (!m_deck.isEmpty() && m_currentSlideIndex + 1 < static_cast<int>(m_deck.size())) {
        nextSlideLines = m_deck[m_currentSlideIndex + 1].lines.join("\n");
    }

    const int slideIdx = m_currentSlideIndex;
    const QString slideText = currentSlide.lines.join("\n");
    const bool clearFg = isScreenForegroundCleared(screenName);
    const bool clearBg = isScreenBackgroundCleared(screenName);

    for (const auto& item : m_screenViews) {
        if (normalizeScreenKey(item.screenName) != targetKey) continue;

        if (QQuickItem* root = item.rootObject()) {
            const QString layout = resolveLayoutForScreen(item.screenName, currentSlide);
            const bool suppressBg = shouldSuppressDeckBackground(item.screenName, layout);
            root->setProperty("globalBackgroundFitMode", m_globalBackgroundFitMode);
            root->setProperty("globalBackgroundMedia", suppressBg ? QString() : m_globalBackgroundMedia);
            root->setProperty("layoutName", layout);
            root->setProperty("slideText", slideText);
            root->setProperty("nextSlideText", nextSlideLines);
            root->setProperty("transitionType", m_transitionType);
            root->setProperty("transitionDurationMs", m_transitionDurationMs);
            root->setProperty("foregroundMedia", currentSlide.foregroundImage);
            root->setProperty("clearForeground", clearFg);
            root->setProperty("clearBackground", clearBg);
            applyLiveRootMetadata(root);
            root->setProperty("currentSlideIndex", slideIdx);
            QMetaObject::invokeMethod(root, "checkTransition", Qt::DirectConnection);
            if (item.virtualOutput) {
                item.virtualOutput->renderNextFrame();
            }
        }

        if (item.chromecastOutput) {
            const QString targetLayout = resolveLayoutForChromecastScreen(item.screenName, currentSlide);
            const auto& payload = getCachedLayoutPayload(targetLayout, item.screenName, m_globalBackgroundMedia, m_globalBackgroundFitMode);
            if (!item.chromecastOutput->hasLayout() ||
                item.chromecastOutput->currentLayoutName() != targetLayout ||
                item.chromecastOutput->currentBackgroundImage() != payload.backgroundImage ||
                item.chromecastOutput->currentBackgroundFitMode() != payload.backgroundFitMode) {
                item.chromecastOutput->updateLayout(payload);
            }
            const QJsonObject baseStateObj = buildChromecastStateJson();
            const QJsonObject screenObj = buildChromecastStateJsonForScreen(item.screenName, baseStateObj);
            const QString effFg = screenObj.value(QStringLiteral("foregroundImage")).toString();
            item.chromecastOutput->updateState(StageProtocol::serializeCompactJson(screenObj), effFg);
        }
    }

    if (m_webStageServer) {
        for (auto it = m_activeWebScreens.begin(); it != m_activeWebScreens.end(); ++it) {
            if (normalizeScreenKey(it.key()) != targetKey) continue;
            const QString targetLayout = resolveLayoutForChromecastScreen(it.key(), currentSlide);
            const auto& payload = getCachedLayoutPayload(targetLayout, it.key(), m_globalBackgroundMedia, m_globalBackgroundFitMode);
            const QString bgRev = payload.backgroundImage.isEmpty()
                ? QString()
                : StageProtocol::computeMediaRevisionToken(payload.backgroundImage);
            const QString targetSig = targetLayout + QLatin1Char('|') + payload.backgroundImage + QLatin1Char('|') + payload.backgroundFitMode + QLatin1Char('|') + bgRev;
            if (it.value() != targetSig) {
                m_webStageServer->updateScreenLayout(it.key(), payload);
                it.value() = targetSig;
            }
            const QJsonObject baseStateObj = buildChromecastStateJson();
            const QJsonObject screenObj = buildChromecastStateJsonForScreen(it.key(), baseStateObj);
            m_webStageServer->updateScreenState(it.key(), StageProtocol::serializeCompactJson(screenObj));
        }
    }
}

void DisplayEngine::applyAudienceUpdate() {
    if (!m_running) return;

    SlideData currentSlide;
    QString nextSlideLines;

    if (!m_deck.isEmpty() && m_currentSlideIndex < static_cast<int>(m_deck.size())) {
        currentSlide = m_deck[m_currentSlideIndex];
    }

    if (!m_deck.isEmpty() && m_currentSlideIndex + 1 < static_cast<int>(m_deck.size())) {
        nextSlideLines = m_deck[m_currentSlideIndex + 1].lines.join("\n");
    }

    const int slideIdx = m_currentSlideIndex;
    const QString transType = m_transitionType;
    const int transDur = m_transitionDurationMs;
    const QString bgMedia = m_globalBackgroundMedia;
    const QString bgFit = m_globalBackgroundFitMode;

    for (const auto& item : m_screenViews) {
        QQuickItem* root = item.rootObject();
        if (!root) continue;

        const QString& sName = item.screenName;
        bool isStage = (sName.compare("Stage", Qt::CaseInsensitive) == 0);
        if (isStage) continue; // Stage is updated immediately in updateQmlContext
        if (isScreenLocked(sName)) continue; // Frozen display ignores updates

        const QString layout = resolveLayoutForScreen(sName, currentSlide);
        const bool suppressBg = shouldSuppressDeckBackground(sName, layout);
        QString slideText = currentSlide.lines.join("\n");

        root->setProperty("globalBackgroundFitMode", bgFit);
        root->setProperty("globalBackgroundMedia", suppressBg ? QString() : bgMedia);
        root->setProperty("layoutName", layout);
        root->setProperty("slideText", slideText);
        root->setProperty("nextSlideText", nextSlideLines);
        root->setProperty("transitionType", transType);
        root->setProperty("transitionDurationMs", transDur);
        root->setProperty("foregroundMedia", currentSlide.foregroundImage);
        root->setProperty("clearForeground", isScreenForegroundCleared(sName));
        root->setProperty("clearBackground", isScreenBackgroundCleared(sName));
        applyLiveRootMetadata(root);
        root->setProperty("currentSlideIndex", slideIdx);
        QMetaObject::invokeMethod(root, "checkTransition", Qt::DirectConnection);

        if (item.virtualOutput) {
            item.virtualOutput->renderNextFrame();
        }
    }
}

void DisplayEngine::updateQmlContext(bool immediate) {
    if (!m_running) return;
    
    SlideData currentSlide;
    QString nextSlideLines;
    
    if (!m_deck.isEmpty() && m_currentSlideIndex < static_cast<int>(m_deck.size())) {
        currentSlide = m_deck[m_currentSlideIndex];
    }
    
    if (!m_deck.isEmpty() && m_currentSlideIndex + 1 < static_cast<int>(m_deck.size())) {
        nextSlideLines = m_deck[m_currentSlideIndex + 1].lines.join("\n");
    }

    const int slideIdx = m_currentSlideIndex;
    const QString transType = m_transitionType;
    const int transDur = m_transitionDurationMs;
    const QString bgMedia = m_globalBackgroundMedia;
    const QString bgFit = m_globalBackgroundFitMode;
    const QString slideText = currentSlide.lines.join("\n");

    // 1. Prioritize Native GPU windows and OBS Virtual Displays FIRST on the operator input hot path
    for (const auto& item : m_screenViews) {
        QQuickItem* root = item.rootObject();
        if (!root) continue;

        const QString& sName = item.screenName;
        if (isScreenLocked(sName)) continue; // Frozen display ignores updates
        bool isStage = (sName.compare("Stage", Qt::CaseInsensitive) == 0);

        if (isStage || immediate || m_audienceDelayMs <= 0) {
            const QString layout = resolveLayoutForScreen(sName, currentSlide);
            const bool suppressBg = shouldSuppressDeckBackground(sName, layout);

            // Stage and non-delayed updates apply immediately (0 ms latency)
            root->setProperty("globalBackgroundFitMode", bgFit);
            root->setProperty("globalBackgroundMedia", suppressBg ? QString() : bgMedia);
            root->setProperty("layoutName", layout);
            root->setProperty("slideText", slideText);
            root->setProperty("nextSlideText", nextSlideLines);
            root->setProperty("transitionType", transType);
            root->setProperty("transitionDurationMs", transDur);
            root->setProperty("foregroundMedia", currentSlide.foregroundImage);
            root->setProperty("clearForeground", isScreenForegroundCleared(sName));
            root->setProperty("clearBackground", isScreenBackgroundCleared(sName));
            applyLiveRootMetadata(root);
            root->setProperty("currentSlideIndex", slideIdx);
            QMetaObject::invokeMethod(root, "checkTransition", Qt::DirectConnection);

            if (item.virtualOutput) {
                item.virtualOutput->renderNextFrame();
            }
        }
    }

    if (immediate || m_audienceDelayMs <= 0) {
        if (m_audienceTimer) m_audienceTimer->stop();
        // All screens (Stage + Audience) were already updated above; avoid double-updating Audience.
    } else {
        bool audienceAlreadyMatches = true;
        for (const auto& item : m_screenViews) {
            QQuickItem* root = item.rootObject();
            if (!root) continue;
            if (item.screenName.compare("Stage", Qt::CaseInsensitive) == 0) continue;
            if (isScreenLocked(item.screenName)) continue;
            QString curText = root->property("displayedSlideText").toString();
            QString curLayout = root->property("displayedLayoutName").toString();
            QString curBgMedia = root->property("globalBackgroundMedia").toString();
            QString curBgFit = root->property("globalBackgroundFitMode").toString();
            QString curFgMedia = root->property("displayedForegroundMedia").toString();
            bool curClearFg = root->property("clearForeground").toBool();
            bool curClearBg = root->property("clearBackground").toBool();
            bool wantClearFg = isScreenForegroundCleared(item.screenName);
            bool wantClearBg = isScreenBackgroundCleared(item.screenName);
            QString newText = wantClearFg ? QString() : currentSlide.lines.join("\n");
            QString newFgMedia = wantClearFg ? QString() : currentSlide.foregroundImage;
            const QString layoutFile = resolveLayoutForScreen(item.screenName, currentSlide);
            const QString wantBgMedia = shouldSuppressDeckBackground(item.screenName, layoutFile) ? QString() : bgMedia;
            if (curText != newText || curLayout != layoutFile ||
                curBgMedia != wantBgMedia || curBgFit != bgFit || curFgMedia != newFgMedia ||
                curClearFg != wantClearFg || curClearBg != wantClearBg) {
                audienceAlreadyMatches = false;
                break;
            }
        }

        if (audienceAlreadyMatches) {
            if (m_audienceTimer) m_audienceTimer->stop();
            applyAudienceUpdate();
        } else {
            // Cancel any pending delayed audience update and restart with the latest target state
            if (m_audienceTimer) {
                m_audienceTimer->stop();
                m_audienceTimer->start(m_audienceDelayMs);
            }
        }
    }

    // 2. Dispatch Chromecast & Web updates AFTER Native physical windows and OBS virtual displays are scheduled
    updateChromecastOutputs(immediate);
}

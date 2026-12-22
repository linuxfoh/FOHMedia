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

QString DisplayEngine::currentLayoutName() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return "Default";
    QString layout = m_deck[m_currentSlideIndex].layouts.value("Audience", "Default.fohl");
    return layout.isEmpty() ? "Default" : layout.replace(".fohl", "");
}

QString DisplayEngine::currentStageLayoutName() const {
    if (m_deck.isEmpty() || m_currentSlideIndex >= m_deck.size()) return "StageDefault";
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

QString DisplayEngine::resolveLayoutForScreen(const QString& screenName, const SlideData& slide) const {
    QString layoutFile = slide.layouts.value(screenName);
    if (layoutFile.isEmpty()) {
        const bool isStage = (screenName.compare(QLatin1String("Stage"), Qt::CaseInsensitive) == 0);
        layoutFile = resolveDefaultLayoutFile(screenName, isStage);
    }
    if (layoutFile.endsWith(QLatin1String(".fohl"))) {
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

QVariantMap DisplayEngine::screenEffectivePreviewState(const QString& screenName) const {
    QVariantMap out;
    const QString key = normalizeScreenKey(screenName);
    const auto it = m_screenControls.constFind(key);

    if (it != m_screenControls.constEnd() && it->locked) {
        out[QStringLiteral("layoutName")] = it->frozenLayoutName;
        out[QStringLiteral("slideText")] = it->frozenSlideText;
        out[QStringLiteral("nextSlideText")] = it->frozenNextSlideText;
        out[QStringLiteral("foregroundMedia")] = it->frozenForegroundMedia;
        out[QStringLiteral("globalBackgroundMedia")] = it->frozenGlobalBackgroundMedia;
        out[QStringLiteral("clearForeground")] = it->frozenClearForeground;
        out[QStringLiteral("clearBackground")] = it->frozenClearBackground;
        out[QStringLiteral("locked")] = true;
        return out;
    }

    SlideData currentSlide;
    if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        currentSlide = m_deck[m_currentSlideIndex];
    }

    out[QStringLiteral("layoutName")] = resolveLayoutForScreen(screenName, currentSlide);
    out[QStringLiteral("slideText")] = currentSlideText();
    out[QStringLiteral("nextSlideText")] = currentNextSlideText();
    out[QStringLiteral("foregroundMedia")] = currentSlide.foregroundImage;
    out[QStringLiteral("globalBackgroundMedia")] = m_globalBackgroundMedia;
    out[QStringLiteral("clearForeground")] = (it != m_screenControls.constEnd()) ? it->clearForeground : false;
    out[QStringLiteral("clearBackground")] = (it != m_screenControls.constEnd()) ? it->clearBackground : false;
    out[QStringLiteral("locked")] = false;
    return out;
}

bool DisplayEngine::setScreenClearForeground(const QString& screenName, bool cleared) {
    const QString key = normalizeScreenKey(screenName);
    if (key.isEmpty()) return false;

    ScreenControlState& st = m_screenControls[key];
    if (st.locked) {
        return false; // Blocked while locked
    }
    if (st.clearForeground == cleared) {
        return true;
    }
    st.clearForeground = cleared;
    m_screenControlsRevision++;
    applySingleScreenUpdate(screenName);
    emit screenControlStateChanged(screenName);
    emit screenControlsRevisionChanged();
    return true;
}

bool DisplayEngine::setScreenClearBackground(const QString& screenName, bool cleared) {
    const QString key = normalizeScreenKey(screenName);
    if (key.isEmpty()) return false;

    ScreenControlState& st = m_screenControls[key];
    if (st.locked) {
        return false; // Blocked while locked
    }
    if (st.clearBackground == cleared) {
        return true;
    }
    st.clearBackground = cleared;
    m_screenControlsRevision++;
    applySingleScreenUpdate(screenName);
    emit screenControlStateChanged(screenName);
    emit screenControlsRevisionChanged();
    return true;
}

void DisplayEngine::setScreenLocked(const QString& screenName, bool locked) {
    const QString key = normalizeScreenKey(screenName);
    if (key.isEmpty()) return;

    ScreenControlState& st = m_screenControls[key];
    if (st.locked == locked) {
        return;
    }

    if (locked) {
        // Capture exact visual state at the moment of locking
        SlideData currentSlide;
        if (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
            currentSlide = m_deck[m_currentSlideIndex];
        }
        st.frozenLayoutName = resolveLayoutForScreen(screenName, currentSlide);
        st.frozenSlideText = currentSlideText();
        st.frozenNextSlideText = currentNextSlideText();
        st.frozenForegroundMedia = currentSlide.foregroundImage;
        st.frozenGlobalBackgroundMedia = m_globalBackgroundMedia;
        st.frozenSlideIndex = m_currentSlideIndex;
        st.frozenClearForeground = st.clearForeground;
        st.frozenClearBackground = st.clearBackground;
        st.locked = true;
    } else {
        // Unlocking resets pre-lock clear flags and immediately catches up to the live slide
        st.locked = false;
        st.clearForeground = false;
        st.clearBackground = false;
        st.frozenClearForeground = false;
        st.frozenClearBackground = false;
        applySingleScreenUpdate(screenName);
    }

    m_screenControlsRevision++;
    emit screenControlStateChanged(screenName);
    emit screenControlsRevisionChanged();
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
    for (const QString& name : names) {
        if (isScreenLocked(name)) continue;
        setScreenClearForeground(name, clearForeground);
        setScreenClearBackground(name, clearBackground);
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
    for (const QString& name : names) {
        setScreenLocked(name, locked);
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
    if (layoutName.isEmpty()) return QJsonArray();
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
    // Determine the next allCaps state based on current stage layout
    if (m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        const auto& slide = m_deck[m_currentSlideIndex];
        QString layoutFile = slide.layouts.value("Stage", "StageDefault.fohl");
        if (!layoutFile.endsWith(".fohl")) layoutFile += ".fohl";
        QString layoutPath = QDir(Library::layoutsDir()).filePath(layoutFile);
        
        QFile file(layoutPath);
        if (file.open(QIODevice::ReadOnly)) {
            QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject()) {
                SlideLayout layout = SlideLayout::fromJson(doc.object());
                return layout.nextAllCaps;
            }
        }
    }
    return false;
}

int DisplayEngine::currentNextAlignment() const {
    if (m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size()) {
        const auto& slide = m_deck[m_currentSlideIndex];
        QString layoutFile = slide.layouts.value("Stage", "StageDefault.fohl");
        if (!layoutFile.endsWith(".fohl")) layoutFile += ".fohl";
        QString layoutPath = QDir(Library::layoutsDir()).filePath(layoutFile);
        
        QFile file(layoutPath);
        if (file.open(QIODevice::ReadOnly)) {
            QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject()) {
                SlideLayout layout = SlideLayout::fromJson(doc.object());
                return static_cast<int>(layout.nextAlignment);
            }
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
    bool hasLocalView = false;
    if (m_running && m_hidePointer) {
        for (const auto& item : m_screenViews) {
            if (item.view) {
                hasLocalView = true;
                break;
            }
        }
    }
    if (hasLocalView) {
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
    } else if (!shouldHide && m_cursorOverridden) {
        QGuiApplication::restoreOverrideCursor();
#ifdef Q_OS_MACOS
        CGDisplayShowCursor(kCGDirectMainDisplay);
#endif
        m_cursorOverridden = false;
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
}

DisplayEngine::~DisplayEngine() {
    stop();
}

// ─── Slide Data Access ──────────────────────────────────────────────────────

void DisplayEngine::setSlidesContent(const QList<SlideData>& slides)
{
    m_deck = slides;
    m_currentSlideIndex = 0;
    resetUnlockedScreenClears();
    rebuildMinimapTypes();
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::updateSlidesContent(const QList<SlideData>& slides, int newSlideIndex)
{
    if (slides.isEmpty()) {
        m_deck = slides;
        m_currentSlideIndex = 0;
        resetUnlockedScreenClears();
        rebuildMinimapTypes();
        updateQmlContext();
        emit slideIndexChanged(m_currentSlideIndex);
        emit currentSlideChanged();
        return;
    }

    if (newSlideIndex >= 0) {
        m_deck = slides;
        m_currentSlideIndex = qBound(0, newSlideIndex, static_cast<int>(m_deck.size()) - 1);
        resetUnlockedScreenClears();
        rebuildMinimapTypes();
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
        if (bestMatchIndex == -1 && !oldSlide.lines.isEmpty() && !oldSlide.lines.first().isEmpty()) {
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
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::jumpToSlide(size_t index) {
    if (m_deck.isEmpty() || static_cast<qsizetype>(index) >= m_deck.size()) return;

    m_currentSlideIndex = static_cast<int>(index);
    resetUnlockedScreenClears();
    updateQmlContext();
    emit slideIndexChanged(m_currentSlideIndex);
    emit currentSlideChanged();
}

void DisplayEngine::clearLayoutCache() {
    m_defaultLayoutFileCache.clear();
}

void DisplayEngine::onLayoutSaved(const QString& layoutName) {
    m_defaultLayoutFileCache.clear();
    if (!m_running || layoutName.isEmpty()) return;
    QString normalized = layoutName;
    if (normalized.endsWith(QLatin1String(".fohl"))) normalized.chop(5);

    StageProtocol::LayoutPayload builtPayload;
    auto ensureBuilt = [&]() -> const StageProtocol::LayoutPayload& {
        if (!builtPayload.isValid()) {
            const bool isDisabled = (normalized.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0);
            builtPayload = StageProtocol::buildLayoutPayload(loadSlideLayout(normalized), normalized, isDisabled);
        }
        return builtPayload;
    };

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        if (item.chromecastOutput->currentLayoutName().compare(normalized, Qt::CaseInsensitive) == 0) {
            item.chromecastOutput->updateLayout(ensureBuilt());
        }
    }

    if (m_webStageServer && !m_activeWebScreens.isEmpty()) {
        for (auto it = m_activeWebScreens.constBegin(); it != m_activeWebScreens.constEnd(); ++it) {
            if (it.value().compare(normalized, Qt::CaseInsensitive) == 0) {
                m_webStageServer->updateScreenLayout(it.key(), ensureBuilt());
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
        state[QStringLiteral("slideText")] = effClearFg ? QString() : it->frozenSlideText;
        state[QStringLiteral("nextSlideText")] = effClearFg ? QString() : it->frozenNextSlideText;
        state[QStringLiteral("foregroundImage")] = effClearFg ? QString() : it->frozenForegroundMedia;
    } else if (effClearFg) {
        state[QStringLiteral("slideText")] = QString();
        state[QStringLiteral("nextSlideText")] = QString();
        state[QStringLiteral("foregroundImage")] = QString();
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
            ? m_deck[m_currentSlideIndex].foregroundImage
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
    QString layoutFile = currentSlide.layouts.value(screenName);
    if (layoutFile.isEmpty()) {
        const bool defaultToStage = (screenName.compare(QLatin1String("Audience"), Qt::CaseInsensitive) != 0);
        layoutFile = resolveDefaultLayoutFile(screenName, defaultToStage);
    }
    if (layoutFile.endsWith(QLatin1String(".fohl"))) {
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
    state[QStringLiteral("foregroundImage")] =
        (!m_deck.isEmpty() && m_currentSlideIndex >= 0 && m_currentSlideIndex < m_deck.size())
            ? m_deck[m_currentSlideIndex].foregroundImage
            : QString();

    // ShowProgress (structured setlist matching ShowViewModel::showProgressText)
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
    state[QStringLiteral("showProgress")] = showProgressObj;

    // Minimap with resolved component colors
    QJsonArray minimapArr;
    for (int i = 0; i < m_deck.size(); ++i) {
        const QString& compName = m_deck[i].componentName;
        QColor segColor(QStringLiteral("#2d2d2d"));
        if (m_componentColorResolver) {
            segColor = m_componentColorResolver(compName, segColor);
        }
        QJsonObject seg;
        seg[QStringLiteral("color")] = StageProtocol::toCssColor(segColor);
        seg[QStringLiteral("isActive")] = (i == m_currentSlideIndex);
        minimapArr.append(seg);
    }
    state[QStringLiteral("minimap")] = minimapArr;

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
    const QJsonObject baseStateObj = buildChromecastStateJson();
    const QByteArray stateUtf8 = StageProtocol::serializeCompactJson(baseStateObj);
    QHash<QString, StageProtocol::LayoutPayload> builtLayouts;
    auto getOrBuildLayout = [&](const QString& layoutName) -> const StageProtocol::LayoutPayload& {
        const QString key = layoutName.toLower();
        auto it = builtLayouts.find(key);
        if (it == builtLayouts.end()) {
            const bool isDisabled = (key == QLatin1String("disabled"));
            it = builtLayouts.insert(key, StageProtocol::buildLayoutPayload(loadSlideLayout(layoutName), layoutName, isDisabled));
        }
        return it.value();
    };

    // Build a prioritized lookahead list of upcoming slide images in the active deck
    // so Chromecasts silently preload them into their 24-image Blob LRU cache before navigation.
    // Order: next 2 slides -> previous slide -> remaining forward slides -> earlier slides (max 14 unique).
    constexpr int kMaxChromecastPrefetch = 14;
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

    for (const auto& item : m_screenViews) {
        if (!item.chromecastOutput) continue;
        if (isScreenLocked(item.screenName)) continue; // Frozen: keep current layout & slide untouched

        const QString targetLayout = resolveLayoutForChromecastScreen(item.screenName, currentSlide);
        if (forceLayoutRefresh || item.chromecastOutput->currentLayoutName() != targetLayout) {
            item.chromecastOutput->updateLayout(getOrBuildLayout(targetLayout));
        }
        const auto ctrlIt = m_screenControls.constFind(normalizeScreenKey(item.screenName));
        const bool hasClear = ctrlIt != m_screenControls.constEnd() && (ctrlIt->clearForeground || ctrlIt->clearBackground);
        if (!hasClear) {
            item.chromecastOutput->updateState(stateUtf8, currentSlide.foregroundImage);
        } else {
            const QJsonObject screenObj = buildChromecastStateJsonForScreen(item.screenName, baseStateObj);
            const QString effFg = screenObj.value(QStringLiteral("foregroundImage")).toString();
            item.chromecastOutput->updateState(StageProtocol::serializeCompactJson(screenObj), effFg);
        }

        QStringList prefetchIds;
        QSet<QString> seenPrefetch;
        if (!currentSlide.foregroundImage.isEmpty()) {
            seenPrefetch.insert(currentSlide.foregroundImage);
        }
        const bool curHasSlideImage = item.chromecastOutput->hasSlideImageWidget();
        for (int idx : lookaheadIndices) {
            if (prefetchIds.size() >= kMaxChromecastPrefetch) break;
            const SlideData& slide = m_deck[idx];
            if (slide.foregroundImage.isEmpty() || seenPrefetch.contains(slide.foregroundImage)) {
                continue;
            }
            const QString slideLayout = resolveLayoutForChromecastScreen(item.screenName, slide);
            const bool slideShowsImage = (slideLayout == targetLayout)
                ? curHasSlideImage
                : getOrBuildLayout(slideLayout).hasSlideImageWidget;
            if (!slideShowsImage) {
                continue;
            }
            seenPrefetch.insert(slide.foregroundImage);
            prefetchIds.append(slide.foregroundImage);
        }
        item.chromecastOutput->setPrefetchSlideImages(prefetchIds);
    }

    if (hasAnyWeb) {
        for (auto it = m_activeWebScreens.begin(); it != m_activeWebScreens.end(); ++it) {
            if (isScreenLocked(it.key())) continue; // Frozen: keep current layout & slide untouched
            const QString targetLayout = resolveLayoutForChromecastScreen(it.key(), currentSlide);
            if (forceLayoutRefresh || it.value() != targetLayout) {
                m_webStageServer->updateScreenLayout(it.key(), getOrBuildLayout(targetLayout));
                it.value() = targetLayout;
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

// ─── Start / Stop ───────────────────────────────────────────────────────────

void DisplayEngine::setupView(QQuickView* view, const ScreenConfig& config, bool isStage, int screenIndex) {
    QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.isEmpty()) return;

    // Request alpha buffer and transparent background for the QQuickView
    QSurfaceFormat fmt = view->format();
    fmt.setAlphaBufferSize(8);
    view->setFormat(fmt);
    view->setColor(QColor(0, 0, 0, 0));

    QScreen* targetScreen = nullptr;
    if (config.hardwareDisplayIndex >= 0 && config.hardwareDisplayIndex < screens.size()) {
        targetScreen = screens[config.hardwareDisplayIndex];
    }

    view->setFlags(Qt::Window);

    if (targetScreen) {
        view->setScreen(targetScreen);
        QRect screenGeom = targetScreen->geometry();
        
        if (config.isFullscreen) {
            view->setGeometry(screenGeom);
            view->showFullScreen();
        } else {
            // Stagger or center the window on the target screen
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

    if (m_hidePointer) {
        view->setCursor(QCursor(Qt::BlankCursor));
    } else {
        view->unsetCursor();
    }
    view->installEventFilter(this);

    view->setTitle("FOHMedia - " + config.name);
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->setSource(QUrl("qrc:/fohmedia/qml/LiveOutputWindow.qml"));
    
    if (view->status() == QQuickView::Error) {
        for (const auto& err : view->errors()) {
            std::cerr << "LiveOutputWindow QML Error (" << config.name.toStdString() << "): " << err.toString().toStdString() << std::endl;
        }
    }
    
    if (QQuickItem* root = view->rootObject()) {
        root->setProperty("isStage", isStage);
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
                m_activeWebScreens.insert(cfg.name, QString());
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
                    m_screenViews.append({cfg.name, nullptr, vOut, nullptr});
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
                    if (ccOut->start()) {
                        m_screenViews.append({cfg.name, nullptr, nullptr, ccOut});
                    }
                }
            } else {
                QQuickView* view = new QQuickView(m_qmlEngine, nullptr);
                setupView(view, cfg, isStage, i);
                m_screenViews.append({cfg.name, view, nullptr, nullptr});
            }
        }

        m_running = true;
        m_runGeneration++;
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
    const bool wasRunning = m_running;
    m_running = false;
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
            root->setProperty("layoutName", layout);
            root->setProperty("slideText", slideText);
            root->setProperty("nextSlideText", nextSlideLines);
            root->setProperty("transitionType", m_transitionType);
            root->setProperty("transitionDurationMs", m_transitionDurationMs);
            root->setProperty("globalBackgroundMedia", m_globalBackgroundMedia);
            root->setProperty("foregroundMedia", currentSlide.foregroundImage);
            root->setProperty("clearForeground", clearFg);
            root->setProperty("clearBackground", clearBg);
            root->setProperty("currentSlideIndex", slideIdx);
            QMetaObject::invokeMethod(root, "checkTransition", Qt::DirectConnection);
            if (item.virtualOutput) {
                item.virtualOutput->renderNextFrame();
            }
        }

        if (item.chromecastOutput) {
            const QString targetLayout = resolveLayoutForChromecastScreen(item.screenName, currentSlide);
            if (item.chromecastOutput->currentLayoutName() != targetLayout) {
                const bool isDisabled = (targetLayout.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0);
                item.chromecastOutput->updateLayout(StageProtocol::buildLayoutPayload(loadSlideLayout(targetLayout), targetLayout, isDisabled));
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
            if (it.value() != targetLayout) {
                const bool isDisabled = (targetLayout.compare(QLatin1String("Disabled"), Qt::CaseInsensitive) == 0);
                m_webStageServer->updateScreenLayout(it.key(), StageProtocol::buildLayoutPayload(loadSlideLayout(targetLayout), targetLayout, isDisabled));
                it.value() = targetLayout;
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

    for (const auto& item : m_screenViews) {
        QQuickItem* root = item.rootObject();
        if (!root) continue;

        const QString& sName = item.screenName;
        bool isStage = (sName.compare("Stage", Qt::CaseInsensitive) == 0);
        if (isStage) continue; // Stage is updated immediately in updateQmlContext
        if (isScreenLocked(sName)) continue; // Frozen display ignores updates

        QString layoutFile = currentSlide.layouts.value(sName);
        if (layoutFile.isEmpty()) {
            layoutFile = resolveDefaultLayoutFile(sName, false);
        }
        QString layout = layoutFile;
        if (layout.endsWith(".fohl")) layout.chop(5);

        QString slideText = currentSlide.lines.join("\n");

        root->setProperty("layoutName", layout);
        root->setProperty("slideText", slideText);
        root->setProperty("nextSlideText", nextSlideLines);
        root->setProperty("transitionType", transType);
        root->setProperty("transitionDurationMs", transDur);
        root->setProperty("globalBackgroundMedia", bgMedia);
        root->setProperty("foregroundMedia", currentSlide.foregroundImage);
        root->setProperty("clearForeground", isScreenForegroundCleared(sName));
        root->setProperty("clearBackground", isScreenBackgroundCleared(sName));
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

    // Chromecast displays always receive instant (0 ms) updates
    updateChromecastOutputs(immediate);

    const QString slideText = currentSlide.lines.join("\n");

    for (const auto& item : m_screenViews) {
        QQuickItem* root = item.rootObject();
        if (!root) continue;

        const QString& sName = item.screenName;
        if (isScreenLocked(sName)) continue; // Frozen display ignores updates
        bool isStage = (sName.compare("Stage", Qt::CaseInsensitive) == 0);

        if (isStage || immediate || m_audienceDelayMs <= 0) {
            QString layoutFile = currentSlide.layouts.value(sName);
            if (layoutFile.isEmpty()) {
                layoutFile = resolveDefaultLayoutFile(sName, isStage);
            }
            QString layout = layoutFile;
            if (layout.endsWith(".fohl")) layout.chop(5);

            // Stage and non-delayed updates apply immediately (0 ms latency)
            root->setProperty("layoutName", layout);
            root->setProperty("slideText", slideText);
            root->setProperty("nextSlideText", nextSlideLines);
            root->setProperty("transitionType", transType);
            root->setProperty("transitionDurationMs", transDur);
            root->setProperty("globalBackgroundMedia", bgMedia);
            root->setProperty("foregroundMedia", currentSlide.foregroundImage);
            root->setProperty("clearForeground", isScreenForegroundCleared(sName));
            root->setProperty("clearBackground", isScreenBackgroundCleared(sName));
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
            QString curFgMedia = root->property("displayedForegroundMedia").toString();
            bool curClearFg = root->property("clearForeground").toBool();
            bool curClearBg = root->property("clearBackground").toBool();
            bool wantClearFg = isScreenForegroundCleared(item.screenName);
            bool wantClearBg = isScreenBackgroundCleared(item.screenName);
            QString newText = wantClearFg ? QString() : currentSlide.lines.join("\n");
            QString newFgMedia = wantClearFg ? QString() : currentSlide.foregroundImage;
            QString layoutFile = currentSlide.layouts.value(item.screenName);
            if (layoutFile.isEmpty()) layoutFile = "Default.fohl";
            if (layoutFile.endsWith(".fohl")) layoutFile.chop(5);
            if (curText != newText || curLayout != layoutFile ||
                curBgMedia != bgMedia || curFgMedia != newFgMedia ||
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
}

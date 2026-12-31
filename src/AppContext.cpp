#include "Library.h"
#include "ShowSerializer.h"
#include "StageProtocol.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStringView>
#include <QUrl>
#include <algorithm>
#include <cctype>
#include <memory>
#include "AppContext.h"
#include <QQuickWindow>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QKeySequence>
#include <QFontDatabase>

QColor AppContext::getComponentColor(const QString& name, const QColor& fallbackColor) const {
    if (!m_settingsManager) return fallbackColor;
    return m_settingsManager->resolveComponentColor(name, fallbackColor);
}

AppContext::AppContext(QQmlEngine* engine, QObject* parent) : QObject(parent) {
    Library::ensureDirectories();
    Show* defaultShow = nullptr;
    m_showModel = new ShowViewModel(defaultShow, this);
    m_slideDeckModel = new SlideDeckViewModel(m_showModel->activeDeck(), this);
    m_arrangementModel = new ArrangementViewModel(m_showModel->activeDeck(), this);
    m_lyricsModel = new LyricsEditorViewModel(this);
    m_layoutEditorModel = new LayoutEditorViewModel(this);
    m_timerManager = new TimerManager(this);
    m_settingsManager = new SettingsManager(this);
    m_settingsManager->loadSettings();
    m_slideDeckModel->setSettingsManager(m_settingsManager);
    if (auto* previewDeckModel = qobject_cast<SlideDeckViewModel*>(m_lyricsModel->previewDeckModel())) {
        previewDeckModel->setSettingsManager(m_settingsManager);
    }
    
    m_screenModel = new ScreenModel(this);
    QJsonArray screensJson = m_settingsManager->screensJson();
    QList<ScreenConfig> screens;
    for (const QJsonValue& val : screensJson) {
        screens.append(ScreenConfig::fromJson(val.toObject()));
    }
    if (screens.isEmpty()) {
        ScreenConfig aud;
        aud.name = "Audience";
        aud.isLocked = true;
        ScreenConfig stage;
        stage.name = "Stage";
        stage.isLocked = true;
        screens << aud << stage;
    }
    m_screenModel->setScreens(screens);
    QObject::connect(m_screenModel, &ScreenModel::screensChanged, [this]() {
        QJsonArray arr;
        for (const auto& screen : m_screenModel->screens()) {
            arr.append(screen.toJson());
        }
        m_settingsManager->setScreensJson(arr);
    });
    
    
    m_timerManager->loadFromJson(m_settingsManager->getTimersJson());
    QObject::connect(m_timerManager, &TimerManager::timersChanged, [this]() {
        m_settingsManager->setTimersJson(m_timerManager->saveToJson());
    });
    
    m_imageMediaModel = new MediaViewModel(QStringLiteral("images"), this);
    m_videoMediaModel = new MediaViewModel(QStringLiteral("videos"), this);

    m_chromecastManager = new ChromecastManager(this);
    m_chromecastManager->setSettingsManager(m_settingsManager);
    m_chromecastManager->setScreenModel(m_screenModel);

    auto syncChromecastPassiveDiscovery = [this]() {
        if (!m_chromecastManager || !m_screenModel) return;
        bool hasAnyChromecastScreen = false;
        bool needPassiveMdns = false;
        for (const auto& s : m_screenModel->screens()) {
            if (!s.disabled && s.isChromecastDisplay()) {
                hasAnyChromecastScreen = true;
                for (const auto& t : s.chromecastTargets) {
                    if (!t.isManual && !t.host.trimmed().isEmpty()) {
                        needPassiveMdns = true;
                        break;
                    }
                }
            }
        }
        // Pure Native Display rigs (0 Chromecast screens) skip background Cast MP4 pre-warming completely
        StageProtocol::setCastPrewarmEnabled(hasAnyChromecastScreen);
        m_chromecastManager->setPassiveDiscoveryRequired(needPassiveMdns);
    };
    QObject::connect(m_screenModel, &ScreenModel::screensChanged, this, syncChromecastPassiveDiscovery);
    syncChromecastPassiveDiscovery();

    m_webStageServer = new WebStageServer(this);
    m_webStageServer->setFontResolver(&m_chromecastManager->fontResolver());

    auto syncWebStageServer = [this]() {
        if (!m_webStageServer || !m_screenModel || !m_settingsManager) return;
        QStringList webScreens;
        for (const auto& s : m_screenModel->screens()) {
            if (!s.disabled && s.servesWebViewers()) {
                webScreens.append(s.name);
            }
        }
        m_webStageServer->setEnabledScreenNames(webScreens);
        m_webStageServer->setMaxVideoDim(m_settingsManager->webVideoMaxDim());
        StageProtocol::setWebVideoPrewarmEnabled(!webScreens.isEmpty());
        StageProtocol::setWebVideoPrewarmMaxDim(m_settingsManager->webVideoMaxDim());
        if (!webScreens.isEmpty()) {
            m_webStageServer->start(m_settingsManager->webDisplayPort());
        } else {
            m_webStageServer->stop();
        }
    };
    QObject::connect(m_screenModel, &ScreenModel::screensChanged, this, syncWebStageServer);
    QObject::connect(m_settingsManager, &SettingsManager::webDisplayPortChanged, this, syncWebStageServer);
    syncWebStageServer();

    DisplayOptions opts;
    opts.screenWidth = 1920;
    opts.screenHeight = 1080;
    opts.audienceDelayMs = m_settingsManager->practiceDelayMs();
    m_displayEngine = new DisplayEngine(opts, this);
    m_displayEngine->setHidePointer(m_settingsManager->hidePointer());
    m_displayEngine->setQmlEngine(engine);
    m_displayEngine->setScreenModel(m_screenModel);
    m_displayEngine->setChromecastManager(m_chromecastManager);
    m_displayEngine->setWebStageServer(m_webStageServer);
    m_displayEngine->setTimerManager(m_timerManager);
    m_displayEngine->setSettingsManager(m_settingsManager);
    m_displayEngine->setComponentColorResolver([this](const QString& name, const QColor& fallback) {
        return getComponentColor(name, fallback);
    });
    m_slideDeckModel->setScreenModel(m_screenModel);

    QObject::connect(m_settingsManager, &SettingsManager::practiceDelayMsChanged, [this]() {
        if (m_displayEngine) {
            m_displayEngine->setAudienceDelayMs(m_settingsManager->practiceDelayMs());
        }
    });
    QObject::connect(m_settingsManager, &SettingsManager::hidePointerChanged, [this]() {
        if (m_displayEngine) {
            m_displayEngine->setHidePointer(m_settingsManager->hidePointer());
        }
    });

    qmlRegisterSingletonInstance("com.company.TimerManager", 1, 0, "TimerManager", m_timerManager);
    qmlRegisterSingletonInstance("com.company.SettingsManager", 1, 0, "SettingsManager", m_settingsManager);

    // Lyrics Editor View Model wiring
    m_lyricsModel->setComponentColorResolver([this](const QString& name, const QColor& fallback) {
        return getComponentColor(name, fallback);
    });
    QObject::connect(m_settingsManager, &SettingsManager::lyricsColorChanged, this, [this]() {
        ++m_componentColorRevision;
        emit componentColorsChanged();
    });
    QObject::connect(m_settingsManager, &SettingsManager::lyricsColorChanged,
                     m_lyricsModel, &LyricsEditorViewModel::rehighlightLyrics);
    QObject::connect(m_lyricsModel, &LyricsEditorViewModel::deckSaved, m_showModel, &ShowViewModel::reloadDeck);

    // Show View Model active deck -> SlideDeck/Arrangement Model wiring
    QObject::connect(m_showModel, &ShowViewModel::activeDeckChanged, this, [this](SlideDeck* deck) {
        if (m_activeDeckBgConn) {
            QObject::disconnect(m_activeDeckBgConn);
            m_activeDeckBgConn = QMetaObject::Connection();
        }
        if (m_activeDeckBgFitConn) {
            QObject::disconnect(m_activeDeckBgFitConn);
            m_activeDeckBgFitConn = QMetaObject::Connection();
        }
        if (deck) {
            m_activeDeckBgConn = QObject::connect(deck, &SlideDeck::globalBackgroundMediaChanged, m_displayEngine, [this]() {
                if (m_showModel->activeDeck()) {
                    m_displayEngine->setGlobalBackgroundMedia(m_showModel->activeDeck()->globalBackgroundMedia());
                }
            });
            m_activeDeckBgFitConn = QObject::connect(deck, &SlideDeck::globalBackgroundFitModeChanged, m_displayEngine, [this]() {
                if (m_showModel->activeDeck()) {
                    m_displayEngine->setGlobalBackgroundFitMode(m_showModel->activeDeck()->globalBackgroundFitMode());
                }
            });
        }
        const bool sameDeck = (m_slideDeckModel->deck() == deck);
        m_displayEngine->setGlobalBackgroundFitMode(deck ? deck->globalBackgroundFitMode() : QStringLiteral("fill"), false);
        m_displayEngine->setGlobalBackgroundMedia(deck ? deck->globalBackgroundMedia() : QString(), false);
        m_slideDeckModel->setDisplayLayouts(m_showModel->activeDeckDisplayLayouts(), false);
        m_slideDeckModel->setSlideCardLayout(m_showModel->activeSlideCardLayout(), false);
        m_slideDeckModel->setDeck(deck);
        if (sameDeck) {
            // setDeck() early-returned because the SlideDeck* pointer did not change; push slides & bg once
            m_displayEngine->setSlidesContent(m_slideDeckModel->toSlideDataList());
        }
    });
    QObject::connect(m_showModel, &ShowViewModel::activeScreenLayoutMappingsChanged, this, [this]() {
        const bool emitUpdate = !m_slideDeckModel->isDeckSwitching();
        m_slideDeckModel->setDisplayLayouts(m_showModel->activeDeckDisplayLayouts(), emitUpdate);
        m_slideDeckModel->setSlideCardLayout(m_showModel->activeSlideCardLayout(), emitUpdate);
    });
    QObject::connect(m_showModel, &ShowViewModel::activeDeckChanged, m_arrangementModel, &ArrangementViewModel::setDeck);

    QObject::connect(m_slideDeckModel, &SlideDeckViewModel::slidesRebuilt, [this]() {
        if (m_showModel->activeDeck()) {
            m_displayEngine->setGlobalBackgroundFitMode(m_showModel->activeDeck()->globalBackgroundFitMode(), false);
            m_displayEngine->setGlobalBackgroundMedia(m_showModel->activeDeck()->globalBackgroundMedia(), false);
        } else {
            m_displayEngine->setGlobalBackgroundFitMode(QStringLiteral("fill"), false);
            m_displayEngine->setGlobalBackgroundMedia("", false);
        }
        if (m_slideDeckModel->isDeckSwitching()) {
            m_displayEngine->setSlidesContent(m_slideDeckModel->toSlideDataList());
        } else {
            m_displayEngine->updateSlidesContent(m_slideDeckModel->toSlideDataList());
            if (!m_slideDeckModel->isEditingArrangement() && m_slideDeckModel->slideCount() > 0) {
                m_slideDeckModel->setSelectedSlideIndex(m_displayEngine->currentSlideNumber() - 1);
            }
        }
    });

    // Attach ShowViewModel AFTER deck->slidesRebuilt->DisplayEngine wiring so activeDeckChanged
    // populates slides + globalBackgroundMedia atomically before syncAssociationBoundary runs.
    m_displayEngine->setShowViewModel(m_showModel);

    QObject::connect(m_slideDeckModel, &SlideDeckViewModel::slidesUpdated, [this]() {
        m_displayEngine->updateSlidesContent(m_slideDeckModel->toSlideDataList());
        if (!m_slideDeckModel->isEditingArrangement() && m_slideDeckModel->slideCount() > 0) {
            m_slideDeckModel->setSelectedSlideIndex(m_displayEngine->currentSlideNumber() - 1);
        }
    });

    // Sync app-wide transition settings from SettingsManager to DisplayEngine
    QObject::connect(m_settingsManager, &SettingsManager::transitionTypeChanged, m_displayEngine, [this]() {
        m_displayEngine->setTransitionType(m_settingsManager->transitionType());
    });
    QObject::connect(m_settingsManager, &SettingsManager::transitionDurationMsChanged, m_displayEngine, [this]() {
        m_displayEngine->setTransitionDurationMs(m_settingsManager->transitionDurationMs());
    });
    QObject::connect(m_settingsManager, &SettingsManager::settingsLoaded, m_displayEngine, [this]() {
        m_displayEngine->setTransitionType(m_settingsManager->transitionType());
        m_displayEngine->setTransitionDurationMs(m_settingsManager->transitionDurationMs());
    });

    // Set initial transition values
    m_displayEngine->setTransitionType(m_settingsManager->transitionType());
    m_displayEngine->setTransitionDurationMs(m_settingsManager->transitionDurationMs());

    // Push initial slides
    m_displayEngine->setSlidesContent(m_slideDeckModel->toSlideDataList());
    if (m_showModel->activeDeck()) {
        m_displayEngine->setGlobalBackgroundFitMode(m_showModel->activeDeck()->globalBackgroundFitMode(), false);
        m_displayEngine->setGlobalBackgroundMedia(m_showModel->activeDeck()->globalBackgroundMedia());
    }

    // Connect layout edits to clear the DisplayEngine cache and live-update Chromecast layouts
    QObject::connect(m_layoutEditorModel, &LayoutEditorViewModel::activeLayoutChanged, m_displayEngine, &DisplayEngine::clearLayoutCache);
    QObject::connect(m_layoutEditorModel, &LayoutEditorViewModel::layoutSaved, m_displayEngine, &DisplayEngine::onLayoutSaved);
    QObject::connect(m_layoutEditorModel, &LayoutEditorViewModel::layoutSaved, m_slideDeckModel, [this](const QString&) {
        m_showModel->notifyAvailableLayoutsChanged();
        m_slideDeckModel->refreshCardLayouts();
    });
    QObject::connect(m_layoutEditorModel, &LayoutEditorViewModel::layoutsListChanged, m_showModel, &ShowViewModel::notifyAvailableLayoutsChanged);
    QObject::connect(m_layoutEditorModel, &LayoutEditorViewModel::layoutsListChanged, m_slideDeckModel, &SlideDeckViewModel::refreshCardLayouts);
    QObject::connect(m_showModel, &ShowViewModel::layoutLibraryChanged, m_layoutEditorModel, &LayoutEditorViewModel::refreshLayouts);
    QObject::connect(m_showModel, &ShowViewModel::layoutLibraryChanged, m_showModel, &ShowViewModel::notifyAvailableLayoutsChanged);
    QObject::connect(m_showModel, &ShowViewModel::deckLibraryChanged, m_lyricsModel, &LyricsEditorViewModel::refreshLibrary);

    // Push instant stateless snapshots to Chromecasts on timer transitions, setlist changes, or component color edits
    QObject::connect(m_timerManager, &TimerManager::timerStateChanged, m_displayEngine, &DisplayEngine::pushChromecastState);
    QObject::connect(m_showModel, &ShowViewModel::showProgressTextChanged, m_displayEngine, &DisplayEngine::pushChromecastState);
    QObject::connect(m_settingsManager, &SettingsManager::lyricsColorChanged, m_displayEngine, &DisplayEngine::pushChromecastState);

    // Remote Control / Bitfocus Companion Server
    m_controlServer = new ControlServer(this);
    m_controlServer->setDisplayEngine(m_displayEngine);
    m_controlServer->setShowViewModel(m_showModel);
    m_controlServer->setSlideDeckViewModel(m_slideDeckModel);
    m_controlServer->setTimerManager(m_timerManager);
    m_controlServer->setScreenModel(m_screenModel);
    m_controlServer->setSettingsManager(m_settingsManager);
    m_controlServer->setWebStageServer(m_webStageServer);
    m_controlServer->setChromecastManager(m_chromecastManager);
    m_controlServer->setMediaModels(m_imageMediaModel, m_videoMediaModel);
    m_controlServer->setComponentColorResolver([this](const QString& name, const QColor& fallback) {
        return getComponentColor(name, fallback);
    });

    auto syncControlServer = [this]() {
        if (!m_controlServer || !m_settingsManager) return;
        if (m_settingsManager->controlServerEnabled()) {
            m_controlServer->start(
                m_settingsManager->controlServerPort(),
                m_settingsManager->controlServerLanAccess(),
                m_settingsManager->controlServerAuthToken());
        } else {
            m_controlServer->stop();
        }
    };
    QObject::connect(m_settingsManager, &SettingsManager::controlServerEnabledChanged, this, syncControlServer);
    QObject::connect(m_settingsManager, &SettingsManager::controlServerPortChanged, this, syncControlServer);
    QObject::connect(m_settingsManager, &SettingsManager::controlServerLanAccessChanged, this, syncControlServer);
    QObject::connect(m_settingsManager, &SettingsManager::controlServerAuthTokenChanged, this, [this]() {
        if (m_controlServer && m_settingsManager) {
            m_controlServer->setAuthToken(m_settingsManager->controlServerAuthToken());
        }
    });
    syncControlServer();
}

QUrl AppContext::getLocalFileUrl(const QString& path) const {
    if (path.isEmpty()) return QUrl();
    if (path.startsWith("file://") || path.startsWith("qrc:/") || path.contains("://")) {
        return QUrl(path);
    }
    QFileInfo fi(path);
    if (fi.isAbsolute()) {
        return QUrl::fromLocalFile(path);
    } else {
        return QUrl::fromLocalFile(Library::mediaDir() + "/" + path);
    }
}

QUrl AppContext::getImageProviderUrl(const QString& path, bool expandToFill) const {
    QUrl localUrl = getLocalFileUrl(path);
    if (localUrl.isEmpty()) return localUrl;
    
    // Check if it's already an image provider URL
    if (localUrl.scheme() == "image") {
        return localUrl;
    }
    
    QString lower = localUrl.toString().toLower();
    if (lower.endsWith(".mp4") || lower.endsWith(".m4v") || lower.endsWith(".mov") || lower.endsWith(".avi") || lower.endsWith(".mkv") || lower.endsWith(".webm")) {
        return localUrl; // It's a video, don't use image provider
    }
    
    // If it's a local file, route it to our MediaImageProvider
    if (localUrl.isLocalFile()) {
        const QString prefix = expandToFill ? QStringLiteral("image://media/fill/") : QStringLiteral("image://media/");
        return QUrl(prefix + QString::fromLatin1(QUrl::toPercentEncoding(localUrl.toLocalFile())));
    }
    
    return localUrl;
}

QString AppContext::formatShortcut(const QString& sequence) const {
    if (sequence.isEmpty()) return {};
    return QKeySequence(sequence).toString(QKeySequence::NativeText);
}

QString AppContext::fixedFontFamily() const {
    if (!m_fixedFontCached) {
        m_cachedFixedFontFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
        m_fixedFontCached = true;
    }
    return m_cachedFixedFontFamily;
}

QStringList AppContext::monospaceFontFamilies() const {
    if (!m_monospaceFontsCached) {
        QStringList result;
        const QString defaultFixed = fixedFontFamily();
        const QStringList allFamilies = allFontFamilies();
        for (const QString& family : allFamilies) {
            if (QFontDatabase::isFixedPitch(family)) {
                result.append(family);
            }
        }
        if (!defaultFixed.isEmpty() && !result.contains(defaultFixed)) {
            result.append(defaultFixed);
        }
        result.sort(Qt::CaseInsensitive);
        m_cachedMonospaceFontFamilies = std::move(result);
        m_monospaceFontsCached = true;
    }
    return m_cachedMonospaceFontFamilies;
}

QStringList AppContext::allFontFamilies() const {
    if (!m_allFontsCached) {
        m_cachedAllFontFamilies = QFontDatabase::families();
        m_allFontsCached = true;
    }
    return m_cachedAllFontFamilies;
}

namespace {
bool componentKeyMatchesBase(QStringView candidate, QStringView targetBase) {
    const QStringView sv = candidate.trimmed();
    if (sv.isEmpty()) return false;
    if (sv.compare(targetBase, Qt::CaseInsensitive) == 0) return true;
    qsizetype digitStart = sv.size();
    while (digitStart > 0 && sv[digitStart - 1].isDigit()) {
        --digitStart;
    }
    if (digitStart > 0 && digitStart < sv.size()) {
        return sv.left(digitStart).trimmed().compare(targetBase, Qt::CaseInsensitive) == 0;
    }
    return false;
}

bool rawJsonMayContainComponent(const QByteArray& rawBytes, const QString& targetName) {
    if (rawBytes.isEmpty() || targetName.isEmpty()) return false;
    bool isAscii = true;
    for (QChar ch : targetName) {
        if (ch.unicode() > 0x7F) {
            isAscii = false;
            break;
        }
    }
    if (isAscii) {
        const QByteArray needle = targetName.toLatin1();
        const auto it = std::search(
            rawBytes.cbegin(), rawBytes.cend(),
            needle.cbegin(), needle.cend(),
            [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            });
        return it != rawBytes.cend();
    }
    return QString::fromUtf8(rawBytes).contains(targetName, Qt::CaseInsensitive);
}
} // namespace

int AppContext::countDecksUsingComponent(const QString& componentName) const {
    const QString cleaned = SettingsManager::sanitizeComponentName(componentName);
    if (cleaned.isEmpty()) return 0;

    const QStringView targetSv(cleaned);
    QSet<QString> matchedIds;

    const QString decksDir = Library::slidedecksDir();
    for (const QString& filename : Library::listSlidedeckFiles()) {
        QFile file(QDir(decksDir).filePath(filename));
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        const QByteArray rawBytes = file.readAll();
        if (!rawJsonMayContainComponent(rawBytes, cleaned)) {
            continue;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(rawBytes);
        if (!doc.isObject()) continue;
        const QJsonObject root = doc.object();

        bool found = false;
        const QJsonObject compsObj = root.value(QStringLiteral("components")).toObject();
        for (auto it = compsObj.constBegin(); it != compsObj.constEnd(); ++it) {
            if (componentKeyMatchesBase(it.key(), targetSv)) {
                found = true;
                break;
            }
        }
        if (!found) {
            const QJsonObject arrsObj = root.value(QStringLiteral("arrangements")).toObject();
            for (auto it = arrsObj.constBegin(); it != arrsObj.constEnd() && !found; ++it) {
                const QJsonArray seq = it.value().toArray();
                for (const QJsonValue& v : seq) {
                    if (componentKeyMatchesBase(v.toString(), targetSv)) {
                        found = true;
                        break;
                    }
                }
            }
        }
        if (found) {
            matchedIds.insert(filename.toLower());
        }
    }

    auto recordInMemoryDeck = [&](const SlideDeck* deck) {
        if (!deck || !deck->usesComponentType(cleaned)) return;
        const QString src = QFileInfo(deck->sourceFile()).fileName().toLower();
        if (!src.isEmpty()) {
            matchedIds.insert(src);
        } else {
            matchedIds.insert(QStringLiteral("mem:%1").arg(reinterpret_cast<quintptr>(deck)));
        }
    };

    if (m_showModel) {
        for (QObject* showObj : m_showModel->showsList()) {
            auto* show = qobject_cast<Show*>(showObj);
            if (!show) continue;
            for (int i = 0; i < show->deckCount(); ++i) {
                recordInMemoryDeck(show->deckAt(i));
            }
        }
    }
    if (m_lyricsModel && m_lyricsModel->currentDeck()) {
        recordInMemoryDeck(m_lyricsModel->currentDeck());
    }

    return static_cast<int>(matchedIds.size());
}

bool AppContext::renameCustomComponent(const QString& oldName, const QString& newName, bool updateDecks) {
    if (!m_settingsManager) return false;

    const QString cleanedOld = SettingsManager::sanitizeComponentName(oldName);
    const QString cleanedNew = SettingsManager::sanitizeComponentName(newName);
    if (!m_settingsManager->renameCustomComponentType(cleanedOld, cleanedNew)) {
        return false;
    }

    if (updateDecks && cleanedOld != cleanedNew) {
        if (m_slideDeckModel && m_slideDeckModel->deck()) {
            m_slideDeckModel->saveAllEdits();
        }

        // 1. Update in-memory loaded Show decks first and record their source filenames so we never double-load/save them
        QSet<QString> handledDiskFiles;
        if (m_showModel) {
            for (QObject* showObj : m_showModel->showsList()) {
                auto* show = qobject_cast<Show*>(showObj);
                if (!show) continue;
                for (int i = 0; i < show->deckCount(); ++i) {
                    SlideDeck* deck = show->deckAt(i);
                    if (!deck) continue;
                    const QString srcFile = QFileInfo(deck->sourceFile()).fileName();
                    if (!srcFile.isEmpty()) {
                        handledDiskFiles.insert(srcFile.toLower());
                    }
                    if (deck->renameComponentType(cleanedOld, cleanedNew) && !deck->sourceFile().isEmpty()) {
                        ShowSerializer::saveDeckToFile(deck);
                    }
                }
            }
        }

        // 2. Scan remaining library files using raw-byte pre-filtering so non-matching songs skip SlideDeck deserialization
        const QString decksDir = Library::slidedecksDir();
        for (const QString& filename : Library::listSlidedeckFiles()) {
            if (handledDiskFiles.contains(filename.toLower())) {
                continue;
            }
            const QString fullPath = QDir(decksDir).filePath(filename);
            QFile probe(fullPath);
            if (!probe.open(QIODevice::ReadOnly)) continue;
            const QByteArray rawBytes = probe.readAll();
            probe.close();
            if (!rawJsonMayContainComponent(rawBytes, cleanedOld)) {
                continue;
            }

            std::unique_ptr<SlideDeck> diskDeck(ShowSerializer::loadFohdFile(fullPath));
            if (diskDeck && diskDeck->renameComponentType(cleanedOld, cleanedNew)) {
                ShowSerializer::saveDeckToFile(diskDeck.get());
            }
        }

        // 3. Sync active Slide Decks editor deck
        if (m_lyricsModel && m_lyricsModel->currentDeck()) {
            if (!m_lyricsModel->currentDeck()->sourceFile().isEmpty()) {
                if (m_lyricsModel->currentDeck()->usesComponentType(cleanedOld)) {
                    m_lyricsModel->reloadCurrentDeck();
                }
            } else {
                m_lyricsModel->renameComponentInCurrentDeck(cleanedOld, cleanedNew);
            }
        }
    }

    return true;
}

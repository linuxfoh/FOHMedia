#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>
#include <QUrl>

#include "ShowViewModel.h"
#include "SlideDeckViewModel.h"
#include "ArrangementViewModel.h"
#include "LyricsEditorViewModel.h"
#include "LayoutEditorViewModel.h"
#include "DisplayEngine.h"
#include "MediaViewModel.h"
#include "TimerManager.h"
#include "SettingsManager.h"
#include "ScreenModel.h"
#include "ChromecastManager.h"
#include "WebStageServer.h"
#include "ControlServer.h"

class QQmlEngine;

class AppContext : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(ShowViewModel* showModel READ showModel CONSTANT)
    Q_PROPERTY(SlideDeckViewModel* slideDeckModel READ slideDeckModel CONSTANT)
    Q_PROPERTY(ArrangementViewModel* arrangementModel READ arrangementModel CONSTANT)
    Q_PROPERTY(LyricsEditorViewModel* lyricsModel READ lyricsModel CONSTANT)
    Q_PROPERTY(LayoutEditorViewModel* layoutEditorModel READ layoutEditorModel CONSTANT)
    Q_PROPERTY(ScreenModel* screenModel READ screenModel CONSTANT)
    Q_PROPERTY(DisplayEngine* displayEngine READ displayEngine CONSTANT)
    Q_PROPERTY(TimerManager* timerManager READ timerManager CONSTANT)
    Q_PROPERTY(SettingsManager* settingsManager READ settingsManager CONSTANT)
    Q_PROPERTY(MediaViewModel* imageMediaModel READ imageMediaModel CONSTANT)
    Q_PROPERTY(MediaViewModel* videoMediaModel READ videoMediaModel CONSTANT)
    Q_PROPERTY(ChromecastManager* chromecastManager READ chromecastManager CONSTANT)
    Q_PROPERTY(WebStageServer* webStageServer READ webStageServer CONSTANT)
    Q_PROPERTY(ControlServer* controlServer READ controlServer CONSTANT)
    Q_PROPERTY(QString fixedFontFamily READ fixedFontFamily CONSTANT)
    Q_PROPERTY(QStringList monospaceFontFamilies READ monospaceFontFamilies CONSTANT)
    Q_PROPERTY(QStringList allFontFamilies READ allFontFamilies CONSTANT)
    Q_PROPERTY(int componentColorRevision READ componentColorRevision NOTIFY componentColorsChanged)

public:
    // Requires QQmlEngine pointer so DisplayEngine can reuse the main QML engine
    // and avoid the "Singleton registered by registerSingletonInstance must only be accessed from one engine" error.
    explicit AppContext(QQmlEngine* engine = nullptr, QObject* parent = nullptr);
    ~AppContext() override = default;

    ShowViewModel* showModel() const { return m_showModel; }
    SlideDeckViewModel* slideDeckModel() const { return m_slideDeckModel; }
    ArrangementViewModel* arrangementModel() const { return m_arrangementModel; }
    LyricsEditorViewModel* lyricsModel() const { return m_lyricsModel; }
    LayoutEditorViewModel* layoutEditorModel() const { return m_layoutEditorModel; }
    ScreenModel* screenModel() const { return m_screenModel; }
    DisplayEngine* displayEngine() const { return m_displayEngine; }
    TimerManager* timerManager() const { return m_timerManager; }
    SettingsManager* settingsManager() const { return m_settingsManager; }
    MediaViewModel* imageMediaModel() const { return m_imageMediaModel; }
    MediaViewModel* videoMediaModel() const { return m_videoMediaModel; }
    ChromecastManager* chromecastManager() const { return m_chromecastManager; }
    WebStageServer* webStageServer() const { return m_webStageServer; }
    ControlServer* controlServer() const { return m_controlServer; }
    QString fixedFontFamily() const;
    QStringList monospaceFontFamilies() const;
    QStringList allFontFamilies() const;
    int componentColorRevision() const { return m_componentColorRevision; }

    Q_INVOKABLE QUrl getLocalFileUrl(const QString& path) const;
    Q_INVOKABLE QUrl getImageProviderUrl(const QString& path, bool expandToFill = false) const;

    Q_INVOKABLE QColor getComponentColor(const QString& name, const QColor& fallbackColor) const;
    Q_INVOKABLE int countDecksUsingComponent(const QString& componentName) const;
    Q_INVOKABLE bool renameCustomComponent(const QString& oldName, const QString& newName, bool updateDecks = true);
    Q_INVOKABLE QString formatShortcut(const QString& sequence) const;

signals:
    void componentColorsChanged();

private:
    ShowViewModel* m_showModel = nullptr;
    SlideDeckViewModel* m_slideDeckModel = nullptr;
    ArrangementViewModel* m_arrangementModel = nullptr;
    LyricsEditorViewModel* m_lyricsModel = nullptr;
    LayoutEditorViewModel* m_layoutEditorModel = nullptr;
    ScreenModel* m_screenModel = nullptr;
    DisplayEngine* m_displayEngine = nullptr;
    TimerManager* m_timerManager = nullptr;
    SettingsManager* m_settingsManager = nullptr;
    MediaViewModel* m_imageMediaModel = nullptr;
    MediaViewModel* m_videoMediaModel = nullptr;
    ChromecastManager* m_chromecastManager = nullptr;
    WebStageServer* m_webStageServer = nullptr;
    ControlServer* m_controlServer = nullptr;
    QMetaObject::Connection m_activeDeckBgConn;
    QMetaObject::Connection m_activeDeckBgFitConn;
    mutable QString m_cachedFixedFontFamily;
    mutable bool m_fixedFontCached = false;
    mutable QStringList m_cachedMonospaceFontFamilies;
    mutable bool m_monospaceFontsCached = false;
    mutable QStringList m_cachedAllFontFamilies;
    mutable bool m_allFontsCached = false;
    int m_componentColorRevision = 0;
};

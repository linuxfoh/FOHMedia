#include <QtQml/qqmlregistration.h>
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QPointer>
#include <QList>

#include "Show.h"
class SlideDeck;

class ShowViewModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString showName READ showName WRITE setShowName NOTIFY showNameChanged)
    Q_PROPERTY(bool hasShow READ hasShow NOTIFY showNameChanged)
    Q_PROPERTY(Show* activeShow READ activeShow NOTIFY activeIndexChanged)
    Q_PROPERTY(QList<QObject*> shows READ showsList NOTIFY showsChanged)
    Q_PROPERTY(QVariantList loadedShows READ loadedShows NOTIFY loadedShowsChanged)
    Q_PROPERTY(int activeIndex READ activeIndex WRITE setActiveIndex NOTIFY activeIndexChanged)
    Q_PROPERTY(QString showProgressText READ showProgressText NOTIFY showProgressTextChanged)
    Q_PROPERTY(QString defaultTransitionType READ defaultTransitionType WRITE setDefaultTransitionType NOTIFY defaultTransitionTypeChanged)
    Q_PROPERTY(int defaultTransitionDurationMs READ defaultTransitionDurationMs WRITE setDefaultTransitionDurationMs NOTIFY defaultTransitionDurationMsChanged)
    Q_PROPERTY(QVariantList activeScreenLayoutMappings READ activeScreenLayoutMappings NOTIFY activeScreenLayoutMappingsChanged)
    Q_PROPERTY(QStringList availableLayouts READ availableLayouts NOTIFY availableLayoutsChanged)
    Q_PROPERTY(QStringList availableSlideCardLayouts READ availableSlideCardLayouts NOTIFY availableLayoutsChanged)
    Q_PROPERTY(QString activeAudienceLayout READ activeAudienceLayout NOTIFY activeScreenLayoutMappingsChanged)
    Q_PROPERTY(QString activeSlideCardLayout READ activeSlideCardLayout NOTIFY activeScreenLayoutMappingsChanged)
    Q_PROPERTY(bool hasEffectiveSlideCardLayout READ hasEffectiveSlideCardLayout NOTIFY activeScreenLayoutMappingsChanged)
    Q_PROPERTY(bool activeAudienceSuppressesText READ activeAudienceSuppressesText NOTIFY activeScreenLayoutMappingsChanged)

public:
    enum ShowRoles {
        NameRole = Qt::UserRole + 1,
        IsActiveRole,
        HasBackgroundVideoRole,
        ShowNameRole,
        ShowIndexRole,
        FlatIndexRole
    };

    explicit ShowViewModel(Show* show, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Show* activeShow() const;
    Show* showAtFlatIndex(int flatIndex, int* outDeckIndex = nullptr) const;

    QList<QObject*> showsList() const;
    QVariantList loadedShows() const;
    int flatIndexForShowDeck(Show* show, int deckIndex) const;

    QString showName() const;
    void setShowName(const QString& name);
    QString showProgressText() const;
    
    bool hasShow() const { return !m_shows.isEmpty(); }

    int activeIndex() const { return m_activeIndex; }
    SlideDeck* activeDeck() const;

    QString defaultTransitionType() const;
    void setDefaultTransitionType(const QString& type);

    int defaultTransitionDurationMs() const;
    void setDefaultTransitionDurationMs(int duration);

    QMap<QString, QString> activeDeckDisplayLayouts() const;
    QString activeDeckLayoutForScreen(const QString& screenName) const;
    QVariantList activeScreenLayoutMappings() const;
    QStringList availableLayouts() const;
    QStringList availableSlideCardLayouts() const;
    QString activeAudienceLayout() const;
    QString activeSlideCardLayout() const;
    bool hasEffectiveSlideCardLayout() const;
    bool activeAudienceSuppressesText() const;

public slots:
    void setActiveIndex(int index);
    Q_INVOKABLE void selectNextDeck();
    Q_INVOKABLE void selectPreviousDeck();
    
    Q_INVOKABLE void loadShow(const QString& filePath);
    Q_INVOKABLE void importShow(const QString& filePath);
    Q_INVOKABLE QVariantMap getLayoutProperties(const QString& layoutName) const;
    Q_INVOKABLE QVariantList getAvailableShows() const;
    Q_INVOKABLE QVariantList getAvailableDecks() const;
    Q_INVOKABLE void newShow(const QString& title);
    Q_INVOKABLE void newShowWithDetails(const QString& title, const QDate& date, const QString& leaderName);
    Q_INVOKABLE QVariantList getShowsWithDecks() const;
    Q_INVOKABLE void removeShow(const QString& filePath);
    Q_INVOKABLE void unloadShow(const QString& showName);
    Q_INVOKABLE bool isSameShow(int index1, int index2) const;
    Q_INVOKABLE bool isFirstDeckOfShow(int flatIndex) const;
    Q_INVOKABLE void renameShow(const QString& oldName, const QString& newName);
    Q_INVOKABLE void addDeck(const QString& filePath);
    Q_INVOKABLE void addBlankDeck(const QString& deckName);
    Q_INVOKABLE void removeDeck(int index);
    Q_INVOKABLE void moveDeck(int fromIndex, int toIndex);
    Q_INVOKABLE void reloadDeck(const QString& sourceFile);
    Q_INVOKABLE void setActiveDeckScreenLayout(const QString& screenName, const QString& layoutFile);
    Q_INVOKABLE void addActiveDeckScreenLayout(const QString& screenName, const QString& layoutFile = QStringLiteral("Default"));
    Q_INVOKABLE void removeActiveDeckScreenLayout(const QString& screenName);
    Q_INVOKABLE void setActiveDeckSlideCardLayout(const QString& layoutFile);
    Q_INVOKABLE void notifyAvailableLayoutsChanged();
    Q_INVOKABLE void saveActiveDeck();

signals:
    void activeDeckChanged(SlideDeck* deck);
    void showNameChanged();
    void showsChanged();
    void loadedShowsChanged();
    void activeIndexChanged();
    void defaultTransitionTypeChanged();
    void defaultTransitionDurationMsChanged();
    void showProgressTextChanged();
    void layoutLibraryChanged();
    void deckLibraryChanged();
    void activeScreenLayoutMappingsChanged();
    void availableLayoutsChanged();

private slots:
    void onDeckAdded(int index);
    void onDeckRemoved(int index);
    void onDeckAboutToBeMoved(int fromIndex, int toIndex);
    void onDeckMoved(int fromIndex, int toIndex);
    void onDeckReplaced(int index);
    void onShowNameChanged();
    void autoSaveShow();
    void autoSaveAllShows();

private:
    void connectShow(Show* show);
    void disconnectShow(Show* show);
    void refreshAvailableLayoutsCache();

    struct CachedShowSummary {
        qint64 mtimeMs = 0;
        qint64 fileSize = 0;
        QStringList decks;
    };
    mutable QHash<QString, CachedShowSummary> m_showsWithDecksCache;
    QStringList m_availableLayouts;
    QStringList m_availableSlideCardLayouts;
    
    QList<QPointer<Show>> m_shows;
    int m_activeIndex = -1;
    bool m_isReloadingDeck = false;
};

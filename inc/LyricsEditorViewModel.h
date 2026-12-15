#include <QtQml/qqmlregistration.h>
#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include "SlideDeck.h"
#include "SlideDeckViewModel.h"
#include "LyricsSyntaxHighlighter.h"
#include <QQmlEngine>

class ImageSlidesListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        IndexRole = Qt::UserRole + 1,
        ForegroundImageRole,
        FileNameRole,
        TextRole
    };

    struct Item {
        QString foregroundImage;
        QString fileName;
        QString text;
    };

    explicit ImageSlidesListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void resetFromSlides(const QList<SlideData>& slides);
    void appendSlides(const QList<SlideData>& slides);
    void replaceSlide(int index, const QString& relPath);
    void updateSlideText(int index, const QString& text);
    void moveSlide(int fromIndex, int toIndex);
    void removeSlide(int index);

private:
    QList<Item> m_items;
};

class LibraryDeckListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        FilenameRole,
        BaseFilenameRole,
        IsImageDeckRole
    };

    struct Entry {
        QString title;
        QString filename;
        QString baseFilename;
        bool isImageDeck = false;
    };

    explicit LibraryDeckListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setEntries(QList<Entry> entries);

private:
    QList<Entry> m_entries;
};

class LibraryDeckFilterProxyModel : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit LibraryDeckFilterProxyModel(QObject* parent = nullptr);

    void setSearchQuery(const QString& query);
    void setTypeFilter(const QString& filter);

    QString searchQuery() const { return m_searchQuery; }
    QString typeFilter() const { return m_typeFilter; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    QString m_searchQuery;
    QString m_typeFilter = QStringLiteral("all");
};

class LyricsEditorViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList libraryFiles READ libraryFiles NOTIFY libraryFilesChanged)
    Q_PROPERTY(QObject* filteredLibraryModel READ filteredLibraryModel CONSTANT)
    Q_PROPERTY(QString librarySearchQuery READ librarySearchQuery WRITE setLibrarySearchQuery NOTIFY libraryFilterChanged)
    Q_PROPERTY(QString libraryTypeFilter READ libraryTypeFilter WRITE setLibraryTypeFilter NOTIFY libraryFilterChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle WRITE setCurrentTitle NOTIFY currentTitleChanged)
    Q_PROPERTY(QString currentArtists READ currentArtists WRITE setCurrentArtists NOTIFY currentArtistsChanged)
    Q_PROPERTY(QString currentCcli READ currentCcli WRITE setCurrentCcli NOTIFY currentCcliChanged)
    Q_PROPERTY(QString currentCopyright READ currentCopyright WRITE setCurrentCopyright NOTIFY currentCopyrightChanged)
    Q_PROPERTY(QString currentKey READ currentKey WRITE setCurrentKey NOTIFY currentKeyChanged)
    Q_PROPERTY(QString currentTempo READ currentTempo WRITE setCurrentTempo NOTIFY currentTempoChanged)
    Q_PROPERTY(QString currentTheme READ currentTheme WRITE setCurrentTheme NOTIFY currentThemeChanged)
    Q_PROPERTY(QString rawLyricsText READ rawLyricsText WRITE setRawLyricsText NOTIFY rawLyricsTextChanged)
    Q_PROPERTY(SlideDeck* currentDeck READ currentDeck NOTIFY currentDeckChanged)
    Q_PROPERTY(QObject* arrangementModel READ arrangementModel CONSTANT)
    Q_PROPERTY(QStringList availableComponents READ availableComponents NOTIFY availableComponentsChanged)
    Q_PROPERTY(QVariantList screenLayoutMappings READ screenLayoutMappings NOTIFY screenLayoutMappingsChanged)
    Q_PROPERTY(QStringList availableLayouts READ availableLayouts NOTIFY availableLayoutsChanged)
    Q_PROPERTY(QObject* previewDeckModel READ previewDeckModel CONSTANT)
    Q_PROPERTY(bool isCurrentDeckImageDeck READ isCurrentDeckImageDeck NOTIFY imageSlidesChanged)
    Q_PROPERTY(QVariantList imageSlides READ imageSlides NOTIFY imageSlidesChanged)
    Q_PROPERTY(QObject* imageSlidesModel READ imageSlidesModel CONSTANT)
    Q_PROPERTY(int imageSlideCount READ imageSlideCount NOTIFY imageSlidesChanged)
    Q_PROPERTY(QString currentSourceFile READ currentSourceFile NOTIFY currentSourceFileChanged)

public:
    explicit LyricsEditorViewModel(QObject* parent = nullptr);
    ~LyricsEditorViewModel() override = default;

    QVariantList libraryFiles() const;
    QObject* filteredLibraryModel() const;
    QString librarySearchQuery() const;
    void setLibrarySearchQuery(const QString& query);
    QString libraryTypeFilter() const;
    void setLibraryTypeFilter(const QString& filter);
    Q_INVOKABLE QString filteredLibraryFilenameAt(int row) const;
    
    QString currentTitle() const;
    void setCurrentTitle(const QString& title);

    QString currentArtists() const;
    void setCurrentArtists(const QString& artists);

    QString currentCcli() const;
    void setCurrentCcli(const QString& ccli);

    QString currentCopyright() const;
    void setCurrentCopyright(const QString& copyright);

    QString currentKey() const;
    void setCurrentKey(const QString& key);

    QString currentTempo() const;
    void setCurrentTempo(const QString& tempo);

    QString currentTheme() const;
    void setCurrentTheme(const QString& theme);

    QString rawLyricsText() const;
    void setRawLyricsText(const QString& text);

    SlideDeck* currentDeck() const;
    Q_INVOKABLE void setDefaultArrangementName(const QString& name);
    Q_INVOKABLE void setActiveArrangementName(const QString& name);
    QObject* arrangementModel() const;
    QObject* previewDeckModel() const;
    QStringList availableComponents() const;
    
    Q_INVOKABLE QVariantList screenLayoutMappings() const;
    Q_INVOKABLE void setScreenLayoutMapping(const QString& screenName, const QString& layoutFile);
    Q_INVOKABLE void removeScreenLayoutMapping(const QString& screenName);
    Q_INVOKABLE void addScreenLayoutMapping(const QString& screenName, const QString& layoutFile);

    Q_INVOKABLE void refreshLibrary();
    Q_INVOKABLE void newDeck();
    Q_INVOKABLE void newImageDeck(const QString& title = QStringLiteral("Untitled Images"));
    Q_INVOKABLE void loadFromLibrary(const QString& filename);
    Q_INVOKABLE void reloadCurrentDeck();
    Q_INVOKABLE void importFile(const QString& filePath);
    Q_INVOKABLE void importProFiles(const QVariantList& fileUrls);
    Q_INVOKABLE void removeLibraryItem(const QString& filename);
    Q_INVOKABLE void saveDeck(bool updateFromText = true);

    bool isCurrentDeckImageDeck() const;
    QVariantList imageSlides() const;
    QObject* imageSlidesModel() const;
    int imageSlideCount() const;
    QString currentSourceFile() const;
    Q_INVOKABLE void addImageSlidesFromUrls(const QVariantList& fileUrls);
    Q_INVOKABLE void addImageSlideFromMedia(const QString& filePathOrUrl);
    Q_INVOKABLE void replaceImageSlide(int index, const QString& filePathOrUrl);
    Q_INVOKABLE void setImageSlideText(int index, const QString& text);
    Q_INVOKABLE void moveImageSlide(int fromIndex, int toIndex);
    Q_INVOKABLE void removeImageSlide(int index);
    
    QStringList availableLayouts() const;
    Q_INVOKABLE void notifyAvailableLayoutsChanged();
    
    Q_INVOKABLE void updateDeckFromRawText();
    
    Q_INVOKABLE void addArrangement(const QString& name);
    Q_INVOKABLE void removeArrangement(const QString& name);
    Q_INVOKABLE void cloneArrangement(const QString& sourceName, const QString& newName);

    void setComponentColorResolver(LyricsSyntaxHighlighter::ColorResolver resolver);
    Q_INVOKABLE void attachSyntaxHighlighter(QQuickTextDocument* quickDocument);
    Q_INVOKABLE void rehighlightLyrics();

signals:
    void libraryFilesChanged();
    void libraryFilterChanged();
    void currentTitleChanged();
    void currentArtistsChanged();
    void currentCcliChanged();
    void currentCopyrightChanged();
    void currentKeyChanged();
    void currentTempoChanged();
    void currentThemeChanged();
    void rawLyricsTextChanged();
    void currentDeckChanged();
    void availableComponentsChanged();
    void screenLayoutMappingsChanged();
    void availableLayoutsChanged();
    void imageSlidesChanged();
    void currentSourceFileChanged();
    void deckSaved(const QString& sourceFile);

private:
    void updateRawTextFromDeck();
    void refreshAvailableLayoutsCache();
    void syncImageSlidesModelFromDeck();
    QString activeImageComponentName() const;
    QString importMediaFileForDeck(const QString& filePathOrUrl) const;
    void ensureImagesComponentReady();

    SlideDeck* m_currentDeck = nullptr;
    QObject* m_arrangementModel = nullptr;
    SlideDeckViewModel* m_previewDeckModel = nullptr;
    ImageSlidesListModel* m_imageSlidesModel = nullptr;
    LibraryDeckListModel* m_libraryDeckModel = nullptr;
    LibraryDeckFilterProxyModel* m_filteredLibraryModel = nullptr;
    QString m_librarySearchQuery;
    QString m_rawLyricsText;
    QMap<QString, QString> m_screenLayouts;
    QVariantList m_libraryFiles;
    QStringList m_availableLayouts;
    LyricsSyntaxHighlighter::ColorResolver m_componentColorResolver;
    QPointer<LyricsSyntaxHighlighter> m_highlighter;
};

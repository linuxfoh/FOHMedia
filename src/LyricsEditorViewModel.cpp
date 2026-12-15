#include "../inc/LyricsEditorViewModel.h"
#include "../inc/Library.h"
#include "../inc/ShowSerializer.h"
#include "../inc/ArrangementViewModel.h"
#include "../inc/ProPresenterImporter.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>

ImageSlidesListModel::ImageSlidesListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int ImageSlidesListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_items.size());
}

QVariant ImageSlidesListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return {};
    const auto& item = m_items.at(index.row());
    switch (role) {
    case IndexRole: return index.row();
    case ForegroundImageRole: return item.foregroundImage;
    case FileNameRole: return item.fileName;
    case TextRole: return item.text;
    default: return {};
    }
}

QHash<int, QByteArray> ImageSlidesListModel::roleNames() const {
    return {
        {IndexRole, "slideIndex"},
        {ForegroundImageRole, "foregroundImage"},
        {FileNameRole, "fileName"},
        {TextRole, "text"}
    };
}

void ImageSlidesListModel::resetFromSlides(const QList<SlideData>& slides) {
    beginResetModel();
    m_items.clear();
    m_items.reserve(slides.size());
    for (const auto& s : slides) {
        m_items.append({
            s.foregroundImage,
            QFileInfo(s.foregroundImage).fileName(),
            s.lines.join(QLatin1Char('\n'))
        });
    }
    endResetModel();
}

void ImageSlidesListModel::appendSlides(const QList<SlideData>& slides) {
    if (slides.isEmpty()) return;
    const int first = static_cast<int>(m_items.size());
    const int last = first + static_cast<int>(slides.size()) - 1;
    beginInsertRows(QModelIndex(), first, last);
    for (const auto& s : slides) {
        m_items.append({
            s.foregroundImage,
            QFileInfo(s.foregroundImage).fileName(),
            s.lines.join(QLatin1Char('\n'))
        });
    }
    endInsertRows();
}

void ImageSlidesListModel::replaceSlide(int index, const QString& relPath) {
    if (index < 0 || index >= m_items.size()) return;
    m_items[index].foregroundImage = relPath;
    m_items[index].fileName = QFileInfo(relPath).fileName();
    const QModelIndex idx = this->index(index, 0);
    emit dataChanged(idx, idx, {ForegroundImageRole, FileNameRole});
}

void ImageSlidesListModel::updateSlideText(int index, const QString& text) {
    if (index < 0 || index >= m_items.size()) return;
    if (m_items[index].text == text) return;
    m_items[index].text = text;
    const QModelIndex idx = this->index(index, 0);
    emit dataChanged(idx, idx, {TextRole});
}

void ImageSlidesListModel::moveSlide(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_items.size() ||
        toIndex < 0 || toIndex >= m_items.size() || fromIndex == toIndex) return;
    const int destRow = (toIndex > fromIndex) ? (toIndex + 1) : toIndex;
    beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), destRow);
    m_items.move(fromIndex, toIndex);
    endMoveRows();
    const int lo = qMin(fromIndex, toIndex);
    const int hi = qMax(fromIndex, toIndex);
    emit dataChanged(this->index(lo, 0), this->index(hi, 0), {IndexRole});
}

void ImageSlidesListModel::removeSlide(int index) {
    if (index < 0 || index >= m_items.size()) return;
    beginRemoveRows(QModelIndex(), index, index);
    m_items.removeAt(index);
    endRemoveRows();
    if (index < m_items.size()) {
        emit dataChanged(this->index(index, 0), this->index(static_cast<int>(m_items.size()) - 1, 0), {IndexRole});
    }
}

LibraryDeckListModel::LibraryDeckListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int LibraryDeckListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_entries.size());
}

QVariant LibraryDeckListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size()) return {};
    const auto& e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return e.title;
    case FilenameRole: return e.filename;
    case BaseFilenameRole: return e.baseFilename;
    case IsImageDeckRole: return e.isImageDeck;
    default: return {};
    }
}

QHash<int, QByteArray> LibraryDeckListModel::roleNames() const {
    return {
        {TitleRole, "title"},
        {FilenameRole, "filename"},
        {BaseFilenameRole, "baseFilename"},
        {IsImageDeckRole, "isImageDeck"}
    };
}

void LibraryDeckListModel::setEntries(QList<Entry> entries) {
    // Skip model reset if identical
    if (entries.size() == m_entries.size()) {
        bool same = true;
        for (int i = 0; i < entries.size(); ++i) {
            if (entries[i].filename != m_entries[i].filename ||
                entries[i].title != m_entries[i].title ||
                entries[i].isImageDeck != m_entries[i].isImageDeck) {
                same = false;
                break;
            }
        }
        if (same) return;
    }
    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
}

LibraryDeckFilterProxyModel::LibraryDeckFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent) {}

void LibraryDeckFilterProxyModel::setSearchQuery(const QString& query) {
    const QString normalized = query.trimmed().toLower();
    if (m_searchQuery != normalized) {
        beginFilterChange();
        m_searchQuery = normalized;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }
}

void LibraryDeckFilterProxyModel::setTypeFilter(const QString& filter) {
    if (m_typeFilter != filter) {
        beginFilterChange();
        m_typeFilter = filter;
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
    }
}

bool LibraryDeckFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!idx.isValid()) return false;
    const bool isImg = sourceModel()->data(idx, LibraryDeckListModel::IsImageDeckRole).toBool();
    if (m_typeFilter == QLatin1String("images") && !isImg) return false;
    if (m_typeFilter == QLatin1String("lyrics") && isImg) return false;
    if (!m_searchQuery.isEmpty()) {
        const QString title = sourceModel()->data(idx, LibraryDeckListModel::TitleRole).toString();
        if (!title.contains(m_searchQuery, Qt::CaseInsensitive)) return false;
    }
    return true;
}

LyricsEditorViewModel::LyricsEditorViewModel(QObject* parent)
    : QObject(parent), m_arrangementModel(new ArrangementViewModel(nullptr, this)),
      m_previewDeckModel(new SlideDeckViewModel(nullptr, this)),
      m_imageSlidesModel(new ImageSlidesListModel(this)),
      m_libraryDeckModel(new LibraryDeckListModel(this)),
      m_filteredLibraryModel(new LibraryDeckFilterProxyModel(this)) {
    m_filteredLibraryModel->setSourceModel(m_libraryDeckModel);
    refreshAvailableLayoutsCache();
    newDeck();
    refreshLibrary();
}

QVariantList LyricsEditorViewModel::libraryFiles() const {
    return m_libraryFiles;
}

QObject* LyricsEditorViewModel::filteredLibraryModel() const {
    return m_filteredLibraryModel;
}

QString LyricsEditorViewModel::librarySearchQuery() const {
    return m_filteredLibraryModel ? m_filteredLibraryModel->searchQuery() : QString();
}

void LyricsEditorViewModel::setLibrarySearchQuery(const QString& query) {
    if (m_filteredLibraryModel && m_filteredLibraryModel->searchQuery() != query.trimmed().toLower()) {
        m_filteredLibraryModel->setSearchQuery(query);
        emit libraryFilterChanged();
    }
}

QString LyricsEditorViewModel::libraryTypeFilter() const {
    return m_filteredLibraryModel ? m_filteredLibraryModel->typeFilter() : QStringLiteral("all");
}

void LyricsEditorViewModel::setLibraryTypeFilter(const QString& filter) {
    if (m_filteredLibraryModel && m_filteredLibraryModel->typeFilter() != filter) {
        m_filteredLibraryModel->setTypeFilter(filter);
        emit libraryFilterChanged();
    }
}

QString LyricsEditorViewModel::filteredLibraryFilenameAt(int row) const {
    if (!m_filteredLibraryModel || row < 0 || row >= m_filteredLibraryModel->rowCount()) return {};
    return m_filteredLibraryModel->data(m_filteredLibraryModel->index(row, 0), LibraryDeckListModel::FilenameRole).toString();
}

QString LyricsEditorViewModel::currentTitle() const {
    return m_currentDeck ? m_currentDeck->name() : "";
}

void LyricsEditorViewModel::setCurrentTitle(const QString& title) {
    if (m_currentDeck && m_currentDeck->name() != title) {
        m_currentDeck->setName(title);
        emit currentTitleChanged();
    }
}

QString LyricsEditorViewModel::currentArtists() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("artists");
}

void LyricsEditorViewModel::setCurrentArtists(const QString& artists) {
    if (m_currentDeck && m_currentDeck->metadataValue("artists") != artists) {
        m_currentDeck->setMetadataValue("artists", artists);
        emit currentArtistsChanged();
    }
}

QString LyricsEditorViewModel::currentCcli() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("ccli");
}

void LyricsEditorViewModel::setCurrentCcli(const QString& ccli) {
    if (m_currentDeck && m_currentDeck->metadataValue("ccli") != ccli) {
        m_currentDeck->setMetadataValue("ccli", ccli);
        emit currentCcliChanged();
    }
}

QString LyricsEditorViewModel::currentCopyright() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("copyright");
}

void LyricsEditorViewModel::setCurrentCopyright(const QString& copyright) {
    if (m_currentDeck && m_currentDeck->metadataValue("copyright") != copyright) {
        m_currentDeck->setMetadataValue("copyright", copyright);
        emit currentCopyrightChanged();
    }
}

QString LyricsEditorViewModel::currentKey() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("key");
}

void LyricsEditorViewModel::setCurrentKey(const QString& key) {
    if (m_currentDeck && m_currentDeck->metadataValue("key") != key) {
        m_currentDeck->setMetadataValue("key", key);
        emit currentKeyChanged();
    }
}

QString LyricsEditorViewModel::currentTempo() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("tempo");
}

void LyricsEditorViewModel::setCurrentTempo(const QString& tempo) {
    if (m_currentDeck && m_currentDeck->metadataValue("tempo") != tempo) {
        m_currentDeck->setMetadataValue("tempo", tempo);
        emit currentTempoChanged();
    }
}

QString LyricsEditorViewModel::currentTheme() const {
    if (!m_currentDeck) return "";
    return m_currentDeck->metadataValue("theme");
}

void LyricsEditorViewModel::setCurrentTheme(const QString& theme) {
    if (m_currentDeck && m_currentDeck->metadataValue("theme") != theme) {
        m_currentDeck->setMetadataValue("theme", theme);
        emit currentThemeChanged();
    }
}

QString LyricsEditorViewModel::rawLyricsText() const {
    return m_rawLyricsText;
}

QVariantList LyricsEditorViewModel::screenLayoutMappings() const {
    QVariantList list;
    for (auto it = m_screenLayouts.constBegin(); it != m_screenLayouts.constEnd(); ++it) {
        QVariantMap map;
        map["screenName"] = it.key();
        map["layoutFile"] = it.value();
        list.append(map);
    }
    return list;
}

void LyricsEditorViewModel::setScreenLayoutMapping(const QString& screenName, const QString& layoutFile) {
    QString normalized = layoutFile;
    if (normalized.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        normalized.chop(5);
    }
    if (m_screenLayouts.value(screenName) != normalized) {
        m_screenLayouts[screenName] = normalized;
        if (m_currentDeck) {
            auto comps = m_currentDeck->components();
            for (auto it = comps.begin(); it != comps.end(); ++it) {
                for (int i = 0; i < it.value().size(); ++i) {
                    it.value()[i].layouts[screenName] = normalized;
                }
            }
            m_currentDeck->setComponents(comps);
        }
        emit screenLayoutMappingsChanged();
    }
}

void LyricsEditorViewModel::removeScreenLayoutMapping(const QString& screenName) {
    if (m_screenLayouts.contains(screenName)) {
        m_screenLayouts.remove(screenName);
        if (m_currentDeck) {
            auto comps = m_currentDeck->components();
            for (auto it = comps.begin(); it != comps.end(); ++it) {
                for (int i = 0; i < it.value().size(); ++i) {
                    it.value()[i].layouts.remove(screenName);
                }
            }
            m_currentDeck->setComponents(comps);
        }
        emit screenLayoutMappingsChanged();
    }
}

void LyricsEditorViewModel::addScreenLayoutMapping(const QString& screenName, const QString& layoutFile) {
    if (!m_screenLayouts.contains(screenName)) {
        setScreenLayoutMapping(screenName, layoutFile);
    }
}

void LyricsEditorViewModel::refreshAvailableLayoutsCache() {
    const QStringList files = Library::listLayoutFiles();
    QStringList names;
    names.reserve(files.size() + 1);
    names.append(QStringLiteral("Disabled"));
    for (const QString& file : files) {
        names.append(QFileInfo(file).completeBaseName());
    }
    m_availableLayouts = std::move(names);
}

QStringList LyricsEditorViewModel::availableLayouts() const {
    return m_availableLayouts;
}

void LyricsEditorViewModel::notifyAvailableLayoutsChanged() {
    refreshAvailableLayoutsCache();
    emit availableLayoutsChanged();
}

void LyricsEditorViewModel::setRawLyricsText(const QString& text) {
    if (m_rawLyricsText != text) {
        m_rawLyricsText = text;
        emit rawLyricsTextChanged();
    }
}

SlideDeck* LyricsEditorViewModel::currentDeck() const {
    return m_currentDeck;
}

void LyricsEditorViewModel::setDefaultArrangementName(const QString& name) {
    if (m_currentDeck) {
        m_currentDeck->setDefaultArrangement(name);
    }
}

void LyricsEditorViewModel::setActiveArrangementName(const QString& name) {
    if (m_currentDeck) {
        m_currentDeck->setActiveArrangement(name);
    }
}

QObject* LyricsEditorViewModel::arrangementModel() const {
    return m_arrangementModel;
}

QObject* LyricsEditorViewModel::previewDeckModel() const {
    return m_previewDeckModel;
}

QStringList LyricsEditorViewModel::availableComponents() const {
    if (!m_currentDeck) return {};
    return m_currentDeck->componentOrder();
}

void LyricsEditorViewModel::refreshLibrary() {
    m_libraryFiles.clear();
    const auto list = Library::listDecksWithMetadata();
    m_libraryFiles.reserve(list.size());
    QList<LibraryDeckListModel::Entry> entries;
    entries.reserve(list.size());
    for (const auto& meta : list) {
        QVariantMap map;
        map[QStringLiteral("title")] = meta.title;
        map[QStringLiteral("filename")] = meta.path;
        map[QStringLiteral("isImageDeck")] = meta.isImageDeck;
        m_libraryFiles.append(map);

        entries.append({
            meta.title,
            meta.path,
            QFileInfo(meta.path).fileName(),
            meta.isImageDeck
        });
    }
    if (m_libraryDeckModel) {
        m_libraryDeckModel->setEntries(std::move(entries));
    }
    emit libraryFilesChanged();
}

void LyricsEditorViewModel::newDeck() {
    if (m_currentDeck) {
        m_currentDeck->deleteLater();
    }
    m_currentDeck = new SlideDeck("Untitled Lyrics", this);
    m_currentDeck->appendArrangement("Default");
    m_currentDeck->setDefaultArrangement("Default");
    m_currentDeck->setActiveArrangement("Default");
    
    static_cast<ArrangementViewModel*>(m_arrangementModel)->setDeck(m_currentDeck);
    m_previewDeckModel->setDeck(m_currentDeck);
    m_screenLayouts.clear();
    m_screenLayouts["Audience"] = "Default";
    m_screenLayouts["Stage"] = "StageDefault";
    
    setRawLyricsText("");
    syncImageSlidesModelFromDeck();
    emit currentTitleChanged();
    emit currentArtistsChanged();
    emit currentCcliChanged();
    emit currentCopyrightChanged();
    emit currentKeyChanged();
    emit currentTempoChanged();
    emit currentThemeChanged();
    emit currentDeckChanged();
    emit currentSourceFileChanged();
    emit availableComponentsChanged();
    emit screenLayoutMappingsChanged();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::newImageDeck(const QString& title) {
    Library::ensureDefaultImageLayout();
    notifyAvailableLayoutsChanged();

    if (m_currentDeck) {
        m_currentDeck->deleteLater();
    }
    const QString safeTitle = title.trimmed().isEmpty() ? QStringLiteral("Untitled Images") : title.trimmed();
    m_currentDeck = new SlideDeck(safeTitle, this);
    m_currentDeck->addComponent(QStringLiteral("Images"), QList<SlideData>{});
    m_currentDeck->setComponentOrder({QStringLiteral("Images")});
    Arrangement* arr = m_currentDeck->appendArrangement(QStringLiteral("Master"));
    arr->appendComponent(QStringLiteral("Images"));
    m_currentDeck->setDefaultArrangement(QStringLiteral("Master"));
    m_currentDeck->setActiveArrangement(QStringLiteral("Master"));

    static_cast<ArrangementViewModel*>(m_arrangementModel)->setDeck(m_currentDeck);
    m_previewDeckModel->setDeck(m_currentDeck);
    m_screenLayouts.clear();
    m_screenLayouts[QStringLiteral("Audience")] = QStringLiteral("ImageDefault");
    m_screenLayouts[QStringLiteral("Stage")] = QStringLiteral("StageDefault");

    updateRawTextFromDeck();
    syncImageSlidesModelFromDeck();
    emit currentTitleChanged();
    emit currentArtistsChanged();
    emit currentCcliChanged();
    emit currentCopyrightChanged();
    emit currentKeyChanged();
    emit currentTempoChanged();
    emit currentThemeChanged();
    emit currentDeckChanged();
    emit currentSourceFileChanged();
    emit availableComponentsChanged();
    emit screenLayoutMappingsChanged();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::loadFromLibrary(const QString& filename) {
    QString fullPath = QDir(Library::slidedecksDir()).filePath(filename);
    
    if (m_currentDeck) {
        m_currentDeck->deleteLater();
    }
    
    m_currentDeck = ShowSerializer::loadFohdFile(fullPath, this);
    if (!m_currentDeck) {
        newDeck(); // Fallback on failure
        return;
    }
    
    static_cast<ArrangementViewModel*>(m_arrangementModel)->setDeck(m_currentDeck);
    m_previewDeckModel->setDeck(m_currentDeck);
    
    // Extract layouts from the first non-empty slide in component order
    m_screenLayouts.clear();
    const auto comps = m_currentDeck->components();
    QStringList searchOrder = m_currentDeck->componentOrder();
    for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
        if (!searchOrder.contains(it.key())) {
            searchOrder.append(it.key());
        }
    }
    for (const QString& compName : searchOrder) {
        const auto& slides = comps.value(compName);
        if (!slides.isEmpty()) {
            m_screenLayouts = slides.first().layouts;
            for (auto it = m_screenLayouts.begin(); it != m_screenLayouts.end(); ++it) {
                if (it.value().endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
                    it.value().chop(5);
                }
            }
            break;
        }
    }
    if (!m_screenLayouts.contains("Audience")) {
        if (isCurrentDeckImageDeck()) {
            QString imgLayout = Library::ensureDefaultImageLayout();
            if (imgLayout.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
                imgLayout.chop(5);
            }
            m_screenLayouts["Audience"] = imgLayout.isEmpty() ? QStringLiteral("ImageDefault") : imgLayout;
        } else {
            m_screenLayouts["Audience"] = QStringLiteral("Default");
        }
    }
    if (!m_screenLayouts.contains("Stage")) m_screenLayouts["Stage"] = QStringLiteral("StageDefault");
    
    updateRawTextFromDeck();
    syncImageSlidesModelFromDeck();
    
    emit currentTitleChanged();
    emit currentArtistsChanged();
    emit currentCcliChanged();
    emit currentCopyrightChanged();
    emit currentKeyChanged();
    emit currentTempoChanged();
    emit currentThemeChanged();
    emit currentDeckChanged();
    emit currentSourceFileChanged();
    emit availableComponentsChanged();
    emit screenLayoutMappingsChanged();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::reloadCurrentDeck() {
    if (m_currentDeck) {
        QString filename = m_currentDeck->sourceFile();
        if (!filename.isEmpty()) {
            loadFromLibrary(filename);
        }
    }
}

void LyricsEditorViewModel::importFile(const QString& filePath) {
    QString imported = Library::importSlidedeckFile(filePath);
    if (!imported.isEmpty()) {
        refreshLibrary();
        loadFromLibrary(QFileInfo(imported).fileName());
    }
}

void LyricsEditorViewModel::importProFiles(const QVariantList& fileUrls) {
    bool importedAny = false;
    for (const QVariant& v : fileUrls) {
        QUrl url = v.toUrl();
        QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
        
        SlideDeck* parsedDeck = ProPresenterImporter::importProFile(path);
        if (parsedDeck) {
            ShowSerializer::saveDeckToFile(parsedDeck);
            parsedDeck->deleteLater();
            importedAny = true;
        }
    }
    if (importedAny) {
        refreshLibrary();
    }
}

void LyricsEditorViewModel::removeLibraryItem(const QString& filename) {
    const QString fullPath = QDir(Library::slidedecksDir()).filePath(filename);
    const QString relFileName = QFileInfo(fullPath).fileName();
    const QString deckName = Library::getDeckTitle(relFileName);
    
    static const QRegularExpression kNonAlnumSpaceDash(QStringLiteral("[^a-zA-Z0-9 -]"));
    QString safeDeckName = deckName;
    safeDeckName.replace(kNonAlnumSpaceDash, QString());
    safeDeckName = safeDeckName.trimmed();
    if (safeDeckName.isEmpty()) safeDeckName = QStringLiteral("Deck");

    const bool deletingCurrentDeck =
        m_currentDeck && !m_currentDeck->sourceFile().isEmpty() &&
        QFileInfo(QDir(Library::slidedecksDir()).filePath(m_currentDeck->sourceFile())).canonicalFilePath()
            == QFileInfo(fullPath).canonicalFilePath();

    if (QFile::remove(fullPath)) {
        bool otherDecksShareName = false;
        auto decks = Library::listDecksWithTitles();
        for (const auto& pair : decks) {
            QString otherSafeName = pair.first;
            otherSafeName.replace(kNonAlnumSpaceDash, QString());
            otherSafeName = otherSafeName.trimmed();
            if (otherSafeName.isEmpty()) otherSafeName = QStringLiteral("Deck");
            
            if (otherSafeName == safeDeckName) {
                otherDecksShareName = true;
                break;
            }
        }
        
        if (!otherDecksShareName) {
            QDir deckMediaDir(QDir(Library::mediaDir()).filePath(safeDeckName));
            if (deckMediaDir.exists()) {
                deckMediaDir.removeRecursively();
            }
        }

        if (deletingCurrentDeck) {
            newDeck();
        }
        refreshLibrary();
    }
}

void LyricsEditorViewModel::saveDeck(bool updateFromText) {
    if (!m_currentDeck) return;
    
    // Parse the current raw text into components only if requested
    if (updateFromText) {
        updateDeckFromRawText();
    }
    
    const QString prevSource = m_currentDeck->sourceFile();
    // Save to disk
    ShowSerializer::saveDeckToFile(m_currentDeck);
    if (m_currentDeck->sourceFile() != prevSource) {
        emit currentSourceFileChanged();
    }
    
    // Refresh library in case it's a new file
    refreshLibrary();
    
    emit deckSaved(m_currentDeck->sourceFile());
}

void LyricsEditorViewModel::updateRawTextFromDeck() {
    if (!m_currentDeck) return;
    
    QString text;
    for (const QString& compName : m_currentDeck->componentOrder()) {
        text += "[" + compName + "]\n";
        
        const auto& slides = m_currentDeck->components().value(compName);
        for (int i = 0; i < slides.size(); ++i) {
            const auto& slide = slides[i];
            for (const QString& line : slide.lines) {
                text += line + "\n";
            }
            if (i < slides.size() - 1) {
                text += "\n"; // double newline for slide break
            }
        }
        text += "\n"; // space between components
    }
    
    setRawLyricsText(text.trimmed());
}

void LyricsEditorViewModel::updateDeckFromRawText() {
    if (!m_currentDeck) return;

    const auto oldComps = m_currentDeck->components();
    
    QStringList lines = m_rawLyricsText.split('\n');
    QMap<QString, QList<SlideData>> components;
    QStringList componentOrder;
    
    QString currentComp;
    QStringList currentLines;
    bool parsingDuplicate = false;
    
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();
        
        if (line.isEmpty()) {
            if (!parsingDuplicate && !currentComp.isEmpty() && !currentLines.isEmpty()) {
                SlideData data;
                data.lines = currentLines;
                data.layouts = m_screenLayouts;
                components[currentComp].append(data);
                currentLines.clear();
            } else if (parsingDuplicate) {
                currentLines.clear();
            }
            continue;
        }

        if (line.startsWith("[") && line.endsWith("]")) {
            if (!parsingDuplicate && !currentComp.isEmpty() && !currentLines.isEmpty()) {
                SlideData data;
                data.lines = currentLines;
                data.layouts = m_screenLayouts;
                components[currentComp].append(data);
                currentLines.clear();
            } else if (parsingDuplicate) {
                currentLines.clear();
            }
            
            currentComp = line.mid(1, line.length() - 2);
            if (!components.contains(currentComp)) {
                componentOrder.append(currentComp);
                components.insert(currentComp, QList<SlideData>());
                parsingDuplicate = false;
            } else {
                parsingDuplicate = true;
            }
        } else {
            if (!parsingDuplicate) {
                currentLines.append(line);
            }
        }
    }
    
    if (!parsingDuplicate && !currentComp.isEmpty() && !currentLines.isEmpty()) {
        SlideData data;
        data.lines = currentLines;
        data.layouts = m_screenLayouts;
        components[currentComp].append(data);
    }
    
    for (const QString& compName : componentOrder) {
        const bool hadOldComp = oldComps.contains(compName);
        const QList<SlideData> oldSlides = hadOldComp ? oldComps.value(compName) : QList<SlideData>();
        bool hasOldImages = false;
        for (const auto& s : oldSlides) {
            if (!s.foregroundImage.isEmpty()) {
                hasOldImages = true;
                break;
            }
        }

        if (hasOldImages) {
            // Keep image components authoritative so blank overlay lines cannot shift or duplicate text
            // across slide indices during raw-text round-trips. Apply updated screen layouts in-place.
            QList<SlideData> preserved = oldSlides;
            for (auto& s : preserved) {
                s.layouts = m_screenLayouts;
            }
            components[compName] = preserved;
        } else if (components[compName].isEmpty()) {
            // Do not fabricate a phantom blank slide for an empty Images component
            if (compName != QLatin1String("Images")) {
                SlideData data;
                data.layouts = m_screenLayouts;
                components[compName].append(data);
            }
        }
    }
    
    m_currentDeck->setComponents(components);
    m_currentDeck->setComponentOrder(componentOrder);
    
    if (m_currentDeck->arrangementCount() == 0) {
        Arrangement* defaultArr = m_currentDeck->appendArrangement(QStringLiteral("Default"));
        defaultArr->setSequence(componentOrder);
    } else if (Arrangement* defaultArr = m_currentDeck->arrangement(m_currentDeck->defaultArrangementName())) {
        if (defaultArr->sequence().isEmpty()) {
            defaultArr->setSequence(componentOrder);
        }
    }
    
    if (m_currentDeck->defaultArrangementName().isEmpty() && m_currentDeck->arrangementCount() > 0) {
        m_currentDeck->setDefaultArrangement(m_currentDeck->arrangementAt(0)->name());
    }
    if (m_currentDeck->activeArrangementName().isEmpty() && m_currentDeck->arrangementCount() > 0) {
        m_currentDeck->setActiveArrangement(m_currentDeck->defaultArrangementName());
    }
    
    syncImageSlidesModelFromDeck();
    emit availableComponentsChanged();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::addArrangement(const QString& name) {
    if (m_currentDeck) {
        m_currentDeck->appendArrangement(name);
        m_currentDeck->setActiveArrangement(name);
    }
}

void LyricsEditorViewModel::removeArrangement(const QString& name) {
    if (m_currentDeck) {
        for (int i = 0; i < m_currentDeck->arrangementCount(); ++i) {
            if (m_currentDeck->arrangementAt(i)->name() == name) {
                m_currentDeck->removeArrangement(i);
                if (m_currentDeck->activeArrangementName() == name) {
                    m_currentDeck->setActiveArrangement(m_currentDeck->arrangementNames().isEmpty() ? "" : m_currentDeck->arrangementNames().first());
                }
                break;
            }
        }
    }
}

void LyricsEditorViewModel::cloneArrangement(const QString& sourceName, const QString& newName) {
    if (m_currentDeck) {
        Arrangement* sourceArr = m_currentDeck->arrangement(sourceName);
        if (sourceArr) {
            Arrangement* newArr = m_currentDeck->appendArrangement(newName);
            newArr->setSequence(sourceArr->sequence());
            m_currentDeck->setActiveArrangement(newName);
        }
    }
}

void LyricsEditorViewModel::setComponentColorResolver(LyricsSyntaxHighlighter::ColorResolver resolver) {
    m_componentColorResolver = std::move(resolver);
    if (m_highlighter) {
        m_highlighter->setColorResolver(m_componentColorResolver);
    }
}

void LyricsEditorViewModel::attachSyntaxHighlighter(QQuickTextDocument* quickDocument) {
    if (!quickDocument) {
        return;
    }
    QTextDocument* doc = quickDocument->textDocument();
    if (!doc) {
        return;
    }

    if (m_highlighter && m_highlighter->document() == doc) {
        m_highlighter->setColorResolver(m_componentColorResolver, true);
        return;
    }

    // Set color resolver BEFORE attaching document so Qt performs a single highlight pass instead of 3
    auto* highlighter = new LyricsSyntaxHighlighter(static_cast<QObject*>(doc));
    highlighter->setColorResolver(m_componentColorResolver, false);
    highlighter->setDocument(doc);
    m_highlighter = highlighter;
}

void LyricsEditorViewModel::rehighlightLyrics() {
    if (m_highlighter) {
        m_highlighter->rehighlight();
    }
}

QString LyricsEditorViewModel::activeImageComponentName() const {
    if (!m_currentDeck) return QStringLiteral("Images");
    const auto comps = m_currentDeck->components();
    if (comps.contains(QStringLiteral("Images"))) {
        return QStringLiteral("Images");
    }
    for (const QString& compName : m_currentDeck->componentOrder()) {
        for (const auto& s : comps.value(compName)) {
            if (!s.foregroundImage.isEmpty()) return compName;
        }
    }
    for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
        for (const auto& s : it.value()) {
            if (!s.foregroundImage.isEmpty()) return it.key();
        }
    }
    return QStringLiteral("Images");
}

void LyricsEditorViewModel::syncImageSlidesModelFromDeck() {
    if (!m_imageSlidesModel) return;
    if (!m_currentDeck) {
        m_imageSlidesModel->resetFromSlides({});
        return;
    }
    const QString compName = activeImageComponentName();
    m_imageSlidesModel->resetFromSlides(m_currentDeck->components().value(compName));
}

bool LyricsEditorViewModel::isCurrentDeckImageDeck() const {
    if (!m_currentDeck) return false;
    const auto comps = m_currentDeck->components();
    if (comps.contains(QStringLiteral("Images"))) return true;
    for (auto it = comps.constBegin(); it != comps.constEnd(); ++it) {
        for (const auto& s : it.value()) {
            if (!s.foregroundImage.isEmpty()) return true;
        }
    }
    return false;
}

QObject* LyricsEditorViewModel::imageSlidesModel() const {
    return m_imageSlidesModel;
}

int LyricsEditorViewModel::imageSlideCount() const {
    return m_imageSlidesModel ? m_imageSlidesModel->rowCount() : 0;
}

QString LyricsEditorViewModel::currentSourceFile() const {
    return m_currentDeck ? QFileInfo(m_currentDeck->sourceFile()).fileName() : QString();
}

QVariantList LyricsEditorViewModel::imageSlides() const {
    QVariantList result;
    if (!m_currentDeck) return result;
    const QString compName = activeImageComponentName();
    const QList<SlideData> slides = m_currentDeck->components().value(compName);
    result.reserve(slides.size());
    for (int i = 0; i < slides.size(); ++i) {
        const auto& s = slides.at(i);
        QVariantMap m;
        m[QStringLiteral("index")] = i;
        m[QStringLiteral("foregroundImage")] = s.foregroundImage;
        m[QStringLiteral("fileName")] = QFileInfo(s.foregroundImage).fileName();
        m[QStringLiteral("text")] = s.lines.join(QLatin1Char('\n'));
        result.append(m);
    }
    return result;
}

QString LyricsEditorViewModel::importMediaFileForDeck(const QString& filePathOrUrl) const {
    if (!m_currentDeck || filePathOrUrl.trimmed().isEmpty()) return {};

    QString localFile = filePathOrUrl;
    if (filePathOrUrl.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        localFile = QUrl(filePathOrUrl).toLocalFile();
    }
    const QFileInfo srcInfo(localFile);
    if (!srcInfo.exists() || !srcInfo.isFile()) return {};

    const QString suffix = srcInfo.suffix().toLower();
    if (suffix != QLatin1String("jpg") && suffix != QLatin1String("jpeg") &&
        suffix != QLatin1String("png") && suffix != QLatin1String("bmp") &&
        suffix != QLatin1String("webp") && suffix != QLatin1String("gif")) {
        return {};
    }

    const QDir mediaDir(Library::mediaDir());
    const QString canonicalMedia = mediaDir.canonicalPath();
    const QString canonicalSrc = srcInfo.canonicalFilePath();
    if (!canonicalMedia.isEmpty() && !canonicalSrc.isEmpty() &&
        canonicalSrc.startsWith(canonicalMedia + QLatin1Char('/'))) {
        return QDir(canonicalMedia).relativeFilePath(canonicalSrc);
    }

    static const QRegularExpression kNonAlnumSpaceDash(QStringLiteral("[^a-zA-Z0-9 -]"));
    QString safeDeckName = m_currentDeck->name();
    safeDeckName.replace(kNonAlnumSpaceDash, QString());
    safeDeckName = safeDeckName.trimmed();
    if (safeDeckName.isEmpty()) safeDeckName = QStringLiteral("Deck");
    const QString destDirStr = Library::mediaDir() + QLatin1Char('/') + safeDeckName;
    QDir destDir(destDirStr);
    if (!destDir.exists()) QDir().mkpath(destDirStr);

    const QString destPath = Library::uniqueDestPath(destDir.absolutePath(), srcInfo.fileName());
    if (QFile::copy(srcInfo.absoluteFilePath(), destPath)) {
        return mediaDir.relativeFilePath(destPath);
    }
    return {};
}

void LyricsEditorViewModel::ensureImagesComponentReady() {
    if (!m_currentDeck) return;
    const QString compName = activeImageComponentName();
    QStringList order = m_currentDeck->componentOrder();
    if (!order.contains(compName)) {
        order.append(compName);
        m_currentDeck->setComponentOrder(order);
    }
    if (m_currentDeck->arrangementCount() == 0) {
        Arrangement* arr = m_currentDeck->appendArrangement(QStringLiteral("Master"));
        arr->setSequence({compName});
        m_currentDeck->setDefaultArrangement(QStringLiteral("Master"));
        m_currentDeck->setActiveArrangement(QStringLiteral("Master"));
    } else {
        Arrangement* arr = m_currentDeck->arrangement(m_currentDeck->activeArrangementName());
        if (!arr) arr = m_currentDeck->arrangementAt(0);
        if (arr && !arr->sequence().contains(compName)) {
            QStringList seq = arr->sequence();
            seq.append(compName);
            arr->setSequence(seq);
        }
    }
}

void LyricsEditorViewModel::addImageSlidesFromUrls(const QVariantList& fileUrls) {
    if (!m_currentDeck || fileUrls.isEmpty()) return;

    auto comps = m_currentDeck->components();
    const QString compName = activeImageComponentName();
    QList<SlideData> compSlides = comps.value(compName);
    QList<SlideData> appended;

    for (const QVariant& v : fileUrls) {
        QString srcStr = v.typeId() == QMetaType::QUrl ? v.toUrl().toLocalFile() : v.toString();
        const QString relPath = importMediaFileForDeck(srcStr);
        if (relPath.isEmpty()) continue;

        SlideData data;
        data.lines = {QString()};
        data.layouts = m_screenLayouts;
        data.foregroundImage = relPath;
        compSlides.append(data);
        appended.append(data);
    }

    if (appended.isEmpty()) return;
    comps[compName] = compSlides;
    ensureImagesComponentReady();
    m_currentDeck->setComponents(comps);
    if (m_imageSlidesModel) {
        m_imageSlidesModel->appendSlides(appended);
    }
    updateRawTextFromDeck();
    emit availableComponentsChanged();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::addImageSlideFromMedia(const QString& filePathOrUrl) {
    addImageSlidesFromUrls({QVariant(filePathOrUrl)});
}

void LyricsEditorViewModel::replaceImageSlide(int index, const QString& filePathOrUrl) {
    if (!m_currentDeck) return;
    auto comps = m_currentDeck->components();
    const QString compName = activeImageComponentName();
    QList<SlideData> compSlides = comps.value(compName);
    if (index < 0 || index >= compSlides.size()) return;

    const QString relPath = importMediaFileForDeck(filePathOrUrl);
    if (relPath.isEmpty()) return;

    compSlides[index].foregroundImage = relPath;
    comps[compName] = compSlides;
    m_currentDeck->setComponents(comps);
    if (m_imageSlidesModel) {
        m_imageSlidesModel->replaceSlide(index, relPath);
    }
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::setImageSlideText(int index, const QString& text) {
    if (!m_currentDeck) return;
    auto comps = m_currentDeck->components();
    const QString compName = activeImageComponentName();
    QList<SlideData> compSlides = comps.value(compName);
    if (index < 0 || index >= compSlides.size()) return;

    const QStringList newLines = text.isEmpty() ? QStringList{QString()} : text.split(QLatin1Char('\n'));
    if (compSlides[index].lines == newLines) return;
    compSlides[index].lines = newLines;
    comps[compName] = compSlides;
    m_currentDeck->setComponents(comps);
    if (m_imageSlidesModel) {
        m_imageSlidesModel->updateSlideText(index, text);
    }
    updateRawTextFromDeck();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::moveImageSlide(int fromIndex, int toIndex) {
    if (!m_currentDeck) return;
    auto comps = m_currentDeck->components();
    const QString compName = activeImageComponentName();
    QList<SlideData> compSlides = comps.value(compName);
    if (fromIndex < 0 || fromIndex >= compSlides.size() ||
        toIndex < 0 || toIndex >= compSlides.size() || fromIndex == toIndex) return;

    compSlides.move(fromIndex, toIndex);
    comps[compName] = compSlides;
    m_currentDeck->setComponents(comps);
    if (m_imageSlidesModel) {
        m_imageSlidesModel->moveSlide(fromIndex, toIndex);
    }
    updateRawTextFromDeck();
    emit imageSlidesChanged();
}

void LyricsEditorViewModel::removeImageSlide(int index) {
    if (!m_currentDeck) return;
    auto comps = m_currentDeck->components();
    const QString compName = activeImageComponentName();
    QList<SlideData> compSlides = comps.value(compName);
    if (index < 0 || index >= compSlides.size()) return;

    compSlides.removeAt(index);
    comps[compName] = compSlides;
    m_currentDeck->setComponents(comps);
    if (m_imageSlidesModel) {
        m_imageSlidesModel->removeSlide(index);
    }
    updateRawTextFromDeck();
    emit imageSlidesChanged();
}

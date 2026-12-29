#include "../inc/LayoutEditorViewModel.h"
#include "../inc/Library.h"
#include "../inc/ShowSerializer.h"
#include "../inc/StageProtocol.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QUrl>
#include <algorithm>

namespace {
constexpr int kMaxUndoSteps = 50;
constexpr int kSaveDebounceMs = 250;
constexpr qint64 kUndoCoalesceMs = 400;

QString sanitizeLayoutName(const QString& rawName) {
    QString s = rawName.trimmed();
    if (s.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        s.chop(5);
    }
    static const QRegularExpression kIllegalChars(QStringLiteral(R"([/\\:*?"<>|\x00-\x1F])"));
    s.remove(kIllegalChars);
    while (s.contains(QLatin1String(".."))) {
        s.replace(QLatin1String(".."), QString());
    }
    while (s.startsWith(QLatin1Char('.'))) {
        s.remove(0, 1);
    }
    while (s.endsWith(QLatin1Char('.'))) {
        s.chop(1);
    }
    return s.trimmed();
}

QString formatResolutionBadge(int w, int h) {
    return QStringLiteral("%1\u00D7%2").arg(w > 0 ? w : 1920).arg(h > 0 ? h : 1080);
}
} // namespace

LayoutEditorViewModel::LayoutEditorViewModel(QObject* parent)
    : QAbstractListModel(parent)
{
    m_saveDebounceTimer = new QTimer(this);
    m_saveDebounceTimer->setSingleShot(true);
    m_saveDebounceTimer->setInterval(kSaveDebounceMs);
    connect(m_saveDebounceTimer, &QTimer::timeout, this, &LayoutEditorViewModel::saveActiveLayout);

    m_lastEditTimer.start();

    Library::ensureDirectories();
    loadLayouts();
}

LayoutEditorViewModel::~LayoutEditorViewModel() {
    const QSignalBlocker blocker(this);
    flushPendingSave();
}

void LayoutEditorViewModel::loadLayouts() {
    flushPendingSave();
    const bool hadActive = hasActiveLayout();
    beginResetModel();
    m_layoutFiles.clear();
    m_layoutResolutions.clear();
    QDir dir(Library::layoutsDir());
    m_layoutFiles = dir.entryList({QStringLiteral("*.fohl")}, QDir::Files, QDir::Name);
    for (const QString& fn : m_layoutFiles) {
        const QVariantMap props = Library::getLayoutProperties(fn);
        m_layoutResolutions.insert(
            fn,
            formatResolutionBadge(props.value(QStringLiteral("width"), 1920).toInt(),
                                  props.value(QStringLiteral("height"), 1080).toInt()));
    }
    m_activeIndex = -1;
    m_activeLayout = SlideLayout{};
    m_selectedElementId.clear();
    clearUndoHistory();
    endResetModel();
    if (hadActive) {
        emit hasActiveLayoutChanged();
    }
    emitAllLayoutSignals();
    emit layoutNameChanged();
}

void LayoutEditorViewModel::refreshLayouts() {
    QDir dir(Library::layoutsDir());
    const QStringList files = dir.entryList({QStringLiteral("*.fohl")}, QDir::Files, QDir::Name);
    if (files == m_layoutFiles) {
        return;
    }

    const QString prevActiveFile = (m_activeIndex >= 0 && m_activeIndex < m_layoutFiles.size())
                                       ? m_layoutFiles.at(m_activeIndex)
                                       : QString();

    if (!prevActiveFile.isEmpty() && files.contains(prevActiveFile)) {
        flushPendingSave();
    } else {
        m_dirty = false;
        if (m_saveDebounceTimer && m_saveDebounceTimer->isActive()) {
            m_saveDebounceTimer->stop();
        }
    }

    beginResetModel();
    m_layoutFiles = files;
    m_layoutResolutions.clear();
    for (const QString& fn : m_layoutFiles) {
        const QVariantMap props = Library::getLayoutProperties(fn);
        m_layoutResolutions.insert(
            fn,
            formatResolutionBadge(props.value(QStringLiteral("width"), 1920).toInt(),
                                  props.value(QStringLiteral("height"), 1080).toInt()));
    }
    m_activeIndex = prevActiveFile.isEmpty() ? -1 : static_cast<int>(m_layoutFiles.indexOf(prevActiveFile));
    if (m_activeIndex < 0 && !prevActiveFile.isEmpty()) {
        m_activeLayout = SlideLayout{};
        m_selectedElementId.clear();
        clearUndoHistory();
    }
    endResetModel();

    if (m_activeIndex < 0 && !prevActiveFile.isEmpty()) {
        emit hasActiveLayoutChanged();
        emitAllLayoutSignals();
        emit layoutNameChanged();
    }
}

int LayoutEditorViewModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_layoutFiles.size());
}

QVariant LayoutEditorViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_layoutFiles.size()) return {};

    const QString& fileName = m_layoutFiles.at(index.row());

    if (role == NameRole) {
        if (fileName.endsWith(QLatin1String(".fohl"))) {
            return fileName.left(fileName.length() - 5);
        }
        return fileName;
    }
    if (role == IsActiveRole) {
        return index.row() == m_activeIndex;
    }
    if (role == ResolutionRole) {
        return m_layoutResolutions.value(fileName, QStringLiteral("1920\u00D71080"));
    }

    return {};
}

QHash<int, QByteArray> LayoutEditorViewModel::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[NameRole] = "layoutName";
    roles[IsActiveRole] = "isActive";
    roles[ResolutionRole] = "resolution";
    return roles;
}

void LayoutEditorViewModel::setActiveLayoutIndex(int index) {
    if (index < 0 || index >= m_layoutFiles.size()) return;
    if (index == m_activeIndex) return;
    flushPendingSave();

    const int oldIndex = m_activeIndex;
    const bool hadActive = hasActiveLayout();
    if (!loadLayoutFromFile(m_layoutFiles.at(index))) {
        return;
    }

    m_activeIndex = index;

    if (oldIndex != -1 && oldIndex < m_layoutFiles.size()) {
        emit dataChanged(this->index(oldIndex, 0), this->index(oldIndex, 0), {IsActiveRole});
    }
    emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {IsActiveRole});
    if (!hadActive) {
        emit hasActiveLayoutChanged();
    }
    emitAllLayoutSignals();
    emit layoutNameChanged();
}

bool LayoutEditorViewModel::loadLayoutFromFile(const QString& fileName) {
    const QString path = QDir(Library::layoutsDir()).filePath(fileName);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "LayoutEditorViewModel: failed to open layout file:" << path;
        return false;
    }

    const QByteArray data = file.readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        qWarning() << "LayoutEditorViewModel: invalid JSON in layout file:" << path;
        return false;
    }

    SlideLayout loaded = SlideLayout::fromJson(doc.object());
    if (fileName.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        loaded.name = fileName.left(fileName.length() - 5);
    }

    m_activeLayout = std::move(loaded);
    normalizeZOrders();
    clearUndoHistory();
    m_selectedElementId.clear();
    return true;
}

void LayoutEditorViewModel::scheduleSave() {
    if (m_activeIndex < 0) return;
    m_dirty = true;
    if (m_saveDebounceTimer) {
        m_saveDebounceTimer->start();
    }
}

void LayoutEditorViewModel::flushPendingSave() {
    if (m_saveDebounceTimer && m_saveDebounceTimer->isActive()) {
        m_saveDebounceTimer->stop();
    }
    if (m_dirty && m_activeIndex >= 0) {
        saveActiveLayout();
    }
}

void LayoutEditorViewModel::saveActiveLayout() {
    if (m_activeIndex < 0 || m_activeIndex >= m_layoutFiles.size()) return;
    if (m_saveDebounceTimer && m_saveDebounceTimer->isActive()) {
        m_saveDebounceTimer->stop();
    }

    const QString fileName = m_layoutFiles.at(m_activeIndex);
    if (fileName.endsWith(QLatin1String(".fohl"), Qt::CaseInsensitive)) {
        m_activeLayout.name = fileName.left(fileName.length() - 5);
    }

    const QString layoutPath = QDir(Library::layoutsDir()).filePath(fileName);
    if (!ShowSerializer::saveLayoutToFile(m_activeLayout, layoutPath)) {
        qWarning() << "LayoutEditorViewModel: failed to save layout file:" << layoutPath;
        return;
    }

    m_dirty = false;
    Library::invalidateLayoutCache(fileName);
    m_layoutResolutions.insert(fileName, formatResolutionBadge(m_activeLayout.width, m_activeLayout.height));
    emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
    emit layoutSaved(m_activeLayout.name);
}

void LayoutEditorViewModel::createNewLayout(const QString& name,
                                            int width,
                                            int height,
                                            const QString& templateId) {
    flushPendingSave();
    const QString trimmedName = sanitizeLayoutName(name);
    if (trimmedName.isEmpty()) return;

    const int w = qBound(100, width > 0 ? width : 1920, 10000);
    const int h = qBound(100, height > 0 ? height : 1080, 10000);
    const QString tmpl = templateId.trimmed().toLower();
    const QString fileName = trimmedName + QStringLiteral(".fohl");
    const QString destPath = Library::uniqueDestPath(Library::layoutsDir(), fileName);
    const QFileInfo destInfo(destPath);

    const int marginX = qMax(32, (w * 100) / 1920);
    const int marginY = qMax(32, (h * 100) / 1080);

    SlideLayout newLayout;
    newLayout.name = destInfo.completeBaseName();
    newLayout.width = w;
    newLayout.height = h;
    newLayout.fontFamily = QStringLiteral("Bebas Neue");
    newLayout.fontSize = qMax(24, (h * 90) / 1080);
    newLayout.fontColor = Qt::white;
    newLayout.backgroundColor = Qt::black;
    newLayout.alignment = Qt::AlignCenter;

    if (tmpl == QLatin1String("blank")) {
        newLayout.hasMainText = false;
        newLayout.hasNextText = false;
        newLayout.hasSlideImage = false;
    } else if (tmpl == QLatin1String("confidence")) {
        newLayout.allowDeckBackground = false;
        newLayout.hasMainText = true;
        newLayout.textBounds = QRect(0, 0, w, h / 2);
        newLayout.mainTextZOrder = 1;
        newLayout.hasNextText = true;
        newLayout.nextTextBounds = QRect(0, h / 2, w, h - (h / 2));
        newLayout.nextFontFamily = QStringLiteral("Bebas Neue");
        newLayout.nextFontSize = qMax(20, (h * 70) / 1080);
        newLayout.nextFontColor = QColor(QStringLiteral("#ffa500"));
        newLayout.nextTextZOrder = 2;
    } else if (tmpl == QLatin1String("image")) {
        newLayout.hasSlideImage = true;
        newLayout.slideImageBounds = QRect(0, 0, w, h);
        newLayout.slideImageFitMode = QStringLiteral("fit");
        newLayout.slideImageZOrder = 0;
        newLayout.hasMainText = true;
        newLayout.textBounds = QRect(marginX, marginY, qMax(100, w - 2 * marginX), qMax(100, h - 2 * marginY));
        newLayout.mainTextZOrder = 1;
    } else {
        // "standard" (default)
        newLayout.hasMainText = true;
        newLayout.textBounds = QRect(marginX, marginY, qMax(100, w - 2 * marginX), qMax(100, h - 2 * marginY));
        newLayout.mainTextZOrder = 1;
    }

    if (!ShowSerializer::saveLayoutToFile(newLayout, destPath)) {
        qWarning() << "LayoutEditorViewModel: failed to create layout file:" << destPath;
        return;
    }
    const QString savedFileName = destInfo.fileName();
    Library::invalidateLayoutCache(savedFileName);

    loadLayouts();
    emit layoutsListChanged();

    for (int i = 0; i < m_layoutFiles.size(); ++i) {
        if (m_layoutFiles.at(i) == savedFileName) {
            setActiveLayoutIndex(i);
            break;
        }
    }
}

void LayoutEditorViewModel::removeActiveLayout() {
    if (m_activeIndex < 0 || m_activeIndex >= m_layoutFiles.size()) return;
    m_dirty = false;
    if (m_saveDebounceTimer) m_saveDebounceTimer->stop();
    const QString fn = m_layoutFiles.at(m_activeIndex);
    const QString path = QDir(Library::layoutsDir()).filePath(fn);
    QFile::remove(path);
    Library::invalidateLayoutCache(fn);
    loadLayouts();
    emit layoutsListChanged();
}

void LayoutEditorViewModel::cloneActiveLayout(const QString& newName) {
    if (m_activeIndex < 0) return;
    flushPendingSave();
    const QString trimmed = sanitizeLayoutName(newName);
    if (trimmed.isEmpty()) return;

    const QString fileName = trimmed + QStringLiteral(".fohl");
    const QString destPath = Library::uniqueDestPath(Library::layoutsDir(), fileName);
    const QFileInfo destInfo(destPath);

    SlideLayout clonedLayout = m_activeLayout;
    clonedLayout.name = destInfo.completeBaseName();
    if (!ShowSerializer::saveLayoutToFile(clonedLayout, destPath)) {
        qWarning() << "LayoutEditorViewModel: failed to clone layout file:" << destPath;
        return;
    }
    const QString savedFileName = destInfo.fileName();
    Library::invalidateLayoutCache(savedFileName);

    loadLayouts();
    emit layoutsListChanged();

    for (int i = 0; i < m_layoutFiles.size(); ++i) {
        if (m_layoutFiles.at(i) == savedFileName) {
            setActiveLayoutIndex(i);
            break;
        }
    }
}

void LayoutEditorViewModel::renameActiveLayout(const QString& newName) {
    if (m_activeIndex < 0 || m_activeIndex >= m_layoutFiles.size()) return;
    flushPendingSave();
    const QString trimmed = sanitizeLayoutName(newName);
    if (trimmed.isEmpty() || trimmed == m_activeLayout.name) return;

    const QString oldFn = m_layoutFiles.at(m_activeIndex);
    const QString oldPath = QDir(Library::layoutsDir()).filePath(oldFn);
    const QString requestedFn = trimmed + QStringLiteral(".fohl");
    QString savedFileName;

    if (oldFn.compare(requestedFn, Qt::CaseInsensitive) == 0) {
        // Case-only rename: handle safely on both case-sensitive and case-insensitive filesystems
        const QString targetPath = QDir(Library::layoutsDir()).filePath(requestedFn);
        SlideLayout updated = m_activeLayout;
        updated.name = trimmed;
        if (!ShowSerializer::saveLayoutToFile(updated, oldPath)) {
            qWarning() << "LayoutEditorViewModel: failed to update layout during case rename:" << oldPath;
            return;
        }
        if (oldPath != targetPath) {
            const QString tmpPath = Library::uniqueDestPath(Library::layoutsDir(), requestedFn + QStringLiteral(".tmp"));
            if (!QFile::rename(oldPath, tmpPath) || !QFile::rename(tmpPath, targetPath)) {
                QFile::rename(tmpPath, oldPath);
                qWarning() << "LayoutEditorViewModel: failed to rename layout file:" << oldPath << "->" << targetPath;
                return;
            }
        }
        m_activeLayout.name = trimmed;
        savedFileName = requestedFn;
    } else {
        const QString newPath = Library::uniqueDestPath(Library::layoutsDir(), requestedFn);
        const QFileInfo newInfo(newPath);
        SlideLayout updated = m_activeLayout;
        updated.name = newInfo.completeBaseName();

        if (!ShowSerializer::saveLayoutToFile(updated, newPath)) {
            qWarning() << "LayoutEditorViewModel: failed to save renamed layout file:" << newPath;
            return;
        }

        if (QFileInfo(oldPath).canonicalFilePath() != QFileInfo(newPath).canonicalFilePath()) {
            QFile::remove(oldPath);
        }
        m_activeLayout.name = updated.name;
        savedFileName = newInfo.fileName();
    }

    Library::invalidateLayoutCache(oldFn);
    Library::invalidateLayoutCache(savedFileName);

    loadLayouts();
    emit layoutsListChanged();

    for (int i = 0; i < m_layoutFiles.size(); ++i) {
        if (m_layoutFiles.at(i) == savedFileName) {
            setActiveLayoutIndex(i);
            break;
        }
    }
}

bool LayoutEditorViewModel::hasActiveLayout() const {
    return m_activeIndex >= 0 && m_activeIndex < m_layoutFiles.size();
}

void LayoutEditorViewModel::selectBackgroundImage(const QString& fileUrl) {
    if (m_activeIndex < 0) return;

    const QUrl url(fileUrl);
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : fileUrl;

    const QFileInfo fileInfo(localPath);
    if (!fileInfo.exists() || !fileInfo.isFile()) return;

    // Avoid duplicating images that already live inside Library::mediaDir()
    const QString canonicalMedia = QDir(Library::mediaDir()).canonicalPath();
    const QString canonicalSrc = fileInfo.canonicalFilePath();
    if (!canonicalMedia.isEmpty() && !canonicalSrc.isEmpty() &&
        canonicalSrc.startsWith(canonicalMedia + QLatin1Char('/'))) {
        setBackgroundImage(QDir(canonicalMedia).relativeFilePath(canonicalSrc));
        return;
    }

    const QString destPath = Library::uniqueDestPath(Library::mediaDir(), fileInfo.fileName());
    if (QFile::copy(localPath, destPath)) {
        setBackgroundImage(QFileInfo(destPath).fileName());
    }
}

// --- Undo / Redo ---

void LayoutEditorViewModel::clearUndoHistory() {
    const bool hadAny = !m_undoStack.isEmpty() || !m_redoStack.isEmpty();
    m_undoStack.clear();
    m_redoStack.clear();
    m_lastCoalesceKey.clear();
    if (hadAny) emit undoRedoChanged();
}

void LayoutEditorViewModel::pushUndoState(const QString& coalesceKey) {
    if (m_activeIndex < 0) return;

    if (!coalesceKey.isEmpty() &&
        coalesceKey == m_lastCoalesceKey &&
        !m_undoStack.isEmpty() &&
        m_lastEditTimer.elapsed() < kUndoCoalesceMs) {
        m_lastEditTimer.restart();
        return;
    }

    m_undoStack.append(m_activeLayout);
    while (m_undoStack.size() > kMaxUndoSteps) {
        m_undoStack.removeFirst();
    }
    m_redoStack.clear();
    m_lastCoalesceKey = coalesceKey;
    m_lastEditTimer.restart();
    emit undoRedoChanged();
}

void LayoutEditorViewModel::undo() {
    if (m_undoStack.isEmpty() || !hasActiveLayout()) return;
    m_redoStack.append(m_activeLayout);
    m_activeLayout = m_undoStack.takeLast();
    m_lastCoalesceKey.clear();
    if (!m_selectedElementId.isEmpty() && !elementExists(m_selectedElementId)) {
        m_selectedElementId.clear();
    }
    const QString fn = m_layoutFiles.at(m_activeIndex);
    m_layoutResolutions.insert(fn, formatResolutionBadge(m_activeLayout.width, m_activeLayout.height));
    emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
    scheduleSave();
    emitAllLayoutSignals();
    emit undoRedoChanged();
}

void LayoutEditorViewModel::redo() {
    if (m_redoStack.isEmpty() || !hasActiveLayout()) return;
    m_undoStack.append(m_activeLayout);
    m_activeLayout = m_redoStack.takeLast();
    m_lastCoalesceKey.clear();
    if (!m_selectedElementId.isEmpty() && !elementExists(m_selectedElementId)) {
        m_selectedElementId.clear();
    }
    const QString fn = m_layoutFiles.at(m_activeIndex);
    m_layoutResolutions.insert(fn, formatResolutionBadge(m_activeLayout.width, m_activeLayout.height));
    emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
    scheduleSave();
    emitAllLayoutSignals();
    emit undoRedoChanged();
}

void LayoutEditorViewModel::emitSelectionSignals() {
    emit selectedElementIdChanged();
    emit selectedBoundsChanged();
    emit selectedFontFamilyChanged();
    emit selectedStyleChanged();
    emit selectedMetaChanged();
}

void LayoutEditorViewModel::emitAllLayoutSignals() {
    emit activeLayoutChanged();
    emit timersChanged();
    emit customElementsChanged();
    emit layersChanged();
    emitSelectionSignals();
}

// --- Getters ---
QString LayoutEditorViewModel::layoutName() const { return m_activeLayout.name; }
int LayoutEditorViewModel::canvasWidth() const { return m_activeLayout.width; }
int LayoutEditorViewModel::canvasHeight() const { return m_activeLayout.height; }
QColor LayoutEditorViewModel::backgroundColor() const { return m_activeLayout.backgroundColor; }
QString LayoutEditorViewModel::backgroundImage() const { return m_activeLayout.backgroundImage; }
bool LayoutEditorViewModel::allowDeckBackground() const { return m_activeLayout.allowDeckBackground; }
QString LayoutEditorViewModel::mediaDir() const { return Library::mediaDir(); }

bool LayoutEditorViewModel::hasMainText() const { return m_activeLayout.hasMainText; }
QRect LayoutEditorViewModel::textBounds() const { return m_activeLayout.textBounds; }
QString LayoutEditorViewModel::fontFamily() const { return m_activeLayout.fontFamily; }
int LayoutEditorViewModel::fontSize() const { return m_activeLayout.fontSize; }
QColor LayoutEditorViewModel::fontColor() const { return m_activeLayout.fontColor; }
bool LayoutEditorViewModel::isBold() const { return m_activeLayout.isBold; }
bool LayoutEditorViewModel::isItalic() const { return m_activeLayout.isItalic; }
bool LayoutEditorViewModel::allCaps() const { return m_activeLayout.allCaps; }
int LayoutEditorViewModel::alignment() const { return static_cast<int>(m_activeLayout.alignment); }
bool LayoutEditorViewModel::shadowEnabled() const { return m_activeLayout.shadowEnabled; }
QColor LayoutEditorViewModel::shadowColor() const { return m_activeLayout.shadowColor; }
int LayoutEditorViewModel::shadowBlur() const { return m_activeLayout.shadowBlur; }
int LayoutEditorViewModel::shadowOffsetX() const { return m_activeLayout.shadowOffsetX; }
int LayoutEditorViewModel::shadowOffsetY() const { return m_activeLayout.shadowOffsetY; }
int LayoutEditorViewModel::mainTextZOrder() const { return m_activeLayout.mainTextZOrder; }
bool LayoutEditorViewModel::mainTextLocked() const { return m_activeLayout.mainTextLocked; }

bool LayoutEditorViewModel::hasNextText() const { return m_activeLayout.hasNextText; }
QRect LayoutEditorViewModel::nextTextBounds() const { return m_activeLayout.nextTextBounds; }
QString LayoutEditorViewModel::nextFontFamily() const { return m_activeLayout.nextFontFamily; }
int LayoutEditorViewModel::nextFontSize() const { return m_activeLayout.nextFontSize; }
QColor LayoutEditorViewModel::nextFontColor() const { return m_activeLayout.nextFontColor; }
bool LayoutEditorViewModel::nextIsBold() const { return m_activeLayout.nextIsBold; }
bool LayoutEditorViewModel::nextIsItalic() const { return m_activeLayout.nextIsItalic; }
bool LayoutEditorViewModel::nextAllCaps() const { return m_activeLayout.nextAllCaps; }
int LayoutEditorViewModel::nextAlignment() const { return static_cast<int>(m_activeLayout.nextAlignment); }
bool LayoutEditorViewModel::nextShadowEnabled() const { return m_activeLayout.nextShadowEnabled; }
QColor LayoutEditorViewModel::nextShadowColor() const { return m_activeLayout.nextShadowColor; }
int LayoutEditorViewModel::nextShadowBlur() const { return m_activeLayout.nextShadowBlur; }
int LayoutEditorViewModel::nextShadowOffsetX() const { return m_activeLayout.nextShadowOffsetX; }
int LayoutEditorViewModel::nextShadowOffsetY() const { return m_activeLayout.nextShadowOffsetY; }
int LayoutEditorViewModel::nextTextZOrder() const { return m_activeLayout.nextTextZOrder; }
bool LayoutEditorViewModel::nextTextLocked() const { return m_activeLayout.nextTextLocked; }

bool LayoutEditorViewModel::hasSlideImage() const { return m_activeLayout.hasSlideImage; }
QRect LayoutEditorViewModel::slideImageBounds() const { return m_activeLayout.slideImageBounds; }
QString LayoutEditorViewModel::slideImageFitMode() const { return m_activeLayout.slideImageFitMode; }
int LayoutEditorViewModel::slideImageCornerRadius() const { return m_activeLayout.slideImageCornerRadius; }
int LayoutEditorViewModel::slideImageBorderWidth() const { return m_activeLayout.slideImageBorderWidth; }
QColor LayoutEditorViewModel::slideImageBorderColor() const { return m_activeLayout.slideImageBorderColor; }
int LayoutEditorViewModel::slideImageZOrder() const { return m_activeLayout.slideImageZOrder; }
bool LayoutEditorViewModel::slideImageLocked() const { return m_activeLayout.slideImageLocked; }

// --- Setters ---
void LayoutEditorViewModel::setSelectedElementId(const QString& id) {
    const QString normalized = (id.isEmpty() || elementExists(id)) ? id : QString();
    if (m_selectedElementId != normalized) {
        m_selectedElementId = normalized;
        emitSelectionSignals();
    }
}

void LayoutEditorViewModel::setCanvasSize(int width, int height) {
    if (!hasActiveLayout()) return;
    const int w = qMax(100, width);
    const int h = qMax(100, height);
    if (m_activeLayout.width == w && m_activeLayout.height == h) return;
    pushUndoState();
    m_activeLayout.width = w;
    m_activeLayout.height = h;
    const QString fn = m_layoutFiles.at(m_activeIndex);
    m_layoutResolutions.insert(fn, formatResolutionBadge(w, h));
    emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
    scheduleSave();
    emit activeLayoutChanged();
}

void LayoutEditorViewModel::setCanvasWidth(int width) {
    if (!hasActiveLayout()) return;
    const int w = qMax(100, width);
    if (m_activeLayout.width != w) {
        pushUndoState(QStringLiteral("canvasW"));
        m_activeLayout.width = w;
        const QString fn = m_layoutFiles.at(m_activeIndex);
        m_layoutResolutions.insert(fn, formatResolutionBadge(m_activeLayout.width, m_activeLayout.height));
        emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setCanvasHeight(int height) {
    if (!hasActiveLayout()) return;
    const int h = qMax(100, height);
    if (m_activeLayout.height != h) {
        pushUndoState(QStringLiteral("canvasH"));
        m_activeLayout.height = h;
        const QString fn = m_layoutFiles.at(m_activeIndex);
        m_layoutResolutions.insert(fn, formatResolutionBadge(m_activeLayout.width, m_activeLayout.height));
        emit dataChanged(this->index(m_activeIndex, 0), this->index(m_activeIndex, 0), {ResolutionRole});
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setBackgroundColor(const QColor& color) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.backgroundColor != color) {
        pushUndoState();
        m_activeLayout.backgroundColor = color;
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setBackgroundImage(const QString& image) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.backgroundImage != image) {
        pushUndoState();
        m_activeLayout.backgroundImage = image;
        if (!image.isEmpty()) {
            StageProtocol::prewarmCastMediaCacheAsync(image, StageProtocol::castPrewarmMaxDim(), true);
        }
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setAllowDeckBackground(bool allow) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.allowDeckBackground != allow) {
        pushUndoState();
        m_activeLayout.allowDeckBackground = allow;
        scheduleSave();
        emit activeLayoutChanged();
    }
}

void LayoutEditorViewModel::setHasMainText(bool hasMain) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.hasMainText != hasMain) {
        pushUndoState();
        m_activeLayout.hasMainText = hasMain;
        if (hasMain) {
            m_activeLayout.mainTextLocked = false;
            if (m_activeLayout.textBounds.isEmpty()) {
                m_activeLayout.textBounds = QRect(100, 100, qMax(100, m_activeLayout.width - 200), qMax(100, m_activeLayout.height - 200));
            }
            m_activeLayout.mainTextZOrder = maxZOrder() + 1;
            normalizeZOrders();
        }
        if (!hasMain && m_selectedElementId == QLatin1String("mainText")) {
            m_selectedElementId.clear();
            emitSelectionSignals();
        }
        scheduleSave();
        emit activeLayoutChanged();
        emit layersChanged();
    }
}
void LayoutEditorViewModel::setTextBounds(const QRect& bounds) {
    if (!hasActiveLayout() || !m_activeLayout.hasMainText) return;
    const QRect clamped(bounds.x(), bounds.y(), qMax(20, bounds.width()), qMax(20, bounds.height()));
    if (m_activeLayout.textBounds != clamped) {
        pushUndoState(QStringLiteral("bounds_mainText"));
        m_activeLayout.textBounds = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedBoundsChanged();
    }
}
void LayoutEditorViewModel::setFontFamily(const QString& font) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.fontFamily != font) {
        pushUndoState();
        m_activeLayout.fontFamily = font;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedFontFamilyChanged();
    }
}
void LayoutEditorViewModel::setFontSize(int size) {
    if (!hasActiveLayout()) return;
    const int clamped = qMax(1, size);
    if (m_activeLayout.fontSize != clamped) {
        pushUndoState(QStringLiteral("fontSize_mainText"));
        m_activeLayout.fontSize = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setFontColor(const QColor& color) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.fontColor != color) {
        pushUndoState();
        m_activeLayout.fontColor = color;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setIsBold(bool bold) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.isBold != bold) {
        pushUndoState();
        m_activeLayout.isBold = bold;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setIsItalic(bool italic) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.isItalic != italic) {
        pushUndoState();
        m_activeLayout.isItalic = italic;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setAllCaps(bool caps) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.allCaps != caps) {
        pushUndoState();
        m_activeLayout.allCaps = caps;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setAlignment(int align) {
    if (hasActiveLayout() && static_cast<int>(m_activeLayout.alignment) != align) {
        pushUndoState();
        m_activeLayout.alignment = static_cast<Qt::Alignment>(align);
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
        scheduleSave();
    }
}
void LayoutEditorViewModel::setShadowEnabled(bool enabled) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.shadowEnabled != enabled) {
        pushUndoState();
        m_activeLayout.shadowEnabled = enabled;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setShadowColor(const QColor& color) {
    if (!hasActiveLayout() || !color.isValid()) return;
    if (m_activeLayout.shadowColor != color) {
        pushUndoState(QStringLiteral("shadowColor_mainText"));
        m_activeLayout.shadowColor = color;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setShadowBlur(int blur) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(0, blur, 100);
    if (m_activeLayout.shadowBlur != clamped) {
        pushUndoState(QStringLiteral("shadowBlur_mainText"));
        m_activeLayout.shadowBlur = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setShadowOffsetX(int offsetX) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetX, 200);
    if (m_activeLayout.shadowOffsetX != clamped) {
        pushUndoState(QStringLiteral("shadowOffX_mainText"));
        m_activeLayout.shadowOffsetX = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setShadowOffsetY(int offsetY) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetY, 200);
    if (m_activeLayout.shadowOffsetY != clamped) {
        pushUndoState(QStringLiteral("shadowOffY_mainText"));
        m_activeLayout.shadowOffsetY = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("mainText")) emit selectedStyleChanged();
    }
}

void LayoutEditorViewModel::setHasNextText(bool hasNext) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.hasNextText != hasNext) {
        pushUndoState();
        m_activeLayout.hasNextText = hasNext;
        if (hasNext) {
            m_activeLayout.nextTextLocked = false;
            if (m_activeLayout.nextTextBounds.isEmpty()) {
                m_activeLayout.nextTextBounds = QRect(0, m_activeLayout.height / 2, m_activeLayout.width, qMax(100, m_activeLayout.height / 2));
            }
            m_activeLayout.nextTextZOrder = maxZOrder() + 1;
            normalizeZOrders();
        }
        if (!hasNext && m_selectedElementId == QLatin1String("nextText")) {
            m_selectedElementId.clear();
            emitSelectionSignals();
        }
        scheduleSave();
        emit activeLayoutChanged();
        emit layersChanged();
    }
}
void LayoutEditorViewModel::setNextTextBounds(const QRect& bounds) {
    if (!hasActiveLayout() || !m_activeLayout.hasNextText) return;
    const QRect clamped(bounds.x(), bounds.y(), qMax(20, bounds.width()), qMax(20, bounds.height()));
    if (m_activeLayout.nextTextBounds != clamped) {
        pushUndoState(QStringLiteral("bounds_nextText"));
        m_activeLayout.nextTextBounds = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedBoundsChanged();
    }
}
void LayoutEditorViewModel::setNextFontFamily(const QString& font) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextFontFamily != font) {
        pushUndoState();
        m_activeLayout.nextFontFamily = font;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedFontFamilyChanged();
    }
}
void LayoutEditorViewModel::setNextFontSize(int size) {
    if (!hasActiveLayout()) return;
    const int clamped = qMax(1, size);
    if (m_activeLayout.nextFontSize != clamped) {
        pushUndoState(QStringLiteral("fontSize_nextText"));
        m_activeLayout.nextFontSize = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextFontColor(const QColor& color) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextFontColor != color) {
        pushUndoState();
        m_activeLayout.nextFontColor = color;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextIsBold(bool bold) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextIsBold != bold) {
        pushUndoState();
        m_activeLayout.nextIsBold = bold;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextIsItalic(bool italic) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextIsItalic != italic) {
        pushUndoState();
        m_activeLayout.nextIsItalic = italic;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextAllCaps(bool caps) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextAllCaps != caps) {
        pushUndoState();
        m_activeLayout.nextAllCaps = caps;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextAlignment(int align) {
    if (!hasActiveLayout()) return;
    if (static_cast<int>(m_activeLayout.nextAlignment) != align) {
        pushUndoState();
        m_activeLayout.nextAlignment = static_cast<Qt::Alignment>(align);
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextShadowEnabled(bool enabled) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.nextShadowEnabled != enabled) {
        pushUndoState();
        m_activeLayout.nextShadowEnabled = enabled;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextShadowColor(const QColor& color) {
    if (!hasActiveLayout() || !color.isValid()) return;
    if (m_activeLayout.nextShadowColor != color) {
        pushUndoState(QStringLiteral("shadowColor_nextText"));
        m_activeLayout.nextShadowColor = color;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextShadowBlur(int blur) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(0, blur, 100);
    if (m_activeLayout.nextShadowBlur != clamped) {
        pushUndoState(QStringLiteral("shadowBlur_nextText"));
        m_activeLayout.nextShadowBlur = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextShadowOffsetX(int offsetX) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetX, 200);
    if (m_activeLayout.nextShadowOffsetX != clamped) {
        pushUndoState(QStringLiteral("shadowOffX_nextText"));
        m_activeLayout.nextShadowOffsetX = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}
void LayoutEditorViewModel::setNextShadowOffsetY(int offsetY) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetY, 200);
    if (m_activeLayout.nextShadowOffsetY != clamped) {
        pushUndoState(QStringLiteral("shadowOffY_nextText"));
        m_activeLayout.nextShadowOffsetY = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("nextText")) emit selectedStyleChanged();
    }
}

void LayoutEditorViewModel::setHasSlideImage(bool hasImg) {
    if (!hasActiveLayout()) return;
    if (m_activeLayout.hasSlideImage != hasImg) {
        pushUndoState();
        m_activeLayout.hasSlideImage = hasImg;
        if (hasImg) {
            m_activeLayout.slideImageLocked = false;
            if (m_activeLayout.slideImageBounds.isEmpty()) {
                m_activeLayout.slideImageBounds = QRect(0, 0, m_activeLayout.width, m_activeLayout.height);
            }
            // Place Slide Image behind text by default without colliding with z=0
            m_activeLayout.slideImageZOrder = minZOrder() - 1;
            normalizeZOrders();
        }
        if (!hasImg && m_selectedElementId == QLatin1String("slideImage")) {
            m_selectedElementId.clear();
            emitSelectionSignals();
        }
        scheduleSave();
        emit activeLayoutChanged();
        emit layersChanged();
    }
}
void LayoutEditorViewModel::setSlideImageBounds(const QRect& bounds) {
    if (!hasActiveLayout() || !m_activeLayout.hasSlideImage) return;
    const QRect clamped(bounds.x(), bounds.y(), qMax(20, bounds.width()), qMax(20, bounds.height()));
    if (m_activeLayout.slideImageBounds != clamped) {
        pushUndoState(QStringLiteral("bounds_slideImage"));
        m_activeLayout.slideImageBounds = clamped;
        scheduleSave();
        emit activeLayoutChanged();
        if (m_selectedElementId == QLatin1String("slideImage")) emit selectedBoundsChanged();
    }
}
void LayoutEditorViewModel::setSlideImageFitMode(const QString& mode) {
    if (!hasActiveLayout()) return;
    if ((mode == QLatin1String("fit") || mode == QLatin1String("fill") || mode == QLatin1String("stretch")) &&
        m_activeLayout.slideImageFitMode != mode) {
        pushUndoState();
        m_activeLayout.slideImageFitMode = mode;
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setSlideImageCornerRadius(int radius) {
    if (!hasActiveLayout()) return;
    const int clamped = qMax(0, radius);
    if (m_activeLayout.slideImageCornerRadius != clamped) {
        pushUndoState(QStringLiteral("imgRadius"));
        m_activeLayout.slideImageCornerRadius = clamped;
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setSlideImageBorderWidth(int width) {
    if (!hasActiveLayout()) return;
    const int clamped = qMax(0, width);
    if (m_activeLayout.slideImageBorderWidth != clamped) {
        pushUndoState(QStringLiteral("imgBorderW"));
        m_activeLayout.slideImageBorderWidth = clamped;
        scheduleSave();
        emit activeLayoutChanged();
    }
}
void LayoutEditorViewModel::setSlideImageBorderColor(const QColor& color) {
    if (!hasActiveLayout() || !color.isValid()) return;
    if (m_activeLayout.slideImageBorderColor != color) {
        pushUndoState();
        m_activeLayout.slideImageBorderColor = color;
        scheduleSave();
        emit activeLayoutChanged();
    }
}

// --- Timers ---

QJsonArray LayoutEditorViewModel::activeLayoutTimers() const {
    QJsonArray arr;
    if (hasActiveLayout()) {
        for (const auto& timer : m_activeLayout.timers) {
            arr.append(timer.toJson());
        }
    }
    return arr;
}

void LayoutEditorViewModel::addTimerToLayout(const QString& timerId) {
    const QString trimmedId = timerId.trimmed();
    if (!hasActiveLayout() || trimmedId.isEmpty()) return;

    for (const auto& t : m_activeLayout.timers) {
        if (t.timerId == trimmedId) return;
    }

    pushUndoState();
    SlideLayoutTimer timer;
    timer.timerId = trimmedId;
    timer.bounds = QRect(100, 100, 400, 150);
    timer.fontFamily = QStringLiteral("Bebas Neue");
    timer.fontSize = 72;
    timer.fontColor = QColor(Qt::white);
    timer.isBold = false;
    timer.isItalic = false;
    timer.alignment = Qt::AlignCenter;
    timer.zOrder = maxZOrder() + 1;
    timer.locked = false;

    m_activeLayout.timers.append(timer);
    normalizeZOrders();
    scheduleSave();
    emit timersChanged();
    emit layersChanged();
}

void LayoutEditorViewModel::removeTimerFromLayout(const QString& timerId) {
    if (!hasActiveLayout()) return;

    for (int i = 0; i < m_activeLayout.timers.size(); ++i) {
        if (m_activeLayout.timers[i].timerId == timerId) {
            pushUndoState();
            m_activeLayout.timers.removeAt(i);
            if (m_selectedElementId == QStringLiteral("timer_") + timerId) {
                m_selectedElementId.clear();
                emitSelectionSignals();
            }
            scheduleSave();
            emit timersChanged();
            emit layersChanged();
            return;
        }
    }
}

void LayoutEditorViewModel::updateTimerBounds(const QString& timerId, int x, int y, int w, int h) {
    if (!hasActiveLayout()) return;

    for (int i = 0; i < m_activeLayout.timers.size(); ++i) {
        if (m_activeLayout.timers[i].timerId == timerId) {
            const QRect newRect(x, y, qMax(20, w), qMax(20, h));
            if (m_activeLayout.timers[i].bounds == newRect) return;
            pushUndoState(QStringLiteral("bounds_timer_") + timerId);
            m_activeLayout.timers[i].bounds = newRect;
            scheduleSave();
            emit timersChanged();
            if (m_selectedElementId == QStringLiteral("timer_") + timerId) emit selectedBoundsChanged();
            return;
        }
    }
}

// --- Custom Elements ---

QJsonArray LayoutEditorViewModel::activeLayoutCustomElements() const {
    QJsonArray arr;
    if (hasActiveLayout()) {
        for (const auto& element : m_activeLayout.customElements) {
            arr.append(element.toJson());
        }
    }
    return arr;
}

void LayoutEditorViewModel::addCustomElementToLayout(const QString& elementId) {
    const QString trimmedId = elementId.trimmed();
    if (!hasActiveLayout() || trimmedId.isEmpty()) return;
    if (trimmedId == QLatin1String("mainText") ||
        trimmedId == QLatin1String("nextText") ||
        trimmedId == QLatin1String("slideImage") ||
        trimmedId.startsWith(QLatin1String("timer_"))) {
        return;
    }

    for (const auto& el : m_activeLayout.customElements) {
        if (el.elementId == trimmedId) return;
    }

    pushUndoState();
    SlideLayoutElement element;
    element.elementId = trimmedId;
    element.bounds = QRect(100, 100, 400, 150);
    element.fontFamily = QStringLiteral("Bebas Neue");
    element.fontSize = 72;
    element.fontColor = QColor(Qt::white);
    element.isBold = false;
    element.isItalic = false;
    element.allCaps = false;
    element.alignment = Qt::AlignCenter;
    element.zOrder = maxZOrder() + 1;
    element.locked = false;

    m_activeLayout.customElements.append(element);
    normalizeZOrders();
    scheduleSave();
    emit customElementsChanged();
    emit layersChanged();
}

void LayoutEditorViewModel::removeCustomElementFromLayout(const QString& elementId) {
    if (!hasActiveLayout()) return;

    for (int i = 0; i < m_activeLayout.customElements.size(); ++i) {
        if (m_activeLayout.customElements[i].elementId == elementId) {
            pushUndoState();
            m_activeLayout.customElements.removeAt(i);
            if (m_selectedElementId == elementId) {
                m_selectedElementId.clear();
                emitSelectionSignals();
            }
            scheduleSave();
            emit customElementsChanged();
            emit layersChanged();
            return;
        }
    }
}

void LayoutEditorViewModel::updateCustomElementBounds(const QString& elementId, int x, int y, int w, int h) {
    if (!hasActiveLayout()) return;

    for (int i = 0; i < m_activeLayout.customElements.size(); ++i) {
        if (m_activeLayout.customElements[i].elementId == elementId) {
            const QRect newRect(x, y, qMax(20, w), qMax(20, h));
            if (m_activeLayout.customElements[i].bounds == newRect) return;
            pushUndoState(QStringLiteral("bounds_") + elementId);
            m_activeLayout.customElements[i].bounds = newRect;
            scheduleSave();
            emit customElementsChanged();
            if (m_selectedElementId == elementId) emit selectedBoundsChanged();
            return;
        }
    }
}

// --- Layers, Z-Order, Locking, Nudge, Align & Sibling Bounds ---

int LayoutEditorViewModel::maxZOrder() const {
    bool any = false;
    int maxZ = 0;
    auto consider = [&](int z) {
        if (!any) { maxZ = z; any = true; }
        else { maxZ = qMax(maxZ, z); }
    };
    if (m_activeLayout.hasSlideImage) consider(m_activeLayout.slideImageZOrder);
    if (m_activeLayout.hasMainText) consider(m_activeLayout.mainTextZOrder);
    if (m_activeLayout.hasNextText) consider(m_activeLayout.nextTextZOrder);
    for (const auto& t : m_activeLayout.timers) consider(t.zOrder);
    for (const auto& e : m_activeLayout.customElements) consider(e.zOrder);
    return maxZ;
}

int LayoutEditorViewModel::minZOrder() const {
    bool any = false;
    int minZ = 0;
    auto consider = [&](int z) {
        if (!any) { minZ = z; any = true; }
        else { minZ = qMin(minZ, z); }
    };
    if (m_activeLayout.hasSlideImage) consider(m_activeLayout.slideImageZOrder);
    if (m_activeLayout.hasMainText) consider(m_activeLayout.mainTextZOrder);
    if (m_activeLayout.hasNextText) consider(m_activeLayout.nextTextZOrder);
    for (const auto& t : m_activeLayout.timers) consider(t.zOrder);
    for (const auto& e : m_activeLayout.customElements) consider(e.zOrder);
    return minZ;
}

bool LayoutEditorViewModel::elementExists(const QString& id) const {
    if (!hasActiveLayout() || id.isEmpty()) return false;
    return zOrderPtrForId(id) != nullptr;
}

int* LayoutEditorViewModel::zOrderPtrForId(const QString& id) {
    if (id == QLatin1String("mainText") && m_activeLayout.hasMainText) return &m_activeLayout.mainTextZOrder;
    if (id == QLatin1String("nextText") && m_activeLayout.hasNextText) return &m_activeLayout.nextTextZOrder;
    if (id == QLatin1String("slideImage") && m_activeLayout.hasSlideImage) return &m_activeLayout.slideImageZOrder;
    if (id.startsWith(QLatin1String("timer_"))) {
        const QString tid = id.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == tid) return &t.zOrder;
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == id) return &e.zOrder;
    }
    return nullptr;
}

const int* LayoutEditorViewModel::zOrderPtrForId(const QString& id) const {
    return const_cast<LayoutEditorViewModel*>(this)->zOrderPtrForId(id);
}

bool* LayoutEditorViewModel::lockedPtrForId(const QString& id) {
    if (id == QLatin1String("mainText") && m_activeLayout.hasMainText) return &m_activeLayout.mainTextLocked;
    if (id == QLatin1String("nextText") && m_activeLayout.hasNextText) return &m_activeLayout.nextTextLocked;
    if (id == QLatin1String("slideImage") && m_activeLayout.hasSlideImage) return &m_activeLayout.slideImageLocked;
    if (id.startsWith(QLatin1String("timer_"))) {
        const QString tid = id.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == tid) return &t.locked;
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == id) return &e.locked;
    }
    return nullptr;
}

const bool* LayoutEditorViewModel::lockedPtrForId(const QString& id) const {
    return const_cast<LayoutEditorViewModel*>(this)->lockedPtrForId(id);
}

QString LayoutEditorViewModel::displayNameForId(const QString& id) const {
    if (id == QLatin1String("mainText")) return QStringLiteral("Main Text");
    if (id == QLatin1String("nextText")) return QStringLiteral("Next Text");
    if (id == QLatin1String("slideImage")) return QStringLiteral("Slide Media");
    if (id.startsWith(QLatin1String("timer_"))) return QStringLiteral("Timer");
    const QString kind = id.section(QLatin1Char('_'), 0, 0);
    if (kind == QLatin1String("SlideCount")) return QStringLiteral("Slide Count");
    if (kind == QLatin1String("GroupSlideCount")) return QStringLiteral("Group Count");
    if (kind == QLatin1String("ComponentName")) return QStringLiteral("Component Name");
    if (kind == QLatin1String("NextComponentName")) return QStringLiteral("Next Component");
    if (kind == QLatin1String("SongName")) return QStringLiteral("Song Name");
    if (kind == QLatin1String("Minimap")) return QStringLiteral("Progress Minimap");
    if (kind == QLatin1String("ShowProgress")) return QStringLiteral("Show Progress");
    return kind.isEmpty() ? QStringLiteral("Element") : kind;
}

void LayoutEditorViewModel::normalizeZOrders() {
    struct Entry { QString id; int* ptr; int z; };
    QList<Entry> items;
    if (m_activeLayout.hasSlideImage) items.append({QStringLiteral("slideImage"), &m_activeLayout.slideImageZOrder, m_activeLayout.slideImageZOrder});
    if (m_activeLayout.hasMainText) items.append({QStringLiteral("mainText"), &m_activeLayout.mainTextZOrder, m_activeLayout.mainTextZOrder});
    if (m_activeLayout.hasNextText) items.append({QStringLiteral("nextText"), &m_activeLayout.nextTextZOrder, m_activeLayout.nextTextZOrder});
    for (auto& t : m_activeLayout.timers) items.append({QStringLiteral("timer_") + t.timerId, &t.zOrder, t.zOrder});
    for (auto& e : m_activeLayout.customElements) items.append({e.elementId, &e.zOrder, e.zOrder});

    std::stable_sort(items.begin(), items.end(), [](const Entry& a, const Entry& b) {
        return a.z < b.z;
    });
    for (int i = 0; i < items.size(); ++i) {
        *(items[i].ptr) = i;
    }
}

int LayoutEditorViewModel::layerCount() const {
    if (!hasActiveLayout()) return 0;
    int count = 0;
    if (m_activeLayout.hasSlideImage) ++count;
    if (m_activeLayout.hasMainText) ++count;
    if (m_activeLayout.hasNextText) ++count;
    count += static_cast<int>(m_activeLayout.timers.size());
    count += static_cast<int>(m_activeLayout.customElements.size());
    return count;
}

QVariantList LayoutEditorViewModel::layers() const {
    QVariantList result;
    if (!hasActiveLayout()) return result;

    struct LayerRow {
        QString id;
        QString name;
        QString type;
        QString color;
        int zOrder;
        bool locked;
    };
    QList<LayerRow> rows;
    rows.reserve(layerCount());

    if (m_activeLayout.hasSlideImage) {
        rows.append({QStringLiteral("slideImage"), QStringLiteral("Slide Media"), QStringLiteral("slideImage"), QStringLiteral("#22c55e"), m_activeLayout.slideImageZOrder, m_activeLayout.slideImageLocked});
    }
    if (m_activeLayout.hasMainText) {
        rows.append({QStringLiteral("mainText"), QStringLiteral("Main Text"), QStringLiteral("mainText"), QStringLiteral("#ff8c00"), m_activeLayout.mainTextZOrder, m_activeLayout.mainTextLocked});
    }
    if (m_activeLayout.hasNextText) {
        rows.append({QStringLiteral("nextText"), QStringLiteral("Next Text"), QStringLiteral("nextText"), QStringLiteral("#00bfff"), m_activeLayout.nextTextZOrder, m_activeLayout.nextTextLocked});
    }
    for (const auto& t : m_activeLayout.timers) {
        rows.append({QStringLiteral("timer_") + t.timerId, QStringLiteral("Timer"), QStringLiteral("timer"), QStringLiteral("#e879f9"), t.zOrder, t.locked});
    }
    for (const auto& e : m_activeLayout.customElements) {
        rows.append({e.elementId, displayNameForId(e.elementId), QStringLiteral("custom"), QStringLiteral("#a78bfa"), e.zOrder, e.locked});
    }

    // Sort ascending identically to normalizeZOrders(), then reverse so ties match 1:1
    // and front-most (highest zOrder) appears first in the Layers panel.
    std::stable_sort(rows.begin(), rows.end(), [](const LayerRow& a, const LayerRow& b) {
        return a.zOrder < b.zOrder;
    });
    std::reverse(rows.begin(), rows.end());

    result.reserve(rows.size());
    for (const auto& r : rows) {
        QVariantMap m;
        m[QStringLiteral("id")] = r.id;
        m[QStringLiteral("name")] = r.name;
        m[QStringLiteral("type")] = r.type;
        m[QStringLiteral("color")] = r.color;
        m[QStringLiteral("zOrder")] = r.zOrder;
        m[QStringLiteral("locked")] = r.locked;
        result.append(m);
    }
    return result;
}

void LayoutEditorViewModel::removeElement(const QString& id) {
    if (!hasActiveLayout() || id.isEmpty()) return;
    if (const bool* locked = lockedPtrForId(id); locked && *locked) return;
    if (id == QLatin1String("mainText")) { setHasMainText(false); return; }
    if (id == QLatin1String("nextText")) { setHasNextText(false); return; }
    if (id == QLatin1String("slideImage")) { setHasSlideImage(false); return; }
    if (id.startsWith(QLatin1String("timer_"))) { removeTimerFromLayout(id.mid(6)); return; }
    removeCustomElementFromLayout(id);
}

void LayoutEditorViewModel::setElementLocked(const QString& id, bool locked) {
    if (!hasActiveLayout()) return;
    bool* ptr = lockedPtrForId(id);
    if (!ptr || *ptr == locked) return;
    pushUndoState();
    *ptr = locked;
    scheduleSave();
    emit layersChanged();
    if (id.startsWith(QLatin1String("timer_"))) emit timersChanged();
    else if (id != QLatin1String("mainText") && id != QLatin1String("nextText") && id != QLatin1String("slideImage")) emit customElementsChanged();
    if (m_selectedElementId == id) emit selectedMetaChanged();
}

void LayoutEditorViewModel::applyLayerReorder(const QString& id, int mode) {
    if (!hasActiveLayout() || id.isEmpty()) return;

    struct LayerRef {
        QString id;
        int* ptr;
        int z;
        bool isTimer;
        bool isCustom;
    };
    QList<LayerRef> ordered;
    if (m_activeLayout.hasSlideImage) ordered.append({QStringLiteral("slideImage"), &m_activeLayout.slideImageZOrder, m_activeLayout.slideImageZOrder, false, false});
    if (m_activeLayout.hasMainText) ordered.append({QStringLiteral("mainText"), &m_activeLayout.mainTextZOrder, m_activeLayout.mainTextZOrder, false, false});
    if (m_activeLayout.hasNextText) ordered.append({QStringLiteral("nextText"), &m_activeLayout.nextTextZOrder, m_activeLayout.nextTextZOrder, false, false});
    for (auto& t : m_activeLayout.timers) ordered.append({QStringLiteral("timer_") + t.timerId, &t.zOrder, t.zOrder, true, false});
    for (auto& e : m_activeLayout.customElements) ordered.append({e.elementId, &e.zOrder, e.zOrder, false, true});

    std::stable_sort(ordered.begin(), ordered.end(), [](const LayerRef& a, const LayerRef& b) {
        return a.z < b.z;
    });

    int pos = -1;
    for (int i = 0; i < ordered.size(); ++i) {
        if (ordered[i].id == id) {
            pos = i;
            break;
        }
    }
    const int n = static_cast<int>(ordered.size());
    if (pos < 0 || n <= 1) return;

    // Validate before pushing undo state so boundary no-ops never wipe m_redoStack
    if ((mode == 1 || mode == 2) && pos >= n - 1) return;
    if ((mode == -1 || mode == -2) && pos <= 0) return;

    pushUndoState();

    if (mode == 1) {
        std::swap(ordered[pos], ordered[pos + 1]);
    } else if (mode == -1) {
        std::swap(ordered[pos], ordered[pos - 1]);
    } else if (mode == 2) {
        LayerRef moved = ordered.takeAt(pos);
        ordered.append(moved);
    } else if (mode == -2) {
        LayerRef moved = ordered.takeAt(pos);
        ordered.prepend(moved);
    }

    bool timersModified = false;
    bool customModified = false;
    for (int i = 0; i < ordered.size(); ++i) {
        if (*(ordered[i].ptr) != i) {
            *(ordered[i].ptr) = i;
            if (ordered[i].isTimer) timersModified = true;
            if (ordered[i].isCustom) customModified = true;
        }
    }

    scheduleSave();
    emit layersChanged();
    if (timersModified) emit timersChanged();
    if (customModified) emit customElementsChanged();
    emit selectedMetaChanged();
}

void LayoutEditorViewModel::moveLayerUp(const QString& id) { applyLayerReorder(id, 1); }
void LayoutEditorViewModel::moveLayerDown(const QString& id) { applyLayerReorder(id, -1); }
void LayoutEditorViewModel::bringToFront(const QString& id) { applyLayerReorder(id, 2); }
void LayoutEditorViewModel::sendToBack(const QString& id) { applyLayerReorder(id, -2); }

void LayoutEditorViewModel::nudgeSelected(int dx, int dy) {
    if (!hasActiveLayout() || m_selectedElementId.isEmpty() || selectedLocked()) return;
    QRect b = selectedBounds();
    if (b.isNull()) return;
    b.translate(dx, dy);
    setSelectedBoundsInternal(b, true);
}

void LayoutEditorViewModel::alignSelected(int hAlign, int vAlign) {
    if (!hasActiveLayout() || m_selectedElementId.isEmpty() || selectedLocked()) return;
    QRect b = selectedBounds();
    if (b.isNull()) return;
    const int cw = m_activeLayout.width;
    const int ch = m_activeLayout.height;
    int nx = b.x();
    int ny = b.y();
    if (hAlign == -1) nx = 0;
    else if (hAlign == 0) nx = (cw - b.width()) / 2;
    else if (hAlign == 1) nx = cw - b.width();

    if (vAlign == -1) ny = 0;
    else if (vAlign == 0) ny = (ch - b.height()) / 2;
    else if (vAlign == 1) ny = ch - b.height();

    setSelectedBoundsInternal(QRect(nx, ny, b.width(), b.height()), false);
}

void LayoutEditorViewModel::fitSelectedToCanvas() {
    if (!hasActiveLayout() || m_selectedElementId.isEmpty() || selectedLocked()) return;
    setSelectedBoundsInternal(QRect(0, 0, m_activeLayout.width, m_activeLayout.height), false);
}

QVariantList LayoutEditorViewModel::siblingBounds(const QString& excludeId) const {
    QVariantList list;
    if (!hasActiveLayout()) return list;
    auto addRect = [&](const QString& id, const QRect& r) {
        if (id == excludeId) return;
        QVariantMap m;
        m[QStringLiteral("x")] = r.x();
        m[QStringLiteral("y")] = r.y();
        m[QStringLiteral("width")] = r.width();
        m[QStringLiteral("height")] = r.height();
        list.append(m);
    };
    if (m_activeLayout.hasMainText) addRect(QStringLiteral("mainText"), m_activeLayout.textBounds);
    if (m_activeLayout.hasNextText) addRect(QStringLiteral("nextText"), m_activeLayout.nextTextBounds);
    if (m_activeLayout.hasSlideImage) addRect(QStringLiteral("slideImage"), m_activeLayout.slideImageBounds);
    for (const auto& t : m_activeLayout.timers) addRect(QStringLiteral("timer_") + t.timerId, t.bounds);
    for (const auto& e : m_activeLayout.customElements) addRect(e.elementId, e.bounds);
    return list;
}

// --- Selected Element Proxies ---

QString LayoutEditorViewModel::selectedElementType() const {
    if (!elementExists(m_selectedElementId)) return QStringLiteral("none");
    if (m_selectedElementId == QLatin1String("mainText")) return QStringLiteral("mainText");
    if (m_selectedElementId == QLatin1String("nextText")) return QStringLiteral("nextText");
    if (m_selectedElementId == QLatin1String("slideImage")) return QStringLiteral("slideImage");
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) return QStringLiteral("timer");
    return QStringLiteral("custom");
}

QString LayoutEditorViewModel::selectedElementName() const {
    return elementExists(m_selectedElementId) ? displayNameForId(m_selectedElementId) : QStringLiteral("Canvas");
}

bool LayoutEditorViewModel::selectedLocked() const {
    const bool* p = lockedPtrForId(m_selectedElementId);
    return p ? *p : false;
}

void LayoutEditorViewModel::setSelectedLocked(bool locked) {
    setElementLocked(m_selectedElementId, locked);
}

int LayoutEditorViewModel::selectedZOrder() const {
    const int* p = zOrderPtrForId(m_selectedElementId);
    return p ? *p : 0;
}

QRect LayoutEditorViewModel::selectedBounds() const {
    if (!hasActiveLayout()) return {};
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return textBounds();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextTextBounds();
    if (m_selectedElementId == QLatin1String("slideImage") && m_activeLayout.hasSlideImage) return slideImageBounds();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.bounds;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.bounds;
    }
    return {};
}

void LayoutEditorViewModel::setSelectedBoundsInternal(const QRect& val, bool coalesce) {
    if (!hasActiveLayout() || m_selectedElementId.isEmpty()) return;
    if (!coalesce) {
        m_lastCoalesceKey.clear();
    }
    if (m_selectedElementId == QLatin1String("mainText")) { setTextBounds(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextTextBounds(val); }
    else if (m_selectedElementId == QLatin1String("slideImage")) { setSlideImageBounds(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        updateTimerBounds(m_selectedElementId.mid(6), val.x(), val.y(), val.width(), val.height());
    } else {
        updateCustomElementBounds(m_selectedElementId, val.x(), val.y(), val.width(), val.height());
    }
    if (!coalesce) {
        m_lastCoalesceKey.clear();
    }
}

void LayoutEditorViewModel::setSelectedBounds(const QRect& val) {
    setSelectedBoundsInternal(val, true);
}

QString LayoutEditorViewModel::selectedFontFamily() const {
    if (!hasActiveLayout()) return {};
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return fontFamily();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextFontFamily();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.fontFamily;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.fontFamily;
    }
    return {};
}

void LayoutEditorViewModel::setSelectedFontFamily(const QString& val) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setFontFamily(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextFontFamily(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.fontFamily != val) {
            pushUndoState(); t.fontFamily = val; scheduleSave(); emit timersChanged(); emit selectedFontFamilyChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.fontFamily != val) {
            pushUndoState(); e.fontFamily = val; scheduleSave(); emit customElementsChanged(); emit selectedFontFamilyChanged(); break;
        }
    }
}

int LayoutEditorViewModel::selectedFontSize() const {
    if (!hasActiveLayout()) return 0;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return fontSize();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextFontSize();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.fontSize;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.fontSize;
    }
    return 0;
}

void LayoutEditorViewModel::setSelectedFontSize(int val) {
    if (!hasActiveLayout()) return;
    const int clamped = qMax(1, val);
    if (m_selectedElementId == QLatin1String("mainText")) { setFontSize(clamped); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextFontSize(clamped); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.fontSize != clamped) {
            pushUndoState(QStringLiteral("fontSize_timer_") + id); t.fontSize = clamped; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.fontSize != clamped) {
            pushUndoState(QStringLiteral("fontSize_") + e.elementId); e.fontSize = clamped; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

QColor LayoutEditorViewModel::selectedFontColor() const {
    if (!hasActiveLayout()) return Qt::white;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return fontColor();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextFontColor();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.fontColor;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.fontColor;
    }
    return Qt::white;
}

void LayoutEditorViewModel::setSelectedFontColor(const QColor& val) {
    if (!hasActiveLayout() || !val.isValid()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setFontColor(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextFontColor(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.fontColor != val) {
            pushUndoState(); t.fontColor = val; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.fontColor != val) {
            pushUndoState(); e.fontColor = val; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

bool LayoutEditorViewModel::selectedIsBold() const {
    if (!hasActiveLayout()) return false;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return isBold();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextIsBold();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.isBold;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.isBold;
    }
    return false;
}

void LayoutEditorViewModel::setSelectedIsBold(bool val) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setIsBold(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextIsBold(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.isBold != val) {
            pushUndoState(); t.isBold = val; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.isBold != val) {
            pushUndoState(); e.isBold = val; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

bool LayoutEditorViewModel::selectedIsItalic() const {
    if (!hasActiveLayout()) return false;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return isItalic();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextIsItalic();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.isItalic;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.isItalic;
    }
    return false;
}

void LayoutEditorViewModel::setSelectedIsItalic(bool val) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setIsItalic(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextIsItalic(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.isItalic != val) {
            pushUndoState(); t.isItalic = val; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.isItalic != val) {
            pushUndoState(); e.isItalic = val; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

bool LayoutEditorViewModel::selectedAllCaps() const {
    if (!hasActiveLayout()) return false;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return allCaps();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextAllCaps();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) return false;
    for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.allCaps;
    return false;
}

void LayoutEditorViewModel::setSelectedAllCaps(bool val) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setAllCaps(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextAllCaps(val); }
    else if (!m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.allCaps != val) {
            pushUndoState(); e.allCaps = val; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

int LayoutEditorViewModel::selectedAlignment() const {
    if (!hasActiveLayout()) return static_cast<int>(Qt::AlignCenter);
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return alignment();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextAlignment();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return static_cast<int>(t.alignment);
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return static_cast<int>(e.alignment);
    }
    return static_cast<int>(Qt::AlignCenter);
}

void LayoutEditorViewModel::setSelectedAlignment(int val) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setAlignment(val); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextAlignment(val); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && static_cast<int>(t.alignment) != val) {
            pushUndoState(); t.alignment = static_cast<Qt::Alignment>(val); scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && static_cast<int>(e.alignment) != val) {
            pushUndoState(); e.alignment = static_cast<Qt::Alignment>(val); scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

bool LayoutEditorViewModel::selectedShadowEnabled() const {
    if (!hasActiveLayout()) return false;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return shadowEnabled();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextShadowEnabled();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.shadowEnabled;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.shadowEnabled;
    }
    return false;
}

void LayoutEditorViewModel::setSelectedShadowEnabled(bool enabled) {
    if (!hasActiveLayout()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setShadowEnabled(enabled); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextShadowEnabled(enabled); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.shadowEnabled != enabled) {
            pushUndoState(); t.shadowEnabled = enabled; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.shadowEnabled != enabled) {
            pushUndoState(); e.shadowEnabled = enabled; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

QColor LayoutEditorViewModel::selectedShadowColor() const {
    if (!hasActiveLayout()) return QColor(0, 0, 0, 200);
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return shadowColor();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextShadowColor();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.shadowColor;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.shadowColor;
    }
    return QColor(0, 0, 0, 200);
}

void LayoutEditorViewModel::setSelectedShadowColor(const QColor& color) {
    if (!hasActiveLayout() || !color.isValid()) return;
    if (m_selectedElementId == QLatin1String("mainText")) { setShadowColor(color); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextShadowColor(color); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.shadowColor != color) {
            pushUndoState(QStringLiteral("shadowColor_timer_") + id); t.shadowColor = color; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.shadowColor != color) {
            pushUndoState(QStringLiteral("shadowColor_") + e.elementId); e.shadowColor = color; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

int LayoutEditorViewModel::selectedShadowBlur() const {
    if (!hasActiveLayout()) return 8;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return shadowBlur();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextShadowBlur();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.shadowBlur;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.shadowBlur;
    }
    return 8;
}

void LayoutEditorViewModel::setSelectedShadowBlur(int blur) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(0, blur, 100);
    if (m_selectedElementId == QLatin1String("mainText")) { setShadowBlur(clamped); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextShadowBlur(clamped); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.shadowBlur != clamped) {
            pushUndoState(QStringLiteral("shadowBlur_timer_") + id); t.shadowBlur = clamped; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.shadowBlur != clamped) {
            pushUndoState(QStringLiteral("shadowBlur_") + e.elementId); e.shadowBlur = clamped; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

int LayoutEditorViewModel::selectedShadowOffsetX() const {
    if (!hasActiveLayout()) return 3;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return shadowOffsetX();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextShadowOffsetX();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.shadowOffsetX;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.shadowOffsetX;
    }
    return 3;
}

void LayoutEditorViewModel::setSelectedShadowOffsetX(int offsetX) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetX, 200);
    if (m_selectedElementId == QLatin1String("mainText")) { setShadowOffsetX(clamped); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextShadowOffsetX(clamped); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.shadowOffsetX != clamped) {
            pushUndoState(QStringLiteral("shadowOffX_timer_") + id); t.shadowOffsetX = clamped; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.shadowOffsetX != clamped) {
            pushUndoState(QStringLiteral("shadowOffX_") + e.elementId); e.shadowOffsetX = clamped; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

int LayoutEditorViewModel::selectedShadowOffsetY() const {
    if (!hasActiveLayout()) return 3;
    if (m_selectedElementId == QLatin1String("mainText") && m_activeLayout.hasMainText) return shadowOffsetY();
    if (m_selectedElementId == QLatin1String("nextText") && m_activeLayout.hasNextText) return nextShadowOffsetY();
    if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (const auto& t : m_activeLayout.timers) if (t.timerId == id) return t.shadowOffsetY;
    } else {
        for (const auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId) return e.shadowOffsetY;
    }
    return 3;
}

void LayoutEditorViewModel::setSelectedShadowOffsetY(int offsetY) {
    if (!hasActiveLayout()) return;
    const int clamped = qBound(-200, offsetY, 200);
    if (m_selectedElementId == QLatin1String("mainText")) { setShadowOffsetY(clamped); }
    else if (m_selectedElementId == QLatin1String("nextText")) { setNextShadowOffsetY(clamped); }
    else if (m_selectedElementId.startsWith(QLatin1String("timer_"))) {
        const QString id = m_selectedElementId.mid(6);
        for (auto& t : m_activeLayout.timers) if (t.timerId == id && t.shadowOffsetY != clamped) {
            pushUndoState(QStringLiteral("shadowOffY_timer_") + id); t.shadowOffsetY = clamped; scheduleSave(); emit timersChanged(); emit selectedStyleChanged(); break;
        }
    } else {
        for (auto& e : m_activeLayout.customElements) if (e.elementId == m_selectedElementId && e.shadowOffsetY != clamped) {
            pushUndoState(QStringLiteral("shadowOffY_") + e.elementId); e.shadowOffsetY = clamped; scheduleSave(); emit customElementsChanged(); emit selectedStyleChanged(); break;
        }
    }
}

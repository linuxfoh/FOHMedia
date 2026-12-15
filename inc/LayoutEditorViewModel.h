#pragma once

#include <QtQml/qqmlregistration.h>
#include <QAbstractListModel>
#include <QColor>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QRect>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include "../inc/SlideLayout.h"

class LayoutEditorViewModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    // Active layout metadata
    Q_PROPERTY(QString layoutName READ layoutName NOTIFY layoutNameChanged)
    Q_PROPERTY(QString targetScreen READ targetScreen WRITE setTargetScreen NOTIFY targetScreenChanged)
    Q_PROPERTY(bool hasActiveLayout READ hasActiveLayout NOTIFY hasActiveLayoutChanged)

    // Selection & unified element proxies (split notify signals avoid font-list scans on pixel nudges)
    Q_PROPERTY(QString selectedElementId READ selectedElementId WRITE setSelectedElementId NOTIFY selectedElementIdChanged)
    Q_PROPERTY(QString selectedElementType READ selectedElementType NOTIFY selectedElementIdChanged)
    Q_PROPERTY(QString selectedElementName READ selectedElementName NOTIFY selectedElementIdChanged)
    Q_PROPERTY(bool selectedLocked READ selectedLocked WRITE setSelectedLocked NOTIFY selectedMetaChanged)
    Q_PROPERTY(int selectedZOrder READ selectedZOrder NOTIFY selectedMetaChanged)

    Q_PROPERTY(QRect selectedBounds READ selectedBounds WRITE setSelectedBounds NOTIFY selectedBoundsChanged)
    Q_PROPERTY(QString selectedFontFamily READ selectedFontFamily WRITE setSelectedFontFamily NOTIFY selectedFontFamilyChanged)
    Q_PROPERTY(int selectedFontSize READ selectedFontSize WRITE setSelectedFontSize NOTIFY selectedStyleChanged)
    Q_PROPERTY(QColor selectedFontColor READ selectedFontColor WRITE setSelectedFontColor NOTIFY selectedStyleChanged)
    Q_PROPERTY(bool selectedIsBold READ selectedIsBold WRITE setSelectedIsBold NOTIFY selectedStyleChanged)
    Q_PROPERTY(bool selectedIsItalic READ selectedIsItalic WRITE setSelectedIsItalic NOTIFY selectedStyleChanged)
    Q_PROPERTY(bool selectedAllCaps READ selectedAllCaps WRITE setSelectedAllCaps NOTIFY selectedStyleChanged)
    Q_PROPERTY(int selectedAlignment READ selectedAlignment WRITE setSelectedAlignment NOTIFY selectedStyleChanged)

    // Canvas properties
    Q_PROPERTY(int canvasWidth READ canvasWidth WRITE setCanvasWidth NOTIFY activeLayoutChanged)
    Q_PROPERTY(int canvasHeight READ canvasHeight WRITE setCanvasHeight NOTIFY activeLayoutChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY activeLayoutChanged)
    Q_PROPERTY(QString backgroundImage READ backgroundImage WRITE setBackgroundImage NOTIFY activeLayoutChanged)
    Q_PROPERTY(QString mediaDir READ mediaDir CONSTANT)

    // Main text properties
    Q_PROPERTY(bool hasMainText READ hasMainText WRITE setHasMainText NOTIFY activeLayoutChanged)
    Q_PROPERTY(QRect textBounds READ textBounds WRITE setTextBounds NOTIFY activeLayoutChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY activeLayoutChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY activeLayoutChanged)
    Q_PROPERTY(QColor fontColor READ fontColor WRITE setFontColor NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool isBold READ isBold WRITE setIsBold NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool isItalic READ isItalic WRITE setIsItalic NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool allCaps READ allCaps WRITE setAllCaps NOTIFY activeLayoutChanged)
    Q_PROPERTY(int alignment READ alignment WRITE setAlignment NOTIFY activeLayoutChanged)
    Q_PROPERTY(int mainTextZOrder READ mainTextZOrder NOTIFY layersChanged)
    Q_PROPERTY(bool mainTextLocked READ mainTextLocked NOTIFY layersChanged)

    // Next text properties
    Q_PROPERTY(bool hasNextText READ hasNextText WRITE setHasNextText NOTIFY activeLayoutChanged)
    Q_PROPERTY(QRect nextTextBounds READ nextTextBounds WRITE setNextTextBounds NOTIFY activeLayoutChanged)
    Q_PROPERTY(QString nextFontFamily READ nextFontFamily WRITE setNextFontFamily NOTIFY activeLayoutChanged)
    Q_PROPERTY(int nextFontSize READ nextFontSize WRITE setNextFontSize NOTIFY activeLayoutChanged)
    Q_PROPERTY(QColor nextFontColor READ nextFontColor WRITE setNextFontColor NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool nextIsBold READ nextIsBold WRITE setNextIsBold NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool nextIsItalic READ nextIsItalic WRITE setNextIsItalic NOTIFY activeLayoutChanged)
    Q_PROPERTY(bool nextAllCaps READ nextAllCaps WRITE setNextAllCaps NOTIFY activeLayoutChanged)
    Q_PROPERTY(int nextAlignment READ nextAlignment WRITE setNextAlignment NOTIFY activeLayoutChanged)
    Q_PROPERTY(int nextTextZOrder READ nextTextZOrder NOTIFY layersChanged)
    Q_PROPERTY(bool nextTextLocked READ nextTextLocked NOTIFY layersChanged)

    // Slide Image bounding box properties
    Q_PROPERTY(bool hasSlideImage READ hasSlideImage WRITE setHasSlideImage NOTIFY activeLayoutChanged)
    Q_PROPERTY(QRect slideImageBounds READ slideImageBounds WRITE setSlideImageBounds NOTIFY activeLayoutChanged)
    Q_PROPERTY(QString slideImageFitMode READ slideImageFitMode WRITE setSlideImageFitMode NOTIFY activeLayoutChanged)
    Q_PROPERTY(int slideImageCornerRadius READ slideImageCornerRadius WRITE setSlideImageCornerRadius NOTIFY activeLayoutChanged)
    Q_PROPERTY(int slideImageBorderWidth READ slideImageBorderWidth WRITE setSlideImageBorderWidth NOTIFY activeLayoutChanged)
    Q_PROPERTY(QColor slideImageBorderColor READ slideImageBorderColor WRITE setSlideImageBorderColor NOTIFY activeLayoutChanged)
    Q_PROPERTY(int slideImageZOrder READ slideImageZOrder NOTIFY layersChanged)
    Q_PROPERTY(bool slideImageLocked READ slideImageLocked NOTIFY layersChanged)

    // Collections & Layers (granular notify signals avoid Repeater teardown on unrelated edits)
    Q_PROPERTY(QJsonArray activeLayoutTimers READ activeLayoutTimers NOTIFY timersChanged)
    Q_PROPERTY(QJsonArray activeLayoutCustomElements READ activeLayoutCustomElements NOTIFY customElementsChanged)
    Q_PROPERTY(QVariantList layers READ layers NOTIFY layersChanged)
    Q_PROPERTY(int layerCount READ layerCount NOTIFY layersChanged)

    // Undo / Redo
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoRedoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoRedoChanged)

public:
    enum LayoutRoles {
        NameRole = Qt::UserRole + 1,
        IsActiveRole,
        TargetScreenRole
    };

    explicit LayoutEditorViewModel(QObject* parent = nullptr);
    ~LayoutEditorViewModel() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void loadLayouts();
    Q_INVOKABLE void refreshLayouts();
    Q_INVOKABLE void setActiveLayoutIndex(int index);
    Q_INVOKABLE void saveActiveLayout();
    Q_INVOKABLE void flushPendingSave();
    Q_INVOKABLE void createNewLayout(const QString& name, const QString& targetScreen);
    Q_INVOKABLE void removeActiveLayout();
    Q_INVOKABLE void cloneActiveLayout(const QString& newName);
    Q_INVOKABLE void renameActiveLayout(const QString& newName);
    Q_INVOKABLE void selectBackgroundImage(const QString& fileUrl);
    Q_INVOKABLE void setCanvasSize(int width, int height);

    // Timer Actions
    Q_INVOKABLE void addTimerToLayout(const QString& timerId);
    Q_INVOKABLE void removeTimerFromLayout(const QString& timerId);
    Q_INVOKABLE void updateTimerBounds(const QString& timerId, int x, int y, int w, int h);

    // Custom Element Actions
    Q_INVOKABLE void addCustomElementToLayout(const QString& elementId);
    Q_INVOKABLE void removeCustomElementFromLayout(const QString& elementId);
    Q_INVOKABLE void updateCustomElementBounds(const QString& elementId, int x, int y, int w, int h);

    // Unified Element, Layer, Z-Order, Transform & Undo/Redo Actions
    Q_INVOKABLE void removeElement(const QString& id);
    Q_INVOKABLE void setElementLocked(const QString& id, bool locked);
    Q_INVOKABLE void moveLayerUp(const QString& id);
    Q_INVOKABLE void moveLayerDown(const QString& id);
    Q_INVOKABLE void bringToFront(const QString& id);
    Q_INVOKABLE void sendToBack(const QString& id);
    Q_INVOKABLE void nudgeSelected(int dx, int dy);
    Q_INVOKABLE void alignSelected(int hAlign, int vAlign); // -1, 0, 1, or 999 for unchanged
    Q_INVOKABLE void fitSelectedToCanvas();
    Q_INVOKABLE QVariantList siblingBounds(const QString& excludeId) const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Getters
    QString layoutName() const;
    QString targetScreen() const;
    QString selectedElementId() const { return m_selectedElementId; }
    QString selectedElementType() const;
    QString selectedElementName() const;
    bool selectedLocked() const;
    int selectedZOrder() const;

    QRect selectedBounds() const;
    QString selectedFontFamily() const;
    int selectedFontSize() const;
    QColor selectedFontColor() const;
    bool selectedIsBold() const;
    bool selectedIsItalic() const;
    bool selectedAllCaps() const;
    int selectedAlignment() const;
    int canvasWidth() const;
    int canvasHeight() const;
    QColor backgroundColor() const;
    QString backgroundImage() const;
    QString mediaDir() const;

    bool hasMainText() const;
    QRect textBounds() const;
    QString fontFamily() const;
    int fontSize() const;
    QColor fontColor() const;
    bool isBold() const;
    bool isItalic() const;
    bool allCaps() const;
    int alignment() const;
    int mainTextZOrder() const;
    bool mainTextLocked() const;

    bool hasNextText() const;
    QRect nextTextBounds() const;
    QString nextFontFamily() const;
    int nextFontSize() const;
    QColor nextFontColor() const;
    bool nextIsBold() const;
    bool nextIsItalic() const;
    bool nextAllCaps() const;
    int nextAlignment() const;
    int nextTextZOrder() const;
    bool nextTextLocked() const;

    bool hasSlideImage() const;
    QRect slideImageBounds() const;
    QString slideImageFitMode() const;
    int slideImageCornerRadius() const;
    int slideImageBorderWidth() const;
    QColor slideImageBorderColor() const;
    int slideImageZOrder() const;
    bool slideImageLocked() const;

    QJsonArray activeLayoutTimers() const;
    QJsonArray activeLayoutCustomElements() const;
    QVariantList layers() const;
    int layerCount() const;

    bool hasActiveLayout() const;
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }

    // Setters
    void setTargetScreen(const QString& targetScreen);
    void setSelectedElementId(const QString& id);
    void setSelectedLocked(bool locked);

    void setSelectedBounds(const QRect& bounds);
    void setSelectedFontFamily(const QString& font);
    void setSelectedFontSize(int size);
    void setSelectedFontColor(const QColor& color);
    void setSelectedIsBold(bool bold);
    void setSelectedIsItalic(bool italic);
    void setSelectedAllCaps(bool caps);
    void setSelectedAlignment(int align);
    void setCanvasWidth(int width);
    void setCanvasHeight(int height);
    void setBackgroundColor(const QColor& color);
    void setBackgroundImage(const QString& image);

    void setHasMainText(bool hasMain);
    void setTextBounds(const QRect& bounds);
    void setFontFamily(const QString& font);
    void setFontSize(int size);
    void setFontColor(const QColor& color);
    void setIsBold(bool bold);
    void setIsItalic(bool italic);
    void setAllCaps(bool caps);
    void setAlignment(int align);

    void setHasNextText(bool hasNext);
    void setNextTextBounds(const QRect& bounds);
    void setNextFontFamily(const QString& font);
    void setNextFontSize(int size);
    void setNextFontColor(const QColor& color);
    void setNextIsBold(bool bold);
    void setNextIsItalic(bool italic);
    void setNextAllCaps(bool caps);
    void setNextAlignment(int align);

    void setHasSlideImage(bool hasImg);
    void setSlideImageBounds(const QRect& bounds);
    void setSlideImageFitMode(const QString& mode);
    void setSlideImageCornerRadius(int radius);
    void setSlideImageBorderWidth(int width);
    void setSlideImageBorderColor(const QColor& color);

signals:
    void activeLayoutChanged();
    void hasActiveLayoutChanged();
    void layoutNameChanged();
    void targetScreenChanged();
    void layoutSaved(const QString& layoutName);
    void layoutsListChanged();
    void selectedElementIdChanged();
    void selectedBoundsChanged();
    void selectedFontFamilyChanged();
    void selectedStyleChanged();
    void selectedMetaChanged();
    void timersChanged();
    void customElementsChanged();
    void layersChanged();
    void undoRedoChanged();

private:
    bool loadLayoutFromFile(const QString& fileName);
    void scheduleSave();
    void pushUndoState(const QString& coalesceKey = QString());
    void clearUndoHistory();
    void normalizeZOrders();
    int maxZOrder() const;
    int minZOrder() const;
    bool elementExists(const QString& id) const;
    int* zOrderPtrForId(const QString& id);
    const int* zOrderPtrForId(const QString& id) const;
    bool* lockedPtrForId(const QString& id);
    const bool* lockedPtrForId(const QString& id) const;
    QString displayNameForId(const QString& id) const;
    void emitAllLayoutSignals();
    void emitSelectionSignals();
    void applyLayerReorder(const QString& id, int mode); // -1 down, +1 up, -2 back, +2 front
    void setSelectedBoundsInternal(const QRect& val, bool coalesce);

    QList<QString> m_layoutFiles; // filenames (*.fohl)
    QHash<QString, QString> m_layoutTargetScreens; // filename -> targetScreen cache for sidebar badges
    int m_activeIndex = -1;
    SlideLayout m_activeLayout;
    QString m_selectedElementId;

    QTimer* m_saveDebounceTimer = nullptr;
    bool m_dirty = false;

    QList<SlideLayout> m_undoStack;
    QList<SlideLayout> m_redoStack;
    QString m_lastCoalesceKey;
    QElapsedTimer m_lastEditTimer;
};

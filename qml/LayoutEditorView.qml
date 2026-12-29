import QtQuick
import QtQuick.Window
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root
    focus: true

    // Prevent Main.qml live presentation shortcuts from hijacking canvas Space-pan & Arrow-nudge
    readonly property bool capturesNavigationKeys: true
    readonly property bool hasOpenDialog:
        newLayoutDialog.visible ||
        cloneLayoutDialog.visible ||
        deleteLayoutDialog.visible ||
        bgImageDialog.visible ||
        bgColorDialog.visible ||
        mainFontColorDialog.visible ||
        shadowColorDialog.visible ||
        slideImageBorderColorDialog.visible

    // Single source of truth for element selection (eliminates dual mutual Binding cycles)
    readonly property string selectedItemId: AppContext.layoutEditorModel.selectedElementId
    function selectElement(id) {
        AppContext.layoutEditorModel.selectedElementId = id
    }
    property string layoutSearchText: ""

    // Studio canvas view state
    property bool fitToView: true
    property real manualZoom: 1.0
    property real panX: 0
    property real panY: 0
    property bool spacePressed: false
    property bool showGrid: false
    property bool snapToGrid: false
    property bool smartSnap: true
    property bool showSafeAreas: false
    property int gridSize: 40

    // Active smart snap guides (in canvas coordinates)
    property var activeVGuides: []
    property var activeHGuides: []

    Connections {
        target: root.Window.window
        function onActiveChanged() {
            if (root.Window.window && !root.Window.window.active) {
                root.spacePressed = false
            }
        }
    }

    property bool _completedInit: false

    Component.onCompleted: {
        AppContext.layoutEditorModel.refreshLayouts()
        _completedInit = true
    }
    Component.onDestruction: {
        root.spacePressed = false
        AppContext.layoutEditorModel.flushPendingSave()
    }
    onVisibleChanged: {
        if (!_completedInit) return
        if (visible) {
            AppContext.layoutEditorModel.refreshLayouts()
        } else {
            root.spacePressed = false
            AppContext.layoutEditorModel.flushPendingSave()
        }
    }

    function resetViewToFit() {
        root.fitToView = true
        root.panX = 0
        root.panY = 0
    }

    function setZoomLevel(z) {
        root.fitToView = false
        root.manualZoom = Math.max(0.15, Math.min(3.0, z))
    }

    function getSiblingBounds(excludeId) {
        return AppContext.layoutEditorModel.siblingBounds(excludeId)
    }

    function colorHexLabel(c) {
        return c ? c.toString().toUpperCase() : "#FFFFFF"
    }

    // Keyboard shortcuts when canvas/editor has focus (not typing in a TextField/SpinBox)
    function isTextInputFocused() {
        let item = Window.activeFocusItem
        if (!item) return false
        return item.hasOwnProperty("cursorPosition") || item.hasOwnProperty("selectedText")
    }

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Space && !event.isAutoRepeat && !isTextInputFocused()) {
            root.spacePressed = true
            event.accepted = true
            return
        }
        if (isTextInputFocused()) return

        let cmd = (event.modifiers & Qt.ControlModifier) || (event.modifiers & Qt.MetaModifier)
        if (cmd && event.key === Qt.Key_Z) {
            if (event.modifiers & Qt.ShiftModifier) {
                AppContext.layoutEditorModel.redo()
            } else {
                AppContext.layoutEditorModel.undo()
            }
            event.accepted = true
            return
        }
        if (cmd && event.key === Qt.Key_0) {
            root.resetViewToFit()
            event.accepted = true
            return
        }
        if (cmd && (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal)) {
            root.setZoomLevel(canvasContainer.effectiveScale * 1.15)
            event.accepted = true
            return
        }
        if (cmd && event.key === Qt.Key_Minus) {
            root.setZoomLevel(canvasContainer.effectiveScale / 1.15)
            event.accepted = true
            return
        }

        if (!AppContext.layoutEditorModel.hasActiveLayout || root.selectedItemId === "") return

        let step = (event.modifiers & Qt.ShiftModifier) ? 10 : 1
        if (event.key === Qt.Key_Left) {
            AppContext.layoutEditorModel.nudgeSelected(-step, 0); event.accepted = true
        } else if (event.key === Qt.Key_Right) {
            AppContext.layoutEditorModel.nudgeSelected(step, 0); event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            AppContext.layoutEditorModel.nudgeSelected(0, -step); event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            AppContext.layoutEditorModel.nudgeSelected(0, step); event.accepted = true
        } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
            if (!AppContext.layoutEditorModel.selectedLocked) {
                AppContext.layoutEditorModel.removeElement(root.selectedItemId)
            }
            event.accepted = true
        } else if (event.key === Qt.Key_Escape) {
            root.selectElement("")
            event.accepted = true
        }
    }

    Keys.onReleased: function(event) {
        if (event.key === Qt.Key_Space && !event.isAutoRepeat) {
            root.spacePressed = false
        }
    }

    // Reusable compact pill button for toolbar
    component StudioToolBtn : AbstractButton {
        id: btn
        property bool active: false
        property color accentColor: palette.highlight
        property string tip: ""
        implicitHeight: 28
        implicitWidth: Math.max(28, btnLbl.implicitWidth + 16)
        padding: 0
        focusPolicy: Qt.NoFocus

        background: Rectangle {
            radius: 5
            color: btn.active
                   ? Qt.rgba(btn.accentColor.r, btn.accentColor.g, btn.accentColor.b, 0.22)
                   : (btn.down ? "#35353d" : (btn.hovered ? "#2c2c33" : "#222227"))
            border.color: btn.active ? btn.accentColor : "#32323a"
            border.width: 1
        }
        contentItem: Label {
            id: btnLbl
            text: btn.text
            color: btn.enabled ? (btn.active ? "#ffffff" : "#d8d8e0") : "#5a5a64"
            font.pixelSize: 12
            font.bold: btn.active
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        FohToolTip {
            visible: btn.hovered && btn.tip !== ""
            text: btn.tip
        }
    }

    // Reusable color swatch chip button
    component ColorSwatchButton : AbstractButton {
        id: swBtn
        property color swatchColor: "#ffffff"
        property string labelText: ""
        implicitHeight: 30
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus

        background: Rectangle {
            radius: 5
            color: swBtn.hovered ? "#303038" : "#26262c"
            border.color: "#3a3a44"
            border.width: 1
        }
        contentItem: RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8
            Rectangle {
                width: 16
                height: 16
                radius: 3
                color: swBtn.swatchColor
                border.color: "#60606c"
                border.width: 1
            }
            Label {
                text: swBtn.labelText !== "" ? swBtn.labelText : root.colorHexLabel(swBtn.swatchColor)
                color: "#e2e2ea"
                font.pixelSize: 11
                font.family: AppContext.fixedFontFamily
                Layout.fillWidth: true
            }
            Label {
                text: "Edit"
                color: "#8b8b98"
                font.pixelSize: 11
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ─── TOP STUDIO TOOLBAR ─────────────────────────────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            color: "#1a1a1e"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 8

                // Active Layout Title & Canvas Resolution Pill
                RowLayout {
                    spacing: 6
                    visible: AppContext.layoutEditorModel.hasActiveLayout
                    Label {
                        text: AppContext.layoutEditorModel.layoutName
                        font.pixelSize: 13
                        font.bold: true
                        color: "#f4f4f6"
                    }
                    Rectangle {
                        radius: 4
                        color: "#22232b"
                        border.color: "#343644"
                        border.width: 1
                        implicitWidth: resPillLbl.implicitWidth + 12
                        implicitHeight: 20
                        Label {
                            id: resPillLbl
                            anchors.centerIn: parent
                            text: AppContext.layoutEditorModel.canvasWidth + "\u00D7" + AppContext.layoutEditorModel.canvasHeight
                            font.pixelSize: 10
                            font.bold: true
                            color: "#a8acb8"
                        }
                    }
                }

                Label {
                    visible: !AppContext.layoutEditorModel.hasActiveLayout
                    text: "Layout Studio"
                    font.pixelSize: 13
                    font.bold: true
                    color: "#9a9aa6"
                }

                Rectangle { width: 1; height: 22; color: "#2f2f38"; visible: AppContext.layoutEditorModel.hasActiveLayout }

                // Insert Element Palette
                RowLayout {
                    spacing: 4
                    visible: AppContext.layoutEditorModel.hasActiveLayout

                    StudioToolBtn {
                        text: "+ Main Text"
                        active: AppContext.layoutEditorModel.hasMainText
                        accentColor: "#ff8c00"
                        tip: AppContext.layoutEditorModel.hasMainText ? "Select Main Text (toggle off in Inspector/Layers)" : "Add Main Text Box"
                        onClicked: {
                            if (!AppContext.layoutEditorModel.hasMainText) {
                                AppContext.layoutEditorModel.hasMainText = true
                            }
                            root.selectElement("mainText")
                            root.forceActiveFocus()
                        }
                    }

                    StudioToolBtn {
                        text: "+ Next Text"
                        active: AppContext.layoutEditorModel.hasNextText
                        accentColor: "#00bfff"
                        tip: AppContext.layoutEditorModel.hasNextText ? "Select Next Text Box" : "Add Next Text Box"
                        onClicked: {
                            if (!AppContext.layoutEditorModel.hasNextText) {
                                AppContext.layoutEditorModel.hasNextText = true
                            }
                            root.selectElement("nextText")
                            root.forceActiveFocus()
                        }
                    }

                    StudioToolBtn {
                        text: "+ Slide Media"
                        active: AppContext.layoutEditorModel.hasSlideImage
                        accentColor: "#22c55e"
                        tip: AppContext.layoutEditorModel.hasSlideImage ? "Select Slide Media Bounding Box" : "Add Slide Media Bounding Box"
                        onClicked: {
                            if (!AppContext.layoutEditorModel.hasSlideImage) {
                                AppContext.layoutEditorModel.hasSlideImage = true
                            }
                            root.selectElement("slideImage")
                            root.forceActiveFocus()
                        }
                    }

                    StudioToolBtn {
                        id: addTimerBtn
                        text: "+ Timer \u25BE"
                        accentColor: "#e879f9"
                        tip: "Add a Timer or Clock element"
                        onClicked: timerInsertMenu.popup(addTimerBtn, 0, addTimerBtn.height + 2)
                    }

                    StudioToolBtn {
                        id: addDataBtn
                        text: "+ Data \u25BE"
                        accentColor: "#a78bfa"
                        tip: "Add Slide Count, Component Name, Minimap, or Show Progress"
                        onClicked: dataInsertMenu.popup(addDataBtn, 0, addDataBtn.height + 2)
                    }
                }

                Item { Layout.fillWidth: true }

                // Undo / Redo
                RowLayout {
                    spacing: 4
                    visible: AppContext.layoutEditorModel.hasActiveLayout
                    StudioToolBtn {
                        text: "\u21B6"
                        enabled: AppContext.layoutEditorModel.canUndo
                        tip: "Undo (" + AppContext.formatShortcut("Ctrl+Z") + ")"
                        onClicked: AppContext.layoutEditorModel.undo()
                    }
                    StudioToolBtn {
                        text: "\u21B7"
                        enabled: AppContext.layoutEditorModel.canRedo
                        tip: "Redo (" + AppContext.formatShortcut("Ctrl+Shift+Z") + ")"
                        onClicked: AppContext.layoutEditorModel.redo()
                    }
                }

                Rectangle { width: 1; height: 22; color: "#2f2f38"; visible: AppContext.layoutEditorModel.hasActiveLayout }

                // View Guides Toggles
                RowLayout {
                    spacing: 4
                    visible: AppContext.layoutEditorModel.hasActiveLayout
                    StudioToolBtn {
                        text: "Grid"
                        active: root.showGrid
                        tip: "Toggle Grid Overlay"
                        onClicked: root.showGrid = !root.showGrid
                    }
                    StudioToolBtn {
                        text: "Snap"
                        active: root.smartSnap
                        tip: "Toggle Smart Alignment Guides & Snapping"
                        onClicked: root.smartSnap = !root.smartSnap
                    }
                    StudioToolBtn {
                        text: "Safe"
                        active: root.showSafeAreas
                        tip: "Toggle Broadcast Action (90%) & Title (80%) Safe Guides"
                        onClicked: root.showSafeAreas = !root.showSafeAreas
                    }
                }

                Rectangle { width: 1; height: 22; color: "#2f2f38"; visible: AppContext.layoutEditorModel.hasActiveLayout }

                // Zoom Controls
                RowLayout {
                    spacing: 3
                    visible: AppContext.layoutEditorModel.hasActiveLayout
                    StudioToolBtn {
                        text: "\u2212"
                        tip: "Zoom Out (" + AppContext.formatShortcut("Ctrl+-") + ")"
                        onClicked: root.setZoomLevel(canvasContainer.effectiveScale / 1.15)
                    }
                    StudioToolBtn {
                        text: Math.round(canvasContainer.effectiveScale * 100) + "%"
                        active: !root.fitToView && Math.abs(root.manualZoom - 1.0) < 0.01
                        tip: "Reset to 100%"
                        onClicked: { root.panX = 0; root.panY = 0; root.setZoomLevel(1.0) }
                    }
                    StudioToolBtn {
                        text: "Fit"
                        active: root.fitToView
                        tip: "Fit Canvas to View (" + AppContext.formatShortcut("Ctrl+0") + ")"
                        onClicked: root.resetViewToFit()
                    }
                    StudioToolBtn {
                        text: "+"
                        tip: "Zoom In (" + AppContext.formatShortcut("Ctrl++") + ")"
                        onClicked: root.setZoomLevel(canvasContainer.effectiveScale * 1.15)
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: "#2a2a32"
            }
        }

        // ─── MAIN 3-PANE WORKSPACE ──────────────────────────────────────────
        SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            handle: Rectangle {
                implicitWidth: 2
                color: SplitHandle.pressed ? palette.highlight : (SplitHandle.hovered ? "#444450" : "#26262d")
            }

            // ── LEFT SIDEBAR: LAYOUT LIBRARY + LAYERS ───────────────────────
            SplitView {
                orientation: Qt.Vertical
                SplitView.minimumWidth: 220
                SplitView.preferredWidth: 265
                SplitView.maximumWidth: 360

                handle: Rectangle {
                    implicitHeight: 2
                    color: SplitHandle.pressed ? palette.highlight : (SplitHandle.hovered ? "#444450" : "#26262d")
                }

                // Top Half: Layout Library
                Rectangle {
                    SplitView.fillHeight: true
                    SplitView.minimumHeight: 180
                    color: "#18181b"

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Header
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            color: "#1f1f24"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                Label {
                                    text: "LAYOUTS"
                                    font.pixelSize: 11
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: "#9a9aa6"
                                    Layout.fillWidth: true
                                }
                                AbstractButton {
                                    id: newLayoutHeaderBtn
                                    focusPolicy: Qt.NoFocus
                                    padding: 0
                                    implicitHeight: 24
                                    implicitWidth: newLayoutHdrRow.implicitWidth + 16
                                    onClicked: newLayoutDialog.open()

                                    background: Rectangle {
                                        radius: 6
                                        color: newLayoutHeaderBtn.down
                                               ? Qt.darker(palette.highlight, 1.15)
                                               : (newLayoutHeaderBtn.hovered ? Qt.lighter(palette.highlight, 1.08) : palette.highlight)
                                        Behavior on color { ColorAnimation { duration: 100 } }
                                    }

                                    contentItem: Item {
                                        RowLayout {
                                            id: newLayoutHdrRow
                                            anchors.centerIn: parent
                                            spacing: 5

                                            Image {
                                                source: "qrc:/fohmedia/icons/plus.svg"
                                                sourceSize: Qt.size(12, 12)
                                                width: 12
                                                height: 12
                                                smooth: true
                                            }
                                            Label {
                                                text: "New"
                                                font.pixelSize: 11
                                                font.bold: true
                                                color: "#ffffff"
                                            }
                                        }
                                    }

                                    FohToolTip {
                                        visible: parent.hovered
                                        text: "Create New Layout"
                                    }
                                }
                            }
                            Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: "#2a2a30" }
                        }

                        // Search box
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 36
                            color: "#18181b"
                            TextField {
                                anchors.fill: parent
                                anchors.margins: 6
                                placeholderText: "Filter layouts..."
                                font.pixelSize: 12
                                text: root.layoutSearchText
                                onTextChanged: root.layoutSearchText = text
                                leftPadding: 8
                                topPadding: 3
                                bottomPadding: 3
                            }
                        }

                        // Layout List
                        ListView {
                            id: layoutListView
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            model: AppContext.layoutEditorModel
                            clip: true
                            spacing: 1

                            delegate: Rectangle {
                                id: layoutDelegate
                                readonly property bool matchesFilter: root.layoutSearchText.trim() === "" ||
                                    model.layoutName.toLowerCase().indexOf(root.layoutSearchText.trim().toLowerCase()) !== -1
                                width: layoutListView.width
                                height: matchesFilter ? 34 : 0
                                visible: matchesFilter
                                color: model.isActive ? "#2c2418" : (lHover.containsMouse ? "#222228" : "transparent")

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 3
                                    color: palette.highlight
                                    visible: model.isActive
                                }

                                MouseArea {
                                    id: lHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: {
                                        AppContext.layoutEditorModel.setActiveLayoutIndex(index)
                                        root.resetViewToFit()
                                        root.forceActiveFocus()
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 8
                                    spacing: 6

                                    Label {
                                        text: model.layoutName
                                        color: model.isActive ? "#ffffff" : "#d4d4dc"
                                        font.pixelSize: 12
                                        font.bold: model.isActive
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        radius: 3
                                        color: "#22232b"
                                        implicitWidth: tagLbl.implicitWidth + 8
                                        implicitHeight: 16
                                        Label {
                                            id: tagLbl
                                            anchors.centerIn: parent
                                            text: model.resolution || "1920\u00D71080"
                                            font.pixelSize: 9
                                            font.bold: true
                                            color: "#8e909e"
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Bottom Half: Layers Panel
                LayoutLayersPanel {
                    SplitView.preferredHeight: 260
                    SplitView.minimumHeight: 150
                    selectedItemId: root.selectedItemId
                    onLayerSelected: function(elementId) {
                        root.selectElement(elementId)
                        root.forceActiveFocus()
                    }
                }
            }

            // ── CENTER PANE: STUDIO CANVAS WORKSPACE ────────────────────────
            Rectangle {
                id: canvasViewport
                SplitView.fillWidth: true
                SplitView.minimumWidth: 420
                color: "#111114"
                clip: true

                // Pasteboard click-to-deselect + Space/Middle-click Pan + Wheel Zoom
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    cursorShape: root.spacePressed || panning ? Qt.ClosedHandCursor : Qt.ArrowCursor

                    property bool panning: false
                    property real panStartX: 0
                    property real panStartY: 0
                    property real initPanX: 0
                    property real initPanY: 0

                    onPressed: function(mouse) {
                        root.forceActiveFocus()
                        if (mouse.button === Qt.MiddleButton || root.spacePressed) {
                            if (root.fitToView) {
                                root.manualZoom = canvasContainer.effectiveScale
                                root.fitToView = false
                            }
                            panning = true
                            panStartX = mouse.x
                            panStartY = mouse.y
                            initPanX = root.panX
                            initPanY = root.panY
                        } else {
                            // Deselect active element to inspect Canvas properties
                            root.selectElement("")
                        }
                    }

                    onPositionChanged: function(mouse) {
                        if (panning) {
                            root.panX = initPanX + (mouse.x - panStartX)
                            root.panY = initPanY + (mouse.y - panStartY)
                        }
                    }

                    onReleased: panning = false
                    onCanceled: panning = false

                    onWheel: function(wheel) {
                        if (wheel.modifiers & Qt.ControlModifier || wheel.modifiers & Qt.MetaModifier) {
                            let factor = wheel.angleDelta.y > 0 ? 1.1 : (1.0 / 1.1)
                            root.setZoomLevel(canvasContainer.effectiveScale * factor)
                        } else if (!root.fitToView) {
                            root.panX += wheel.angleDelta.x * 0.5
                            root.panY += wheel.angleDelta.y * 0.5
                        }
                    }
                }

                // Foreground Space+Drag pan overlay above all canvas elements
                MouseArea {
                    id: spacePanOverlay
                    anchors.fill: parent
                    z: 1000
                    visible: root.spacePressed || panning
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                    cursorShape: panning ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                    property bool panning: false
                    property real panStartX: 0
                    property real panStartY: 0
                    property real initPanX: 0
                    property real initPanY: 0

                    onPressed: function(mouse) {
                        root.forceActiveFocus()
                        if (root.fitToView) {
                            root.manualZoom = canvasContainer.effectiveScale
                            root.fitToView = false
                        }
                        panning = true
                        panStartX = mouse.x
                        panStartY = mouse.y
                        initPanX = root.panX
                        initPanY = root.panY
                    }
                    onPositionChanged: function(mouse) {
                        if (panning) {
                            root.panX = initPanX + (mouse.x - panStartX)
                            root.panY = initPanY + (mouse.y - panStartY)
                        }
                    }
                    onReleased: panning = false
                    onCanceled: panning = false
                }

                // Empty state when no layout selected
                ColumnLayout {
                    anchors.centerIn: parent
                    visible: !AppContext.layoutEditorModel.hasActiveLayout
                    spacing: 14
                    Label {
                        text: "Select a layout from the library or create a new one"
                        color: "#71717a"
                        font.pixelSize: 14
                        Layout.alignment: Qt.AlignHCenter
                    }
                    AbstractButton {
                        id: emptyCreateLayoutBtn
                        Layout.alignment: Qt.AlignHCenter
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        implicitHeight: 34
                        implicitWidth: emptyCreateLayoutRow.implicitWidth + 24
                        onClicked: newLayoutDialog.open()

                        background: Rectangle {
                            radius: 6
                            color: emptyCreateLayoutBtn.down
                                   ? Qt.darker(palette.highlight, 1.15)
                                   : (emptyCreateLayoutBtn.hovered ? Qt.lighter(palette.highlight, 1.08) : palette.highlight)
                            Behavior on color { ColorAnimation { duration: 100 } }
                        }

                        contentItem: Item {
                            RowLayout {
                                id: emptyCreateLayoutRow
                                anchors.centerIn: parent
                                spacing: 7

                                Image {
                                    source: "qrc:/fohmedia/icons/plus.svg"
                                    sourceSize: Qt.size(14, 14)
                                    width: 14
                                    height: 14
                                    smooth: true
                                }
                                Label {
                                    text: "Create New Layout"
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: "#ffffff"
                                }
                            }
                        }
                    }
                }

                // The scaling artboard container
                Item {
                    id: canvasContainer
                    visible: AppContext.layoutEditorModel.hasActiveLayout

                    property real targetWidth: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.canvasWidth : 1920
                    property real targetHeight: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.canvasHeight : 1080
                    readonly property real fitScale: Math.max(0.05, Math.min((canvasViewport.width - 96) / Math.max(1, targetWidth),
                                                                             (canvasViewport.height - 96) / Math.max(1, targetHeight)))
                    readonly property real effectiveScale: root.fitToView ? fitScale : root.manualZoom
                    readonly property real effectiveDisplayScale: Math.max(0.05, effectiveScale * ((Screen.devicePixelRatio > 0) ? Screen.devicePixelRatio : 1.0))

                    width: targetWidth
                    height: targetHeight
                    x: (canvasViewport.width - width) / 2 + root.panX
                    y: (canvasViewport.height - height) / 2 + root.panY
                    scale: effectiveScale

                    // Subtle studio artboard shadow / frame
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3 / Math.max(0.05, canvasContainer.effectiveScale)
                        color: "transparent"
                        border.color: "#2b2b34"
                        border.width: 2 / Math.max(0.05, canvasContainer.effectiveScale)
                    }

                    // Checkerboard behind transparent backgrounds (hidden behind opaque artboards)
                    Rectangle {
                        anchors.fill: parent
                        visible: artboard.color.a < 1.0
                        color: "#181818"
                        clip: true
                        Image {
                            anchors.fill: parent
                            fillMode: Image.Tile
                            source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'><rect width='16' height='16' fill='%23222'/><rect x='16' width='16' height='16' fill='%232c2c2c'/><rect y='16' width='16' height='16' fill='%232c2c2c'/><rect x='16' y='16' width='16' height='16' fill='%23222'/></svg>"
                        }
                    }

                    // Actual Artboard Surface
                    Rectangle {
                        id: artboard
                        anchors.fill: parent
                        color: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.backgroundColor : "black"
                        clip: true

                        // Layout Fixed Background Image
                        Image {
                            anchors.fill: parent
                            z: -100
                            source: {
                                if (!AppContext.layoutEditorModel.hasActiveLayout || AppContext.layoutEditorModel.backgroundImage === "") {
                                    return ""
                                }
                                return AppContext.getImageProviderUrl(AppContext.layoutEditorModel.backgroundImage, true)
                            }
                            fillMode: Image.PreserveAspectCrop
                            sourceSize: Qt.size(
                                Math.max(64, Math.min(3840, canvasContainer.targetWidth)),
                                Math.max(64, Math.min(2160, canvasContainer.targetHeight))
                            )
                            asynchronous: true
                            smooth: true
                            visible: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.backgroundImage !== ""
                        }

                        // Hardware-accelerated tiled SVG grid overlay (zero repaint overhead on zoom)
                        Image {
                            anchors.fill: parent
                            z: 500
                            visible: root.showGrid
                            fillMode: Image.Tile
                            opacity: 0.35
                            source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='40' height='40'><path d='M 40 0 L 0 0 0 40' fill='none' stroke='%23ffffff' stroke-width='1'/></svg>"
                        }

                        // Broadcast Action Safe (90%) & Title Safe (80%) guides
                        Item {
                            anchors.fill: parent
                            z: 501
                            visible: root.showSafeAreas
                            Rectangle {
                                x: parent.width * 0.05
                                y: parent.height * 0.05
                                width: parent.width * 0.90
                                height: parent.height * 0.90
                                color: "transparent"
                                border.color: "#38bdf8"
                                border.width: 1.5 / Math.max(0.05, canvasContainer.effectiveScale)
                                opacity: 0.45
                            }
                            Rectangle {
                                x: parent.width * 0.10
                                y: parent.height * 0.10
                                width: parent.width * 0.80
                                height: parent.height * 0.80
                                color: "transparent"
                                border.color: "#fbbf24"
                                border.width: 1.5 / Math.max(0.05, canvasContainer.effectiveScale)
                                opacity: 0.45
                            }
                        }

                        // ── SLIDE IMAGE BOUNDING BOX ────────────────────────
                        ResizableCanvasItem {
                            id: slideImageResizer
                            visible: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.hasSlideImage
                            z: AppContext.layoutEditorModel.slideImageZOrder
                            canvasScale: canvasContainer.effectiveScale
                            canvasWidth: canvasContainer.targetWidth
                            canvasHeight: canvasContainer.targetHeight
                            elementId: "slideImage"
                            elementLabel: "Slide Media"
                            strokeColor: "#22c55e"
                            locked: AppContext.layoutEditorModel.slideImageLocked
                            snapEnabled: root.smartSnap
                            gridSnapEnabled: root.snapToGrid
                            gridSize: root.gridSize
                            getSiblingBoundsFn: root.getSiblingBounds
                            isSelected: root.selectedItemId === "slideImage"

                            property bool updatingFromModel: false
                            function syncFromModel() {
                                if (!AppContext.layoutEditorModel.hasActiveLayout || isInteracting) return
                                updatingFromModel = true
                                let b = AppContext.layoutEditorModel.slideImageBounds
                                x = b.x; y = b.y; width = b.width; height = b.height
                                updatingFromModel = false
                            }
                            Connections {
                                target: AppContext.layoutEditorModel
                                function onActiveLayoutChanged() { slideImageResizer.syncFromModel() }
                            }
                            Component.onCompleted: syncFromModel()

                            onClicked: { root.selectElement("slideImage"); root.forceActiveFocus() }
                            onSnapGuidesChanged: function(v, h) { root.activeVGuides = v; root.activeHGuides = h }
                            onBoundsChanged: function(nx, ny, nw, nh) {
                                if (!updatingFromModel && AppContext.layoutEditorModel.hasActiveLayout) {
                                    AppContext.layoutEditorModel.slideImageBounds = Qt.rect(nx, ny, nw, nh)
                                }
                            }

                            // Stylized Slide Image Placeholder Preview
                            Rectangle {
                                anchors.fill: parent
                                color: "#14261c"
                                opacity: 0.88
                                radius: AppContext.layoutEditorModel.slideImageCornerRadius
                                border.width: AppContext.layoutEditorModel.slideImageBorderWidth
                                border.color: AppContext.layoutEditorModel.slideImageBorderColor
                                clip: true

                                // Diagonal subtle pattern lines
                                Column {
                                    anchors.centerIn: parent
                                    spacing: 12
                                    Rectangle {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: Math.min(120, slideImageResizer.width * 0.25)
                                        height: Math.min(84, slideImageResizer.height * 0.25)
                                        radius: 8
                                        color: "transparent"
                                        border.color: "#4ade80"
                                        border.width: 4
                                        Label {
                                            anchors.centerIn: parent
                                            text: "\uD83D\uDDBC"
                                            font.pixelSize: Math.max(18, Math.min(48, parent.height * 0.55))
                                            color: "#4ade80"
                                        }
                                    }
                                    Label {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        text: "SLIDE IMAGE  (" + AppContext.layoutEditorModel.slideImageFitMode.toUpperCase() + ")"
                                        color: "#86efac"
                                        font.pixelSize: Math.max(16, Math.min(34, slideImageResizer.height * 0.08))
                                        font.bold: true
                                        font.letterSpacing: 1.5
                                    }
                                }
                            }
                        }

                        // ── MAIN TEXT BOX ───────────────────────────────────
                        ResizableCanvasItem {
                            id: mainTextResizer
                            visible: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.hasMainText
                            z: AppContext.layoutEditorModel.mainTextZOrder
                            canvasScale: canvasContainer.effectiveScale
                            canvasWidth: canvasContainer.targetWidth
                            canvasHeight: canvasContainer.targetHeight
                            elementId: "mainText"
                            elementLabel: "Main Text"
                            strokeColor: "#ff8c00"
                            locked: AppContext.layoutEditorModel.mainTextLocked
                            snapEnabled: root.smartSnap
                            gridSnapEnabled: root.snapToGrid
                            gridSize: root.gridSize
                            getSiblingBoundsFn: root.getSiblingBounds
                            isSelected: root.selectedItemId === "mainText"

                            property bool updatingFromModel: false
                            function syncFromModel() {
                                if (!AppContext.layoutEditorModel.hasActiveLayout || isInteracting) return
                                updatingFromModel = true
                                let b = AppContext.layoutEditorModel.textBounds
                                x = b.x; y = b.y; width = b.width; height = b.height
                                updatingFromModel = false
                            }
                            Connections {
                                target: AppContext.layoutEditorModel
                                function onActiveLayoutChanged() { mainTextResizer.syncFromModel() }
                            }
                            Component.onCompleted: syncFromModel()

                            onClicked: { root.selectElement("mainText"); root.forceActiveFocus() }
                            onSnapGuidesChanged: function(v, h) { root.activeVGuides = v; root.activeHGuides = h }
                            onBoundsChanged: function(nx, ny, nw, nh) {
                                if (!updatingFromModel && AppContext.layoutEditorModel.hasActiveLayout) {
                                    AppContext.layoutEditorModel.textBounds = Qt.rect(nx, ny, nw, nh)
                                }
                            }

                            Loader {
                                anchors.fill: parent
                                active: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.shadowEnabled
                                sourceComponent: TextDropShadow {
                                    anchors.fill: parent
                                    text: "Main Text Box"
                                    shadowEnabled: true
                                    shadowColor: AppContext.layoutEditorModel.shadowColor
                                    shadowBlur: AppContext.layoutEditorModel.shadowBlur
                                    shadowOffsetX: AppContext.layoutEditorModel.shadowOffsetX
                                    shadowOffsetY: AppContext.layoutEditorModel.shadowOffsetY
                                    fontFamily: AppContext.layoutEditorModel.fontFamily
                                    fontSize: AppContext.layoutEditorModel.fontSize
                                    isBold: AppContext.layoutEditorModel.isBold
                                    isItalic: AppContext.layoutEditorModel.isItalic
                                    allCaps: AppContext.layoutEditorModel.allCaps
                                    horizontalAlignment: mainTextPreviewLabel.horizontalAlignment
                                    verticalAlignment: mainTextPreviewLabel.verticalAlignment
                                    displayScale: canvasContainer.effectiveDisplayScale
                                }
                            }

                            Label {
                                id: mainTextPreviewLabel
                                anchors.fill: parent
                                padding: 0
                                text: "Main Text Box"
                                color: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.fontColor : "white"
                                font.family: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.fontFamily : Qt.application.font.family
                                font.pixelSize: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.fontSize : 40
                                font.bold: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.isBold
                                font.italic: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.isItalic
                                font.capitalization: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.allCaps ? Font.AllUppercase : Font.MixedCase
                                horizontalAlignment: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.alignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight) || Text.AlignHCenter) : Text.AlignHCenter
                                verticalAlignment: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.alignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom) || Text.AlignVCenter) : Text.AlignVCenter
                                wrapMode: Text.WordWrap
                                lineHeight: 1.0
                                lineHeightMode: Text.ProportionalHeight
                            }
                        }

                        // ── NEXT TEXT BOX ───────────────────────────────────
                        ResizableCanvasItem {
                            id: nextTextResizer
                            visible: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.hasNextText
                            z: AppContext.layoutEditorModel.nextTextZOrder
                            canvasScale: canvasContainer.effectiveScale
                            canvasWidth: canvasContainer.targetWidth
                            canvasHeight: canvasContainer.targetHeight
                            elementId: "nextText"
                            elementLabel: "Next Text"
                            strokeColor: "#00bfff"
                            locked: AppContext.layoutEditorModel.nextTextLocked
                            snapEnabled: root.smartSnap
                            gridSnapEnabled: root.snapToGrid
                            gridSize: root.gridSize
                            getSiblingBoundsFn: root.getSiblingBounds
                            isSelected: root.selectedItemId === "nextText"

                            property bool updatingFromModel: false
                            function syncFromModel() {
                                if (!AppContext.layoutEditorModel.hasActiveLayout || isInteracting) return
                                updatingFromModel = true
                                let b = AppContext.layoutEditorModel.nextTextBounds
                                x = b.x; y = b.y; width = b.width; height = b.height
                                updatingFromModel = false
                            }
                            Connections {
                                target: AppContext.layoutEditorModel
                                function onActiveLayoutChanged() { nextTextResizer.syncFromModel() }
                            }
                            Component.onCompleted: syncFromModel()

                            onClicked: { root.selectElement("nextText"); root.forceActiveFocus() }
                            onSnapGuidesChanged: function(v, h) { root.activeVGuides = v; root.activeHGuides = h }
                            onBoundsChanged: function(nx, ny, nw, nh) {
                                if (!updatingFromModel && AppContext.layoutEditorModel.hasActiveLayout) {
                                    AppContext.layoutEditorModel.nextTextBounds = Qt.rect(nx, ny, nw, nh)
                                }
                            }

                            Loader {
                                anchors.fill: parent
                                active: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.nextShadowEnabled
                                sourceComponent: TextDropShadow {
                                    anchors.fill: parent
                                    text: "Next Text Box"
                                    shadowEnabled: true
                                    shadowColor: AppContext.layoutEditorModel.nextShadowColor
                                    shadowBlur: AppContext.layoutEditorModel.nextShadowBlur
                                    shadowOffsetX: AppContext.layoutEditorModel.nextShadowOffsetX
                                    shadowOffsetY: AppContext.layoutEditorModel.nextShadowOffsetY
                                    fontFamily: AppContext.layoutEditorModel.nextFontFamily
                                    fontSize: AppContext.layoutEditorModel.nextFontSize
                                    isBold: AppContext.layoutEditorModel.nextIsBold
                                    isItalic: AppContext.layoutEditorModel.nextIsItalic
                                    allCaps: AppContext.layoutEditorModel.nextAllCaps
                                    horizontalAlignment: nextTextPreviewLabel.horizontalAlignment
                                    verticalAlignment: nextTextPreviewLabel.verticalAlignment
                                    displayScale: canvasContainer.effectiveDisplayScale
                                }
                            }

                            Label {
                                id: nextTextPreviewLabel
                                anchors.fill: parent
                                padding: 0
                                text: "Next Text Box"
                                color: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.nextFontColor : "white"
                                font.family: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.nextFontFamily : Qt.application.font.family
                                font.pixelSize: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.nextFontSize : 30
                                font.bold: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.nextIsBold
                                font.italic: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.nextIsItalic
                                font.capitalization: AppContext.layoutEditorModel.hasActiveLayout && AppContext.layoutEditorModel.nextAllCaps ? Font.AllUppercase : Font.MixedCase
                                horizontalAlignment: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.nextAlignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight) || Text.AlignHCenter) : Text.AlignHCenter
                                verticalAlignment: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.nextAlignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom) || Text.AlignVCenter) : Text.AlignVCenter
                                wrapMode: Text.WordWrap
                                lineHeight: 1.0
                                lineHeightMode: Text.ProportionalHeight
                            }
                        }

                        // ── TIMERS ──────────────────────────────────────────
                        Repeater {
                            model: AppContext.layoutEditorModel.activeLayoutTimers

                            delegate: ResizableCanvasItem {
                                id: timerResizer
                                property var timerData: modelData
                                readonly property string resolvedTimerName: AppContext.timerManager.getTimer(timerData.timerId).name || "Timer"
                                z: timerData.zOrder !== undefined ? timerData.zOrder : 10
                                canvasScale: canvasContainer.effectiveScale
                                canvasWidth: canvasContainer.targetWidth
                                canvasHeight: canvasContainer.targetHeight
                                elementId: "timer_" + timerData.timerId
                                elementLabel: resolvedTimerName
                                strokeColor: "#e879f9"
                                locked: timerData.locked === true
                                snapEnabled: root.smartSnap
                                gridSnapEnabled: root.snapToGrid
                                gridSize: root.gridSize
                                getSiblingBoundsFn: root.getSiblingBounds
                                isSelected: root.selectedItemId === "timer_" + timerData.timerId

                                Component.onCompleted: {
                                    let b = timerData && timerData.bounds ? timerData.bounds : null
                                    x = b ? b.x : 100
                                    y = b ? b.y : 100
                                    width = b ? b.width : 400
                                    height = b ? b.height : 150
                                }

                                onClicked: { root.selectElement("timer_" + timerData.timerId); root.forceActiveFocus() }
                                onSnapGuidesChanged: function(v, h) { root.activeVGuides = v; root.activeHGuides = h }
                                onBoundsChanged: function(nx, ny, nw, nh) {
                                    AppContext.layoutEditorModel.updateTimerBounds(timerData.timerId, nx, ny, nw, nh)
                                }

                                Loader {
                                    anchors.fill: parent
                                    active: Boolean(timerData && timerData.shadowEnabled)
                                    sourceComponent: TextDropShadow {
                                        anchors.fill: parent
                                        text: timerResizer.resolvedTimerName
                                        shadowEnabled: true
                                        shadowColor: (timerData && timerData.shadowColor) ? timerData.shadowColor : "#c8000000"
                                        shadowBlur: (timerData && timerData.shadowBlur !== undefined) ? timerData.shadowBlur : 8
                                        shadowOffsetX: (timerData && timerData.shadowOffsetX !== undefined) ? timerData.shadowOffsetX : 3
                                        shadowOffsetY: (timerData && timerData.shadowOffsetY !== undefined) ? timerData.shadowOffsetY : 3
                                        fontFamily: timerData.fontFamily
                                        fontSize: timerData.fontSize
                                        isBold: timerData.isBold
                                        isItalic: timerData.isItalic
                                        horizontalAlignment: timerPreviewLabel.horizontalAlignment
                                        verticalAlignment: timerPreviewLabel.verticalAlignment
                                        displayScale: canvasContainer.effectiveDisplayScale
                                    }
                                }

                                Label {
                                    id: timerPreviewLabel
                                    anchors.fill: parent
                                    padding: 0
                                    text: timerResizer.resolvedTimerName
                                    color: timerData.fontColor
                                    font.family: timerData.fontFamily
                                    font.pixelSize: timerData.fontSize
                                    font.bold: timerData.isBold
                                    font.italic: timerData.isItalic
                                    horizontalAlignment: (timerData.alignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) || Text.AlignHCenter
                                    verticalAlignment: (timerData.alignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) || Text.AlignVCenter
                                    wrapMode: Text.WordWrap
                                    lineHeight: 1.0
                                    lineHeightMode: Text.ProportionalHeight
                                }
                            }
                        }

                        // ── CUSTOM DATA ELEMENTS ────────────────────────────
                        Repeater {
                            model: AppContext.layoutEditorModel.activeLayoutCustomElements

                            delegate: ResizableCanvasItem {
                                id: customElementResizer
                                property var elementData: modelData
                                z: elementData.zOrder !== undefined ? elementData.zOrder : 11
                                canvasScale: canvasContainer.effectiveScale
                                canvasWidth: canvasContainer.targetWidth
                                canvasHeight: canvasContainer.targetHeight
                                elementId: elementData && elementData.elementId ? elementData.elementId : ""
                                elementLabel: elementId !== "" ? elementId.split("_")[0] : "Element"
                                strokeColor: "#a78bfa"
                                locked: elementData && elementData.locked === true
                                snapEnabled: root.smartSnap
                                gridSnapEnabled: root.snapToGrid
                                gridSize: root.gridSize
                                getSiblingBoundsFn: root.getSiblingBounds
                                isSelected: root.selectedItemId === elementId

                                Component.onCompleted: {
                                    let b = elementData && elementData.bounds ? elementData.bounds : null
                                    x = b ? b.x : 100
                                    y = b ? b.y : 100
                                    width = b ? b.width : 400
                                    height = b ? b.height : 150
                                }

                                onClicked: { root.selectElement(elementId); root.forceActiveFocus() }
                                onSnapGuidesChanged: function(v, h) { root.activeVGuides = v; root.activeHGuides = h }
                                onBoundsChanged: function(nx, ny, nw, nh) {
                                    AppContext.layoutEditorModel.updateCustomElementBounds(elementId, nx, ny, nw, nh)
                                }

                                Loader {
                                    anchors.fill: parent
                                    active: Boolean(elementData && elementData.shadowEnabled) &&
                                            customElementResizer.elementId.split("_")[0] !== "Minimap"
                                    sourceComponent: TextDropShadow {
                                        anchors.fill: parent
                                        text: customElementPreviewLabel.text
                                        shadowEnabled: true
                                        shadowColor: (elementData && elementData.shadowColor) ? elementData.shadowColor : "#c8000000"
                                        shadowBlur: (elementData && elementData.shadowBlur !== undefined) ? elementData.shadowBlur : 8
                                        shadowOffsetX: (elementData && elementData.shadowOffsetX !== undefined) ? elementData.shadowOffsetX : 3
                                        shadowOffsetY: (elementData && elementData.shadowOffsetY !== undefined) ? elementData.shadowOffsetY : 3
                                        fontFamily: elementData.fontFamily
                                        fontSize: elementData.fontSize
                                        isBold: elementData.isBold
                                        isItalic: elementData.isItalic
                                        allCaps: Boolean(elementData.allCaps)
                                        horizontalAlignment: customElementPreviewLabel.horizontalAlignment
                                        verticalAlignment: customElementPreviewLabel.verticalAlignment
                                        displayScale: canvasContainer.effectiveDisplayScale
                                    }
                                }

                                Label {
                                    id: customElementPreviewLabel
                                    anchors.fill: parent
                                    padding: 0
                                    text: {
                                        let type = customElementResizer.elementId.split("_")[0]
                                        if (type === "SlideCount") return "Slide 1 / 10"
                                        if (type === "GroupSlideCount") return "1 / 4"
                                        if (type === "ComponentName") return "Component Name"
                                        if (type === "NextComponentName") return "Next Component"
                                        if (type === "SongName") return "Song Name"
                                        if (type === "ShowProgress") return "Song 1\nSong 2\nSong 3"
                                        if (type === "Minimap") return "[ Show Progress Minimap ]"
                                        return type
                                    }
                                    color: elementData.fontColor
                                    font.family: elementData.fontFamily
                                    font.pixelSize: elementData.fontSize
                                    font.bold: elementData.isBold
                                    font.italic: elementData.isItalic
                                    font.capitalization: elementData.allCaps ? Font.AllUppercase : Font.MixedCase
                                    horizontalAlignment: (elementData.alignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) || Text.AlignHCenter
                                    verticalAlignment: (elementData.alignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) || Text.AlignVCenter
                                    wrapMode: Text.WordWrap
                                    lineHeight: 1.0
                                    lineHeightMode: Text.ProportionalHeight
                                }
                            }
                        }

                        // ── SMART SNAP GUIDE LINES OVERLAY ──────────────────
                        Repeater {
                            model: root.activeVGuides
                            Rectangle {
                                x: modelData
                                y: 0
                                width: 1.5 / Math.max(0.05, canvasContainer.effectiveScale)
                                height: artboard.height
                                color: "#ff2e93"
                                z: 600
                            }
                        }
                        Repeater {
                            model: root.activeHGuides
                            Rectangle {
                                x: 0
                                y: modelData
                                width: artboard.width
                                height: 1.5 / Math.max(0.05, canvasContainer.effectiveScale)
                                color: "#ff2e93"
                                z: 600
                            }
                        }
                    }
                }

                // Bottom-left canvas status hint pill
                Rectangle {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: 10
                    visible: AppContext.layoutEditorModel.hasActiveLayout
                    radius: 4
                    color: "#cc18181c"
                    border.color: "#2c2c34"
                    border.width: 1
                    implicitWidth: statusLbl.implicitWidth + 16
                    implicitHeight: 22
                    Label {
                        id: statusLbl
                        anchors.centerIn: parent
                        text: AppContext.layoutEditorModel.canvasWidth + " \u00D7 " + AppContext.layoutEditorModel.canvasHeight +
                              "  \u2022  Arrows: Nudge  \u2022  Shift+Corner: Lock Aspect  \u2022  Space+Drag: Pan"
                        color: "#8b8b98"
                        font.pixelSize: 10
                    }
                }
            }

            // ── RIGHT PANE: CONTEXTUAL STUDIO INSPECTOR ─────────────────────
            Rectangle {
                SplitView.minimumWidth: 280
                SplitView.preferredWidth: 320
                SplitView.maximumWidth: 420
                color: "#18181b"

                ScrollView {
                    anchors.fill: parent
                    contentWidth: availableWidth
                    contentHeight: inspectorColumn.implicitHeight + 24
                    clip: true

                    ColumnLayout {
                        id: inspectorColumn
                        width: parent.width - 20
                        x: 10
                        y: 10
                        spacing: 10

                        // Empty state
                        Label {
                            visible: !AppContext.layoutEditorModel.hasActiveLayout
                            text: "Select a layout to inspect and edit its properties."
                            color: "#71717a"
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            topPadding: 20
                            horizontalAlignment: Text.AlignHCenter
                        }

                        // ── INSPECTOR MODE SWITCHER (Element vs Canvas) ─────
                        RowLayout {
                            Layout.fillWidth: true
                            visible: AppContext.layoutEditorModel.hasActiveLayout
                            spacing: 4

                            StudioToolBtn {
                                Layout.fillWidth: true
                                text: root.selectedItemId === "" ? "Canvas Properties" : AppContext.layoutEditorModel.selectedElementName
                                active: root.selectedItemId !== ""
                                onClicked: {}
                            }
                            StudioToolBtn {
                                text: "Canvas"
                                active: root.selectedItemId === ""
                                tip: "Inspect Canvas & Layout Settings"
                                onClicked: root.selectElement("")
                            }
                        }

                        // ═══════════════════════════════════════════════════
                        // ELEMENT CONTEXTUAL INSPECTOR (when element selected)
                        // ═══════════════════════════════════════════════════
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            visible: AppContext.layoutEditorModel.hasActiveLayout && root.selectedItemId !== ""

                            // Element Quick Actions Bar (Lock, Z-Order, Remove)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                StudioToolBtn {
                                    text: AppContext.layoutEditorModel.selectedLocked ? "\uD83D\uDD12 Locked" : "\uD83D\uDD13 Lock"
                                    active: AppContext.layoutEditorModel.selectedLocked
                                    onClicked: AppContext.layoutEditorModel.selectedLocked = !AppContext.layoutEditorModel.selectedLocked
                                }
                                StudioToolBtn {
                                    text: "\u21E7 Front"
                                    tip: "Bring to Front"
                                    onClicked: AppContext.layoutEditorModel.bringToFront(root.selectedItemId)
                                }
                                StudioToolBtn {
                                    text: "\u21E9 Back"
                                    tip: "Send to Back"
                                    onClicked: AppContext.layoutEditorModel.sendToBack(root.selectedItemId)
                                }
                                Item { Layout.fillWidth: true }
                                StudioToolBtn {
                                    text: "Remove"
                                    accentColor: "#ef4444"
                                    active: true
                                    enabled: !AppContext.layoutEditorModel.selectedLocked
                                    tip: AppContext.layoutEditorModel.selectedLocked ? "Unlock element before removing" : "Remove this element from the layout (Delete)"
                                    onClicked: AppContext.layoutEditorModel.removeElement(root.selectedItemId)
                                }
                            }

                            // Transform & Alignment Section
                            LayoutInspectorSection {
                                title: "Transform & Align"

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: 2
                                    rowSpacing: 6
                                    columnSpacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true; spacing: 4
                                        Label { text: "X"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                        SpinBox {
                                            Layout.fillWidth: true; from: -5000; to: 10000; editable: true
                                            enabled: !AppContext.layoutEditorModel.selectedLocked
                                            value: AppContext.layoutEditorModel.selectedBounds.x
                                            onValueModified: {
                                                let b = AppContext.layoutEditorModel.selectedBounds
                                                AppContext.layoutEditorModel.selectedBounds = Qt.rect(value, b.y, b.width, b.height)
                                            }
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true; spacing: 4
                                        Label { text: "Y"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                        SpinBox {
                                            Layout.fillWidth: true; from: -5000; to: 10000; editable: true
                                            enabled: !AppContext.layoutEditorModel.selectedLocked
                                            value: AppContext.layoutEditorModel.selectedBounds.y
                                            onValueModified: {
                                                let b = AppContext.layoutEditorModel.selectedBounds
                                                AppContext.layoutEditorModel.selectedBounds = Qt.rect(b.x, value, b.width, b.height)
                                            }
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true; spacing: 4
                                        Label { text: "W"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                        SpinBox {
                                            Layout.fillWidth: true; from: 20; to: 10000; editable: true
                                            enabled: !AppContext.layoutEditorModel.selectedLocked
                                            value: AppContext.layoutEditorModel.selectedBounds.width
                                            onValueModified: {
                                                let b = AppContext.layoutEditorModel.selectedBounds
                                                AppContext.layoutEditorModel.selectedBounds = Qt.rect(b.x, b.y, value, b.height)
                                            }
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true; spacing: 4
                                        Label { text: "H"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                        SpinBox {
                                            Layout.fillWidth: true; from: 20; to: 10000; editable: true
                                            enabled: !AppContext.layoutEditorModel.selectedLocked
                                            value: AppContext.layoutEditorModel.selectedBounds.height
                                            onValueModified: {
                                                let b = AppContext.layoutEditorModel.selectedBounds
                                                AppContext.layoutEditorModel.selectedBounds = Qt.rect(b.x, b.y, b.width, value)
                                            }
                                        }
                                    }
                                }

                                // Quick Alignment Row + Fit Canvas
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u21E4"; tip: "Align Left"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(-1, 999) }
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u2194"; tip: "Center Horizontally"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(0, 999) }
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u21E5"; tip: "Align Right"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(1, 999) }
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u2912"; tip: "Align Top"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(999, -1) }
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u2195"; tip: "Center Vertically"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(999, 0) }
                                    StudioToolBtn { Layout.fillWidth: true; text: "\u2913"; tip: "Align Bottom"; enabled: !AppContext.layoutEditorModel.selectedLocked; onClicked: AppContext.layoutEditorModel.alignSelected(999, 1) }
                                }

                                StudioToolBtn {
                                    Layout.fillWidth: true
                                    text: "Fit to Full Canvas"
                                    enabled: !AppContext.layoutEditorModel.selectedLocked
                                    onClicked: AppContext.layoutEditorModel.fitSelectedToCanvas()
                                }
                            }

                            // ── SLIDE IMAGE APPEARANCE SECTION ──────────────
                            LayoutInspectorSection {
                                title: "Slide Image Display"
                                visible: AppContext.layoutEditorModel.selectedElementType === "slideImage"

                                Label { text: "Scale Mode"; color: "#8b8b98"; font.pixelSize: 11 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "Fit"
                                        active: AppContext.layoutEditorModel.slideImageFitMode === "fit"
                                        accentColor: "#22c55e"
                                        tip: "Preserve aspect ratio, fit entirely inside box"
                                        onClicked: AppContext.layoutEditorModel.slideImageFitMode = "fit"
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "Fill"
                                        active: AppContext.layoutEditorModel.slideImageFitMode === "fill"
                                        accentColor: "#22c55e"
                                        tip: "Preserve aspect ratio, crop to fill entire box"
                                        onClicked: AppContext.layoutEditorModel.slideImageFitMode = "fill"
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "Stretch"
                                        active: AppContext.layoutEditorModel.slideImageFitMode === "stretch"
                                        accentColor: "#22c55e"
                                        tip: "Stretch image to fill exact box dimensions"
                                        onClicked: AppContext.layoutEditorModel.slideImageFitMode = "stretch"
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: "Corner Radius"; color: "#8b8b98"; font.pixelSize: 11; Layout.fillWidth: true }
                                    SpinBox {
                                        from: 0; to: 200; editable: true
                                        value: AppContext.layoutEditorModel.slideImageCornerRadius
                                        onValueModified: AppContext.layoutEditorModel.slideImageCornerRadius = value
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: "Border Width"; color: "#8b8b98"; font.pixelSize: 11; Layout.fillWidth: true }
                                    SpinBox {
                                        from: 0; to: 40; editable: true
                                        value: AppContext.layoutEditorModel.slideImageBorderWidth
                                        onValueModified: AppContext.layoutEditorModel.slideImageBorderWidth = value
                                    }
                                }

                                ColorSwatchButton {
                                    visible: AppContext.layoutEditorModel.slideImageBorderWidth > 0
                                    swatchColor: AppContext.layoutEditorModel.slideImageBorderColor
                                    onClicked: {
                                        slideImageBorderColorDialog.selectedColor = AppContext.layoutEditorModel.slideImageBorderColor
                                        slideImageBorderColorDialog.open()
                                    }
                                }
                            }

                            // ── TYPOGRAPHY SECTION (Text / Timer / Custom) ──
                            LayoutInspectorSection {
                                title: "Typography"
                                visible: AppContext.layoutEditorModel.selectedElementType !== "slideImage" &&
                                         AppContext.layoutEditorModel.selectedElementType !== "none"

                                Label { text: "Font Family"; color: "#8b8b98"; font.pixelSize: 11 }
                                ComboBox {
                                    Layout.fillWidth: true
                                    model: AppContext.allFontFamilies
                                    currentIndex: {
                                        let c = count
                                        return AppContext.layoutEditorModel.hasActiveLayout ? find(AppContext.layoutEditorModel.selectedFontFamily) : -1
                                    }
                                    onActivated: AppContext.layoutEditorModel.selectedFontFamily = currentText
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Label { text: "Size"; color: "#8b8b98"; font.pixelSize: 11 }
                                    SpinBox {
                                        Layout.fillWidth: true
                                        from: 8; to: 500; editable: true
                                        value: AppContext.layoutEditorModel.selectedFontSize
                                        onValueModified: AppContext.layoutEditorModel.selectedFontSize = value
                                    }
                                }

                                Label { text: "Color"; color: "#8b8b98"; font.pixelSize: 11 }
                                ColorSwatchButton {
                                    swatchColor: AppContext.layoutEditorModel.selectedFontColor
                                    onClicked: {
                                        mainFontColorDialog.selectedColor = AppContext.layoutEditorModel.selectedFontColor
                                        mainFontColorDialog.open()
                                    }
                                }

                                Label { text: "Style"; color: "#8b8b98"; font.pixelSize: 11 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "B"
                                        active: AppContext.layoutEditorModel.selectedIsBold
                                        tip: "Bold"
                                        onClicked: AppContext.layoutEditorModel.selectedIsBold = !AppContext.layoutEditorModel.selectedIsBold
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "I"
                                        active: AppContext.layoutEditorModel.selectedIsItalic
                                        tip: "Italic"
                                        onClicked: AppContext.layoutEditorModel.selectedIsItalic = !AppContext.layoutEditorModel.selectedIsItalic
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "AA"
                                        active: AppContext.layoutEditorModel.selectedAllCaps
                                        visible: !root.selectedItemId.startsWith("timer_")
                                        tip: "All Caps"
                                        onClicked: AppContext.layoutEditorModel.selectedAllCaps = !AppContext.layoutEditorModel.selectedAllCaps
                                    }
                                }

                                Label { text: "Text Alignment"; color: "#8b8b98"; font.pixelSize: 11 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "L"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) === Qt.AlignLeft
                                        tip: "Align Left"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) | Qt.AlignLeft
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "C"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) === Qt.AlignHCenter
                                        tip: "Align Center"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) | Qt.AlignHCenter
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "R"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) === Qt.AlignRight
                                        tip: "Align Right"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignLeft | Qt.AlignHCenter | Qt.AlignRight)) | Qt.AlignRight
                                    }
                                    Rectangle { width: 1; height: 20; color: "#32323a" }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "T"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) === Qt.AlignTop
                                        tip: "Align Top"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) | Qt.AlignTop
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "M"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) === Qt.AlignVCenter
                                        tip: "Align Middle"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) | Qt.AlignVCenter
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "B"
                                        active: (AppContext.layoutEditorModel.selectedAlignment & (Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) === Qt.AlignBottom
                                        tip: "Align Bottom"
                                        onClicked: AppContext.layoutEditorModel.selectedAlignment = (AppContext.layoutEditorModel.selectedAlignment & ~(Qt.AlignTop | Qt.AlignVCenter | Qt.AlignBottom)) | Qt.AlignBottom
                                    }
                                }
                            }

                            // ── DROP SHADOW SECTION (Text / Timer / Custom Text) ──
                            LayoutInspectorSection {
                                title: "Drop Shadow"
                                visible: AppContext.layoutEditorModel.selectedElementType !== "slideImage" &&
                                         AppContext.layoutEditorModel.selectedElementType !== "none" &&
                                         !root.selectedItemId.startsWith("Minimap_")

                                StudioToolBtn {
                                    Layout.fillWidth: true
                                    text: AppContext.layoutEditorModel.selectedShadowEnabled ? "Drop Shadow Enabled" : "Enable Drop Shadow"
                                    active: AppContext.layoutEditorModel.selectedShadowEnabled
                                    tip: "Render a drop shadow behind text to keep light text readable on bright backgrounds and overlays"
                                    onClicked: AppContext.layoutEditorModel.selectedShadowEnabled = !AppContext.layoutEditorModel.selectedShadowEnabled
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    visible: AppContext.layoutEditorModel.selectedShadowEnabled

                                    Label { text: "Shadow Color"; color: "#8b8b98"; font.pixelSize: 11 }
                                    ColorSwatchButton {
                                        swatchColor: AppContext.layoutEditorModel.selectedShadowColor
                                        onClicked: {
                                            shadowColorDialog.selectedColor = AppContext.layoutEditorModel.selectedShadowColor
                                            shadowColorDialog.open()
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label { text: "Opacity (%)"; color: "#8b8b98"; font.pixelSize: 11; Layout.fillWidth: true }
                                        SpinBox {
                                            from: 0; to: 100; editable: true
                                            value: Math.round(AppContext.layoutEditorModel.selectedShadowColor.a * 100)
                                            onValueModified: {
                                                let c = AppContext.layoutEditorModel.selectedShadowColor
                                                AppContext.layoutEditorModel.selectedShadowColor = Qt.rgba(c.r, c.g, c.b, value / 100.0)
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Label { text: "Blur"; color: "#8b8b98"; font.pixelSize: 11; Layout.fillWidth: true }
                                        SpinBox {
                                            from: 0; to: 100; editable: true
                                            value: AppContext.layoutEditorModel.selectedShadowBlur
                                            onValueModified: AppContext.layoutEditorModel.selectedShadowBlur = value
                                        }
                                    }

                                    Label { text: "Offset"; color: "#8b8b98"; font.pixelSize: 11 }
                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        rowSpacing: 6
                                        columnSpacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true; spacing: 4
                                            Label { text: "X"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                            SpinBox {
                                                Layout.fillWidth: true; from: -200; to: 200; editable: true
                                                value: AppContext.layoutEditorModel.selectedShadowOffsetX
                                                onValueModified: AppContext.layoutEditorModel.selectedShadowOffsetX = value
                                            }
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true; spacing: 4
                                            Label { text: "Y"; color: "#8b8b98"; font.pixelSize: 11; Layout.preferredWidth: 14 }
                                            SpinBox {
                                                Layout.fillWidth: true; from: -200; to: 200; editable: true
                                                value: AppContext.layoutEditorModel.selectedShadowOffsetY
                                                onValueModified: AppContext.layoutEditorModel.selectedShadowOffsetY = value
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ═══════════════════════════════════════════════════
                        // CANVAS & LAYOUT SETTINGS INSPECTOR
                        // ═══════════════════════════════════════════════════
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            visible: AppContext.layoutEditorModel.hasActiveLayout && root.selectedItemId === ""

                            LayoutInspectorSection {
                                title: "Layout Settings"

                                Label { text: "Name"; color: "#8b8b98"; font.pixelSize: 11 }
                                TextField {
                                    Layout.fillWidth: true
                                    text: AppContext.layoutEditorModel.layoutName
                                    onEditingFinished: {
                                        if (text !== "" && text !== AppContext.layoutEditorModel.layoutName) {
                                            AppContext.layoutEditorModel.renameActiveLayout(text)
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "Duplicate"
                                        onClicked: cloneLayoutDialog.open()
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "Delete"
                                        accentColor: "#ef4444"
                                        onClicked: deleteLayoutDialog.open()
                                    }
                                }
                            }

                            LayoutInspectorSection {
                                title: "Canvas Resolution"

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "720p"
                                        active: AppContext.layoutEditorModel.canvasWidth === 1280 && AppContext.layoutEditorModel.canvasHeight === 720
                                        onClicked: AppContext.layoutEditorModel.setCanvasSize(1280, 720)
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "1080p"
                                        active: AppContext.layoutEditorModel.canvasWidth === 1920 && AppContext.layoutEditorModel.canvasHeight === 1080
                                        onClicked: AppContext.layoutEditorModel.setCanvasSize(1920, 1080)
                                    }
                                    StudioToolBtn {
                                        Layout.fillWidth: true; text: "4K"
                                        active: AppContext.layoutEditorModel.canvasWidth === 3840 && AppContext.layoutEditorModel.canvasHeight === 2160
                                        onClicked: AppContext.layoutEditorModel.setCanvasSize(3840, 2160)
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Label { text: "W"; color: "#8b8b98"; font.pixelSize: 11 }
                                    SpinBox {
                                        Layout.fillWidth: true; from: 100; to: 10000; editable: true
                                        value: AppContext.layoutEditorModel.canvasWidth
                                        onValueModified: AppContext.layoutEditorModel.canvasWidth = value
                                    }
                                    Label { text: "H"; color: "#8b8b98"; font.pixelSize: 11 }
                                    SpinBox {
                                        Layout.fillWidth: true; from: 100; to: 10000; editable: true
                                        value: AppContext.layoutEditorModel.canvasHeight
                                        onValueModified: AppContext.layoutEditorModel.canvasHeight = value
                                    }
                                }
                            }

                            LayoutInspectorSection {
                                title: "Background"

                                Label { text: "Background Color"; color: "#8b8b98"; font.pixelSize: 11 }
                                ColorSwatchButton {
                                    swatchColor: AppContext.layoutEditorModel.backgroundColor
                                    onClicked: {
                                        bgColorDialog.selectedColor = AppContext.layoutEditorModel.backgroundColor
                                        bgColorDialog.open()
                                    }
                                }

                                Label { text: "Fixed Background Media"; color: "#8b8b98"; font.pixelSize: 11 }
                                Rectangle {
                                    id: layoutBgPreviewBox
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 96
                                    radius: 5
                                    color: "#16161a"
                                    border.color: "#32323a"
                                    border.width: 1
                                    visible: AppContext.layoutEditorModel.backgroundImage !== ""
                                    clip: true
                                    property int thumbRev: 0
                                    readonly property bool isBgVid: {
                                        let p = (AppContext.layoutEditorModel.backgroundImage || "").toLowerCase()
                                        return p.endsWith(".mp4") || p.endsWith(".m4v") || p.endsWith(".mov") ||
                                               p.endsWith(".avi") || p.endsWith(".mkv") || p.endsWith(".webm")
                                    }

                                    Connections {
                                        target: AppContext.videoMediaModel
                                        enabled: layoutBgPreviewBox.visible && layoutBgPreviewBox.isBgVid
                                        function onThumbnailReady() { layoutBgPreviewBox.thumbRev++ }
                                    }

                                    Image {
                                        anchors.fill: parent
                                        fillMode: Image.PreserveAspectCrop
                                        sourceSize: Qt.size(384, 192)
                                        asynchronous: true
                                        smooth: true
                                        source: {
                                            let bg = AppContext.layoutEditorModel.backgroundImage
                                            if (bg === "") return ""
                                            if (layoutBgPreviewBox.isBgVid) {
                                                void layoutBgPreviewBox.thumbRev
                                                let t = AppContext.videoMediaModel ? AppContext.videoMediaModel.thumbnailPathForFile(bg) : ""
                                                return t !== "" ? AppContext.getImageProviderUrl(t, true) : ""
                                            }
                                            return AppContext.getImageProviderUrl(bg, true)
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    StudioToolBtn {
                                        Layout.fillWidth: true
                                        text: AppContext.layoutEditorModel.backgroundImage !== "" ? "Change Media..." : "Choose Media..."
                                        onClicked: bgImageDialog.open()
                                    }
                                    StudioToolBtn {
                                        text: "Clear"
                                        visible: AppContext.layoutEditorModel.backgroundImage !== ""
                                        onClicked: AppContext.layoutEditorModel.backgroundImage = ""
                                    }
                                }

                                StudioToolBtn {
                                    Layout.fillWidth: true
                                    text: AppContext.layoutEditorModel.allowDeckBackground
                                          ? "Allow Deck Background Media"
                                          : "Ignore Deck Background Media (Stage)"
                                    active: AppContext.layoutEditorModel.allowDeckBackground
                                    tip: "When disabled, deck-level background images and videos will not override this layout's background (recommended for Stage / Backstage confidence layouts)"
                                    onClicked: AppContext.layoutEditorModel.allowDeckBackground = !AppContext.layoutEditorModel.allowDeckBackground
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ─── INSERT MENUS ───────────────────────────────────────────────────────
    Menu {
        id: timerInsertMenu
        Instantiator {
            model: AppContext.timerManager
            MenuItem {
                text: model.name
                onTriggered: {
                    if (model.id !== "") {
                        AppContext.layoutEditorModel.addTimerToLayout(model.id)
                        root.selectElement("timer_" + model.id)
                        root.forceActiveFocus()
                    }
                }
            }
            onObjectAdded: function(index, object) { timerInsertMenu.insertItem(index, object) }
            onObjectRemoved: function(index, object) { timerInsertMenu.removeItem(object) }
        }
    }

    Menu {
        id: dataInsertMenu
        MenuItem { text: "Slide Count"; onTriggered: root._addDataEl("SlideCount") }
        MenuItem { text: "Group Slide Count"; onTriggered: root._addDataEl("GroupSlideCount") }
        MenuItem { text: "Component Name"; onTriggered: root._addDataEl("ComponentName") }
        MenuItem { text: "Next Component Name"; onTriggered: root._addDataEl("NextComponentName") }
        MenuSeparator {}
        MenuItem { text: "Show Progress Minimap"; onTriggered: root._addDataEl("Minimap") }
        MenuItem { text: "Show Progress (List)"; onTriggered: root._addDataEl("ShowProgress") }
    }

    function _addDataEl(type) {
        let idStr = type + "_" + Date.now()
        AppContext.layoutEditorModel.addCustomElementToLayout(idStr)
        root.selectElement(idStr)
        root.forceActiveFocus()
    }

    // ─── DIALOGS ────────────────────────────────────────────────────────────
    FohDialog {
        id: newLayoutDialog
        title: "New Layout"
        subtitle: "Choose a geometry preset and starting template"
        iconName: "plus"
        acceptText: "Create Layout"
        rejectText: "Cancel"
        acceptEnabled: layoutNameField.text.trim() !== ""
        width: 440

        property var geometryPresets: []
        readonly property var templateOptions: [
            { label: "Standard (Main Text)", id: "standard" },
            { label: "Confidence (Main + Next Text)", id: "confidence" },
            { label: "Media Slide (Slide Media + Main Text)", id: "image" },
            { label: "Blank Canvas", id: "blank" }
        ]

        function rebuildGeometryPresets() {
            let items = []
            let count = AppContext.screenModel ? AppContext.screenModel.rowCount() : 0
            for (let i = 0; i < count; ++i) {
                let s = AppContext.screenModel.screenAt(i)
                let w = (s && s.width > 0) ? s.width : 1920
                let h = (s && s.height > 0) ? s.height : 1080
                let name = (s && s.name) ? s.name : ("Display " + (i + 1))
                items.push({
                    label: name + " (" + w + " \u00D7 " + h + ")",
                    width: w,
                    height: h
                })
            }
            items.push({ label: "Slide Cards (1920 \u00D7 1080)", width: 1920, height: 1080 })
            items.push({ label: "1080p HD (1920 \u00D7 1080)", width: 1920, height: 1080 })
            items.push({ label: "720p HD (1280 \u00D7 720)", width: 1280, height: 720 })
            items.push({ label: "4K UHD (3840 \u00D7 2160)", width: 3840, height: 2160 })
            newLayoutDialog.geometryPresets = items
        }

        contentItem: ColumnLayout {
            spacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: "LAYOUT NAME"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: "#8e909e"
                }

                FohTextField {
                    id: layoutNameField
                    placeholderText: "e.g., Sunday Lyrics, Stage Confidence"
                    Layout.fillWidth: true
                    onAccepted: if (newLayoutDialog.acceptEnabled) newLayoutDialog.accept()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: "PRESET GEOMETRY FROM"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: "#8e909e"
                }

                ComboBox {
                    id: geometryPresetCombo
                    Layout.fillWidth: true
                    implicitHeight: 36
                    textRole: "label"
                    model: newLayoutDialog.geometryPresets
                    background: Rectangle {
                        radius: 6
                        color: "#16161c"
                        border.width: 1
                        border.color: geometryPresetCombo.activeFocus || geometryPresetCombo.pressed
                                      ? palette.highlight
                                      : (geometryPresetCombo.hovered ? "#424252" : "#2f2f3b")
                    }
                    contentItem: Label {
                        leftPadding: 12
                        rightPadding: 28
                        text: geometryPresetCombo.displayText
                        font.pixelSize: 13
                        color: "#f0f1f6"
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: "STARTING TEMPLATE"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: "#8e909e"
                }

                ComboBox {
                    id: startingTemplateCombo
                    Layout.fillWidth: true
                    implicitHeight: 36
                    textRole: "label"
                    model: newLayoutDialog.templateOptions
                    background: Rectangle {
                        radius: 6
                        color: "#16161c"
                        border.width: 1
                        border.color: startingTemplateCombo.activeFocus || startingTemplateCombo.pressed
                                      ? palette.highlight
                                      : (startingTemplateCombo.hovered ? "#424252" : "#2f2f3b")
                    }
                    contentItem: Label {
                        leftPadding: 12
                        rightPadding: 28
                        text: startingTemplateCombo.displayText
                        font.pixelSize: 13
                        color: "#f0f1f6"
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }
            }
        }

        onOpened: {
            newLayoutDialog.rebuildGeometryPresets()
            geometryPresetCombo.currentIndex = 0
            startingTemplateCombo.currentIndex = 0
            layoutNameField.text = ""
            Qt.callLater(function() {
                layoutNameField.forceActiveFocus()
            })
        }
        onAccepted: {
            if (layoutNameField.text.trim() !== "") {
                let presets = newLayoutDialog.geometryPresets
                let pIdx = geometryPresetCombo.currentIndex
                let chosenW = (pIdx >= 0 && pIdx < presets.length) ? presets[pIdx].width : 1920
                let chosenH = (pIdx >= 0 && pIdx < presets.length) ? presets[pIdx].height : 1080

                let tmpls = newLayoutDialog.templateOptions
                let tIdx = startingTemplateCombo.currentIndex
                let chosenTmpl = (tIdx >= 0 && tIdx < tmpls.length) ? tmpls[tIdx].id : "standard"

                AppContext.layoutEditorModel.createNewLayout(layoutNameField.text.trim(), chosenW, chosenH, chosenTmpl)
                layoutNameField.text = ""
            }
        }
    }

    ColorDialog {
        id: bgColorDialog
        title: "Select Background Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.layoutEditorModel.backgroundColor = selectedColor
    }

    ColorDialog {
        id: mainFontColorDialog
        title: "Select Text Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.layoutEditorModel.selectedFontColor = selectedColor
    }

    ColorDialog {
        id: shadowColorDialog
        title: "Select Drop Shadow Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.layoutEditorModel.selectedShadowColor = selectedColor
    }

    ColorDialog {
        id: slideImageBorderColorDialog
        title: "Select Slide Image Border Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.layoutEditorModel.slideImageBorderColor = selectedColor
    }

    MediaPickerDialog {
        id: bgImageDialog
        mediaType: "all"
        title: "Select Fixed Background Media"
        onFileSelected: function(filePath, fileUrl) {
            AppContext.layoutEditorModel.selectBackgroundImage(fileUrl)
        }
    }

    FohDialog {
        id: cloneLayoutDialog
        title: "Duplicate Layout"
        subtitle: AppContext.layoutEditorModel.hasActiveLayout
                  ? ("Duplicating: " + AppContext.layoutEditorModel.layoutName)
                  : "Create a copy of this layout"
        iconName: "copy"
        acceptText: "Duplicate"
        rejectText: "Cancel"
        acceptEnabled: cloneLayoutNameField.text.trim() !== ""
        width: 420

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "NEW LAYOUT NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: cloneLayoutNameField
                placeholderText: "New Layout Name"
                Layout.fillWidth: true
                onAccepted: if (cloneLayoutDialog.acceptEnabled) cloneLayoutDialog.accept()
            }
        }

        onAccepted: {
            if (cloneLayoutNameField.text.trim() !== "") {
                AppContext.layoutEditorModel.cloneActiveLayout(cloneLayoutNameField.text.trim())
            }
        }
        onOpened: {
            cloneLayoutNameField.text = AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.layoutName + " Copy") : ""
            Qt.callLater(function() {
                cloneLayoutNameField.forceActiveFocus()
                cloneLayoutNameField.selectAll()
            })
        }
    }

    FohDialog {
        id: deleteLayoutDialog
        title: "Delete Layout"
        subtitle: "This action cannot be undone"
        iconName: "trash"
        destructive: true
        acceptText: "Delete Layout"
        rejectText: "Cancel"
        width: 420

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: "Are you sure you want to permanently delete this layout?"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: "#d8dae4"
                lineHeight: 1.4
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: delLayoutNameLbl.implicitHeight + 16
                radius: 6
                color: "#15151a"
                border.width: 1
                border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                Label {
                    id: delLayoutNameLbl
                    anchors.fill: parent
                    anchors.margins: 8
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.layoutName : ""
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.bold: true
                    color: "#f2f3f8"
                    elide: Text.ElideRight
                }
            }
        }

        onAccepted: {
            AppContext.layoutEditorModel.removeActiveLayout()
        }
    }
}

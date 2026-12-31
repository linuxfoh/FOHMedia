import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Effects
import QtQuick.Shapes
import com.company.TimerManager 1.0

SplitView {
    id: servicesView
    width: StackView.view ? StackView.view.width : (parent ? parent.width : 0)
    height: StackView.view ? StackView.view.height : (parent ? parent.height : 0)
    orientation: Qt.Horizontal
    
    property bool isEditingArrangement: false
    property int activeInsertIndex: -1

    Binding {
        target: AppContext.slideDeckModel
        property: "editingArrangement"
        value: servicesView.isEditingArrangement
    }

    // Reusable Display & Slide Cards layout indicator pills bar (shown in both normal and Arrangement Editor views)
    component DeckLayoutPills : RowLayout {
        id: pillsBarRoot
        property bool showSlidersButton: false
        spacing: 6
        visible: AppContext.slideDeckModel.deck !== null

        Repeater {
            model: pillsBarRoot.visible ? AppContext.showModel.activeScreenLayoutMappings : []

            delegate: Rectangle {
                id: screenLayoutPill
                readonly property bool isDisabledLayout: (modelData.layoutFile || "") === "Disabled"
                readonly property bool isBgOnlyLayout: Boolean(modelData.isNoForeground)
                readonly property bool isStageScreen: (modelData.screenName || "") === "Stage"
                implicitHeight: 24
                implicitWidth: pillInnerRow.implicitWidth + 14
                radius: 5
                color: isDisabledLayout
                       ? "#16161b"
                       : (isBgOnlyLayout
                          ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, pillHover.containsMouse ? 0.22 : 0.14)
                          : (isStageScreen
                             ? (pillHover.containsMouse ? "#1e2a3a" : "#182230")
                             : (pillHover.containsMouse ? "#262630" : "#18181d")))
                border.color: isDisabledLayout
                              ? "#2a2a34"
                              : (isBgOnlyLayout
                                 ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.55)
                                 : (isStageScreen ? "#2e4668" : "#32323c"))
                border.width: 1
                Behavior on color { ColorAnimation { duration: 100 } }

                RowLayout {
                    id: pillInnerRow
                    anchors.centerIn: parent
                    spacing: 5

                    Image {
                        source: "qrc:/fohmedia/icons/monitor.svg"
                        sourceSize: Qt.size(11, 11)
                        width: 11; height: 11
                        opacity: screenLayoutPill.isDisabledLayout ? 0.35 : 0.72
                    }
                    Label {
                        text: modelData.screenName
                        font.pixelSize: 10
                        font.bold: true
                        color: screenLayoutPill.isDisabledLayout ? "#666876" : "#9ea1b0"
                    }
                    Label {
                        text: "\u00B7"
                        font.pixelSize: 10
                        color: "#5c5e6c"
                    }
                    Label {
                        text: modelData.layoutFile
                        font.pixelSize: 11
                        font.bold: true
                        color: screenLayoutPill.isDisabledLayout
                               ? "#6d6f7e"
                               : (screenLayoutPill.isBgOnlyLayout
                                  ? "#fcd34d"
                                  : (screenLayoutPill.isStageScreen ? "#93c5fd" : "#e8eaf2"))
                    }
                }

                MouseArea {
                    id: pillHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: servicesView.openDisplayLayoutsDialog()
                }

                FohToolTip {
                    visible: pillHover.containsMouse
                    text: modelData.screenName + " Layout: " + modelData.layoutFile + " (click to configure)"
                }
            }
        }

        // Slide Cards Layout Indicator Pill
        Rectangle {
            id: slideCardLayoutPill
            readonly property string customCardLayout: AppContext.showModel.activeSlideCardLayout || ""
            readonly property bool hasCustomCardLayout:
                pillsBarRoot.visible && AppContext.showModel.hasEffectiveSlideCardLayout
            implicitHeight: 24
            implicitWidth: cardPillInnerRow.implicitWidth + 14
            radius: 5
            color: hasCustomCardLayout
                   ? (cardPillHover.containsMouse ? "#1b332e" : "#152723")
                   : (cardPillHover.containsMouse ? "#262630" : "#16161b")
            border.color: hasCustomCardLayout ? "#2c5a4f" : "#2c2c36"
            border.width: 1
            Behavior on color { ColorAnimation { duration: 100 } }

            RowLayout {
                id: cardPillInnerRow
                anchors.centerIn: parent
                spacing: 5

                Image {
                    source: "qrc:/fohmedia/icons/slide-cards.svg"
                    sourceSize: Qt.size(11, 11)
                    width: 11; height: 11
                    opacity: slideCardLayoutPill.hasCustomCardLayout ? 0.85 : 0.55
                }
                Label {
                    text: "Slide Cards"
                    font.pixelSize: 10
                    font.bold: true
                    color: slideCardLayoutPill.hasCustomCardLayout ? "#9ea1b0" : "#808394"
                }
                Label {
                    text: "\u00B7"
                    font.pixelSize: 10
                    color: "#5c5e6c"
                }
                Label {
                    text: slideCardLayoutPill.hasCustomCardLayout
                          ? slideCardLayoutPill.customCardLayout
                          : "Audience"
                    font.pixelSize: 11
                    font.bold: true
                    color: slideCardLayoutPill.hasCustomCardLayout ? "#6ee7b7" : "#8e91a2"
                }
            }

            MouseArea {
                id: cardPillHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: servicesView.openDisplayLayoutsDialog()
            }

            FohToolTip {
                visible: cardPillHover.containsMouse
                text: slideCardLayoutPill.hasCustomCardLayout
                      ? ("Slide Cards Layout: " + slideCardLayoutPill.customCardLayout + " (click to configure)")
                      : "Slide Cards Layout: Follow Audience (click to configure)"
            }
        }

        Rectangle {
            visible: pillsBarRoot.showSlidersButton
            width: 1
            height: 16
            color: "#343440"
            Layout.alignment: Qt.AlignVCenter
            Layout.leftMargin: 2
            Layout.rightMargin: 2
        }

        FohIconButton {
            id: openDisplayLayoutsBtn
            visible: pillsBarRoot.showSlidersButton
            iconName: "sliders"
            iconSize: 15
            implicitWidth: 28
            implicitHeight: 28
            tooltipText: "Display Layouts & Media"
            onClicked: servicesView.openDisplayLayoutsDialog()
        }
    }

    readonly property bool hasOpenDialog:
        (newServiceDialogLoader.item ? newServiceDialogLoader.item.visible : false) ||
        newBlankDeckDialog.visible ||
        (loadLyricsDialogLoader.item ? loadLyricsDialogLoader.item.visible : false) ||
        (loadServiceDialogLoader.item ? loadServiceDialogLoader.item.visible : false) ||
        removeServicesDialog.visible ||
        confirmRemoveServiceDialog.visible ||
        confirmRemoveDeckDialog.visible ||
        renameDialog.visible ||
        cloneDialog.visible ||
        (componentConflictDialogLoader.item ? componentConflictDialogLoader.item.visible : false) ||
        (displayLayoutsDialogLoader.item ? displayLayoutsDialogLoader.item.anyPopupOpen : false) ||
        deleteTimerDialog.visible ||
        serviceFileDialog.visible ||
        window.hasGlobalDialog

    readonly property bool shortcutsEnabled:
        servicesView.visible && !window.isEditingText() && !hasOpenDialog

    onHasOpenDialogChanged: {
        if (!hasOpenDialog && servicesView.visible) {
            Qt.callLater(servicesView.forceSlideGridFocus)
        }
    }

    function applyComponentChange(slideIdx, targetComp) {
        const prevContentY = slideGrid.contentY
        AppContext.slideDeckModel.splitComponentGroup(slideIdx, targetComp)
        const targetIdx = AppContext.slideDeckModel.selectedSlideIndex
        if (targetIdx >= 0 && slideGrid.currentIndex !== targetIdx) {
            slideGrid.currentIndex = targetIdx
        }
        const maxScrollY = Math.max(0, slideGrid.contentHeight - slideGrid.height)
        const clampedY = Math.max(0, Math.min(prevContentY, maxScrollY))
        if (Math.abs(slideGrid.contentY - clampedY) > 0.5) {
            slideGrid.contentY = clampedY
        }
        Qt.callLater(servicesView.forceSlideGridFocus)
    }

    function requestChangeComponent(slideIdx, targetComp) {
        if (slideIdx < 0 || !targetComp || targetComp === "") return
        let check = AppContext.slideDeckModel.checkComponentAssignment(slideIdx, targetComp)
        if (!check || check.status === "noop") {
            return
        }
        if (check.status === "conflict") {
            componentConflictDialogLoader.active = true
            if (componentConflictDialogLoader.item) {
                let dlg = componentConflictDialogLoader.item
                dlg.targetSlideIndex = slideIdx
                dlg.oldComponent = check.oldComponent || ""
                dlg.newComponent = check.newComponent || targetComp
                dlg.currentPreview = check.currentPreview || ""
                dlg.existingPreview = check.existingPreview || ""
                dlg.currentSlideCount = check.currentSlideCount || 1
                dlg.existingSlideCount = check.existingSlideCount || 1
                dlg.open()
            }
            return
        }
        servicesView.applyComponentChange(slideIdx, targetComp)
    }

    function openNewServiceDialog() {
        if (!newServiceDialogLoader.active) {
            newServiceDialogLoader.active = true
        } else if (newServiceDialogLoader.item) {
            newServiceDialogLoader.item.open()
        }
    }

    function openAddImageDeckDialog() {
        newBlankDeckDialog.open()
    }

    function openAddLyricsDialog() {
        if (!loadLyricsDialogLoader.active) {
            loadLyricsDialogLoader.active = true
        } else if (loadLyricsDialogLoader.item) {
            loadLyricsDialogLoader.item.open()
        }
    }

    function openLoadServiceDialog() {
        if (!loadServiceDialogLoader.active) {
            loadServiceDialogLoader.active = true
        } else if (loadServiceDialogLoader.item) {
            loadServiceDialogLoader.item.open()
        }
    }

    function openDisplayLayoutsDialog() {
        if (!displayLayoutsDialogLoader.active) {
            displayLayoutsDialogLoader.active = true
        } else if (displayLayoutsDialogLoader.item) {
            displayLayoutsDialogLoader.item.open()
        }
    }

    function toggleEditArrangement() {
        servicesView.isEditingArrangement = !servicesView.isEditingArrangement
        if (servicesView.isEditingArrangement) {
            if (slideGrid.currentIndex < 0 && slideGrid.count > 0) {
                slideGrid.currentIndex = 0
            }
            servicesView.forceSlideGridFocus()
        } else {
            servicesView.forceSlideGridFocus()
            AppContext.slideDeckModel.saveAllEdits()
            if (AppContext.displayEngine) {
                let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                if (liveIndex >= 0 && liveIndex < AppContext.slideDeckModel.rowCount()) {
                    slideGrid.currentIndex = liveIndex
                    AppContext.slideDeckModel.selectedSlideIndex = liveIndex
                    let cols = Math.max(1, Math.floor(slideGrid.width / slideGrid.cellWidth))
                    let lookAheadIndex = Math.min(AppContext.slideDeckModel.rowCount() - 1, liveIndex + cols)
                    if (lookAheadIndex >= 0) slideGrid.positionViewAtIndex(lookAheadIndex, GridView.Contain)
                    slideGrid.positionViewAtIndex(liveIndex, GridView.Contain)
                }
            }
        }
    }

    function openCloneArrangementDialog() {
        if (AppContext.slideDeckModel.deck && AppContext.slideDeckModel.deck.activeArrangementName) {
            cloneDialog.sourceName = AppContext.slideDeckModel.deck.activeArrangementName
            var prefix = servicesView.getArrangementPrefix()
            if (prefix) {
                cloneDialog.nameInput = prefix
            } else {
                cloneDialog.nameInput = cloneDialog.sourceName + " (Copy)"
            }
            cloneDialog.open()
        }
    }

    function openRenameArrangementDialog() {
        if (AppContext.slideDeckModel.deck && AppContext.slideDeckModel.deck.activeArrangementName) {
            renameDialog.sourceName = AppContext.slideDeckModel.deck.activeArrangementName
            renameDialog.nameInput = renameDialog.sourceName
            renameDialog.open()
        }
    }

    // Keyboard shortcuts (Ctrl maps to Cmd on macOS; Ctrl+Alt maps to Cmd+Opt on macOS)
    Shortcut {
        sequence: "Ctrl+N"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openNewServiceDialog()
    }
    Shortcut {
        sequence: "Ctrl+I"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openAddImageDeckDialog()
    }
    Shortcut {
        sequence: "Ctrl+D"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openAddLyricsDialog()
    }
    Shortcut {
        sequence: "Ctrl+S"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openLoadServiceDialog()
    }
    Shortcut {
        sequence: "Ctrl+Down"
        enabled: servicesView.shortcutsEnabled
        onActivated: {
            AppContext.showModel.selectNextDeck()
            servicesView.forceSlideGridFocus()
        }
    }
    Shortcut {
        sequence: "Ctrl+Up"
        enabled: servicesView.shortcutsEnabled
        onActivated: {
            AppContext.showModel.selectPreviousDeck()
            servicesView.forceSlideGridFocus()
        }
    }
    Shortcut {
        sequence: "Ctrl+E"
        autoRepeat: false
        enabled: servicesView.visible && !servicesView.hasOpenDialog && (!window.isEditingText() || servicesView.isEditingArrangement)
        onActivated: servicesView.toggleEditArrangement()
    }
    Shortcut {
        sequence: "Ctrl+C"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openCloneArrangementDialog()
    }
    Shortcut {
        sequence: "Ctrl+R"
        autoRepeat: false
        enabled: servicesView.shortcutsEnabled
        onActivated: servicesView.openRenameArrangementDialog()
    }

    function advanceSlide() {
        slideGrid.advanceSlide();
    }

    function reverseSlide() {
        slideGrid.reverseSlide();
    }

    function forceSlideGridFocus() {
        slideGrid.forceActiveFocus();
    }

    function getArrangementPrefix() {
        if (!AppContext.settingsManager.arrangementPrefixEnabled) return "";
        var tmpl = AppContext.settingsManager.arrangementPrefix;
        if (!tmpl) return "";
        var d = AppContext.showModel.activeShow ? AppContext.showModel.activeShow.serviceDate : new Date();
        var leader = AppContext.showModel.activeShow ? AppContext.showModel.activeShow.leaderName : "";
        var yyyy = Qt.formatDate(d, "yyyy");
        var mm = Qt.formatDate(d, "MM");
        var dd = Qt.formatDate(d, "dd");
        var res = tmpl.replace("<YYYY>", yyyy).replace("<MM>", mm).replace("<DD>", dd).replace("<LEADER-NAME>", leader);
        var trimmed = res.trim();
        return trimmed ? (trimmed + " ") : "";
    }

    Connections {
        target: AppContext.displayEngine
        function onIsRunningChanged() {
            if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
                slideGrid.forceActiveFocus();
            }
        }
    }


    Timer {
        id: autoSaveTimer
        interval: 200
        repeat: false
        onTriggered: {
            if (AppContext.slideDeckModel.deck) AppContext.slideDeckModel.saveDeck();
        }
    }

    Component.onDestruction: {
        if (AppContext.slideDeckModel) {
            AppContext.slideDeckModel.editingArrangement = false
        }
        if (autoSaveTimer.running) {
            autoSaveTimer.stop()
            if (AppContext.slideDeckModel.deck) AppContext.slideDeckModel.saveDeck()
        }
    }
    
    function triggerAutoSave() {
        autoSaveTimer.restart();
    }

    Connections {
        target: AppContext.arrangementModel
        function onSequenceChanged() {
            servicesView.triggerAutoSave()
        }
    }

    // Left Panel - Arrangement / Playlist View
    Rectangle {
        id: leftPanelRect
        SplitView.preferredWidth: 250
        SplitView.minimumWidth: 150
        color: palette.base

        ColumnLayout {
            id: leftPanel
            anchors.fill: parent
            anchors.margins: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    FohIconButton {
                        iconName: "service-new"
                        tooltipText: "New Service"
                        tooltipShortcut: "Ctrl+N"
                        onClicked: servicesView.openNewServiceDialog()
                    }
                    FohIconButton {
                        iconName: "image-plus"
                        tooltipText: "Add Media Deck"
                        tooltipShortcut: "Ctrl+I"
                        onClicked: servicesView.openAddImageDeckDialog()
                    }
                    FohIconButton {
                        iconName: "music-plus"
                        tooltipText: "Add Slide Deck"
                        tooltipShortcut: "Ctrl+D"
                        onClicked: servicesView.openAddLyricsDialog()
                    }
                    FohIconButton {
                        iconName: "folder-open"
                        tooltipText: "Load Service"
                        tooltipShortcut: "Ctrl+S"
                        onClicked: servicesView.openLoadServiceDialog()
                    }
                    FohIconButton {
                        iconName: "file-import"
                        tooltipText: "Import Service"
                        onClicked: serviceFileDialog.open()
                    }
                    Item { Layout.fillWidth: true }
                    FohIconButton {
                        iconName: "trash"
                        destructive: true
                        tooltipText: "Remove Services"
                        onClicked: removeServicesDialog.open()
                    }
                }

                // The show title field has been removed and replaced by section headers in the list view.
            }

            // File Dialog for loading a service
            FileDialog {
                id: serviceFileDialog
                title: "Open Service File"
                nameFilters: ["FOHMedia Service Files (*.fohs *.yaml)"]
                onAccepted: {
                    AppContext.showModel.importShow(serviceFileDialog.selectedFile)
                }
            }

            Loader {
                id: loadServiceDialogLoader
                visible: false
                active: false
                onLoaded: if (item) item.open()
                sourceComponent: Component {
                    FohDialog {
                        id: loadServiceDialog
                        title: "Load Service"
                        subtitle: "Open a saved service schedule"
                        iconName: "folder-open"
                        acceptText: ""
                        rejectText: "Cancel"
                        footerHint: "↑↓ Navigate · Enter to open"
                        contentMargins: 18
                        width: 460
                        height: 560

                        property var allShows: []
                        property var filteredShows: []

                        onOpened: {
                            allShows = AppContext.showModel.getAvailableShows()
                            searchInput.text = ""
                            filterShows()
                            loadServiceList.currentIndex = -1
                            Qt.callLater(function() {
                                searchInput.forceActiveFocus()
                            })
                        }

                        function filterShows() {
                            let term = searchInput.text.toLowerCase().trim()
                            if (term === "") {
                                filteredShows = allShows
                            } else {
                                filteredShows = allShows.filter(s => s.title.toLowerCase().includes(term))
                            }
                        }

                        contentItem: ColumnLayout {
                            spacing: 12

                            FohTextField {
                                id: searchInput
                                Layout.fillWidth: true
                                leadingIcon: "search"
                                clearable: true
                                placeholderText: "Search services..."
                                onTextChanged: {
                                    loadServiceDialog.filterShows()
                                    loadServiceList.currentIndex = -1
                                }
                                Keys.onUpPressed: (event) => {
                                    if (loadServiceList.currentIndex > 0) loadServiceList.currentIndex--
                                    else if (loadServiceList.currentIndex === -1 && loadServiceList.count > 0) loadServiceList.currentIndex = loadServiceList.count - 1
                                    if (loadServiceList.currentIndex >= 0) loadServiceList.positionViewAtIndex(loadServiceList.currentIndex, ListView.Contain)
                                    event.accepted = true
                                }
                                Keys.onDownPressed: (event) => {
                                    if (loadServiceList.currentIndex < loadServiceList.count - 1) loadServiceList.currentIndex++
                                    else if (loadServiceList.currentIndex === -1 && loadServiceList.count > 0) loadServiceList.currentIndex = 0
                                    if (loadServiceList.currentIndex >= 0) loadServiceList.positionViewAtIndex(loadServiceList.currentIndex, ListView.Contain)
                                    event.accepted = true
                                }
                                Keys.onReturnPressed: (event) => {
                                    let targetData = null;
                                    if (loadServiceList.currentIndex >= 0 && loadServiceList.currentIndex < loadServiceList.count) {
                                        targetData = loadServiceDialog.filteredShows[loadServiceList.currentIndex];
                                    } else if (loadServiceList.count === 1) {
                                        targetData = loadServiceDialog.filteredShows[0];
                                    }

                                    if (targetData) {
                                        AppContext.showModel.loadShow(targetData.path)
                                        loadServiceDialog.close()
                                        slideGrid.currentIndex = 0
                                        AppContext.displayEngine.jumpToSlide(0)
                                    }
                                    event.accepted = true
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 8
                                color: "#15151a"
                                border.width: 1
                                border.color: "#2b2b36"
                                clip: true

                                ListView {
                                    id: loadServiceList
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    model: loadServiceDialog.filteredShows
                                    clip: true
                                    spacing: 0
                                    currentIndex: -1

                                    ScrollBar.vertical: ScrollBar {
                                        id: loadServiceScrollBar
                                        policy: ScrollBar.AsNeeded
                                        width: 8
                                        hoverEnabled: true
                                        active: loadServiceList.moving || hovered || pressed

                                        contentItem: Rectangle {
                                            implicitWidth: 5
                                            radius: width / 2
                                            color: loadServiceScrollBar.pressed ? palette.highlight : (loadServiceScrollBar.hovered ? "#888a96" : "#525460")
                                            opacity: loadServiceScrollBar.active ? 0.85 : (loadServiceScrollBar.size < 1.0 ? 0.38 : 0.0)
                                            Behavior on opacity { NumberAnimation { duration: 180 } }
                                        }
                                        background: Rectangle {
                                            implicitWidth: 8
                                            color: "transparent"
                                        }
                                    }

                                    delegate: AbstractButton {
                                        id: serviceRowBtn
                                        width: ListView.view.width - (loadServiceScrollBar.size < 1.0 ? 10 : 0)
                                        implicitHeight: 40
                                        focusPolicy: Qt.NoFocus
                                        padding: 0
                                        property bool isCurrent: ListView.isCurrentItem

                                        onClicked: {
                                            AppContext.showModel.loadShow(modelData.path)
                                            loadServiceDialog.close()
                                            slideGrid.currentIndex = 0
                                            AppContext.displayEngine.jumpToSlide(0)
                                        }

                                        background: Item {
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.topMargin: 1
                                                anchors.bottomMargin: 2
                                                radius: 6
                                                color: serviceRowBtn.isCurrent
                                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                       : (serviceRowBtn.down ? "#2a2a35" : (serviceRowBtn.hovered ? "#22222c" : "transparent"))
                                                border.width: serviceRowBtn.isCurrent ? 1 : 0
                                                border.color: serviceRowBtn.isCurrent ? palette.highlight : "transparent"
                                            }
                                        }

                                        contentItem: Item {
                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 12
                                                anchors.rightMargin: 12
                                                spacing: 10

                                                Rectangle {
                                                    Layout.preferredWidth: 6
                                                    Layout.preferredHeight: 6
                                                    radius: 3
                                                    color: serviceRowBtn.isCurrent || serviceRowBtn.hovered
                                                           ? palette.highlight
                                                           : "#3d3f4d"
                                                }

                                                Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.title
                                                    font.pixelSize: 13
                                                    font.bold: serviceRowBtn.isCurrent
                                                    color: serviceRowBtn.isCurrent || serviceRowBtn.hovered ? "#ffffff" : "#d4d6e0"
                                                    elide: Text.ElideRight
                                                }

                                                Label {
                                                    visible: serviceRowBtn.isCurrent || serviceRowBtn.hovered
                                                    text: "Open"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    color: palette.highlight
                                                }
                                            }
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: loadServiceList.count === 0
                                    text: searchInput.text.trim() !== "" ? "No matching services found" : "No saved services yet"
                                    font.pixelSize: 12
                                    color: "#6b6d7c"
                                }
                            }
                        }
                    }
                }
            }
            
            Loader {
                id: newServiceDialogLoader
                visible: false
                active: false
                onLoaded: if (item) item.open()
                sourceComponent: Component {
                    FohDialog {
                        id: newServiceDialog
                        title: "New Service"
                        subtitle: "Schedule a new worship service"
                        iconName: "service-new"
                        acceptText: "Create Service"
                        rejectText: "Cancel"
                        acceptEnabled: newServiceInput.text.trim() !== ""
                        width: 420

                        property bool hasManualName: false

                        function updateAutoName() {
                            if (!hasManualName) {
                                if (!AppContext.settingsManager.arrangementPrefixEnabled) return;
                                var tmpl = AppContext.settingsManager.arrangementPrefix;
                                if (!tmpl) return;
                                var d = newServiceDateInput.selectedDate;
                                var leader = newServiceLeaderCombo.currentText;
                                var yyyy = Qt.formatDate(d, "yyyy");
                                var mm = Qt.formatDate(d, "MM");
                                var dd = Qt.formatDate(d, "dd");
                                var res = tmpl.replace("<YYYY>", yyyy).replace("<MM>", mm).replace("<DD>", dd).replace("<LEADER-NAME>", leader);
                                newServiceInput.text = res.trim();
                            }
                        }

                        onOpened: {
                            newServiceInput.text = ""
                            hasManualName = false
                            updateAutoName()
                            Qt.callLater(function() {
                                newServiceInput.forceActiveFocus()
                                newServiceInput.selectAll()
                            })
                        }

                        onAccepted: {
                            if (newServiceInput.text.trim() !== "") {
                                var dateObj = newServiceDateInput.selectedDate;
                                var leader = newServiceLeaderCombo.currentText;
                                AppContext.showModel.newShowWithDetails(newServiceInput.text.trim(), dateObj, leader)
                                slideGrid.currentIndex = 0
                                AppContext.displayEngine.jumpToSlide(0)
                            }
                        }

                        contentItem: ColumnLayout {
                            spacing: 14

                            // Service Date
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    text: "SERVICE DATE"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: "#8e909e"
                                }

                                AbstractButton {
                                    id: newServiceDateInput
                                    Layout.fillWidth: true
                                    implicitHeight: 36
                                    focusPolicy: Qt.NoFocus
                                    padding: 0
                                    property var selectedDate: new Date()
                                    onSelectedDateChanged: newServiceDialog.updateAutoName()

                                    onClicked: datePopup.open()

                                    background: Rectangle {
                                        radius: 6
                                        color: newServiceDateInput.down ? "#1c1c24" : "#16161c"
                                        border.width: 1
                                        border.color: datePopup.visible
                                                      ? palette.highlight
                                                      : (newServiceDateInput.hovered ? "#424252" : "#2f2f3b")
                                        Behavior on border.color { ColorAnimation { duration: 100 } }
                                    }

                                    contentItem: Item {
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 11
                                            anchors.rightMargin: 12
                                            spacing: 10

                                            Image {
                                                source: "qrc:/fohmedia/icons/calendar.svg"
                                                sourceSize: Qt.size(15, 15)
                                                width: 15
                                                height: 15
                                                smooth: true
                                                opacity: newServiceDateInput.hovered || datePopup.visible ? 0.95 : 0.65
                                            }

                                            Label {
                                                text: Qt.formatDate(newServiceDateInput.selectedDate, "yyyy-MM-dd")
                                                font.pixelSize: 13
                                                font.family: AppContext.fixedFontFamily
                                                color: "#f0f1f6"
                                            }

                                            Item { Layout.fillWidth: true }

                                            Label {
                                                text: Qt.formatDate(newServiceDateInput.selectedDate, "ddd, MMM d")
                                                font.pixelSize: 11
                                                color: "#8a8c9b"
                                            }
                                        }
                                    }

                                    Popup {
                                        id: datePopup
                                        width: 316
                                        height: 360
                                        modal: true
                                        dim: true
                                        focus: true
                                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                                        parent: Overlay.overlay
                                        anchors.centerIn: parent
                                        padding: 14

                                        Overlay.modal: Rectangle { color: "#880b0c10" }

                                        background: Rectangle {
                                            color: "#1e1e25"
                                            border.color: "#3a3a48"
                                            border.width: 1
                                            radius: 10
                                        }

                                        contentItem: ColumnLayout {
                                            spacing: 10

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                AbstractButton {
                                                    id: prevMonthBtn
                                                    implicitWidth: 30
                                                    implicitHeight: 30
                                                    focusPolicy: Qt.NoFocus
                                                    padding: 0
                                                    onClicked: {
                                                        if (monthGrid.month === 0) {
                                                            monthGrid.month = 11
                                                            monthGrid.year--
                                                        } else {
                                                            monthGrid.month--
                                                        }
                                                    }
                                                    background: Rectangle {
                                                        radius: 6
                                                        color: prevMonthBtn.hovered ? "#2c2c37" : "#24242d"
                                                        border.width: 1
                                                        border.color: "#343442"
                                                    }
                                                    contentItem: Item {
                                                        Label {
                                                            anchors.centerIn: parent
                                                            text: "‹"
                                                            font.pixelSize: 16
                                                            font.bold: true
                                                            color: "#d8dae4"
                                                        }
                                                    }
                                                }

                                                Label {
                                                    text: monthGrid.title
                                                    Layout.fillWidth: true
                                                    horizontalAlignment: Text.AlignHCenter
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: "#f2f3f8"
                                                }

                                                AbstractButton {
                                                    id: nextMonthBtn
                                                    implicitWidth: 30
                                                    implicitHeight: 30
                                                    focusPolicy: Qt.NoFocus
                                                    padding: 0
                                                    onClicked: {
                                                        if (monthGrid.month === 11) {
                                                            monthGrid.month = 0
                                                            monthGrid.year++
                                                        } else {
                                                            monthGrid.month++
                                                        }
                                                    }
                                                    background: Rectangle {
                                                        radius: 6
                                                        color: nextMonthBtn.hovered ? "#2c2c37" : "#24242d"
                                                        border.width: 1
                                                        border.color: "#343442"
                                                    }
                                                    contentItem: Item {
                                                        Label {
                                                            anchors.centerIn: parent
                                                            text: "›"
                                                            font.pixelSize: 16
                                                            font.bold: true
                                                            color: "#d8dae4"
                                                        }
                                                    }
                                                }
                                            }

                                            DayOfWeekRow {
                                                locale: monthGrid.locale
                                                Layout.fillWidth: true
                                                delegate: Label {
                                                    text: shortName
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    color: "#7b7d8c"
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                            }

                                            MonthGrid {
                                                id: monthGrid
                                                month: newServiceDateInput.selectedDate.getMonth()
                                                year: newServiceDateInput.selectedDate.getFullYear()
                                                locale: Qt.locale()
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true

                                                delegate: Rectangle {
                                                    id: dayCell
                                                    property bool isSelected: Qt.formatDate(model.date, "yyyy-MM-dd") === Qt.formatDate(newServiceDateInput.selectedDate, "yyyy-MM-dd")
                                                    property bool isToday: Qt.formatDate(model.date, "yyyy-MM-dd") === Qt.formatDate(new Date(), "yyyy-MM-dd")
                                                    property bool inMonth: model.month === monthGrid.month
                                                    HoverHandler { id: dayHover }
                                                    radius: 6
                                                    color: isSelected
                                                           ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.26)
                                                           : (dayHover.hovered ? "#2a2a36" : "transparent")
                                                    border.width: isSelected || isToday ? 1 : 0
                                                    border.color: isSelected ? palette.highlight : (isToday ? "#4f5264" : "transparent")

                                                    Label {
                                                        anchors.centerIn: parent
                                                        text: model.day
                                                        font.pixelSize: 12
                                                        font.bold: dayCell.isSelected || dayCell.isToday
                                                        color: dayCell.isSelected
                                                               ? "#ffffff"
                                                               : (dayCell.inMonth ? "#e2e4ec" : "#505260")
                                                    }
                                                }

                                                onClicked: (date) => {
                                                    newServiceDateInput.selectedDate = date
                                                    datePopup.close()
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Item { Layout.fillWidth: true }
                                                AbstractButton {
                                                    id: todayPickBtn
                                                    implicitHeight: 26
                                                    implicitWidth: todayLbl.implicitWidth + 20
                                                    focusPolicy: Qt.NoFocus
                                                    padding: 0
                                                    onClicked: {
                                                        let now = new Date()
                                                        newServiceDateInput.selectedDate = now
                                                        monthGrid.month = now.getMonth()
                                                        monthGrid.year = now.getFullYear()
                                                        datePopup.close()
                                                    }
                                                    background: Rectangle {
                                                        radius: 5
                                                        color: todayPickBtn.hovered
                                                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.22)
                                                               : "#252530"
                                                        border.width: 1
                                                        border.color: todayPickBtn.hovered ? palette.highlight : "#353543"
                                                    }
                                                    contentItem: Item {
                                                        Label {
                                                            id: todayLbl
                                                            anchors.centerIn: parent
                                                            text: "Today"
                                                            font.pixelSize: 11
                                                            font.bold: true
                                                            color: todayPickBtn.hovered ? "#ffffff" : "#c8cad6"
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Service Leader
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    text: "SERVICE LEADER"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: "#8e909e"
                                }

                                ComboBox {
                                    id: newServiceLeaderCombo
                                    Layout.fillWidth: true
                                    implicitHeight: 36
                                    model: AppContext.settingsManager.leaderNames
                                    onCurrentTextChanged: newServiceDialog.updateAutoName()

                                    background: Rectangle {
                                        radius: 6
                                        color: "#16161c"
                                        border.width: 1
                                        border.color: newServiceLeaderCombo.activeFocus || newServiceLeaderCombo.pressed
                                                      ? palette.highlight
                                                      : (newServiceLeaderCombo.hovered ? "#424252" : "#2f2f3b")
                                    }
                                    contentItem: Label {
                                        leftPadding: 12
                                        rightPadding: 28
                                        text: newServiceLeaderCombo.displayText
                                        font.pixelSize: 13
                                        color: "#f0f1f6"
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                    }
                                }
                            }

                            // Service Name
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    text: "SERVICE NAME"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: "#8e909e"
                                }

                                FohTextField {
                                    id: newServiceInput
                                    Layout.fillWidth: true
                                    placeholderText: "e.g., Sunday Morning"
                                    onTextEdited: newServiceDialog.hasManualName = true
                                    onAccepted: if (newServiceDialog.acceptEnabled) newServiceDialog.accept()
                                }
                            }
                        }
                    }
                }
            }
            
            FohDialog {
                id: removeServicesDialog
                title: "Manage Services"
                subtitle: "Inspect included decks or permanently remove services"
                iconName: "trash"
                destructive: true
                acceptText: ""
                rejectText: "Done"
                contentMargins: 18
                width: 540
                height: 600

                property var allShows: []

                onOpened: {
                    allShows = AppContext.showModel.getShowsWithDecks()
                }

                contentItem: Rectangle {
                    radius: 8
                    color: "#15151a"
                    border.width: 1
                    border.color: "#2b2b36"
                    clip: true

                    ListView {
                        id: removeServicesList
                        anchors.fill: parent
                        anchors.margins: 8
                        model: removeServicesDialog.allShows
                        clip: true
                        spacing: 6

                        ScrollBar.vertical: ScrollBar {
                            id: removeServicesScrollBar
                            policy: ScrollBar.AsNeeded
                            width: 8
                            hoverEnabled: true
                            active: removeServicesList.moving || hovered || pressed

                            contentItem: Rectangle {
                                implicitWidth: 5
                                radius: width / 2
                                color: removeServicesScrollBar.pressed ? palette.highlight : (removeServicesScrollBar.hovered ? "#888a96" : "#525460")
                                opacity: removeServicesScrollBar.active ? 0.85 : (removeServicesScrollBar.size < 1.0 ? 0.38 : 0.0)
                                Behavior on opacity { NumberAnimation { duration: 180 } }
                            }
                            background: Rectangle {
                                implicitWidth: 8
                                color: "transparent"
                            }
                        }

                        delegate: Rectangle {
                            id: svcManageCard
                            width: ListView.view.width - (removeServicesScrollBar.size < 1.0 ? 10 : 0)
                            height: contentLayout.implicitHeight + 16
                            color: isHovered.hovered ? "#22222b" : "#1b1b22"
                            border.color: isExpanded ? "#3d3d4d" : "#2c2c38"
                            border.width: 1
                            radius: 7

                            property bool isExpanded: false

                            HoverHandler {
                                id: isHovered
                            }

                            ColumnLayout {
                                id: contentLayout
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 8
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    FohIconButton {
                                        iconName: "trash"
                                        iconSize: 15
                                        implicitWidth: 28
                                        implicitHeight: 28
                                        destructive: true
                                        normalColor: "#e07a7a"
                                        tooltipText: "Delete service"
                                        onClicked: {
                                            confirmRemoveServiceDialog.showPath = modelData.path
                                            confirmRemoveServiceDialog.showTitle = modelData.title
                                            confirmRemoveServiceDialog.open()
                                        }
                                    }

                                    Label {
                                        text: modelData.title
                                        font.bold: true
                                        font.pixelSize: 13
                                        color: "#eef0f6"
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        radius: 9
                                        color: "#252530"
                                        border.width: 1
                                        border.color: "#343442"
                                        implicitWidth: deckCountLbl.implicitWidth + 14
                                        implicitHeight: 20

                                        Label {
                                            id: deckCountLbl
                                            anchors.centerIn: parent
                                            text: modelData.decks.length + (modelData.decks.length === 1 ? " deck" : " decks")
                                            font.pixelSize: 10
                                            color: "#9a9cab"
                                        }
                                    }

                                    AbstractButton {
                                        id: expandSvcBtn
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        focusPolicy: Qt.NoFocus
                                        padding: 0
                                        onClicked: svcManageCard.isExpanded = !svcManageCard.isExpanded
                                        background: Rectangle {
                                            radius: 5
                                            color: expandSvcBtn.hovered ? "#2f2f3c" : "transparent"
                                        }
                                        contentItem: Item {
                                            Label {
                                                anchors.centerIn: parent
                                                text: svcManageCard.isExpanded ? "▴" : "▾"
                                                font.pixelSize: 12
                                                color: "#9a9cab"
                                            }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    visible: svcManageCard.isExpanded
                                    Layout.leftMargin: 38
                                    Layout.rightMargin: 8
                                    Layout.bottomMargin: 4
                                    spacing: 4

                                    Repeater {
                                        model: modelData.decks
                                        delegate: Label {
                                            text: "•  " + modelData
                                            color: "#c6c8d4"
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Label {
                                        text: "No slide decks in this service."
                                        visible: modelData.decks.length === 0
                                        color: "#6b6d7c"
                                        font.pixelSize: 12
                                        font.italic: true
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: removeServicesList.count === 0
                        text: "No saved services found"
                        font.pixelSize: 12
                        color: "#6b6d7c"
                    }
                }
            }
            
            FohDialog {
                id: confirmRemoveServiceDialog
                title: "Delete Service"
                subtitle: "This action cannot be undone"
                iconName: "trash"
                destructive: true
                acceptText: "Delete Service"
                rejectText: "Cancel"
                width: 420

                property string showPath: ""
                property string showTitle: ""

                onAccepted: {
                    AppContext.showModel.removeShow(showPath)
                    removeServicesDialog.allShows = AppContext.showModel.getShowsWithDecks()
                }

                contentItem: ColumnLayout {
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: "Are you sure you want to permanently delete this service?"
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#d8dae4"
                        lineHeight: 1.4
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: rmSvcNameLbl.implicitHeight + 16
                        radius: 6
                        color: "#15151a"
                        border.width: 1
                        border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                        Label {
                            id: rmSvcNameLbl
                            anchors.fill: parent
                            anchors.margins: 8
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            text: confirmRemoveServiceDialog.showTitle
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.bold: true
                            color: "#f2f3f8"
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            FohDialog {
                id: newBlankDeckDialog
                title: "New Media Deck"
                subtitle: "Create a new media deck in this service"
                iconName: "image-plus"
                acceptText: "Create Deck"
                rejectText: "Cancel"
                acceptEnabled: deckNameInput.text.trim() !== ""
                width: 400

                onOpened: {
                    deckNameInput.text = "Media"
                    Qt.callLater(function() {
                        deckNameInput.forceActiveFocus()
                        deckNameInput.selectAll()
                    })
                }

                onAccepted: {
                    AppContext.showModel.addBlankDeck(deckNameInput.text.trim())
                }

                contentItem: ColumnLayout {
                    spacing: 8

                    Label {
                        text: "DECK NAME"
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: "#8e909e"
                    }

                    FohTextField {
                        id: deckNameInput
                        Layout.fillWidth: true
                        placeholderText: "e.g., Announcements, Sermon Graphics"
                        onAccepted: {
                            if (newBlankDeckDialog.acceptEnabled) newBlankDeckDialog.accept()
                        }
                    }
                }
            }

            Loader {
                id: loadLyricsDialogLoader
                visible: false
                active: false
                onLoaded: if (item) item.open()
                sourceComponent: Component {
                    FohDialog {
                        id: loadLyricsDialog
                        title: "Add Slide Deck"
                        subtitle: "Click a deck or press Enter to add to service"
                        iconName: "music-plus"
                        acceptText: ""
                        rejectText: "Done"
                        footerHint: "↑↓ Navigate · Enter to add"
                        contentMargins: 18
                        width: 480
                        height: 580

                        property var allDecks: []
                        property var filteredDecks: []
                        property string deckFilter: "all" // "all" | "lyrics" | "images"

                        onOpened: {
                            deckFilter = "all"
                            allDecks = AppContext.showModel.getAvailableDecks()
                            lyricsSearchInput.text = ""
                            filterDecks()
                            loadLyricsList.currentIndex = -1
                            Qt.callLater(function() {
                                lyricsSearchInput.forceActiveFocus()
                            })
                        }

                        function filterDecks() {
                            let term = lyricsSearchInput.text.toLowerCase().trim()
                            filteredDecks = allDecks.filter(function(d) {
                                if (deckFilter === "images" && !d.isImageDeck) return false
                                if (deckFilter === "lyrics" && d.isImageDeck) return false
                                if (term !== "" && !d.title.toLowerCase().includes(term)) return false
                                return true
                            })
                        }

                        contentItem: ColumnLayout {
                            spacing: 12

                            // Filter Chips (All / Lyrics / Images) — matches Slide Decks view
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: [
                                        { key: "all", label: "All" },
                                        { key: "lyrics", label: "Lyrics" },
                                        { key: "images", label: "Images" }
                                    ]
                                    delegate: AbstractButton {
                                        id: dlgFilterChip
                                        Layout.fillWidth: true
                                        implicitHeight: 30
                                        focusPolicy: Qt.NoFocus
                                        padding: 0
                                        property bool isActive: loadLyricsDialog.deckFilter === modelData.key
                                        onClicked: {
                                            loadLyricsDialog.deckFilter = modelData.key
                                            loadLyricsDialog.filterDecks()
                                            loadLyricsList.currentIndex = -1
                                            lyricsSearchInput.forceActiveFocus()
                                        }
                                        background: Rectangle {
                                            radius: 6
                                            color: dlgFilterChip.isActive
                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.20)
                                                   : (dlgFilterChip.hovered ? "#272732" : "#191920")
                                            border.color: dlgFilterChip.isActive ? palette.highlight : "#30303c"
                                            border.width: 1
                                            Behavior on color { ColorAnimation { duration: 100 } }
                                        }
                                        contentItem: Item {
                                            Label {
                                                anchors.centerIn: parent
                                                text: modelData.label
                                                font.pixelSize: 12
                                                font.bold: dlgFilterChip.isActive
                                                color: dlgFilterChip.isActive ? "#ffffff" : "#9c9eac"
                                            }
                                        }
                                    }
                                }
                            }

                            FohTextField {
                                id: lyricsSearchInput
                                Layout.fillWidth: true
                                leadingIcon: "search"
                                clearable: true
                                placeholderText: "Search library..."
                                onTextChanged: {
                                    loadLyricsDialog.filterDecks()
                                    loadLyricsList.currentIndex = -1
                                }
                                Keys.onUpPressed: (event) => {
                                    if (loadLyricsList.currentIndex > 0) loadLyricsList.currentIndex--
                                    else if (loadLyricsList.currentIndex === -1 && loadLyricsList.count > 0) loadLyricsList.currentIndex = loadLyricsList.count - 1
                                    if (loadLyricsList.currentIndex >= 0) loadLyricsList.positionViewAtIndex(loadLyricsList.currentIndex, ListView.Contain)
                                    event.accepted = true
                                }
                                Keys.onDownPressed: (event) => {
                                    if (loadLyricsList.currentIndex < loadLyricsList.count - 1) loadLyricsList.currentIndex++
                                    else if (loadLyricsList.currentIndex === -1 && loadLyricsList.count > 0) loadLyricsList.currentIndex = 0
                                    if (loadLyricsList.currentIndex >= 0) loadLyricsList.positionViewAtIndex(loadLyricsList.currentIndex, ListView.Contain)
                                    event.accepted = true
                                }
                                function _activateSelectedDeck() {
                                    let targetData = null;
                                    if (loadLyricsList.currentIndex >= 0 && loadLyricsList.currentIndex < loadLyricsList.count) {
                                        targetData = loadLyricsDialog.filteredDecks[loadLyricsList.currentIndex];
                                    } else if (loadLyricsList.count === 1) {
                                        targetData = loadLyricsDialog.filteredDecks[0];
                                    }
                                    if (targetData) {
                                        AppContext.showModel.addDeck(targetData.path)
                                    }
                                }
                                Keys.onReturnPressed: (event) => {
                                    _activateSelectedDeck()
                                    event.accepted = true
                                }
                                Keys.onEnterPressed: (event) => {
                                    _activateSelectedDeck()
                                    event.accepted = true
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 8
                                color: "#15151a"
                                border.width: 1
                                border.color: "#2b2b36"
                                clip: true

                                ListView {
                                    id: loadLyricsList
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    model: loadLyricsDialog.filteredDecks
                                    clip: true
                                    spacing: 0
                                    currentIndex: -1
                                    onModelChanged: currentIndex = -1

                                    ScrollBar.vertical: ScrollBar {
                                        id: loadLyricsScrollBar
                                        policy: ScrollBar.AsNeeded
                                        width: 8
                                        hoverEnabled: true
                                        active: loadLyricsList.moving || hovered || pressed

                                        contentItem: Rectangle {
                                            implicitWidth: 5
                                            radius: width / 2
                                            color: loadLyricsScrollBar.pressed ? palette.highlight : (loadLyricsScrollBar.hovered ? "#888a96" : "#525460")
                                            opacity: loadLyricsScrollBar.active ? 0.85 : (loadLyricsScrollBar.size < 1.0 ? 0.38 : 0.0)
                                            Behavior on opacity { NumberAnimation { duration: 180 } }
                                        }
                                        background: Rectangle {
                                            implicitWidth: 8
                                            color: "transparent"
                                        }
                                    }

                                    delegate: AbstractButton {
                                        id: deckRowBtn
                                        width: ListView.view.width - (loadLyricsScrollBar.size < 1.0 ? 10 : 0)
                                        implicitHeight: 39
                                        focusPolicy: Qt.NoFocus
                                        padding: 0
                                        property bool isCurrent: ListView.isCurrentItem

                                        onClicked: {
                                            AppContext.showModel.addDeck(modelData.path)
                                        }

                                        background: Item {
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.topMargin: 1
                                                anchors.bottomMargin: 2
                                                radius: 6
                                                color: deckRowBtn.isCurrent
                                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                       : (deckRowBtn.down ? "#2a2a35" : (deckRowBtn.hovered ? "#22222c" : "transparent"))
                                                border.width: deckRowBtn.isCurrent ? 1 : 0
                                                border.color: deckRowBtn.isCurrent ? palette.highlight : "transparent"
                                            }
                                        }

                                        contentItem: Item {
                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 12
                                                anchors.rightMargin: 10
                                                spacing: 8

                                                Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.title
                                                    font.pixelSize: 13
                                                    font.bold: deckRowBtn.isCurrent
                                                    color: deckRowBtn.isCurrent || deckRowBtn.hovered ? "#ffffff" : "#d4d6e0"
                                                    elide: Text.ElideRight
                                                }

                                                Rectangle {
                                                    visible: modelData.isImageDeck === true
                                                    radius: 4
                                                    color: "#163022"
                                                    border.color: "#22c55e"
                                                    border.width: 1
                                                    implicitWidth: dlgImgBadgeLbl.implicitWidth + 10
                                                    implicitHeight: 18
                                                    Label {
                                                        id: dlgImgBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: "IMG"
                                                        font.pixelSize: 9
                                                        font.bold: true
                                                        color: "#86efac"
                                                    }
                                                }

                                                Label {
                                                    visible: deckRowBtn.isCurrent || deckRowBtn.hovered
                                                    text: "+ Add"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    color: palette.highlight
                                                }
                                            }
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: loadLyricsList.count === 0
                                    text: lyricsSearchInput.text.trim() !== "" ? "No matching slide decks" : "Library is empty"
                                    font.pixelSize: 12
                                    color: "#6b6d7c"
                                }
                            }
                        }
                    }
                }
            }

            FohDialog {
                id: confirmRemoveDeckDialog
                title: "Remove Slide Deck"
                subtitle: "The deck remains saved in your library"
                iconName: "trash"
                destructive: true
                acceptText: "Remove"
                rejectText: "Cancel"
                width: 420

                property int indexToRemove: -1
                property string nameToRemove: ""

                contentItem: ColumnLayout {
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: "Remove this slide deck from the current service?"
                        wrapMode: Text.WordWrap
                        font.pixelSize: 13
                        color: "#d8dae4"
                        lineHeight: 1.4
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: rmDeckNameLbl.implicitHeight + 16
                        radius: 6
                        color: "#15151a"
                        border.width: 1
                        border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                        Label {
                            id: rmDeckNameLbl
                            anchors.fill: parent
                            anchors.margins: 8
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            text: confirmRemoveDeckDialog.nameToRemove
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.bold: true
                            color: "#f2f3f8"
                            elide: Text.ElideRight
                        }
                    }
                }

                onAccepted: {
                    if (indexToRemove >= 0) {
                        AppContext.showModel.removeDeck(indexToRemove)
                        indexToRemove = -1
                    }
                }
            }

            ScrollView {
                id: showScrollView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                
                ScrollBar.vertical: ScrollBar {
                    id: showScrollBar
                    policy: ScrollBar.AsNeeded
                    width: 8
                    hoverEnabled: true
                    active: hovered || pressed

                    contentItem: Rectangle {
                        implicitWidth: 6
                        radius: width / 2
                        color: showScrollBar.pressed ? palette.highlight : (showScrollBar.hovered ? "#888888" : "#555555")
                        opacity: showScrollBar.active ? 0.8 : (showScrollBar.size < 1.0 ? 0.35 : 0.0)
                        Behavior on opacity { NumberAnimation { duration: 200 } }
                    }
                    background: Rectangle {
                        implicitWidth: 8
                        color: "transparent"
                    }
                }

                Column {
                    id: showsContainer
                    width: showScrollView.availableWidth
                    spacing: 12

                    Repeater {
                        id: showSectionsRepeater
                        model: AppContext.showModel.shows

                        delegate: Column {
                            id: showSection
                            width: showsContainer.width
                            spacing: 4

                            property var showObj: modelData

                            // Section Header (Fixed and static above the decks)
                            Rectangle {
                                id: sectionHeader
                                width: parent.width
                                height: 40
                                color: "transparent"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 4

                                    TextField {
                                        id: sectionTitleField
                                        text: showObj ? showObj.name : ""
                                        font.bold: true
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                                        Layout.fillWidth: true
                                        padding: 4
                                        leftPadding: 2

                                        background: Rectangle {
                                            color: sectionTitleField.activeFocus ? "#333333" : "transparent"
                                            radius: 4
                                        }

                                        readOnly: !activeFocus
                                        selectByMouse: activeFocus

                                        onEditingFinished: {
                                            if (showObj && text.trim() !== "" && text.trim() !== showObj.name) {
                                                AppContext.showModel.renameShow(showObj.name, text.trim());
                                            } else if (showObj) {
                                                text = Qt.binding(() => showObj.name);
                                            }
                                            focus = false;
                                        }

                                        Keys.onEscapePressed: {
                                            if (showObj) text = Qt.binding(() => showObj.name);
                                            focus = false;
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            acceptedButtons: Qt.LeftButton
                                            onDoubleClicked: {
                                                sectionTitleField.forceActiveFocus();
                                                sectionTitleField.selectAll();
                                            }
                                            onPressed: (mouse) => {
                                                if (!sectionTitleField.activeFocus) {
                                                    mouse.accepted = true;
                                                } else {
                                                    mouse.accepted = false;
                                                }
                                            }
                                        }
                                    }

                                    FohIconButton {
                                        iconName: "close"
                                        iconSize: 13
                                        implicitWidth: 24
                                        implicitHeight: 24
                                        tooltipText: "Unload Service"
                                        onClicked: {
                                            if (showObj) AppContext.showModel.unloadShow(showObj.name);
                                        }
                                    }
                                }
                            }

                            // Placeholder if empty show
                            Rectangle {
                                visible: showObj ? showObj.deckCount === 0 : true
                                width: parent.width
                                height: 32
                                color: "transparent"
                                Label {
                                    anchors.centerIn: parent
                                    text: "No slide decks in service."
                                    color: palette.mid
                                    font.pixelSize: 13
                                }
                            }

                            // The draggable deck list for this show
                            Column {
                                id: deckColumn
                                width: parent.width
                                spacing: 2

                                move: Transition {
                                    NumberAnimation { properties: "y"; duration: 250; easing.type: Easing.OutQuad }
                                }
                                add: Transition {
                                    NumberAnimation { properties: "y"; duration: 250; easing.type: Easing.OutQuad }
                                }

                                Repeater {
                                    id: deckRepeater
                                    model: showObj

                                    delegate: Item {
                                        id: deckCardContainer
                                        width: deckColumn.width
                                        height: 40

                                        property int itemFlatIndex: flatIndex
                                        property int itemDeckIndex: index
                                        property string itemDeckName: deckName
                                        property bool itemIsActive: isActive
                                        property bool itemHasBgVideo: hasBackgroundVideo

                                        Rectangle {
                                            id: deckCard
                                            width: deckCardContainer.width
                                            height: 40
                                            radius: 4
                                            color: deckCardContainer.itemIsActive ? palette.highlight : (deckMouseArea.containsMouse ? palette.midlight : "transparent")
                                            border.color: deckMouseArea.drag.active ? palette.highlight : (deckCardContainer.itemIsActive ? Qt.lighter(palette.highlight, 1.2) : "transparent")
                                            border.width: deckMouseArea.drag.active || deckCardContainer.itemIsActive ? 1 : 0
                                            z: deckMouseArea.drag.active ? 100 : 1
                                            opacity: deckMouseArea.drag.active ? 0.85 : 1.0

                                            Drag.active: deckMouseArea.drag.active
                                            Drag.supportedActions: Qt.MoveAction
                                            Drag.dragType: Drag.Internal
                                            Drag.source: deckCardContainer
                                            Drag.hotSpot.x: width / 2
                                            Drag.hotSpot.y: height / 2

                                            states: [
                                                State {
                                                    when: deckMouseArea.drag.active
                                                    ParentChange { target: deckCard; parent: leftPanelRect }
                                                }
                                            ]

                                            MouseArea {
                                                id: deckMouseArea
                                                anchors.fill: parent
                                                anchors.rightMargin: 36
                                                hoverEnabled: true
                                                drag.target: deckCard
                                                cursorShape: drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                                                onClicked: {
                                                    AppContext.showModel.setActiveIndex(deckCardContainer.itemFlatIndex);
                                                    servicesView.forceSlideGridFocus();
                                                }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                spacing: 10

                                                Image {
                                                    source: "qrc:/fohmedia/icons/grip-vertical.svg"
                                                    sourceSize: Qt.size(16, 16)
                                                    width: 16
                                                    height: 16
                                                    smooth: true
                                                    opacity: deckMouseArea.drag.active ? 1.0 : (deckCardContainer.itemIsActive ? 0.85 : 0.45)
                                                    Layout.alignment: Qt.AlignVCenter
                                                }

                                                Label {
                                                    text: deckCardContainer.itemDeckName
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    color: deckCardContainer.itemIsActive ? palette.highlightedText : palette.text
                                                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 14
                                                }

                                                Item {
                                                    width: 16
                                                    height: 16
                                                    visible: deckCardContainer.itemHasBgVideo
                                                    Layout.alignment: Qt.AlignVCenter

                                                    Image {
                                                        anchors.centerIn: parent
                                                        source: "qrc:/fohmedia/icons/video.svg"
                                                        sourceSize: Qt.size(15, 15)
                                                        width: 15
                                                        height: 15
                                                        smooth: true
                                                        opacity: deckCardContainer.itemIsActive ? 0.95 : 0.72
                                                    }

                                                    FohToolTip {
                                                        visible: bgVideoMouseArea.containsMouse
                                                        text: "Has Background Video"
                                                    }

                                                    MouseArea {
                                                        id: bgVideoMouseArea
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                    }
                                                }

                                                FohIconButton {
                                                    iconName: "trash"
                                                    iconSize: 14
                                                    implicitWidth: 26
                                                    implicitHeight: 26
                                                    destructive: true
                                                    normalColor: deckCardContainer.itemIsActive ? palette.highlightedText : "#9a9ca6"
                                                    hoverColor: deckCardContainer.itemIsActive ? "#ffffff" : "#f87171"
                                                    tooltipText: "Remove Slide Deck"
                                                    onClicked: {
                                                        confirmRemoveDeckDialog.indexToRemove = deckCardContainer.itemFlatIndex;
                                                        confirmRemoveDeckDialog.nameToRemove = deckCardContainer.itemDeckName;
                                                        confirmRemoveDeckDialog.open();
                                                    }
                                                }
                                            }
                                        }

                                        DropArea {
                                            id: deckDropArea
                                            anchors.fill: parent

                                            onPositionChanged: (drag) => {
                                                let sourceIsDeck = (drag.source && drag.source.itemDeckIndex !== undefined);
                                                if (sourceIsDeck) {
                                                    let fromIndex = drag.source.itemDeckIndex;
                                                    let targetIndex = drag.y < height / 2 ? index : index + 1;
                                                    if (fromIndex !== targetIndex) {
                                                        if (fromIndex < targetIndex) targetIndex--;
                                                        if (fromIndex !== targetIndex && showObj) {
                                                            showObj.moveDeck(fromIndex, targetIndex);
                                                            triggerAutoSave();
                                                        }
                                                    }
                                                }
                                            }

                                            onDropped: (drop) => {
                                                triggerAutoSave();
                                                drop.accept();
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Center Panel - Slide Deck Grid
    Rectangle {
        SplitView.fillWidth: true
        color: palette.window
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10

            Loader {
                id: displayLayoutsDialogLoader
                visible: false
                active: false
                onLoaded: if (item) item.open()
                sourceComponent: Component {
                    Item {
                        readonly property bool anyPopupOpen:
                            displayLayoutsDialog.visible ||
                            serviceDeckBgVideoDialog.visible ||
                            deleteServiceMappingDialog.visible

                        function open() {
                            displayLayoutsDialog.open()
                        }

                        FohDialog {
                            id: displayLayoutsDialog
                            title: "Display Layouts & Media"
                            subtitle: AppContext.slideDeckModel.deck
                                      ? ("Service deck: " + AppContext.slideDeckModel.deck.name)
                                      : "Assign display layouts for this slide deck in the service"
                            iconName: "monitor"
                            acceptText: "Done"
                            rejectText: ""
                            width: 520

                            readonly property var unmappedScreens: {
                                if (!displayLayoutsDialog.visible) return []
                                let mappings = AppContext.showModel.activeScreenLayoutMappings || []
                                let currentNames = mappings.map(function(m) { return m.screenName })
                                let allScreens = AppContext.screenModel.getScreenNames() || []
                                return allScreens.filter(function(s) { return currentNames.indexOf(s) === -1 })
                            }
                            readonly property string bgVideoPath:
                                (displayLayoutsDialog.visible && AppContext.slideDeckModel.deck && AppContext.slideDeckModel.deck.globalBackgroundMedia)
                                ? AppContext.slideDeckModel.deck.globalBackgroundMedia
                                : ""
                            readonly property bool bgFillFrame:
                                !(displayLayoutsDialog.visible && AppContext.slideDeckModel.deck) ||
                                AppContext.slideDeckModel.deck.globalBackgroundFitMode !== "fit"

                            function setBgFillFrame(fill) {
                                if (!AppContext.slideDeckModel.deck) return
                                let mode = fill ? "fill" : "fit"
                                if (AppContext.slideDeckModel.deck.globalBackgroundFitMode !== mode) {
                                    AppContext.slideDeckModel.deck.globalBackgroundFitMode = mode
                                    AppContext.showModel.saveActiveDeck()
                                }
                            }

                            onOpened: {
                                AppContext.showModel.notifyAvailableLayoutsChanged()
                            }

                            contentItem: ColumnLayout {
                                spacing: 12

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        text: "DISPLAY LAYOUTS (THIS SERVICE)"
                                        font.pixelSize: 10
                                        font.bold: true
                                        font.letterSpacing: 0.9
                                        color: "#9a9ca8"
                                        Layout.fillWidth: true
                                    }

                                    AbstractButton {
                                        id: dlgAddDisplayBtn
                                        enabled: displayLayoutsDialog.unmappedScreens.length > 0
                                        focusPolicy: Qt.NoFocus
                                        padding: 0
                                        implicitHeight: 26
                                        implicitWidth: dlgAddLayRow.implicitWidth + 16
                                        opacity: enabled ? 1.0 : 0.4
                                        onClicked: dlgAddScreenLayoutMenu.open()

                                        background: Rectangle {
                                            radius: 5
                                            color: dlgAddDisplayBtn.hovered ? "#2e2e38" : "#18181d"
                                            border.color: dlgAddDisplayBtn.hovered ? palette.highlight : "#32323c"
                                            border.width: 1
                                            Behavior on border.color { ColorAnimation { duration: 100 } }
                                        }
                                        contentItem: Item {
                                            RowLayout {
                                                id: dlgAddLayRow
                                                anchors.centerIn: parent
                                                spacing: 5
                                                Image {
                                                    source: "qrc:/fohmedia/icons/display-plus.svg"
                                                    sourceSize: Qt.size(13, 13)
                                                    width: 13; height: 13
                                                }
                                                Label {
                                                    text: "Add Display"
                                                    font.pixelSize: 11
                                                    color: "#d8dae4"
                                                }
                                            }
                                        }
                                        FohToolTip {
                                            visible: parent.hovered
                                            text: displayLayoutsDialog.unmappedScreens.length > 0
                                                  ? "Map an additional display layout for this service item"
                                                  : "All configured displays are already mapped"
                                        }

                                        Menu {
                                            id: dlgAddScreenLayoutMenu
                                            y: parent.height + 2

                                            Instantiator {
                                                model: displayLayoutsDialog.unmappedScreens
                                                onObjectAdded: function(index, object) { dlgAddScreenLayoutMenu.insertItem(index, object) }
                                                onObjectRemoved: function(index, object) { dlgAddScreenLayoutMenu.removeItem(object) }
                                                delegate: MenuItem {
                                                    text: modelData
                                                    onTriggered: {
                                                        AppContext.showModel.addActiveDeckScreenLayout(modelData, "Default")
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Repeater {
                                        model: displayLayoutsDialog.visible ? AppContext.showModel.activeScreenLayoutMappings : []

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Image {
                                                source: "qrc:/fohmedia/icons/monitor.svg"
                                                sourceSize: Qt.size(14, 14)
                                                width: 14; height: 14
                                                opacity: 0.7
                                            }

                                            Label {
                                                text: modelData.screenName
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#d4d6e0"
                                                Layout.preferredWidth: 100
                                                elide: Text.ElideRight
                                            }

                                            ComboBox {
                                                id: svcLayoutCombo
                                                Layout.fillWidth: true
                                                model: AppContext.showModel.availableLayouts
                                                onActivated: function(idx) {
                                                    let chosen = textAt(idx)
                                                    if (chosen !== "") {
                                                        AppContext.showModel.setActiveDeckScreenLayout(modelData.screenName, chosen)
                                                    }
                                                }
                                            }
                                            Binding {
                                                target: svcLayoutCombo
                                                property: "currentIndex"
                                                value: {
                                                    let list = AppContext.showModel.availableLayouts
                                                    if (!list || list.length === 0) return -1
                                                    let target = (modelData.layoutFile || "").replace(/\.fohl$/i, "")
                                                    let idx = list.indexOf(target)
                                                    if (idx >= 0) return idx
                                                    return list.indexOf(modelData.layoutFile || "")
                                                }
                                            }

                                            FohIconButton {
                                                iconName: "trash"
                                                iconSize: 14
                                                implicitWidth: 28
                                                implicitHeight: 28
                                                destructive: true
                                                visible: modelData.screenName !== "Audience" && modelData.screenName !== "Stage"
                                                tooltipText: "Remove layout mapping"
                                                onClicked: {
                                                    deleteServiceMappingDialog.screenName = modelData.screenName
                                                    deleteServiceMappingDialog.open()
                                                }
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 1
                                    color: "#2b2b34"
                                    Layout.topMargin: 2
                                }

                                // Slide Card Layout Override (stored per deck slot in this Show)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        text: "OPERATOR VIEW (THIS SERVICE)"
                                        font.pixelSize: 10
                                        font.bold: true
                                        font.letterSpacing: 0.9
                                        color: "#9a9ca8"
                                        Layout.fillWidth: true
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Image {
                                            source: "qrc:/fohmedia/icons/slide-cards.svg"
                                            sourceSize: Qt.size(14, 14)
                                            width: 14; height: 14
                                            opacity: 0.75
                                        }

                                        Label {
                                            text: "Slide Cards"
                                            font.pixelSize: 12
                                            font.bold: true
                                            color: "#d4d6e0"
                                            Layout.preferredWidth: 100
                                            elide: Text.ElideRight
                                        }

                                        ComboBox {
                                            id: svcSlideCardLayoutCombo
                                            Layout.fillWidth: true
                                            readonly property var cardLayoutOptions:
                                                ["Follow Audience"].concat(AppContext.showModel.availableSlideCardLayouts || [])
                                            model: cardLayoutOptions
                                            onActivated: function(idx) {
                                                if (idx <= 0) {
                                                    AppContext.showModel.setActiveDeckSlideCardLayout("")
                                                } else {
                                                    let chosen = textAt(idx)
                                                    AppContext.showModel.setActiveDeckSlideCardLayout(chosen)
                                                }
                                            }
                                        }
                                        Binding {
                                            target: svcSlideCardLayoutCombo
                                            property: "currentIndex"
                                            value: {
                                                let target = (AppContext.showModel.activeSlideCardLayout || "").replace(/\.fohl$/i, "")
                                                if (target === "") return 0
                                                let list = svcSlideCardLayoutCombo.cardLayoutOptions
                                                if (!list || list.length === 0) return 0
                                                let idx = list.indexOf(target)
                                                return idx >= 0 ? idx : 0
                                            }
                                        }

                                        FohIconButton {
                                            iconName: "reset"
                                            iconSize: 14
                                            implicitWidth: 28
                                            implicitHeight: 28
                                            visible: (AppContext.showModel.activeSlideCardLayout || "") !== ""
                                            tooltipText: "Reset to Follow Audience"
                                            onClicked: {
                                                AppContext.showModel.setActiveDeckSlideCardLayout("")
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 1
                                    color: "#2b2b34"
                                    Layout.topMargin: 2
                                }

                                // Background Video Picker Row (persisted on the library SlideDeck)
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Label {
                                        text: "Background"
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: "#b4b6c2"
                                        Layout.preferredWidth: 122
                                    }

                                    Rectangle {
                                        id: svcBgVideoChip
                                        Layout.fillWidth: true
                                        implicitHeight: 32
                                        radius: 6
                                        color: svcBgChipHover.containsMouse ? "#24242d" : "#18181d"
                                        border.color: displayLayoutsDialog.bgVideoPath !== ""
                                                      ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.5)
                                                      : (svcBgChipHover.containsMouse ? "#424452" : "#2d2d36")
                                        border.width: 1
                                        Behavior on color { ColorAnimation { duration: 100 } }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 9
                                            anchors.rightMargin: 4
                                            spacing: 7

                                            Image {
                                                source: "qrc:/fohmedia/icons/video.svg"
                                                sourceSize: Qt.size(14, 14)
                                                width: 14; height: 14
                                                opacity: displayLayoutsDialog.bgVideoPath !== "" ? 1.0 : 0.55
                                            }

                                            Label {
                                                text: displayLayoutsDialog.bgVideoPath !== ""
                                                      ? displayLayoutsDialog.bgVideoPath.split('/').pop()
                                                      : "None — click to choose video..."
                                                elide: Text.ElideMiddle
                                                Layout.fillWidth: true
                                                font.pixelSize: 12
                                                color: displayLayoutsDialog.bgVideoPath !== "" ? "#eceef4" : "#747684"
                                                font.italic: displayLayoutsDialog.bgVideoPath === ""
                                            }

                                            FohIconButton {
                                                id: svcClearBgVideoBtn
                                                iconName: "close"
                                                iconSize: 12
                                                implicitWidth: 24
                                                implicitHeight: 24
                                                destructive: true
                                                visible: displayLayoutsDialog.bgVideoPath !== ""
                                                tooltipText: "Remove Background Video"
                                                z: 2
                                                onClicked: {
                                                    if (AppContext.slideDeckModel.deck) {
                                                        AppContext.slideDeckModel.deck.globalBackgroundMedia = ""
                                                        AppContext.showModel.saveActiveDeck()
                                                    }
                                                }
                                            }
                                        }

                                        MouseArea {
                                            id: svcBgChipHover
                                            anchors.fill: parent
                                            anchors.rightMargin: svcClearBgVideoBtn.visible ? 30 : 0
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: serviceDeckBgVideoDialog.open()
                                        }

                                        FohToolTip {
                                            visible: svcBgChipHover.containsMouse && !svcClearBgVideoBtn.hovered
                                            text: displayLayoutsDialog.bgVideoPath !== ""
                                                  ? ("Change Background Video\nCurrent: " + displayLayoutsDialog.bgVideoPath)
                                                  : "Select Background Video"
                                        }
                                    }

                                    // Fit Centered vs Fill Frame slider switch
                                    Rectangle {
                                        id: svcBgFitFillBox
                                        implicitHeight: 32
                                        implicitWidth: svcBgFitFillRow.implicitWidth + 16
                                        radius: 6
                                        color: "#18181d"
                                        border.color: (svcBgFitLabelMouse.containsMouse || svcBgFillLabelMouse.containsMouse || svcBgFitFillSwitch.hovered)
                                                      ? "#424452"
                                                      : "#2d2d36"
                                        border.width: 1

                                        RowLayout {
                                            id: svcBgFitFillRow
                                            anchors.centerIn: parent
                                            spacing: 6

                                            Label {
                                                text: "Fit"
                                                font.pixelSize: 11
                                                font.bold: !displayLayoutsDialog.bgFillFrame
                                                color: !displayLayoutsDialog.bgFillFrame ? palette.highlight : "#7e808e"

                                                MouseArea {
                                                    id: svcBgFitLabelMouse
                                                    anchors.fill: parent
                                                    anchors.margins: -3
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: displayLayoutsDialog.setBgFillFrame(false)
                                                }
                                            }

                                            Switch {
                                                id: svcBgFitFillSwitch
                                                objectName: "svcBgFitFillSwitch"
                                                focusPolicy: Qt.NoFocus
                                                padding: 0
                                                implicitWidth: 34
                                                implicitHeight: 18
                                                checked: displayLayoutsDialog.bgFillFrame
                                                onToggled: displayLayoutsDialog.setBgFillFrame(checked)

                                                indicator: Rectangle {
                                                    implicitWidth: 34
                                                    implicitHeight: 18
                                                    anchors.centerIn: parent
                                                    radius: 9
                                                    color: svcBgFitFillSwitch.checked ? palette.highlight : "#3a3d4d"
                                                    border.color: svcBgFitFillSwitch.checked
                                                                  ? Qt.darker(palette.highlight, 1.2)
                                                                  : Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.55)
                                                    border.width: 1
                                                    Behavior on color { ColorAnimation { duration: 120 } }

                                                    Rectangle {
                                                        x: svcBgFitFillSwitch.checked ? parent.width - width - 2 : 2
                                                        y: 2
                                                        width: 14
                                                        height: 14
                                                        radius: 7
                                                        color: "#ffffff"

                                                        Behavior on x {
                                                            NumberAnimation { duration: 140; easing.type: Easing.OutQuad }
                                                        }
                                                    }
                                                }

                                                contentItem: Item {}
                                            }

                                            Label {
                                                text: "Fill"
                                                font.pixelSize: 11
                                                font.bold: displayLayoutsDialog.bgFillFrame
                                                color: displayLayoutsDialog.bgFillFrame ? palette.highlight : "#7e808e"

                                                MouseArea {
                                                    id: svcBgFillLabelMouse
                                                    anchors.fill: parent
                                                    anchors.margins: -3
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: displayLayoutsDialog.setBgFillFrame(true)
                                                }
                                            }
                                        }

                                        FohToolTip {
                                            visible: svcBgFitLabelMouse.containsMouse || svcBgFillLabelMouse.containsMouse || svcBgFitFillSwitch.hovered
                                            text: "Fill: Scale background video to fill frame (crops edges)\nFit: Fit entire background video centered inside frame"
                                        }
                                    }
                                }
                            }
                        }

                        MediaPickerDialog {
                            id: serviceDeckBgVideoDialog
                            mediaType: "all"
                            defaultTab: "video"
                            title: "Select Background Media"
                            onFileSelected: function(filePath, fileUrl) {
                                if (AppContext.slideDeckModel.deck) {
                                    AppContext.slideDeckModel.deck.globalBackgroundMedia = filePath
                                    AppContext.showModel.saveActiveDeck()
                                }
                            }
                        }

                        FohDialog {
                            id: deleteServiceMappingDialog
                            title: "Remove Screen Layout"
                            subtitle: "This display will revert to its default layout for this service item"
                            iconName: "trash"
                            destructive: true
                            acceptText: "Remove"
                            rejectText: "Cancel"
                            width: 420
                            property string screenName: ""

                            contentItem: ColumnLayout {
                                spacing: 10

                                Label {
                                    Layout.fillWidth: true
                                    text: "Remove the layout mapping for this display?"
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 13
                                    color: "#d8dae4"
                                    lineHeight: 1.4
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: rmSvcMapLbl.implicitHeight + 16
                                    radius: 6
                                    color: "#15151a"
                                    border.width: 1
                                    border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                                    Label {
                                        id: rmSvcMapLbl
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        text: deleteServiceMappingDialog.screenName
                                        textFormat: Text.PlainText
                                        font.pixelSize: 13
                                        font.bold: true
                                        color: "#f2f3f8"
                                        elide: Text.ElideRight
                                    }
                                }
                            }

                            onAccepted: {
                                AppContext.showModel.removeActiveDeckScreenLayout(deleteServiceMappingDialog.screenName)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.name : "Slide Deck"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                    font.bold: true
                }
                ComboBox {
                    id: arrangementCombo
                    Layout.preferredWidth: 200
                    model: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.arrangementNames : []
                    currentIndex: {
                        if (AppContext.slideDeckModel.deck && AppContext.slideDeckModel.deck.activeArrangementName) {
                            return model.indexOf(AppContext.slideDeckModel.deck.activeArrangementName)
                        }
                        return 0
                    }
                    onActivated: {
                        if (AppContext.slideDeckModel.deck) {
                            AppContext.slideDeckModel.deck.activeArrangementName = model[currentIndex]
                            servicesView.triggerAutoSave()
                        }
                    }
                }
                FohIconButton {
                    id: editArrangementBtn
                    iconName: "square-pen"
                    tooltipText: "Edit Arrangement"
                    tooltipShortcut: "Ctrl+E"
                    checkable: true
                    checked: servicesView.isEditingArrangement
                    onClicked: servicesView.toggleEditArrangement()
                }
                FohIconButton {
                    id: cloneArrangementBtn
                    iconName: "copy"
                    tooltipText: "Clone Arrangement"
                    tooltipShortcut: "Ctrl+C"
                    onClicked: servicesView.openCloneArrangementDialog()
                }
                FohIconButton {
                    id: renameArrangementBtn
                    iconName: "rename"
                    tooltipText: "Rename Arrangement"
                    tooltipShortcut: "Ctrl+R"
                    onClicked: servicesView.openRenameArrangementDialog()
                }

                Item { Layout.fillWidth: true }

                // Always show active Display & Slide Cards layout pills when Arrangement Editor is closed
                DeckLayoutPills {
                    id: collapsedLayoutPillsBar
                    visible: !servicesView.isEditingArrangement && AppContext.slideDeckModel.deck !== null
                    showSlidersButton: false
                }
            }

            // Editable Arrangement Editor (lazy-loaded only while editing arrangement)
            Loader {
                id: arrangementEditorLoader
                Layout.fillWidth: true
                Layout.preferredHeight: item ? item.implicitHeight : 0
                active: servicesView.isEditingArrangement
                visible: active
                sourceComponent: arrangementEditorComponent
            }

            Component {
                id: arrangementEditorComponent
                Rectangle {
                    id: arrangementGroup
                    implicitHeight: arrInnerCol.implicitHeight + 24
                radius: 8
                color: "#222226"
                border.color: "#303038"
                border.width: 1

                property bool isDraggingFromAvailable: false
                property bool isDraggingSequence: false

                // Compute insertion index when entering with a NEW component (not yet in model)
                function findNewInsertIndex(dropX, dropY) {
                    let pt = sequenceDropZone.mapToItem(sequenceFlow, dropX, dropY)
                    let n = sequenceRepeater.count
                    if (n === 0) return 0

                    let lastRowIdx = -1
                    for (let i = 0; i < n; i++) {
                        let item = sequenceRepeater.itemAt(i)
                        if (!item) continue
                        if (pt.y < item.y - 3) {
                            return i
                        }
                        if (pt.y >= item.y - 3 && pt.y <= item.y + item.height + 3) {
                            lastRowIdx = i
                            if (pt.x < item.x + item.width * 0.5) {
                                return i
                            }
                        }
                    }
                    if (lastRowIdx !== -1) return lastRowIdx + 1
                    return n
                }

                // Compute target index when moving an EXISTING item at fromIndex (with same-row hysteresis to prevent jitter)
                function findMoveTargetIndex(fromIndex, dropX, dropY) {
                    let pt = sequenceDropZone.mapToItem(sequenceFlow, dropX, dropY)
                    let n = sequenceRepeater.count
                    if (n <= 1 || fromIndex < 0 || fromIndex >= n) return fromIndex

                    let fromItem = sequenceRepeater.itemAt(fromIndex)
                    let rowMatched = false
                    let lastInRow = -1

                    for (let i = 0; i < n; i++) {
                        let item = sequenceRepeater.itemAt(i)
                        if (!item) continue

                        if (pt.y < item.y - 3) {
                            return i <= fromIndex ? i : Math.max(0, i - 1)
                        }

                        if (pt.y >= item.y - 3 && pt.y <= item.y + item.height + 3) {
                            rowMatched = true
                            lastInRow = i
                            if (i === fromIndex) continue

                            let sameRow = fromItem && Math.abs(item.y - fromItem.y) <= 8

                            if (pt.x >= item.x && pt.x <= item.x + item.width) {
                                if (sameRow) {
                                    if (i < fromIndex && pt.x < item.x + item.width * 0.65) return i
                                    if (i > fromIndex && pt.x > item.x + item.width * 0.35) return i
                                    return fromIndex
                                } else {
                                    if (pt.x < item.x + item.width * 0.5) {
                                        return i > fromIndex ? (i - 1) : i
                                    } else {
                                        return i > fromIndex ? i : Math.min(n - 1, i + 1)
                                    }
                                }
                            }
                            if (pt.x < item.x) {
                                return i < fromIndex ? i : Math.max(0, i - 1)
                            }
                        }
                    }

                    if (rowMatched && lastInRow !== -1) {
                        return lastInRow
                    }
                    return n - 1
                }

                ColumnLayout {
                    id: arrInnerCol
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: 12
                    spacing: 10

                    // Header Toolbar Row
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: "ARRANGEMENT EDITOR"
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: "#9a9ca8"
                        }

                        Rectangle {
                            width: 1
                            height: 16
                            color: "#343440"
                            Layout.alignment: Qt.AlignVCenter
                            Layout.leftMargin: 4
                            Layout.rightMargin: 4
                        }

                        FohIconButton {
                            id: insertSlideBtn
                            iconName: "plus"
                            iconSize: 15
                            implicitWidth: 28
                            implicitHeight: 28
                            tooltipText: "Insert Blank Slide"
                            onClicked: {
                                if (slideGrid.currentIndex >= 0) {
                                    AppContext.slideDeckModel.insertBlankSlideAfter(slideGrid.currentIndex)
                                }
                            }
                        }

                        FohIconButton {
                            id: removeSlideBtn
                            iconName: "trash"
                            iconSize: 15
                            implicitWidth: 28
                            implicitHeight: 28
                            destructive: true
                            tooltipText: "Remove Slide"
                            onClicked: {
                                if (slideGrid.currentIndex >= 0) {
                                    AppContext.slideDeckModel.removeSlideAndSave(slideGrid.currentIndex)
                                }
                            }
                        }

                        AbstractButton {
                            id: changeComponentBtn
                            focusPolicy: Qt.NoFocus
                            padding: 0
                            implicitHeight: 26
                            implicitWidth: chgCompRow.implicitWidth + 16
                            enabled: slideGrid.currentIndex >= 0
                            opacity: enabled ? 1.0 : 0.4
                            onClicked: {
                                changeCompInstantiator.model = AppContext.slideDeckModel.availableComponentNames
                                changeComponentMenu.open()
                            }

                            background: Rectangle {
                                radius: 5
                                color: changeComponentMenu.visible
                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                       : (changeComponentBtn.hovered ? "#2c2c36" : "#18181d")
                                border.color: changeComponentMenu.visible || changeComponentBtn.hovered
                                              ? palette.highlight
                                              : "#32323c"
                                border.width: 1
                                Behavior on border.color { ColorAnimation { duration: 100 } }
                            }

                            contentItem: Item {
                                RowLayout {
                                    id: chgCompRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Image {
                                        source: "qrc:/fohmedia/icons/component-tag-menu.svg"
                                        sourceSize: Qt.size(14, 14)
                                        width: 14; height: 14
                                    }
                                    Label {
                                        text: "Change Component"
                                        font.pixelSize: 11
                                        color: "#dce0ea"
                                    }
                                }
                            }

                            FohToolTip {
                                visible: parent.hovered
                                text: "Split into new component group"
                            }

                            Menu {
                                id: changeComponentMenu
                                y: changeComponentBtn.height + 2

                                Instantiator {
                                    id: changeCompInstantiator
                                    model: []
                                    onObjectAdded: function(index, object) {
                                        changeComponentMenu.insertItem(index, object)
                                    }
                                    onObjectRemoved: function(index, object) {
                                        changeComponentMenu.removeItem(object)
                                    }
                                    delegate: MenuItem {
                                        id: menuItem
                                        text: modelData
                                        contentItem: Row {
                                            spacing: 8
                                            Rectangle {
                                                width: 12
                                                height: 12
                                                radius: 2
                                                color: window.getComponentColor(modelData)
                                                border.color: "#222"
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                            Text {
                                                text: menuItem.text
                                                color: menuItem.enabled ? palette.text : palette.mid
                                                font: menuItem.font
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                        }
                                        onClicked: {
                                            changeComponentMenu.close()
                                            if (slideGrid.currentIndex >= 0) {
                                                servicesView.requestChangeComponent(slideGrid.currentIndex, modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Per-Show Screen & Slide Cards -> Layout Indicators + Popup Trigger
                        DeckLayoutPills {
                            id: editorLayoutPillsBar
                            showSlidersButton: true
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#2d2d36"
                    }

                    // ── AVAILABLE COMPONENTS PALETTE ─────────────────────────
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "AVAILABLE COMPONENTS"
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.8
                            color: "#8a8c98"
                            Layout.fillWidth: true
                        }
                        Label {
                            text: "Click to append or drag into sequence"
                            font.pixelSize: 10
                            color: "#686a78"
                        }
                    }

                    Flow {
                        id: availableFlow
                        Layout.fillWidth: true
                        spacing: 6

                        move: Transition {
                            NumberAnimation { properties: "x,y"; duration: 180; easing.type: Easing.OutCubic }
                        }
                        add: Transition {
                            NumberAnimation { properties: "x,y"; duration: 180; easing.type: Easing.OutCubic }
                        }

                        Repeater {
                            model: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.componentNames : []
                            delegate: Item {
                                id: availableWrapper
                                property string dragText: modelData
                                property bool isDragging: false
                                property bool dragMoved: false
                                readonly property color rawColor: window.getComponentColor(modelData)
                                readonly property bool isDarkColor: rawColor.hslLightness < 0.14
                                readonly property int calculatedWidth: availableLabel.implicitWidth + 28
                                width: calculatedWidth
                                height: 30

                                // Static source pill (dims cleanly as ghost while dragging)
                                Rectangle {
                                    id: staticAvailablePill
                                    anchors.fill: parent
                                    radius: 6
                                    color: availableWrapper.isDarkColor
                                           ? (availableMouseArea.containsMouse ? "#2c2e38" : "#22232b")
                                           : Qt.rgba(availableWrapper.rawColor.r, availableWrapper.rawColor.g, availableWrapper.rawColor.b,
                                                     availableMouseArea.containsMouse ? 0.34 : 0.22)
                                    border.color: availableWrapper.isDarkColor
                                                  ? (availableMouseArea.containsMouse ? "#6a6d7e" : "#484a58")
                                                  : Qt.rgba(availableWrapper.rawColor.r, availableWrapper.rawColor.g, availableWrapper.rawColor.b,
                                                            availableMouseArea.containsMouse ? 0.95 : 0.72)
                                    border.width: 1
                                    opacity: availableWrapper.isDragging ? 0.35 : 1.0
                                    Behavior on color { ColorAnimation { duration: 100 } }
                                    Behavior on opacity { NumberAnimation { duration: 100 } }

                                    Rectangle {
                                        width: 4
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 1
                                        topLeftRadius: 5
                                        bottomLeftRadius: 5
                                        color: availableWrapper.isDarkColor ? "#6a6d7e" : availableWrapper.rawColor
                                    }

                                    Label {
                                        id: availableLabel
                                        text: modelData
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left
                                        anchors.leftMargin: 13
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: "#f0f2f8"
                                    }
                                }

                                // Floating drag proxy (opaque elevated pill lifted cleanly above Arrangements)
                                Rectangle {
                                    id: availableDragProxy
                                    width: availableWrapper.calculatedWidth
                                    height: 30
                                    radius: 6
                                    visible: availableWrapper.isDragging
                                    scale: availableWrapper.isDragging ? 1.04 : 1.0
                                    z: 200
                                    color: "#1e2028"
                                    border.color: palette.highlight
                                    border.width: 1.5

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: 1.5
                                        radius: 4.5
                                        color: availableWrapper.isDarkColor
                                               ? "#2b2d38"
                                               : Qt.rgba(availableWrapper.rawColor.r, availableWrapper.rawColor.g, availableWrapper.rawColor.b, 0.34)
                                    }

                                    Rectangle {
                                        width: 4
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 1.5
                                        topLeftRadius: 4.5
                                        bottomLeftRadius: 4.5
                                        color: availableWrapper.isDarkColor ? "#8a8d9e" : availableWrapper.rawColor
                                    }

                                    Label {
                                        text: modelData
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left
                                        anchors.leftMargin: 13
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: "#ffffff"
                                    }

                                    Drag.active: availableWrapper.isDragging
                                    Drag.supportedActions: Qt.CopyAction
                                    Drag.dragType: Drag.Internal
                                    Drag.source: availableWrapper
                                    Drag.hotSpot.x: width / 2
                                    Drag.hotSpot.y: height / 2

                                    states: [
                                        State {
                                            when: availableWrapper.isDragging
                                            ParentChange { target: availableDragProxy; parent: arrangementGroup }
                                        }
                                    ]
                                }

                                MouseArea {
                                    id: availableMouseArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    drag.target: availableDragProxy
                                    drag.threshold: 6
                                    cursorShape: availableWrapper.isDragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                                    drag.onActiveChanged: {
                                        if (drag.active) {
                                            availableWrapper.dragMoved = true
                                            availableWrapper.isDragging = true
                                            arrangementGroup.isDraggingFromAvailable = true
                                        }
                                    }

                                    onPressed: {
                                        availableWrapper.dragMoved = false
                                        availableDragProxy.x = 0
                                        availableDragProxy.y = 0
                                    }

                                    onClicked: {
                                        if (!availableWrapper.dragMoved) {
                                            servicesView.triggerAutoSave()
                                            AppContext.arrangementModel.appendComponent(modelData)
                                        }
                                    }

                                    onReleased: {
                                        if (availableWrapper.isDragging) {
                                            availableDragProxy.Drag.drop()
                                            availableWrapper.isDragging = false
                                            arrangementGroup.isDraggingFromAvailable = false
                                            availableDragProxy.x = 0
                                            availableDragProxy.y = 0
                                            releaseCleanupTimer.restart()
                                        }
                                    }

                                    onCanceled: {
                                        availableWrapper.isDragging = false
                                        arrangementGroup.isDraggingFromAvailable = false
                                        availableDragProxy.x = 0
                                        availableDragProxy.y = 0
                                        releaseCleanupTimer.restart()
                                    }

                                    Timer {
                                        id: releaseCleanupTimer
                                        interval: 20
                                        onTriggered: {
                                            if (servicesView.activeInsertIndex !== -1) {
                                                AppContext.arrangementModel.removeComponent(servicesView.activeInsertIndex)
                                                servicesView.activeInsertIndex = -1
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ── CURRENT SEQUENCE DROP ZONE ───────────────────────────
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 8

                        Label {
                            text: "CURRENT SEQUENCE"
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.8
                            color: "#8a8c98"
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            radius: 9
                            color: "#18181d"
                            border.color: "#2e2e38"
                            border.width: 1
                            implicitHeight: 18
                            implicitWidth: seqCountLbl.implicitWidth + 12
                            Label {
                                id: seqCountLbl
                                anchors.centerIn: parent
                                text: sequenceRepeater.count + (sequenceRepeater.count === 1 ? " section" : " sections")
                                font.pixelSize: 10
                                color: "#9a9ca8"
                            }
                        }
                    }

                    // Recessed Studio Drop Container (single unified DropArea — zero flicker!)
                    Rectangle {
                        id: sequenceZoneFrame
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(180, Math.max(54, sequenceFlow.implicitHeight + 22))
                        radius: 7
                        readonly property bool highlightZone: sequenceDropZone.containsDrag || arrangementGroup.isDraggingSequence
                        color: highlightZone
                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.06)
                               : "#16161b"
                        border.color: highlightZone
                                      ? palette.highlight
                                      : "#2b2b34"
                        border.width: highlightZone ? 1.5 : 1
                        clip: true
                        Behavior on border.color { ColorAnimation { duration: 120 } }
                        Behavior on color { ColorAnimation { duration: 120 } }

                        DropArea {
                            id: sequenceDropZone
                            anchors.fill: parent

                            onEntered: (drag) => {
                                if (drag.source && drag.source.parent === availableFlow) {
                                    let text = drag.source.dragText
                                    if (servicesView.activeInsertIndex === -1 && text) {
                                        let idx = arrangementGroup.findNewInsertIndex(drag.x, drag.y)
                                        AppContext.arrangementModel.insertComponent(idx, text)
                                        servicesView.activeInsertIndex = idx
                                    }
                                }
                            }

                            onPositionChanged: (drag) => {
                                if (!drag.source) return
                                if (drag.source.parent === availableFlow) {
                                    let text = drag.source.dragText
                                    if (servicesView.activeInsertIndex === -1 && text) {
                                        let idx = arrangementGroup.findNewInsertIndex(drag.x, drag.y)
                                        AppContext.arrangementModel.insertComponent(idx, text)
                                        servicesView.activeInsertIndex = idx
                                    } else if (servicesView.activeInsertIndex !== -1) {
                                        let fromIdx = servicesView.activeInsertIndex
                                        let toIdx = arrangementGroup.findMoveTargetIndex(fromIdx, drag.x, drag.y)
                                        if (toIdx !== fromIdx) {
                                            servicesView.triggerAutoSave()
                                            AppContext.arrangementModel.moveComponent(fromIdx, toIdx)
                                            servicesView.activeInsertIndex = toIdx
                                        }
                                    }
                                } else if (drag.source.parent === sequenceFlow) {
                                    let fromIdx = drag.source.itemIndex
                                    let toIdx = arrangementGroup.findMoveTargetIndex(fromIdx, drag.x, drag.y)
                                    if (toIdx !== fromIdx) {
                                        servicesView.triggerAutoSave()
                                        AppContext.arrangementModel.moveComponent(fromIdx, toIdx)
                                    }
                                }
                            }

                            onExited: {
                                if (arrangementGroup.isDraggingFromAvailable && servicesView.activeInsertIndex !== -1) {
                                    AppContext.arrangementModel.removeComponent(servicesView.activeInsertIndex)
                                    servicesView.activeInsertIndex = -1
                                }
                            }

                            onDropped: (drop) => {
                                if (servicesView.activeInsertIndex !== -1) {
                                    servicesView.activeInsertIndex = -1
                                    drop.accept()
                                    servicesView.triggerAutoSave()
                                } else if (drop.source && drop.source.parent === availableFlow && drop.source.dragText) {
                                    let idx = arrangementGroup.findNewInsertIndex(drop.x, drop.y)
                                    servicesView.triggerAutoSave()
                                    AppContext.arrangementModel.insertComponent(idx, drop.source.dragText)
                                    drop.accept()
                                } else if (drop.source && drop.source.parent === sequenceFlow) {
                                    drop.accept()
                                    servicesView.triggerAutoSave()
                                }
                            }

                            Label {
                                anchors.centerIn: parent
                                width: parent.width - 32
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                visible: sequenceRepeater.count === 0
                                text: "Click any component above or drag it here to build the arrangement sequence."
                                font.pixelSize: 11
                                font.italic: true
                                color: "#6a6c7a"
                            }

                            ScrollView {
                                id: seqScroll
                                anchors.fill: parent
                                anchors.margins: 10
                                clip: true
                                contentWidth: availableWidth
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                                ScrollBar.vertical: ScrollBar {
                                    id: seqVScroll
                                    policy: ScrollBar.AsNeeded
                                    width: 6
                                    contentItem: Rectangle {
                                        implicitWidth: 4
                                        radius: 2
                                        color: seqVScroll.pressed ? palette.highlight : "#4c4c58"
                                        opacity: seqVScroll.active ? 0.85 : 0.35
                                    }
                                }

                                Flow {
                                    id: sequenceFlow
                                    width: seqScroll.availableWidth
                                    spacing: 6

                                    move: Transition {
                                        NumberAnimation { properties: "x,y"; duration: 160; easing.type: Easing.OutCubic }
                                    }
                                    add: Transition {
                                        NumberAnimation { properties: "x,y"; duration: 160; easing.type: Easing.OutCubic }
                                    }

                                    Repeater {
                                        id: sequenceRepeater
                                        model: AppContext.arrangementModel
                                        delegate: Item {
                                            id: sequenceWrapper
                                            property int itemIndex: index
                                            readonly property color rawColor: window.getComponentColor(model.componentName)
                                            readonly property bool isDarkColor: rawColor.hslLightness < 0.14
                                            readonly property bool isInsertSlot: index === servicesView.activeInsertIndex
                                            readonly property int calculatedWidth: sequenceLabel.implicitWidth + 56
                                            width: calculatedWidth
                                            height: 32

                                            // Glowing amber target slot placeholder while dragging/inserting
                                            Rectangle {
                                                anchors.fill: parent
                                                radius: 6
                                                visible: sequenceWrapper.isInsertSlot || sequenceMouseArea.drag.active
                                                color: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.14)
                                                border.color: palette.highlight
                                                border.width: 1

                                                Label {
                                                    anchors.centerIn: parent
                                                    text: model.componentName
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: palette.highlight
                                                    opacity: 0.75
                                                }
                                            }

                                            // Interactive Sequence Component Pill (opaque dark base when lifted)
                                            Rectangle {
                                                id: sequencePill
                                                height: 32
                                                width: sequenceWrapper.calculatedWidth
                                                radius: 6
                                                visible: !sequenceWrapper.isInsertSlot
                                                scale: sequenceMouseArea.drag.active ? 1.04 : 1.0
                                                color: sequenceMouseArea.drag.active
                                                       ? "#1e2028"
                                                       : (sequenceWrapper.isDarkColor
                                                          ? (sequenceMouseArea.containsMouse ? "#2c2e38" : "#22232b")
                                                          : Qt.rgba(sequenceWrapper.rawColor.r, sequenceWrapper.rawColor.g, sequenceWrapper.rawColor.b,
                                                                    sequenceMouseArea.containsMouse ? 0.34 : 0.24))
                                                border.color: sequenceMouseArea.drag.active
                                                              ? palette.highlight
                                                              : (sequenceWrapper.isDarkColor
                                                                 ? (sequenceMouseArea.containsMouse ? "#6a6d7e" : "#484a58")
                                                                 : Qt.rgba(sequenceWrapper.rawColor.r, sequenceWrapper.rawColor.g, sequenceWrapper.rawColor.b,
                                                                           sequenceMouseArea.containsMouse ? 0.95 : 0.78))
                                                border.width: sequenceMouseArea.drag.active ? 1.5 : 1
                                                z: sequenceMouseArea.drag.active ? 200 : 1

                                                Rectangle {
                                                    anchors.fill: parent
                                                    anchors.margins: 1.5
                                                    radius: 4.5
                                                    visible: sequenceMouseArea.drag.active
                                                    color: sequenceWrapper.isDarkColor
                                                           ? "#2b2d38"
                                                           : Qt.rgba(sequenceWrapper.rawColor.r, sequenceWrapper.rawColor.g, sequenceWrapper.rawColor.b, 0.34)
                                                }

                                                Rectangle {
                                                    width: 4
                                                    anchors.left: parent.left
                                                    anchors.top: parent.top
                                                    anchors.bottom: parent.bottom
                                                    anchors.margins: sequenceMouseArea.drag.active ? 1.5 : 1
                                                    topLeftRadius: 4.5
                                                    bottomLeftRadius: 4.5
                                                    color: sequenceWrapper.isDarkColor ? "#6a6d7e" : sequenceWrapper.rawColor
                                                }

                                                Image {
                                                    id: seqGrip
                                                    anchors.left: parent.left
                                                    anchors.leftMargin: 8
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    source: "qrc:/fohmedia/icons/grip-vertical.svg"
                                                    sourceSize: Qt.size(12, 12)
                                                    width: 12; height: 12
                                                    opacity: sequenceMouseArea.drag.active ? 0.9 : 0.45
                                                }

                                                Label {
                                                    id: sequenceLabel
                                                    text: model.componentName
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    anchors.left: seqGrip.right
                                                    anchors.leftMargin: 4
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: "#f2f3f8"
                                                }

                                                FohIconButton {
                                                    id: removeSeqBtn
                                                    iconName: "close"
                                                    iconSize: 10
                                                    implicitWidth: 20
                                                    implicitHeight: 20
                                                    destructive: true
                                                    normalColor: "#b8bac6"
                                                    anchors.right: parent.right
                                                    anchors.rightMargin: 5
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    z: 2
                                                    tooltipText: "Remove from sequence"
                                                    onClicked: {
                                                        servicesView.triggerAutoSave()
                                                        AppContext.arrangementModel.removeComponent(index)
                                                    }
                                                }

                                                Drag.active: sequenceMouseArea.drag.active
                                                Drag.supportedActions: Qt.MoveAction
                                                Drag.dragType: Drag.Internal
                                                Drag.source: sequenceWrapper
                                                Drag.hotSpot.x: width / 2
                                                Drag.hotSpot.y: height / 2

                                                states: [
                                                    State {
                                                        when: sequenceMouseArea.drag.active
                                                        ParentChange { target: sequencePill; parent: arrangementGroup }
                                                    }
                                                ]

                                                MouseArea {
                                                    id: sequenceMouseArea
                                                    anchors.fill: parent
                                                    anchors.rightMargin: 28
                                                    hoverEnabled: true
                                                    drag.target: sequencePill
                                                    drag.threshold: 4
                                                    cursorShape: drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                                                    drag.onActiveChanged: {
                                                        arrangementGroup.isDraggingSequence = drag.active
                                                        if (!drag.active) {
                                                            sequencePill.x = 0
                                                            sequencePill.y = 0
                                                        }
                                                    }

                                                    onReleased: {
                                                        arrangementGroup.isDraggingSequence = false
                                                        sequencePill.x = 0
                                                        sequencePill.y = 0
                                                        servicesView.triggerAutoSave()
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            }

            // Read-only Arrangement Chips (matches studio Arrangement Editor pill theme)
            Flow {
                id: arrangementList
                Layout.fillWidth: true
                visible: !servicesView.isEditingArrangement
                spacing: 6
                clip: true
                bottomPadding: 14

                Repeater {
                    model: AppContext.arrangementModel
                    delegate: Rectangle {
                        id: readonlyChip
                        readonly property color rawColor: window.getComponentColor(componentName)
                        readonly property bool isDarkColor: rawColor.hslLightness < 0.14
                        width: componentText.implicitWidth + 28
                        height: 30
                        radius: 6
                        color: {
                            if (isDarkColor) {
                                if (isActive) return "#2f313d"
                                return chipMouse.containsMouse ? "#2c2e38" : "#22232b"
                            }
                            let alpha = isActive ? 0.36 : (chipMouse.containsMouse ? 0.32 : 0.22)
                            return Qt.rgba(rawColor.r, rawColor.g, rawColor.b, alpha)
                        }
                        border.color: {
                            if (isActive) return window.palette.highlight
                            if (isDarkColor) return chipMouse.containsMouse ? "#6a6d7e" : "#484a58"
                            return Qt.rgba(rawColor.r, rawColor.g, rawColor.b, chipMouse.containsMouse ? 0.95 : 0.72)
                        }
                        border.width: isActive ? 2 : 1
                        Behavior on color { ColorAnimation { duration: 100 } }
                        Behavior on border.color { ColorAnimation { duration: 100 } }

                        // Solid left color accent rail
                        Rectangle {
                            width: 4
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.margins: isActive ? 2 : 1
                            topLeftRadius: isActive ? 4 : 5
                            bottomLeftRadius: isActive ? 4 : 5
                            color: readonlyChip.isDarkColor ? "#6a6d7e" : readonlyChip.rawColor
                        }

                        Label {
                            id: componentText
                            text: componentName
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: 13
                            font.pixelSize: 12
                            font.bold: true
                            color: isActive ? "#ffffff" : "#f0f2f8"
                        }

                        MouseArea {
                            id: chipMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                AppContext.arrangementModel.setActiveComponentIndex(index)
                                // Jump to the specific occurrence in the arrangement
                                let slideIndex = AppContext.slideDeckModel.firstSlideIndexOfArrangementIndex(index)
                                if (slideIndex !== -1) {
                                    slideGrid.positionViewAtIndex(slideIndex, GridView.Beginning)
                                    slideGrid.currentIndex = slideIndex
                                    AppContext.displayEngine.jumpToSlide(slideIndex)
                                }
                            }
                        }
                    }
                }
            }
            DropArea {
                Layout.fillWidth: true
                Layout.fillHeight: true
                keys: ["text/uri-list"]
                
                onEntered: function(drag) {
                    if (drag.hasUrls) {
                        drag.accept(Qt.CopyAction)
                    }
                }
                
                onDropped: function(drop) {
                    if (drop.hasUrls) {
                        AppContext.slideDeckModel.addImagesToDeck(drop.urls)
                        drop.accept()
                    }
                }
                
                GridView {
                id: slideGrid
                anchors.fill: parent
                cellWidth: 320 * zoomSlider.value
                cellHeight: 180 * zoomSlider.value + 20
                cacheBuffer: Math.max(200, cellHeight)
                clip: true
                focus: true
                keyNavigationEnabled: false
                highlightFollowsCurrentItem: !servicesView.isEditingArrangement
                currentIndex: AppContext.slideDeckModel.selectedSlideIndex

                ScrollBar.vertical: ScrollBar {
                    id: slideGridScrollBar
                    policy: ScrollBar.AsNeeded
                    width: 8
                    hoverEnabled: true
                    active: hovered || pressed

                    contentItem: Rectangle {
                        implicitWidth: slideGridScrollBar.hovered || slideGridScrollBar.pressed ? 8 : 6
                        radius: width / 2
                        color: slideGridScrollBar.pressed ? palette.highlight : (slideGridScrollBar.hovered ? "#aaaaaa" : "#666666")
                        opacity: slideGridScrollBar.active ? 0.9 : (slideGridScrollBar.size < 1.0 ? 0.45 : 0.0)
                        Behavior on opacity { NumberAnimation { duration: 150 } }
                        Behavior on implicitWidth { NumberAnimation { duration: 150 } }
                    }
                    background: Rectangle {
                        implicitWidth: 8
                        color: "transparent"
                    }
                }
                onCurrentIndexChanged: {
                    if (currentIndex !== -1) {
                        if (currentIndex !== AppContext.slideDeckModel.selectedSlideIndex) {
                            AppContext.slideDeckModel.selectedSlideIndex = currentIndex
                        }
                        let arrIndex = AppContext.slideDeckModel.arrangementIndexForSlideIndex(currentIndex)
                        if (arrIndex !== -1) {
                            AppContext.arrangementModel.setActiveComponentIndex(arrIndex)
                        }
                    }
                }
                
                Component.onCompleted: {
                    positionViewTimer.start()
                }
                
                Timer {
                    id: positionViewTimer
                    interval: 100
                    onTriggered: {
                        let cols = Math.max(1, Math.floor(slideGrid.width / slideGrid.cellWidth))
                        let lookAheadIndex = Math.min(AppContext.slideDeckModel.rowCount() - 1, slideGrid.currentIndex + cols)
                        if (lookAheadIndex >= 0) slideGrid.positionViewAtIndex(lookAheadIndex, GridView.Contain)
                        if (slideGrid.currentIndex >= 0) slideGrid.positionViewAtIndex(slideGrid.currentIndex, GridView.Contain)
                    }
                }
                
                Connections {
                    target: AppContext.slideDeckModel
                    function onSelectedSlideChanged() {
                        if (servicesView.isEditingArrangement) return;
                        if (slideGrid.currentIndex !== AppContext.slideDeckModel.selectedSlideIndex) {
                            slideGrid.currentIndex = AppContext.slideDeckModel.selectedSlideIndex
                        }
                        let cols = Math.max(1, Math.floor(slideGrid.width / slideGrid.cellWidth))
                        let lookAheadIndex = Math.min(AppContext.slideDeckModel.rowCount() - 1, slideGrid.currentIndex + cols)
                        if (lookAheadIndex >= 0) slideGrid.positionViewAtIndex(lookAheadIndex, GridView.Contain)
                        if (slideGrid.currentIndex >= 0) slideGrid.positionViewAtIndex(slideGrid.currentIndex, GridView.Contain)
                    }
                }
                
                property double lastSlideStepTimeMs: 0
                readonly property int slideStepCooldownMs: 90

                property var _layoutPropsCache: ({})
                readonly property var _emptyLayoutProps: ({})
                property int _layoutCacheRev: 0

                readonly property url cornerHiderTopRight: {
                    let colorStr = palette.window.toString();
                    let svg = `<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"><path d="M0,0 L12,0 L12,12 A12,12 0 0,0 0,0 Z" fill="${colorStr}"/></svg>`;
                    return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
                }
                readonly property url cornerHiderBottomRight: {
                    let colorStr = palette.window.toString();
                    let svg = `<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"><path d="M12,0 L12,12 L0,12 A12,12 0 0,0 12,0 Z" fill="${colorStr}"/></svg>`;
                    return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
                }

                function getCachedLayoutProps(name) {
                    void slideGrid._layoutCacheRev;
                    if (!name || name === "" || name === "Disabled") {
                        return slideGrid._emptyLayoutProps;
                    }
                    let key = name.replace(/\.fohl$/i, "");
                    if (slideGrid._layoutPropsCache[key] === undefined) {
                        slideGrid._layoutPropsCache[key] = AppContext.showModel.getLayoutProperties(key);
                    }
                    return slideGrid._layoutPropsCache[key];
                }

                Connections {
                    target: AppContext.layoutEditorModel
                    function onLayoutSaved() {
                        slideGrid._layoutPropsCache = ({});
                        slideGrid._layoutCacheRev++;
                    }
                    function onLayoutsListChanged() {
                        slideGrid._layoutPropsCache = ({});
                        slideGrid._layoutCacheRev++;
                    }
                }

                function canStepSlide() {
                    let now = Date.now();
                    if (now - slideGrid.lastSlideStepTimeMs < slideGrid.slideStepCooldownMs) {
                        return false;
                    }
                    slideGrid.lastSlideStepTimeMs = now;
                    return true;
                }

                function gridColumns() {
                    return Math.max(1, Math.floor(slideGrid.width / slideGrid.cellWidth));
                }

                function moveEditSelectionHorizontal(delta) {
                    if (count <= 0) return;
                    let base = currentIndex < 0 ? 0 : currentIndex;
                    let next = Math.max(0, Math.min(count - 1, base + delta));
                    if (next !== currentIndex) {
                        currentIndex = next;
                    }
                    positionViewAtIndex(currentIndex, GridView.Contain);
                }

                function moveEditSelectionVertical(rowDelta) {
                    if (count <= 0) return;
                    let cols = gridColumns();
                    let base = currentIndex < 0 ? 0 : currentIndex;
                    let target = base + rowDelta * cols;
                    if (rowDelta > 0) {
                        if (target < count) {
                            currentIndex = target;
                        } else if (Math.floor(base / cols) < Math.floor((count - 1) / cols)) {
                            currentIndex = count - 1;
                        }
                    } else if (rowDelta < 0 && target >= 0) {
                        currentIndex = target;
                    }
                    positionViewAtIndex(currentIndex, GridView.Contain);
                }

                function beginEditingCurrentSlide() {
                    if (count <= 0) return;
                    if (currentIndex < 0) currentIndex = 0;
                    positionViewAtIndex(currentIndex, GridView.Contain);
                    Qt.callLater(function() {
                        if (slideGrid.currentItem && typeof slideGrid.currentItem.beginTextEdit === "function") {
                            slideGrid.currentItem.beginTextEdit();
                        }
                    });
                }

                function hasNonKeypadModifiers(modifiers) {
                    return (modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) !== 0;
                }

                Keys.onSpacePressed: event => {
                    if (event.isAutoRepeat) { event.accepted = true; return; }
                    if (AppContext.displayEngine && AppContext.displayEngine.isRunning) return;
                    if (!servicesView.isEditingArrangement) { advanceSlide(); event.accepted = true; }
                }
                Keys.onRightPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement) {
                        if (!window.isEditingText() && !servicesView.hasOpenDialog) {
                            moveEditSelectionHorizontal(1);
                            event.accepted = true;
                        }
                        return;
                    }
                    if (event.isAutoRepeat) { event.accepted = true; return; }
                    if (AppContext.displayEngine && AppContext.displayEngine.isRunning) return;
                    advanceSlide();
                    event.accepted = true;
                }
                Keys.onDownPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement) {
                        if (!window.isEditingText() && !servicesView.hasOpenDialog) {
                            moveEditSelectionVertical(1);
                            event.accepted = true;
                        }
                        return;
                    }
                    if (event.isAutoRepeat) { event.accepted = true; return; }
                    if (AppContext.displayEngine && AppContext.displayEngine.isRunning) return;
                    advanceSlide();
                    event.accepted = true;
                }
                Keys.onLeftPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement) {
                        if (!window.isEditingText() && !servicesView.hasOpenDialog) {
                            moveEditSelectionHorizontal(-1);
                            event.accepted = true;
                        }
                        return;
                    }
                    if (event.isAutoRepeat) { event.accepted = true; return; }
                    if (AppContext.displayEngine && AppContext.displayEngine.isRunning) return;
                    reverseSlide();
                    event.accepted = true;
                }
                Keys.onUpPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement) {
                        if (!window.isEditingText() && !servicesView.hasOpenDialog) {
                            moveEditSelectionVertical(-1);
                            event.accepted = true;
                        }
                        return;
                    }
                    if (event.isAutoRepeat) { event.accepted = true; return; }
                    if (AppContext.displayEngine && AppContext.displayEngine.isRunning) return;
                    reverseSlide();
                    event.accepted = true;
                }
                Keys.onReturnPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement && !window.isEditingText() && !servicesView.hasOpenDialog) {
                        beginEditingCurrentSlide();
                        event.accepted = true;
                    }
                }
                Keys.onEnterPressed: event => {
                    if (hasNonKeypadModifiers(event.modifiers)) return;
                    if (servicesView.isEditingArrangement && !window.isEditingText() && !servicesView.hasOpenDialog) {
                        beginEditingCurrentSlide();
                        event.accepted = true;
                    }
                }
                function advanceSlide() {
                    if (!slideGrid.canStepSlide()) return;
                    let baseIndex = AppContext.slideDeckModel.selectedSlideIndex;
                    if (currentIndex !== baseIndex) {
                        currentIndex = baseIndex;
                    }
                    if (currentIndex === -1) {
                        currentIndex = 0;
                        AppContext.displayEngine.jumpToSlide(0);
                        return;
                    }
                    if (currentIndex < AppContext.slideDeckModel.rowCount() - 1) {
                        currentIndex++;
                        AppContext.displayEngine.jumpToSlide(currentIndex);
                    } else if (AppContext.showModel.activeIndex < AppContext.showModel.rowCount() - 1) {
                        if (AppContext.showModel.isSameShow(AppContext.showModel.activeIndex, AppContext.showModel.activeIndex + 1)) {
                            AppContext.displayEngine.setPendingDeckInitialSlide(0);
                            AppContext.showModel.setActiveIndex(AppContext.showModel.activeIndex + 1);
                            slideGrid.currentIndex = 0;
                            AppContext.slideDeckModel.selectedSlideIndex = 0;
                            if (AppContext.displayEngine.totalSlideCount > 0 &&
                                AppContext.displayEngine.currentSlideNumber !== 1) {
                                AppContext.displayEngine.jumpToSlide(0);
                            }
                        }
                    }
                }
                
                function reverseSlide() {
                    if (!slideGrid.canStepSlide()) return;
                    let baseIndex = AppContext.slideDeckModel.selectedSlideIndex;
                    if (currentIndex !== baseIndex) {
                        currentIndex = baseIndex;
                    }
                    if (currentIndex > 0) {
                        currentIndex--;
                        AppContext.displayEngine.jumpToSlide(currentIndex);
                    } else if (AppContext.showModel.activeIndex > 0) {
                        if (AppContext.showModel.isSameShow(AppContext.showModel.activeIndex, AppContext.showModel.activeIndex - 1)) {
                            AppContext.displayEngine.setPendingDeckInitialSlide(-1);
                            AppContext.showModel.setActiveIndex(AppContext.showModel.activeIndex - 1);
                            let lastIdx = Math.max(0, AppContext.slideDeckModel.rowCount() - 1);
                            slideGrid.currentIndex = lastIdx;
                            AppContext.slideDeckModel.selectedSlideIndex = lastIdx;
                            if (AppContext.displayEngine.totalSlideCount > 0 &&
                                AppContext.displayEngine.currentSlideNumber - 1 !== lastIdx) {
                                AppContext.displayEngine.jumpToSlide(lastIdx);
                            }
                        }
                    }
                }
                
                model: AppContext.slideDeckModel
                
                delegate: Item {
                    id: slideCardRoot
                    width: slideGrid.cellWidth - 20
                    height: slideGrid.cellHeight - 20

                    function beginTextEdit() {
                        slidePreviewItem.forceTextEditFocus(true)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 1
                        spacing: 0
                        
                        // Decorator Bar
                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 20
                            color: window.getComponentColor(model.componentName)
                            topLeftRadius: 11
                            bottomLeftRadius: 11
                            
                            Text {
                                id: verticalText
                                visible: model.isFirst
                                text: model.componentName ? model.componentName.toUpperCase() : ""
                                color: parent.color.hslLightness > 0.5 ? "black" : "white"
                                font.bold: true
                                font.pixelSize: 10
                                
                                transformOrigin: Item.TopLeft
                                rotation: -90
                                x: (parent.width - implicitHeight) / 2
                                y: implicitWidth + 12
                            }
                            
                            Label {
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.bottomMargin: 4
                                text: (index + 1).toString()
                                font.pixelSize: 10
                                color: parent.color.hslLightness > 0.5 ? "black" : "white"
                                font.bold: true
                            }
                        }
                        
                        // Slide Preview
                        SlidePreview {
                            id: slidePreviewItem
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            layoutName: (model.cardLayout !== undefined && model.cardLayout !== "") ? model.cardLayout : (AppContext.slideDeckModel ? AppContext.slideDeckModel.getCardLayout(index) : "Default")
                            sharedLayoutProps: slideGrid.getCachedLayoutProps(layoutName)
                            slideText: model.slideText
                            nextSlideText: (sharedLayoutProps && sharedLayoutProps.hasNextText === true) ? (model.nextSlideText || "") : ""
                            showBackground: showBackgroundsSwitch.checked
                            globalBackgroundMedia: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.globalBackgroundMedia : ""
                            globalBackgroundFitMode: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.globalBackgroundFitMode : "fill"
                            foregroundMedia: model.foregroundMedia ? model.foregroundMedia : ""
                            allowImageFallback: true
                            renderTimers: false
                            renderCustomElements: false
                            topRightRadius: 11
                            bottomRightRadius: 11
                            quickEditEnabled: servicesView.isEditingArrangement
                            onTextEditFinished: function(newText) {
                                AppContext.slideDeckModel.setSlideText(index, newText)
                            }
                            onEditingStarted: {
                                if (slideGrid.currentIndex !== index) {
                                    slideGrid.currentIndex = index
                                }
                                slidePreviewItem.forceTextEditFocus()
                            }
                            onExitTextEditRequested: {
                                slideGrid.forceActiveFocus()
                            }
                        }
                    }

                    // Top-right corner hider (12x12)
                    Image {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        width: 12
                        height: 12
                        sourceSize: Qt.size(12, 12)
                        z: 9
                        smooth: true
                        antialiasing: true
                        source: slideGrid.cornerHiderTopRight
                    }

                    // Bottom-right corner hider (12x12)
                    Image {
                        anchors.bottom: parent.bottom
                        anchors.right: parent.right
                        width: 12
                        height: 12
                        sourceSize: Qt.size(12, 12)
                        z: 9
                        smooth: true
                        antialiasing: true
                        source: slideGrid.cornerHiderBottomRight
                    }

                    // Selection border overlay
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        border.color: slideCardRoot.GridView.isCurrentItem ? palette.highlight : Qt.rgba(1,1,1,0.1)
                        border.width: slideCardRoot.GridView.isCurrentItem ? 3 : 1
                        radius: 12
                        visible: true
                        antialiasing: true
                        z: 10
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: !servicesView.isEditingArrangement
                        onClicked: {
                            slideGrid.forceActiveFocus()
                            slideGrid.currentIndex = index
                            AppContext.displayEngine.jumpToSlide(index)
                        }
                    }
                }
            }
            }

            // Bottom control bar for Zoom and Settings
            Item {
                Layout.fillWidth: true
                height: 1
                Rectangle {
                    x: -20
                    width: parent.width + 40
                    height: 1
                    color: window.palette.dark
                }
            }
            
            RowLayout {
                Layout.fillWidth: true
                Label { 
                    text: "Zoom:" 
                    font.bold: true
                }
                Timer {
                    id: zoomPersistTimer
                    interval: 250
                    repeat: false
                    onTriggered: AppContext.settingsManager.servicesZoom = zoomSlider.value
                }
                Slider {
                    id: zoomSlider
                    focusPolicy: Qt.NoFocus
                    Layout.preferredWidth: 200
                    from: 0.5
                    to: 2.5
                    Component.onCompleted: value = AppContext.settingsManager.servicesZoom
                    Connections {
                        target: AppContext.settingsManager
                        function onServicesZoomChanged() {
                            if (!zoomSlider.pressed && !zoomPersistTimer.running) {
                                zoomSlider.value = AppContext.settingsManager.servicesZoom
                            }
                        }
                    }
                    onMoved: {
                        if (!pressed) {
                            zoomPersistTimer.restart()
                        }
                    }
                    onPressedChanged: {
                        if (!pressed) {
                            zoomPersistTimer.stop()
                            AppContext.settingsManager.servicesZoom = value
                        }
                    }
                    Component.onDestruction: {
                        if (zoomPersistTimer.running) {
                            zoomPersistTimer.stop()
                            AppContext.settingsManager.servicesZoom = value
                        }
                    }
                }
                Label {
                    text: Math.round(zoomSlider.value * 100) + "%"
                }
                Item {
                    Layout.fillWidth: true // Spacer
                }
                Switch {
                    id: showBackgroundsSwitch
                    focusPolicy: Qt.NoFocus
                    text: "Show Backgrounds"
                    checked: false
                    
                    indicator: Rectangle {
                        implicitWidth: 40
                        implicitHeight: 22
                        x: showBackgroundsSwitch.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 11
                        color: showBackgroundsSwitch.checked ? palette.highlight : palette.mid
                        border.color: Qt.darker(color, 1.2)
                        border.width: 1

                        Rectangle {
                            x: showBackgroundsSwitch.checked ? parent.width - width - 2 : 2
                            y: 2
                            width: 16
                            height: 16
                            radius: 8
                            color: "white"
                            
                            Behavior on x {
                                NumberAnimation { duration: 150; easing.type: Easing.OutQuad }
                            }
                        }
                    }

                    contentItem: Label {
                        text: showBackgroundsSwitch.text
                        font: showBackgroundsSwitch.font
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: showBackgroundsSwitch.indicator.width + showBackgroundsSwitch.spacing
                    }
                }
            }
        }
    }
    
    // Right Panel - Monitors & Timers Broadcast Dock
    Rectangle {
        id: rightPanelRect
        SplitView.preferredWidth: 360
        SplitView.minimumWidth: 260
        color: "#18181b"

        ColumnLayout {
            id: monitorsLayout
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            property int previewRevision: 0
            property bool _previewRefreshQueued: false

            function hasAnyActiveMonitor() {
                for (let i = 0; i < monitorPreviewsRepeater.count; ++i) {
                    let it = monitorPreviewsRepeater.itemAt(i)
                    if (it && it.monitorActive) return true
                }
                return false
            }

            function refreshPreviewData(force) {
                if (!force && !hasAnyActiveMonitor()) return
                if (force) {
                    _previewRefreshQueued = false
                    monitorsLayout.previewRevision++
                    return
                }
                if (_previewRefreshQueued) return
                _previewRefreshQueued = true
                Qt.callLater(function() {
                    monitorsLayout._previewRefreshQueued = false
                    if (monitorsLayout.hasAnyActiveMonitor()) {
                        monitorsLayout.previewRevision++
                    }
                })
            }

            Connections {
                target: AppContext.displayEngine
                function onCurrentSlideChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onDeckChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onGlobalBackgroundFitModeChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
            }

            Connections {
                target: AppContext.slideDeckModel
                function onSlidesUpdated() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onSlidesRebuilt() {
                    monitorsLayout.refreshPreviewData(false)
                }
            }

            Connections {
                target: AppContext.showModel
                function onShowProgressTextChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onShowsChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onActiveDeckChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
                function onActiveScreenLayoutMappingsChanged() {
                    monitorsLayout.refreshPreviewData(false)
                }
            }

            Connections {
                target: AppContext.layoutEditorModel
                function onLayoutSaved() {
                    monitorsLayout.refreshPreviewData(false)
                }
            }

            Component.onCompleted: {
                monitorsLayout.refreshPreviewData(false)
            }

            // ── MONITORS HEADER & INLINE TOGGLE CHIPS ────────────────────────
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: "MONITORS"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.9
                    color: "#8a8c98"
                    Layout.fillWidth: true
                }

                Rectangle {
                    visible: Boolean(AppContext.displayEngine && AppContext.displayEngine.isRunning)
                    radius: 8
                    color: Qt.rgba(0.13, 0.77, 0.37, 0.16)
                    border.color: Qt.rgba(0.13, 0.77, 0.37, 0.5)
                    border.width: 1
                    implicitHeight: 18
                    implicitWidth: onAirRow.implicitWidth + 10
                    RowLayout {
                        id: onAirRow
                        anchors.centerIn: parent
                        spacing: 4
                        Rectangle { width: 6; height: 6; radius: 3; color: "#22c55e" }
                        Label {
                            text: "LIVE"
                            font.pixelSize: 8
                            font.bold: true
                            font.letterSpacing: 0.6
                            color: "#86efac"
                        }
                    }
                }
            }

            // Compact inline Monitor Toggle Pills
            Flow {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: AppContext.screenModel
                    delegate: AbstractButton {
                        id: monToggleChip
                        visible: !model.disabled
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        implicitHeight: 28
                        implicitWidth: monChipRow.implicitWidth + 18
                        readonly property bool active: model.monitorEnabled
                        onClicked: model.monitorEnabled = !model.monitorEnabled

                        background: Rectangle {
                            radius: 6
                            color: monToggleChip.active
                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                   : (monToggleChip.hovered ? "#25252e" : "#1e1e24")
                            border.color: monToggleChip.active
                                          ? palette.highlight
                                          : (monToggleChip.hovered ? "#3e404e" : "#2e2e38")
                            border.width: 1
                            Behavior on color { ColorAnimation { duration: 100 } }
                        }

                        contentItem: Item {
                            RowLayout {
                                id: monChipRow
                                anchors.centerIn: parent
                                spacing: 6

                                Rectangle {
                                    width: 6; height: 6; radius: 3
                                    color: monToggleChip.active ? palette.highlight : "#4e505e"
                                }
                                Label {
                                    text: model.name
                                    font.pixelSize: 11
                                    font.bold: monToggleChip.active
                                    color: monToggleChip.active ? "#ffffff" : "#9a9ca8"
                                }
                            }
                        }
                    }
                }
            }

            // Active Monitor Multiviewer Previews (lazy-loaded so disabled/hidden monitors hold 0 GPU/RAM)
            Repeater {
                id: monitorPreviewsRepeater
                model: AppContext.screenModel
                delegate: Loader {
                    id: monitorPreviewLoader
                    readonly property bool monitorActive: !model.disabled && model.monitorEnabled
                    readonly property string screenName: model.name
                    Layout.fillWidth: true
                    Layout.preferredHeight: item ? item.implicitHeight : 0
                    visible: monitorActive
                    active: monitorActive

                    onActiveChanged: {
                        if (active) {
                            monitorsLayout.refreshPreviewData(true)
                        }
                    }

                    sourceComponent: RowLayout {
                        spacing: 6
                        implicitHeight: Math.max(monitorCardRect.implicitHeight, monitorControlRail.implicitHeight)

                        readonly property int ctrlRev: AppContext.displayEngine ? AppContext.displayEngine.screenControlsRevision : 0
                        readonly property var effState: {
                            void ctrlRev
                            void monitorsLayout.previewRevision
                            void (AppContext.displayEngine ? AppContext.displayEngine.globalBackgroundMedia : "")
                            void (AppContext.displayEngine ? AppContext.displayEngine.globalBackgroundFitMode : "fill")
                            if (AppContext.displayEngine) {
                                return AppContext.displayEngine.screenEffectivePreviewState(monitorPreviewLoader.screenName)
                            }
                            return ({
                                layoutName: "",
                                slideText: "",
                                nextSlideText: "",
                                foregroundMedia: "",
                                globalBackgroundMedia: "",
                                globalBackgroundFitMode: "fill",
                                clearForeground: false,
                                clearBackground: false,
                                locked: false,
                                useExplicitMetadata: false
                            })
                        }
                        readonly property bool fgCleared: Boolean(effState.clearForeground)
                        readonly property bool bgCleared: Boolean(effState.clearBackground)
                        readonly property bool isLocked: Boolean(effState.locked)
                        readonly property string effLayoutName: (effState.layoutName !== undefined && effState.layoutName !== null) ? effState.layoutName : ""

                        Rectangle {
                            id: monitorCardRect
                            Layout.fillWidth: true
                            implicitHeight: monPrevCol.implicitHeight + 2
                            radius: 7
                            color: "#121318"

                            ColumnLayout {
                                id: monPrevCol
                                anchors.top: parent.top
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.margins: 1
                                spacing: 0

                                // Subtle multiviewer label bar (rounded top corners stay inside outer border)
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 22
                                    topLeftRadius: 6
                                    topRightRadius: 6
                                    color: "#1b1c22"
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 5

                                        Image {
                                            source: "qrc:/fohmedia/icons/monitor.svg"
                                            sourceSize: Qt.size(11, 11)
                                            width: 11; height: 11
                                            opacity: 0.65
                                        }
                                        Label {
                                            text: monitorPreviewLoader.screenName.toUpperCase()
                                            font.pixelSize: 9
                                            font.bold: true
                                            font.letterSpacing: 0.7
                                            color: "#9a9ca8"
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                        Rectangle {
                                            visible: isLocked
                                            radius: 3
                                            color: Qt.rgba(0.96, 0.62, 0.04, 0.20)
                                            border.color: Qt.rgba(0.96, 0.62, 0.04, 0.60)
                                            border.width: 1
                                            implicitHeight: 14
                                            implicitWidth: lockBadgeLbl.implicitWidth + 8
                                            Label {
                                                id: lockBadgeLbl
                                                anchors.centerIn: parent
                                                text: "LOCKED"
                                                font.pixelSize: 7
                                                font.bold: true
                                                color: "#fbbf24"
                                            }
                                        }
                                        Rectangle {
                                            visible: !isLocked && (fgCleared || bgCleared)
                                            radius: 3
                                            color: Qt.rgba(0.97, 0.44, 0.44, 0.18)
                                            border.color: Qt.rgba(0.97, 0.44, 0.44, 0.55)
                                            border.width: 1
                                            implicitHeight: 14
                                            implicitWidth: clearBadgeLbl.implicitWidth + 8
                                            Label {
                                                id: clearBadgeLbl
                                                anchors.centerIn: parent
                                                text: (fgCleared && bgCleared) ? "BLANK" : (fgCleared ? "FG OFF" : "BG OFF")
                                                font.pixelSize: 7
                                                font.bold: true
                                                color: "#fca5a5"
                                            }
                                        }
                                        Label {
                                            text: effLayoutName !== "" ? effLayoutName : "No Layout"
                                            font.pixelSize: 9
                                            font.italic: effLayoutName === ""
                                            color: "#6a6c7a"
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                // Subtle dark bezel wrapper so SlidePreview's square corners never clip the rounded outline
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.round((width - 6) * 9 / 16) + 6
                                    bottomLeftRadius: 6
                                    bottomRightRadius: 6
                                    color: "#121318"

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: 3
                                        color: "#000000"
                                        clip: true

                                        SlidePreview {
                                            anchors.fill: parent
                                            layoutName: effLayoutName
                                            sharedLayoutProps: slideGrid.getCachedLayoutProps(effLayoutName)
                                            slideText: effState.slideText || ""
                                            nextSlideText: effState.nextSlideText || ""
                                            showBackground: true
                                            globalBackgroundMedia: effState.globalBackgroundMedia || ""
                                            globalBackgroundFitMode: effState.globalBackgroundFitMode || "fill"
                                            foregroundMedia: effState.foregroundMedia || ""
                                            clearForeground: fgCleared
                                            clearBackground: bgCleared
                                            useExplicitMetadata: Boolean(effState.useExplicitMetadata)
                                            slideCountText: effState.slideCountText || ""
                                            groupSlideCountText: effState.groupSlideCountText || ""
                                            componentGroupName: effState.componentName || ""
                                            nextComponentGroupName: effState.nextComponentName || ""
                                            showProgressHtml: effState.showProgressHtml || ""
                                            explicitMinimapTypes: effState.minimapTypes || []
                                            explicitMinimapActiveIndex: (effState.minimapActiveIndex !== undefined) ? effState.minimapActiveIndex : -1
                                            quickEditEnabled: false
                                        }
                                    }
                                }
                            }

                            // Top-layer rounded outline so corners stay 100% solid and uninterrupted
                            Rectangle {
                                anchors.fill: parent
                                radius: 7
                                color: "transparent"
                                border.color: isLocked
                                              ? Qt.rgba(0.96, 0.62, 0.04, 0.75)
                                              : ((fgCleared || bgCleared)
                                                 ? Qt.rgba(0.97, 0.44, 0.44, 0.60)
                                                 : ((AppContext.displayEngine && AppContext.displayEngine.isRunning)
                                                    ? Qt.rgba(0.13, 0.77, 0.37, 0.50)
                                                    : "#2e2e38"))
                                border.width: 1
                                z: 10
                            }
                        }

                        // Per-Display Output Controls Rail (Clear Foreground, Clear Background, Lock)
                        Rectangle {
                            id: monitorControlRail
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: 32
                            implicitHeight: railButtonsCol.implicitHeight + 8
                            radius: 7
                            color: "#1b1c22"
                            border.color: "#2e2e38"
                            border.width: 1

                            ColumnLayout {
                                id: railButtonsCol
                                anchors.centerIn: parent
                                spacing: 4

                                FohIconButton {
                                    iconName: "clear-foreground"
                                    iconSize: 14
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    destructive: true
                                    checked: fgCleared
                                    enabled: !isLocked
                                    tooltipText: fgCleared
                                                 ? ("Restore Foreground on " + monitorPreviewLoader.screenName)
                                                 : ("Clear Foreground on " + monitorPreviewLoader.screenName)
                                    onClicked: {
                                        if (AppContext.displayEngine) {
                                            AppContext.displayEngine.toggleScreenClearForeground(monitorPreviewLoader.screenName)
                                        }
                                    }
                                }

                                FohIconButton {
                                    iconName: "clear-background"
                                    iconSize: 14
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    destructive: true
                                    checked: bgCleared
                                    enabled: !isLocked
                                    tooltipText: bgCleared
                                                 ? ("Restore Background on " + monitorPreviewLoader.screenName)
                                                 : ("Clear Background on " + monitorPreviewLoader.screenName)
                                    onClicked: {
                                        if (AppContext.displayEngine) {
                                            AppContext.displayEngine.toggleScreenClearBackground(monitorPreviewLoader.screenName)
                                        }
                                    }
                                }

                                FohIconButton {
                                    iconName: "lock"
                                    iconSize: 14
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    checked: isLocked
                                    tooltipText: isLocked
                                                 ? ("Unlock " + monitorPreviewLoader.screenName + " Display")
                                                 : ("Lock " + monitorPreviewLoader.screenName + " Display")
                                    onClicked: {
                                        if (AppContext.displayEngine) {
                                            AppContext.displayEngine.toggleScreenLocked(monitorPreviewLoader.screenName)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: "#2b2b34"
                Layout.topMargin: 2
            }

            // ── TIMERS SECTION HEADER ────────────────────────────────────────
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: "TIMERS"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.9
                    color: "#8a8c98"
                }

                Rectangle {
                    radius: 8
                    color: "#22222a"
                    border.color: "#32323c"
                    border.width: 1
                    implicitHeight: 18
                    implicitWidth: tmrCountLbl.implicitWidth + 10
                    Label {
                        id: tmrCountLbl
                        anchors.centerIn: parent
                        text: timersList.count
                        font.pixelSize: 10
                        font.bold: true
                        color: "#9a9ca8"
                    }
                }

                Item { Layout.fillWidth: true }

                AbstractButton {
                    id: addTimerChipBtn
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitHeight: 26
                    implicitWidth: addTmrRow.implicitWidth + 14
                    onClicked: AppContext.timerManager.addTimer("New Timer", 0, 0, new Date())

                    background: Rectangle {
                        radius: 5
                        color: addTimerChipBtn.down
                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.28)
                               : (addTimerChipBtn.hovered ? "#2a2a34" : "#1e1e24")
                        border.color: addTimerChipBtn.hovered ? palette.highlight : "#32323c"
                        border.width: 1
                        Behavior on border.color { ColorAnimation { duration: 100 } }
                    }

                    contentItem: Item {
                        RowLayout {
                            id: addTmrRow
                            anchors.centerIn: parent
                            spacing: 5
                            Image {
                                source: "qrc:/fohmedia/icons/plus.svg"
                                sourceSize: Qt.size(12, 12)
                                width: 12; height: 12
                            }
                            Label {
                                text: "Add Timer"
                                font.pixelSize: 11
                                font.bold: true
                                color: "#dce0ea"
                            }
                        }
                    }
                }
            }

            ListView {
                id: timersList
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                clip: true
                spacing: 7

                ScrollBar.vertical: ScrollBar {
                    id: timersVScroll
                    policy: ScrollBar.AsNeeded
                    width: 6
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: timersVScroll.pressed ? palette.highlight : "#4c4c58"
                        opacity: timersVScroll.active ? 0.85 : 0.35
                    }
                }

                model: AppContext.timerManager
                delegate: Item {
                    id: delegateRoot
                    width: ListView.view.width
                    height: timerCard.height
                    z: timerCard.isDragging ? 10 : 0

                    Behavior on y {
                        enabled: !timerCard.isDragging
                        NumberAnimation { duration: 200; easing.type: Easing.OutQuad }
                    }

                    TimerControlCard {
                        id: timerCard
                        width: parent.width
                        timerIndex: index
                        onDeleteRequested: (timerId, timerName) => {
                            deleteTimerDialog.targetTimerId = timerId
                            deleteTimerDialog.targetTimerName = timerName
                            deleteTimerDialog.open()
                        }
                    }
                }
            }
        }
    }

    // Single shared delete-timer confirmation dialog (hoisted out of per-card TimerControlCard delegates)
    FohDialog {
        id: deleteTimerDialog
        title: "Delete Timer"
        subtitle: "This timer will be removed immediately"
        iconName: "trash"
        destructive: true
        acceptText: "Delete Timer"
        rejectText: "Cancel"
        width: 400
        property string targetTimerId: ""
        property string targetTimerName: ""

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: "Are you sure you want to delete this timer?"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: "#d8dae4"
                lineHeight: 1.4
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: rmTimerNameLbl.implicitHeight + 16
                radius: 6
                color: "#15151a"
                border.width: 1
                border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                Label {
                    id: rmTimerNameLbl
                    anchors.fill: parent
                    anchors.margins: 8
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: deleteTimerDialog.targetTimerName
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.bold: true
                    color: "#f2f3f8"
                    elide: Text.ElideRight
                }
            }
        }

        onAccepted: {
            if (deleteTimerDialog.targetTimerId !== "") {
                AppContext.timerManager.removeTimer(deleteTimerDialog.targetTimerId)
                deleteTimerDialog.targetTimerId = ""
            }
        }
    }

    FohDialog {
        id: renameDialog
        title: "Rename Arrangement"
        subtitle: sourceName !== "" ? ("Current: " + sourceName) : "Update arrangement name"
        iconName: "rename"
        acceptText: "Rename"
        rejectText: "Cancel"
        acceptEnabled: renameNameField.text.trim() !== ""
        width: 420

        property string sourceName: ""
        property alias nameInput: renameNameField.text

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "NEW ARRANGEMENT NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: renameNameField
                Layout.fillWidth: true
                placeholderText: "Enter arrangement name..."
                onAccepted: if (renameDialog.acceptEnabled) renameDialog.accept()
            }
        }

        onAccepted: {
            if (AppContext.slideDeckModel.deck && renameNameField.text.trim() !== "") {
                AppContext.slideDeckModel.deck.renameArrangement(sourceName, renameNameField.text.trim())
                servicesView.triggerAutoSave()
            }
        }

        onOpened: {
            Qt.callLater(function() {
                renameNameField.forceActiveFocus()
                renameNameField.selectAll()
            })
        }
    }

    FohDialog {
        id: cloneDialog
        title: "Clone Arrangement"
        subtitle: sourceName !== "" ? ("Duplicating: " + sourceName) : "Create a copy of this arrangement"
        iconName: "copy"
        acceptText: "Clone"
        rejectText: "Cancel"
        acceptEnabled: nameField.text.trim() !== ""
        width: 420

        property string sourceName: ""
        property alias nameInput: nameField.text

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "NEW ARRANGEMENT NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: nameField
                Layout.fillWidth: true
                placeholderText: "Enter arrangement name..."
                onAccepted: if (cloneDialog.acceptEnabled) cloneDialog.accept()
            }
        }

        onAccepted: {
            if (AppContext.slideDeckModel.deck && nameField.text.trim() !== "") {
                AppContext.slideDeckModel.deck.cloneArrangement(sourceName, nameField.text.trim())
                AppContext.slideDeckModel.deck.activeArrangementName = nameField.text.trim()
                servicesView.triggerAutoSave()
            }
        }

        onOpened: {
            Qt.callLater(function() {
                nameField.forceActiveFocus()
                nameField.cursorPosition = nameField.text.length
            })
        }
    }

    Loader {
        id: componentConflictDialogLoader
        active: false
        sourceComponent: Component {
            FohDialog {
                id: componentConflictDialog
                title: "Component Already Defined"
                subtitle: "\"" + newComponent + "\" already exists in this slide deck with different slide content"
                iconName: "component-tag-menu"
                acceptText: "Use Existing Definition"
                rejectText: "Cancel"
                width: 560

                property int targetSlideIndex: -1
                property string oldComponent: ""
                property string newComponent: ""
                property string currentPreview: ""
                property string existingPreview: ""
                property int currentSlideCount: 1
                property int existingSlideCount: 1

                contentItem: ColumnLayout {
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        lineHeight: 1.35
                        color: "#d8dae4"
                        text: "Each component type shares a single definition across the slide deck. Changing this group to \"" +
                              componentConflictDialog.newComponent +
                              "\" will replace its slide text with the existing \"" +
                              componentConflictDialog.newComponent + "\" definition:"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        // Current Selected Slide Group Preview
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 160
                            radius: 6
                            color: "#14151a"
                            border.color: "#2e303c"
                            border.width: 1

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 1
                                spacing: 0

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 28
                                    topLeftRadius: 5
                                    topRightRadius: 5
                                    color: "#1c1d24"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 9
                                        spacing: 6

                                        Rectangle {
                                            width: 8
                                            height: 8
                                            radius: 2
                                            color: window.getComponentColor(componentConflictDialog.oldComponent)
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: "SELECTED · " + (componentConflictDialog.oldComponent || "SLIDES")
                                            font.pixelSize: 9
                                            font.bold: true
                                            font.letterSpacing: 0.6
                                            color: "#9a9ca8"
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            text: componentConflictDialog.currentSlideCount +
                                                  (componentConflictDialog.currentSlideCount === 1 ? " slide" : " slides")
                                            font.pixelSize: 10
                                            color: "#767886"
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; height: 1; color: "#262832" }

                                ScrollView {
                                    id: currentPrevScroll
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    contentWidth: availableWidth
                                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                    Label {
                                        width: currentPrevScroll.availableWidth
                                        padding: 10
                                        text: componentConflictDialog.currentPreview
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 12
                                        color: "#c4c6d4"
                                    }
                                }
                            }
                        }

                        // Existing Component Definition Preview
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 160
                            radius: 6
                            color: "#14151a"
                            border.color: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.48)
                            border.width: 1

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 1
                                spacing: 0

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 28
                                    topLeftRadius: 5
                                    topRightRadius: 5
                                    color: "#1e1f27"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 9
                                        spacing: 6

                                        Rectangle {
                                            width: 8
                                            height: 8
                                            radius: 2
                                            color: window.getComponentColor(componentConflictDialog.newComponent)
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: "EXISTING · " + componentConflictDialog.newComponent
                                            font.pixelSize: 9
                                            font.bold: true
                                            font.letterSpacing: 0.6
                                            color: "#f0f2f8"
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            text: componentConflictDialog.existingSlideCount +
                                                  (componentConflictDialog.existingSlideCount === 1 ? " slide" : " slides")
                                            font.pixelSize: 10
                                            color: "#9a9ca8"
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2d38" }

                                ScrollView {
                                    id: existingPrevScroll
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    contentWidth: availableWidth
                                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                    Label {
                                        width: existingPrevScroll.availableWidth
                                        padding: 10
                                        text: componentConflictDialog.existingPreview
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 12
                                        color: "#eef0f6"
                                    }
                                }
                            }
                        }
                    }
                }

                onAccepted: {
                    if (targetSlideIndex >= 0 && newComponent !== "") {
                        servicesView.applyComponentChange(targetSlideIndex, newComponent)
                    }
                }
            }
        }
    }
}

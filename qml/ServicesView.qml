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
        var tmpl = AppContext.settingsManager.arrangementPrefix;
        if (!tmpl) return "";
        var d = AppContext.showModel.activeShow ? AppContext.showModel.activeShow.serviceDate : new Date();
        var leader = AppContext.showModel.activeShow ? AppContext.showModel.activeShow.leaderName : "";
        var yyyy = Qt.formatDate(d, "yyyy");
        var mm = Qt.formatDate(d, "MM");
        var dd = Qt.formatDate(d, "dd");
        var res = tmpl.replace("<YYYY>", yyyy).replace("<MM>", mm).replace("<DD>", dd).replace("<LEADER-NAME>", leader);
        return res.trim() + " ";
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
                        tooltipText: "Add Image Deck"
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
                    Dialog {
                        id: loadServiceDialog
                        title: "Load Service"
                        standardButtons: Dialog.Cancel
                        width: 400
                        height: 500
                        parent: Overlay.overlay
                        anchors.centerIn: parent
                        focus: true

                property var allShows: []
                property var filteredShows: []

                onOpened: {
                    allShows = AppContext.showModel.getAvailableShows()
                    filterShows()
                    Qt.callLater(function() {
                        searchInput.forceActiveFocus()
                    })
                }

                function filterShows() {
                    let term = searchInput.text.toLowerCase()
                    if (term === "") {
                        filteredShows = allShows
                    } else {
                        filteredShows = allShows.filter(s => s.title.toLowerCase().includes(term))
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    
                    TextField {
                        id: searchInput
                        Layout.fillWidth: true
                        placeholderText: "Search services..."
                        onTextChanged: {
                            loadServiceDialog.filterShows()
                            loadServiceList.currentIndex = -1
                        }
                        Keys.onUpPressed: (event) => {
                            if (loadServiceList.currentIndex > 0) loadServiceList.currentIndex--
                            else if (loadServiceList.currentIndex === -1 && loadServiceList.count > 0) loadServiceList.currentIndex = loadServiceList.count - 1
                            event.accepted = true
                        }
                        Keys.onDownPressed: (event) => {
                            if (loadServiceList.currentIndex < loadServiceList.count - 1) loadServiceList.currentIndex++
                            else if (loadServiceList.currentIndex === -1 && loadServiceList.count > 0) loadServiceList.currentIndex = 0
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
                    
                    ListView {
                        id: loadServiceList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: loadServiceDialog.filteredShows
                        clip: true
                        currentIndex: -1
                        delegate: ItemDelegate {
                            width: ListView.view.width
                            text: modelData.title
                            highlighted: ListView.isCurrentItem
                            onClicked: {
                                AppContext.showModel.loadShow(modelData.path)
                                loadServiceDialog.close()
                                slideGrid.currentIndex = 0
                                AppContext.displayEngine.jumpToSlide(0)
                            }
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
                    Dialog {
                        id: newServiceDialog
                        title: "New Service"
                        standardButtons: Dialog.Ok | Dialog.Cancel
                        width: 300
                        parent: Overlay.overlay
                        anchors.centerIn: parent
                        focus: true

                property bool hasManualName: false

                function updateAutoName() {
                    if (!hasManualName) {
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
                
                ColumnLayout {
                    anchors.fill: parent
                    Label {
                        text: "Service Date:"
                    }
                    Button {
                        id: newServiceDateInput
                        Layout.fillWidth: true
                        property var selectedDate: new Date()
                        onSelectedDateChanged: newServiceDialog.updateAutoName()
                        text: Qt.formatDate(selectedDate, "yyyy-MM-dd")

                        onClicked: datePopup.open()

                        Popup {
                            id: datePopup
                            width: 300
                            height: 350
                            modal: true
                            focus: true
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                            parent: Overlay.overlay
                            anchors.centerIn: parent

                            background: Rectangle {
                                color: palette.window
                                border.color: palette.dark
                                border.width: 1
                                radius: 8
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                RowLayout {
                                    Layout.fillWidth: true
                                    ToolButton {
                                        text: "◀"
                                        onClicked: {
                                            if (monthGrid.month === 0) {
                                                monthGrid.month = 11
                                                monthGrid.year--
                                            } else {
                                                monthGrid.month--
                                            }
                                        }
                                    }
                                    Label {
                                        text: monthGrid.title
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        font.bold: true
                                    }
                                    ToolButton {
                                        text: "▶"
                                        onClicked: {
                                            if (monthGrid.month === 11) {
                                                monthGrid.month = 0
                                                monthGrid.year++
                                            } else {
                                                monthGrid.month++
                                            }
                                        }
                                    }
                                }
                                DayOfWeekRow {
                                    locale: monthGrid.locale
                                    Layout.fillWidth: true
                                }
                                MonthGrid {
                                    id: monthGrid
                                    month: newServiceDateInput.selectedDate.getMonth()
                                    year: newServiceDateInput.selectedDate.getFullYear()
                                    locale: Qt.locale()
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    delegate: Rectangle {
                                        property bool isSelected: Qt.formatDate(model.date, "yyyy-MM-dd") === Qt.formatDate(newServiceDateInput.selectedDate, "yyyy-MM-dd")
                                        color: isSelected ? palette.highlight : (model.month === monthGrid.month ? "transparent" : palette.mid)
                                        radius: 4
                                        Label {
                                            anchors.centerIn: parent
                                            text: model.day
                                            color: parent.isSelected ? palette.highlightedText : (model.month === monthGrid.month ? palette.text : palette.windowText)
                                        }
                                    }

                                    onClicked: (date) => {
                                        newServiceDateInput.selectedDate = date
                                        datePopup.close()
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        text: "Service Leader:"
                    }
                    ComboBox {
                        id: newServiceLeaderCombo
                        Layout.fillWidth: true
                        model: AppContext.settingsManager.leaderNames
                        onCurrentTextChanged: newServiceDialog.updateAutoName()
                    }
                    Label {
                        text: "Service Name:"
                    }
                    TextField {
                        id: newServiceInput
                        Layout.fillWidth: true
                        placeholderText: "e.g., Sunday Morning"
                        onTextEdited: newServiceDialog.hasManualName = true
                        onAccepted: newServiceDialog.accept()
                    }
                }
            }
                }
            }
            
            Dialog {
                id: removeServicesDialog
                title: "Remove Services"
                standardButtons: Dialog.Close
                width: 500
                height: 600
                parent: Overlay.overlay
                anchors.centerIn: parent
                
                property var allShows: []
                
                onOpened: {
                    allShows = AppContext.showModel.getShowsWithDecks()
                }
                
                ColumnLayout {
                    anchors.fill: parent
                    
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: removeServicesDialog.allShows
                        clip: true
                        spacing: 2
                        
                        delegate: Rectangle {
                            width: ListView.view.width
                            height: contentLayout.implicitHeight + 10
                            color: isHovered.hovered ? palette.alternateBase : "transparent"
                            border.color: palette.mid
                            border.width: 1
                            radius: 4
                            
                            property bool isExpanded: false
                            
                            HoverHandler {
                                id: isHovered
                            }
                            
                            ColumnLayout {
                                id: contentLayout
                                anchors.fill: parent
                                anchors.margins: 5
                                
                                RowLayout {
                                    Layout.fillWidth: true
                                    
                                    ToolButton {
                                        text: "⊖" // Minus icon
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                                        palette.buttonText: "red"
                                        onClicked: {
                                            confirmRemoveServiceDialog.showPath = modelData.path
                                            confirmRemoveServiceDialog.showTitle = modelData.title
                                            confirmRemoveServiceDialog.open()
                                        }
                                    }
                                    
                                    Label {
                                        text: modelData.title
                                        font.bold: true
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                                        Layout.fillWidth: true
                                    }
                                    
                                    ToolButton {
                                        text: isExpanded ? "▲" : "▼"
                                        onClicked: isExpanded = !isExpanded
                                    }
                                }
                                
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    visible: isExpanded
                                    Layout.leftMargin: 40
                                    
                                    Repeater {
                                        model: modelData.decks
                                        delegate: Label {
                                            text: "• " + modelData
                                            color: palette.text
                                            font.pixelSize: 13
                                        }
                                    }
                                    
                                    Label {
                                        text: "No slide decks found."
                                        visible: modelData.decks.length === 0
                                        color: palette.mid
                                        font.pixelSize: 13
                                    }
                                }
                            }
                        }
                    }
                }
            }
            
            Dialog {
                id: confirmRemoveServiceDialog
                title: "Confirm Removal"
                standardButtons: Dialog.Yes | Dialog.No
                parent: Overlay.overlay
                anchors.centerIn: parent
                
                property string showPath: ""
                property string showTitle: ""
                
                onAccepted: {
                    AppContext.showModel.removeShow(showPath)
                    removeServicesDialog.allShows = AppContext.showModel.getShowsWithDecks()
                }
                
                Label {
                    text: "Are you sure you want to completely delete the service '" + confirmRemoveServiceDialog.showTitle + "'?\n\nThis cannot be undone."
                    wrapMode: Text.WordWrap
                    width: 300
                }
            }

            Dialog {
                id: newBlankDeckDialog
                title: "New Image Deck"
                standardButtons: Dialog.Ok | Dialog.Cancel
                width: 300
                parent: Overlay.overlay
                anchors.centerIn: parent
                focus: true

                onOpened: {
                    deckNameInput.text = "Images"
                    Qt.callLater(function() {
                        deckNameInput.forceActiveFocus()
                        deckNameInput.selectAll()
                    })
                }

                onAccepted: {
                    AppContext.showModel.addBlankDeck(deckNameInput.text)
                }

                ColumnLayout {
                    anchors.fill: parent
                    
                    TextField {
                        id: deckNameInput
                        Layout.fillWidth: true
                        placeholderText: "Deck Name"
                        onAccepted: {
                            newBlankDeckDialog.accept()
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
                    Dialog {
                        id: loadLyricsDialog
                        title: "Add Slide Deck"
                        standardButtons: Dialog.Close
                        width: 400
                        height: 520
                        parent: Overlay.overlay
                        anchors.centerIn: parent
                        focus: true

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

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    // Filter Chips (All / Lyrics / Images) — matches Slide Decks view
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Repeater {
                            model: [
                                { key: "all", label: "All" },
                                { key: "lyrics", label: "Lyrics" },
                                { key: "images", label: "Images" }
                            ]
                            delegate: AbstractButton {
                                id: dlgFilterChip
                                Layout.fillWidth: true
                                implicitHeight: 24
                                focusPolicy: Qt.NoFocus
                                property bool isActive: loadLyricsDialog.deckFilter === modelData.key
                                onClicked: {
                                    loadLyricsDialog.deckFilter = modelData.key
                                    loadLyricsDialog.filterDecks()
                                    loadLyricsList.currentIndex = -1
                                    lyricsSearchInput.forceActiveFocus()
                                }
                                background: Rectangle {
                                    radius: 4
                                    color: dlgFilterChip.isActive
                                           ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.22)
                                           : (dlgFilterChip.hovered ? "#2a2a30" : "#202024")
                                    border.color: dlgFilterChip.isActive ? palette.highlight : "#32323a"
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: modelData.label
                                    font.pixelSize: 11
                                    font.bold: dlgFilterChip.isActive
                                    color: dlgFilterChip.isActive ? "#ffffff" : "#a0a0ac"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    TextField {
                        id: lyricsSearchInput
                        Layout.fillWidth: true
                        placeholderText: "Search library..."
                        selectByMouse: true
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
                    
                    ListView {
                        id: loadLyricsList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: loadLyricsDialog.filteredDecks
                        clip: true
                        currentIndex: -1
                        onModelChanged: currentIndex = -1

                        ScrollBar.vertical: ScrollBar {
                            id: loadLyricsScrollBar
                            policy: ScrollBar.AsNeeded
                            width: 8
                            hoverEnabled: true
                            active: loadLyricsList.moving || hovered || pressed

                            contentItem: Rectangle {
                                implicitWidth: 6
                                radius: width / 2
                                color: loadLyricsScrollBar.pressed ? palette.highlight : (loadLyricsScrollBar.hovered ? "#888888" : "#555555")
                                opacity: loadLyricsScrollBar.active ? 0.8 : (loadLyricsScrollBar.size < 1.0 ? 0.35 : 0.0)
                                Behavior on opacity { NumberAnimation { duration: 200 } }
                            }
                            background: Rectangle {
                                implicitWidth: 8
                                color: "transparent"
                            }
                        }

                        delegate: ItemDelegate {
                            width: ListView.view.width
                            text: modelData.title
                            leftPadding: 15
                            rightPadding: modelData.isImageDeck ? 54 : 15
                            highlighted: ListView.isCurrentItem
                            onClicked: {
                                AppContext.showModel.addDeck(modelData.path)
                            }

                            Rectangle {
                                visible: modelData.isImageDeck === true
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                radius: 3
                                color: "#163022"
                                border.color: "#22c55e"
                                border.width: 1
                                implicitWidth: dlgImgBadgeLbl.implicitWidth + 8
                                implicitHeight: 16
                                Label {
                                    id: dlgImgBadgeLbl
                                    anchors.centerIn: parent
                                    text: "IMG"
                                    font.pixelSize: 9
                                    font.bold: true
                                    color: "#86efac"
                                }
                            }
                        }
                    }
                }
            }
                }
            }

            Dialog {
                id: confirmRemoveDeckDialog
                title: "Confirm Removal"
                standardButtons: Dialog.Yes | Dialog.No
                parent: Overlay.overlay
                anchors.centerIn: parent

                property int indexToRemove: -1
                property string nameToRemove: ""

                Label {
                    text: "Are you sure you want to remove '" + confirmRemoveDeckDialog.nameToRemove + "' from the service?"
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
                            onClicked: changeComponentMenu.open()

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
                                    model: AppContext.slideDeckModel.availableComponentNames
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
                                                AppContext.slideDeckModel.splitComponentGroup(slideGrid.currentIndex, modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }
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
                    let key = (name || "Default").replace(/\.fohl$/i, "");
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
                            AppContext.showModel.setActiveIndex(AppContext.showModel.activeIndex + 1);
                            slideGrid.currentIndex = 0;
                            AppContext.displayEngine.jumpToSlide(0);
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
                            AppContext.showModel.setActiveIndex(AppContext.showModel.activeIndex - 1);
                            slideGrid.currentIndex = AppContext.slideDeckModel.rowCount() - 1;
                            AppContext.displayEngine.jumpToSlide(slideGrid.currentIndex);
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
                            showBackground: showBackgroundsSwitch.checked
                            globalBackgroundMedia: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.globalBackgroundMedia : ""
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

            property var previewData: ({})

            function hasAnyActiveMonitor() {
                for (let i = 0; i < monitorPreviewsRepeater.count; ++i) {
                    let it = monitorPreviewsRepeater.itemAt(i)
                    if (it && it.monitorActive) return true
                }
                return false
            }

            function refreshPreviewData(force) {
                if (!force && !hasAnyActiveMonitor()) return
                if (AppContext.displayEngine) {
                    let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                    if (liveIndex >= 0) {
                        monitorsLayout.previewData = AppContext.slideDeckModel.getSlideDataForPreview(liveIndex)
                    }
                }
            }

            Connections {
                target: AppContext.displayEngine
                function onCurrentSlideChanged() {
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

                    sourceComponent: Rectangle {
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
                                    Label {
                                        text: monitorsLayout.previewData.layouts
                                              ? (monitorsLayout.previewData.layouts[monitorPreviewLoader.screenName] || (monitorPreviewLoader.screenName === "Stage" ? "StageDefault" : "Default"))
                                              : (monitorPreviewLoader.screenName === "Stage" ? "StageDefault" : "Default")
                                        font.pixelSize: 9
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
                                        layoutName: monitorsLayout.previewData.layouts ? (monitorsLayout.previewData.layouts[monitorPreviewLoader.screenName] || (monitorPreviewLoader.screenName === "Stage" ? "StageDefault" : "Default")) : (monitorPreviewLoader.screenName === "Stage" ? "StageDefault" : "Default")
                                        sharedLayoutProps: slideGrid.getCachedLayoutProps(layoutName)
                                        slideText: monitorsLayout.previewData.slideText || ""
                                        nextSlideText: monitorsLayout.previewData.nextSlideText || ""
                                        showBackground: true
                                        globalBackgroundMedia: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.globalBackgroundMedia : ""
                                        foregroundMedia: monitorsLayout.previewData.foregroundMedia || ""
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
                            border.color: (AppContext.displayEngine && AppContext.displayEngine.isRunning)
                                          ? Qt.rgba(0.13, 0.77, 0.37, 0.50)
                                          : "#2e2e38"
                            border.width: 1
                            z: 10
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
    Dialog {
        id: deleteTimerDialog
        title: "Delete Timer"
        standardButtons: Dialog.Yes | Dialog.No
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        padding: 20
        width: 340
        property string targetTimerId: ""
        property string targetTimerName: ""

        Label {
            width: parent.width
            text: "Delete the timer '" + deleteTimerDialog.targetTimerName + "'?"
            wrapMode: Text.WordWrap
            color: "#d4d4dc"
        }

        onAccepted: {
            if (deleteTimerDialog.targetTimerId !== "") {
                AppContext.timerManager.removeTimer(deleteTimerDialog.targetTimerId)
                deleteTimerDialog.targetTimerId = ""
            }
        }
    }
    
    Dialog {
        id: renameDialog
        title: "Rename Arrangement"
        standardButtons: Dialog.Ok | Dialog.Cancel
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        width: 400
        
        property string sourceName: ""
        property alias nameInput: renameNameField.text

        background: Rectangle {
            color: palette.window
            border.color: palette.dark
            border.width: 1
            radius: 8
        }

        ColumnLayout {
            anchors.fill: parent
            Label { text: "New Arrangement Name:" }
            TextField {
                id: renameNameField
                Layout.fillWidth: true
                selectByMouse: true
                onAccepted: renameDialog.accept()
            }
        }
        
        onAccepted: {
            if (AppContext.slideDeckModel.deck) {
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
    
    Dialog {
        id: cloneDialog
        title: "Clone Arrangement"
        standardButtons: Dialog.Ok | Dialog.Cancel
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        focus: true
        width: 400
        
        property string sourceName: ""
        property alias nameInput: nameField.text

        background: Rectangle {
            color: palette.window
            border.color: palette.dark
            border.width: 1
            radius: 8
        }

        ColumnLayout {
            anchors.fill: parent
            Label { text: "New Arrangement Name:" }
            TextField {
                id: nameField
                Layout.fillWidth: true
                selectByMouse: true
                onAccepted: cloneDialog.accept()
            }
        }
        
        onAccepted: {
            if (AppContext.slideDeckModel.deck) {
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
}

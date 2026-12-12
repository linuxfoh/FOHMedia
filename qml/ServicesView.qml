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
        newServiceDialog.visible ||
        newBlankDeckDialog.visible ||
        loadLyricsDialog.visible ||
        loadServiceDialog.visible ||
        removeServicesDialog.visible ||
        confirmRemoveServiceDialog.visible ||
        confirmRemoveDeckDialog.visible ||
        renameDialog.visible ||
        cloneDialog.visible ||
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
        newServiceInput.text = ""
        newServiceDialog.open()
    }

    function openAddImageDeckDialog() {
        newBlankDeckDialog.open()
    }

    function openAddLyricsDialog() {
        loadLyricsDialog.open()
    }

    function openLoadServiceDialog() {
        loadServiceDialog.open()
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
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "📄" // New icon
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "New Service"
                            shortcut: "Ctrl+N"
                        }
                        onClicked: servicesView.openNewServiceDialog()
                    }
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "🖼️"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "Add Image Deck"
                            shortcut: "Ctrl+I"
                        }
                        onClicked: servicesView.openAddImageDeckDialog()
                    }
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "🎵" // Lyrics icon
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "Add Slide Deck"
                            shortcut: "Ctrl+D"
                        }
                        onClicked: servicesView.openAddLyricsDialog()
                    }
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "⊕" // Plus/Load icon
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "Load Service"
                            shortcut: "Ctrl+S"
                        }
                        onClicked: servicesView.openLoadServiceDialog()
                    }
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "⎘" // Import icon
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "Import Service"
                        }
                        onClicked: serviceFileDialog.open()
                    }
                    ToolButton {
                        focusPolicy: Qt.NoFocus
                        text: "🗑️" // Trash icon
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "Remove Services"
                        }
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

                                    ToolButton {
                                        text: "✕"
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14
                                        onClicked: {
                                            if (showObj) AppContext.showModel.unloadShow(showObj.name);
                                        }
                                        FohToolTip {
                                            visible: parent.hovered
                                            text: "Unload Service"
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

                                                Label {
                                                    text: "≡"
                                                    color: deckMouseArea.drag.active ? palette.highlight : (deckCardContainer.itemIsActive ? palette.highlightedText : palette.mid)
                                                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 16 : 18
                                                    Layout.alignment: Qt.AlignVCenter
                                                }

                                                Label {
                                                    text: deckCardContainer.itemDeckName
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    color: deckCardContainer.itemIsActive ? palette.highlightedText : palette.text
                                                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 14
                                                }

                                                Label {
                                                    text: "🎥"
                                                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14
                                                    visible: deckCardContainer.itemHasBgVideo
                                                    color: deckCardContainer.itemIsActive ? palette.highlightedText : palette.text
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

                                                ToolButton {
                                                    text: "🗑️"
                                                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14
                                                    FohToolTip {
                                                        visible: parent.hovered
                                                        text: "Remove Lyrics"
                                                    }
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
                ToolButton {
                    id: editArrangementBtn
                    focusPolicy: Qt.NoFocus
                    text: "✎"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                    FohToolTip {
                        visible: parent.hovered
                        text: "Edit Arrangement"
                        shortcut: "Ctrl+E"
                    }
                    checkable: true
                    checked: servicesView.isEditingArrangement
                    onClicked: servicesView.toggleEditArrangement()
                }
                ToolButton {
                    id: cloneArrangementBtn
                    focusPolicy: Qt.NoFocus
                    text: "⧉" // Two joined squares (Clone)
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                    FohToolTip {
                        visible: parent.hovered
                        text: "Clone Arrangement"
                        shortcut: "Ctrl+C"
                    }
                    onClicked: servicesView.openCloneArrangementDialog()
                }
                ToolButton {
                    id: renameArrangementBtn
                    focusPolicy: Qt.NoFocus
                    text: "Ab" // Text for rename
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                    FohToolTip {
                        visible: parent.hovered
                        text: "Rename Arrangement"
                        shortcut: "Ctrl+R"
                    }
                    onClicked: servicesView.openRenameArrangementDialog()
                }
            }

            // Editable Arrangement Editor
            GroupBox {
                id: arrangementGroup
                Layout.fillWidth: true
                visible: servicesView.isEditingArrangement
                
                label: RowLayout {
                    spacing: 8
                    
                    Label {
                        text: "Arrangement Editor"
                        font.bold: true
                    }
                    Rectangle {
                        width: 1
                        height: 24
                        color: Qt.rgba(1, 1, 1, 0.2)
                        Layout.alignment: Qt.AlignVCenter
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                    }

                    ToolButton {
                        id: insertSlideBtn
                        focusPolicy: Qt.NoFocus
                        text: "+"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {

                            visible: parent.hovered

                            text: "Insert Blank Slide"

                        }
                        onClicked: {
                            if (slideGrid.currentIndex >= 0) {
                                AppContext.slideDeckModel.insertBlankSlideAfter(slideGrid.currentIndex)
                            }
                        }
                    }
                    
                    ToolButton {
                        id: removeSlideBtn
                        focusPolicy: Qt.NoFocus
                        text: "-"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {

                            visible: parent.hovered

                            text: "Remove Slide"

                        }
                        onClicked: {
                            if (slideGrid.currentIndex >= 0) {
                                AppContext.slideDeckModel.removeSlideAndSave(slideGrid.currentIndex)
                            }
                        }
                    }
                    
                    Button {
                        id: changeComponentBtn
                        focusPolicy: Qt.NoFocus
                        text: "Change Component ▾"
                        FohToolTip {

                            visible: parent.hovered

                            text: "Split into new component group"

                        }
                        enabled: slideGrid.currentIndex >= 0
                        onClicked: {
                            changeComponentMenu.open()
                        }

                        Menu {
                            id: changeComponentMenu
                            y: changeComponentBtn.height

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
                }
                
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8
                
                Label {
                    text: "Available Components"
                    font.bold: true
                }
                
                Flow {
                    id: availableFlow
                    Layout.fillWidth: true
                    spacing: 4

                    move: Transition {
                        NumberAnimation { properties: "x,y"; duration: 250; easing.type: Easing.OutQuad }
                    }
                    add: Transition {
                        NumberAnimation { properties: "x,y"; duration: 250; easing.type: Easing.OutQuad }
                    }
                    
                    Repeater {
                        model: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.componentNames : []
                        delegate: Item {
                            id: availableWrapper
                            property bool isDragging: false
                            property int calculatedWidth: availableLabel.implicitWidth + 32
                            width: calculatedWidth
                            height: 32
                            property string dragText: modelData
                            
                            Rectangle {
                                id: availablePill
                                width: availableWrapper.calculatedWidth
                                height: 32
                                radius: 2
                                color: window.getComponentColor(modelData)
                                border.color: Qt.lighter(color, 1.2)
                                border.width: 1
                                z: availableWrapper.isDragging ? 100 : 1
                                
                                Label {
                                    id: availableLabel
                                    text: modelData
                                    anchors.centerIn: parent
                                    font.bold: true
                                    color: availablePill.color.hslLightness > 0.5 ? "black" : "white"
                                }
                                
                                Drag.active: availableMouseArea.drag.active
                                Drag.supportedActions: Qt.CopyAction
                                Drag.source: availableWrapper
                                Drag.hotSpot.x: width / 2
                                Drag.hotSpot.y: height / 2
                                
                                states: [
                                    State {
                                        when: availableWrapper.isDragging
                                        ParentChange { target: availablePill; parent: arrangementGroup }
                                    }
                                ]
                                
                                MouseArea {
                                    id: availableMouseArea
                                    anchors.fill: parent
                                    drag.target: availablePill
                                    cursorShape: Qt.OpenHandCursor
                                    
                                    onPressed: {
                                        cursorShape = Qt.ClosedHandCursor
                                        availableWrapper.isDragging = true
                                    }
                                    onReleased: {
                                        cursorShape = Qt.OpenHandCursor
                                        availablePill.Drag.drop()
                                        availableWrapper.isDragging = false
                                        releaseTimer.start()
                                    }
                                    
                                    Timer {
                                        id: releaseTimer
                                        interval: 10
                                        onTriggered: {
                                            if (servicesView.activeInsertIndex !== -1) {
                                                AppContext.arrangementModel.removeComponent(servicesView.activeInsertIndex);
                                                servicesView.activeInsertIndex = -1;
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
                    color: window.palette.mid
                }
                
                Label {
                    text: "Current Arrangement Sequence"
                    font.bold: true
                }
                
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(40, sequenceFlow.implicitHeight)
                    DropArea {
                        id: sequenceOuterDropArea
                        anchors.fill: parent
                        
                        onEntered: (drag) => {
                            if (drag.source && drag.source.parent === availableFlow) {
                                let text = drag.source.dragText;
                                if (servicesView.activeInsertIndex === -1 && text) {
                                    AppContext.arrangementModel.appendComponent(text);
                                    servicesView.activeInsertIndex = AppContext.arrangementModel.rowCount() - 1;
                                }
                            }
                        }
                        
                        onExited: {
                            // Only remove if we actually left the DropArea entirely.
                            // The release timer handles drops outside the window.
                        }
                        
                        onDropped: (drop) => {
                            if (servicesView.activeInsertIndex !== -1) {
                                servicesView.activeInsertIndex = -1; // Commit!
                                drop.accept();
                                servicesView.triggerAutoSave();
                            } else if (drop.source && drop.source.dragText) {
                                let text = drop.source.dragText;
                                if (text) {
                                    servicesView.triggerAutoSave();
                                    AppContext.arrangementModel.appendComponent(text);
                                }
                                drop.accept();
                            }
                        }
                        
                        Flow {
                            id: sequenceFlow
                            anchors.fill: parent
                            spacing: 4
                            
                            move: Transition {
                                NumberAnimation { properties: "x,y"; duration: 250; easing.type: Easing.OutQuad }
                            }
                            add: Transition {
                                NumberAnimation { properties: "x,y"; duration: 250; easing.type: Easing.OutQuad }
                            }
                            
                            Repeater {
                                model: AppContext.arrangementModel
                                delegate: Item {
                                    id: sequenceWrapper
                                    property int itemIndex: index
                                    property int calculatedWidth: sequenceLabel.implicitWidth + 48
                                    width: calculatedWidth
                                    height: 32
                                    
                                    Rectangle {
                                        id: sequencePill
                                        height: 32
                                        width: sequenceWrapper.calculatedWidth
                                        radius: 2
                                        opacity: index === servicesView.activeInsertIndex ? 0 : 1
                                        color: window.getComponentColor(model.componentName)
                                        border.color: Qt.lighter(color, 1.2)
                                        border.width: 1
                                        z: sequenceMouseArea.drag.active ? 100 : 1
                                        
                                        Label {
                                            id: sequenceLabel
                                            text: model.componentName
                                            anchors.verticalCenter: parent.verticalCenter
                                            anchors.left: parent.left
                                            anchors.leftMargin: 16
                                            font.bold: true
                                            color: sequencePill.color.hslLightness > 0.5 ? "black" : "white"
                                        }
                                        
                                        ToolButton {
                                            anchors.right: parent.right
                                            anchors.rightMargin: 4
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 24
                                            height: 24
                                            padding: 0
                                            text: "✕"
                                            font.pixelSize: 12
                                            onClicked: {
                                                servicesView.triggerAutoSave();
                                                AppContext.arrangementModel.removeComponent(index);
                                            }
                                        }
                                        
                                        Drag.active: sequenceMouseArea.drag.active
                                        Drag.supportedActions: Qt.MoveAction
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
                                            anchors.rightMargin: 32
                                            drag.target: sequencePill
                                            cursorShape: Qt.OpenHandCursor
                                            
                                            onPressed: cursorShape = Qt.ClosedHandCursor
                                            onReleased: {
                                                cursorShape = Qt.OpenHandCursor
                                                servicesView.triggerAutoSave();
                                            }
                                        }
                                    }
                                    
                                    DropArea {
                                        id: sequenceDropArea
                                        anchors.fill: parent
                                        
                                        onPositionChanged: (drag) => {
                                            let sourceIsAvailable = (drag.source && drag.source.parent === availableFlow);
                                            let sourceIsSequence = (drag.source && drag.source.parent === sequenceFlow);
                                            
                                            if (sourceIsAvailable && servicesView.activeInsertIndex !== -1) {
                                                let insertIndex = drag.x < width / 2 ? index : index + 1;
                                                let fromIndex = servicesView.activeInsertIndex;
                                                
                                                if (fromIndex !== insertIndex) {
                                                    if (fromIndex < insertIndex) insertIndex--;
                                                    if (fromIndex !== insertIndex) {
                                                        servicesView.triggerAutoSave();
                                                        AppContext.arrangementModel.moveComponent(fromIndex, insertIndex);
                                                        servicesView.activeInsertIndex = insertIndex;
                                                    }
                                                }
                                            } else if (sourceIsSequence) {
                                                let fromIndex = drag.source.itemIndex;
                                                let insertIndex = drag.x < width / 2 ? index : index + 1;
                                                
                                                if (fromIndex !== insertIndex) {
                                                    if (fromIndex < insertIndex) insertIndex--;
                                                    if (fromIndex !== insertIndex) {
                                                        servicesView.triggerAutoSave();
                                                        AppContext.arrangementModel.moveComponent(fromIndex, insertIndex);
                                                    }
                                                }
                                            }
                                        }
                                        
                                        onDropped: (drop) => {
                                            if (servicesView.activeInsertIndex !== -1) {
                                                servicesView.activeInsertIndex = -1;
                                                drop.accept();
                                                servicesView.triggerAutoSave();
                                            } else if (drop.source && drop.source.dragText) {
                                                let text = drop.source.dragText;
                                                let insertIndex = drop.x < width / 2 ? index : index + 1;
                                                if (text) {
                                                    servicesView.triggerAutoSave();
                                                    AppContext.arrangementModel.insertComponent(insertIndex, text);
                                                }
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

            // Read-only Arrangement Chips
            Flow {
                id: arrangementList
                Layout.fillWidth: true
                visible: !servicesView.isEditingArrangement
                spacing: 4
                clip: true
                bottomPadding: 17
                
                Repeater {
                    model: AppContext.arrangementModel
                    delegate: Rectangle {
                        width: componentText.implicitWidth + 32
                        height: 32
                        radius: 2
                    color: window.getComponentColor(componentName)
                    border.color: isActive ? window.palette.highlight : Qt.lighter(color, 1.2)
                    border.width: isActive ? 2 : 1
                    
                    Label {
                        id: componentText
                        anchors.centerIn: parent
                        text: componentName
                        font.bold: true
                        color: parent.color.hslLightness > 0.5 ? "black" : "white"
                    }
                    
                    MouseArea {
                        anchors.fill: parent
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
                            slideText: model.slideText
                            showBackground: showBackgroundsSwitch.checked
                            globalBackgroundMedia: AppContext.slideDeckModel.deck ? AppContext.slideDeckModel.deck.globalBackgroundMedia : ""
                            foregroundMedia: model.foregroundMedia ? model.foregroundMedia : ""
                            allowImageFallback: true
                            renderTimers: false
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
                        z: 9
                        smooth: true
                        antialiasing: true
                        source: {
                            let colorStr = palette.window.toString();
                            let svg = `<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"><path d="M0,0 L12,0 L12,12 A12,12 0 0,0 0,0 Z" fill="${colorStr}"/></svg>`;
                            return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
                        }
                    }

                    // Bottom-right corner hider (12x12)
                    Image {
                        anchors.bottom: parent.bottom
                        anchors.right: parent.right
                        width: 12
                        height: 12
                        z: 9
                        smooth: true
                        antialiasing: true
                        source: {
                            let colorStr = palette.window.toString();
                            let svg = `<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"><path d="M12,0 L12,12 L0,12 A12,12 0 0,0 12,0 Z" fill="${colorStr}"/></svg>`;
                            return "data:image/svg+xml;utf8," + encodeURIComponent(svg);
                        }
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
    
    // Right Panel - Monitors & Controls
    Rectangle {
        id: rightPanelRect
        SplitView.preferredWidth: 360
        SplitView.minimumWidth: 150
        color: palette.base
        
        ColumnLayout {
            id: monitorsLayout
            anchors.fill: parent
            anchors.margins: 10
            spacing: 15
            
            Label {
                text: "Monitors"
                font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                font.bold: true
            }
            property var previewData: ({})

            Connections {
                target: AppContext.displayEngine
                function onCurrentSlideChanged() {
                    if (AppContext.displayEngine) {
                        let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                        if (liveIndex >= 0) {
                            monitorsLayout.previewData = AppContext.slideDeckModel.getSlideDataForPreview(liveIndex)
                        }
                    }
                }
            }
            
            Connections {
                target: AppContext.slideDeckModel
                function onSlidesUpdated() {
                    if (AppContext.displayEngine) {
                        let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                        if (liveIndex >= 0) {
                            monitorsLayout.previewData = AppContext.slideDeckModel.getSlideDataForPreview(liveIndex)
                        }
                    }
                }
                function onSlidesRebuilt() {
                    if (AppContext.displayEngine) {
                        let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                        if (liveIndex >= 0) {
                            monitorsLayout.previewData = AppContext.slideDeckModel.getSlideDataForPreview(liveIndex)
                        }
                    }
                }
            }
            
            Component.onCompleted: {
                if (AppContext.displayEngine) {
                    let liveIndex = AppContext.displayEngine.currentSlideNumber - 1
                    if (liveIndex >= 0) {
                        monitorsLayout.previewData = AppContext.slideDeckModel.getSlideDataForPreview(liveIndex)
                    }
                }
            }

            Repeater {
                model: AppContext.screenModel
                delegate: ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    visible: !model.disabled
                    
                    RowLayout {
                        Layout.fillWidth: true
                        Switch {
                            id: monitorSwitch
                            focusPolicy: Qt.NoFocus
                            text: model.name
                            font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 14
                            checked: model.monitorEnabled
                            onCheckedChanged: model.monitorEnabled = checked

                            indicator: Rectangle {
                                implicitWidth: 40
                                implicitHeight: 22
                                x: monitorSwitch.leftPadding
                                y: parent.height / 2 - height / 2
                                radius: 11
                                color: monitorSwitch.checked ? palette.highlight : palette.mid
                                border.color: Qt.darker(color, 1.2)
                                border.width: 1

                                Rectangle {
                                    x: monitorSwitch.checked ? parent.width - width - 2 : 2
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
                                text: monitorSwitch.text
                                font: monitorSwitch.font
                                verticalAlignment: Text.AlignVCenter
                                leftPadding: monitorSwitch.indicator.width + monitorSwitch.spacing
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: width * (9/16)
                        color: "black"
                        border.color: palette.dark
                        visible: monitorSwitch.checked

                        SlidePreview {
                            anchors.fill: parent
                            layoutName: monitorsLayout.previewData.layouts ? (monitorsLayout.previewData.layouts[model.name] || (model.name === "Stage" ? "StageDefault" : "Default")) : (model.name === "Stage" ? "StageDefault" : "Default")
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

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: palette.mid
            }
            
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: "Timers"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 16 : 16
                    font.bold: true
                    Layout.fillWidth: true
                }
                Button {
                    text: "Add Timer"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 12
                    onClicked: {
                        AppContext.timerManager.addTimer("New Timer", 0, 0, new Date())
                    }
                }
            }
            
            ListView {
                id: timersList
                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                clip: true
                spacing: 5
                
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
                    }
                }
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

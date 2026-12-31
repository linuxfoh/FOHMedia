import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore
import QtQuick.Effects
import QtQuick.Shapes

Item {
    id: root
    width: StackView.view ? StackView.view.width : (parent ? parent.width : 0)
    height: StackView.view ? StackView.view.height : (parent ? parent.height : 0)

    property string libraryFilter: AppContext.lyricsModel ? AppContext.lyricsModel.libraryTypeFilter : "all" // "all" | "lyrics" | "images"
    property string editorMode: "lyrics" // "lyrics" | "images"
    property int replaceSlideIndex: -1
    readonly property bool capturesNavigationKeys: libraryList.activeFocus

    onLibraryFilterChanged: {
        if (AppContext.lyricsModel) {
            AppContext.lyricsModel.libraryTypeFilter = libraryFilter
        }
    }

    readonly property bool hasOpenDialog:
        slideMediaPickerDialog.visible ||
        newImageDeckDialog.visible ||
        newArrangementDialog.visible ||
        cloneArrangementDialog.visible ||
        renameArrangementDialog.visible ||
        bgVideoDialog.visible ||
        deleteDialog.visible ||
        addImageFilesDialog.visible ||
        importDialog.visible ||
        importProDialog.visible

    Connections {
        target: AppContext.lyricsModel
        function onCurrentDeckChanged() {
            root.replaceSlideIndex = -1
            root.editorMode = AppContext.lyricsModel.isCurrentDeckImageDeck ? "images" : "lyrics"
            defaultArrCombo.syncIndex()
            activeArrCombo.syncIndex()
            Qt.callLater(function() {
                defaultArrCombo.syncIndex()
                activeArrCombo.syncIndex()
            })
        }
    }

    property bool _completedInit: false

    Component.onCompleted: {
        AppContext.lyricsModel.refreshLibrary()
        AppContext.lyricsModel.reloadCurrentDeck()
        root.editorMode = AppContext.lyricsModel.isCurrentDeckImageDeck ? "images" : "lyrics"
        _completedInit = true
    }
    onVisibleChanged: {
        if (visible && _completedInit) {
            AppContext.lyricsModel.refreshLibrary()
            if (searchField.text !== AppContext.lyricsModel.librarySearchQuery) {
                searchField.text = AppContext.lyricsModel.librarySearchQuery
            }
            if (root.libraryFilter !== AppContext.lyricsModel.libraryTypeFilter) {
                root.libraryFilter = AppContext.lyricsModel.libraryTypeFilter
            }
            defaultArrCombo.syncIndex()
            activeArrCombo.syncIndex()
            previewLayoutCombo.syncIndex()
        }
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

    FohDialog {
        id: newArrangementDialog
        title: "New Arrangement"
        subtitle: "Create a new song arrangement sequence"
        iconName: "plus"
        acceptText: "Create"
        rejectText: "Cancel"
        acceptEnabled: newArrangementField.text.trim() !== ""
        width: 420

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "ARRANGEMENT NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: newArrangementField
                Layout.fillWidth: true
                placeholderText: "e.g., Sunday Acoustic"
                onAccepted: if (newArrangementDialog.acceptEnabled) newArrangementDialog.accept()
            }
        }

        onAccepted: {
            if (newArrangementField.text.trim() !== "") {
                AppContext.lyricsModel.addArrangement(newArrangementField.text.trim())
                newArrangementField.text = ""
                arrangementAutoSaveTimer.restart()
            }
        }
        onOpened: {
            newArrangementField.text = getArrangementPrefix()
            Qt.callLater(function() {
                newArrangementField.forceActiveFocus()
                newArrangementField.cursorPosition = newArrangementField.text.length
            })
        }
    }

    FohDialog {
        id: cloneArrangementDialog
        title: "Clone Arrangement"
        subtitle: AppContext.lyricsModel.currentDeck
                  ? ("Duplicating: " + AppContext.lyricsModel.currentDeck.activeArrangementName)
                  : "Create a copy of this arrangement"
        iconName: "copy"
        acceptText: "Clone"
        rejectText: "Cancel"
        acceptEnabled: cloneArrangementField.text.trim() !== ""
        width: 420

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
                id: cloneArrangementField
                Layout.fillWidth: true
                placeholderText: "Enter arrangement name..."
                onAccepted: if (cloneArrangementDialog.acceptEnabled) cloneArrangementDialog.accept()
            }
        }

        onAccepted: {
            if (cloneArrangementField.text.trim() !== "") {
                if (AppContext.lyricsModel.currentDeck) {
                    AppContext.lyricsModel.cloneArrangement(AppContext.lyricsModel.currentDeck.activeArrangementName, cloneArrangementField.text.trim())
                }
                cloneArrangementField.text = ""
                arrangementAutoSaveTimer.restart()
            }
        }
        onOpened: {
            cloneArrangementField.text = getArrangementPrefix()
            Qt.callLater(function() {
                cloneArrangementField.forceActiveFocus()
                cloneArrangementField.cursorPosition = cloneArrangementField.text.length
            })
        }
    }

    FohDialog {
        id: renameArrangementDialog
        title: "Rename Arrangement"
        subtitle: oldName !== "" ? ("Current: " + oldName) : "Update arrangement name"
        iconName: "rename"
        acceptText: "Rename"
        rejectText: "Cancel"
        acceptEnabled: renameArrangementField.text.trim() !== ""
        width: 420
        property string oldName: ""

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
                id: renameArrangementField
                Layout.fillWidth: true
                placeholderText: "Enter arrangement name..."
                onAccepted: if (renameArrangementDialog.acceptEnabled) renameArrangementDialog.accept()
            }
        }

        onAccepted: {
            if (renameArrangementField.text.trim() !== "" && renameArrangementField.text.trim() !== oldName) {
                if (AppContext.lyricsModel.currentDeck) {
                    AppContext.lyricsModel.currentDeck.renameArrangement(oldName, renameArrangementField.text.trim())
                }
                renameArrangementField.text = ""
                arrangementAutoSaveTimer.restart()
            }
        }
        onOpened: {
            renameArrangementField.text = oldName
            Qt.callLater(function() {
                renameArrangementField.forceActiveFocus()
                renameArrangementField.selectAll()
            })
        }
    }

    Connections {
        target: AppContext.lyricsModel
        function onRawLyricsTextChanged() {
            rawLyricsSyncTimer.stop()
            if (lyricsEditor.text !== AppContext.lyricsModel.rawLyricsText) {
                lyricsEditor.text = AppContext.lyricsModel.rawLyricsText
            }
        }
    }

    Timer {
        id: rawLyricsSyncTimer
        interval: 200
        repeat: false
        onTriggered: {
            if (AppContext.lyricsModel && AppContext.lyricsModel.rawLyricsText !== lyricsEditor.text) {
                AppContext.lyricsModel.rawLyricsText = lyricsEditor.text
            }
        }
    }

    Timer {
        id: arrangementAutoSaveTimer
        interval: 200
        repeat: false
        onTriggered: {
            if (AppContext.lyricsModel.currentDeck) AppContext.lyricsModel.saveDeck(false);
        }
    }

    Component.onDestruction: {
        if (arrangementAutoSaveTimer.running) {
            arrangementAutoSaveTimer.stop()
            if (AppContext.lyricsModel.currentDeck) AppContext.lyricsModel.saveDeck(false)
        }
    }

    Connections {
        target: AppContext.lyricsModel.arrangementModel
        function onSequenceChanged() {
            arrangementAutoSaveTimer.restart()
        }
    }

    SplitView {
        anchors.fill: parent

        // Left Pane: Library
        Rectangle {
            SplitView.preferredWidth: 300
            SplitView.minimumWidth: 200
            SplitView.maximumWidth: 400
            color: palette.base

            ColumnLayout {
                anchors.fill: parent
                
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    spacing: 2
                    Label {
                        text: "Library"
                        font.bold: true
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                        Layout.fillWidth: true
                    }
                    FohIconButton {
                        iconName: "file-import"
                        tooltipText: "Import Slide Deck (.fohd)..."
                        onClicked: importDialog.open()
                    }
                    FohIconButton {
                        iconName: "pro-import"
                        tooltipText: "Import ProPresenter Files (.pro)..."
                        onClicked: importProDialog.open()
                    }
                    FohIconButton {
                        iconName: "image-plus"
                        tooltipText: "New Media Deck"
                        onClicked: newImageDeckDialog.open()
                    }
                    FohIconButton {
                        iconName: "music-plus"
                        tooltipText: "New Lyrics Deck"
                        onClicked: AppContext.lyricsModel.newDeck()
                    }
                }

                // Library Filter Chips (All / Lyrics / Images)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    Layout.bottomMargin: 4
                    spacing: 4

                    Repeater {
                        model: [
                            { key: "all", label: "All" },
                            { key: "lyrics", label: "Lyrics" },
                            { key: "images", label: "Media" }
                        ]
                        delegate: AbstractButton {
                            id: filterChip
                            Layout.fillWidth: true
                            implicitHeight: 24
                            focusPolicy: Qt.NoFocus
                            property bool isActive: root.libraryFilter === modelData.key
                            onClicked: root.libraryFilter = modelData.key
                            background: Rectangle {
                                radius: 4
                                color: filterChip.isActive
                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.22)
                                       : (filterChip.hovered ? "#2a2a30" : "#202024")
                                border.color: filterChip.isActive ? palette.highlight : "#32323a"
                                border.width: 1
                            }
                            contentItem: Label {
                                text: modelData.label
                                font.pixelSize: 11
                                font.bold: filterChip.isActive
                                color: filterChip.isActive ? "#ffffff" : "#a0a0ac"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    Layout.margins: 8
                    Layout.topMargin: 0
                    placeholderText: "Search library..."
                    selectByMouse: true
                    rightPadding: clearSearchBtn.visible ? 28 : 8
                    Component.onCompleted: {
                        if (AppContext.lyricsModel && AppContext.lyricsModel.librarySearchQuery !== "") {
                            text = AppContext.lyricsModel.librarySearchQuery
                        }
                    }
                    onTextChanged: {
                        libraryList.currentIndex = -1
                        if (AppContext.lyricsModel && AppContext.lyricsModel.librarySearchQuery !== text) {
                            AppContext.lyricsModel.librarySearchQuery = text
                        }
                    }
                    Keys.onEscapePressed: (event) => {
                        if (text.length > 0) {
                            text = ""
                            event.accepted = true
                        }
                    }
                    FohIconButton {
                        id: clearSearchBtn
                        iconName: "close"
                        iconSize: 12
                        implicitWidth: 22
                        implicitHeight: 22
                        normalColor: "#8a8c98"
                        hoverColor: "#ffffff"
                        tooltipText: "Clear search"
                        visible: searchField.text.length > 0
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: {
                            searchField.text = ""
                            libraryList.currentIndex = -1
                            searchField.forceActiveFocus()
                        }
                    }
                    Keys.onUpPressed: (event) => {
                        libraryList.moveSelectionUp()
                        event.accepted = true
                    }
                    Keys.onDownPressed: (event) => {
                        libraryList.moveSelectionDown()
                        event.accepted = true
                    }
                    Keys.onReturnPressed: (event) => {
                        libraryList.activateSelection()
                        event.accepted = true
                    }
                    Keys.onEnterPressed: (event) => {
                        libraryList.activateSelection()
                        event.accepted = true
                    }
                }

                ListView {
                    id: libraryList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    focus: true
                    activeFocusOnTab: true
                    keyNavigationEnabled: false
                    currentIndex: -1
                    model: AppContext.lyricsModel.filteredLibraryModel

                    function moveSelectionUp() {
                        if (count <= 0) return
                        if (currentIndex > 0) currentIndex--
                        else if (currentIndex === -1) currentIndex = count - 1
                        if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                    }

                    function moveSelectionDown() {
                        if (count <= 0) return
                        if (currentIndex < count - 1) currentIndex++
                        else if (currentIndex === -1) currentIndex = 0
                        if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
                    }

                    function activateSelection() {
                        let targetIdx = -1
                        if (currentIndex >= 0 && currentIndex < count) {
                            targetIdx = currentIndex
                        } else if (count === 1) {
                            targetIdx = 0
                        }
                        if (targetIdx >= 0) {
                            let fn = AppContext.lyricsModel.filteredLibraryFilenameAt(targetIdx)
                            if (fn !== "") {
                                AppContext.lyricsModel.loadFromLibrary(fn)
                            }
                        }
                    }

                    Keys.onUpPressed: (event) => {
                        moveSelectionUp()
                        event.accepted = true
                    }
                    Keys.onDownPressed: (event) => {
                        moveSelectionDown()
                        event.accepted = true
                    }
                    Keys.onReturnPressed: (event) => {
                        activateSelection()
                        event.accepted = true
                    }
                    Keys.onEnterPressed: (event) => {
                        activateSelection()
                        event.accepted = true
                    }

                    ScrollBar.vertical: ScrollBar {
                        id: libraryScrollBar
                        policy: ScrollBar.AsNeeded
                        width: 8
                        hoverEnabled: true
                        active: libraryList.moving || hovered || pressed

                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: width / 2
                            color: libraryScrollBar.pressed ? palette.highlight : (libraryScrollBar.hovered ? "#888888" : "#555555")
                            opacity: libraryScrollBar.active ? 0.8 : (libraryScrollBar.size < 1.0 ? 0.35 : 0.0)
                            Behavior on opacity { NumberAnimation { duration: 200 } }
                        }
                        background: Rectangle {
                            implicitWidth: 8
                            color: "transparent"
                        }
                    }
                    
                    delegate: ItemDelegate {
                        width: ListView.view.width
                        focusPolicy: Qt.NoFocus
                        text: model.title
                        leftPadding: 15
                        rightPadding: model.isImageDeck ? 74 : 42
                        highlighted: {
                            if (ListView.isCurrentItem) return true
                            let curSrc = AppContext.lyricsModel.currentSourceFile
                            return curSrc !== "" && model.baseFilename === curSrc
                        }
                        onClicked: {
                            ListView.view.currentIndex = index
                            libraryList.forceActiveFocus()
                            AppContext.lyricsModel.loadFromLibrary(model.filename)
                        }

                        Rectangle {
                            visible: model.isImageDeck === true
                            anchors.right: removeLibBtn.left
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 3
                            color: "#163022"
                            border.color: "#22c55e"
                            border.width: 1
                            implicitWidth: imgBadgeLbl.implicitWidth + 8
                            implicitHeight: 16
                            Label {
                                id: imgBadgeLbl
                                anchors.centerIn: parent
                                text: "MEDIA"
                                font.pixelSize: 9
                                font.bold: true
                                color: "#86efac"
                            }
                        }
                        
                        FohIconButton {
                            id: removeLibBtn
                            iconName: "trash"
                            iconSize: 14
                            implicitWidth: 26
                            implicitHeight: 26
                            destructive: true
                            normalColor: parent.highlighted ? palette.highlightedText : "#8e909a"
                            hoverColor: parent.highlighted ? "#ffffff" : "#f87171"
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            tooltipText: "Remove " + model.title
                            onClicked: {
                                deleteDialog.filename = model.filename
                                deleteDialog.deckTitle = model.title
                                deleteDialog.open()
                            }
                        }
                    }
                }
            }
        }

        // Center Pane: Slide Deck Content (Lyrics / Image Slides)
        Item {
            SplitView.preferredWidth: 440
            SplitView.minimumWidth: 320
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    // Segmented Editor Mode Switcher (Lyrics / Image Slides)
                    RowLayout {
                        spacing: 3
                        AbstractButton {
                            id: lyricsModeTab
                            implicitHeight: 28
                            implicitWidth: 74
                            focusPolicy: Qt.NoFocus
                            property bool isActive: root.editorMode === "lyrics"
                            onClicked: root.editorMode = "lyrics"
                            background: Rectangle {
                                radius: 5
                                color: lyricsModeTab.isActive ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.22) : (lyricsModeTab.hovered ? "#2c2c33" : "#222227")
                                border.color: lyricsModeTab.isActive ? palette.highlight : "#32323a"
                                border.width: 1
                            }
                            contentItem: Label {
                                text: "Lyrics"
                                font.pixelSize: 12
                                font.bold: lyricsModeTab.isActive
                                color: lyricsModeTab.isActive ? "#ffffff" : "#b4b4c0"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        AbstractButton {
                            id: imagesModeTab
                            implicitHeight: 28
                            implicitWidth: 96
                            focusPolicy: Qt.NoFocus
                            property bool isActive: root.editorMode === "images"
                            onClicked: root.editorMode = "images"
                            background: Rectangle {
                                radius: 5
                                color: imagesModeTab.isActive ? Qt.rgba(0.13, 0.77, 0.37, 0.22) : (imagesModeTab.hovered ? "#2c2c33" : "#222227")
                                border.color: imagesModeTab.isActive ? "#22c55e" : "#32323a"
                                border.width: 1
                            }
                            contentItem: Label {
                                text: "Media (" + AppContext.lyricsModel.imageSlideCount + ")"
                                font.pixelSize: 12
                                font.bold: imagesModeTab.isActive
                                color: imagesModeTab.isActive ? "#86efac" : "#b4b4c0"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Lyrics Mode Tools
                    FohIconButton {
                        visible: root.editorMode === "lyrics"
                        iconName: "components-default"
                        tooltipText: "Insert default components..."
                        onClicked: {
                            let currentText = lyricsEditor.text.trim()

                            let hasIntro = currentText.indexOf("[Intro]") !== -1
                            let hasInstrumental = currentText.indexOf("[Instrumental]") !== -1
                            let hasPassThrough = currentText.indexOf("[PassThrough]") !== -1
                            let hasOutro = currentText.indexOf("[Outro]") !== -1

                            if (!hasIntro) {
                                if (currentText.length > 0) currentText = "[Intro]\n\n" + currentText
                                else currentText = "[Intro]"
                            }
                            if (!hasInstrumental) {
                                if (currentText.length > 0) currentText += "\n\n[Instrumental]"
                                else currentText = "[Instrumental]"
                            }
                            if (!hasPassThrough) {
                                if (currentText.length > 0) currentText += "\n\n[PassThrough]"
                                else currentText = "[PassThrough]"
                            }
                            if (!hasOutro) {
                                if (currentText.length > 0) currentText += "\n\n[Outro]"
                                else currentText = "[Outro]"
                            }

                            lyricsEditor.text = currentText
                        }
                    }
                    FohIconButton {
                        visible: root.editorMode === "lyrics"
                        iconName: "component-tag-menu"
                        checked: componentMenu.visible
                        tooltipText: "Insert Component Tag"
                        onClicked: {
                            let masterComponentList = AppContext.settingsManager.masterComponentNames
                            let lowerText = lyricsEditor.text.toLowerCase()
                            menuInstantiator.model = masterComponentList.filter(
                                comp => lowerText.indexOf("[" + comp.toLowerCase() + "]") === -1
                            )
                            componentMenu.open()
                        }

                        Menu {
                            id: componentMenu
                            y: parent.height

                            Instantiator {
                                id: menuInstantiator
                                model: []
                                onObjectAdded: function(index, object) {
                                    componentMenu.insertItem(index, object)
                                }
                                onObjectRemoved: function(index, object) {
                                    componentMenu.removeItem(object)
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
                                    onTriggered: {
                                        let compName = modelData
                                        let start = lyricsEditor.selectionStart
                                        let currentText = lyricsEditor.text

                                        let lineStart = currentText.lastIndexOf('\n', start - 1) + 1

                                        let insertText = "[" + compName + "]\n"

                                        if (lineStart > 0) {
                                            if (lineStart > 1 && currentText.charAt(lineStart - 2) === '\n') {
                                                // Already has a blank line above
                                            } else {
                                                insertText = "\n" + insertText
                                            }
                                        }

                                        lyricsEditor.insert(lineStart, insertText)
                                    }
                                }
                            }
                        }
                    }
                    FohIconButton {
                        visible: root.editorMode === "lyrics"
                        iconName: "text-clean"
                        tooltipText: "Clean Lyrics"
                        onClicked: {
                            let lines = lyricsEditor.text.split('\n');
                            let punctRegex = /[!"#$%&()*+,\-./:;<=>?@\[\\\]^_`{|}~“”…«»]/g;
                            for (let i = 0; i < lines.length; i++) {
                                let trimmed = lines[i].trim();
                                if (trimmed.startsWith("[") && trimmed.endsWith("]")) {
                                    continue;
                                }
                                if (trimmed === "~") {
                                    lines[i] = "~";
                                    continue;
                                }
                                lines[i] = lines[i].replace(punctRegex, "");
                            }
                            lyricsEditor.text = lines.join('\n');
                        }
                    }

                    AbstractButton {
                        id: saveDeckBtn
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        implicitHeight: 28
                        implicitWidth: saveDeckLbl.implicitWidth + 24
                        onClicked: {
                            rawLyricsSyncTimer.stop()
                            if (root.editorMode === "images") {
                                AppContext.lyricsModel.saveDeck(false)
                            } else {
                                AppContext.lyricsModel.rawLyricsText = lyricsEditor.text
                                AppContext.lyricsModel.saveDeck(true)
                            }
                        }
                        background: Rectangle {
                            radius: 5
                            color: saveDeckBtn.down
                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.36)
                                   : (saveDeckBtn.hovered
                                      ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.28)
                                      : Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18))
                            border.color: palette.highlight
                            border.width: 1
                            Behavior on color { ColorAnimation { duration: 100 } }
                        }
                        contentItem: Label {
                            id: saveDeckLbl
                            text: "Save"
                            font.pixelSize: 12
                            font.bold: true
                            color: "#ffffff"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                // ── LYRICS TEXT EDITOR ────────────────────────────────────
                Rectangle {
                    visible: root.editorMode === "lyrics"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: palette.base
                    border.color: lyricsEditor.activeFocus ? palette.highlight : "#2C2F36"
                    border.width: 1
                    radius: 4
                    Behavior on border.color { ColorAnimation { duration: 150 } }

                    ScrollView {
                        id: lyricsScrollView
                        anchors.fill: parent
                        anchors.margins: 12
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ScrollBar.vertical: ScrollBar {
                            id: lyricsScrollBar
                            policy: ScrollBar.AsNeeded
                            width: 8
                            hoverEnabled: true
                            active: hovered || pressed

                            contentItem: Rectangle {
                                implicitWidth: 6
                                radius: width / 2
                                color: lyricsScrollBar.pressed ? palette.highlight : (lyricsScrollBar.hovered ? "#888888" : "#555555")
                                opacity: lyricsScrollBar.active ? 0.85 : (lyricsScrollBar.size < 1.0 ? 0.35 : 0.0)
                                Behavior on opacity { NumberAnimation { duration: 200 } }
                            }
                            background: Rectangle {
                                implicitWidth: 8
                                color: "transparent"
                            }
                        }

                        TextArea {
                            id: lyricsEditor
                            text: AppContext.lyricsModel.rawLyricsText
                            font.family: AppContext.settingsManager.lyricsEditorFontFamily !== ""
                                         ? AppContext.settingsManager.lyricsEditorFontFamily
                                         : AppContext.fixedFontFamily
                            font.pixelSize: AppContext.settingsManager.lyricsEditorFontSize > 0
                                            ? AppContext.settingsManager.lyricsEditorFontSize
                                            : (Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14)
                            color: "#EAECEF"
                            selectionColor: "#4DFF8C00"
                            selectedTextColor: "#FFFFFF"
                            placeholderText: "[Verse 1]\nEnter lyrics here...\n\nSeparate slides with a blank line\nUse ~ on its own line for a blank line on a slide"
                            placeholderTextColor: "#5C6370"
                            wrapMode: TextArea.Wrap
                            selectByMouse: true
                            background: null // Remove default background

                            Keys.onPressed: (event) => {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) &&
                                    (event.modifiers & Qt.ShiftModifier)) {
                                    lyricsEditor.insert(lyricsEditor.cursorPosition, "\n~")
                                    event.accepted = true
                                }
                            }

                            Component.onCompleted: {
                                AppContext.lyricsModel.attachSyntaxHighlighter(lyricsEditor.textDocument)
                            }

                            onTextChanged: {
                                if (AppContext.lyricsModel.rawLyricsText !== text) {
                                    rawLyricsSyncTimer.restart()
                                }
                            }
                        }
                    }
                }

                // ── VISUAL IMAGE SLIDES EDITOR ────────────────────────────
                Rectangle {
                    id: imageSlidesDropBox
                    visible: root.editorMode === "images"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: imageDropArea.containsDrag ? "#17291e" : palette.base
                    border.color: imageDropArea.containsDrag ? "#22c55e" : "#2C2F36"
                    border.width: imageDropArea.containsDrag ? 2 : 1
                    radius: 6
                    clip: true

                    DropArea {
                        id: imageDropArea
                        anchors.fill: parent
                        onEntered: function(drag) {
                            if (drag.hasUrls) drag.accept(Qt.CopyAction)
                            else drag.accepted = false
                        }
                        onDropped: function(drop) {
                            if (drop.hasUrls) {
                                AppContext.lyricsModel.addImageSlidesFromUrls(drop.urls)
                                drop.accept(Qt.CopyAction)
                            }
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Compact Image Slides action bar inside the drop container
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            color: "#1a1a1f"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 6

                                Button {
                                    text: "+ Files"
                                    implicitHeight: 26
                                    font.pixelSize: 11
                                    onClicked: addImageFilesDialog.open()
                                }
                                Button {
                                    text: "+ Media"
                                    implicitHeight: 26
                                    font.pixelSize: 11
                                    onClicked: {
                                        root.replaceSlideIndex = -1
                                        slideMediaPickerDialog.open()
                                    }
                                }
                                Label {
                                    text: "or drag & drop"
                                    color: "#6e6e7a"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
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

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            // Empty drop prompt
                            ColumnLayout {
                                anchors.centerIn: parent
                                visible: imageSlidesList.count === 0
                                spacing: 10
                                Label {
                                    text: "🎬"
                                    font.pixelSize: 36
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: "Drop images or videos here to add media slides"
                                    color: "#c4c4d0"
                                    font.pixelSize: 13
                                    font.bold: true
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: "PNG, JPG, WEBP, BMP, MP4, MOV, WEBM — or use + Files / + Media above"
                                    color: "#71717a"
                                    font.pixelSize: 11
                                    Layout.alignment: Qt.AlignHCenter
                                }
                            }

                            ListView {
                                id: imageSlidesList
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8
                                clip: true
                                model: root.editorMode === "images" ? AppContext.lyricsModel.imageSlidesModel : null

                                ScrollBar.vertical: ScrollBar {
                                    policy: ScrollBar.AsNeeded
                                }

                                delegate: Rectangle {
                                    id: imgSlideCard
                                    width: imageSlidesList.width
                                    height: cardContentRow.implicitHeight + 16
                                    radius: 6
                                    color: "#1e1e23"
                                    border.color: "#2e2e36"
                                    border.width: 1

                                    RowLayout {
                                        id: cardContentRow
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.margins: 8
                                        spacing: 10

                                        // Thumbnail with slide index badge & optional video badge
                                        Rectangle {
                                            id: slideCardThumbBox
                                            Layout.preferredWidth: 112
                                            Layout.preferredHeight: 63
                                            Layout.alignment: Qt.AlignTop
                                            radius: 4
                                            color: "#0e0e10"
                                            border.color: "#363640"
                                            border.width: 1
                                            clip: true
                                            property int thumbRev: 0

                                            Connections {
                                                target: AppContext.videoMediaModel
                                                enabled: Boolean(model.isVideo)
                                                function onThumbnailReady() { slideCardThumbBox.thumbRev++ }
                                            }

                                            Image {
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                fillMode: Image.PreserveAspectFit
                                                asynchronous: true
                                                sourceSize: Qt.size(224, 126)
                                                source: {
                                                    if (!model.foregroundImage) return ""
                                                    if (model.isVideo) {
                                                        void slideCardThumbBox.thumbRev
                                                        let t = AppContext.videoMediaModel ? AppContext.videoMediaModel.thumbnailPathForFile(model.foregroundImage) : ""
                                                        return t !== "" ? AppContext.getImageProviderUrl(t) : ""
                                                    }
                                                    return AppContext.getImageProviderUrl(model.foregroundImage)
                                                }
                                            }

                                            Rectangle {
                                                visible: Boolean(model.isVideo)
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                anchors.margins: 3
                                                radius: 3
                                                color: "#cc121218"
                                                border.color: "#383846"
                                                border.width: 1
                                                implicitWidth: 20
                                                implicitHeight: 16
                                                Image {
                                                    anchors.centerIn: parent
                                                    source: "qrc:/fohmedia/icons/video.svg"
                                                    sourceSize: Qt.size(11, 11)
                                                    width: 11; height: 11
                                                    opacity: 0.9
                                                }
                                            }

                                            Rectangle {
                                                anchors.left: parent.left
                                                anchors.top: parent.top
                                                anchors.margins: 3
                                                radius: 3
                                                color: "#cc121216"
                                                implicitWidth: idxLbl.implicitWidth + 8
                                                implicitHeight: 16
                                                Label {
                                                    id: idxLbl
                                                    anchors.centerIn: parent
                                                    text: (index + 1).toString()
                                                    color: "#ffffff"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                }
                                            }
                                        }

                                        // Filename, actions, and inline overlay text editor
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                Label {
                                                    text: model.fileName || "Media Slide"
                                                    color: "#d8d8e2"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    elide: Text.ElideMiddle
                                                    Layout.fillWidth: true
                                                }

                                                ToolButton {
                                                    text: "\u25B2"
                                                    font.pixelSize: 9
                                                    implicitWidth: 24; implicitHeight: 24; padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    enabled: index > 0
                                                    onClicked: {
                                                        overlayTextEdit.commitNow()
                                                        AppContext.lyricsModel.moveImageSlide(index, index - 1)
                                                    }
                                                    FohToolTip { visible: parent.hovered; text: "Move Up" }
                                                }
                                                ToolButton {
                                                    text: "\u25BC"
                                                    font.pixelSize: 9
                                                    implicitWidth: 24; implicitHeight: 24; padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    enabled: index < imageSlidesList.count - 1
                                                    onClicked: {
                                                        overlayTextEdit.commitNow()
                                                        AppContext.lyricsModel.moveImageSlide(index, index + 1)
                                                    }
                                                    FohToolTip { visible: parent.hovered; text: "Move Down" }
                                                }
                                                ToolButton {
                                                    text: "\u21BB"
                                                    font.pixelSize: 12
                                                    implicitWidth: 24; implicitHeight: 24; padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    onClicked: {
                                                        overlayTextEdit.commitNow()
                                                        root.replaceSlideIndex = index
                                                        slideMediaPickerDialog.open()
                                                    }
                                                    FohToolTip { visible: parent.hovered; text: "Replace Media" }
                                                }
                                                ToolButton {
                                                    text: "\u00D7"
                                                    font.pixelSize: 14
                                                    implicitWidth: 24; implicitHeight: 24; padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    onClicked: AppContext.lyricsModel.removeImageSlide(index)
                                                    FohToolTip { visible: parent.hovered; text: "Delete Slide" }
                                                }
                                            }

                                            ScrollView {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: Math.max(38, Math.min(84, overlayTextEdit.contentHeight + 14))
                                                clip: true
                                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                                                TextArea {
                                                    id: overlayTextEdit
                                                    placeholderText: "Optional overlay text (Main Text)..."
                                                    placeholderTextColor: "#626270"
                                                    font.pixelSize: 11
                                                    wrapMode: TextArea.Wrap
                                                    property bool syncingFromModel: false
                                                    property string modelText: model.text || ""

                                                    function commitNow() {
                                                        overlayCommitTimer.stop()
                                                        if (text !== modelText) {
                                                            AppContext.lyricsModel.setImageSlideText(index, text)
                                                        }
                                                    }

                                                    onModelTextChanged: {
                                                        if (!activeFocus && text !== modelText) {
                                                            syncingFromModel = true
                                                            text = modelText
                                                            syncingFromModel = false
                                                        }
                                                    }
                                                    Component.onCompleted: {
                                                        syncingFromModel = true
                                                        text = modelText
                                                        syncingFromModel = false
                                                    }
                                                    onTextChanged: {
                                                        if (!syncingFromModel && activeFocus) {
                                                            overlayCommitTimer.restart()
                                                        }
                                                    }
                                                    onActiveFocusChanged: {
                                                        if (!activeFocus) {
                                                            commitNow()
                                                        }
                                                    }
                                                    Component.onDestruction: {
                                                        if (overlayCommitTimer.running) {
                                                            commitNow()
                                                        }
                                                    }

                                                    Timer {
                                                        id: overlayCommitTimer
                                                        interval: 250
                                                        repeat: false
                                                        onTriggered: overlayTextEdit.commitNow()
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

        // Middle Pane: Song Properties, Display Layouts, and Arrangement Studio
        Rectangle {
            id: middlePane
            SplitView.preferredWidth: 520
            SplitView.minimumWidth: 320
            color: "#1a1a1e"
            clip: true

            property bool propertiesExpanded: true
            property bool layoutsExpanded: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 10

                // ── 1. SONG PROPERTIES CARD (Collapsible) ────────────────────
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: propsOuterCol.implicitHeight + 2
                    radius: 8
                    color: "#222226"
                    border.color: "#303038"
                    border.width: 1

                    ColumnLayout {
                        id: propsOuterCol
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 1
                        spacing: 0

                        // Collapsible Card Header
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            topLeftRadius: 7
                            topRightRadius: 7
                            bottomLeftRadius: middlePane.propertiesExpanded ? 0 : 7
                            bottomRightRadius: middlePane.propertiesExpanded ? 0 : 7
                            color: propsHeaderHover.containsMouse ? "#292930" : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 7

                                Label {
                                    text: middlePane.propertiesExpanded ? "\u25BE" : "\u25B8"
                                    color: "#8a8c98"
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: "SONG PROPERTIES"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: "#9a9ca8"
                                }
                                Label {
                                    visible: !middlePane.propertiesExpanded
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: 11
                                    color: "#767886"
                                    text: {
                                        let parts = []
                                        if (AppContext.lyricsModel.currentTitle) parts.push(AppContext.lyricsModel.currentTitle)
                                        if (AppContext.lyricsModel.currentArtists) parts.push(AppContext.lyricsModel.currentArtists)
                                        if (AppContext.lyricsModel.currentKey) parts.push("Key " + AppContext.lyricsModel.currentKey)
                                        return parts.join(" · ")
                                    }
                                }
                                Item {
                                    Layout.fillWidth: true
                                    visible: middlePane.propertiesExpanded
                                }
                            }

                            MouseArea {
                                id: propsHeaderHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: middlePane.propertiesExpanded = !middlePane.propertiesExpanded
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: "#2d2d36"
                            visible: middlePane.propertiesExpanded
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 11
                            spacing: 7
                            visible: middlePane.propertiesExpanded

                            TextField {
                                id: titleField
                                placeholderText: "Song / Deck Title"
                                Layout.fillWidth: true
                                font.bold: true
                                font.pixelSize: 13
                                text: AppContext.lyricsModel.currentTitle
                                onTextEdited: AppContext.lyricsModel.currentTitle = text
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7

                                TextField {
                                    id: artistField
                                    placeholderText: "Artist(s)"
                                    Layout.fillWidth: true
                                    text: AppContext.lyricsModel.currentArtists
                                    onTextEdited: AppContext.lyricsModel.currentArtists = text
                                }

                                TextField {
                                    id: ccliField
                                    placeholderText: "CCLI #"
                                    Layout.preferredWidth: 115
                                    font.family: AppContext.fixedFontFamily
                                    text: AppContext.lyricsModel.currentCcli
                                    onTextEdited: AppContext.lyricsModel.currentCcli = text
                                }
                            }

                            TextField {
                                id: copyrightField
                                placeholderText: "Copyright"
                                Layout.fillWidth: true
                                text: AppContext.lyricsModel.currentCopyright
                                onTextEdited: AppContext.lyricsModel.currentCopyright = text
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7

                                TextField {
                                    id: keyField
                                    placeholderText: "Key"
                                    Layout.fillWidth: true
                                    text: AppContext.lyricsModel.currentKey
                                    onTextEdited: AppContext.lyricsModel.currentKey = text
                                }

                                TextField {
                                    id: tempoField
                                    placeholderText: "Tempo"
                                    Layout.fillWidth: true
                                    text: AppContext.lyricsModel.currentTempo
                                    onTextEdited: AppContext.lyricsModel.currentTempo = text
                                }

                                TextField {
                                    id: themeField
                                    placeholderText: "Theme"
                                    Layout.fillWidth: true
                                    text: AppContext.lyricsModel.currentTheme
                                    onTextEdited: AppContext.lyricsModel.currentTheme = text
                                }
                            }
                        }
                    }
                }

                // ── 2. BACKGROUND MEDIA CARD (Collapsible) ──────────────────
                Rectangle {
                    id: layoutsCard
                    Layout.fillWidth: true
                    implicitHeight: layoutsOuterCol.implicitHeight + 2
                    radius: 8
                    color: "#222226"
                    border.color: "#303038"
                    border.width: 1

                    readonly property string bgVideoPath: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.globalBackgroundMedia : ""
                    readonly property bool bgFillFrame: !AppContext.lyricsModel.currentDeck || AppContext.lyricsModel.currentDeck.globalBackgroundFitMode !== "fit"

                    function setBgFillFrame(fill) {
                        if (!AppContext.lyricsModel.currentDeck) return
                        let mode = fill ? "fill" : "fit"
                        if (AppContext.lyricsModel.currentDeck.globalBackgroundFitMode !== mode) {
                            AppContext.lyricsModel.currentDeck.globalBackgroundFitMode = mode
                            AppContext.lyricsModel.saveDeck(false)
                        }
                    }

                    ColumnLayout {
                        id: layoutsOuterCol
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 1
                        spacing: 0

                        // Collapsible Card Header
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            topLeftRadius: 7
                            topRightRadius: 7
                            bottomLeftRadius: middlePane.layoutsExpanded ? 0 : 7
                            bottomRightRadius: middlePane.layoutsExpanded ? 0 : 7
                            color: layoutsHeaderHover.containsMouse ? "#292930" : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 7

                                Label {
                                    text: middlePane.layoutsExpanded ? "\u25BE" : "\u25B8"
                                    color: "#8a8c98"
                                    font.pixelSize: 11
                                }
                                Label {
                                    text: "BACKGROUND MEDIA"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: "#9a9ca8"
                                    Layout.fillWidth: true
                                }

                                Label {
                                    visible: !middlePane.layoutsExpanded
                                    font.pixelSize: 11
                                    color: "#767886"
                                    text: layoutsCard.bgVideoPath !== ""
                                          ? (layoutsCard.bgVideoPath.split('/').pop() + (layoutsCard.bgFillFrame ? "" : " \u00B7 Fit"))
                                          : "None"
                                    elide: Text.ElideMiddle
                                    Layout.maximumWidth: 180
                                }
                            }

                            MouseArea {
                                id: layoutsHeaderHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: middlePane.layoutsExpanded = !middlePane.layoutsExpanded
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: "#2d2d36"
                            visible: middlePane.layoutsExpanded
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 11
                            spacing: 8
                            visible: middlePane.layoutsExpanded

                            // Sleek Background Video Picker Row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    text: "Background"
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: "#b4b6c2"
                                    Layout.preferredWidth: 84
                                }

                                Rectangle {
                                    id: bgVideoChip
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 90
                                    implicitHeight: 32
                                    radius: 6
                                    color: bgChipHover.containsMouse ? "#24242d" : "#18181d"
                                    border.color: layoutsCard.bgVideoPath !== ""
                                                  ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.5)
                                                  : (bgChipHover.containsMouse ? "#424452" : "#2d2d36")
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
                                            opacity: layoutsCard.bgVideoPath !== "" ? 1.0 : 0.55
                                        }

                                        Label {
                                            text: layoutsCard.bgVideoPath !== ""
                                                  ? layoutsCard.bgVideoPath.split('/').pop()
                                                  : "None — click to choose video..."
                                            elide: Text.ElideMiddle
                                            Layout.fillWidth: true
                                            font.pixelSize: 12
                                            color: layoutsCard.bgVideoPath !== "" ? "#eceef4" : "#747684"
                                            font.italic: layoutsCard.bgVideoPath === ""
                                        }

                                        FohIconButton {
                                            id: clearBgVideoBtn
                                            iconName: "close"
                                            iconSize: 12
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            destructive: true
                                            visible: layoutsCard.bgVideoPath !== ""
                                            tooltipText: "Remove Background Video"
                                            z: 2
                                            onClicked: {
                                                if (AppContext.lyricsModel.currentDeck) {
                                                    AppContext.lyricsModel.currentDeck.globalBackgroundMedia = ""
                                                    AppContext.lyricsModel.saveDeck(false)
                                                }
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: bgChipHover
                                        anchors.fill: parent
                                        anchors.rightMargin: clearBgVideoBtn.visible ? 30 : 0
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: bgVideoDialog.open()
                                    }

                                    FohToolTip {
                                        visible: bgChipHover.containsMouse && !clearBgVideoBtn.hovered
                                        text: layoutsCard.bgVideoPath !== ""
                                              ? ("Change Background Video\nCurrent: " + layoutsCard.bgVideoPath)
                                              : "Select Background Video"
                                    }
                                }

                                // Fit Centered vs Fill Frame slider switch
                                Rectangle {
                                    id: bgFitFillBox
                                    implicitHeight: 32
                                    implicitWidth: bgFitFillRow.implicitWidth + 16
                                    radius: 6
                                    color: "#18181d"
                                    border.color: (bgFitLabelMouse.containsMouse || bgFillLabelMouse.containsMouse || bgFitFillSwitch.hovered)
                                                  ? "#424452"
                                                  : "#2d2d36"
                                    border.width: 1

                                    RowLayout {
                                        id: bgFitFillRow
                                        anchors.centerIn: parent
                                        spacing: 6

                                        Label {
                                            text: "Fit"
                                            font.pixelSize: 11
                                            font.bold: !layoutsCard.bgFillFrame
                                            color: !layoutsCard.bgFillFrame ? palette.highlight : "#7e808e"

                                            MouseArea {
                                                id: bgFitLabelMouse
                                                anchors.fill: parent
                                                anchors.margins: -3
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: layoutsCard.setBgFillFrame(false)
                                            }
                                        }

                                        Switch {
                                            id: bgFitFillSwitch
                                            objectName: "bgFitFillSwitch"
                                            focusPolicy: Qt.NoFocus
                                            padding: 0
                                            implicitWidth: 34
                                            implicitHeight: 18
                                            checked: layoutsCard.bgFillFrame
                                            onToggled: layoutsCard.setBgFillFrame(checked)

                                            indicator: Rectangle {
                                                implicitWidth: 34
                                                implicitHeight: 18
                                                anchors.centerIn: parent
                                                radius: 9
                                                color: bgFitFillSwitch.checked ? palette.highlight : "#3a3d4d"
                                                border.color: bgFitFillSwitch.checked
                                                              ? Qt.darker(palette.highlight, 1.2)
                                                              : Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.55)
                                                border.width: 1
                                                Behavior on color { ColorAnimation { duration: 120 } }

                                                Rectangle {
                                                    x: bgFitFillSwitch.checked ? parent.width - width - 2 : 2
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
                                            font.bold: layoutsCard.bgFillFrame
                                            color: layoutsCard.bgFillFrame ? palette.highlight : "#7e808e"

                                            MouseArea {
                                                id: bgFillLabelMouse
                                                anchors.fill: parent
                                                anchors.margins: -3
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: layoutsCard.setBgFillFrame(true)
                                            }
                                        }
                                    }

                                    FohToolTip {
                                        visible: bgFitLabelMouse.containsMouse || bgFillLabelMouse.containsMouse || bgFitFillSwitch.hovered
                                        text: "Fill: Scale background video to fill frame (crops edges)\nFit: Fit entire background video centered inside frame"
                                    }
                                }
                            }

                            MediaPickerDialog {
                                id: bgVideoDialog
                                mediaType: "all"
                                defaultTab: "video"
                                title: "Select Background Media"
                                onFileSelected: function(filePath, fileUrl) {
                                    if (AppContext.lyricsModel.currentDeck) {
                                        AppContext.lyricsModel.currentDeck.globalBackgroundMedia = filePath
                                        AppContext.lyricsModel.saveDeck(false)
                                    }
                                }
                            }
                        }
                    }
                }

                // ── 3. ARRANGEMENTS STUDIO CARD ──────────────────────────────
                Rectangle {
                    id: arrangementGroup
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 8
                    color: "#222226"
                    border.color: "#303038"
                    border.width: 1

                    property int activeInsertIndex: -1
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

                            // Cursor is above this row
                            if (pt.y < item.y - 3) {
                                return i <= fromIndex ? i : Math.max(0, i - 1)
                            }

                            // Cursor is vertically within this row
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
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 11

                        // Header Row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: "ARRANGEMENTS"
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 0.9
                                color: "#9a9ca8"
                                Layout.fillWidth: true
                            }

                            // Compact icon action toolbar matching ServicesView
                            RowLayout {
                                spacing: 2

                                FohIconButton {
                                    iconName: "plus"
                                    iconSize: 16
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    tooltipText: "New Arrangement"
                                    onClicked: newArrangementDialog.open()
                                }
                                FohIconButton {
                                    iconName: "copy"
                                    iconSize: 16
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    tooltipText: "Clone Arrangement"
                                    onClicked: cloneArrangementDialog.open()
                                }
                                FohIconButton {
                                    iconName: "rename"
                                    iconSize: 16
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    enabled: Boolean(AppContext.lyricsModel.currentDeck && AppContext.lyricsModel.currentDeck.activeArrangementName !== "")
                                    tooltipText: "Rename Arrangement"
                                    onClicked: {
                                        renameArrangementDialog.oldName = AppContext.lyricsModel.currentDeck.activeArrangementName
                                        renameArrangementDialog.open()
                                    }
                                }
                                FohIconButton {
                                    iconName: "trash"
                                    iconSize: 15
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    destructive: true
                                    enabled: (AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames.length : 0) > 1
                                    tooltipText: "Delete Arrangement"
                                    onClicked: {
                                        if (AppContext.lyricsModel.currentDeck) {
                                            AppContext.lyricsModel.removeArrangement(AppContext.lyricsModel.currentDeck.activeArrangementName)
                                            arrangementAutoSaveTimer.restart()
                                        }
                                    }
                                }
                            }
                        }

                        // Compact Default & Active Arrangement Selectors
                        GridLayout {
                            columns: 2
                            rowSpacing: 7
                            columnSpacing: 10
                            Layout.fillWidth: true

                            Label {
                                text: "Default"
                                font.pixelSize: 12
                                color: "#9a9ca8"
                            }
                            ComboBox {
                                id: defaultArrCombo
                                Layout.fillWidth: true
                                model: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames : []
                                function syncIndex() {
                                    let deck = AppContext.lyricsModel ? AppContext.lyricsModel.currentDeck : null
                                    if (!deck || !model || model.length === 0) {
                                        currentIndex = -1
                                        return
                                    }
                                    let idx = model.indexOf(deck.defaultArrangementName)
                                    if (currentIndex !== idx) {
                                        currentIndex = idx
                                    }
                                }
                                onModelChanged: syncIndex()
                                Component.onCompleted: syncIndex()
                                onActivated: function(idx) {
                                    if (AppContext.lyricsModel.currentDeck && idx >= 0) {
                                        AppContext.lyricsModel.setDefaultArrangementName(AppContext.lyricsModel.currentDeck.arrangementNames[idx])
                                    }
                                }
                            }

                            Label {
                                text: "Active"
                                font.pixelSize: 12
                                font.bold: true
                                color: "#e2e4ec"
                            }
                            ComboBox {
                                id: activeArrCombo
                                Layout.fillWidth: true
                                model: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames : []
                                function syncIndex() {
                                    let deck = AppContext.lyricsModel ? AppContext.lyricsModel.currentDeck : null
                                    if (!deck || !model || model.length === 0) {
                                        currentIndex = -1
                                        return
                                    }
                                    let idx = model.indexOf(deck.activeArrangementName)
                                    if (currentIndex !== idx) {
                                        currentIndex = idx
                                    }
                                }
                                onModelChanged: syncIndex()
                                Component.onCompleted: syncIndex()
                                onActivated: function(idx) {
                                    if (AppContext.lyricsModel.currentDeck && idx >= 0) {
                                        AppContext.lyricsModel.setActiveArrangementName(AppContext.lyricsModel.currentDeck.arrangementNames[idx])
                                        arrangementAutoSaveTimer.restart()
                                    }
                                }
                            }
                            Connections {
                                target: AppContext.lyricsModel ? AppContext.lyricsModel.currentDeck : null
                                function onDefaultArrangementChanged() { defaultArrCombo.syncIndex() }
                                function onActiveArrangementChanged() { activeArrCombo.syncIndex() }
                                function onArrangementsChanged() {
                                    defaultArrCombo.syncIndex()
                                    activeArrCombo.syncIndex()
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: "#2d2d36"
                        }

                        // ── AVAILABLE COMPONENTS PALETTE ─────────────────────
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

                        // Empty Available Components hint
                        Label {
                            visible: AppContext.lyricsModel.availableComponents.length === 0
                            text: "Add [Verse 1], [Chorus], etc. in the lyrics editor to create components."
                            font.pixelSize: 11
                            font.italic: true
                            color: "#707280"
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        Flow {
                            id: availableFlow
                            Layout.fillWidth: true
                            visible: AppContext.lyricsModel.availableComponents.length > 0
                            spacing: 6

                            move: Transition {
                                NumberAnimation { properties: "x,y"; duration: 180; easing.type: Easing.OutCubic }
                            }
                            add: Transition {
                                NumberAnimation { properties: "x,y"; duration: 180; easing.type: Easing.OutCubic }
                            }

                            Repeater {
                                model: AppContext.lyricsModel.availableComponents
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

                                    // Static source pill (stays visible as subtle ghost while dragging!)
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

                                        // Solid left color accent rail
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
                                                AppContext.lyricsModel.arrangementModel.appendComponent(modelData)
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
                                                if (arrangementGroup.activeInsertIndex !== -1) {
                                                    AppContext.lyricsModel.arrangementModel.removeComponent(arrangementGroup.activeInsertIndex)
                                                    arrangementGroup.activeInsertIndex = -1
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ── CURRENT SEQUENCE DROP ZONE ───────────────────────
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

                        // Recessed Studio Drop Container (single unified DropArea — zero child DropArea flicker!)
                        Rectangle {
                            id: sequenceZoneFrame
                            Layout.fillWidth: true
                            Layout.fillHeight: true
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
                                        if (arrangementGroup.activeInsertIndex === -1 && text) {
                                            let idx = arrangementGroup.findNewInsertIndex(drag.x, drag.y)
                                            AppContext.lyricsModel.arrangementModel.insertComponent(idx, text)
                                            arrangementGroup.activeInsertIndex = idx
                                        }
                                    }
                                }

                                onPositionChanged: (drag) => {
                                    if (!drag.source) return
                                    if (drag.source.parent === availableFlow) {
                                        let text = drag.source.dragText
                                        if (arrangementGroup.activeInsertIndex === -1 && text) {
                                            let idx = arrangementGroup.findNewInsertIndex(drag.x, drag.y)
                                            AppContext.lyricsModel.arrangementModel.insertComponent(idx, text)
                                            arrangementGroup.activeInsertIndex = idx
                                        } else if (arrangementGroup.activeInsertIndex !== -1) {
                                            let fromIdx = arrangementGroup.activeInsertIndex
                                            let toIdx = arrangementGroup.findMoveTargetIndex(fromIdx, drag.x, drag.y)
                                            if (toIdx !== fromIdx) {
                                                AppContext.lyricsModel.arrangementModel.moveComponent(fromIdx, toIdx)
                                                arrangementGroup.activeInsertIndex = toIdx
                                            }
                                        }
                                    } else if (drag.source.parent === sequenceFlow) {
                                        let fromIdx = drag.source.itemIndex
                                        let toIdx = arrangementGroup.findMoveTargetIndex(fromIdx, drag.x, drag.y)
                                        if (toIdx !== fromIdx) {
                                            AppContext.lyricsModel.arrangementModel.moveComponent(fromIdx, toIdx)
                                        }
                                    }
                                }

                                onExited: {
                                    if (arrangementGroup.isDraggingFromAvailable && arrangementGroup.activeInsertIndex !== -1) {
                                        AppContext.lyricsModel.arrangementModel.removeComponent(arrangementGroup.activeInsertIndex)
                                        arrangementGroup.activeInsertIndex = -1
                                    }
                                }

                                onDropped: (drop) => {
                                    if (arrangementGroup.activeInsertIndex !== -1) {
                                        arrangementGroup.activeInsertIndex = -1
                                        drop.accept()
                                    } else if (drop.source && drop.source.parent === availableFlow && drop.source.dragText) {
                                        let idx = arrangementGroup.findNewInsertIndex(drop.x, drop.y)
                                        AppContext.lyricsModel.arrangementModel.insertComponent(idx, drop.source.dragText)
                                        drop.accept()
                                    } else if (drop.source && drop.source.parent === sequenceFlow) {
                                        drop.accept()
                                    }
                                }

                                // Empty sequence hint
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
                                            model: AppContext.lyricsModel.arrangementModel
                                            delegate: Item {
                                                id: sequenceWrapper
                                                property int itemIndex: index
                                                readonly property color rawColor: window.getComponentColor(model.componentName)
                                                readonly property bool isDarkColor: rawColor.hslLightness < 0.14
                                                readonly property bool isInsertSlot: index === arrangementGroup.activeInsertIndex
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

                                                // Interactive Sequence Component Pill (opaque dark base when lifted so underlying text never bleeds through)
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

                                                    // Inner color tint when lifted over the opaque base
                                                    Rectangle {
                                                        anchors.fill: parent
                                                        anchors.margins: 1.5
                                                        radius: 4.5
                                                        visible: sequenceMouseArea.drag.active
                                                        color: sequenceWrapper.isDarkColor
                                                               ? "#2b2d38"
                                                               : Qt.rgba(sequenceWrapper.rawColor.r, sequenceWrapper.rawColor.g, sequenceWrapper.rawColor.b, 0.34)
                                                    }

                                                    // Left solid color accent rail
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

                                                    // Subtle drag grip dots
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
                                                        onClicked: AppContext.lyricsModel.arrangementModel.removeComponent(index)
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
        }

        // Fourth Pane: Arrangement Preview
        Rectangle {
            id: previewPane
            SplitView.fillWidth: true
            color: palette.window

            readonly property var previewLayoutOptions: {
                let all = AppContext.showModel ? AppContext.showModel.availableLayouts : []
                let filtered = []
                for (let i = 0; i < all.length; ++i) {
                    if (all[i] && all[i].toLowerCase() !== "disabled") {
                        filtered.push(all[i])
                    }
                }
                if (filtered.length === 0) {
                    filtered.push("Default")
                }
                return filtered
            }

            readonly property string effectivePreviewLayout: {
                let list = previewPane.previewLayoutOptions
                let chosen = (AppContext.lyricsModel ? AppContext.lyricsModel.previewLayoutName : "Default").replace(/\.fohl$/i, "")
                if (list && list.indexOf(chosen) >= 0) {
                    return chosen
                }
                if (list && list.indexOf("Default") >= 0) {
                    return "Default"
                }
                return (list && list.length > 0) ? list[0] : "Default"
            }
            onEffectivePreviewLayoutChanged: previewLayoutCombo.syncIndex()

            Connections {
                target: AppContext.lyricsModel
                function onPreviewLayoutNameChanged() {
                    previewLayoutCombo.syncIndex()
                }
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 16

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: "Arrangement Preview"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                        font.bold: true
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        verticalAlignment: Text.AlignVCenter
                    }

                    Label {
                        text: "Layout:"
                        font.pixelSize: 12
                        font.bold: true
                        color: "#9a9ca8"
                        verticalAlignment: Text.AlignVCenter
                    }

                    ComboBox {
                        id: previewLayoutCombo
                        focusPolicy: Qt.NoFocus
                        Layout.minimumWidth: 120
                        Layout.preferredWidth: 190
                        Layout.maximumWidth: 260
                        model: previewPane.previewLayoutOptions

                        function syncIndex() {
                            let list = previewPane.previewLayoutOptions
                            if (!list || list.length === 0) {
                                currentIndex = -1
                                return
                            }
                            let idx = list.indexOf(previewPane.effectivePreviewLayout)
                            if (idx < 0) idx = 0
                            if (currentIndex !== idx) {
                                currentIndex = idx
                            }
                        }

                        onModelChanged: syncIndex()
                        Component.onCompleted: syncIndex()
                        onActivated: function(idx) {
                            let chosen = textAt(idx)
                            if (chosen !== "") {
                                AppContext.lyricsModel.previewLayoutName = chosen
                            }
                        }

                        FohToolTip {
                            visible: previewLayoutCombo.hovered
                            text: "Select layout for previewing slides"
                        }
                    }
                }

                GridView {
                    id: previewGrid
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    cellWidth: 320 * zoomSlider.value
                    cellHeight: 180 * zoomSlider.value + 20
                    cacheBuffer: Math.max(200, cellHeight)
                    clip: true
                    model: AppContext.lyricsModel.previewDeckModel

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
                        void previewGrid._layoutCacheRev;
                        let key = (name || "Default").replace(/\.fohl$/i, "");
                        if (previewGrid._layoutPropsCache[key] === undefined) {
                            previewGrid._layoutPropsCache[key] = AppContext.showModel.getLayoutProperties(key);
                        }
                        return previewGrid._layoutPropsCache[key];
                    }

                    Connections {
                        target: AppContext.layoutEditorModel
                        function onLayoutSaved() {
                            previewGrid._layoutPropsCache = ({});
                            previewGrid._layoutCacheRev++;
                        }
                        function onLayoutsListChanged() {
                            previewGrid._layoutPropsCache = ({});
                            previewGrid._layoutCacheRev++;
                        }
                    }

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    delegate: Item {
                        width: previewGrid.cellWidth - 20
                        height: previewGrid.cellHeight - 20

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
                            
                            // Slide Preview (renders with monitor fidelity using selected layout)
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                color: "#000000"
                                topRightRadius: 11
                                bottomRightRadius: 11
                                clip: true

                                SlidePreview {
                                    anchors.fill: parent
                                    layoutName: previewPane.effectivePreviewLayout
                                    sharedLayoutProps: previewGrid.getCachedLayoutProps(layoutName)
                                    slideText: model.slideText || ""
                                    nextSlideText: model.nextSlideText || ""
                                    foregroundMedia: model.foregroundMedia || ""
                                    globalBackgroundMedia: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.globalBackgroundMedia : ""
                                    globalBackgroundFitMode: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.globalBackgroundFitMode : "fill"
                                    allowImageFallback: false
                                    showBackground: true
                                    playVideos: false
                                    renderTimers: true
                                    renderCustomElements: true
                                    useExplicitMetadata: true
                                    slideCountText: previewGrid.count > 0 ? ((index + 1) + " / " + previewGrid.count) : ""
                                    groupSlideCountText: model.groupSlideCountText || ""
                                    componentGroupName: model.componentName || ""
                                    nextComponentGroupName: model.nextComponentName || ""
                                    showProgressHtml: (AppContext.showModel && AppContext.showModel.showProgressText !== "")
                                                      ? AppContext.showModel.showProgressText
                                                      : (AppContext.lyricsModel.currentTitle || "")
                                    explicitMinimapTypes: AppContext.lyricsModel.previewDeckModel ? AppContext.lyricsModel.previewDeckModel.minimapTypes : []
                                    explicitMinimapActiveIndex: index
                                    quickEditEnabled: false
                                    topRightRadius: 11
                                    bottomRightRadius: 11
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
                            source: previewGrid.cornerHiderTopRight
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
                            source: previewGrid.cornerHiderBottomRight
                        }

                        // Static border for read-only preview
                        Rectangle {
                            anchors.fill: parent
                            color: "transparent"
                            border.color: Qt.rgba(1,1,1,0.1)
                            border.width: 1
                            radius: 12
                            visible: true
                            antialiasing: true
                            z: 10
                        }
                    }
                }
                
                // Bottom control bar for Zoom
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
                        onTriggered: AppContext.settingsManager.slideDecksZoom = zoomSlider.value
                    }
                    Slider {
                        id: zoomSlider
                        focusPolicy: Qt.NoFocus
                        Layout.preferredWidth: 200
                        from: 0.5
                        to: 2.5
                        Component.onCompleted: value = AppContext.settingsManager.slideDecksZoom
                        Connections {
                            target: AppContext.settingsManager
                            function onSlideDecksZoomChanged() {
                                if (!zoomSlider.pressed && !zoomPersistTimer.running) {
                                    zoomSlider.value = AppContext.settingsManager.slideDecksZoom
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
                                AppContext.settingsManager.slideDecksZoom = value
                            }
                        }
                        Component.onDestruction: {
                            if (zoomPersistTimer.running) {
                                zoomPersistTimer.stop()
                                AppContext.settingsManager.slideDecksZoom = value
                            }
                        }
                    }
                    Label {
                        text: Math.round(zoomSlider.value * 100) + "%"
                    }
                    Item {
                        Layout.fillWidth: true // Spacer
                    }
                }
            }
        }
    }
    
    FileDialog {
        id: importDialog
        title: "Import FOHD File"
        nameFilters: ["FOH Media SlideDeck (*.fohd)"]
        onAccepted: AppContext.lyricsModel.importFile(selectedFile)
    }

    FileDialog {
        id: importProDialog
        title: "Import ProPresenter Files"
        nameFilters: ["ProPresenter Files (*.pro)"]
        fileMode: FileDialog.OpenFiles
        onAccepted: AppContext.lyricsModel.importProFiles(selectedFiles)
    }

    FileDialog {
        id: addImageFilesDialog
        title: "Add Media Slides"
        nameFilters: [
            "Media Files (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.mp4 *.m4v *.mov *.webm *.avi *.mkv)",
            "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)",
            "Videos (*.mp4 *.m4v *.mov *.webm *.avi *.mkv)"
        ]
        fileMode: FileDialog.OpenFiles
        onAccepted: AppContext.lyricsModel.addImageSlidesFromUrls(selectedFiles)
    }

    MediaPickerDialog {
        id: slideMediaPickerDialog
        mediaType: "all"
        title: root.replaceSlideIndex >= 0 ? "Replace Media Slide" : "Add Media Slide from Library"
        onFileSelected: function(filePath, fileUrl) {
            if (root.replaceSlideIndex >= 0) {
                AppContext.lyricsModel.replaceImageSlide(root.replaceSlideIndex, filePath)
                root.replaceSlideIndex = -1
            } else {
                AppContext.lyricsModel.addImageSlideFromMedia(filePath)
            }
        }
        onClosed: root.replaceSlideIndex = -1
    }

    FohDialog {
        id: newImageDeckDialog
        title: "New Media Deck"
        subtitle: "Create a new media slide deck in your library"
        iconName: "image-plus"
        acceptText: "Create Deck"
        rejectText: "Cancel"
        acceptEnabled: newImageDeckNameField.text.trim() !== ""
        width: 400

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
                id: newImageDeckNameField
                Layout.fillWidth: true
                placeholderText: "e.g., Announcements, Sermon Media"
                onAccepted: if (newImageDeckDialog.acceptEnabled) newImageDeckDialog.accept()
            }
        }

        onOpened: {
            newImageDeckNameField.text = "Media"
            Qt.callLater(function() {
                newImageDeckNameField.forceActiveFocus()
                newImageDeckNameField.selectAll()
            })
        }
        onAccepted: {
            AppContext.lyricsModel.newImageDeck(newImageDeckNameField.text.trim())
            root.editorMode = "images"
        }
    }

    FohDialog {
        id: deleteDialog
        title: "Delete Slide Deck"
        subtitle: "This action cannot be undone"
        iconName: "trash"
        destructive: true
        acceptText: "Delete Deck"
        rejectText: "Cancel"
        width: 420

        property string filename: ""
        property string deckTitle: ""

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: "Are you sure you want to permanently delete this slide deck from your library?"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: "#d8dae4"
                lineHeight: 1.4
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: delDeckTitleLbl.implicitHeight + 16
                radius: 6
                color: "#15151a"
                border.width: 1
                border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                Label {
                    id: delDeckTitleLbl
                    anchors.fill: parent
                    anchors.margins: 8
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: deleteDialog.deckTitle
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.bold: true
                    color: "#f2f3f8"
                    elide: Text.ElideRight
                }
            }
        }

        onAccepted: {
            AppContext.lyricsModel.removeLibraryItem(filename)
        }
    }
}

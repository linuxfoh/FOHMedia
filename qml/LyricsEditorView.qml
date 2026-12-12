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

    property string libraryFilter: "all" // "all" | "lyrics" | "images"
    property string editorMode: "lyrics" // "lyrics" | "images"
    property string previewScreen: "Audience"
    property int replaceSlideIndex: -1

    readonly property bool hasOpenDialog:
        slideMediaPickerDialog.visible ||
        newImageDeckDialog.visible ||
        deleteMappingDialog.visible ||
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
        }
    }

    property bool _completedInit: false

    Component.onCompleted: {
        AppContext.lyricsModel.refreshLibrary()
        AppContext.lyricsModel.notifyAvailableLayoutsChanged()
        AppContext.lyricsModel.reloadCurrentDeck()
        root.editorMode = AppContext.lyricsModel.isCurrentDeckImageDeck ? "images" : "lyrics"
        _completedInit = true
    }
    onVisibleChanged: {
        if (visible && _completedInit) {
            AppContext.lyricsModel.refreshLibrary()
            AppContext.lyricsModel.notifyAvailableLayoutsChanged()
        }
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

    Dialog {
        id: newArrangementDialog
        title: "New Arrangement"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        modal: true
        padding: 24
        
        ColumnLayout {
            spacing: 12
            Label { text: "Arrangement Name:" }
            TextField {
                id: newArrangementField
                Layout.fillWidth: true
                onAccepted: newArrangementDialog.accept()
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
            newArrangementField.forceActiveFocus()
        }
    }

    Dialog {
        id: cloneArrangementDialog
        title: "Clone Arrangement"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        modal: true
        padding: 24
        
        ColumnLayout {
            spacing: 12
            Label { text: "New Arrangement Name:" }
            TextField {
                id: cloneArrangementField
                Layout.fillWidth: true
                onAccepted: cloneArrangementDialog.accept()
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
            cloneArrangementField.forceActiveFocus()
        }
    }

    Dialog {
        id: renameArrangementDialog
        title: "Rename Arrangement"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        modal: true
        padding: 24
        property string oldName: ""
        
        ColumnLayout {
            spacing: 12
            Label { text: "New Arrangement Name:" }
            TextField {
                id: renameArrangementField
                Layout.fillWidth: true
                onAccepted: renameArrangementDialog.accept()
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
            renameArrangementField.forceActiveFocus()
            renameArrangementField.selectAll()
        }
    }
    
    Dialog {
        id: deleteMappingDialog
        title: "Remove Screen Layout"
        standardButtons: Dialog.Yes | Dialog.No
        anchors.centerIn: parent
        modal: true
        padding: 24
        property string screenName: ""
        
        Label {
            text: "Are you sure you want to remove the layout mapping for screen '" + deleteMappingDialog.screenName + "'?"
        }
        
        onAccepted: {
            AppContext.lyricsModel.removeScreenLayoutMapping(deleteMappingDialog.screenName)
        }
    }

    Connections {
        target: AppContext.lyricsModel
        function onRawLyricsTextChanged() {
            if (lyricsEditor.text !== AppContext.lyricsModel.rawLyricsText) {
                lyricsEditor.text = AppContext.lyricsModel.rawLyricsText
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
                    Label {
                        text: "Library"
                        font.bold: true
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                        Layout.fillWidth: true
                    }
                    ToolButton {
                        text: "⎘"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {

                            visible: parent.hovered

                            text: "Import..."

                        }
                        onClicked: importDialog.open()
                    }
                    ToolButton {
                        text: "⎘"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {

                            visible: parent.hovered

                            text: "Import Pro files..."

                        }
                        onClicked: importProDialog.open()
                    }
                    ToolButton {
                        text: "🖼️"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 16 : 18
                        FohToolTip {
                            visible: parent.hovered
                            text: "New Image Deck"
                        }
                        onClicked: newImageDeckDialog.open()
                    }
                    ToolButton {
                        text: "⊕"
                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 18 : 20
                        FohToolTip {
                            visible: parent.hovered
                            text: "New Lyrics Deck"
                        }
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
                            { key: "images", label: "Images" }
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
                    onTextChanged: {
                        libraryList.currentIndex = -1
                    }
                    Keys.onUpPressed: (event) => {
                        if (libraryList.currentIndex > 0) libraryList.currentIndex--
                        else if (libraryList.currentIndex === -1 && libraryList.count > 0) libraryList.currentIndex = libraryList.count - 1
                        if (libraryList.currentIndex >= 0) libraryList.positionViewAtIndex(libraryList.currentIndex, ListView.Contain)
                        event.accepted = true
                    }
                    Keys.onDownPressed: (event) => {
                        if (libraryList.currentIndex < libraryList.count - 1) libraryList.currentIndex++
                        else if (libraryList.currentIndex === -1 && libraryList.count > 0) libraryList.currentIndex = 0
                        if (libraryList.currentIndex >= 0) libraryList.positionViewAtIndex(libraryList.currentIndex, ListView.Contain)
                        event.accepted = true
                    }
                    function _activateSearchSelection() {
                        let targetData = null;
                        if (libraryList.currentIndex >= 0 && libraryList.currentIndex < libraryList.count) {
                            targetData = libraryList.model[libraryList.currentIndex];
                        } else if (libraryList.count === 1) {
                            targetData = libraryList.model[0];
                        }
                        if (targetData) {
                            AppContext.lyricsModel.loadFromLibrary(targetData.filename)
                        }
                    }
                    Keys.onReturnPressed: (event) => {
                        _activateSearchSelection()
                        event.accepted = true
                    }
                    Keys.onEnterPressed: (event) => {
                        _activateSearchSelection()
                        event.accepted = true
                    }
                }

                ListView {
                    id: libraryList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    currentIndex: -1
                    onModelChanged: currentIndex = -1
                    model: {
                        let allFiles = AppContext.lyricsModel.libraryFiles
                        let query = searchField.text.toLowerCase().trim()
                        return allFiles.filter(function(item) {
                            if (root.libraryFilter === "images" && !item.isImageDeck) return false
                            if (root.libraryFilter === "lyrics" && item.isImageDeck) return false
                            if (query !== "" && !item.title.toLowerCase().includes(query)) return false
                            return true
                        })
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
                        text: modelData.title
                        leftPadding: 15
                        rightPadding: modelData.isImageDeck ? 74 : 42
                        highlighted: {
                            if (ListView.isCurrentItem) return true
                            let curSrc = AppContext.lyricsModel.currentSourceFile
                            if (curSrc !== "") {
                                let itemFn = modelData.filename ? modelData.filename.replace(/\\/g, "/").split("/").pop() : ""
                                return itemFn === curSrc
                            }
                            return false
                        }
                        onClicked: {
                            ListView.view.currentIndex = index
                            AppContext.lyricsModel.loadFromLibrary(modelData.filename)
                        }

                        Rectangle {
                            visible: modelData.isImageDeck === true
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
                                text: "IMG"
                                font.pixelSize: 9
                                font.bold: true
                                color: "#86efac"
                            }
                        }
                        
                        ToolButton {
                            id: removeLibBtn
                            text: "\u2296" // Minus in circle
                            font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            FohToolTip {

                                visible: parent.hovered

                                text: "Remove " + modelData.title

                            }
                            onClicked: {
                                deleteDialog.filename = modelData.filename
                                deleteDialog.deckTitle = modelData.title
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
                                text: "Images (" + AppContext.lyricsModel.imageSlideCount + ")"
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
                    ToolButton {
                        visible: root.editorMode === "lyrics"
                        text: "➕"
                        FohToolTip {
                            visible: parent.hovered
                            text: "Insert default components..."
                        }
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
                    ToolButton {
                        visible: root.editorMode === "lyrics"
                        text: "🏷️"
                        FohToolTip {

                            visible: parent.hovered

                            text: "Insert Component Tag"

                        }
                        onClicked: {
                            let masterComponentList = [
                                "Verse", "Verse 1", "Verse 2", "Verse 3", "Verse 4", "Verse 5", "Verse 6",
                                "Chorus", "Chorus 1", "Chorus 2", "Chorus 3", "Chorus 4",
                                "Bridge", "Bridge 1", "Bridge 2", "Bridge 3",
                                "PreChorus", "Refrain",
                                "Tag", "Tag 1", "Tag 2",
                                "Intro", "Ending", "Outro",
                                "Interlude", "Instrumental", "Vamp", "Turnaround", "PassThrough",
                                "Blank"
                            ]
                            let currentText = lyricsEditor.text
                            menuInstantiator.model = masterComponentList.filter(comp => currentText.indexOf("[" + comp + "]") === -1)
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
                    ToolButton {
                        visible: root.editorMode === "lyrics"
                        text: "🧹"
                        FohToolTip {

                            visible: parent.hovered

                            text: "Clean Lyrics"

                        }
                        onClicked: {
                            let lines = lyricsEditor.text.split('\n');
                            let punctRegex = /[!"#$%&()*+,\-./:;<=>?@\[\\\]^_`{|}~“”…«»]/g;
                            for (let i = 0; i < lines.length; i++) {
                                let trimmed = lines[i].trim();
                                if (trimmed.startsWith("[") && trimmed.endsWith("]")) {
                                    continue;
                                }
                                lines[i] = lines[i].replace(punctRegex, "");
                            }
                            lyricsEditor.text = lines.join('\n');
                        }
                    }

                    Button {
                        text: "Save"
                        highlighted: true
                        implicitHeight: 28
                        onClicked: {
                            if (root.editorMode === "images") {
                                AppContext.lyricsModel.saveDeck(false)
                            } else {
                                AppContext.lyricsModel.rawLyricsText = lyricsEditor.text
                                AppContext.lyricsModel.saveDeck(true)
                            }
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
                            placeholderText: "[Verse 1]\nEnter lyrics here...\n\nSeparate slides with a blank line"
                            placeholderTextColor: "#5C6370"
                            wrapMode: TextArea.Wrap
                            selectByMouse: true
                            background: null // Remove default background

                            Component.onCompleted: {
                                AppContext.lyricsModel.attachSyntaxHighlighter(lyricsEditor.textDocument)
                            }

                            onTextChanged: {
                                if (AppContext.lyricsModel.rawLyricsText !== text) {
                                    AppContext.lyricsModel.rawLyricsText = text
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
                                    text: "🖼️"
                                    font.pixelSize: 36
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: "Drop images here to add slides"
                                    color: "#c4c4d0"
                                    font.pixelSize: 13
                                    font.bold: true
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: "PNG, JPG, WEBP, BMP — or use + Files / + Media above"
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

                                        // Thumbnail with slide index badge
                                        Rectangle {
                                            Layout.preferredWidth: 112
                                            Layout.preferredHeight: 63
                                            Layout.alignment: Qt.AlignTop
                                            radius: 4
                                            color: "#0e0e10"
                                            border.color: "#363640"
                                            border.width: 1
                                            clip: true

                                            Image {
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                fillMode: Image.PreserveAspectFit
                                                asynchronous: true
                                                sourceSize: Qt.size(224, 126)
                                                source: model.foregroundImage ? AppContext.getImageProviderUrl(model.foregroundImage) : ""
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
                                                    text: model.fileName || "Image Slide"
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
                                                    FohToolTip { visible: parent.hovered; text: "Replace Image" }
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

        // Middle Pane: Metadata and Arrangement
        Item {
            SplitView.preferredWidth: 600
            SplitView.minimumWidth: 200
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 16

            GroupBox {
                label: Label {
                    text: "Properties"
                    font.bold: true
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                    topPadding: 10
                }
                Layout.fillWidth: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    TextField {
                        id: titleField
                        placeholderText: "Title"
                        Layout.fillWidth: true
                        text: AppContext.lyricsModel.currentTitle
                        onTextEdited: AppContext.lyricsModel.currentTitle = text
                    }

                    TextField {
                        id: artistField
                        placeholderText: "Artist(s)"
                        Layout.fillWidth: true
                        text: AppContext.lyricsModel.currentArtists
                        onTextEdited: AppContext.lyricsModel.currentArtists = text
                    }

                    TextField {
                        id: copyrightField
                        placeholderText: "Copyright"
                        Layout.fillWidth: true
                        text: AppContext.lyricsModel.currentCopyright
                        onTextEdited: AppContext.lyricsModel.currentCopyright = text
                    }

                    TextField {
                        id: ccliField
                        placeholderText: "CCLI Number"
                        Layout.fillWidth: true
                        text: AppContext.lyricsModel.currentCcli
                        onTextEdited: AppContext.lyricsModel.currentCcli = text
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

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

            GroupBox {
                label: Label {
                    text: "Screen Layouts"
                    font.bold: true
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                    topPadding: 10
                }
                Layout.fillWidth: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    Repeater {
                        model: AppContext.lyricsModel.screenLayoutMappings

                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                text: modelData.screenName
                                Layout.preferredWidth: 100
                            }
                            ComboBox {
                                id: layoutCombo
                                Layout.fillWidth: true
                                model: AppContext.lyricsModel.availableLayouts
                                currentIndex: {
                                    let list = AppContext.lyricsModel.availableLayouts
                                    if (!list || list.length === 0) return -1
                                    let target = (modelData.layoutFile || "").replace(/\.fohl$/i, "")
                                    let idx = list.indexOf(target)
                                    if (idx >= 0) return idx
                                    return list.indexOf(modelData.layoutFile || "")
                                }

                                onActivated: function(idx) {
                                    let chosen = textAt(idx)
                                    if (chosen !== "") {
                                        AppContext.lyricsModel.setScreenLayoutMapping(modelData.screenName, chosen)
                                    }
                                }
                            }
                            ToolButton {
                                text: "❌"
                                visible: modelData.screenName !== "Audience" && modelData.screenName !== "Stage"
                                FohToolTip {

                                    visible: parent.hovered

                                    text: "Remove layout mapping"

                                }
                                onClicked: {
                                    deleteMappingDialog.screenName = modelData.screenName
                                    deleteMappingDialog.open()
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Button {
                            text: "Add Screen Layout..."
                            onClicked: addScreenLayoutMenu.open()

                            Menu {
                                id: addScreenLayoutMenu
                                y: parent.height

                                Instantiator {
                                    model: {
                                        let currentMappings = AppContext.lyricsModel.screenLayoutMappings.map(m => m.screenName)
                                        let allScreens = AppContext.screenModel.getScreenNames()
                                        return allScreens.filter(s => currentMappings.indexOf(s) === -1)
                                    }
                                    onObjectAdded: function(index, object) { addScreenLayoutMenu.insertItem(index, object) }
                                    onObjectRemoved: function(index, object) { addScreenLayoutMenu.removeItem(object) }
                                    delegate: MenuItem {
                                        text: modelData
                                        onTriggered: {
                                            AppContext.lyricsModel.addScreenLayoutMapping(modelData, "Default.fohl")
                                        }
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        
                        Label {
                            text: "Background Video:"
                        }
                        
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            
                            ToolButton {
                                id: bgVideoBtn
                                text: "🎥"
                                font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                                FohToolTip {

                                    visible: parent.hovered

                                    text: AppContext.lyricsModel.currentDeck && AppContext.lyricsModel.currentDeck.globalBackgroundMedia !== "" ? "Change Background Video\nCurrent: " + AppContext.lyricsModel.currentDeck.globalBackgroundMedia : "Set Background Video"

                                }
                                onClicked: bgVideoDialog.open()
                            }
                            
                            ToolButton {
                                id: clearBgVideoBtn
                                text: "❌"
                                font.pixelSize: 12
                                visible: AppContext.lyricsModel.currentDeck && AppContext.lyricsModel.currentDeck.globalBackgroundMedia !== ""
                                FohToolTip {

                                    visible: parent.hovered

                                    text: "Remove Background Video"

                                }
                                onClicked: {
                                    if (AppContext.lyricsModel.currentDeck) {
                                        AppContext.lyricsModel.currentDeck.globalBackgroundMedia = ""
                                        AppContext.lyricsModel.saveDeck(false)
                                    }
                                }
                            }
                            
                            Label {
                                text: AppContext.lyricsModel.currentDeck && AppContext.lyricsModel.currentDeck.globalBackgroundMedia !== "" ? AppContext.lyricsModel.currentDeck.globalBackgroundMedia.split('/').pop() : "None"
                                elide: Text.ElideLeft
                                Layout.fillWidth: true
                                color: "#888"
                                font.italic: true
                            }
                        }
                    }

                    MediaPickerDialog {
                        id: bgVideoDialog
                        mediaType: "video"
                        onFileSelected: function(filePath, fileUrl) {
                            if (AppContext.lyricsModel.currentDeck) {
                                AppContext.lyricsModel.currentDeck.globalBackgroundMedia = filePath
                                AppContext.lyricsModel.saveDeck(false)
                            }
                        }
                    }
                }
            }

            GroupBox {
                id: arrangementGroup
                label: Label {
                    text: "Arrangements"
                    font.bold: true
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                property int activeInsertIndex: -1

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 16

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: "Default Arrangement:"
                        }
                        ComboBox {
                            Layout.fillWidth: true
                            model: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames : []
                            currentIndex: {
                                if (!AppContext.lyricsModel.currentDeck) return -1;
                                return find(AppContext.lyricsModel.currentDeck.defaultArrangementName);
                            }
                            onActivated: function(index) {
                                if (AppContext.lyricsModel.currentDeck && index >= 0) {
                                    AppContext.lyricsModel.setDefaultArrangementName(AppContext.lyricsModel.currentDeck.arrangementNames[index]);
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        
                        Label {
                            text: "Active:"
                        }
                        
                        ComboBox {
                            Layout.fillWidth: true
                            model: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames : []
                            currentIndex: {
                                if (!AppContext.lyricsModel.currentDeck) return -1;
                                return find(AppContext.lyricsModel.currentDeck.activeArrangementName);
                            }
                            onActivated: function(index) {
                                if (AppContext.lyricsModel.currentDeck && index >= 0) {
                                    AppContext.lyricsModel.setActiveArrangementName(AppContext.lyricsModel.currentDeck.arrangementNames[index]);
                                    arrangementAutoSaveTimer.restart();
                                }
                            }
                        }
                        
                        Button {
                            text: "New"
                            onClicked: newArrangementDialog.open()
                        }
                        
                        Button {
                            text: "Clone"
                            onClicked: cloneArrangementDialog.open()
                        }
                        
                        Button {
                            text: "Rename"
                            enabled: AppContext.lyricsModel.currentDeck && AppContext.lyricsModel.currentDeck.activeArrangementName !== ""
                            onClicked: {
                                renameArrangementDialog.oldName = AppContext.lyricsModel.currentDeck.activeArrangementName;
                                renameArrangementDialog.open();
                            }
                        }
                        
                        Button {
                            text: "Delete"
                            enabled: (AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.arrangementNames.length : 0) > 1
                            onClicked: {
                                if (AppContext.lyricsModel.currentDeck) {
                                    AppContext.lyricsModel.removeArrangement(AppContext.lyricsModel.currentDeck.activeArrangementName)
                                    arrangementAutoSaveTimer.restart()
                                }
                            }
                        }
                    }
                    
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
                            model: AppContext.lyricsModel.availableComponents
                            delegate: Item {
                                id: availableWrapper
                                property string dragText: modelData
                                property bool isDragging: false
                                property int calculatedWidth: availableLabel.implicitWidth + 32
                                width: calculatedWidth
                                height: 32
                                
                                Rectangle {
                                    id: availablePill
                                    height: 32
                                    width: availableWrapper.calculatedWidth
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
                                    Drag.dragType: Drag.Internal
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
                                                if (arrangementGroup.activeInsertIndex !== -1) {
                                                    AppContext.lyricsModel.arrangementModel.removeComponent(arrangementGroup.activeInsertIndex);
                                                    arrangementGroup.activeInsertIndex = -1;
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
                        color: palette.mid
                    }
                    
                    Label {
                        text: "Current Sequence"
                        font.bold: true
                    }
                    
                    DropArea {
                        id: sequenceOuterDropArea
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        
                        onEntered: (drag) => {
                            if (drag.source && drag.source.parent === availableFlow) {
                                let text = drag.source.dragText;
                                if (arrangementGroup.activeInsertIndex === -1 && text) {
                                    AppContext.lyricsModel.arrangementModel.appendComponent(text);
                                    arrangementGroup.activeInsertIndex = AppContext.lyricsModel.arrangementModel.rowCount() - 1;
                                }
                            }
                        }
                        
                        onExited: {
                            // Only remove if we actually left the DropArea entirely.
                            // The release timer handles drops outside the window.
                        }
                        
                        onDropped: (drop) => {
                            if (arrangementGroup.activeInsertIndex !== -1) {
                                arrangementGroup.activeInsertIndex = -1; // Commit!
                                drop.accept();
                            } else if (drop.source && drop.source.dragText) {
                                let text = drop.source.dragText;
                                if (text) AppContext.lyricsModel.arrangementModel.appendComponent(text);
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
                                model: AppContext.lyricsModel.arrangementModel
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
                                        opacity: index === arrangementGroup.activeInsertIndex ? 0 : 1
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
                                            anchors.rightMargin: 32
                                            drag.target: sequencePill
                                            cursorShape: Qt.OpenHandCursor
                                            
                                            onPressed: cursorShape = Qt.ClosedHandCursor
                                            onReleased: cursorShape = Qt.OpenHandCursor
                                        }
                                    }
                                    
                                    DropArea {
                                        id: sequenceDropArea
                                        anchors.fill: parent
                                        
                                        onPositionChanged: (drag) => {
                                            let sourceIsAvailable = (drag.source && drag.source.parent === availableFlow);
                                            let sourceIsSequence = (drag.source && drag.source.parent === sequenceFlow);
                                            
                                            if (sourceIsAvailable && arrangementGroup.activeInsertIndex !== -1) {
                                                let insertIndex = drag.x < width / 2 ? index : index + 1;
                                                let fromIndex = arrangementGroup.activeInsertIndex;
                                                
                                                if (fromIndex !== insertIndex) {
                                                    if (fromIndex < insertIndex) insertIndex--;
                                                    if (fromIndex !== insertIndex) {
                                                        AppContext.lyricsModel.arrangementModel.moveComponent(fromIndex, insertIndex);
                                                        arrangementGroup.activeInsertIndex = insertIndex;
                                                    }
                                                }
                                            } else if (sourceIsSequence) {
                                                let fromIndex = drag.source.itemIndex;
                                                let insertIndex = drag.x < width / 2 ? index : index + 1;
                                                
                                                if (fromIndex !== insertIndex) {
                                                    if (fromIndex < insertIndex) insertIndex--;
                                                    if (fromIndex !== insertIndex) {
                                                        AppContext.lyricsModel.arrangementModel.moveComponent(fromIndex, insertIndex);
                                                    }
                                                }
                                            }
                                        }
                                        
                                        onDropped: (drop) => {
                                            if (arrangementGroup.activeInsertIndex !== -1) {
                                                arrangementGroup.activeInsertIndex = -1;
                                                drop.accept();
                                            } else if (drop.source && drop.source.dragText) {
                                                let text = drop.source.dragText;
                                                let insertIndex = drop.x < width / 2 ? index : index + 1;
                                                if (text) AppContext.lyricsModel.arrangementModel.insertComponent(insertIndex, text);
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

        // Fourth Pane: Arrangement Preview
        Rectangle {
            SplitView.fillWidth: true
            color: palette.window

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
                        topPadding: 6
                    }

                    // Dynamic preview screen switcher (reflects all mapped screens, incl. custom screens)
                    RowLayout {
                        spacing: 3
                        Repeater {
                            model: {
                                let mappings = AppContext.lyricsModel.screenLayoutMappings
                                if (!mappings || mappings.length === 0) return ["Audience", "Stage"]
                                let names = mappings.map(function(m) { return m.screenName })
                                if (names.indexOf(root.previewScreen) === -1 && names.length > 0) {
                                    Qt.callLater(function() { root.previewScreen = names[0] })
                                }
                                return names
                            }
                            delegate: AbstractButton {
                                id: screenChip
                                implicitHeight: 24
                                implicitWidth: screenChipLbl.implicitWidth + 16
                                focusPolicy: Qt.NoFocus
                                property bool isActive: root.previewScreen === modelData
                                onClicked: root.previewScreen = modelData
                                background: Rectangle {
                                    radius: 4
                                    color: screenChip.isActive
                                           ? (modelData === "Stage" ? "#1f3247" : Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.22))
                                           : (screenChip.hovered ? "#2a2a30" : "#202024")
                                    border.color: screenChip.isActive ? (modelData === "Stage" ? "#3b82f6" : palette.highlight) : "#32323a"
                                    border.width: 1
                                }
                                contentItem: Label {
                                    id: screenChipLbl
                                    text: modelData
                                    font.pixelSize: 11
                                    font.bold: screenChip.isActive
                                    color: screenChip.isActive ? "#ffffff" : "#a0a0ac"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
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
                            
                            // Slide Preview (faithful to assigned screen layout, including Disabled & SlideImage)
                            SlidePreview {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                layoutName: {
                                    let chosen = (model.layouts && model.layouts[root.previewScreen]) ? model.layouts[root.previewScreen] : ""
                                    if (chosen === "") {
                                        return root.previewScreen === "Stage" ? "StageDefault" : "Default"
                                    }
                                    if (chosen === "Disabled.fohl") return "Disabled"
                                    return chosen
                                }
                                slideText: model.slideText || ""
                                nextSlideText: model.nextSlideText || ""
                                foregroundMedia: model.foregroundMedia || ""
                                globalBackgroundMedia: AppContext.lyricsModel.currentDeck ? AppContext.lyricsModel.currentDeck.globalBackgroundMedia : ""
                                allowImageFallback: false
                                showBackground: true
                                renderTimers: false
                                topRightRadius: 11
                                bottomRightRadius: 11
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
        title: "Add Image Slides"
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"]
        fileMode: FileDialog.OpenFiles
        onAccepted: AppContext.lyricsModel.addImageSlidesFromUrls(selectedFiles)
    }

    MediaPickerDialog {
        id: slideMediaPickerDialog
        mediaType: "image"
        title: root.replaceSlideIndex >= 0 ? "Replace Image Slide" : "Add Image Slide from Library"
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

    Dialog {
        id: newImageDeckDialog
        title: "New Image Deck"
        width: 340
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel

        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            TextField {
                id: newImageDeckNameField
                placeholderText: "Image Deck Name"
                Layout.fillWidth: true
                onAccepted: newImageDeckDialog.accept()
            }
        }

        onOpened: {
            newImageDeckNameField.text = "Images"
            newImageDeckNameField.forceActiveFocus()
            newImageDeckNameField.selectAll()
        }
        onAccepted: {
            AppContext.lyricsModel.newImageDeck(newImageDeckNameField.text.trim())
            root.editorMode = "images"
        }
    }

    Dialog {
        id: deleteDialog
        title: "Confirm Deletion"
        standardButtons: Dialog.Yes | Dialog.No
        anchors.centerIn: parent
        modal: true
        
        property string filename: ""
        property string deckTitle: ""

        background: Rectangle {
            color: palette.window
            border.color: palette.dark
            border.width: 1
            radius: 8
        }
        
        Label {
            text: "Are you sure you want to delete '" + deleteDialog.deckTitle + "'?\nThis action cannot be undone."
        }
        
        onAccepted: {
            AppContext.lyricsModel.removeLibraryItem(filename)
        }
    }
}

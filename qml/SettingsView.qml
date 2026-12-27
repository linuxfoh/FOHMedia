import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root
    width: StackView.view ? StackView.view.width : (parent ? parent.width : 0)
    height: StackView.view ? StackView.view.height : (parent ? parent.height : 0)

    property int activeSection: 0 // 0=Playback, 1=Network & Cast, 2=Services & Leaders, 3=Lyrics Editor, 4=Component Colors
    property int colorRev: 0

    onActiveSectionChanged: {
        if (settingsScroll.contentItem) {
            settingsScroll.contentItem.contentY = 0
        }
    }

    readonly property bool hasOpenDialog: Boolean(compColorDialogLoader.item && compColorDialogLoader.item.visible) ||
                                          Boolean(renameCustomCompDialogLoader.item && renameCustomCompDialogLoader.item.visible)

    readonly property int defaultLyricsFontSize: (Qt.platform.os === "osx" || Qt.platform.os === "macos") ? 12 : 14
    readonly property string effectiveLyricsFontFamily: AppContext.settingsManager.lyricsEditorFontFamily !== ""
                                                        ? AppContext.settingsManager.lyricsEditorFontFamily
                                                        : AppContext.fixedFontFamily
    readonly property int effectiveLyricsFontSize: AppContext.settingsManager.lyricsEditorFontSize > 0
                                                   ? AppContext.settingsManager.lyricsEditorFontSize
                                                   : defaultLyricsFontSize

    readonly property var componentColorDefs: [
        { label: "Intro",        prop: "introComponentColor",        def: "#BDB76B" },
        { label: "Verse",        prop: "verseComponentColor",        def: "#0072C6" },
        { label: "PreChorus",    prop: "prechorusComponentColor",    def: "#E75480" },
        { label: "Chorus",       prop: "chorusComponentColor",       def: "#D8005A" },
        { label: "Bridge",       prop: "bridgeComponentColor",       def: "#8A2BE2" },
        { label: "Tag",          prop: "tagComponentColor",          def: "#FF0000" },
        { label: "Interlude",    prop: "interludeComponentColor",    def: "#32CD32" },
        { label: "Refrain",      prop: "refrainComponentColor",      def: "#1db825" },
        { label: "Instrumental", prop: "instrumentalComponentColor", def: "#f1df2c" },
        { label: "Vamp",         prop: "vampComponentColor",         def: "#32CD32" },
        { label: "Turnaround",   prop: "turnaroundComponentColor",   def: "#32CD32" },
        { label: "Passthrough",  prop: "passthroughComponentColor",  def: "#000000" },
        { label: "Ending",       prop: "endingComponentColor",       def: "#BDB76B" },
        { label: "Outro",        prop: "outroComponentColor",        def: "#777132" },
        { label: "Blank",        prop: "blankComponentColor",        def: "#000000" }
    ]

    readonly property var defaultCustomColorCycle: [
        "#14B8A6", "#F97316", "#06B6D4", "#A855F7", "#EC4899", "#EAB308", "#3B82F6", "#10B981"
    ]
    property color draftCustomComponentColor: "#14B8A6"

    function nextSuggestedCustomColor() {
        let count = AppContext.settingsManager.customComponentCount
        return root.defaultCustomColorCycle[count % root.defaultCustomColorCycle.length]
    }

    Connections {
        target: AppContext.settingsManager
        function onLyricsColorChanged() {
            root.colorRev++
        }
    }

    function getComponentColorValue(propName) {
        let _ = root.colorRev
        return AppContext.settingsManager[propName]
    }

    function resetComponentColors() {
        AppContext.settingsManager.resetComponentColors()
    }

    function openColorDialog(propName, label, currentColor, mode) {
        let targetMode = mode || "builtin"
        compColorDialogLoader.pendingMode = targetMode
        compColorDialogLoader.pendingProp = propName
        compColorDialogLoader.pendingLabel = label
        compColorDialogLoader.pendingColor = currentColor
        compColorDialogLoader.active = true
        if (compColorDialogLoader.item) {
            compColorDialogLoader.item.targetMode = targetMode
            compColorDialogLoader.item.targetProp = propName
            compColorDialogLoader.item.targetLabel = label
            compColorDialogLoader.item.selectedColor = currentColor
            compColorDialogLoader.item.open()
        }
    }

    function openRenameCustomComponentDialog(currentName, currentColor) {
        let count = AppContext.countDecksUsingComponent(currentName)
        renameCustomCompDialogLoader.active = true
        if (renameCustomCompDialogLoader.item) {
            let dlg = renameCustomCompDialogLoader.item
            dlg.sourceName = currentName
            dlg.swatchColor = currentColor
            dlg.nameInput = currentName
            dlg.affectedDeckCount = count
            dlg.updateExistingDecks = true
            dlg.open()
        }
    }

    function previewArrangementPrefix(tmpl) {
        if (!tmpl || tmpl.trim() === "") return "(empty — defaults to arrangement name)"
        let d = new Date()
        let yyyy = Qt.formatDate(d, "yyyy")
        let mm = Qt.formatDate(d, "MM")
        let dd = Qt.formatDate(d, "dd")
        let leaders = AppContext.settingsManager.leaderNames
        let leader = (leaders && leaders.length > 0) ? leaders[0] : "Jordan"
        return tmpl.replace("<YYYY>", yyyy).replace("<MM>", mm).replace("<DD>", dd).replace("<LEADER-NAME>", leader).trim()
    }

    // Lazy-loaded single reusable ColorDialog for all component swatches
    Loader {
        id: compColorDialogLoader
        active: false
        property string pendingMode: "builtin"
        property string pendingProp: ""
        property string pendingLabel: ""
        property color pendingColor: "#ffffff"
        sourceComponent: Component {
            ColorDialog {
                id: compColorDialog
                property string targetMode: compColorDialogLoader.pendingMode
                property string targetProp: compColorDialogLoader.pendingProp
                property string targetLabel: compColorDialogLoader.pendingLabel
                title: "Select " + targetLabel + " Component Color"
                options: ColorDialog.ShowAlphaChannel
                onAccepted: {
                    if (targetMode === "custom") {
                        AppContext.settingsManager.setCustomComponentColor(targetLabel, selectedColor)
                    } else if (targetMode === "draft") {
                        root.draftCustomComponentColor = selectedColor
                    } else if (targetProp !== "") {
                        AppContext.settingsManager[targetProp] = selectedColor
                    }
                    compColorDialogLoader.active = false
                }
                onRejected: {
                    compColorDialogLoader.active = false
                }
            }
        }
    }

    // Lazy-loaded Rename Custom Component dialog
    Loader {
        id: renameCustomCompDialogLoader
        active: false
        sourceComponent: Component {
            FohDialog {
                id: renameCustomCompDialog
                title: "Rename Custom Component"
                subtitle: sourceName !== "" ? ("Renaming: " + sourceName) : "Update custom component name"
                iconName: "rename"
                acceptText: "Rename"
                rejectText: "Cancel"
                width: 450

                property string sourceName: ""
                property color swatchColor: "#14B8A6"
                property int affectedDeckCount: 0
                property bool updateExistingDecks: true
                property alias nameInput: renameCompNameField.text

                readonly property string cleanedInput: renameCompNameField.text.replace(/^\[|\]$/g, "").replace(/\s+/g, " ").trim()
                readonly property string validationError: {
                    let _ = AppContext.settingsManager.customComponentCount
                    if (cleanedInput === "" || cleanedInput === sourceName) return ""
                    return AppContext.settingsManager.validateCustomComponentRename(sourceName, renameCompNameField.text)
                }

                acceptEnabled: cleanedInput !== "" && cleanedInput !== sourceName && validationError === ""

                contentItem: ColumnLayout {
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: "COMPONENT NAME"
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 0.8
                                color: "#8e909e"
                                Layout.fillWidth: true
                            }
                            Label {
                                visible: renameCustomCompDialog.validationError !== ""
                                text: renameCustomCompDialog.validationError
                                font.pixelSize: 11
                                color: "#f59e0b"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 36
                                radius: 6
                                color: renameCustomCompDialog.swatchColor
                                border.color: "#55ffffff"
                                border.width: 1

                                Label {
                                    anchors.centerIn: parent
                                    text: renameCustomCompDialog.cleanedInput.length > 0
                                          ? renameCustomCompDialog.cleanedInput.substring(0, 2).toUpperCase()
                                          : renameCustomCompDialog.sourceName.substring(0, 2).toUpperCase()
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: renameCustomCompDialog.swatchColor.hslLightness > 0.5 ? "#121216" : "#ffffff"
                                }
                            }

                            FohTextField {
                                id: renameCompNameField
                                Layout.fillWidth: true
                                clearable: true
                                placeholderText: "Enter component name..."
                                onAccepted: {
                                    if (renameCustomCompDialog.acceptEnabled) {
                                        renameCustomCompDialog.accept()
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: renameCustomCompDialog.affectedDeckCount > 0
                        Layout.fillWidth: true
                        implicitHeight: updateDecksRow.implicitHeight + 20
                        radius: 6
                        color: "#16161c"
                        border.color: "#2c2e38"
                        border.width: 1

                        RowLayout {
                            id: updateDecksRow
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: "Update existing slide decks"
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: "#e6e8f0"
                                }

                                Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 11
                                    color: "#8a8c98"
                                    text: renameCustomCompDialog.affectedDeckCount === 1
                                          ? ("Also rename [" + renameCustomCompDialog.sourceName + "] in 1 slide deck that uses it")
                                          : ("Also rename [" + renameCustomCompDialog.sourceName + "] across " + renameCustomCompDialog.affectedDeckCount + " slide decks")
                                }
                            }

                            StudioSwitch {
                                checked: renameCustomCompDialog.updateExistingDecks
                                onToggled: renameCustomCompDialog.updateExistingDecks = checked
                            }
                        }
                    }
                }

                onAccepted: {
                    if (cleanedInput !== "" && cleanedInput !== sourceName) {
                        AppContext.renameCustomComponent(
                            sourceName,
                            renameCompNameField.text,
                            affectedDeckCount > 0 && updateExistingDecks)
                    }
                }

                onOpened: {
                    Qt.callLater(function() {
                        renameCompNameField.forceActiveFocus()
                        renameCompNameField.selectAll()
                    })
                }
            }
        }
    }

    // Reusable sleek studio switch component
    component StudioSwitch: Switch {
        id: sw
        padding: 0
        focusPolicy: Qt.NoFocus
        indicator: Rectangle {
            implicitWidth: 38
            implicitHeight: 20
            radius: 10
            color: sw.checked ? palette.highlight : "#3a3a44"
            border.color: sw.checked ? Qt.lighter(palette.highlight, 1.15) : "#4a4a56"
            border.width: 1
            Behavior on color { ColorAnimation { duration: 120 } }

            Rectangle {
                x: sw.checked ? parent.width - width - 2 : 2
                y: 2
                width: 16
                height: 16
                radius: 8
                color: "#ffffff"
                Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutQuad } }
            }
        }
    }

    // ── MAIN SETTINGS CONSOLE ────────────────────────────────────────────────
    Rectangle {
        anchors.fill: parent
        color: "#1a1a1e"

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ── TOP STUDIO HEADER BAR ────────────────────────────────────────
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: "#1e1e22"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 12

                    ColumnLayout {
                        spacing: 1
                        Label {
                            text: "Settings"
                            font.pixelSize: 16
                            font.bold: true
                            color: "#f0f0f5"
                        }
                        Label {
                            text: "Configure playback transitions, display engines, service templates, and lyrics appearance"
                            font.pixelSize: 11
                            color: "#7e808c"
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Subtle Auto-Save telemetry pill
                    Rectangle {
                        radius: 12
                        color: "#22252b"
                        border.color: "#323540"
                        border.width: 1
                        implicitHeight: 26
                        implicitWidth: saveRow.implicitWidth + 16

                        RowLayout {
                            id: saveRow
                            anchors.centerIn: parent
                            spacing: 6
                            Rectangle {
                                width: 7; height: 7; radius: 3.5
                                color: "#22c55e"
                            }
                            Label {
                                text: "Auto-saved"
                                font.pixelSize: 11
                                color: "#b4b6c2"
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#2c2c34"
                }
            }

            // ── LEFT SIDEBAR + RIGHT SETTINGS WORKSPACE ──────────────────────
            SplitView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: Qt.Horizontal

                handle: Rectangle {
                    implicitWidth: 1
                    color: SplitHandle.pressed || SplitHandle.hovered ? palette.highlight : "#2c2c34"
                }

                // ── LEFT CATEGORY RAIL ───────────────────────────────────────
                Rectangle {
                    SplitView.preferredWidth: 250
                    SplitView.minimumWidth: 200
                    SplitView.maximumWidth: 320
                    color: "#18181b"

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4

                        Label {
                            text: "GLOBAL"
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: "#747684"
                            Layout.leftMargin: 10
                            Layout.topMargin: 6
                            Layout.bottomMargin: 4
                        }

                        Repeater {
                            model: [
                                { idx: 0, label: "Playback & Performance", sub: "Transitions, GPU, latency",  icon: "sliders" },
                                { idx: 1, label: "Network & Cast",         sub: "Chromecast & LAN web port",  icon: "cast" }
                            ]
                            delegate: AbstractButton {
                                id: globalNavBtn
                                Layout.fillWidth: true
                                implicitHeight: 48
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                readonly property bool active: root.activeSection === modelData.idx
                                onClicked: root.activeSection = modelData.idx

                                background: Rectangle {
                                    radius: 6
                                    color: globalNavBtn.active
                                           ? "#25252d"
                                           : (globalNavBtn.hovered ? "#1f1f26" : "transparent")
                                    border.color: globalNavBtn.active ? "#383844" : "transparent"
                                    border.width: 1

                                    Rectangle {
                                        visible: globalNavBtn.active
                                        width: 3
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 1
                                        topLeftRadius: 5
                                        bottomLeftRadius: 5
                                        color: palette.highlight
                                    }
                                }

                                contentItem: Item {
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 10
                                        spacing: 10

                                        Image {
                                            source: "qrc:/fohmedia/icons/" + modelData.icon + ".svg"
                                            sourceSize: Qt.size(16, 16)
                                            width: 16; height: 16
                                            smooth: true
                                            opacity: globalNavBtn.active ? 1.0 : 0.6
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Label {
                                                text: modelData.label
                                                font.pixelSize: 12
                                                font.bold: globalNavBtn.active
                                                color: globalNavBtn.active ? "#ffffff" : "#c8cad6"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                text: modelData.sub
                                                font.pixelSize: 10
                                                color: "#7c7e8c"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            text: "SERVICES & LYRICS"
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: "#747684"
                            Layout.leftMargin: 10
                            Layout.topMargin: 14
                            Layout.bottomMargin: 4
                        }

                        Repeater {
                            model: [
                                { idx: 2, label: "Services & Leaders", sub: "Naming prefix & leader roster", icon: "service-new" },
                                { idx: 3, label: "Lyrics Editor",      sub: "Monospace font & preview",      icon: "text-clean" },
                                { idx: 4, label: "Component Colors",   sub: (root.componentColorDefs.length + AppContext.settingsManager.customComponentCount) + " song section badges", icon: "palette" }
                            ]
                            delegate: AbstractButton {
                                id: lyricsNavBtn
                                Layout.fillWidth: true
                                implicitHeight: 48
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                readonly property bool active: root.activeSection === modelData.idx
                                onClicked: root.activeSection = modelData.idx

                                background: Rectangle {
                                    radius: 6
                                    color: lyricsNavBtn.active
                                           ? "#25252d"
                                           : (lyricsNavBtn.hovered ? "#1f1f26" : "transparent")
                                    border.color: lyricsNavBtn.active ? "#383844" : "transparent"
                                    border.width: 1

                                    Rectangle {
                                        visible: lyricsNavBtn.active
                                        width: 3
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 1
                                        topLeftRadius: 5
                                        bottomLeftRadius: 5
                                        color: palette.highlight
                                    }
                                }

                                contentItem: Item {
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 10
                                        spacing: 10

                                        Image {
                                            source: "qrc:/fohmedia/icons/" + modelData.icon + ".svg"
                                            sourceSize: Qt.size(16, 16)
                                            width: 16; height: 16
                                            smooth: true
                                            opacity: lyricsNavBtn.active ? 1.0 : 0.6
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Label {
                                                text: modelData.label
                                                font.pixelSize: 12
                                                font.bold: lyricsNavBtn.active
                                                color: lyricsNavBtn.active ? "#ffffff" : "#c8cad6"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                text: modelData.sub
                                                font.pixelSize: 10
                                                color: "#7c7e8c"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }

                // ── RIGHT SETTINGS CONTENT STACK ─────────────────────────────
                ScrollView {
                    id: settingsScroll
                    SplitView.fillWidth: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: ScrollBar {
                        id: setVScroll
                        policy: ScrollBar.AsNeeded
                        width: 8
                        contentItem: Rectangle {
                            implicitWidth: 6
                            radius: 3
                            color: setVScroll.pressed ? palette.highlight : "#4c4c58"
                            opacity: setVScroll.active ? 0.85 : 0.35
                        }
                    }

                    Item {
                        width: settingsScroll.availableWidth
                        implicitHeight: (sectionLoader.item ? sectionLoader.item.implicitHeight : 0) + 48

                        Loader {
                            id: sectionLoader
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.topMargin: 22
                            anchors.leftMargin: 24
                            width: Math.max(360, Math.min(parent.width - 48, 860))
                            sourceComponent: {
                                switch (root.activeSection) {
                                case 0: return pagePlaybackComponent
                                case 1: return pageNetworkComponent
                                case 2: return pageServicesComponent
                                case 3: return pageLyricsEditorComponent
                                case 4: return pageComponentColorsComponent
                                default: return pagePlaybackComponent
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // LAZY-LOADED SETTINGS SECTION PAGES
    // =========================================================================

    // PAGE 0: PLAYBACK & PERFORMANCE
    Component {
        id: pagePlaybackComponent
        ColumnLayout {
            width: sectionLoader.width
            spacing: 16

                                // Card 1: Slide Transitions
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: transCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: transCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 14

                                        ColumnLayout {
                                            spacing: 2
                                            Label {
                                                text: "SLIDE TRANSITIONS"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                            }
                                            Label {
                                                text: "Default animation applied when advancing between slides on live displays"
                                                font.pixelSize: 11
                                                color: "#767886"
                                            }
                                        }

                                        // Visual Transition Type Chips
                                        Flow {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Repeater {
                                                model: ["Cut", "Dissolve", "Fade", "Slide Left", "Slide Right", "Slide Up", "Slide Down"]
                                                delegate: AbstractButton {
                                                    id: transChip
                                                    padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    implicitHeight: 30
                                                    implicitWidth: transLbl.implicitWidth + 22
                                                    readonly property bool active: AppContext.settingsManager.transitionType === modelData
                                                    onClicked: AppContext.settingsManager.selectTransitionType(modelData)

                                                    background: Rectangle {
                                                        radius: 5
                                                        color: transChip.active
                                                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                               : (transChip.hovered ? "#2c2c35" : "#18181d")
                                                        border.color: transChip.active ? palette.highlight : "#32323c"
                                                        border.width: 1
                                                        Behavior on color { ColorAnimation { duration: 100 } }
                                                    }
                                                    contentItem: Label {
                                                        id: transLbl
                                                        text: modelData
                                                        font.pixelSize: 12
                                                        font.bold: transChip.active
                                                        color: transChip.active ? "#ffffff" : "#b4b6c2"
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            height: 1
                                            color: "#2c2c35"
                                        }

                                        // Transition Duration row
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Label {
                                                    text: "Transition Duration"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: "#e2e4ec"
                                                    Layout.fillWidth: true
                                                }
                                                Rectangle {
                                                    radius: 4
                                                    color: "#18181d"
                                                    border.color: "#32323c"
                                                    border.width: 1
                                                    implicitHeight: 22
                                                    implicitWidth: durValLbl.implicitWidth + 14
                                                    Label {
                                                        id: durValLbl
                                                        anchors.centerIn: parent
                                                        text: AppContext.settingsManager.transitionDurationMs + " ms"
                                                        font.pixelSize: 11
                                                        font.family: AppContext.fixedFontFamily
                                                        color: "#f0f2f8"
                                                    }
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 10

                                                Slider {
                                                    id: transitionDurationSlider
                                                    Layout.fillWidth: true
                                                    focusPolicy: Qt.NoFocus
                                                    from: 0
                                                    to: 3000
                                                    stepSize: 100
                                                    onMoved: AppContext.settingsManager.transitionDurationMs = Math.round(value)
                                                }
                                                Binding {
                                                    target: transitionDurationSlider
                                                    property: "value"
                                                    value: AppContext.settingsManager.transitionDurationMs
                                                    when: !transitionDurationSlider.pressed
                                                }

                                                Repeater {
                                                    model: [0, 300, 500, 1000]
                                                    delegate: AbstractButton {
                                                        id: durPresetBtn
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus
                                                        implicitHeight: 24
                                                        implicitWidth: durPreLbl.implicitWidth + 12
                                                        readonly property bool active: AppContext.settingsManager.transitionDurationMs === modelData
                                                        onClicked: AppContext.settingsManager.transitionDurationMs = modelData
                                                        background: Rectangle {
                                                            radius: 4
                                                            color: durPresetBtn.active
                                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                                   : (durPresetBtn.hovered ? "#2c2c35" : "#18181d")
                                                            border.color: durPresetBtn.active ? palette.highlight : "#30303a"
                                                            border.width: 1
                                                        }
                                                        contentItem: Label {
                                                            id: durPreLbl
                                                            text: modelData + "ms"
                                                            font.pixelSize: 10
                                                            font.family: AppContext.fixedFontFamily
                                                            color: durPresetBtn.active ? "#ffffff" : "#9a9ca8"
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Card 2: Runtime & Hardware Behavior
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: perfCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: perfCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        Label {
                                            text: "RUNTIME & HARDWARE"
                                            font.pixelSize: 10
                                            font.bold: true
                                            font.letterSpacing: 0.9
                                            color: "#8a8c98"
                                        }

                                        // Row 1: Disable HW Video
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                RowLayout {
                                                    spacing: 7
                                                    Label {
                                                        text: "Disable Hardware Video Decoding"
                                                        font.pixelSize: 13
                                                        font.bold: true
                                                        color: "#eceef4"
                                                    }
                                                    Rectangle {
                                                        radius: 3
                                                        color: Qt.rgba(0.96, 0.62, 0.04, 0.16)
                                                        border.color: Qt.rgba(0.96, 0.62, 0.04, 0.5)
                                                        border.width: 1
                                                        implicitHeight: 16
                                                        implicitWidth: restartLbl.implicitWidth + 8
                                                        Label {
                                                            id: restartLbl
                                                            anchors.centerIn: parent
                                                            text: "RESTART"
                                                            font.pixelSize: 8
                                                            font.bold: true
                                                            font.letterSpacing: 0.5
                                                            color: "#fbbf24"
                                                        }
                                                    }
                                                }
                                                Label {
                                                    text: "Force software FFmpeg video decoding (recommended for virtual machines or incompatible GPU drivers)."
                                                    font.pixelSize: 11
                                                    color: "#7e808c"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            StudioSwitch {
                                                checked: AppContext.settingsManager.disableHwVideo
                                                onToggled: AppContext.settingsManager.disableHwVideo = checked
                                            }
                                        }

                                        Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                        // Row 2: Disable Splash Screen
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "Disable Splash Screen"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: "#eceef4"
                                                }
                                                Label {
                                                    text: "Skip the startup logo fade-out overlay when launching FOHMedia."
                                                    font.pixelSize: 11
                                                    color: "#7e808c"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            StudioSwitch {
                                                checked: AppContext.settingsManager.disableSplash
                                                onToggled: AppContext.settingsManager.disableSplash = checked
                                            }
                                        }

                                        Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                        // Row 3: Hide Pointer
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "Hide Mouse Pointer on Live Outputs"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: "#eceef4"
                                                }
                                                Label {
                                                    text: "Conceals the cursor automatically whenever it passes over live presentation windows."
                                                    font.pixelSize: 11
                                                    color: "#7e808c"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            StudioSwitch {
                                                checked: AppContext.settingsManager.hidePointer
                                                onToggled: AppContext.settingsManager.hidePointer = checked
                                            }
                                        }
                                    }
                                }

                                // Card 3: Practice / Latency Simulation
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: delayCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: delayCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 10

                                        ColumnLayout {
                                            spacing: 2
                                            Label {
                                                text: "PRACTICE & PIPELINE LATENCY SIMULATION"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                            }
                                            Label {
                                                text: "Simulates hardware video switcher or LED wall processing delay on the Audience display only."
                                                font.pixelSize: 11
                                                color: "#7e808c"
                                                wrapMode: Text.WordWrap
                                                Layout.fillWidth: true
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            Slider {
                                                id: practiceDelaySlider
                                                Layout.fillWidth: true
                                                focusPolicy: Qt.NoFocus
                                                from: 0
                                                to: 1000
                                                stepSize: 1
                                                onMoved: AppContext.settingsManager.practiceDelayMs = Math.round(value)
                                            }
                                            Binding {
                                                target: practiceDelaySlider
                                                property: "value"
                                                value: Math.min(1000, AppContext.settingsManager.practiceDelayMs)
                                                when: !practiceDelaySlider.pressed
                                            }

                                            SpinBox {
                                                id: practiceDelaySpin
                                                from: 0
                                                to: 5000
                                                stepSize: 10
                                                editable: true
                                                onValueModified: AppContext.settingsManager.practiceDelayMs = value
                                            }
                                            Binding {
                                                target: practiceDelaySpin
                                                property: "value"
                                                value: AppContext.settingsManager.practiceDelayMs
                                            }

                                            Label {
                                                text: "ms"
                                                font.pixelSize: 12
                                                color: "#8a8c98"
                                            }
                                        }
                                    }
                                }
                            }
    }

    // PAGE 1: NETWORK & CAST
    Component {
        id: pageNetworkComponent
        ColumnLayout {
            width: sectionLoader.width
            spacing: 16

                                // Card 1: Chromecast Receiver
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: castCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: castCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        RowLayout {
                                            spacing: 7
                                            Image {
                                                source: "qrc:/fohmedia/icons/cast.svg"
                                                sourceSize: Qt.size(14, 14)
                                                width: 14; height: 14
                                                opacity: 0.75
                                            }
                                            Label {
                                                text: "CHROMECAST RECEIVER"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 5

                                            Label {
                                                text: "Custom Receiver App ID"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#e2e4ec"
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                TextField {
                                                    id: chromecastAppIdField
                                                    Layout.fillWidth: true
                                                    font.family: AppContext.fixedFontFamily
                                                    placeholderText: "059248BC (FOHMedia default)"
                                                    text: AppContext.settingsManager.chromecastAppId
                                                    onEditingFinished: AppContext.settingsManager.chromecastAppId = text.trim()
                                                }

                                                FohIconButton {
                                                    iconName: "reset"
                                                    iconSize: 16
                                                    implicitWidth: 30
                                                    implicitHeight: 30
                                                    enabled: AppContext.settingsManager.chromecastAppId !== "059248BC"
                                                    tooltipText: "Reset to Default App ID (059248BC)"
                                                    onClicked: AppContext.settingsManager.chromecastAppId = "059248BC"
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: castNoteLbl.implicitHeight + 14
                                            radius: 5
                                            color: "#18181d"
                                            border.color: "#2c2c35"
                                            border.width: 1
                                            Label {
                                                id: castNoteLbl
                                                anchors.fill: parent
                                                anchors.margins: 7
                                                text: "Host the static chromecast-receiver/ folder over HTTPS (e.g. linuxfoh.org), register it in the Google Cast SDK Developer Console, and paste the resulting App ID above."
                                                font.pixelSize: 11
                                                color: "#8c8e9c"
                                                wrapMode: Text.WordWrap
                                            }
                                        }

                                        Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                        // Cast Image Resolution (720p .. 4K UHD)
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 10
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 2
                                                    Label {
                                                        text: "Cast Image Resolution"
                                                        font.pixelSize: 12
                                                        font.bold: true
                                                        color: "#e2e4ec"
                                                    }
                                                    Label {
                                                        text: "Maximum image dimension streamed over CastV2 (4K UHD preserves native 3840×2160 sharpness)."
                                                        font.pixelSize: 11
                                                        color: "#7e808c"
                                                        wrapMode: Text.WordWrap
                                                        Layout.fillWidth: true
                                                    }
                                                }
                                                Rectangle {
                                                    radius: 4
                                                    color: "#18181d"
                                                    border.color: "#32323c"
                                                    border.width: 1
                                                    implicitHeight: 22
                                                    implicitWidth: castResPillLbl.implicitWidth + 14
                                                    Label {
                                                        id: castResPillLbl
                                                        anchors.centerIn: parent
                                                        text: AppContext.settingsManager.chromecastMaxImageDim + " px"
                                                        font.pixelSize: 11
                                                        font.family: AppContext.fixedFontFamily
                                                        color: "#f0f2f8"
                                                    }
                                                }
                                            }

                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Repeater {
                                                    model: [
                                                        { dim: 1280, label: "720p (1280px)" },
                                                        { dim: 1920, label: "1080p (1920px)" },
                                                        { dim: 2560, label: "1440p (2560px)" },
                                                        { dim: 3840, label: "4K UHD (3840px)" }
                                                    ]
                                                    delegate: AbstractButton {
                                                        id: castResChip
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus
                                                        implicitHeight: 30
                                                        implicitWidth: castResLbl.implicitWidth + 20
                                                        readonly property bool active: AppContext.settingsManager.chromecastMaxImageDim === modelData.dim
                                                        onClicked: AppContext.settingsManager.chromecastMaxImageDim = modelData.dim

                                                        background: Rectangle {
                                                            radius: 5
                                                            color: castResChip.active
                                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                                   : (castResChip.hovered ? "#2c2c35" : "#18181d")
                                                            border.color: castResChip.active ? palette.highlight : "#32323c"
                                                            border.width: 1
                                                            Behavior on color { ColorAnimation { duration: 100 } }
                                                        }
                                                        contentItem: Label {
                                                            id: castResLbl
                                                            text: modelData.label
                                                            font.pixelSize: 12
                                                            font.bold: castResChip.active
                                                            color: castResChip.active ? "#ffffff" : "#b4b6c2"
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }
                                            }
                                        }

                                        Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                        // Cast Image Quality & Lossless PNG Mode
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 10
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 2
                                                    Label {
                                                        text: "Cast Image Quality"
                                                        font.pixelSize: 12
                                                        font.bold: true
                                                        color: "#e2e4ec"
                                                    }
                                                    Label {
                                                        text: "95%+ streams unscaled source JPEGs untouched (zero generation loss); Lossless PNG eliminates 4:2:0 chroma subsampling."
                                                        font.pixelSize: 11
                                                        color: "#7e808c"
                                                        wrapMode: Text.WordWrap
                                                        Layout.fillWidth: true
                                                    }
                                                }
                                                Rectangle {
                                                    radius: 4
                                                    color: "#18181d"
                                                    border.color: "#32323c"
                                                    border.width: 1
                                                    implicitHeight: 22
                                                    implicitWidth: castQualPillLbl.implicitWidth + 14
                                                    Label {
                                                        id: castQualPillLbl
                                                        anchors.centerIn: parent
                                                        text: AppContext.settingsManager.chromecastLosslessImages
                                                              ? "Lossless PNG"
                                                              : ("JPEG " + AppContext.settingsManager.chromecastImageQuality + "%")
                                                        font.pixelSize: 11
                                                        font.family: AppContext.fixedFontFamily
                                                        color: "#f0f2f8"
                                                    }
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Slider {
                                                    id: castImageQualitySlider
                                                    Layout.fillWidth: true
                                                    focusPolicy: Qt.NoFocus
                                                    enabled: !AppContext.settingsManager.chromecastLosslessImages
                                                    opacity: enabled ? 1.0 : 0.45
                                                    from: 50
                                                    to: 100
                                                    stepSize: 1
                                                    onMoved: AppContext.settingsManager.chromecastImageQuality = Math.round(value)
                                                }
                                                Binding {
                                                    target: castImageQualitySlider
                                                    property: "value"
                                                    value: AppContext.settingsManager.chromecastImageQuality
                                                    when: !castImageQualitySlider.pressed
                                                }

                                                Repeater {
                                                    model: [80, 90, 95, 100]
                                                    delegate: AbstractButton {
                                                        id: castQualPresetBtn
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus
                                                        implicitHeight: 24
                                                        implicitWidth: castQualPreLbl.implicitWidth + 12
                                                        readonly property bool active: !AppContext.settingsManager.chromecastLosslessImages &&
                                                                                       AppContext.settingsManager.chromecastImageQuality === modelData
                                                        onClicked: {
                                                            AppContext.settingsManager.chromecastLosslessImages = false
                                                            AppContext.settingsManager.chromecastImageQuality = modelData
                                                        }
                                                        background: Rectangle {
                                                            radius: 4
                                                            color: castQualPresetBtn.active
                                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                                   : (castQualPresetBtn.hovered ? "#2c2c35" : "#18181d")
                                                            border.color: castQualPresetBtn.active ? palette.highlight : "#30303a"
                                                            border.width: 1
                                                        }
                                                        contentItem: Label {
                                                            id: castQualPreLbl
                                                            text: modelData + "%"
                                                            font.pixelSize: 10
                                                            font.family: AppContext.fixedFontFamily
                                                            color: castQualPresetBtn.active ? "#ffffff" : "#9a9ca8"
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }

                                                AbstractButton {
                                                    id: castLosslessBtn
                                                    padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    implicitHeight: 24
                                                    implicitWidth: castLosslessLbl.implicitWidth + 14
                                                    readonly property bool active: AppContext.settingsManager.chromecastLosslessImages
                                                    onClicked: AppContext.settingsManager.chromecastLosslessImages = !AppContext.settingsManager.chromecastLosslessImages
                                                    background: Rectangle {
                                                        radius: 4
                                                        color: castLosslessBtn.active
                                                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                               : (castLosslessBtn.hovered ? "#2c2c35" : "#18181d")
                                                        border.color: castLosslessBtn.active ? palette.highlight : "#30303a"
                                                        border.width: 1
                                                    }
                                                    contentItem: Label {
                                                        id: castLosslessLbl
                                                        text: "Lossless PNG"
                                                        font.pixelSize: 10
                                                        font.bold: castLosslessBtn.active
                                                        color: castLosslessBtn.active ? "#ffffff" : "#9a9ca8"
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                }
                                            }
                                        }

                                        Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "Stop Chromecast App on Presentation End"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: "#eceef4"
                                                }
                                                Label {
                                                    text: "Automatically closes the Cast receiver app on connected TVs when stopping a show."
                                                    font.pixelSize: 11
                                                    color: "#7e808c"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            StudioSwitch {
                                                checked: AppContext.settingsManager.chromecastStopOnEnd
                                                onToggled: AppContext.settingsManager.chromecastStopOnEnd = checked
                                            }
                                        }
                                    }
                                }

                                // Card 2: Web / Tablet LAN Server
                                Rectangle {
                                    id: webServerCard
                                    Layout.fillWidth: true
                                    implicitHeight: webCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    readonly property bool serverListening: Boolean(AppContext.webStageServer && AppContext.webStageServer.isListening)

                                    ColumnLayout {
                                        id: webCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 7
                                            Image {
                                                source: "qrc:/fohmedia/icons/globe.svg"
                                                sourceSize: Qt.size(14, 14)
                                                width: 14; height: 14
                                                opacity: 0.75
                                            }
                                            Label {
                                                text: "WEB & TABLET DISPLAY SERVER"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                                Layout.fillWidth: true
                                            }
                                            Rectangle {
                                                radius: 10
                                                color: webServerCard.serverListening
                                                       ? Qt.rgba(0.13, 0.77, 0.37, 0.16)
                                                       : "#18181d"
                                                border.color: webServerCard.serverListening
                                                              ? Qt.rgba(0.13, 0.77, 0.37, 0.5)
                                                              : "#32323c"
                                                border.width: 1
                                                implicitHeight: 22
                                                implicitWidth: wsPillRow.implicitWidth + 14
                                                RowLayout {
                                                    id: wsPillRow
                                                    anchors.centerIn: parent
                                                    spacing: 5
                                                    Rectangle {
                                                        width: 7; height: 7; radius: 3.5
                                                        color: webServerCard.serverListening ? "#22c55e" : "#6b7280"
                                                    }
                                                    Label {
                                                        text: webServerCard.serverListening
                                                              ? ("Listening on " + AppContext.webStageServer.primaryLanIp + ":" + AppContext.webStageServer.port)
                                                              : "Standby"
                                                        font.pixelSize: 10
                                                        font.family: webServerCard.serverListening ? AppContext.fixedFontFamily : Qt.application.font.family
                                                        color: webServerCard.serverListening ? "#86efac" : "#9a9ca8"
                                                    }
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "HTTP / WebSocket Port"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: "#eceef4"
                                                }
                                                Label {
                                                    text: "Starts automatically when any display uses Web Display or enables LAN Web Mirror."
                                                    font.pixelSize: 11
                                                    color: "#7e808c"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                             SpinBox {
                                                 id: webDisplayPortSpin
                                                 from: 1024
                                                 to: 65535
                                                 editable: true
                                                 onValueModified: AppContext.settingsManager.webDisplayPort = value
                                             }
                                             Binding {
                                                 target: webDisplayPortSpin
                                                 property: "value"
                                                 value: AppContext.settingsManager.webDisplayPort
                                             }
                                         }
                                     }
                                 }

                                 // Card 3: Remote Control / Companion Server
                                 Rectangle {
                                     id: controlServerCard
                                     Layout.fillWidth: true
                                     implicitHeight: ctrlCol.implicitHeight + 28
                                     radius: 8
                                     color: "#222226"
                                     border.color: "#303038"
                                     border.width: 1

                                     readonly property bool serverListening: Boolean(AppContext.controlServer && AppContext.controlServer.isListening)
                                     readonly property int clientCount: AppContext.controlServer ? AppContext.controlServer.connectedClientCount : 0
                                     property bool showToken: false

                                     ColumnLayout {
                                         id: ctrlCol
                                         anchors.fill: parent
                                         anchors.margins: 14
                                         spacing: 12

                                         RowLayout {
                                             Layout.fillWidth: true
                                             spacing: 7
                                             Image {
                                                 source: "qrc:/fohmedia/icons/sliders.svg"
                                                 sourceSize: Qt.size(14, 14)
                                                 width: 14; height: 14
                                                 opacity: 0.75
                                             }
                                             Label {
                                                 text: "REMOTE CONTROL / COMPANION SERVER"
                                                 font.pixelSize: 10
                                                 font.bold: true
                                                 font.letterSpacing: 0.9
                                                 color: "#8a8c98"
                                                 Layout.fillWidth: true
                                             }
                                             Rectangle {
                                                 radius: 10
                                                 color: controlServerCard.serverListening
                                                        ? Qt.rgba(0.13, 0.77, 0.37, 0.16)
                                                        : "#18181d"
                                                 border.color: controlServerCard.serverListening
                                                               ? Qt.rgba(0.13, 0.77, 0.37, 0.5)
                                                               : "#32323c"
                                                 border.width: 1
                                                 implicitHeight: 22
                                                 implicitWidth: ctrlPillRow.implicitWidth + 14
                                                 RowLayout {
                                                     id: ctrlPillRow
                                                     anchors.centerIn: parent
                                                     spacing: 5
                                                     Rectangle {
                                                         width: 7; height: 7; radius: 3.5
                                                         color: controlServerCard.serverListening ? "#22c55e" : "#6b7280"
                                                     }
                                                     Label {
                                                         text: controlServerCard.serverListening
                                                               ? (AppContext.controlServer.bindAddress + ":" + AppContext.controlServer.port
                                                                  + " · " + controlServerCard.clientCount
                                                                  + (controlServerCard.clientCount === 1 ? " client" : " clients"))
                                                               : (AppContext.controlServer && AppContext.controlServer.lastError !== ""
                                                                  ? ("Error: " + AppContext.controlServer.lastError)
                                                                  : "Disabled")
                                                         font.pixelSize: 10
                                                         font.family: controlServerCard.serverListening ? AppContext.fixedFontFamily : Qt.application.font.family
                                                         color: controlServerCard.serverListening ? "#86efac" : "#9a9ca8"
                                                     }
                                                 }
                                             }
                                         }

                                         // Enable toggle
                                         RowLayout {
                                             Layout.fillWidth: true
                                             spacing: 14
                                             ColumnLayout {
                                                 Layout.fillWidth: true
                                                 spacing: 2
                                                 Label {
                                                     text: "Enable Control Server"
                                                     font.pixelSize: 13
                                                     font.bold: true
                                                     color: "#eceef4"
                                                 }
                                                 Label {
                                                     text: "Exposes WebSocket (/ws) and HTTP JSON (/api/v1) control for Bitfocus Companion and Stream Deck."
                                                     font.pixelSize: 11
                                                     color: "#7e808c"
                                                     wrapMode: Text.WordWrap
                                                     Layout.fillWidth: true
                                                 }
                                             }
                                             StudioSwitch {
                                                 checked: AppContext.settingsManager.controlServerEnabled
                                                 onToggled: AppContext.settingsManager.controlServerEnabled = checked
                                             }
                                         }

                                         Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                         // Port
                                         RowLayout {
                                             Layout.fillWidth: true
                                             spacing: 14
                                             ColumnLayout {
                                                 Layout.fillWidth: true
                                                 spacing: 2
                                                 Label {
                                                     text: "Control Server Port"
                                                     font.pixelSize: 13
                                                     font.bold: true
                                                     color: "#eceef4"
                                                 }
                                                 Label {
                                                     text: "Default port 8091 (separate from the Web Display server on port 8090)."
                                                     font.pixelSize: 11
                                                     color: "#7e808c"
                                                     wrapMode: Text.WordWrap
                                                     Layout.fillWidth: true
                                                 }
                                             }
                                             SpinBox {
                                                 id: controlServerPortSpin
                                                 from: 1024
                                                 to: 65535
                                                 editable: true
                                                 enabled: AppContext.settingsManager.controlServerEnabled
                                                 onValueModified: AppContext.settingsManager.controlServerPort = value
                                             }
                                             Binding {
                                                 target: controlServerPortSpin
                                                 property: "value"
                                                 value: AppContext.settingsManager.controlServerPort
                                             }
                                         }

                                         Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                         // LAN Access toggle
                                         RowLayout {
                                             Layout.fillWidth: true
                                             spacing: 14
                                             ColumnLayout {
                                                 Layout.fillWidth: true
                                                 spacing: 2
                                                 RowLayout {
                                                     spacing: 7
                                                     Label {
                                                         text: "Allow LAN Connections"
                                                         font.pixelSize: 13
                                                         font.bold: true
                                                         color: "#eceef4"
                                                     }
                                                     Rectangle {
                                                         visible: AppContext.settingsManager.controlServerLanAccess && AppContext.settingsManager.controlServerAuthToken === ""
                                                         radius: 3
                                                         color: Qt.rgba(0.96, 0.62, 0.04, 0.16)
                                                         border.color: Qt.rgba(0.96, 0.62, 0.04, 0.5)
                                                         border.width: 1
                                                         implicitHeight: 16
                                                         implicitWidth: noTokWarnLbl.implicitWidth + 8
                                                         Label {
                                                             id: noTokWarnLbl
                                                             anchors.centerIn: parent
                                                             text: "SET TOKEN RECOMMENDED"
                                                             font.pixelSize: 8
                                                             font.bold: true
                                                             color: "#fbbf24"
                                                         }
                                                     }
                                                 }
                                                 Label {
                                                     text: "When off, only local applications (127.0.0.1) can connect. Enable to allow Companion on another computer."
                                                     font.pixelSize: 11
                                                     color: "#7e808c"
                                                     wrapMode: Text.WordWrap
                                                     Layout.fillWidth: true
                                                 }
                                             }
                                             StudioSwitch {
                                                 enabled: AppContext.settingsManager.controlServerEnabled
                                                 checked: AppContext.settingsManager.controlServerLanAccess
                                                 onToggled: AppContext.settingsManager.controlServerLanAccess = checked
                                             }
                                         }

                                         Rectangle { Layout.fillWidth: true; height: 1; color: "#2c2c35" }

                                         // Optional Auth Token / PIN
                                         ColumnLayout {
                                             Layout.fillWidth: true
                                             spacing: 5
                                             Label {
                                                 text: "Optional Auth Token / PIN"
                                                 font.pixelSize: 12
                                                 font.bold: true
                                                 color: "#e2e4ec"
                                             }
                                             Label {
                                                 text: "Leave blank for open local access, or set a token/PIN that Companion must supply to connect and control FOHMedia."
                                                 font.pixelSize: 11
                                                 color: "#7e808c"
                                                 wrapMode: Text.WordWrap
                                                 Layout.fillWidth: true
                                             }
                                             RowLayout {
                                                 Layout.fillWidth: true
                                                 spacing: 6
                                                 TextField {
                                                     id: controlAuthTokenField
                                                     Layout.fillWidth: true
                                                     enabled: AppContext.settingsManager.controlServerEnabled
                                                     font.family: AppContext.fixedFontFamily
                                                     echoMode: controlServerCard.showToken ? TextInput.Normal : TextInput.Password
                                                     placeholderText: "None (optional)"
                                                     text: AppContext.settingsManager.controlServerAuthToken
                                                     onEditingFinished: AppContext.settingsManager.controlServerAuthToken = text.trim()
                                                 }
                                                 Button {
                                                     focusPolicy: Qt.NoFocus
                                                     text: controlServerCard.showToken ? "Hide" : "Show"
                                                     implicitHeight: 30
                                                     enabled: AppContext.settingsManager.controlServerEnabled
                                                     onClicked: controlServerCard.showToken = !controlServerCard.showToken
                                                 }
                                                 FohIconButton {
                                                     iconName: "refresh"
                                                     iconSize: 15
                                                     implicitWidth: 30
                                                     implicitHeight: 30
                                                     enabled: AppContext.settingsManager.controlServerEnabled
                                                     tooltipText: "Generate Random Auth Token"
                                                     onClicked: {
                                                         AppContext.settingsManager.generateControlServerToken()
                                                         controlServerCard.showToken = true
                                                     }
                                                 }
                                                 FohIconButton {
                                                     iconName: "copy"
                                                     iconSize: 15
                                                     implicitWidth: 30
                                                     implicitHeight: 30
                                                     enabled: AppContext.settingsManager.controlServerAuthToken !== ""
                                                     tooltipText: "Copy Auth Token"
                                                     onClicked: {
                                                         if (AppContext.controlServer) {
                                                             AppContext.controlServer.copyAuthTokenToClipboard()
                                                         }
                                                     }
                                                 }
                                             }
                                         }
                                     }
                                 }
                             }
    }

    // PAGE 2: SERVICES & LEADERS
    Component {
        id: pageServicesComponent
        ColumnLayout {
            width: sectionLoader.width
            spacing: 16

                                // Card 1: Arrangement Name Prefix Template
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: prefixCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: prefixCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 14

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "NAMING TEMPLATE"
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    font.letterSpacing: 0.9
                                                    color: "#8a8c98"
                                                }
                                                Label {
                                                    text: "Used to pre-fill names for new Services and cloned Arrangements"
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    color: "#767886"
                                                    wrapMode: Text.WordWrap
                                                    Layout.fillWidth: true
                                                }
                                            }

                                            StudioSwitch {
                                                id: prefixEnableSwitch
                                                checked: AppContext.settingsManager.arrangementPrefixEnabled
                                                onToggled: AppContext.settingsManager.arrangementPrefixEnabled = checked
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 12
                                            enabled: AppContext.settingsManager.arrangementPrefixEnabled
                                            opacity: enabled ? 1.0 : 0.45

                                            TextField {
                                                id: prefixField
                                                Layout.fillWidth: true
                                                font.family: AppContext.fixedFontFamily
                                                placeholderText: "e.g. <YYYY>-<MM>-<DD> <LEADER-NAME>"
                                                text: AppContext.settingsManager.arrangementPrefix
                                                onTextEdited: AppContext.settingsManager.arrangementPrefix = text
                                            }

                                            // Clickable token chips
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6

                                                Label {
                                                    text: "Insert tag:"
                                                    textFormat: Text.PlainText
                                                    font.pixelSize: 11
                                                    color: "#8a8c98"
                                                }

                                                Repeater {
                                                    model: ["<YYYY>", "<MM>", "<DD>", "<LEADER-NAME>"]
                                                    delegate: AbstractButton {
                                                        id: tagChip
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus
                                                        implicitHeight: 24
                                                        implicitWidth: tagChipLbl.implicitWidth + 14
                                                        onClicked: {
                                                            let pos = prefixField.cursorPosition
                                                            let cur = AppContext.settingsManager.arrangementPrefix || ""
                                                            let next = cur.slice(0, pos) + modelData + cur.slice(pos)
                                                            AppContext.settingsManager.arrangementPrefix = next
                                                            prefixField.text = next
                                                            prefixField.forceActiveFocus()
                                                            prefixField.cursorPosition = pos + modelData.length
                                                        }
                                                        background: Rectangle {
                                                            radius: 4
                                                            color: tagChip.hovered ? "#2e2e38" : "#18181d"
                                                            border.color: tagChip.hovered ? palette.highlight : "#343440"
                                                            border.width: 1
                                                        }
                                                        contentItem: Label {
                                                            id: tagChipLbl
                                                            text: modelData
                                                            textFormat: Text.PlainText
                                                            font.pixelSize: 11
                                                            font.family: AppContext.fixedFontFamily
                                                            color: "#d4d6e2"
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }

                                                Item { Layout.fillWidth: true }
                                            }

                                            // Live template preview
                                            Rectangle {
                                                Layout.fillWidth: true
                                                implicitHeight: 32
                                                radius: 5
                                                color: "#18181d"
                                                border.color: "#2c2c35"
                                                border.width: 1

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 10
                                                    anchors.rightMargin: 10
                                                    spacing: 8
                                                    Label {
                                                        text: "PREVIEW"
                                                        textFormat: Text.PlainText
                                                        font.pixelSize: 9
                                                        font.bold: true
                                                        font.letterSpacing: 0.7
                                                        color: palette.highlight
                                                    }
                                                    Label {
                                                        text: root.previewArrangementPrefix(AppContext.settingsManager.arrangementPrefix)
                                                        textFormat: Text.PlainText
                                                        font.pixelSize: 12
                                                        font.family: AppContext.fixedFontFamily
                                                        color: "#e2e4ec"
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Card 2: Service Leaders Roster
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: leadersCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: leadersCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Label {
                                                text: "SERVICE LEADERS"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                                Layout.fillWidth: true
                                            }
                                            Label {
                                                text: AppContext.settingsManager.leaderNames.length + " configured"
                                                font.pixelSize: 11
                                                color: "#808290"
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            TextField {
                                                id: newLeaderField
                                                placeholderText: "Add a worship or service leader name..."
                                                Layout.fillWidth: true
                                                onAccepted: addLeaderBtn.clicked()
                                            }
                                            Button {
                                                id: addLeaderBtn
                                                text: "+ Add Leader"
                                                highlighted: true
                                                implicitHeight: 32
                                                enabled: newLeaderField.text.trim() !== ""
                                                onClicked: {
                                                    if (newLeaderField.text.trim() !== "") {
                                                        AppContext.settingsManager.addLeaderName(newLeaderField.text.trim())
                                                        newLeaderField.text = ""
                                                    }
                                                }
                                            }
                                        }

                                        // Empty state
                                        Rectangle {
                                            Layout.fillWidth: true
                                            visible: AppContext.settingsManager.leaderNames.length === 0
                                            implicitHeight: 46
                                            radius: 6
                                            color: "#18181d"
                                            border.color: "#2b2b34"
                                            border.width: 1
                                            Label {
                                                anchors.centerIn: parent
                                                text: "No leaders added yet. Added names appear in the New Service dialog."
                                                font.pixelSize: 11
                                                font.italic: true
                                                color: "#767886"
                                            }
                                        }

                                        // Clean roster rows
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            visible: AppContext.settingsManager.leaderNames.length > 0
                                            spacing: 6

                                            Repeater {
                                                model: AppContext.settingsManager.leaderNames
                                                delegate: Rectangle {
                                                    Layout.fillWidth: true
                                                    implicitHeight: 38
                                                    radius: 6
                                                    color: "#1a1a1f"
                                                    border.color: "#2c2c35"
                                                    border.width: 1

                                                    RowLayout {
                                                        anchors.fill: parent
                                                        anchors.leftMargin: 12
                                                        anchors.rightMargin: 6
                                                        spacing: 8

                                                        Rectangle {
                                                            width: 24; height: 24; radius: 12
                                                            color: "#2a2a34"
                                                            border.color: "#3b3b48"
                                                            border.width: 1
                                                            Label {
                                                                anchors.centerIn: parent
                                                                text: modelData.length > 0 ? modelData.charAt(0).toUpperCase() : "?"
                                                                font.pixelSize: 11
                                                                font.bold: true
                                                                color: palette.highlight
                                                            }
                                                        }

                                                        Label {
                                                            text: modelData
                                                            font.pixelSize: 13
                                                            color: "#e6e8f0"
                                                            Layout.fillWidth: true
                                                            elide: Text.ElideRight
                                                        }

                                                        FohIconButton {
                                                            iconName: "trash"
                                                            iconSize: 14
                                                            implicitWidth: 28
                                                            implicitHeight: 28
                                                            destructive: true
                                                            tooltipText: "Remove " + modelData
                                                            onClicked: AppContext.settingsManager.removeLeaderName(modelData)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
    }

    // PAGE 3: LYRICS EDITOR
    Component {
        id: pageLyricsEditorComponent
        ColumnLayout {
            width: sectionLoader.width
            spacing: 16

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: editorCardCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: editorCardCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 14

                                        RowLayout {
                                            Layout.fillWidth: true
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "LYRICS EDITOR TYPOGRAPHY"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    font.letterSpacing: 0.9
                                                    color: "#8a8c98"
                                                }
                                                Label {
                                                    text: "Customize the monospace font family and size used in the Slide Decks lyrics editor"
                                                    font.pixelSize: 11
                                                    color: "#767886"
                                                }
                                            }

                                            FohIconButton {
                                                iconName: "reset"
                                                iconSize: 16
                                                implicitWidth: 30
                                                implicitHeight: 30
                                                enabled: AppContext.settingsManager.lyricsEditorFontFamily !== "" || AppContext.settingsManager.lyricsEditorFontSize !== 0
                                                tooltipText: "Reset Font to Defaults"
                                                onClicked: {
                                                    AppContext.settingsManager.lyricsEditorFontFamily = ""
                                                    AppContext.settingsManager.lyricsEditorFontSize = 0
                                                }
                                            }
                                        }

                                        GridLayout {
                                            columns: 2
                                            rowSpacing: 12
                                            columnSpacing: 16
                                            Layout.fillWidth: true

                                            Label {
                                                text: "Monospace Font"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#dcdee8"
                                            }

                                            ComboBox {
                                                id: lyricsFontCombo
                                                Layout.fillWidth: true
                                                property var fontOptions: ["System Default (" + AppContext.fixedFontFamily + ")"].concat(AppContext.monospaceFontFamilies)
                                                model: fontOptions
                                                font.family: root.effectiveLyricsFontFamily
                                                onActivated: function(idx) {
                                                    AppContext.settingsManager.lyricsEditorFontFamily = (idx === 0) ? "" : fontOptions[idx]
                                                }
                                                delegate: ItemDelegate {
                                                    width: lyricsFontCombo.width
                                                    text: modelData
                                                    font.family: index === 0 ? AppContext.fixedFontFamily : modelData
                                                    highlighted: lyricsFontCombo.highlightedIndex === index
                                                }
                                            }
                                            Binding {
                                                target: lyricsFontCombo
                                                property: "currentIndex"
                                                value: {
                                                    let saved = AppContext.settingsManager.lyricsEditorFontFamily
                                                    if (!saved || saved === "") return 0
                                                    let idx = lyricsFontCombo.fontOptions.indexOf(saved)
                                                    return idx >= 0 ? idx : 0
                                                }
                                            }

                                            Label {
                                                text: "Font Size"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#dcdee8"
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                SpinBox {
                                                    id: lyricsFontSizeSpin
                                                    from: 10
                                                    to: 32
                                                    editable: true
                                                    onValueModified: AppContext.settingsManager.lyricsEditorFontSize = value
                                                }
                                                Binding {
                                                    target: lyricsFontSizeSpin
                                                    property: "value"
                                                    value: root.effectiveLyricsFontSize
                                                }

                                                Label {
                                                    text: "px"
                                                    font.pixelSize: 12
                                                    color: "#8a8c98"
                                                }

                                                Item { Layout.fillWidth: true }

                                                Repeater {
                                                    model: [12, 14, 16, 18]
                                                    delegate: AbstractButton {
                                                        id: fsChip
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus
                                                        implicitHeight: 24
                                                        implicitWidth: 34
                                                        readonly property bool active: root.effectiveLyricsFontSize === modelData
                                                        onClicked: AppContext.settingsManager.lyricsEditorFontSize = modelData
                                                        background: Rectangle {
                                                            radius: 4
                                                            color: fsChip.active
                                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                                   : (fsChip.hovered ? "#2c2c35" : "#18181d")
                                                            border.color: fsChip.active ? palette.highlight : "#30303a"
                                                            border.width: 1
                                                        }
                                                        contentItem: Label {
                                                            text: modelData + "px"
                                                            font.pixelSize: 10
                                                            font.family: AppContext.fixedFontFamily
                                                            color: fsChip.active ? "#ffffff" : "#9a9ca8"
                                                            horizontalAlignment: Text.AlignHCenter
                                                            verticalAlignment: Text.AlignVCenter
                                                        }
                                                    }
                                                }
                                            }
                                        }

                                        // Live Syntax-Highlighted Editor Preview
                                        Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: editorPrevOuter.implicitHeight + 2
                                            radius: 6
                                            color: "#14151a"
                                            border.color: "#2c2e38"
                                            border.width: 1

                                            ColumnLayout {
                                                id: editorPrevOuter
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                spacing: 0

                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: 26
                                                    topLeftRadius: 5
                                                    topRightRadius: 5
                                                    color: "#1b1c22"
                                                    RowLayout {
                                                        anchors.fill: parent
                                                        anchors.leftMargin: 10
                                                        anchors.rightMargin: 10
                                                        Label {
                                                            text: "LIVE EDITOR PREVIEW"
                                                            font.pixelSize: 9
                                                            font.bold: true
                                                            font.letterSpacing: 0.7
                                                            color: "#7e808c"
                                                            Layout.fillWidth: true
                                                        }
                                                        Label {
                                                            text: root.effectiveLyricsFontFamily + " · " + root.effectiveLyricsFontSize + "px"
                                                            font.pixelSize: 10
                                                            font.family: AppContext.fixedFontFamily
                                                            color: "#8a8c98"
                                                        }
                                                    }
                                                }

                                                Rectangle { Layout.fillWidth: true; height: 1; color: "#262830" }

                                                Column {
                                                    Layout.fillWidth: true
                                                    Layout.margins: 12
                                                    spacing: 3

                                                    Text {
                                                        text: "<span style=\"background-color: rgba(84,178,245,0.14); font-weight: bold;\"><span style=\"color: rgba(84,178,245,0.72);\">[</span><span style=\"color: #54B2F5;\">Verse 1</span><span style=\"color: rgba(84,178,245,0.72);\">]</span></span>"
                                                        textFormat: Text.RichText
                                                        font.family: root.effectiveLyricsFontFamily
                                                        font.pixelSize: root.effectiveLyricsFontSize
                                                    }
                                                    Text {
                                                        text: "<span style=\"color: #EAECEF;\">Amazing grace</span><span style=\"color: #D19A66;\">,</span><span style=\"color: #EAECEF;\"> how sweet the sound</span>"
                                                        textFormat: Text.RichText
                                                        font.family: root.effectiveLyricsFontFamily
                                                        font.pixelSize: root.effectiveLyricsFontSize
                                                    }
                                                    Text {
                                                        text: "<span style=\"color: #EAECEF;\">That saved a wretch like me </span><span style=\"color: #8BB8E8; font-style: italic;\">(Oh yeah)</span>"
                                                        textFormat: Text.RichText
                                                        font.family: root.effectiveLyricsFontFamily
                                                        font.pixelSize: root.effectiveLyricsFontSize
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
    }

    // PAGE 4: COMPONENT COLORS
    Component {
        id: pageComponentColorsComponent
        ColumnLayout {
            id: compColorsPageRoot
            width: sectionLoader.width
            spacing: 16

            // Structural model only: depends solely on customComponentNames so editing any color updates in-place in O(1)
            readonly property var paletteItems: {
                let items = []
                for (let i = 0; i < root.componentColorDefs.length; ++i) {
                    let d = root.componentColorDefs[i]
                    items.push({
                        label: d.label,
                        prop: d.prop,
                        isCustom: false
                    })
                }
                let customNames = AppContext.settingsManager.customComponentNames
                for (let j = 0; j < customNames.length; ++j) {
                    items.push({
                        label: customNames[j],
                        prop: "",
                        isCustom: true
                    })
                }
                return items
            }

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: colorsCardCol.implicitHeight + 28
                                    radius: 8
                                    color: "#222226"
                                    border.color: "#303038"
                                    border.width: 1

                                    ColumnLayout {
                                        id: colorsCardCol
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 14

                                        RowLayout {
                                            Layout.fillWidth: true
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Label {
                                                    text: "SONG COMPONENT PALETTE"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    font.letterSpacing: 0.9
                                                    color: "#8a8c98"
                                                }
                                                Label {
                                                    text: "Click any component swatch to customize its badge color across Services and Slide Decks"
                                                    font.pixelSize: 11
                                                    color: "#767886"
                                                }
                                            }

                                            FohIconButton {
                                                iconName: "reset"
                                                iconSize: 16
                                                implicitWidth: 30
                                                implicitHeight: 30
                                                tooltipText: "Reset Built-in Component Colors to Defaults"
                                                onClicked: root.resetComponentColors()
                                            }
                                        }

                                        GridLayout {
                                            Layout.fillWidth: true
                                            columns: sectionLoader.width >= 640 ? 3 : 2
                                            columnSpacing: 10
                                            rowSpacing: 10

                                            Repeater {
                                                model: compColorsPageRoot.paletteItems

                                                delegate: Rectangle {
                                                    id: colorCard
                                                    Layout.fillWidth: true
                                                    implicitHeight: 54
                                                    radius: 6
                                                    readonly property color swatchColor: {
                                                        let _ = root.colorRev
                                                        return modelData.isCustom
                                                               ? AppContext.settingsManager.customComponentColor(modelData.label)
                                                               : AppContext.settingsManager[modelData.prop]
                                                    }
                                                    readonly property bool cardHovered: cardMouseArea.containsMouse &&
                                                                                        !(customActionsLoader.item && customActionsLoader.item.anyButtonHovered)

                                                    color: colorCard.cardHovered ? "#2a2a33" : "#1a1a1f"
                                                    border.color: colorCard.cardHovered ? palette.highlight : "#2d2d36"
                                                    border.width: 1
                                                    Behavior on border.color { ColorAnimation { duration: 100 } }

                                                    MouseArea {
                                                        id: cardMouseArea
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: {
                                                            if (modelData.isCustom) {
                                                                root.openColorDialog("", modelData.label, colorCard.swatchColor, "custom")
                                                            } else {
                                                                root.openColorDialog(modelData.prop, modelData.label, colorCard.swatchColor, "builtin")
                                                            }
                                                        }
                                                    }

                                                    RowLayout {
                                                        anchors.fill: parent
                                                        anchors.leftMargin: 10
                                                        anchors.rightMargin: modelData.isCustom ? 6 : 10
                                                        spacing: 10

                                                        // Live Component Pill Swatch Preview
                                                        Rectangle {
                                                            width: 34
                                                            height: 34
                                                            radius: 6
                                                            color: colorCard.swatchColor
                                                            border.color: "#44ffffff"
                                                            border.width: 1

                                                            Label {
                                                                anchors.centerIn: parent
                                                                text: modelData.label.substring(0, 2).toUpperCase()
                                                                font.pixelSize: 11
                                                                font.bold: true
                                                                color: colorCard.swatchColor.hslLightness > 0.5 ? "#121216" : "#ffffff"
                                                            }
                                                        }

                                                        ColumnLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 2
                                                            Label {
                                                                text: modelData.label
                                                                font.pixelSize: 12
                                                                font.bold: true
                                                                color: "#eceef4"
                                                                elide: Text.ElideRight
                                                                Layout.fillWidth: true
                                                            }
                                                            Label {
                                                                text: colorCard.swatchColor.toString().toUpperCase()
                                                                font.pixelSize: 10
                                                                font.family: AppContext.fixedFontFamily
                                                                color: "#808290"
                                                            }
                                                        }

                                                        Loader {
                                                            id: customActionsLoader
                                                            active: modelData.isCustom
                                                            visible: active
                                                            z: 2
                                                            sourceComponent: RowLayout {
                                                                spacing: 2
                                                                readonly property bool anyButtonHovered: renameCustomCompBtn.hovered || deleteCustomCompBtn.hovered

                                                                FohIconButton {
                                                                    id: renameCustomCompBtn
                                                                    iconName: "square-pen"
                                                                    iconSize: 13
                                                                    implicitWidth: 26
                                                                    implicitHeight: 26
                                                                    tooltipText: "Rename " + modelData.label
                                                                    onClicked: root.openRenameCustomComponentDialog(modelData.label, colorCard.swatchColor)
                                                                }

                                                                FohIconButton {
                                                                    id: deleteCustomCompBtn
                                                                    iconName: "trash"
                                                                    iconSize: 13
                                                                    implicitWidth: 26
                                                                    implicitHeight: 26
                                                                    destructive: true
                                                                    tooltipText: "Delete " + modelData.label
                                                                    onClicked: AppContext.settingsManager.removeCustomComponentType(modelData.label)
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
                                            color: "#2d2d36"
                                        }

                                        ColumnLayout {
                                            id: addCustomCompCol
                                            Layout.fillWidth: true
                                            spacing: 8

                                            readonly property string validationError: {
                                                let _ = AppContext.settingsManager.customComponentCount
                                                let raw = newCustomCompField.text
                                                if (raw.trim() === "") return ""
                                                return AppContext.settingsManager.validateCustomComponentName(raw)
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Label {
                                                    text: "ADD CUSTOM COMPONENT"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    font.letterSpacing: 0.9
                                                    color: "#8a8c98"
                                                    Layout.fillWidth: true
                                                }
                                                Label {
                                                    text: addCustomCompCol.validationError !== ""
                                                          ? addCustomCompCol.validationError
                                                          : (AppContext.settingsManager.customComponentCount > 0
                                                             ? (AppContext.settingsManager.customComponentCount + " custom configured")
                                                             : "Available in Services & Slide Decks")
                                                    font.pixelSize: 11
                                                    color: addCustomCompCol.validationError !== "" ? "#f59e0b" : "#808290"
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                AbstractButton {
                                                    id: draftSwatchBtn
                                                    padding: 0
                                                    focusPolicy: Qt.NoFocus
                                                    implicitWidth: 36
                                                    implicitHeight: 36
                                                    onClicked: {
                                                        let draftLabel = newCustomCompField.text.trim() !== ""
                                                                         ? newCustomCompField.text.trim()
                                                                         : "Custom"
                                                        root.openColorDialog("", draftLabel, root.draftCustomComponentColor, "draft")
                                                    }

                                                    background: Rectangle {
                                                        radius: 6
                                                        color: root.draftCustomComponentColor
                                                        border.color: draftSwatchBtn.hovered ? palette.highlight : "#55ffffff"
                                                        border.width: draftSwatchBtn.hovered ? 2 : 1
                                                    }

                                                    contentItem: Label {
                                                        readonly property string cleanedDraft: newCustomCompField.text.replace(/^\[|\]$/g, "").trim()
                                                        text: cleanedDraft.length > 0
                                                              ? cleanedDraft.substring(0, 2).toUpperCase()
                                                              : "+"
                                                        font.pixelSize: cleanedDraft.length > 0 ? 11 : 15
                                                        font.bold: true
                                                        color: root.draftCustomComponentColor.hslLightness > 0.5 ? "#121216" : "#ffffff"
                                                        horizontalAlignment: Text.AlignHCenter
                                                        verticalAlignment: Text.AlignVCenter
                                                    }

                                                    FohToolTip {
                                                        visible: draftSwatchBtn.hovered
                                                        text: "Choose badge color (" + root.draftCustomComponentColor.toString().toUpperCase() + ")"
                                                    }
                                                }

                                                FohTextField {
                                                    id: newCustomCompField
                                                    Layout.fillWidth: true
                                                    clearable: true
                                                    placeholderText: "Add a custom component type (e.g. Solo, Spontaneous, Reading)..."
                                                    onAccepted: {
                                                        if (addCustomCompBtn.enabled) {
                                                            addCustomCompBtn.clicked()
                                                        }
                                                    }
                                                }

                                                Button {
                                                    id: addCustomCompBtn
                                                    text: "+ Add Component"
                                                    highlighted: true
                                                    implicitHeight: 36
                                                    enabled: newCustomCompField.text.trim() !== "" && addCustomCompCol.validationError === ""
                                                    onClicked: {
                                                        if (AppContext.settingsManager.addCustomComponentType(newCustomCompField.text, root.draftCustomComponentColor)) {
                                                            newCustomCompField.text = ""
                                                            root.draftCustomComponentColor = root.nextSuggestedCustomColor()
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

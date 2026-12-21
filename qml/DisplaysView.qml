import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import fohmedia

Item {
    id: root
    width: StackView.view ? StackView.view.width : (parent ? parent.width : 0)
    height: StackView.view ? StackView.view.height : (parent ? parent.height : 0)

    property int selectedIndex: 0
    property int screenModelRev: 0
    property bool _completedInit: false
    property var hardwareDisplaysCache: []

    readonly property var selectedScreen: {
        let _ = root.screenModelRev
        if (!AppContext.screenModel || root.selectedIndex < 0 || root.selectedIndex >= screenListView.count) {
            return null
        }
        return AppContext.screenModel.screenAt(root.selectedIndex)
    }

    Connections {
        target: AppContext.screenModel
        function onScreensChanged() {
            root.screenModelRev++
            if (root.selectedIndex >= screenListView.count && screenListView.count > 0) {
                root.selectedIndex = screenListView.count - 1
            }
        }
    }

    onSelectedIndexChanged: {
        inspectorScroll.urlCopied = false
        if (inspectorScroll.contentItem) {
            inspectorScroll.contentItem.contentY = 0
        }
    }

    readonly property bool hasOpenDialog:
        newScreenDialog.visible ||
        deleteScreenDialog.visible ||
        manualChromecastDialog.visible

    readonly property bool isPresenting: Boolean(AppContext.displayEngine && AppContext.displayEngine.isRunning)
    readonly property int webRev: AppContext.webStageServer ? AppContext.webStageServer.clientRevision : 0
    readonly property int castRev: AppContext.chromecastManager ? AppContext.chromecastManager.statusRevision : 0

    function refreshHardwareDisplays() {
        if (AppContext.screenModel) {
            hardwareDisplaysCache = AppContext.screenModel.getHardwareDisplays()
        }
    }

    function physicalDisplayOptions() {
        let list = ["Unassigned (Windowed)"]
        if (hardwareDisplaysCache && hardwareDisplaysCache.length > 4) {
            for (let i = 4; i < hardwareDisplaysCache.length; i++) {
                list.push(hardwareDisplaysCache[i])
            }
        }
        return list
    }

    function outputTypeIcon(hwIndex) {
        if (hwIndex === -3) return "virtual-display"
        if (hwIndex === -4) return "cast"
        if (hwIndex === -5) return "globe"
        return "monitor"
    }

    function outputTypeShortName(hwIndex) {
        if (hwIndex === -3) return "Virtual (OBS)"
        if (hwIndex === -4) return "Chromecast"
        if (hwIndex === -5) return "Web / Tablet"
        if (hwIndex >= 0) {
            let idx = hwIndex + 4
            if (hardwareDisplaysCache && idx < hardwareDisplaysCache.length) {
                return hardwareDisplaysCache[idx].split(" (")[0]
            }
            return "Display " + (hwIndex + 1)
        }
        return "Windowed"
    }

    function formatAspectRatio(w, h) {
        if (!w || !h || w <= 0 || h <= 0) return "—"
        let a = Math.round(w)
        let b = Math.round(h)
        while (b !== 0) {
            let t = b
            b = a % b
            a = t
        }
        let rw = Math.round(w / a)
        let rh = Math.round(h / a)
        if (rw <= 32 && rh <= 32) {
            return rw + ":" + rh
        }
        return (w / h).toFixed(2) + ":1"
    }

    function statusColor(disabled, presentationDisabled) {
        if (disabled) return "#52525b"
        if (presentationDisabled) return "#f59e0b"
        return "#22c55e"
    }

    function statusLabel(disabled, presentationDisabled) {
        if (disabled) return "DISABLED"
        if (presentationDisabled) return "MONITOR ONLY"
        return root.isPresenting ? "ON AIR" : "LIVE READY"
    }

    Component.onCompleted: {
        refreshHardwareDisplays()
        _completedInit = true
        if (visible && AppContext.chromecastManager) {
            AppContext.chromecastManager.startDiscovery()
        }
    }

    Component.onDestruction: {
        if (AppContext.chromecastManager) {
            AppContext.chromecastManager.stopDiscovery()
        }
    }

    onVisibleChanged: {
        if (!_completedInit) return
        if (visible) {
            refreshHardwareDisplays()
            if (AppContext.chromecastManager) {
                AppContext.chromecastManager.startDiscovery()
            }
        } else if (AppContext.chromecastManager) {
            AppContext.chromecastManager.stopDiscovery()
        }
    }

    // ── DIALOGS ──────────────────────────────────────────────────────────────
    FohDialog {
        id: newScreenDialog
        title: "Add Display"
        subtitle: "Create a new logical display output channel"
        iconName: "display-plus"
        acceptText: "Add Display"
        rejectText: "Cancel"
        acceptEnabled: newScreenField.text.trim() !== ""
        width: 420

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "DISPLAY NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: newScreenField
                Layout.fillWidth: true
                placeholderText: "e.g. Lobby TV, Livestream, Stage Left"
                onAccepted: if (newScreenDialog.acceptEnabled) newScreenDialog.accept()
            }
        }

        onAccepted: {
            if (newScreenField.text.trim() !== "") {
                AppContext.screenModel.addScreen(newScreenField.text.trim())
                newScreenField.text = ""
                Qt.callLater(function() {
                    root.selectedIndex = Math.max(0, screenListView.count - 1)
                })
            }
        }
        onOpened: {
            newScreenField.text = ""
            Qt.callLater(function() {
                newScreenField.forceActiveFocus()
            })
        }
    }

    FohDialog {
        id: deleteScreenDialog
        title: "Remove Display"
        subtitle: "Layout mappings referencing this display will stop outputting"
        iconName: "trash"
        destructive: true
        acceptText: "Remove Display"
        rejectText: "Cancel"
        width: 430
        property int screenIndex: -1
        property string screenName: ""

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: "Are you sure you want to remove this display channel?"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: "#d8dae4"
                lineHeight: 1.4
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: delScreenNameLbl.implicitHeight + 16
                radius: 6
                color: "#15151a"
                border.width: 1
                border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                Label {
                    id: delScreenNameLbl
                    anchors.fill: parent
                    anchors.margins: 8
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: deleteScreenDialog.screenName
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.bold: true
                    color: "#f2f3f8"
                    elide: Text.ElideRight
                }
            }
        }

        onAccepted: {
            if (deleteScreenDialog.screenIndex !== -1) {
                let removedIdx = deleteScreenDialog.screenIndex
                AppContext.screenModel.removeScreen(removedIdx)
                if (root.selectedIndex >= screenListView.count) {
                    root.selectedIndex = Math.max(0, screenListView.count - 1)
                }
            }
        }
    }

    FohDialog {
        id: manualChromecastDialog
        title: "Add Chromecast by IP"
        subtitle: "Connect directly across subnets or VLANs without mDNS"
        iconName: "cast"
        acceptText: "Add Target"
        rejectText: "Cancel"
        acceptEnabled: manualHostField.text.trim() !== ""
        width: 450
        property int screenIndex: -1

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: "IP ADDRESS / HOST"
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: "#8e909e"
                    }

                    FohTextField {
                        id: manualHostField
                        Layout.fillWidth: true
                        placeholderText: "e.g. 192.168.1.45"
                        onAccepted: if (manualChromecastDialog.acceptEnabled) manualChromecastDialog.accept()
                    }
                }

                ColumnLayout {
                    Layout.preferredWidth: 112
                    spacing: 6

                    Label {
                        text: "PORT"
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: "#8e909e"
                    }

                    SpinBox {
                        id: manualPortSpin
                        Layout.fillWidth: true
                        implicitHeight: 36
                        from: 1
                        to: 65535
                        value: 8009
                        editable: true
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: "FRIENDLY LABEL (OPTIONAL)"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: "#8e909e"
                }

                FohTextField {
                    id: manualNameField
                    Layout.fillWidth: true
                    placeholderText: "e.g. Stage Left TV"
                    onAccepted: if (manualChromecastDialog.acceptEnabled) manualChromecastDialog.accept()
                }
            }
        }

        onOpened: {
            manualHostField.text = ""
            manualPortSpin.value = 8009
            manualNameField.text = ""
            Qt.callLater(function() {
                manualHostField.forceActiveFocus()
            })
        }

        onAccepted: {
            if (manualChromecastDialog.screenIndex !== -1 && manualHostField.text.trim() !== "") {
                AppContext.screenModel.addChromecastTarget(
                    manualChromecastDialog.screenIndex,
                    "",
                    manualNameField.text.trim(),
                    manualHostField.text.trim(),
                    manualPortSpin.value,
                    true
                )
            }
        }
    }

    // ── MAIN PRODUCTION CONSOLE LAYOUT ───────────────────────────────────────
    Rectangle {
        anchors.fill: parent
        color: "#1a1a1e"

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ── TOP TELEMETRY & ACTION BAR ───────────────────────────────────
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
                        RowLayout {
                            spacing: 8
                            Label {
                                text: "Displays"
                                font.pixelSize: 16
                                font.bold: true
                                color: "#f0f0f5"
                            }
                            Rectangle {
                                radius: 10
                                color: "#282830"
                                border.color: "#383842"
                                border.width: 1
                                implicitHeight: 20
                                implicitWidth: countLbl.implicitWidth + 14
                                Label {
                                    id: countLbl
                                    anchors.centerIn: parent
                                    text: screenListView.count + (screenListView.count === 1 ? " Output" : " Outputs")
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: "#b4b6c2"
                                }
                            }
                        }
                        Label {
                            text: "Configure physical monitors, virtual OBS sinks, Chromecast receivers, and LAN web displays"
                            font.pixelSize: 11
                            color: "#7e808c"
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Live Show Tally Pill
                    Rectangle {
                        visible: root.isPresenting
                        radius: 12
                        color: Qt.rgba(0.13, 0.77, 0.37, 0.16)
                        border.color: Qt.rgba(0.13, 0.77, 0.37, 0.55)
                        border.width: 1
                        implicitHeight: 26
                        implicitWidth: liveRow.implicitWidth + 16

                        RowLayout {
                            id: liveRow
                            anchors.centerIn: parent
                            spacing: 6
                            Rectangle {
                                width: 8
                                height: 8
                                radius: 4
                                color: "#22c55e"
                            }
                            Label {
                                text: "PRESENTING LIVE"
                                font.pixelSize: 11
                                font.bold: true
                                font.letterSpacing: 0.6
                                color: "#86efac"
                            }
                        }
                    }

                    // Web Stage Server Telemetry Pill
                    Rectangle {
                        readonly property bool online: Boolean(AppContext.webStageServer && AppContext.webStageServer.isListening)
                        readonly property string lanIp: AppContext.webStageServer ? AppContext.webStageServer.primaryLanIp : ""
                        readonly property int port: AppContext.webStageServer ? AppContext.webStageServer.port : 8090
                        radius: 12
                        color: online ? "#22252b" : Qt.rgba(0.97, 0.44, 0.44, 0.12)
                        border.color: online ? "#343742" : Qt.rgba(0.97, 0.44, 0.44, 0.4)
                        border.width: 1
                        implicitHeight: 26
                        implicitWidth: webStatRow.implicitWidth + 16

                        RowLayout {
                            id: webStatRow
                            anchors.centerIn: parent
                            spacing: 6

                            Rectangle {
                                width: 7
                                height: 7
                                radius: 3.5
                                color: parent.parent.online ? "#22c55e" : "#f87171"
                            }
                            Label {
                                text: parent.parent.online
                                      ? ("LAN Web " + (parent.parent.lanIp ? (parent.parent.lanIp + ":" + parent.parent.port) : (":" + parent.parent.port)))
                                      : "Web Server Offline"
                                font.pixelSize: 11
                                font.family: parent.parent.online ? AppContext.fixedFontFamily : Qt.application.font.family
                                color: parent.parent.online ? "#b8bac6" : "#fca5a5"
                            }
                        }
                    }

                    // Refresh Hardware Displays button
                    FohIconButton {
                        iconName: "refresh"
                        iconSize: 16
                        implicitWidth: 32
                        implicitHeight: 32
                        tooltipText: "Refresh Hardware Displays & Network Discovery"
                        onClicked: {
                            root.refreshHardwareDisplays()
                            if (AppContext.chromecastManager) {
                                AppContext.chromecastManager.refreshDiscovery()
                            }
                        }
                    }

                    // Primary Add Display Button (Icon + Label pill)
                    AbstractButton {
                        id: addDisplayHeaderBtn
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        implicitHeight: 32
                        implicitWidth: addDispRow.implicitWidth + 20
                        onClicked: newScreenDialog.open()

                        background: Rectangle {
                            radius: 6
                            color: addDisplayHeaderBtn.down
                                   ? Qt.darker(palette.highlight, 1.15)
                                   : (addDisplayHeaderBtn.hovered ? Qt.lighter(palette.highlight, 1.08) : palette.highlight)
                            Behavior on color { ColorAnimation { duration: 100 } }
                        }

                        contentItem: Item {
                            RowLayout {
                                id: addDispRow
                                anchors.centerIn: parent
                                spacing: 7

                                Image {
                                    source: "qrc:/fohmedia/icons/display-plus.svg"
                                    sourceSize: Qt.size(16, 16)
                                    width: 16
                                    height: 16
                                    smooth: true
                                }
                                Label {
                                    text: "Add Display"
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: "#ffffff"
                                }
                            }
                        }

                        FohToolTip {
                            visible: parent.hovered
                            text: "Add Display"
                        }
                    }
                }

                // Bottom divider
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#2c2c34"
                }
            }

            // ── MASTER-DETAIL SPLIT WORKSPACE ────────────────────────────────
            SplitView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: Qt.Horizontal

                handle: Rectangle {
                    implicitWidth: 1
                    color: SplitHandle.pressed || SplitHandle.hovered ? palette.highlight : "#2c2c34"
                }

                // ── LEFT RAIL: OUTPUT ROUTING LIST ───────────────────────────
                Rectangle {
                    SplitView.preferredWidth: 310
                    SplitView.minimumWidth: 240
                    SplitView.maximumWidth: 420
                    color: "#18181b"

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Rail sub-header
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 10
                                spacing: 6

                                Label {
                                    text: "OUTPUT ROUTING"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: "#7e808c"
                                    Layout.fillWidth: true
                                }

                                FohIconButton {
                                    iconName: "display-plus"
                                    iconSize: 16
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    tooltipText: "Add Display"
                                    onClicked: newScreenDialog.open()
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: "#25252c"
                            }
                        }

                        ListView {
                            id: screenListView
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.margins: 8
                            spacing: 6
                            clip: true
                            model: AppContext.screenModel

                            ScrollBar.vertical: ScrollBar {
                                id: railScroll
                                policy: ScrollBar.AsNeeded
                                width: 6
                                contentItem: Rectangle {
                                    implicitWidth: 4
                                    radius: 2
                                    color: railScroll.pressed ? palette.highlight : "#4a4a55"
                                    opacity: railScroll.active ? 0.85 : 0.35
                                }
                            }

                            delegate: Item {
                                id: railItem
                                width: ListView.view.width
                                height: 74

                                readonly property bool isSelected: index === root.selectedIndex
                                readonly property color dotColor: root.statusColor(model.disabled, model.presentationDisabled)
                                readonly property var castTargets: model.hardwareDisplayIndex === -4 ? (model.chromecastTargets || []) : []
                                readonly property int webClients: {
                                    let _ = root.webRev
                                    if (!AppContext.webStageServer) return 0
                                    return (model.hardwareDisplayIndex === -5 || model.webMirrorEnabled)
                                           ? AppContext.webStageServer.connectedClientCount(model.name) : 0
                                }
                                readonly property int castReadyCount: {
                                    let _ = root.castRev
                                    const targets = railItem.castTargets
                                    if (!targets || targets.length === 0 || !AppContext.chromecastManager) return 0
                                    let ready = 0
                                    for (let i = 0; i < targets.length; i++) {
                                        let t = targets[i]
                                        let st = AppContext.chromecastManager.getDeviceStatus(t.host, t.port)
                                        if (st && st.state === 5) ready++
                                    }
                                    return ready
                                }

                                Rectangle {
                                    id: railCard
                                    anchors.fill: parent
                                    radius: 7
                                    color: railItem.isSelected
                                           ? "#26262e"
                                           : (railHover.containsMouse ? "#202026" : "#1c1c21")
                                    border.color: railItem.isSelected
                                                  ? palette.highlight
                                                  : (railHover.containsMouse ? "#383842" : "#282830")
                                    border.width: 1
                                    opacity: model.disabled ? 0.62 : 1.0

                                    Behavior on color { ColorAnimation { duration: 100 } }
                                    Behavior on border.color { ColorAnimation { duration: 100 } }

                                    // Left colored tally bar
                                    Rectangle {
                                        width: 3
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 1
                                        topLeftRadius: 6
                                        bottomLeftRadius: 6
                                        color: railItem.dotColor
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 13
                                        anchors.rightMargin: 10
                                        anchors.topMargin: 8
                                        anchors.bottomMargin: 8
                                        spacing: 10

                                        // Output engine icon tile
                                        Rectangle {
                                            width: 36
                                            height: 36
                                            radius: 6
                                            color: railItem.isSelected ? "#30303a" : "#23232a"
                                            border.color: railItem.isSelected ? "#454554" : "#2f2f38"
                                            border.width: 1

                                            Image {
                                                anchors.centerIn: parent
                                                source: "qrc:/fohmedia/icons/" + root.outputTypeIcon(model.hardwareDisplayIndex) + ".svg"
                                                sourceSize: Qt.size(18, 18)
                                                width: 18
                                                height: 18
                                                smooth: true
                                                opacity: model.disabled ? 0.45 : (railItem.isSelected ? 1.0 : 0.82)
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 5

                                                Label {
                                                    text: model.name
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                    color: railItem.isSelected ? "#ffffff" : "#e2e4ec"
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }

                                                Image {
                                                    visible: model.isLocked === true
                                                    source: "qrc:/fohmedia/icons/lock.svg"
                                                    sourceSize: Qt.size(11, 11)
                                                    width: 11
                                                    height: 11
                                                    opacity: 0.45
                                                }
                                            }

                                            // Routing & geometry subtitle
                                            Label {
                                                text: {
                                                    let kind = root.outputTypeShortName(model.hardwareDisplayIndex)
                                                    let res = model.width + "×" + model.height
                                                    if (model.hardwareDisplayIndex === -4) {
                                                        let cnt = railItem.castTargets.length
                                                        return kind + " · " + cnt + (cnt === 1 ? " receiver" : " receivers")
                                                    }
                                                    return kind + " · " + res + (model.isFullscreen && model.hardwareDisplayIndex >= -1 ? " · FS" : "")
                                                }
                                                font.pixelSize: 11
                                                color: "#8a8c98"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            // Status & secondary badges row
                                            RowLayout {
                                                spacing: 6

                                                RowLayout {
                                                    spacing: 4
                                                    Rectangle {
                                                        width: 6
                                                        height: 6
                                                        radius: 3
                                                        color: railItem.dotColor
                                                    }
                                                    Label {
                                                        text: root.statusLabel(model.disabled, model.presentationDisabled)
                                                        font.pixelSize: 9
                                                        font.bold: true
                                                        font.letterSpacing: 0.5
                                                        color: model.disabled ? "#71717a" : (model.presentationDisabled ? "#fbbf24" : "#86efac")
                                                    }
                                                }

                                                // Web viewer badge
                                                Rectangle {
                                                    visible: !model.disabled && (model.hardwareDisplayIndex === -5 || model.webMirrorEnabled)
                                                    radius: 3
                                                    color: railItem.webClients > 0 ? Qt.rgba(0.13, 0.77, 0.37, 0.16) : "#24242c"
                                                    border.color: railItem.webClients > 0 ? Qt.rgba(0.13, 0.77, 0.37, 0.45) : "#363642"
                                                    border.width: 1
                                                    implicitHeight: 15
                                                    implicitWidth: webBadgeLbl.implicitWidth + 8
                                                    Label {
                                                        id: webBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: "WEB" + (railItem.webClients > 0 ? (" · " + railItem.webClients) : "")
                                                        font.pixelSize: 9
                                                        font.bold: true
                                                        color: railItem.webClients > 0 ? "#86efac" : "#8e909c"
                                                    }
                                                }

                                                // Cast active badge
                                                Rectangle {
                                                    visible: !model.disabled && model.hardwareDisplayIndex === -4 && railItem.castTargets.length > 0
                                                    radius: 3
                                                    color: railItem.castReadyCount > 0 ? Qt.rgba(0.13, 0.77, 0.37, 0.16) : "#24242c"
                                                    border.color: railItem.castReadyCount > 0 ? Qt.rgba(0.13, 0.77, 0.37, 0.45) : "#363642"
                                                    border.width: 1
                                                    implicitHeight: 15
                                                    implicitWidth: castBadgeLbl.implicitWidth + 8
                                                    Label {
                                                        id: castBadgeLbl
                                                        anchors.centerIn: parent
                                                        text: "CAST " + railItem.castReadyCount + "/" + railItem.castTargets.length
                                                        font.pixelSize: 9
                                                        font.bold: true
                                                        color: railItem.castReadyCount > 0 ? "#86efac" : "#8e909c"
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: railHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.selectedIndex = index
                                    }
                                }
                            }
                        }
                    }
                }

                // ── RIGHT PANE: SELECTED DISPLAY INSPECTOR CONSOLE ───────────
                Item {
                    SplitView.fillWidth: true
                    clip: true

                    // Empty state if no displays exist
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12
                        visible: screenListView.count === 0

                        Image {
                            Layout.alignment: Qt.AlignHCenter
                            source: "qrc:/fohmedia/icons/monitor.svg"
                            sourceSize: Qt.size(40, 40)
                            width: 40
                            height: 40
                            opacity: 0.35
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: "No displays configured"
                            font.pixelSize: 15
                            font.bold: true
                            color: "#c0c2ce"
                        }
                        Button {
                            Layout.alignment: Qt.AlignHCenter
                            text: "Add Display"
                            highlighted: true
                            onClicked: newScreenDialog.open()
                        }
                    }

                    // Single inspector bound to the currently selected display (replaces eager N-page Repeater)
                    ScrollView {
                        id: inspectorScroll
                        anchors.fill: parent
                        visible: inspectorScroll.hasScr
                        clip: true
                        contentWidth: availableWidth

                        readonly property var scr: root.selectedScreen
                        readonly property bool hasScr: scr !== null && scr !== undefined && (scr.id !== undefined)
                        readonly property int screenRowIndex: root.selectedIndex
                        readonly property string scrName: hasScr ? scr.name : ""
                        readonly property int scrHwIndex: hasScr ? scr.hardwareDisplayIndex : -1
                        readonly property int scrWidth: hasScr ? scr.width : 1920
                        readonly property int scrHeight: hasScr ? scr.height : 1080
                        readonly property bool scrIsFullscreen: hasScr ? Boolean(scr.isFullscreen) : false
                        readonly property bool scrIsLocked: hasScr ? Boolean(scr.isLocked) : false
                        readonly property bool scrDisabled: hasScr ? Boolean(scr.disabled) : false
                        readonly property bool scrPresDisabled: hasScr ? Boolean(scr.presentationDisabled) : false
                        readonly property bool scrWebMirror: hasScr ? Boolean(scr.webMirrorEnabled) : false
                        readonly property var scrCastTargets: hasScr && scr.chromecastTargets ? scr.chromecastTargets : []
                        property bool urlCopied: false

                            Timer {
                                id: copyResetTimer
                                interval: 1600
                                repeat: false
                                onTriggered: inspectorScroll.urlCopied = false
                            }

                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ScrollBar.vertical: ScrollBar {
                                id: inspVScroll
                                policy: ScrollBar.AsNeeded
                                width: 8
                                contentItem: Rectangle {
                                    implicitWidth: 6
                                    radius: 3
                                    color: inspVScroll.pressed ? palette.highlight : "#4c4c58"
                                    opacity: inspVScroll.active ? 0.85 : 0.35
                                }
                            }

                            Item {
                                width: inspectorScroll.availableWidth
                                implicitHeight: inspectorContent.implicitHeight + 40

                                ColumnLayout {
                                    id: inspectorContent
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.topMargin: 22
                                    anchors.leftMargin: 22
                                    width: Math.max(360, Math.min(parent.width - 44, 900))
                                    spacing: 16

                                    // ── 1. HERO STAGE PREVIEW & OUTPUT MODE CARD ──────────────
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: heroLayout.implicitHeight + 28
                                        radius: 8
                                        color: "#222226"
                                        border.color: "#303038"
                                        border.width: 1

                                        RowLayout {
                                            id: heroLayout
                                            anchors.fill: parent
                                            anchors.margins: 14
                                            spacing: 18

                                            // Proportional Broadcast Multiviewer Tile
                                            Item {
                                                Layout.preferredWidth: 196
                                                Layout.preferredHeight: 122
                                                Layout.alignment: Qt.AlignVCenter

                                                readonly property real aspect: (inspectorScroll.scrWidth > 0 && inspectorScroll.scrHeight > 0)
                                                                               ? Math.max(0.45, Math.min(2.6, inspectorScroll.scrWidth / inspectorScroll.scrHeight))
                                                                               : (16.0 / 9.0)
                                                readonly property real maxW: 188
                                                readonly property real maxH: 106
                                                readonly property real screenW: (maxW / maxH > aspect) ? (maxH * aspect) : maxW
                                                readonly property real screenH: screenW / aspect

                                                // Subtle stand base for physical/windowed monitors
                                                Rectangle {
                                                    visible: inspectorScroll.scrHwIndex >= -1
                                                    anchors.top: monitorBezel.bottom
                                                    anchors.horizontalCenter: monitorBezel.horizontalCenter
                                                    width: 24
                                                    height: 5
                                                    color: "#363640"
                                                }
                                                Rectangle {
                                                    visible: inspectorScroll.scrHwIndex >= -1
                                                    anchors.top: monitorBezel.bottom
                                                    anchors.topMargin: 5
                                                    anchors.horizontalCenter: monitorBezel.horizontalCenter
                                                    width: 56
                                                    height: 3
                                                    radius: 1.5
                                                    color: "#444450"
                                                }

                                                Rectangle {
                                                    id: monitorBezel
                                                    anchors.centerIn: parent
                                                    anchors.verticalCenterOffset: inspectorScroll.scrHwIndex >= -1 ? -4 : 0
                                                    width: parent.screenW
                                                    height: parent.screenH
                                                    radius: 6
                                                    color: inspectorScroll.scrDisabled ? "#141418" : "#111216"
                                                    border.width: 2
                                                    border.color: {
                                                        if (inspectorScroll.scrDisabled) return "#34343e"
                                                        if (inspectorScroll.scrPresDisabled) return Qt.rgba(0.96, 0.62, 0.04, 0.75)
                                                        return root.isPresenting ? "#22c55e" : "#4a4c5a"
                                                    }

                                                    // Subtle broadcast safe-area frame inside viewport
                                                    Rectangle {
                                                        anchors.fill: parent
                                                        anchors.margins: 6
                                                        color: "transparent"
                                                        border.color: "#ffffff"
                                                        border.width: 1
                                                        opacity: inspectorScroll.scrDisabled ? 0.04 : 0.08
                                                        radius: 2
                                                    }

                                                    // Top-left live tally dot inside viewport
                                                    Rectangle {
                                                        anchors.left: parent.left
                                                        anchors.top: parent.top
                                                        anchors.margins: 8
                                                        width: 7
                                                        height: 7
                                                        radius: 3.5
                                                        color: root.statusColor(inspectorScroll.scrDisabled, inspectorScroll.scrPresDisabled)
                                                    }

                                                    // Top-right aspect badge
                                                    Rectangle {
                                                        anchors.right: parent.right
                                                        anchors.top: parent.top
                                                        anchors.margins: 6
                                                        radius: 3
                                                        color: "#22232b"
                                                        implicitHeight: 15
                                                        implicitWidth: aspectLbl.implicitWidth + 8
                                                        Label {
                                                            id: aspectLbl
                                                            anchors.centerIn: parent
                                                            text: root.formatAspectRatio(inspectorScroll.scrWidth, inspectorScroll.scrHeight)
                                                            font.pixelSize: 9
                                                            font.family: AppContext.fixedFontFamily
                                                            color: "#9a9ca8"
                                                        }
                                                    }

                                                    // Center readout
                                                    ColumnLayout {
                                                        anchors.centerIn: parent
                                                        spacing: 2
                                                        width: parent.width - 16

                                                        Label {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            Layout.maximumWidth: parent.width
                                                            text: inspectorScroll.scrName
                                                            font.pixelSize: 12
                                                            font.bold: true
                                                            color: inspectorScroll.scrDisabled ? "#5c5e6a" : "#eef0f6"
                                                            elide: Text.ElideRight
                                                        }
                                                        Label {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            text: inspectorScroll.scrWidth + " × " + inspectorScroll.scrHeight
                                                            font.pixelSize: 10
                                                            font.family: AppContext.fixedFontFamily
                                                            color: inspectorScroll.scrDisabled ? "#484a54" : "#8c8e9c"
                                                        }
                                                    }
                                                }
                                            }

                                            // Name + 3-State Output Mode Selector + Delete
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 12

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 4

                                                        RowLayout {
                                                            spacing: 6
                                                            Label {
                                                                text: "DISPLAY NAME"
                                                                font.pixelSize: 10
                                                                font.bold: true
                                                                font.letterSpacing: 0.8
                                                                color: "#8a8c98"
                                                            }
                                                            Rectangle {
                                                                visible: inspectorScroll.scrIsLocked
                                                                radius: 3
                                                                color: "#2b2b34"
                                                                border.color: "#3c3c48"
                                                                border.width: 1
                                                                implicitHeight: 16
                                                                implicitWidth: lockPillRow.implicitWidth + 8
                                                                RowLayout {
                                                                    id: lockPillRow
                                                                    anchors.centerIn: parent
                                                                    spacing: 3
                                                                    Image {
                                                                        source: "qrc:/fohmedia/icons/lock.svg"
                                                                        sourceSize: Qt.size(9, 9)
                                                                        width: 9; height: 9
                                                                        opacity: 0.7
                                                                    }
                                                                    Label {
                                                                        text: "SYSTEM"
                                                                        font.pixelSize: 8
                                                                        font.bold: true
                                                                        font.letterSpacing: 0.5
                                                                        color: "#a0a2b0"
                                                                    }
                                                                }
                                                            }
                                                        }

                                                        TextField {
                                                            Layout.fillWidth: true
                                                            text: inspectorScroll.scrName
                                                            enabled: !inspectorScroll.scrDisabled
                                                            opacity: inspectorScroll.scrDisabled ? 0.55 : 1.0
                                                            font.pixelSize: 14
                                                            font.bold: true
                                                            onEditingFinished: {
                                                                if (text.trim() !== "") {
                                                                    AppContext.screenModel.setScreenName(inspectorScroll.screenRowIndex, text.trim())
                                                                } else {
                                                                    text = inspectorScroll.scrName
                                                                }
                                                            }
                                                        }
                                                    }

                                                    FohIconButton {
                                                        iconName: "trash"
                                                        iconSize: 17
                                                        implicitWidth: 34
                                                        implicitHeight: 34
                                                        destructive: true
                                                        enabled: !inspectorScroll.scrIsLocked
                                                        Layout.alignment: Qt.AlignBottom
                                                        tooltipText: inspectorScroll.scrIsLocked ? "System display cannot be removed" : "Remove Display"
                                                        onClicked: {
                                                            deleteScreenDialog.screenIndex = inspectorScroll.screenRowIndex
                                                            deleteScreenDialog.screenName = inspectorScroll.scrName
                                                            deleteScreenDialog.open()
                                                        }
                                                    }
                                                }

                                                // 3-State Output Mode Segmented Control (maps cleanly to disabled + presentationDisabled)
                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 5

                                                    Label {
                                                        text: "OUTPUT STATE"
                                                        font.pixelSize: 10
                                                        font.bold: true
                                                        font.letterSpacing: 0.8
                                                        color: "#8a8c98"
                                                    }

                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        implicitHeight: 34
                                                        radius: 6
                                                        color: "#18181c"
                                                        border.color: "#2c2c35"
                                                        border.width: 1

                                                        RowLayout {
                                                            anchors.fill: parent
                                                            anchors.margins: 3
                                                            spacing: 4

                                                            // Mode 1: Live Output
                                                            AbstractButton {
                                                                id: modeLiveBtn
                                                                Layout.fillWidth: true
                                                                Layout.fillHeight: true
                                                                padding: 0
                                                                focusPolicy: Qt.NoFocus
                                                                readonly property bool active: !inspectorScroll.scrDisabled && !inspectorScroll.scrPresDisabled
                                                                onClicked: AppContext.screenModel.setScreenOutputState(inspectorScroll.screenRowIndex, false, false)
                                                                background: Rectangle {
                                                                    radius: 4
                                                                    color: modeLiveBtn.active
                                                                           ? Qt.rgba(0.13, 0.77, 0.37, 0.20)
                                                                           : (modeLiveBtn.hovered ? "#24242c" : "transparent")
                                                                    border.color: modeLiveBtn.active ? Qt.rgba(0.13, 0.77, 0.37, 0.65) : "transparent"
                                                                    border.width: 1
                                                                }
                                                                contentItem: Item {
                                                                    RowLayout {
                                                                        anchors.centerIn: parent
                                                                        spacing: 6
                                                                        Rectangle {
                                                                            width: 7; height: 7; radius: 3.5
                                                                            color: modeLiveBtn.active ? "#22c55e" : "#4b5563"
                                                                        }
                                                                        Label {
                                                                            text: "Live Output"
                                                                            font.pixelSize: 12
                                                                            font.bold: modeLiveBtn.active
                                                                            color: modeLiveBtn.active ? "#dcfce7" : "#9a9ca6"
                                                                        }
                                                                    }
                                                                }
                                                            }

                                                            // Mode 2: Monitor Only (Presentation Disabled)
                                                            AbstractButton {
                                                                id: modeMonitorBtn
                                                                Layout.fillWidth: true
                                                                Layout.fillHeight: true
                                                                padding: 0
                                                                focusPolicy: Qt.NoFocus
                                                                readonly property bool active: !inspectorScroll.scrDisabled && inspectorScroll.scrPresDisabled
                                                                onClicked: AppContext.screenModel.setScreenOutputState(inspectorScroll.screenRowIndex, false, true)
                                                                background: Rectangle {
                                                                    radius: 4
                                                                    color: modeMonitorBtn.active
                                                                           ? Qt.rgba(0.96, 0.62, 0.04, 0.20)
                                                                           : (modeMonitorBtn.hovered ? "#24242c" : "transparent")
                                                                    border.color: modeMonitorBtn.active ? Qt.rgba(0.96, 0.62, 0.04, 0.65) : "transparent"
                                                                    border.width: 1
                                                                }
                                                                contentItem: Item {
                                                                    RowLayout {
                                                                        anchors.centerIn: parent
                                                                        spacing: 6
                                                                        Rectangle {
                                                                            width: 7; height: 7; radius: 3.5
                                                                            color: modeMonitorBtn.active ? "#f59e0b" : "#4b5563"
                                                                        }
                                                                        Label {
                                                                            text: "Monitor Only"
                                                                            font.pixelSize: 12
                                                                            font.bold: modeMonitorBtn.active
                                                                            color: modeMonitorBtn.active ? "#fef3c7" : "#9a9ca6"
                                                                        }
                                                                    }
                                                                }
                                                            }

                                                            // Mode 3: Disabled
                                                            AbstractButton {
                                                                id: modeOffBtn
                                                                Layout.fillWidth: true
                                                                Layout.fillHeight: true
                                                                padding: 0
                                                                focusPolicy: Qt.NoFocus
                                                                readonly property bool active: inspectorScroll.scrDisabled
                                                                onClicked: AppContext.screenModel.setScreenOutputState(inspectorScroll.screenRowIndex, true, true)
                                                                background: Rectangle {
                                                                    radius: 4
                                                                    color: modeOffBtn.active
                                                                           ? "#2c2c35"
                                                                           : (modeOffBtn.hovered ? "#24242c" : "transparent")
                                                                    border.color: modeOffBtn.active ? "#525260" : "transparent"
                                                                    border.width: 1
                                                                }
                                                                contentItem: Item {
                                                                    RowLayout {
                                                                        anchors.centerIn: parent
                                                                        spacing: 6
                                                                        Rectangle {
                                                                            width: 7; height: 7; radius: 3.5
                                                                            color: modeOffBtn.active ? "#a1a1aa" : "#4b5563"
                                                                        }
                                                                        Label {
                                                                            text: "Disabled"
                                                                            font.pixelSize: 12
                                                                            font.bold: modeOffBtn.active
                                                                            color: modeOffBtn.active ? "#e4e4e7" : "#9a9ca6"
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }

                                                    Label {
                                                        font.pixelSize: 11
                                                        color: "#7c7e8c"
                                                        text: {
                                                            if (inspectorScroll.scrDisabled) return "Display is completely disabled for both monitoring and live presentation."
                                                            if (inspectorScroll.scrPresDisabled) return "Active for layout & preview monitoring; muted during live presentation."
                                                            return "Active for both monitoring and live show presentation."
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // ── 2. OUTPUT DESTINATION & ENGINE CARD ───────────────────
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: routingCardCol.implicitHeight + 24
                                        radius: 8
                                        color: "#222226"
                                        border.color: "#303038"
                                        border.width: 1
                                        enabled: !inspectorScroll.scrDisabled
                                        opacity: inspectorScroll.scrDisabled ? 0.5 : 1.0

                                        ColumnLayout {
                                            id: routingCardCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 12

                                            Label {
                                                text: "OUTPUT DESTINATION"
                                                font.pixelSize: 10
                                                font.bold: true
                                                font.letterSpacing: 0.9
                                                color: "#8a8c98"
                                            }

                                            // 4 Visual Output Engine Selector Tiles (responsive 4-col or 2x2)
                                            GridLayout {
                                                Layout.fillWidth: true
                                                columns: inspectorContent.width >= 680 ? 4 : 2
                                                columnSpacing: 8
                                                rowSpacing: 8

                                                Repeater {
                                                    model: [
                                                        { key: "physical", label: "Physical / Window", sub: "Hardware monitor or window", icon: "monitor" },
                                                        { key: "obs",      label: "Virtual (OBS)",     sub: "RGBA PipeWire / Syphon / Spout", icon: "virtual-display" },
                                                        { key: "cast",     label: "Chromecast",        sub: "1-to-many Cast receivers", icon: "cast" },
                                                        { key: "web",      label: "Web / Tablet",      sub: "LAN browser viewers", icon: "globe" }
                                                    ]

                                                    delegate: AbstractButton {
                                                        id: engineTile
                                                        Layout.fillWidth: true
                                                        implicitHeight: 60
                                                        padding: 0
                                                        focusPolicy: Qt.NoFocus

                                                        readonly property bool isSelected: {
                                                            let hw = inspectorScroll.scrHwIndex
                                                            if (modelData.key === "obs") return hw === -3
                                                            if (modelData.key === "cast") return hw === -4
                                                            if (modelData.key === "web") return hw === -5
                                                            return hw >= -1
                                                        }

                                                        onClicked: {
                                                            if (modelData.key === "physical") {
                                                                if (inspectorScroll.scrHwIndex < -1) {
                                                                    AppContext.screenModel.setScreenMode(inspectorScroll.screenRowIndex, -1)
                                                                }
                                                            } else if (modelData.key === "obs") {
                                                                AppContext.screenModel.setScreenMode(inspectorScroll.screenRowIndex, -3)
                                                            } else if (modelData.key === "cast") {
                                                                AppContext.screenModel.setScreenMode(inspectorScroll.screenRowIndex, -4)
                                                                if (AppContext.chromecastManager) {
                                                                    AppContext.chromecastManager.startDiscovery()
                                                                }
                                                            } else if (modelData.key === "web") {
                                                                AppContext.screenModel.setScreenMode(inspectorScroll.screenRowIndex, -5)
                                                            }
                                                        }

                                                        background: Rectangle {
                                                            radius: 6
                                                            color: engineTile.isSelected
                                                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.14)
                                                                   : (engineTile.hovered ? "#2a2a32" : "#1a1a1f")
                                                            border.color: engineTile.isSelected
                                                                          ? palette.highlight
                                                                          : (engineTile.hovered ? "#3f3f4a" : "#2b2b34")
                                                            border.width: 1
                                                            Behavior on color { ColorAnimation { duration: 100 } }
                                                        }

                                                        contentItem: Item {
                                                            RowLayout {
                                                                anchors.fill: parent
                                                                anchors.leftMargin: 10
                                                                anchors.rightMargin: 10
                                                                spacing: 9

                                                                Image {
                                                                    source: "qrc:/fohmedia/icons/" + modelData.icon + ".svg"
                                                                    sourceSize: Qt.size(18, 18)
                                                                    width: 18
                                                                    height: 18
                                                                    smooth: true
                                                                    opacity: engineTile.isSelected ? 1.0 : 0.72
                                                                }

                                                                ColumnLayout {
                                                                    Layout.fillWidth: true
                                                                    spacing: 1
                                                                    Label {
                                                                        text: modelData.label
                                                                        font.pixelSize: 12
                                                                        font.bold: engineTile.isSelected
                                                                        color: engineTile.isSelected ? "#ffffff" : "#d4d6e0"
                                                                        elide: Text.ElideRight
                                                                        Layout.fillWidth: true
                                                                    }
                                                                    Label {
                                                                        text: modelData.sub
                                                                        font.pixelSize: 10
                                                                        color: engineTile.isSelected ? "#d6b896" : "#7c7e8c"
                                                                        elide: Text.ElideRight
                                                                        Layout.fillWidth: true
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }

                                            // Sub-bar for Physical / Window monitor selection & Fullscreen
                                            RowLayout {
                                                Layout.fillWidth: true
                                                visible: inspectorScroll.scrHwIndex >= -1
                                                spacing: 12

                                                Label {
                                                    text: "Target Monitor"
                                                    font.pixelSize: 12
                                                    color: "#b4b6c2"
                                                    Layout.preferredWidth: 104
                                                }

                                                ComboBox {
                                                    id: physicalMonitorCombo
                                                    Layout.fillWidth: true
                                                    model: root.physicalDisplayOptions()
                                                    onActivated: function(cbIndex) {
                                                        let hwIndex = (cbIndex === 0) ? -1 : (cbIndex - 1)
                                                        AppContext.screenModel.setScreenMode(inspectorScroll.screenRowIndex, hwIndex)
                                                    }
                                                }

                                                Binding {
                                                    target: physicalMonitorCombo
                                                    property: "currentIndex"
                                                    value: {
                                                        let hw = inspectorScroll.scrHwIndex
                                                        return (hw >= 0 && (hw + 1) < physicalMonitorCombo.count) ? (hw + 1) : 0
                                                    }
                                                }

                                                // Clean Fullscreen toggle pill
                                                Rectangle {
                                                    radius: 6
                                                    color: "#1a1a1f"
                                                    border.color: inspectorScroll.scrIsFullscreen ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.5) : "#2e2e36"
                                                    border.width: 1
                                                    implicitHeight: 32
                                                    implicitWidth: fsRow.implicitWidth + 18

                                                    RowLayout {
                                                        id: fsRow
                                                        anchors.centerIn: parent
                                                        spacing: 8

                                                        Label {
                                                            text: "Fullscreen"
                                                            font.pixelSize: 12
                                                            color: inspectorScroll.scrIsFullscreen ? "#ffffff" : "#b4b6c2"
                                                        }

                                                        Switch {
                                                            id: fullscreenSwitch
                                                            padding: 0
                                                            checked: inspectorScroll.scrIsFullscreen
                                                            onToggled: AppContext.screenModel.setScreenFullscreen(inspectorScroll.screenRowIndex, checked)
                                                            indicator: Rectangle {
                                                                implicitWidth: 34
                                                                implicitHeight: 18
                                                                radius: 9
                                                                color: fullscreenSwitch.checked ? palette.highlight : "#3a3a44"
                                                                Rectangle {
                                                                    x: fullscreenSwitch.checked ? parent.width - width - 2 : 2
                                                                    y: 2
                                                                    width: 14
                                                                    height: 14
                                                                    radius: 7
                                                                    color: "#ffffff"
                                                                    Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutQuad } }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }

                                            // Sub-bar for Virtual OBS Source info
                                            Rectangle {
                                                Layout.fillWidth: true
                                                visible: inspectorScroll.scrHwIndex === -3
                                                implicitHeight: obsInfoRow.implicitHeight + 16
                                                radius: 6
                                                color: "#191b20"
                                                border.color: "#323542"
                                                border.width: 1

                                                RowLayout {
                                                    id: obsInfoRow
                                                    anchors.fill: parent
                                                    anchors.margins: 8
                                                    spacing: 10

                                                    Rectangle {
                                                        radius: 4
                                                        color: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.16)
                                                        border.color: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.5)
                                                        border.width: 1
                                                        implicitHeight: 22
                                                        implicitWidth: obsTagLbl.implicitWidth + 12
                                                        Label {
                                                            id: obsTagLbl
                                                            anchors.centerIn: parent
                                                            text: "RGBA ALPHA"
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                            font.letterSpacing: 0.5
                                                            color: palette.highlight
                                                        }
                                                    }

                                                    Label {
                                                        text: "OBS Source:  FOHMedia - " + inspectorScroll.scrName
                                                        font.family: AppContext.fixedFontFamily
                                                        font.pixelSize: 12
                                                        color: "#e2e4ec"
                                                        Layout.fillWidth: true
                                                        elide: Text.ElideRight
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // ── 3. CANVAS RESOLUTION & GEOMETRY CARD ──────────────────
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: geomCardCol.implicitHeight + 24
                                        radius: 8
                                        color: "#222226"
                                        border.color: "#303038"
                                        border.width: 1
                                        enabled: !inspectorScroll.scrDisabled
                                        opacity: inspectorScroll.scrDisabled ? 0.5 : 1.0

                                        ColumnLayout {
                                            id: geomCardCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 10

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Label {
                                                    text: "CANVAS RESOLUTION"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                    font.letterSpacing: 0.9
                                                    color: "#8a8c98"
                                                    Layout.fillWidth: true
                                                }
                                                Label {
                                                    visible: inspectorScroll.scrHwIndex >= 0
                                                    text: "Auto-matched to physical monitor"
                                                    font.pixelSize: 11
                                                    font.italic: true
                                                    color: "#828492"
                                                }
                                                Label {
                                                    visible: inspectorScroll.scrHwIndex < 0
                                                    text: "Aspect " + root.formatAspectRatio(inspectorScroll.scrWidth, inspectorScroll.scrHeight)
                                                    font.pixelSize: 11
                                                    font.family: AppContext.fixedFontFamily
                                                    color: "#9a9ca8"
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Label {
                                                    text: "W"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: "#8a8c98"
                                                }
                                                SpinBox {
                                                    id: widthSpin
                                                    from: 1
                                                    to: 99999
                                                    editable: true
                                                    enabled: inspectorScroll.scrHwIndex < 0
                                                    onValueModified: AppContext.screenModel.setScreenSize(inspectorScroll.screenRowIndex, value, inspectorScroll.scrHeight)
                                                }
                                                Binding {
                                                    target: widthSpin
                                                    property: "value"
                                                    value: inspectorScroll.scrWidth
                                                }
                                                Label {
                                                    text: "×"
                                                    font.pixelSize: 14
                                                    color: "#7e808c"
                                                }
                                                Label {
                                                    text: "H"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: "#8a8c98"
                                                }
                                                SpinBox {
                                                    id: heightSpin
                                                    from: 1
                                                    to: 99999
                                                    editable: true
                                                    enabled: inspectorScroll.scrHwIndex < 0
                                                    onValueModified: AppContext.screenModel.setScreenSize(inspectorScroll.screenRowIndex, inspectorScroll.scrWidth, value)
                                                }
                                                Binding {
                                                    target: heightSpin
                                                    property: "value"
                                                    value: inspectorScroll.scrHeight
                                                }

                                                Item { Layout.fillWidth: true }

                                                // Quick studio resolution presets (when custom geometry is editable)
                                                RowLayout {
                                                    visible: inspectorScroll.scrHwIndex < 0
                                                    spacing: 5

                                                    Repeater {
                                                        model: [
                                                            { label: "720p",     w: 1280, h: 720 },
                                                            { label: "1080p",    w: 1920, h: 1080 },
                                                            { label: "4K",       w: 3840, h: 2160 },
                                                            { label: "Portrait", w: 1080, h: 1920 }
                                                        ]

                                                        delegate: AbstractButton {
                                                            id: resChip
                                                            padding: 0
                                                            implicitHeight: 26
                                                            implicitWidth: resChipLbl.implicitWidth + 14
                                                            focusPolicy: Qt.NoFocus
                                                            readonly property bool isCurrent: inspectorScroll.scrWidth === modelData.w && inspectorScroll.scrHeight === modelData.h
                                                            onClicked: AppContext.screenModel.setScreenSize(inspectorScroll.screenRowIndex, modelData.w, modelData.h)
                                                            background: Rectangle {
                                                                radius: 4
                                                                color: resChip.isCurrent
                                                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                                                       : (resChip.hovered ? "#2d2d36" : "#1a1a1f")
                                                                border.color: resChip.isCurrent ? palette.highlight : "#32323c"
                                                                border.width: 1
                                                            }
                                                            contentItem: Label {
                                                                id: resChipLbl
                                                                text: modelData.label
                                                                font.pixelSize: 11
                                                                font.bold: resChip.isCurrent
                                                                color: resChip.isCurrent ? "#ffffff" : "#a8aab6"
                                                                horizontalAlignment: Text.AlignHCenter
                                                                verticalAlignment: Text.AlignVCenter
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // ── 4. CHROMECAST RECEIVERS CONSOLE (lazy-loaded when Output = Cast) ──
                                    Loader {
                                        Layout.fillWidth: true
                                        active: inspectorScroll.hasScr && inspectorScroll.scrHwIndex === -4
                                        visible: active
                                        sourceComponent: Component {
                                            Rectangle {
                                                width: parent ? parent.width : 0
                                                implicitHeight: castCardCol.implicitHeight + 24
                                                radius: 8
                                                color: "#222226"
                                                border.color: "#303038"
                                                border.width: 1
                                                enabled: !inspectorScroll.scrDisabled
                                                opacity: inspectorScroll.scrDisabled ? 0.5 : 1.0

                                                ColumnLayout {
                                                    id: castCardCol
                                                    anchors.fill: parent
                                                    anchors.margins: 12
                                                    spacing: 10

                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 8
                                                        Image {
                                                            source: "qrc:/fohmedia/icons/cast.svg"
                                                            sourceSize: Qt.size(14, 14)
                                                            width: 14; height: 14
                                                            opacity: 0.75
                                                        }
                                                        Label {
                                                            text: "CHROMECAST RECEIVERS"
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                            font.letterSpacing: 0.9
                                                            color: "#8a8c98"
                                                            Layout.fillWidth: true
                                                        }
                                                        Label {
                                                            text: inspectorScroll.scrCastTargets.length + " assigned"
                                                            font.pixelSize: 11
                                                            color: "#9a9ca8"
                                                        }
                                                    }

                                                    // Monitor-only notice
                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        visible: inspectorScroll.scrPresDisabled && !inspectorScroll.scrDisabled
                                                        implicitHeight: castPresWarnLbl.implicitHeight + 14
                                                        radius: 5
                                                        color: Qt.rgba(0.96, 0.62, 0.04, 0.12)
                                                        border.color: Qt.rgba(0.96, 0.62, 0.04, 0.45)
                                                        border.width: 1

                                                        Label {
                                                            id: castPresWarnLbl
                                                            anchors.fill: parent
                                                            anchors.margins: 7
                                                            text: "Output State is set to Monitor Only — Chromecast receivers will not start casting until switched to Live Output."
                                                            color: "#fde68a"
                                                            font.pixelSize: 11
                                                            wrapMode: Text.WordWrap
                                                        }
                                                    }

                                                    // Missing App ID warning
                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        visible: AppContext.settingsManager.chromecastAppId.trim() === ""
                                                        implicitHeight: appIdWarnLabel.implicitHeight + 14
                                                        radius: 5
                                                        color: Qt.rgba(0.97, 0.44, 0.44, 0.12)
                                                        border.color: Qt.rgba(0.97, 0.44, 0.44, 0.5)
                                                        border.width: 1

                                                        Label {
                                                            id: appIdWarnLabel
                                                            anchors.fill: parent
                                                            anchors.margins: 7
                                                            text: "Cast Receiver App ID is not configured. Set it in Settings → Global Settings → Chromecast before presenting."
                                                            color: "#fecaca"
                                                            font.pixelSize: 11
                                                            wrapMode: Text.WordWrap
                                                        }
                                                    }

                                                    // Discovery & add controls (bound directly to QAbstractListModel)
                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 6

                                                        ComboBox {
                                                            id: discoveredCastCombo
                                                            Layout.fillWidth: true
                                                            model: AppContext.chromecastManager ? AppContext.chromecastManager.discoveryModel : null
                                                            textRole: "displayLabel"
                                                            displayText: count > 0 ? currentText : "No Chromecasts discovered on network..."

                                                            // Explicit required-property delegate prevents Fusion's default
                                                            // `model[textRole]` lookup from being shadowed by the model's "model" role.
                                                            delegate: ItemDelegate {
                                                                required property int index
                                                                required property string displayLabel

                                                                width: ListView.view ? ListView.view.width : discoveredCastCombo.width
                                                                text: displayLabel
                                                                font: discoveredCastCombo.font
                                                                highlighted: discoveredCastCombo.highlightedIndex === index
                                                                hoverEnabled: discoveredCastCombo.hoverEnabled
                                                            }
                                                        }

                                                        FohIconButton {
                                                            iconName: "refresh"
                                                            iconSize: 16
                                                            implicitWidth: 32
                                                            implicitHeight: 32
                                                            tooltipText: "Scan network for Chromecast / Google TV devices"
                                                            onClicked: {
                                                                if (AppContext.chromecastManager) {
                                                                    AppContext.chromecastManager.refreshDiscovery()
                                                                }
                                                            }
                                                        }

                                                        Button {
                                                            text: "+ Add"
                                                            implicitHeight: 32
                                                            enabled: discoveredCastCombo.count > 0 && discoveredCastCombo.currentIndex >= 0
                                                            onClicked: {
                                                                let dev = AppContext.chromecastManager.discoveryModel.deviceAt(discoveredCastCombo.currentIndex)
                                                                if (dev && dev.host) {
                                                                    AppContext.screenModel.addChromecastTarget(
                                                                        inspectorScroll.screenRowIndex,
                                                                        dev.id || "",
                                                                        dev.name || dev.host,
                                                                        dev.host,
                                                                        dev.port || 8009,
                                                                        false
                                                                    )
                                                                }
                                                            }
                                                        }

                                                        Button {
                                                            text: "+ Manual IP"
                                                            implicitHeight: 32
                                                            onClicked: {
                                                                manualChromecastDialog.screenIndex = inspectorScroll.screenRowIndex
                                                                manualChromecastDialog.open()
                                                            }
                                                        }
                                                    }

                                                    // Empty state
                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        visible: inspectorScroll.scrCastTargets.length === 0
                                                        implicitHeight: 48
                                                        radius: 6
                                                        color: "#1a1a1f"
                                                        border.color: "#2b2b34"
                                                        border.width: 1

                                                        Label {
                                                            anchors.centerIn: parent
                                                            text: "No Chromecast receivers assigned yet. Select a discovered device or add by IP."
                                                            color: "#7e808c"
                                                            font.pixelSize: 11
                                                            font.italic: true
                                                        }
                                                    }

                                                    // Assigned receiver rows
                                                    Repeater {
                                                        model: inspectorScroll.scrCastTargets

                                                        delegate: Rectangle {
                                                            Layout.fillWidth: true
                                                            implicitHeight: targetRow.implicitHeight + 14
                                                            radius: 6
                                                            color: "#1a1a1f"
                                                            border.color: devStatus.state === 5
                                                                          ? Qt.rgba(0.13, 0.77, 0.37, 0.4)
                                                                          : (devStatus.state === 6 ? Qt.rgba(0.97, 0.44, 0.44, 0.45) : "#2d2d36")
                                                            border.width: 1

                                                            property var devStatus: {
                                                                let _ = root.castRev
                                                                return AppContext.chromecastManager
                                                                    ? AppContext.chromecastManager.getDeviceStatus(modelData.host, modelData.port)
                                                                    : ({ state: 0, label: "Disconnected", rttMs: -1, error: "" })
                                                            }

                                                            RowLayout {
                                                                id: targetRow
                                                                anchors.fill: parent
                                                                anchors.margins: 7
                                                                anchors.leftMargin: 10
                                                                spacing: 10

                                                                Rectangle {
                                                                    width: 9
                                                                    height: 9
                                                                    radius: 4.5
                                                                    color: {
                                                                        let st = devStatus.state || 0
                                                                        if (st === 5) return "#22c55e"
                                                                        if (st >= 1 && st <= 4) return "#f59e0b"
                                                                        if (st === 6) return "#f87171"
                                                                        return "#6b7280"
                                                                    }
                                                                }

                                                                ColumnLayout {
                                                                    Layout.fillWidth: true
                                                                    spacing: 2

                                                                    RowLayout {
                                                                        spacing: 6
                                                                        Label {
                                                                            text: modelData.name || modelData.host
                                                                            font.bold: true
                                                                            font.pixelSize: 12
                                                                            color: "#eceef4"
                                                                            elide: Text.ElideRight
                                                                        }
                                                                        Rectangle {
                                                                            visible: modelData.isManual === true
                                                                            radius: 3
                                                                            color: "#282832"
                                                                            border.color: "#3d3d4a"
                                                                            border.width: 1
                                                                            implicitHeight: 15
                                                                            implicitWidth: manLbl.implicitWidth + 8
                                                                            Label {
                                                                                id: manLbl
                                                                                anchors.centerIn: parent
                                                                                text: "MANUAL"
                                                                                font.pixelSize: 8
                                                                                font.bold: true
                                                                                color: "#a4a6b4"
                                                                            }
                                                                        }
                                                                    }

                                                                    Label {
                                                                        text: {
                                                                            let base = modelData.host + ":" + (modelData.port || 8009) + "  •  " + (devStatus.label || "Disconnected")
                                                                            if (devStatus.rttMs !== undefined && devStatus.rttMs >= 0) {
                                                                                base += " (" + Math.round(devStatus.rttMs) + " ms)"
                                                                            }
                                                                            return base
                                                                        }
                                                                        font.pixelSize: 11
                                                                        font.family: AppContext.fixedFontFamily
                                                                        color: (devStatus.state === 6) ? "#fca5a5" : "#8c8e9c"
                                                                        elide: Text.ElideRight
                                                                        Layout.fillWidth: true
                                                                    }

                                                                    Label {
                                                                        visible: devStatus.error !== undefined && devStatus.error !== ""
                                                                        text: devStatus.error || ""
                                                                        font.pixelSize: 10
                                                                        color: "#f87171"
                                                                        wrapMode: Text.WordWrap
                                                                        Layout.fillWidth: true
                                                                    }
                                                                }

                                                                FohIconButton {
                                                                    iconName: "identify"
                                                                    iconSize: 16
                                                                    implicitWidth: 30
                                                                    implicitHeight: 30
                                                                    tooltipText: "Identify — Flash screen name on this TV"
                                                                    onClicked: {
                                                                        if (AppContext.chromecastManager) {
                                                                            AppContext.chromecastManager.identifyDevice(
                                                                                inspectorScroll.scrName,
                                                                                modelData.name || modelData.host,
                                                                                modelData.host,
                                                                                modelData.port || 8009
                                                                            )
                                                                        }
                                                                    }
                                                                }

                                                                FohIconButton {
                                                                    iconName: "trash"
                                                                    iconSize: 15
                                                                    implicitWidth: 30
                                                                    implicitHeight: 30
                                                                    destructive: true
                                                                    tooltipText: "Remove Chromecast from this display"
                                                                    onClicked: {
                                                                        AppContext.screenModel.removeChromecastTarget(inspectorScroll.screenRowIndex, index)
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // ── 5. WEB & TABLET VIEWERS (LAN BROWSER) CARD ────────────
                                    Rectangle {
                                        id: webDisplayPanel
                                        Layout.fillWidth: true
                                        implicitHeight: webCardCol.implicitHeight + 24
                                        radius: 8
                                        color: "#222226"
                                        border.color: "#303038"
                                        border.width: 1
                                        enabled: !inspectorScroll.scrDisabled
                                        opacity: inspectorScroll.scrDisabled ? 0.5 : 1.0

                                        readonly property bool isWebActive: inspectorScroll.scrHwIndex === -5 || inspectorScroll.scrWebMirror
                                        readonly property int viewerCount: {
                                            let _ = root.webRev
                                            return AppContext.webStageServer ? AppContext.webStageServer.connectedClientCount(inspectorScroll.scrName) : 0
                                        }
                                        readonly property string viewerUrl: {
                                            let _port = AppContext.webStageServer ? AppContext.webStageServer.port : 8090
                                            let _ip = AppContext.webStageServer ? AppContext.webStageServer.primaryLanIp : ""
                                            return AppContext.webStageServer ? AppContext.webStageServer.screenUrl(inspectorScroll.scrName) : ""
                                        }

                                        ColumnLayout {
                                            id: webCardCol
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 10

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Image {
                                                    source: "qrc:/fohmedia/icons/globe.svg"
                                                    sourceSize: Qt.size(14, 14)
                                                    width: 14; height: 14
                                                    opacity: webDisplayPanel.isWebActive ? 0.9 : 0.55
                                                }

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 1
                                                    Label {
                                                        text: inspectorScroll.scrHwIndex === -5 ? "WEB / TABLET DISPLAY" : "LAN WEB / TABLET MIRROR"
                                                        font.pixelSize: 10
                                                        font.bold: true
                                                        font.letterSpacing: 0.9
                                                        color: "#8a8c98"
                                                    }
                                                    Label {
                                                        visible: inspectorScroll.scrHwIndex !== -5 && !inspectorScroll.scrWebMirror
                                                        text: "Allow browsers, tablets, or phones on the local network to mirror this display"
                                                        font.pixelSize: 11
                                                        color: "#767886"
                                                    }
                                                }

                                                // Mirror toggle (hidden when display is already dedicated Web Display)
                                                Switch {
                                                    id: webMirrorSwitch
                                                    visible: inspectorScroll.scrHwIndex !== -5
                                                    padding: 0
                                                    checked: inspectorScroll.scrWebMirror
                                                    onToggled: AppContext.screenModel.setScreenWebMirrorEnabled(inspectorScroll.screenRowIndex, checked)
                                                    indicator: Rectangle {
                                                        implicitWidth: 38
                                                        implicitHeight: 20
                                                        radius: 10
                                                        color: webMirrorSwitch.checked ? palette.highlight : "#3a3a44"
                                                        Rectangle {
                                                            x: webMirrorSwitch.checked ? parent.width - width - 2 : 2
                                                            y: 2
                                                            width: 16
                                                            height: 16
                                                            radius: 8
                                                            color: "#ffffff"
                                                            Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutQuad } }
                                                        }
                                                    }
                                                }
                                            }

                                            // Expanded LAN Web Console when active
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                visible: webDisplayPanel.isWebActive
                                                spacing: 8

                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    visible: inspectorScroll.scrPresDisabled && !inspectorScroll.scrDisabled && inspectorScroll.scrHwIndex !== -4
                                                    implicitHeight: webPresDisabledLabel.implicitHeight + 14
                                                    radius: 5
                                                    color: Qt.rgba(0.96, 0.62, 0.04, 0.12)
                                                    border.color: Qt.rgba(0.96, 0.62, 0.04, 0.45)
                                                    border.width: 1

                                                    Label {
                                                        id: webPresDisabledLabel
                                                        anchors.fill: parent
                                                        anchors.margins: 7
                                                        text: "Output State is set to Monitor Only — web viewers will wait until switched to Live Output."
                                                        color: "#fde68a"
                                                        font.pixelSize: 11
                                                        wrapMode: Text.WordWrap
                                                    }
                                                }

                                                // Live connected clients bar
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8

                                                    Rectangle {
                                                        width: 8
                                                        height: 8
                                                        radius: 4
                                                        color: {
                                                            if (!AppContext.webStageServer || !AppContext.webStageServer.isListening) return "#f87171"
                                                            return webDisplayPanel.viewerCount > 0 ? "#22c55e" : "#6b7280"
                                                        }
                                                    }

                                                    Label {
                                                        text: {
                                                            if (!AppContext.webStageServer || !AppContext.webStageServer.isListening) {
                                                                return "Web server offline" + (AppContext.webStageServer && AppContext.webStageServer.lastError ? (": " + AppContext.webStageServer.lastError) : "")
                                                            }
                                                            let n = webDisplayPanel.viewerCount
                                                            return n === 1 ? "1 browser / tablet connected" : (n + " browsers / tablets connected")
                                                        }
                                                        font.pixelSize: 12
                                                        color: (!AppContext.webStageServer || !AppContext.webStageServer.isListening)
                                                               ? "#fca5a5"
                                                               : (webDisplayPanel.viewerCount > 0 ? "#86efac" : "#9a9ca8")
                                                        Layout.fillWidth: true
                                                        elide: Text.ElideRight
                                                    }

                                                    AbstractButton {
                                                        id: identifyWebBtn
                                                        focusPolicy: Qt.NoFocus
                                                        padding: 0
                                                        enabled: webDisplayPanel.viewerCount > 0
                                                        implicitHeight: 28
                                                        implicitWidth: identWebRow.implicitWidth + 16
                                                        opacity: enabled ? 1.0 : 0.4
                                                        onClicked: {
                                                            if (AppContext.webStageServer) {
                                                                AppContext.webStageServer.identifyScreen(inspectorScroll.scrName)
                                                            }
                                                        }
                                                        background: Rectangle {
                                                            radius: 5
                                                            color: identifyWebBtn.hovered ? "#2e2e38" : "#1a1a1f"
                                                            border.color: "#383844"
                                                            border.width: 1
                                                        }
                                                        contentItem: Item {
                                                            RowLayout {
                                                                id: identWebRow
                                                                anchors.centerIn: parent
                                                                spacing: 6
                                                                Image {
                                                                    source: "qrc:/fohmedia/icons/identify.svg"
                                                                    sourceSize: Qt.size(14, 14)
                                                                    width: 14; height: 14
                                                                }
                                                                Label {
                                                                    text: "Identify"
                                                                    font.pixelSize: 11
                                                                    color: "#e2e4ec"
                                                                }
                                                            }
                                                        }
                                                        FohToolTip {
                                                            visible: parent.hovered
                                                            text: "Briefly flash display name on all connected web/tablet browsers"
                                                        }
                                                    }
                                                }

                                                // Monospace LAN URL + Copy button
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 6

                                                    TextField {
                                                        Layout.fillWidth: true
                                                        readOnly: true
                                                        selectByMouse: true
                                                        text: webDisplayPanel.viewerUrl
                                                        font.family: AppContext.fixedFontFamily
                                                        font.pixelSize: 11
                                                    }

                                                    AbstractButton {
                                                        id: copyUrlBtn
                                                        focusPolicy: Qt.NoFocus
                                                        padding: 0
                                                        implicitHeight: 30
                                                        implicitWidth: copyUrlRow.implicitWidth + 18
                                                        onClicked: {
                                                            if (AppContext.webStageServer) {
                                                                AppContext.webStageServer.copyUrlToClipboard(inspectorScroll.scrName)
                                                                inspectorScroll.urlCopied = true
                                                                copyResetTimer.restart()
                                                            }
                                                        }
                                                        background: Rectangle {
                                                            radius: 5
                                                            color: inspectorScroll.urlCopied
                                                                   ? Qt.rgba(0.13, 0.77, 0.37, 0.2)
                                                                   : (copyUrlBtn.hovered ? "#30303a" : "#1a1a1f")
                                                            border.color: inspectorScroll.urlCopied ? "#22c55e" : "#3a3a46"
                                                            border.width: 1
                                                        }
                                                        contentItem: Item {
                                                            RowLayout {
                                                                id: copyUrlRow
                                                                anchors.centerIn: parent
                                                                spacing: 6
                                                                Image {
                                                                    source: "qrc:/fohmedia/icons/copy.svg"
                                                                    sourceSize: Qt.size(14, 14)
                                                                    width: 14; height: 14
                                                                    visible: !inspectorScroll.urlCopied
                                                                }
                                                                Label {
                                                                    text: inspectorScroll.urlCopied ? "Copied!" : "Copy URL"
                                                                    font.pixelSize: 11
                                                                    font.bold: inspectorScroll.urlCopied
                                                                    color: inspectorScroll.urlCopied ? "#86efac" : "#e2e4ec"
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
        }
    }
}

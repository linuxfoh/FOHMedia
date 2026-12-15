import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import fohmedia

Rectangle {
    id: root
    width: ListView.view ? ListView.view.width : 300

    // States: 0 = Minimized, 1 = Control, 2 = Edit
    property int uiState: 0

    // Model properties mapped
    property string timerId: model.id
    property string timerName: model.name
    property int timerType: model.type // 0: Stopwatch, 1: CountdownDuration, 2: CountdownToTime, 3: Clock
    property string currentString: model.currentString
    property bool isNegative: model.isNegative
    property int timerState: model.state // 0: Stopped, 1: Running, 2: Expired

    signal deleteRequested(string timerId, string timerName)

    height: mainLayout.implicitHeight + 16
    radius: 8
    color: root.uiState === 2 ? "#24242b" : "#202026"
    border.color: {
        if (root.isDragging) return palette.highlight
        if (root.uiState === 2) return palette.highlight
        if (root.isNegative || root.timerState === 2) return Qt.rgba(0.94, 0.27, 0.27, 0.55)
        if (root.timerState === 1) return Qt.rgba(0.13, 0.77, 0.37, 0.45)
        return "#2e2e38"
    }
    border.width: 1
    Behavior on border.color { ColorAnimation { duration: 120 } }

    property int timerIndex: -1
    property bool isDragging: (typeof dragAreaMin !== "undefined" && dragAreaMin.dragging) ||
                              (typeof dragAreaCtrl !== "undefined" && dragAreaCtrl.dragging)
    property real dragOffsetY: visualTranslate.y

    transform: Translate { id: visualTranslate; y: 0 }
    z: isDragging ? 10 : 0

    readonly property color accentStatusColor: {
        if (root.isNegative || root.timerState === 2) return "#f87171"
        if (root.timerState === 1) return "#22c55e"
        if (root.timerType === 3) return "#38bdf8"
        return "#525260"
    }

    readonly property color readoutColor: {
        if (root.isNegative || root.timerState === 2) return "#f87171"
        if (root.timerState === 1) return "#4ade80"
        if (root.timerType === 3) return "#38bdf8"
        return "#d8dce8"
    }

    readonly property string typeBadgeText: {
        if (root.timerType === 0) return "STOPWATCH"
        if (root.timerType === 1) return "COUNTDOWN"
        if (root.timerType === 2) return "TARGET"
        return "CLOCK"
    }

    readonly property string displayTimeText: {
        if (root.currentString !== "") return root.currentString
        if (root.timerType === 2) return Qt.formatTime(model.targetTime, "hh:mm:ss AP")
        if (root.timerType === 1) return formatDuration(model.durationMs)
        return "00:00:00"
    }

    function pad2(n) {
        let v = Math.max(0, Math.floor(n))
        return v < 10 ? ("0" + v) : ("" + v)
    }

    function formatDuration(ms) {
        let totalSecs = Math.max(0, Math.floor(ms / 1000))
        let h = Math.floor(totalSecs / 3600)
        let m = Math.floor((totalSecs % 3600) / 60)
        let s = totalSecs % 60
        if (h > 0) return pad2(h) + ":" + pad2(m) + ":" + pad2(s)
        return pad2(m) + ":" + pad2(s)
    }

    function openEditMode() {
        root.uiState = 2
    }

    Component.onCompleted: {
        if (root.timerName === "New Timer") {
            openEditMode()
        }
    }

    // Left 3px colored tally bar
    Rectangle {
        width: 3
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 1
        topLeftRadius: 7
        bottomLeftRadius: 7
        color: root.uiState === 2 ? palette.highlight : root.accentStatusColor
    }

    // Reusable compact studio switch for Clock settings
    component CompactSwitch: Switch {
        id: csw
        padding: 0
        focusPolicy: Qt.NoFocus
        indicator: Rectangle {
            implicitWidth: 34
            implicitHeight: 18
            radius: 9
            color: csw.checked ? palette.highlight : "#3a3a44"
            Rectangle {
                x: csw.checked ? parent.width - width - 2 : 2
                y: 2
                width: 14
                height: 14
                radius: 7
                color: "#ffffff"
                Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
            }
        }
    }

    ColumnLayout {
        id: mainLayout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 11
        anchors.rightMargin: 9
        anchors.topMargin: 8
        spacing: 7

        // ==========================================
        // MINIMIZED STATE (uiState === 0)
        // ==========================================
        ColumnLayout {
            visible: root.uiState === 0
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Item {
                    width: 16
                    height: 22

                    Image {
                        anchors.centerIn: parent
                        source: "qrc:/fohmedia/icons/grip-vertical.svg"
                        sourceSize: Qt.size(13, 13)
                        width: 13; height: 13
                        opacity: dragAreaMin.dragging ? 1.0 : 0.45
                    }

                    MouseArea {
                        id: dragAreaMin
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        preventStealing: true

                        property int globalStartY: 0
                        property int originalIndex: -1
                        property bool dragging: false

                        onPressed: (mouse) => {
                            globalStartY = mapToItem(null, mouse.x, mouse.y).y
                            originalIndex = root.timerIndex
                            dragging = false
                        }
                        onPositionChanged: (mouse) => {
                            let currentGlobalY = mapToItem(null, mouse.x, mouse.y).y
                            let offset = currentGlobalY - globalStartY
                            if (!dragging && Math.abs(offset) > 5) dragging = true
                            if (dragging) {
                                let delta = Math.round(offset / root.height)
                                let targetIndex = Math.max(0, Math.min(originalIndex + delta, AppContext.timerManager.rowCount() - 1))
                                if (targetIndex !== originalIndex) {
                                    let diffY = (targetIndex - originalIndex) * root.height
                                    AppContext.timerManager.moveTimer(originalIndex, targetIndex)
                                    globalStartY += diffY
                                    originalIndex = targetIndex
                                    offset = currentGlobalY - globalStartY
                                }
                                visualTranslate.y = offset
                            }
                        }
                        onReleased: { visualTranslate.y = 0; dragging = false }
                        onCanceled: { visualTranslate.y = 0; dragging = false }
                    }
                }

                Label {
                    text: root.timerName
                    font.pixelSize: 13
                    font.bold: true
                    color: "#e6e8f0"
                    Layout.fillWidth: true
                    elide: Text.ElideRight

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.uiState = 1
                    }
                }

                // Quick 1-click Play / Pause right from minimized card!
                FohIconButton {
                    visible: root.timerType !== 3
                    iconName: root.timerState === 1 ? "pause" : "play"
                    iconSize: 13
                    implicitWidth: 24
                    implicitHeight: 24
                    normalColor: root.timerState === 1 ? "#4ade80" : "#b4b6c2"
                    hoverColor: root.timerState === 1 ? "#86efac" : "#ffffff"
                    tooltipText: root.timerState === 1 ? "Pause Timer" : "Start Timer"
                    onClicked: {
                        if (root.timerState === 1) AppContext.timerManager.stopTimer(root.timerId)
                        else AppContext.timerManager.startTimer(root.timerId)
                    }
                }

                AbstractButton {
                    id: expandBtn
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitWidth: 24
                    implicitHeight: 24
                    onClicked: root.uiState = 1
                    background: Rectangle {
                        radius: 4
                        color: expandBtn.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    }
                    contentItem: Label {
                        text: "\u25BE"
                        color: expandBtn.hovered ? "#ffffff" : "#8a8c98"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    FohToolTip { visible: parent.hovered; text: "Expand Controls" }
                }
            }

            // Compact Broadcast Timecode Bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                radius: 6
                color: "#121318"
                border.color: (root.isNegative || root.timerState === 2)
                              ? Qt.rgba(0.94, 0.27, 0.27, 0.5)
                              : "#252730"
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    RowLayout {
                        spacing: 5
                        Rectangle {
                            width: 6; height: 6; radius: 3
                            color: root.accentStatusColor
                        }
                        Label {
                            text: root.typeBadgeText
                            font.pixelSize: 9
                            font.bold: true
                            font.letterSpacing: 0.6
                            color: "#6e7080"
                        }
                    }

                    Label {
                        text: root.uiState === 0 ? root.displayTimeText : ""
                        color: root.readoutColor
                        font.pixelSize: 20
                        font.bold: true
                        font.family: AppContext.fixedFontFamily
                        horizontalAlignment: Text.AlignRight
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.uiState = 1
                }
            }
        }

        // ==========================================
        // CONTROL STATE (uiState === 1)
        // ==========================================
        ColumnLayout {
            visible: root.uiState === 1
            Layout.fillWidth: true
            spacing: 7

            // Clean Header (Full room for Timer Name!)
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Item {
                    width: 16
                    height: 22

                    Image {
                        anchors.centerIn: parent
                        source: "qrc:/fohmedia/icons/grip-vertical.svg"
                        sourceSize: Qt.size(13, 13)
                        width: 13; height: 13
                        opacity: dragAreaCtrl.dragging ? 1.0 : 0.45
                    }

                    MouseArea {
                        id: dragAreaCtrl
                        anchors.fill: parent
                        anchors.margins: -6
                        cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        preventStealing: true

                        property int globalStartY: 0
                        property int originalIndex: -1
                        property bool dragging: false

                        onPressed: (mouse) => {
                            globalStartY = mapToItem(null, mouse.x, mouse.y).y
                            originalIndex = root.timerIndex
                            dragging = false
                            dragAreaMin.dragging = false
                        }
                        onPositionChanged: (mouse) => {
                            let currentGlobalY = mapToItem(null, mouse.x, mouse.y).y
                            let offset = currentGlobalY - globalStartY
                            if (!dragging && Math.abs(offset) > 5) dragging = true
                            if (dragging) {
                                let delta = Math.round(offset / root.height)
                                let targetIndex = Math.max(0, Math.min(originalIndex + delta, AppContext.timerManager.rowCount() - 1))
                                if (targetIndex !== originalIndex) {
                                    let diffY = (targetIndex - originalIndex) * root.height
                                    AppContext.timerManager.moveTimer(originalIndex, targetIndex)
                                    globalStartY += diffY
                                    originalIndex = targetIndex
                                    offset = currentGlobalY - globalStartY
                                }
                                visualTranslate.y = offset
                            }
                        }
                        onReleased: { visualTranslate.y = 0; dragging = false }
                        onCanceled: { visualTranslate.y = 0; dragging = false }
                    }
                }

                Label {
                    text: root.timerName
                    font.pixelSize: 13
                    font.bold: true
                    color: "#ffffff"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Rectangle {
                    radius: 4
                    color: "#18181f"
                    border.color: "#2e2e38"
                    border.width: 1
                    implicitHeight: 18
                    implicitWidth: ctrlTypeLbl.implicitWidth + 10
                    Label {
                        id: ctrlTypeLbl
                        anchors.centerIn: parent
                        text: root.typeBadgeText
                        font.pixelSize: 8
                        font.bold: true
                        font.letterSpacing: 0.6
                        color: "#8a8c98"
                    }
                }

                AbstractButton {
                    id: collapseBtn
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitWidth: 24
                    implicitHeight: 24
                    onClicked: root.uiState = 0
                    background: Rectangle {
                        radius: 4
                        color: collapseBtn.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                    }
                    contentItem: Label {
                        text: "\u25B4"
                        color: collapseBtn.hovered ? "#ffffff" : "#8a8c98"
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    FohToolTip { visible: parent.hovered; text: "Minimize" }
                }
            }

            // Large Broadcast Readout Stage
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                radius: 6
                color: "#111216"
                border.color: (root.isNegative || root.timerState === 2)
                              ? Qt.rgba(0.94, 0.27, 0.27, 0.6)
                              : (root.timerState === 1 ? Qt.rgba(0.13, 0.77, 0.37, 0.45) : "#282a34")
                border.width: 1

                Label {
                    anchors.centerIn: parent
                    text: root.uiState === 1 ? root.displayTimeText : ""
                    color: root.readoutColor
                    font.pixelSize: 30
                    font.bold: true
                    font.family: AppContext.fixedFontFamily
                }
            }

            // Dedicated Transport & Action Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 5

                // Start / Pause Studio Pill Button (non-Clock)
                AbstractButton {
                    id: startPauseBtn
                    visible: root.timerType !== 3
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitHeight: 28
                    implicitWidth: spRow.implicitWidth + 18
                    readonly property bool running: root.timerState === 1
                    onClicked: {
                        if (running) AppContext.timerManager.stopTimer(root.timerId)
                        else AppContext.timerManager.startTimer(root.timerId)
                    }

                    background: Rectangle {
                        radius: 5
                        color: startPauseBtn.running
                               ? (startPauseBtn.hovered ? Qt.rgba(0.96, 0.62, 0.04, 0.28) : Qt.rgba(0.96, 0.62, 0.04, 0.18))
                               : (startPauseBtn.hovered ? Qt.rgba(0.13, 0.77, 0.37, 0.28) : Qt.rgba(0.13, 0.77, 0.37, 0.16))
                        border.color: startPauseBtn.running ? "#f59e0b" : "#22c55e"
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: 100 } }
                    }

                    contentItem: Item {
                        RowLayout {
                            id: spRow
                            anchors.centerIn: parent
                            spacing: 6
                            Image {
                                source: startPauseBtn.running ? "qrc:/fohmedia/icons/pause.svg" : "qrc:/fohmedia/icons/play.svg"
                                sourceSize: Qt.size(13, 13)
                                width: 13; height: 13
                            }
                            Label {
                                text: startPauseBtn.running ? "Pause" : "Start"
                                font.pixelSize: 11
                                font.bold: true
                                color: startPauseBtn.running ? "#fef3c7" : "#dcfce7"
                            }
                        }
                    }
                }

                // Reset Timer
                FohIconButton {
                    visible: root.timerType !== 3
                    iconName: "reset"
                    iconSize: 15
                    implicitWidth: 28
                    implicitHeight: 28
                    tooltipText: "Reset Timer"
                    onClicked: AppContext.timerManager.resetTimer(root.timerId)
                }

                Item { Layout.fillWidth: true }

                // Edit Timer
                FohIconButton {
                    iconName: "square-pen"
                    iconSize: 15
                    implicitWidth: 28
                    implicitHeight: 28
                    tooltipText: "Edit Timer"
                    onClicked: root.openEditMode()
                }

                // Delete Timer
                FohIconButton {
                    iconName: "trash"
                    iconSize: 15
                    implicitWidth: 28
                    implicitHeight: 28
                    destructive: true
                    tooltipText: "Delete Timer"
                    onClicked: root.deleteRequested(root.timerId, root.timerName)
                }
            }
        }

        // ==========================================
        // EDIT STATE (uiState === 2) — Lazy-loaded only while editing!
        // ==========================================
        Loader {
            id: editStateLoader
            active: root.uiState === 2
            visible: active
            Layout.fillWidth: true
            sourceComponent: editStateComponent
        }
    }

    Component {
        id: editStateComponent
        ColumnLayout {
            id: editRoot
            spacing: 9

            property int editType: 0
            property int editDurHours: 0
            property int editDurMins: 5
            property int editDurSecs: 0
            property int editTargetHour12: 10
            property int editTargetMin: 0
            property int editTargetSec: 0
            property bool editTargetPM: false

            function setDurationSeconds(totalSecs) {
                let clamped = Math.max(0, Math.min(86399, Math.round(totalSecs)))
                editRoot.editDurHours = Math.floor(clamped / 3600)
                editRoot.editDurMins = Math.floor((clamped % 3600) / 60)
                editRoot.editDurSecs = clamped % 60
                syncDurationFields()
            }

            function nudgeDurationSeconds(deltaSecs) {
                let cur = editRoot.editDurHours * 3600 + editRoot.editDurMins * 60 + editRoot.editDurSecs
                setDurationSeconds(cur + deltaSecs)
            }

            function syncDurationFields() {
                durHrField.text = root.pad2(editRoot.editDurHours)
                durMinField.text = root.pad2(editRoot.editDurMins)
                durSecField.text = root.pad2(editRoot.editDurSecs)
            }

            function setTargetFromDate(d) {
                let h24 = d.getHours()
                editRoot.editTargetPM = (h24 >= 12)
                let h12 = h24 % 12
                editRoot.editTargetHour12 = (h12 === 0) ? 12 : h12
                editRoot.editTargetMin = d.getMinutes()
                editRoot.editTargetSec = d.getSeconds()
                syncTargetFields()
            }

            function syncTargetFields() {
                tgtHrField.text = root.pad2(editRoot.editTargetHour12)
                tgtMinField.text = root.pad2(editRoot.editTargetMin)
                tgtSecField.text = root.pad2(editRoot.editTargetSec)
            }

            function snapTargetNextInterval(intervalMins) {
                let now = new Date()
                let totalMins = now.getHours() * 60 + now.getMinutes()
                let nextBucket = (Math.floor(totalMins / intervalMins) + 1) * intervalMins
                let d = new Date(now.getTime())
                d.setHours(Math.floor(nextBucket / 60) % 24)
                d.setMinutes(nextBucket % 60)
                d.setSeconds(0)
                setTargetFromDate(d)
            }

            function snapTargetRelativeMins(addMins) {
                let d = new Date(Date.now() + addMins * 60000)
                d.setSeconds(0)
                setTargetFromDate(d)
            }

            function commitEdit() {
                let trimmedName = nameField.text.trim()
                if (trimmedName === "") trimmedName = root.timerName

                if (editRoot.editType === 3) {
                    AppContext.timerManager.updateClock(
                        root.timerId,
                        trimmedName,
                        tzField.editText || tzField.currentText,
                        is24Toggle.checked,
                        dstToggle.checked,
                        formatCombo.editText || formatCombo.currentText
                    )
                } else {
                    let duration = 0
                    let targetTime = new Date()

                    if (editRoot.editType === 1) {
                        let h = Math.max(0, Math.min(23, parseInt(durHrField.text) || 0))
                        let m = Math.max(0, Math.min(59, parseInt(durMinField.text) || 0))
                        let s = Math.max(0, Math.min(59, parseInt(durSecField.text) || 0))
                        duration = (h * 3600 + m * 60 + s) * 1000
                    } else if (editRoot.editType === 2) {
                        let h12 = Math.max(1, Math.min(12, parseInt(tgtHrField.text) || 12))
                        let m = Math.max(0, Math.min(59, parseInt(tgtMinField.text) || 0))
                        let s = Math.max(0, Math.min(59, parseInt(tgtSecField.text) || 0))
                        let h24 = h12
                        if (editRoot.editTargetPM && h12 < 12) h24 = h12 + 12
                        if (!editRoot.editTargetPM && h12 === 12) h24 = 0
                        targetTime.setHours(h24)
                        targetTime.setMinutes(m)
                        targetTime.setSeconds(s)
                    }

                    AppContext.timerManager.updateTimer(
                        root.timerId,
                        trimmedName,
                        editRoot.editType,
                        duration,
                        targetTime
                    )
                }
                root.uiState = 1
            }

            Component.onCompleted: {
                nameField.text = root.timerName
                editRoot.editType = root.timerType

                if (root.timerType === 1) {
                    setDurationSeconds(Math.floor(model.durationMs / 1000))
                } else {
                    setDurationSeconds(300) // Sensible 5m default if user switches to Countdown
                }

                if (root.timerType === 2 && model.targetTime) {
                    setTargetFromDate(model.targetTime)
                } else {
                    snapTargetNextInterval(30) // Sensible upcoming half-hour if user switches to Target Time
                }

                if (root.timerType === 3) {
                    let tzIdx = tzField.find(model.timezone)
                    if (tzIdx >= 0) tzField.currentIndex = tzIdx
                    else tzField.editText = model.timezone
                    is24Toggle.checked = model.is24Hour
                    dstToggle.checked = model.applyDST
                    let fmtIdx = formatCombo.find(model.formatString)
                    if (fmtIdx >= 0) formatCombo.currentIndex = fmtIdx
                    else formatCombo.editText = model.formatString
                }

                if (root.timerName === "New Timer") {
                    Qt.callLater(function() {
                        if (nameField) {
                            nameField.forceActiveFocus()
                            nameField.selectAll()
                        }
                    })
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: "CONFIGURE TIMER"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: palette.highlight
                    Layout.fillWidth: true
                }
                FohIconButton {
                    iconName: "close"
                    iconSize: 12
                    implicitWidth: 24
                    implicitHeight: 24
                    tooltipText: "Cancel"
                    onClicked: root.uiState = 1
                }
            }

            TextField {
                id: nameField
                Layout.fillWidth: true
                placeholderText: "Timer Name"
                font.bold: true
                onAccepted: editRoot.commitEdit()
            }

            // 2x2 Segmented Timer Type Chips
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 5
                rowSpacing: 5

                Repeater {
                    model: [
                        { id: 0, label: "Stopwatch" },
                        { id: 1, label: "Countdown" },
                        { id: 2, label: "Target Time" },
                        { id: 3, label: "Clock" }
                    ]
                    delegate: AbstractButton {
                        id: typeChip
                        Layout.fillWidth: true
                        implicitHeight: 26
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        readonly property bool active: editRoot.editType === modelData.id
                        onClicked: editRoot.editType = modelData.id

                        background: Rectangle {
                            radius: 5
                            color: typeChip.active
                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.20)
                                   : (typeChip.hovered ? "#2c2c36" : "#18181d")
                            border.color: typeChip.active ? palette.highlight : "#32323c"
                            border.width: 1
                        }
                        contentItem: Label {
                            text: modelData.label
                            font.pixelSize: 11
                            font.bold: typeChip.active
                            color: typeChip.active ? "#ffffff" : "#a4a6b4"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // ── COUNTDOWN DURATION (Direct HH:MM:SS + Presets + Nudge) ───────
            ColumnLayout {
                visible: editRoot.editType === 1
                Layout.fillWidth: true
                spacing: 8

                // Direct Keyboard HH : MM : SS Boxes
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 58
                    radius: 6
                    color: "#131419"
                    border.color: "#2b2d38"
                    border.width: 1

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 6

                        // Hours
                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: durHrField
                                implicitWidth: 50
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 18
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 0; top: 23 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editDurHours = Math.max(0, Math.min(23, parseInt(text) || 0))
                                onEditingFinished: text = root.pad2(editRoot.editDurHours)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        editRoot.nudgeDurationSeconds(ev.angleDelta.y > 0 ? 3600 : -3600)
                                    }
                                }
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "HRS"
                                font.pixelSize: 8
                                font.bold: true
                                color: "#6e7080"
                            }
                        }

                        Label {
                            text: ":"
                            font.pixelSize: 20
                            font.bold: true
                            color: "#6e7080"
                            Layout.bottomMargin: 12
                        }

                        // Minutes
                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: durMinField
                                implicitWidth: 50
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 18
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 0; top: 59 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editDurMins = Math.max(0, Math.min(59, parseInt(text) || 0))
                                onEditingFinished: text = root.pad2(editRoot.editDurMins)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        editRoot.nudgeDurationSeconds(ev.angleDelta.y > 0 ? 60 : -60)
                                    }
                                }
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "MIN"
                                font.pixelSize: 8
                                font.bold: true
                                color: "#6e7080"
                            }
                        }

                        Label {
                            text: ":"
                            font.pixelSize: 20
                            font.bold: true
                            color: "#6e7080"
                            Layout.bottomMargin: 12
                        }

                        // Seconds
                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: durSecField
                                implicitWidth: 50
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 18
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 0; top: 59 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editDurSecs = Math.max(0, Math.min(59, parseInt(text) || 0))
                                onEditingFinished: text = root.pad2(editRoot.editDurSecs)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        editRoot.nudgeDurationSeconds(ev.angleDelta.y > 0 ? 1 : -1)
                                    }
                                }
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "SEC"
                                font.pixelSize: 8
                                font.bold: true
                                color: "#6e7080"
                            }
                        }
                    }
                }

                // 1-Click Production Presets
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: [
                            { label: "5m",  secs: 300 },
                            { label: "10m", secs: 600 },
                            { label: "15m", secs: 900 },
                            { label: "20m", secs: 1200 },
                            { label: "30m", secs: 1800 },
                            { label: "45m", secs: 2700 },
                            { label: "60m", secs: 3600 }
                        ]
                        delegate: AbstractButton {
                            id: durPresetChip
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            implicitHeight: 24
                            implicitWidth: 38
                            readonly property bool active: (editRoot.editDurHours * 3600 + editRoot.editDurMins * 60 + editRoot.editDurSecs) === modelData.secs
                            onClicked: editRoot.setDurationSeconds(modelData.secs)
                            background: Rectangle {
                                radius: 4
                                color: durPresetChip.active
                                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.20)
                                       : (durPresetChip.hovered ? "#2c2c36" : "#18181d")
                                border.color: durPresetChip.active ? palette.highlight : "#30303a"
                                border.width: 1
                            }
                            contentItem: Label {
                                text: modelData.label
                                font.pixelSize: 10
                                font.family: AppContext.fixedFontFamily
                                font.bold: durPresetChip.active
                                color: durPresetChip.active ? "#ffffff" : "#a8aab8"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                // Quick Nudge Row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: [
                            { label: "-5m", delta: -300 },
                            { label: "-1m", delta: -60 },
                            { label: "+1m", delta: 60 },
                            { label: "+5m", delta: 300 }
                        ]
                        delegate: AbstractButton {
                            id: nudgeBtn
                            Layout.fillWidth: true
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            implicitHeight: 24
                            onClicked: editRoot.nudgeDurationSeconds(modelData.delta)
                            background: Rectangle {
                                radius: 4
                                color: nudgeBtn.down ? "#343440" : (nudgeBtn.hovered ? "#2a2a34" : "#18181d")
                                border.color: "#2e2e38"
                                border.width: 1
                            }
                            contentItem: Label {
                                text: modelData.label
                                font.pixelSize: 10
                                font.family: AppContext.fixedFontFamily
                                color: "#c2c4d0"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }

            // ── COUNTDOWN TO TARGET TIME (Direct HH:MM:SS + AM/PM + Smart Snap) ──
            ColumnLayout {
                visible: editRoot.editType === 2
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 58
                    radius: 6
                    color: "#131419"
                    border.color: "#2b2d38"
                    border.width: 1

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 5

                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: tgtHrField
                                implicitWidth: 44
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 17
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 1; top: 12 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editTargetHour12 = Math.max(1, Math.min(12, parseInt(text) || 12))
                                onEditingFinished: text = root.pad2(editRoot.editTargetHour12)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        let next = editRoot.editTargetHour12 + (ev.angleDelta.y > 0 ? 1 : -1)
                                        if (next > 12) next = 1
                                        if (next < 1) next = 12
                                        editRoot.editTargetHour12 = next
                                        editRoot.syncTargetFields()
                                    }
                                }
                            }
                            Label { Layout.alignment: Qt.AlignHCenter; text: "HR"; font.pixelSize: 8; font.bold: true; color: "#6e7080" }
                        }

                        Label { text: ":"; font.pixelSize: 18; font.bold: true; color: "#6e7080"; Layout.bottomMargin: 12 }

                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: tgtMinField
                                implicitWidth: 44
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 17
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 0; top: 59 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editTargetMin = Math.max(0, Math.min(59, parseInt(text) || 0))
                                onEditingFinished: text = root.pad2(editRoot.editTargetMin)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        editRoot.editTargetMin = (editRoot.editTargetMin + (ev.angleDelta.y > 0 ? 1 : 59)) % 60
                                        editRoot.syncTargetFields()
                                    }
                                }
                            }
                            Label { Layout.alignment: Qt.AlignHCenter; text: "MIN"; font.pixelSize: 8; font.bold: true; color: "#6e7080" }
                        }

                        Label { text: ":"; font.pixelSize: 18; font.bold: true; color: "#6e7080"; Layout.bottomMargin: 12 }

                        ColumnLayout {
                            spacing: 2
                            TextField {
                                id: tgtSecField
                                implicitWidth: 44
                                implicitHeight: 34
                                horizontalAlignment: Text.AlignHCenter
                                font.family: AppContext.fixedFontFamily
                                font.pixelSize: 17
                                font.bold: true
                                selectByMouse: true
                                validator: IntValidator { bottom: 0; top: 59 }
                                onActiveFocusChanged: if (activeFocus) selectAll()
                                onTextEdited: editRoot.editTargetSec = Math.max(0, Math.min(59, parseInt(text) || 0))
                                onEditingFinished: text = root.pad2(editRoot.editTargetSec)
                                onAccepted: editRoot.commitEdit()
                                WheelHandler {
                                    onWheel: (ev) => {
                                        editRoot.editTargetSec = (editRoot.editTargetSec + (ev.angleDelta.y > 0 ? 1 : 59)) % 60
                                        editRoot.syncTargetFields()
                                    }
                                }
                            }
                            Label { Layout.alignment: Qt.AlignHCenter; text: "SEC"; font.pixelSize: 8; font.bold: true; color: "#6e7080" }
                        }

                        // AM / PM Toggle Stack
                        ColumnLayout {
                            spacing: 3
                            Layout.leftMargin: 4
                            Layout.bottomMargin: 10

                            AbstractButton {
                                id: amBtn
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                implicitWidth: 36
                                implicitHeight: 17
                                readonly property bool active: !editRoot.editTargetPM
                                onClicked: editRoot.editTargetPM = false
                                background: Rectangle {
                                    radius: 3
                                    color: amBtn.active ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.24) : "#1c1d24"
                                    border.color: amBtn.active ? palette.highlight : "#30323e"
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: "AM"
                                    font.pixelSize: 9
                                    font.bold: amBtn.active
                                    color: amBtn.active ? "#ffffff" : "#808290"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }

                            AbstractButton {
                                id: pmBtn
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                implicitWidth: 36
                                implicitHeight: 17
                                readonly property bool active: editRoot.editTargetPM
                                onClicked: editRoot.editTargetPM = true
                                background: Rectangle {
                                    radius: 3
                                    color: pmBtn.active ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.24) : "#1c1d24"
                                    border.color: pmBtn.active ? palette.highlight : "#30323e"
                                    border.width: 1
                                }
                                contentItem: Label {
                                    text: "PM"
                                    font.pixelSize: 9
                                    font.bold: pmBtn.active
                                    color: pmBtn.active ? "#ffffff" : "#808290"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }
                }

                // Smart Live Booth Snap Buttons
                Flow {
                    Layout.fillWidth: true
                    spacing: 4

                    Repeater {
                        model: [
                            { label: "Next :00", kind: "snap", val: 60 },
                            { label: "Next :30", kind: "snap", val: 30 },
                            { label: "+5m",      kind: "rel",  val: 5 },
                            { label: "+10m",     kind: "rel",  val: 10 },
                            { label: "+15m",     kind: "rel",  val: 15 }
                        ]
                        delegate: AbstractButton {
                            id: snapChip
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            implicitHeight: 24
                            implicitWidth: snapChipLbl.implicitWidth + 12
                            onClicked: {
                                if (modelData.kind === "snap") editRoot.snapTargetNextInterval(modelData.val)
                                else editRoot.snapTargetRelativeMins(modelData.val)
                            }
                            background: Rectangle {
                                radius: 4
                                color: snapChip.down ? "#343440" : (snapChip.hovered ? "#2a2a34" : "#18181d")
                                border.color: snapChip.hovered ? palette.highlight : "#30303a"
                                border.width: 1
                            }
                            contentItem: Label {
                                id: snapChipLbl
                                text: modelData.label
                                font.pixelSize: 10
                                font.family: AppContext.fixedFontFamily
                                color: "#c8cad6"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }

            // ── CLOCK SETTINGS ───────────────────────────────────────────────
            GridLayout {
                visible: editRoot.editType === 3
                columns: 2
                rowSpacing: 8
                columnSpacing: 10
                Layout.fillWidth: true

                Label { text: "Timezone"; font.pixelSize: 11; color: "#9a9ca8" }
                ComboBox {
                    id: tzField
                    Layout.fillWidth: true
                    model: ["Local", "UTC", "America/New_York", "America/Chicago", "America/Denver", "America/Los_Angeles", "Europe/London"]
                    editable: true
                }

                Label { text: "24-Hour Time"; font.pixelSize: 11; color: "#9a9ca8" }
                CompactSwitch { id: is24Toggle }

                Label { text: "Apply DST"; font.pixelSize: 11; color: "#9a9ca8" }
                CompactSwitch { id: dstToggle; checked: true }

                Label { text: "Format"; font.pixelSize: 11; color: "#9a9ca8" }
                ComboBox {
                    id: formatCombo
                    Layout.fillWidth: true
                    model: ["hh:mm:ss AP", "hh:mm AP", "HH:mm:ss", "HH:mm"]
                    editable: true
                }
            }

            // ── SAVE / CANCEL ACTION ROW ─────────────────────────────────────
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 6

                Item { Layout.fillWidth: true }

                AbstractButton {
                    id: cancelEditBtn
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitHeight: 28
                    implicitWidth: 66
                    onClicked: root.uiState = 1
                    background: Rectangle {
                        radius: 5
                        color: cancelEditBtn.hovered ? "#2c2c36" : "#18181d"
                        border.color: "#32323c"
                        border.width: 1
                    }
                    contentItem: Label {
                        text: "Cancel"
                        font.pixelSize: 11
                        color: "#b4b6c2"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                AbstractButton {
                    id: saveEditBtn
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitHeight: 28
                    implicitWidth: 68
                    onClicked: editRoot.commitEdit()
                    background: Rectangle {
                        radius: 5
                        color: saveEditBtn.down
                               ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.36)
                               : (saveEditBtn.hovered
                                  ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.28)
                                  : Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18))
                        border.color: palette.highlight
                        border.width: 1
                    }
                    contentItem: Label {
                        text: "Save"
                        font.pixelSize: 11
                        font.bold: true
                        color: "#ffffff"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}

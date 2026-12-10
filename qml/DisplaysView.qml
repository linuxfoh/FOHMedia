import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import fohmedia

Item {
    id: root

    Dialog {
        id: newScreenDialog
        title: "New Display Screen"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        modal: true
        padding: 24
        
        ColumnLayout {
            spacing: 12
            Label { text: "Screen Name:" }
            TextField {
                id: newScreenField
                Layout.fillWidth: true
                onAccepted: newScreenDialog.accept()
            }
        }
        
        onAccepted: {
            if (newScreenField.text.trim() !== "") {
                AppContext.screenModel.addScreen(newScreenField.text.trim())
                newScreenField.text = ""
            }
        }
        onOpened: {
            newScreenField.forceActiveFocus()
        }
    }

    Dialog {
        id: deleteScreenDialog
        title: "Remove Display Screen"
        standardButtons: Dialog.Yes | Dialog.No
        anchors.centerIn: parent
        modal: true
        padding: 24
        property int screenIndex: -1
        property string screenName: ""
        
        Label {
            text: "Are you sure you want to remove the display screen '" + deleteScreenDialog.screenName + "'?"
        }
        
        onAccepted: {
            if (deleteScreenDialog.screenIndex !== -1) {
                AppContext.screenModel.removeScreen(deleteScreenDialog.screenIndex)
            }
        }
    }

    Dialog {
        id: manualChromecastDialog
        title: "Add Chromecast by IP Address"
        standardButtons: Dialog.Ok | Dialog.Cancel
        anchors.centerIn: parent
        modal: true
        padding: 24
        width: 420
        property int screenIndex: -1

        ColumnLayout {
            width: parent.width
            spacing: 12

            Label {
                text: "Use manual IP entry if your Chromecast is on another VLAN without mDNS reflection."
                color: palette.placeholderText
                wrapMode: Text.WordWrap
                font.pixelSize: 11
                Layout.fillWidth: true
            }

            GridLayout {
                columns: 2
                rowSpacing: 10
                columnSpacing: 10
                Layout.fillWidth: true

                Label { text: "IP / Host:" }
                TextField {
                    id: manualHostField
                    Layout.fillWidth: true
                    placeholderText: "e.g. 192.168.1.45"
                    onAccepted: manualChromecastDialog.accept()
                }

                Label { text: "Port:" }
                SpinBox {
                    id: manualPortSpin
                    from: 1
                    to: 65535
                    value: 8009
                    editable: true
                }

                Label { text: "Label:" }
                TextField {
                    id: manualNameField
                    Layout.fillWidth: true
                    placeholderText: "e.g. Stage Left TV (optional)"
                    onAccepted: manualChromecastDialog.accept()
                }
            }
        }

        onOpened: {
            manualHostField.text = ""
            manualPortSpin.value = 8009
            manualNameField.text = ""
            manualHostField.forceActiveFocus()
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

    Component.onCompleted: {
        if (AppContext.chromecastManager) {
            AppContext.chromecastManager.startDiscovery()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20

        RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 600
            
            Label {
                text: "Displays"
                font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 14 : 16
                font.bold: true
                Layout.fillWidth: true
            }
            ToolButton {
                text: "⊕"
                font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 22 : 24
                FohToolTip {

                    visible: parent.hovered

                    text: "Add Screen"

                }
                onClicked: newScreenDialog.open()
            }
        }
        
        Label {
            text: "Configure physical and logical displays for your presentations."
            color: palette.mid
            font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Flow {
                width: parent.width
                spacing: 20
                
                Repeater {
                    model: AppContext.screenModel
                    
                    delegate: GroupBox {
                        id: screenDelegate
                        property var screenModel: model
                        property int screenRowIndex: index
                        width: 600
                    
                        RowLayout {
                            width: parent.width
                            spacing: 20
                            
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Label { text: "Name:" ; Layout.preferredWidth: 80 }
                                    TextField {
                                        Layout.fillWidth: true
                                        text: model.name
                                        enabled: !model.disabled
                                        opacity: model.disabled ? 0.6 : 1.0
                                        onEditingFinished: {
                                            if (text.trim() !== "") {
                                                model.name = text.trim()
                                            } else {
                                                text = model.name
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        spacing: 5
                                        Layout.alignment: Qt.AlignTop
                                        
                                        Switch {
                                            id: disableSwitch
                                            text: "Disable Monitor"
                                            checked: model.disabled
                                            onCheckedChanged: {
                                                if (model.disabled !== checked) {
                                                    model.disabled = checked
                                                    if (checked && !model.presentationDisabled) {
                                                        model.presentationDisabled = true
                                                    }
                                                }
                                            }

                                            indicator: Rectangle {
                                                implicitWidth: 40
                                                implicitHeight: 22
                                                x: disableSwitch.leftPadding
                                                y: parent.height / 2 - height / 2
                                                radius: 11
                                                color: disableSwitch.checked ? palette.highlight : palette.mid
                                                border.color: Qt.darker(color, 1.2)
                                                border.width: 1

                                                Rectangle {
                                                    x: disableSwitch.checked ? parent.width - width - 2 : 2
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
                                                text: disableSwitch.text
                                                font: disableSwitch.font
                                                verticalAlignment: Text.AlignVCenter
                                                leftPadding: disableSwitch.indicator.width + disableSwitch.spacing
                                            }
                                        }

                                        Switch {
                                            id: disablePresentationSwitch
                                            text: "Disable Presentation"
                                            checked: model.presentationDisabled
                                            onCheckedChanged: {
                                                if (model.presentationDisabled !== checked) {
                                                    model.presentationDisabled = checked
                                                    if (!checked && model.disabled) {
                                                        model.disabled = false
                                                    }
                                                }
                                            }

                                            indicator: Rectangle {
                                                implicitWidth: 40
                                                implicitHeight: 22
                                                x: disablePresentationSwitch.leftPadding
                                                y: parent.height / 2 - height / 2
                                                radius: 11
                                                color: disablePresentationSwitch.checked ? palette.highlight : palette.mid
                                                border.color: Qt.darker(color, 1.2)
                                                border.width: 1

                                                Rectangle {
                                                    x: disablePresentationSwitch.checked ? parent.width - width - 2 : 2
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
                                                text: disablePresentationSwitch.text
                                                font: disablePresentationSwitch.font
                                                verticalAlignment: Text.AlignVCenter
                                                leftPadding: disablePresentationSwitch.indicator.width + disablePresentationSwitch.spacing
                                            }
                                        }
                                    }
                                }
                                
                                RowLayout {
                                    Layout.fillWidth: true
                                    opacity: model.disabled ? 0.6 : 1.0
                                    enabled: !model.disabled
                                    Label { text: "Display:" ; Layout.preferredWidth: 80 }
                                    ComboBox {
                                        id: displayCombo
                                        Layout.fillWidth: true
                                        model: AppContext.screenModel.getHardwareDisplays()
                                        
                                        Component.onCompleted: {
                                            currentIndex = AppContext.screenModel.comboIndexForHardwareDisplay(screenDelegate.screenModel.hardwareDisplayIndex)
                                        }
                                        
                                        Connections {
                                            target: screenDelegate.screenModel
                                            function onHardwareDisplayIndexChanged() {
                                                let expected = AppContext.screenModel.comboIndexForHardwareDisplay(screenDelegate.screenModel.hardwareDisplayIndex)
                                                if (displayCombo.currentIndex !== expected) {
                                                    displayCombo.currentIndex = expected
                                                }
                                            }
                                        }
                                        
                                        onActivated: function(cbIndex) {
                                            let hwIndex = AppContext.screenModel.hardwareDisplayForComboIndex(cbIndex)
                                            screenDelegate.screenModel.hardwareDisplayIndex = hwIndex
                                            if (hwIndex >= 0) {
                                                AppContext.screenModel.applyHardwareDisplayGeometry(index, hwIndex)
                                            } else if (hwIndex === -3 || hwIndex === -4 || hwIndex === -5) {
                                                screenDelegate.screenModel.isFullscreen = false
                                                if (hwIndex === -4 && AppContext.chromecastManager) {
                                                    AppContext.chromecastManager.startDiscovery()
                                                }
                                            }
                                        }
                                    }
                                }
                                
                                RowLayout {
                                    Layout.fillWidth: true
                                    opacity: model.disabled ? 0.6 : 1.0
                                    enabled: !model.disabled
                                    Label { text: "Geometry:" ; Layout.preferredWidth: 80 }
                                    SpinBox {
                                        from: 1
                                        to: 99999
                                        value: model.width
                                        editable: true
                                        enabled: model.hardwareDisplayIndex < 0
                                        onValueModified: model.width = value
                                    }
                                    Label { text: "x" }
                                    SpinBox {
                                        from: 1
                                        to: 99999
                                        value: model.height
                                        editable: true
                                        enabled: model.hardwareDisplayIndex < 0
                                        onValueModified: model.height = value
                                    }
                                    
                                    Item { Layout.fillWidth: true } // Spacer
                                    
                                    Switch {
                                        id: fullscreenSwitch
                                        text: "Fullscreen"
                                        checked: model.isFullscreen
                                        visible: model.hardwareDisplayIndex !== -3 && model.hardwareDisplayIndex !== -4 && model.hardwareDisplayIndex !== -5
                                        enabled: model.hardwareDisplayIndex !== -3 && model.hardwareDisplayIndex !== -4 && model.hardwareDisplayIndex !== -5
                                        onCheckedChanged: {
                                            if (model.isFullscreen !== checked) {
                                                model.isFullscreen = checked
                                            }
                                        }

                                        indicator: Rectangle {
                                            implicitWidth: 40
                                            implicitHeight: 22
                                            x: fullscreenSwitch.leftPadding
                                            y: parent.height / 2 - height / 2
                                            radius: 11
                                            color: fullscreenSwitch.checked ? palette.highlight : palette.mid
                                            border.color: Qt.darker(color, 1.2)
                                            border.width: 1

                                            Rectangle {
                                                x: fullscreenSwitch.checked ? parent.width - width - 2 : 2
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
                                            text: fullscreenSwitch.text
                                            font: fullscreenSwitch.font
                                            verticalAlignment: Text.AlignVCenter
                                            leftPadding: fullscreenSwitch.indicator.width + fullscreenSwitch.spacing
                                        }
                                    }

                                    Label {
                                        visible: model.hardwareDisplayIndex === -3
                                        text: "OBS Source: FOHMedia - " + model.name + " (RGBA)"
                                        color: palette.highlight
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 11 : 12
                                    }

                                    Label {
                                        visible: model.hardwareDisplayIndex === -4
                                        text: (model.chromecastTargets ? model.chromecastTargets.length : 0) + " Chromecast(s)"
                                        color: palette.highlight
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 11 : 12
                                    }

                                    Label {
                                        visible: model.hardwareDisplayIndex === -5
                                        text: "Web / Tablet Display"
                                        color: palette.highlight
                                        font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 11 : 12
                                    }
                                }

                                // Optional mirror toggle so any screen (Chromecast, Physical, OBS, Window) can also serve tablets/phones
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: model.hardwareDisplayIndex !== -5
                                    enabled: !model.disabled
                                    opacity: model.disabled ? 0.6 : 1.0

                                    Switch {
                                        id: webMirrorSwitch
                                        text: "Allow Web / Tablet viewers (LAN browser)"
                                        checked: model.webMirrorEnabled
                                        onCheckedChanged: {
                                            if (model.webMirrorEnabled !== checked) {
                                                model.webMirrorEnabled = checked
                                            }
                                        }

                                        indicator: Rectangle {
                                            implicitWidth: 40
                                            implicitHeight: 22
                                            x: webMirrorSwitch.leftPadding
                                            y: parent.height / 2 - height / 2
                                            radius: 11
                                            color: webMirrorSwitch.checked ? palette.highlight : palette.mid
                                            border.color: Qt.darker(color, 1.2)
                                            border.width: 1

                                            Rectangle {
                                                x: webMirrorSwitch.checked ? parent.width - width - 2 : 2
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
                                            text: webMirrorSwitch.text
                                            font: webMirrorSwitch.font
                                            verticalAlignment: Text.AlignVCenter
                                            leftPadding: webMirrorSwitch.indicator.width + webMirrorSwitch.spacing
                                        }
                                    }
                                }

                                // Web / Tablet Display LAN URL & live connected viewer panel
                                ColumnLayout {
                                    id: webDisplayPanel
                                    Layout.fillWidth: true
                                    visible: model.hardwareDisplayIndex === -5 || model.webMirrorEnabled
                                    enabled: !model.disabled
                                    opacity: model.disabled ? 0.6 : 1.0
                                    spacing: 6

                                    property int _wsRev: AppContext.webStageServer ? AppContext.webStageServer.clientRevision : 0
                                    property int viewerCount: {
                                        let _ = _wsRev
                                        return AppContext.webStageServer ? AppContext.webStageServer.connectedClientCount(model.name) : 0
                                    }
                                    property string viewerUrl: {
                                        let _port = AppContext.webStageServer ? AppContext.webStageServer.port : 8090
                                        let _ip = AppContext.webStageServer ? AppContext.webStageServer.primaryLanIp : ""
                                        return AppContext.webStageServer ? AppContext.webStageServer.screenUrl(model.name) : ""
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: palette.mid
                                        opacity: 0.4
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: model.presentationDisabled && !model.disabled && model.hardwareDisplayIndex !== -4
                                        implicitHeight: webPresDisabledLabel.implicitHeight + 12
                                        radius: 4
                                        color: "#2290A4AE"
                                        border.color: "#78909C"
                                        border.width: 1

                                        Label {
                                            id: webPresDisabledLabel
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            text: "Presentation is disabled for this screen — web viewers will wait until \"Disable Presentation\" is turned off."
                                            color: "#CFD8DC"
                                            font.pixelSize: 11
                                            wrapMode: Text.WordWrap
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            width: 10
                                            height: 10
                                            radius: 5
                                            color: {
                                                if (!AppContext.webStageServer || !AppContext.webStageServer.isListening) return "#F44336"
                                                return webDisplayPanel.viewerCount > 0 ? "#4CAF50" : "#888888"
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
                                            font.pixelSize: 11
                                            color: (!AppContext.webStageServer || !AppContext.webStageServer.isListening) ? "#EF5350" : palette.placeholderText
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }

                                        Button {
                                            text: "Identify"
                                            font.pixelSize: 11
                                            enabled: webDisplayPanel.viewerCount > 0
                                            FohToolTip {
                                                visible: parent.hovered
                                                text: "Briefly flash screen name on all connected web/tablet browsers"
                                            }
                                            onClicked: {
                                                if (AppContext.webStageServer) {
                                                    AppContext.webStageServer.identifyScreen(model.name)
                                                }
                                            }
                                        }
                                    }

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

                                        Button {
                                            text: "Copy URL"
                                            font.pixelSize: 11
                                            onClicked: {
                                                if (AppContext.webStageServer) {
                                                    AppContext.webStageServer.copyUrlToClipboard(model.name)
                                                }
                                            }
                                        }
                                    }
                                }

                                // Chromecast target management panel (1-to-many per logical screen)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    visible: model.hardwareDisplayIndex === -4
                                    enabled: !model.disabled
                                    opacity: model.disabled ? 0.6 : 1.0
                                    spacing: 8

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: palette.mid
                                        opacity: 0.4
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: model.presentationDisabled && !model.disabled
                                        implicitHeight: presDisabledWarnLabel.implicitHeight + 12
                                        radius: 4
                                        color: "#2290A4AE"
                                        border.color: "#78909C"
                                        border.width: 1

                                        Label {
                                            id: presDisabledWarnLabel
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            text: "Presentation is disabled for this screen — it will not cast until \"Disable Presentation\" is turned off."
                                            color: "#CFD8DC"
                                            font.pixelSize: 11
                                            wrapMode: Text.WordWrap
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        visible: AppContext.settingsManager.chromecastAppId.trim() === ""
                                        implicitHeight: appIdWarnLabel.implicitHeight + 12
                                        radius: 4
                                        color: "#33FFA000"
                                        border.color: "#FFA000"
                                        border.width: 1

                                        Label {
                                            id: appIdWarnLabel
                                            anchors.fill: parent
                                            anchors.margins: 6
                                            text: "Cast Receiver App ID is not set. Configure it in Settings → Global Settings → Chromecast before presenting."
                                            color: "#FFD54F"
                                            font.pixelSize: 11
                                            wrapMode: Text.WordWrap
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        ComboBox {
                                            id: discoveredCastCombo
                                            Layout.fillWidth: true
                                            model: AppContext.chromecastManager ? AppContext.chromecastManager.discoveryModel.displayLabels : []
                                            displayText: count > 0 ? currentText : "No Chromecasts discovered yet..."
                                        }

                                        Button {
                                            text: "↻"
                                            implicitWidth: 34
                                            FohToolTip {
                                                visible: parent.hovered
                                                text: "Scan network for Chromecast / Google TV devices"
                                            }
                                            onClicked: {
                                                if (AppContext.chromecastManager) {
                                                    AppContext.chromecastManager.refreshDiscovery()
                                                }
                                            }
                                        }

                                        Button {
                                            text: "+ Add"
                                            enabled: discoveredCastCombo.count > 0 && discoveredCastCombo.currentIndex >= 0
                                            onClicked: {
                                                let dev = AppContext.chromecastManager.discoveryModel.deviceAt(discoveredCastCombo.currentIndex)
                                                if (dev && dev.host) {
                                                    AppContext.screenModel.addChromecastTarget(
                                                        index,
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
                                            onClicked: {
                                                manualChromecastDialog.screenIndex = index
                                                manualChromecastDialog.open()
                                            }
                                        }
                                    }

                                    Label {
                                        visible: !model.chromecastTargets || model.chromecastTargets.length === 0
                                        text: "No Chromecast devices assigned to this screen yet."
                                        color: palette.placeholderText
                                        font.pixelSize: 11
                                        font.italic: true
                                    }

                                    Repeater {
                                        model: screenDelegate.screenModel.chromecastTargets ? screenDelegate.screenModel.chromecastTargets : []

                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: targetRow.implicitHeight + 10
                                            radius: 4
                                            color: palette.base
                                            border.color: palette.mid
                                            border.width: 1

                                            property int _rev: AppContext.chromecastManager ? AppContext.chromecastManager.statusRevision : 0
                                            property var devStatus: {
                                                let _ = _rev
                                                return AppContext.chromecastManager
                                                    ? AppContext.chromecastManager.getDeviceStatus(modelData.host, modelData.port)
                                                    : ({ state: 0, label: "Disconnected", rttMs: -1, error: "" })
                                            }

                                            RowLayout {
                                                id: targetRow
                                                anchors.fill: parent
                                                anchors.margins: 6
                                                spacing: 8

                                                Rectangle {
                                                    width: 10
                                                    height: 10
                                                    radius: 5
                                                    color: {
                                                        let st = devStatus.state || 0
                                                        if (st === 5) return "#4CAF50"      // Ready
                                                        if (st >= 1 && st <= 4) return "#FFC107" // Connecting / Syncing
                                                        if (st === 6) return "#F44336"      // Error
                                                        return "#888888"                    // Disconnected
                                                    }
                                                }

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 1

                                                    Label {
                                                        text: (modelData.name || modelData.host) + (modelData.isManual ? " [Manual]" : "")
                                                        font.bold: true
                                                        font.pixelSize: 12
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }

                                                    Label {
                                                        text: modelData.host + ":" + (modelData.port || 8009) + " • " + (devStatus.label || "Disconnected")
                                                        font.pixelSize: 11
                                                        color: (devStatus.state === 6) ? "#EF5350" : palette.placeholderText
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }
                                                }

                                                Button {
                                                    text: "Identify"
                                                    font.pixelSize: 11
                                                    FohToolTip {
                                                        visible: parent.hovered
                                                        text: "Briefly flash screen & device name on this TV"
                                                    }
                                                    onClicked: {
                                                        if (AppContext.chromecastManager) {
                                                            AppContext.chromecastManager.identifyDevice(
                                                                screenDelegate.screenModel.name,
                                                                modelData.name || modelData.host,
                                                                modelData.host,
                                                                modelData.port || 8009
                                                            )
                                                        }
                                                    }
                                                }

                                                ToolButton {
                                                    text: "✕"
                                                    font.pixelSize: 12
                                                    FohToolTip {
                                                        visible: parent.hovered
                                                        text: "Remove Chromecast from this screen"
                                                    }
                                                    onClicked: {
                                                        AppContext.screenModel.removeChromecastTarget(screenDelegate.screenRowIndex, index)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                            
                            ToolButton {
                                text: "❌"
                                FohToolTip {

                                    visible: parent.hovered

                                    text: "Remove Screen"

                                }
                                enabled: !model.isLocked
                                Layout.alignment: Qt.AlignTop
                                onClicked: {
                                    deleteScreenDialog.screenIndex = index
                                    deleteScreenDialog.screenName = model.name
                                    deleteScreenDialog.open()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

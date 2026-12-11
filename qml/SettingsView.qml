import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: root

    ColorDialog {
        id: introColorDialog
        title: "Select Intro Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.introComponentColor = selectedColor
    }
    ColorDialog {
        id: verseColorDialog
        title: "Select Verse Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.verseComponentColor = selectedColor
    }
    ColorDialog {
        id: prechorusColorDialog
        title: "Select PreChorus Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.prechorusComponentColor = selectedColor
    }
    ColorDialog {
        id: chorusColorDialog
        title: "Select Chorus Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.chorusComponentColor = selectedColor
    }
    ColorDialog {
        id: bridgeColorDialog
        title: "Select Bridge Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.bridgeComponentColor = selectedColor
    }
    ColorDialog {
        id: tagColorDialog
        title: "Select Tag Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.tagComponentColor = selectedColor
    }
    ColorDialog {
        id: interludeColorDialog
        title: "Select Interlude Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.interludeComponentColor = selectedColor
    }
    ColorDialog {
        id: refrainColorDialog
        title: "Select Refrain Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.refrainComponentColor = selectedColor
    }
    ColorDialog {
        id: instrumentalColorDialog
        title: "Select Instrumental Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.instrumentalComponentColor = selectedColor
    }
    ColorDialog {
        id: vampColorDialog
        title: "Select Vamp Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.vampComponentColor = selectedColor
    }
    ColorDialog {
        id: turnaroundColorDialog
        title: "Select Turnaround Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.turnaroundComponentColor = selectedColor
    }
    ColorDialog {
        id: passthroughColorDialog
        title: "Select Passthrough Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.passthroughComponentColor = selectedColor
    }
    ColorDialog {
        id: endingColorDialog
        title: "Select Ending Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.endingComponentColor = selectedColor
    }
    ColorDialog {
        id: outroColorDialog
        title: "Select Outro Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.outroComponentColor = selectedColor
    }
    ColorDialog {
        id: blankColorDialog
        title: "Select Blank Component Color"
        options: ColorDialog.ShowAlphaChannel
        onAccepted: AppContext.settingsManager.blankComponentColor = selectedColor
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 15

        TabBar {
            id: tabBar
            Layout.fillWidth: true

            TabButton {
                text: qsTr("Global Settings")
                width: implicitWidth
                leftPadding: 25
                rightPadding: 25
                topPadding: 12
                bottomPadding: 12
            }
            TabButton {
                text: qsTr("Lyrics Settings")
                width: implicitWidth
                leftPadding: 25
                rightPadding: 25
                topPadding: 12
                bottomPadding: 12
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabBar.currentIndex

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                ColumnLayout {
                    width: Math.min(parent.width * 0.9, 800)
                    Layout.alignment: Qt.AlignTop | Qt.AlignLeft
                    spacing: 20

        Label {
            text: "Transitions";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
        }

        GroupBox {
            Layout.fillWidth: true

            GridLayout {
                columns: 2
                rowSpacing: 15
                columnSpacing: 20
                anchors.fill: parent

                Label {
                    text: "Default Transition Type:"
                }

                ComboBox {
                    id: transitionTypeCombo
                    Layout.fillWidth: true
                    model: ["Cut", "Dissolve", "Fade", "Slide Left", "Slide Right", "Slide Up", "Slide Down"]
                    currentIndex: {
                        let idx = model.indexOf(AppContext.settingsManager.transitionType)
                        return idx >= 0 ? idx : 0
                    }

                    onActivated: {
                        AppContext.settingsManager.selectTransitionType(currentValue)
                    }
                }

                Label {
                    text: "Transition Duration (ms):"
                }

                RowLayout {
                    Layout.fillWidth: true

                    Slider {
                        id: transitionDurationSlider
                        Layout.fillWidth: true
                        from: 0
                        to: 3000
                        stepSize: 100
                        value: AppContext.settingsManager.transitionDurationMs

                        onMoved: {
                            AppContext.settingsManager.transitionDurationMs = Math.round(value)
                        }
                    }

                    Label {
                        text: Math.round(transitionDurationSlider.value) + " ms"
                        Layout.minimumWidth: 60
                    }
                }
            }
        }

        Label {
            text: "Performance";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
            bottomPadding: 0
        }

        GroupBox {
            padding: 0
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent

                Switch {
                    id: disableHWVideoDecodeSwitch
                    text: "Disable Hardware Video Decoding (Requires Restart)"
                    leftPadding: 10
                    checked: AppContext.settingsManager.disableHwVideo
                    onCheckedChanged: {
                        if (AppContext.settingsManager.disableHwVideo !== checked) {
                            AppContext.settingsManager.disableHwVideo = checked
                        }
                    }

                    indicator: Rectangle {
                        implicitWidth: 40
                        implicitHeight: 22
                        x: disableHWVideoDecodeSwitch.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 11
                        color: disableHWVideoDecodeSwitch.checked ? palette.highlight : palette.mid
                        border.color: Qt.darker(color, 1.2)
                        border.width: 1

                        Rectangle {
                            x: disableHWVideoDecodeSwitch.checked ? parent.width - width - 2 : 2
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
                        text: disableHWVideoDecodeSwitch.text
                        font: disableHWVideoDecodeSwitch.font
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: disableHWVideoDecodeSwitch.indicator.width + disableHWVideoDecodeSwitch.spacing
                    }
                }

                Switch {
                    id: disableSplashSwitch
                    text: "Disable Splash Screen"
                    leftPadding: 10
                    checked: AppContext.settingsManager.disableSplash
                    onCheckedChanged: {
                        if (AppContext.settingsManager.disableSplash !== checked) {
                            AppContext.settingsManager.disableSplash = checked
                        }
                    }

                    indicator: Rectangle {
                        implicitWidth: 40
                        implicitHeight: 22
                        x: disableSplashSwitch.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 11
                        color: disableSplashSwitch.checked ? palette.highlight : palette.mid
                        border.color: Qt.darker(color, 1.2)
                        border.width: 1

                        Rectangle {
                            x: disableSplashSwitch.checked ? parent.width - width - 2 : 2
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
                        text: disableSplashSwitch.text
                        font: disableSplashSwitch.font
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: disableSplashSwitch.indicator.width + disableSplashSwitch.spacing
                    }
                }

                Switch {
                    id: hidePointerSwitch
                    text: "Hide Pointer"
                    leftPadding: 10
                    checked: AppContext.settingsManager.hidePointer
                    onCheckedChanged: {
                        if (AppContext.settingsManager.hidePointer !== checked) {
                            AppContext.settingsManager.hidePointer = checked
                        }
                    }

                    indicator: Rectangle {
                        implicitWidth: 40
                        implicitHeight: 22
                        x: hidePointerSwitch.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 11
                        color: hidePointerSwitch.checked ? palette.highlight : palette.mid
                        border.color: Qt.darker(color, 1.2)
                        border.width: 1

                        Rectangle {
                            x: hidePointerSwitch.checked ? parent.width - width - 2 : 2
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
                        text: hidePointerSwitch.text
                        font: hidePointerSwitch.font
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: hidePointerSwitch.indicator.width + hidePointerSwitch.spacing
                    }
                }
            }
        }

        Label {
            text: "Practice / Simulation";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
            bottomPadding: 0
        }

        GroupBox {
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                GridLayout {
                    columns: 2
                    rowSpacing: 10
                    columnSpacing: 15
                    Layout.fillWidth: true

                    Label {
                        text: "Practice Delay:"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Slider {
                            id: practiceDelaySlider
                            Layout.fillWidth: true
                            from: 0
                            to: 1000
                            stepSize: 1
                            value: AppContext.settingsManager.practiceDelayMs

                            onMoved: {
                                AppContext.settingsManager.practiceDelayMs = Math.round(value)
                            }
                        }

                        SpinBox {
                            id: practiceDelaySpin
                            from: 0
                            to: 5000
                            stepSize: 10
                            value: AppContext.settingsManager.practiceDelayMs
                            editable: true
                            onValueModified: {
                                AppContext.settingsManager.practiceDelayMs = value
                            }
                        }

                        Label {
                            text: "ms"
                        }
                    }
                }

                Label {
                    text: "Simulates hardware output pipeline delay (e.g. switcher/LED wall) on the audience display only."
                    font.pixelSize: 11
                    color: palette.placeholderText
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }

        Label {
            text: "Chromecast & Web Displays";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
            bottomPadding: 0
        }

        GroupBox {
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 10

                GridLayout {
                    columns: 2
                    rowSpacing: 10
                    columnSpacing: 15
                    Layout.fillWidth: true

                    Label {
                        text: "Custom Receiver App ID:"
                    }

                    TextField {
                        id: chromecastAppIdField
                        Layout.fillWidth: true
                        placeholderText: "059248BC (FOHMedia default)"
                        text: AppContext.settingsManager.chromecastAppId
                        onEditingFinished: {
                            AppContext.settingsManager.chromecastAppId = text.trim()
                        }
                    }

                    Label {
                        text: "Web / Tablet Display Port:"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        SpinBox {
                            id: webDisplayPortSpin
                            from: 1024
                            to: 65535
                            value: AppContext.settingsManager.webDisplayPort
                            editable: true
                            onValueModified: {
                                AppContext.settingsManager.webDisplayPort = value
                            }
                        }

                        Label {
                            text: AppContext.webStageServer && AppContext.webStageServer.isListening
                                  ? ("Listening on " + AppContext.webStageServer.primaryLanIp + ":" + AppContext.webStageServer.port)
                                  : "Starts automatically when a screen enables Web Display"
                            font.pixelSize: 11
                            color: palette.placeholderText
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }

                Label {
                    text: "Host the static chromecast-receiver/ folder over HTTPS (e.g. linuxfoh.org), register it in the Google Cast SDK Developer Console, and paste the resulting App ID here."
                    font.pixelSize: 11
                    color: palette.placeholderText
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Switch {
                    id: chromecastStopOnEndSwitch
                    text: "Stop Chromecast app when presentation stops"
                    checked: AppContext.settingsManager.chromecastStopOnEnd
                    onCheckedChanged: {
                        if (AppContext.settingsManager.chromecastStopOnEnd !== checked) {
                            AppContext.settingsManager.chromecastStopOnEnd = checked
                        }
                    }

                    indicator: Rectangle {
                        implicitWidth: 40
                        implicitHeight: 22
                        x: chromecastStopOnEndSwitch.leftPadding
                        y: parent.height / 2 - height / 2
                        radius: 11
                        color: chromecastStopOnEndSwitch.checked ? palette.highlight : palette.mid
                        border.color: Qt.darker(color, 1.2)
                        border.width: 1

                        Rectangle {
                            x: chromecastStopOnEndSwitch.checked ? parent.width - width - 2 : 2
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
                        text: chromecastStopOnEndSwitch.text
                        font: chromecastStopOnEndSwitch.font
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: chromecastStopOnEndSwitch.indicator.width + chromecastStopOnEndSwitch.spacing
                    }
                }
            }
        }

        Label {
            text: "Service Options";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
            bottomPadding: 0
        }

        GroupBox {
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                Label {
                    text: "Leader Names:"
                }

                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: newLeaderField
                        placeholderText: "New Leader Name"
                        Layout.fillWidth: true
                        onAccepted: addLeaderBtn.clicked()
                    }
                    Button {
                        id: addLeaderBtn
                        text: "Add"
                        onClicked: {
                            if (newLeaderField.text.trim() !== "") {
                                AppContext.settingsManager.addLeaderName(newLeaderField.text.trim())
                                newLeaderField.text = ""
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 150
                    color: palette.alternateBase
                    border.color: palette.mid
                    border.width: 1
                    radius: 4

                    ListView {
                        anchors.fill: parent
                        anchors.margins: 2
                        model: AppContext.settingsManager.leaderNames
                        clip: true

                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 30
                            color: index % 2 === 0 ? "transparent" : palette.base

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 4

                                Label {
                                    text: modelData
                                    Layout.fillWidth: true
                                }
                                ToolButton {
                                    text: "❌"
                                    font.pixelSize: 10
                                    onClicked: {
                                        AppContext.settingsManager.removeLeaderName(modelData)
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

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                ColumnLayout {
                    width: Math.min(parent.width * 0.9, 800)
                    Layout.alignment: Qt.AlignTop | Qt.AlignLeft
                    spacing: 20

        Label {
            text: "Arrangements";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
        }

        GroupBox {
            Layout.fillWidth: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 8

                Label {
                    text: "Arrangement Name Prefix Template:"
                }

                TextField {
                    Layout.fillWidth: true
                    text: AppContext.settingsManager.arrangementPrefix
                    onTextEdited: AppContext.settingsManager.arrangementPrefix = text
                }

                Label {
                    text: "Available tags: <YYYY>, <MM>, <DD>, <LEADER-NAME>"
                    font.pixelSize: 11
                    color: palette.placeholderText
                }
            }
        }

        Label {
            text: "Lyrics Editor";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
        }

        GroupBox {
            id: lyricsEditorGroup
            Layout.fillWidth: true

            property int defaultLyricsFontSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 12 : 14
            property string effectiveLyricsFontFamily: AppContext.settingsManager.lyricsEditorFontFamily !== ""
                                                       ? AppContext.settingsManager.lyricsEditorFontFamily
                                                       : AppContext.fixedFontFamily
            property int effectiveLyricsFontSize: AppContext.settingsManager.lyricsEditorFontSize > 0
                                                  ? AppContext.settingsManager.lyricsEditorFontSize
                                                  : defaultLyricsFontSize

            ColumnLayout {
                anchors.fill: parent
                spacing: 12

                GridLayout {
                    columns: 2
                    rowSpacing: 12
                    columnSpacing: 16
                    Layout.fillWidth: true

                    Label {
                        text: "Monospace Font:"
                    }

                    ComboBox {
                        id: lyricsFontCombo
                        Layout.fillWidth: true
                        property var fontOptions: ["System Default (" + AppContext.fixedFontFamily + ")"].concat(AppContext.monospaceFontFamilies)
                        model: fontOptions
                        font.family: lyricsEditorGroup.effectiveLyricsFontFamily
                        currentIndex: {
                            let saved = AppContext.settingsManager.lyricsEditorFontFamily
                            if (!saved || saved === "") return 0
                            let idx = fontOptions.indexOf(saved)
                            return idx >= 0 ? idx : 0
                        }
                        onActivated: function(index) {
                            AppContext.settingsManager.lyricsEditorFontFamily = (index === 0) ? "" : fontOptions[index]
                        }
                        delegate: ItemDelegate {
                            width: lyricsFontCombo.width
                            text: modelData
                            font.family: index === 0 ? AppContext.fixedFontFamily : modelData
                            highlighted: lyricsFontCombo.highlightedIndex === index
                        }
                    }

                    Label {
                        text: "Font Size:"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        SpinBox {
                            id: lyricsFontSizeSpin
                            from: 10
                            to: 32
                            editable: true
                            value: lyricsEditorGroup.effectiveLyricsFontSize
                            onValueModified: AppContext.settingsManager.lyricsEditorFontSize = value
                        }

                        Label {
                            text: "px"
                            color: palette.placeholderText
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            text: "Reset"
                            enabled: AppContext.settingsManager.lyricsEditorFontFamily !== "" || AppContext.settingsManager.lyricsEditorFontSize !== 0
                            onClicked: {
                                AppContext.settingsManager.lyricsEditorFontFamily = ""
                                AppContext.settingsManager.lyricsEditorFontSize = 0
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: previewColumn.implicitHeight + 20
                    color: palette.base
                    border.color: "#2C2F36"
                    border.width: 1
                    radius: 4

                    Column {
                        id: previewColumn
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2

                        Text {
                            text: "<span style=\"background-color: rgba(84,178,245,0.14); font-weight: bold;\"><span style=\"color: rgba(84,178,245,0.72);\">[</span><span style=\"color: #54B2F5;\">Verse 1</span><span style=\"color: rgba(84,178,245,0.72);\">]</span></span>"
                            textFormat: Text.RichText
                            font.family: lyricsEditorGroup.effectiveLyricsFontFamily
                            font.pixelSize: lyricsEditorGroup.effectiveLyricsFontSize
                        }
                        Text {
                            text: "<span style=\"color: #EAECEF;\">Amazing grace</span><span style=\"color: #D19A66;\">,</span><span style=\"color: #EAECEF;\"> how sweet the sound</span>"
                            textFormat: Text.RichText
                            font.family: lyricsEditorGroup.effectiveLyricsFontFamily
                            font.pixelSize: lyricsEditorGroup.effectiveLyricsFontSize
                        }
                        Text {
                            text: "<span style=\"color: #EAECEF;\">That saved a wretch like me </span><span style=\"color: #8BB8E8; font-style: italic;\">(Oh yeah)</span>"
                            textFormat: Text.RichText
                            font.family: lyricsEditorGroup.effectiveLyricsFontFamily
                            font.pixelSize: lyricsEditorGroup.effectiveLyricsFontSize
                        }
                    }
                }
            }
        }

        Label {
            text: "Component Colors";
            font.bold: true;
            color: palette.highlight;
            padding: 10;
        }

        GridLayout {
            columns: 2
            rowSpacing: 15
            columnSpacing: 10

            Button {
                Layout.fillWidth: true
                text: "Intro Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.introComponentColor
                palette.buttonText: AppContext.settingsManager.introComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    introColorDialog.selectedColor = AppContext.settingsManager.introComponentColor
                    introColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Verse Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.verseComponentColor
                palette.buttonText: AppContext.settingsManager.verseComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    verseColorDialog.selectedColor = AppContext.settingsManager.verseComponentColor
                    verseColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "PreChorus Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.prechorusComponentColor
                palette.buttonText: AppContext.settingsManager.prechorusComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    prechorusColorDialog.selectedColor = AppContext.settingsManager.prechorusComponentColor
                    prechorusColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Chorus Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.chorusComponentColor
                palette.buttonText: AppContext.settingsManager.chorusComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    chorusColorDialog.selectedColor = AppContext.settingsManager.chorusComponentColor
                    chorusColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Bridge Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.bridgeComponentColor
                palette.buttonText: AppContext.settingsManager.bridgeComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    bridgeColorDialog.selectedColor = AppContext.settingsManager.bridgeComponentColor
                    bridgeColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Tag Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.tagComponentColor
                palette.buttonText: AppContext.settingsManager.tagComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    tagColorDialog.selectedColor = AppContext.settingsManager.tagComponentColor
                    tagColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Interlude Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.interludeComponentColor
                palette.buttonText: AppContext.settingsManager.interludeComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    interludeColorDialog.selectedColor = AppContext.settingsManager.interludeComponentColor
                    interludeColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Refrain Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.refrainComponentColor
                palette.buttonText: AppContext.settingsManager.refrainComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    refrainColorDialog.selectedColor = AppContext.settingsManager.refrainComponentColor
                    refrainColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Instrumental Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.instrumentalComponentColor
                palette.buttonText: AppContext.settingsManager.instrumentalComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    instrumentalColorDialog.selectedColor = AppContext.settingsManager.instrumentalComponentColor
                    instrumentalColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Vamp Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.vampComponentColor
                palette.buttonText: AppContext.settingsManager.vampComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    vampColorDialog.selectedColor = AppContext.settingsManager.vampComponentColor
                    vampColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Turnaround Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.turnaroundComponentColor
                palette.buttonText: AppContext.settingsManager.turnaroundComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    turnaroundColorDialog.selectedColor = AppContext.settingsManager.turnaroundComponentColor
                    turnaroundColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Passthrough Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.passthroughComponentColor
                palette.buttonText: AppContext.settingsManager.passthroughComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    passthroughColorDialog.selectedColor = AppContext.settingsManager.passthroughComponentColor
                    passthroughColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Ending Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.endingComponentColor
                palette.buttonText: AppContext.settingsManager.endingComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    endingColorDialog.selectedColor = AppContext.settingsManager.endingComponentColor
                    endingColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Outro Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.outroComponentColor
                palette.buttonText: AppContext.settingsManager.outroComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    outroColorDialog.selectedColor = AppContext.settingsManager.outroComponentColor
                    outroColorDialog.open()
                }
            }

            Button {
                Layout.fillWidth: true
                text: "Blank Color"
                padding: 10
                leftInset: 20
                palette.button: AppContext.settingsManager.blankComponentColor
                palette.buttonText: AppContext.settingsManager.blankComponentColor.hslLightness > 0.5 ? "black" : "white"
                onClicked: {
                    blankColorDialog.selectedColor = AppContext.settingsManager.blankComponentColor
                    blankColorDialog.open()
                }
            }
        }
    
                }
            }
        }
    }
}

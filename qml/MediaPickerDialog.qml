import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import fohmedia

FohDialog {
    id: mediaPicker

    property string mediaType: "image" // "image", "video", or "all"
    property string defaultTab: "image"
    property string activeTab: mediaType === "all" ? defaultTab : mediaType
    readonly property bool isVideoTab: activeTab === "video"
    property var mediaModel: isVideoTab ? AppContext.videoMediaModel : AppContext.imageMediaModel

    title: mediaType === "all"
           ? "Select Media"
           : (mediaType === "image" ? "Select Background Image" : "Select Background Video")
    subtitle: mediaType === "all"
              ? "Choose an image or video from your Media Library (hover videos to preview)"
              : (mediaType === "image"
                 ? "Choose an image asset from your Media Library"
                 : "Choose a video loop from your Media Library (hover to preview)")
    iconName: isVideoTab ? "video" : "image"
    acceptText: "Select"
    rejectText: "Cancel"
    acceptEnabled: mediaPicker.selectedFilePath !== ""
    footerHint: selectedFileName !== ""
                ? ("Selected: " + selectedFileName)
                : "Double-click any item to select immediately"
    contentMargins: 18

    width: 840
    height: 620

    property string selectedFilePath: ""
    property string selectedFileUrl: ""
    property string selectedFileName: ""
    property int selectedIndex: -1
    property string hoveredVideoPath: ""
    property string _pendingHoverVideoPath: ""

    Timer {
        id: pickerHoverDelayTimer
        interval: 250
        repeat: false
        onTriggered: {
            if (mediaPicker.visible && mediaPicker.isVideoTab && mediaPicker._pendingHoverVideoPath !== "") {
                mediaPicker.hoveredVideoPath = mediaPicker._pendingHoverVideoPath
            }
        }
    }

    function requestVideoHoverPreview(path) {
        mediaPicker._pendingHoverVideoPath = path
        if (mediaPicker.hoveredVideoPath !== path) {
            mediaPicker.hoveredVideoPath = ""
            pickerHoverDelayTimer.restart()
        }
    }

    function cancelVideoHoverPreview(path) {
        if (!path || mediaPicker._pendingHoverVideoPath === path) {
            mediaPicker._pendingHoverVideoPath = ""
            pickerHoverDelayTimer.stop()
        }
        if (!path || mediaPicker.hoveredVideoPath === path) {
            mediaPicker.hoveredVideoPath = ""
        }
    }

    function switchTab(tabKey) {
        if (mediaPicker.activeTab === tabKey) return
        cancelVideoHoverPreview("")
        mediaPicker.selectedIndex = -1
        mediaPicker.selectedFilePath = ""
        mediaPicker.selectedFileUrl = ""
        mediaPicker.selectedFileName = ""
        mediaPicker.activeTab = tabKey
        if (mediaPicker.mediaModel) {
            mediaPicker.mediaModel.refresh()
        }
    }

    onOpened: {
        activeTab = (mediaType === "all") ? defaultTab : mediaType
        selectedFilePath = ""
        selectedFileUrl = ""
        selectedFileName = ""
        selectedIndex = -1
        cancelVideoHoverPreview("")
        if (AppContext.imageMediaModel) AppContext.imageMediaModel.refresh()
        if (AppContext.videoMediaModel) AppContext.videoMediaModel.refresh()
    }

    onClosed: {
        cancelVideoHoverPreview("")
        if (AppContext.videoMediaModel) {
            AppContext.videoMediaModel.cancelPendingThumbnails()
        }
    }

    onAccepted: {
        if (selectedFilePath !== "") {
            fileSelected(selectedFilePath, selectedFileUrl)
        }
    }

    signal fileSelected(string filePath, string fileUrl)

    Component {
        id: pickerHoverVideoComp
        Item {
            id: pickerHoverRoot
            anchors.fill: parent
            VideoOutput {
                id: videoOut
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }
            MediaPlayer {
                id: player
                source: pickerHoverRoot.parent ? pickerHoverRoot.parent.mediaUrl : ""
                audioOutput: null
                loops: MediaPlayer.Infinite
                videoOutput: videoOut
                onSourceChanged: {
                    if (source.toString() !== "") player.play()
                    else player.stop()
                }
                Component.onCompleted: {
                    if (source.toString() !== "") player.play()
                }
                Component.onDestruction: {
                    player.stop()
                    player.source = ""
                }
            }
        }
    }

    contentItem: Rectangle {
        radius: 8
        color: "#15151a"
        border.width: 1
        border.color: "#2b2b36"
        clip: true

        // Optional Images | Videos tab switcher when mediaType === "all"
        Rectangle {
            id: tabHeaderBar
            visible: mediaPicker.mediaType === "all"
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: visible ? 42 : 0
            color: "#1b1b22"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 6

                Repeater {
                    model: [
                        { key: "image", label: "Images", icon: "image" },
                        { key: "video", label: "Videos", icon: "video" }
                    ]
                    delegate: AbstractButton {
                        id: tabBtn
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        implicitHeight: 28
                        implicitWidth: tabBtnRow.implicitWidth + 22
                        readonly property bool active: mediaPicker.activeTab === modelData.key
                        onClicked: mediaPicker.switchTab(modelData.key)

                        background: Rectangle {
                            radius: 5
                            color: tabBtn.active
                                   ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.2)
                                   : (tabBtn.hovered ? "#282833" : "#15151a")
                            border.color: tabBtn.active ? palette.highlight : "#30303c"
                            border.width: 1
                        }
                        contentItem: RowLayout {
                            id: tabBtnRow
                            anchors.centerIn: parent
                            spacing: 6
                            Image {
                                source: "qrc:/fohmedia/icons/" + modelData.icon + ".svg"
                                sourceSize: Qt.size(13, 13)
                                width: 13; height: 13
                                opacity: tabBtn.active ? 1.0 : 0.65
                            }
                            Label {
                                text: modelData.label
                                font.pixelSize: 12
                                font.bold: tabBtn.active
                                color: tabBtn.active ? "#ffffff" : "#b4b6c2"
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#2b2b36"
            }
        }

        GridView {
            id: grid
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.top: tabHeaderBar.visible ? tabHeaderBar.bottom : parent.top
            anchors.margins: 12
            model: mediaPicker.visible ? mediaPicker.mediaModel : null
            clip: true

            cellWidth: !mediaPicker.isVideoTab ? 194 : 258
            cellHeight: !mediaPicker.isVideoTab ? 156 : 190

            ScrollBar.vertical: ScrollBar {
                id: pickerScrollBar
                policy: ScrollBar.AsNeeded
                width: 8
                hoverEnabled: true
                active: grid.moving || hovered || pressed

                contentItem: Rectangle {
                    implicitWidth: 5
                    radius: width / 2
                    color: pickerScrollBar.pressed ? palette.highlight : (pickerScrollBar.hovered ? "#888a96" : "#525460")
                    opacity: pickerScrollBar.active ? 0.85 : (pickerScrollBar.size < 1.0 ? 0.38 : 0.0)
                    Behavior on opacity { NumberAnimation { duration: 180 } }
                }
                background: Rectangle {
                    implicitWidth: 8
                    color: "transparent"
                }
            }

            delegate: Rectangle {
                id: delegateRect
                width: grid.cellWidth - 12
                height: grid.cellHeight - 12
                color: isSelected
                       ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.14)
                       : (hoverArea.containsMouse ? "#23232d" : "#1b1b22")
                radius: 8

                property bool isSelected: mediaPicker.selectedIndex === index

                border.color: isSelected
                              ? palette.highlight
                              : (hoverArea.containsMouse ? "#454556" : "#2c2c38")
                border.width: isSelected ? 2 : 1
                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Rectangle {
                    id: thumbStage
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: captionBar.top
                    anchors.margins: 4
                    anchors.bottomMargin: 0
                    radius: 5
                    color: "#0e0e12"
                    clip: true

                    Loader {
                        anchors.fill: parent
                        anchors.margins: 2
                        active: mediaPicker.visible
                        sourceComponent: !mediaPicker.isVideoTab ? imageComp : videoComp
                    }

                    Rectangle {
                        visible: mediaPicker.isVideoTab
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: 6
                        radius: 4
                        color: "#cc121218"
                        border.width: 1
                        border.color: "#383846"
                        implicitWidth: 22
                        implicitHeight: 20

                        Image {
                            anchors.centerIn: parent
                            source: "qrc:/fohmedia/icons/video.svg"
                            sourceSize: Qt.size(12, 12)
                            width: 12
                            height: 12
                            smooth: true
                            opacity: 0.9
                        }
                    }
                }

                Component {
                    id: imageComp
                    Image {
                        source: filePath ? AppContext.getImageProviderUrl(filePath) : ""
                        fillMode: Image.PreserveAspectFit
                        sourceSize: Qt.size(400, 400)
                        asynchronous: true
                        smooth: true
                    }
                }

                Component {
                    id: videoComp
                    Item {
                        Component.onCompleted: {
                            if (filePath && AppContext.videoMediaModel) {
                                AppContext.videoMediaModel.requestThumbnail(filePath)
                            }
                        }

                        Image {
                            anchors.fill: parent
                            source: thumbnailPath ? AppContext.getImageProviderUrl(thumbnailPath) : ""
                            fillMode: Image.PreserveAspectFit
                            sourceSize: Qt.size(480, 270)
                            asynchronous: true
                            smooth: true
                            visible: !pickerHoverLoader.active && source.toString() !== ""
                        }

                        Loader {
                            id: pickerHoverLoader
                            anchors.fill: parent
                            active: mediaPicker.visible && mediaPicker.hoveredVideoPath === filePath
                            property url mediaUrl: fileUrl
                            sourceComponent: pickerHoverVideoComp
                        }
                    }
                }

                Item {
                    id: captionBar
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 32

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        spacing: 6

                        Label {
                            text: fileName
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: delegateRect.isSelected ? "#ffffff" : "#cfd1dc"
                            font.pixelSize: 11
                            font.bold: delegateRect.isSelected
                        }
                    }
                }

                MouseArea {
                    id: hoverArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onEntered: {
                        if (mediaPicker.isVideoTab) {
                            mediaPicker.requestVideoHoverPreview(filePath)
                        }
                    }

                    onExited: {
                        mediaPicker.cancelVideoHoverPreview(filePath)
                    }

                    onClicked: {
                        mediaPicker.selectedIndex = index
                        mediaPicker.selectedFilePath = filePath
                        mediaPicker.selectedFileUrl = fileUrl.toString()
                        mediaPicker.selectedFileName = fileName
                    }

                    onDoubleClicked: {
                        mediaPicker.selectedIndex = index
                        mediaPicker.selectedFilePath = filePath
                        mediaPicker.selectedFileUrl = fileUrl.toString()
                        mediaPicker.selectedFileName = fileName
                        mediaPicker.accept()
                    }
                }
            }
        }

        ColumnLayout {
            anchors.centerIn: parent
            visible: grid.count === 0
            spacing: 10

            Image {
                Layout.alignment: Qt.AlignHCenter
                source: !mediaPicker.isVideoTab
                        ? "qrc:/fohmedia/icons/image.svg"
                        : "qrc:/fohmedia/icons/video.svg"
                sourceSize: Qt.size(28, 28)
                width: 28
                height: 28
                opacity: 0.35
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: !mediaPicker.isVideoTab
                      ? "No images in the Media Library yet"
                      : "No videos in the Media Library yet"
                font.pixelSize: 13
                color: "#727482"
            }
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import fohmedia

FohDialog {
    id: mediaPicker

    property string mediaType: "image" // "image" or "video"
    property var mediaModel: mediaType === "image" ? AppContext.imageMediaModel : AppContext.videoMediaModel

    title: mediaType === "image" ? "Select Background Image" : "Select Background Video"
    subtitle: mediaType === "image"
              ? "Choose an image asset from your Media Library"
              : "Choose a video loop from your Media Library (hover to preview)"
    iconName: mediaType === "image" ? "image" : "video"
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
            if (mediaPicker.visible && mediaPicker.mediaType === "video" && mediaPicker._pendingHoverVideoPath !== "") {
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

    onOpened: {
        selectedFilePath = ""
        selectedFileUrl = ""
        selectedFileName = ""
        selectedIndex = -1
        cancelVideoHoverPreview("")
        if (mediaModel) {
            mediaModel.refresh()
        }
    }

    onClosed: {
        cancelVideoHoverPreview("")
        if (mediaType === "video" && AppContext.videoMediaModel) {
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

        GridView {
            id: grid
            anchors.fill: parent
            anchors.margins: 12
            model: mediaPicker.visible ? mediaPicker.mediaModel : null
            clip: true

            cellWidth: mediaPicker.mediaType === "image" ? 194 : 258
            cellHeight: mediaPicker.mediaType === "image" ? 156 : 190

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
                        sourceComponent: mediaPicker.mediaType === "image" ? imageComp : videoComp
                    }

                    Rectangle {
                        visible: mediaPicker.mediaType === "video"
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
                        if (mediaPicker.mediaType === "video") {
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
                source: mediaPicker.mediaType === "image"
                        ? "qrc:/fohmedia/icons/image.svg"
                        : "qrc:/fohmedia/icons/video.svg"
                sourceSize: Qt.size(28, 28)
                width: 28
                height: 28
                opacity: 0.35
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: mediaPicker.mediaType === "image"
                      ? "No images in the Media Library yet"
                      : "No videos in the Media Library yet"
                font.pixelSize: 13
                color: "#727482"
            }
        }
    }
}

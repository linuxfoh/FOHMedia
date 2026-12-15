import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia
import fohmedia

Dialog {
    id: mediaPicker
    
    property string mediaType: "image" // "image" or "video"
    property var mediaModel: mediaType === "image" ? AppContext.imageMediaModel : AppContext.videoMediaModel
    
    title: mediaType === "image" ? "Select Background Image" : "Select Background Video"
    
    width: 800
    height: 600
    modal: true
    anchors.centerIn: Overlay.overlay

    property string selectedFilePath: ""
    property string selectedFileUrl: ""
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
    
    footer: DialogButtonBox {
        Button {
            text: "Cancel"
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        Button {
            text: "OK"
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            enabled: mediaPicker.selectedFilePath !== ""
        }
    }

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

    contentItem: Item {
        GridView {
            id: grid
            anchors.fill: parent
            anchors.margins: 10
            model: mediaPicker.visible ? mediaPicker.mediaModel : null
            clip: true
            
            cellWidth: mediaPicker.mediaType === "image" ? 220 : 320
            cellHeight: mediaPicker.mediaType === "image" ? 220 : 240
            
            delegate: Rectangle {
                id: delegateRect
                width: grid.cellWidth - 20
                height: grid.cellHeight - 20
                color: "transparent"
                radius: 5
                
                property bool isSelected: mediaPicker.selectedIndex === index
                
                border.color: isSelected ? palette.highlight : (hoverArea.containsMouse ? palette.midlight : palette.mid)
                border.width: isSelected ? 3 : (hoverArea.containsMouse ? 2 : 1)
                
                Loader {
                    anchors.fill: parent
                    anchors.margins: isSelected ? 6 : (hoverArea.containsMouse ? 5 : 4)
                    active: mediaPicker.visible
                    sourceComponent: mediaPicker.mediaType === "image" ? imageComp : videoComp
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
                
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: parent.border.width
                    anchors.rightMargin: parent.border.width
                    anchors.bottomMargin: parent.border.width
                    height: 40
                    color: "#cc000000"
                    radius: Math.max(0, parent.radius - parent.border.width)
                    
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: parent.radius
                        color: "#cc000000"
                    }
                    
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 5
                        
                        Label {
                            text: (mediaPicker.mediaType === "video" ? "🎥 " : "") + fileName
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: "white"
                            font.pixelSize: 12
                            font.bold: isSelected
                        }
                    }
                }
                
                MouseArea {
                    id: hoverArea
                    anchors.fill: parent
                    hoverEnabled: true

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
                    }
                    
                    onDoubleClicked: {
                        mediaPicker.selectedIndex = index
                        mediaPicker.selectedFilePath = filePath
                        mediaPicker.selectedFileUrl = fileUrl.toString()
                        mediaPicker.accept()
                    }
                }
            }
        }
    }
}

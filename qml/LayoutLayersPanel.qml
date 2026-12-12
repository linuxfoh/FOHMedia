import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: layersRoot
    color: "#18181b"

    property string selectedItemId: ""
    signal layerSelected(string elementId)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            color: "#1f1f24"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                Label {
                    text: "LAYERS"
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: "#9a9aa6"
                    Layout.fillWidth: true
                }
                Label {
                    text: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.layers.length + "") : "0"
                    font.pixelSize: 11
                    color: "#71717a"
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: "#2a2a30"
            }
        }

        // Layers List
        ListView {
            id: layersListView
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: AppContext.layoutEditorModel.hasActiveLayout ? AppContext.layoutEditorModel.layers : []
            spacing: 1

            Label {
                anchors.centerIn: parent
                visible: layersListView.count === 0
                text: AppContext.layoutEditorModel.hasActiveLayout ? "No elements in layout" : "Select a layout"
                color: "#6b6b76"
                font.pixelSize: 12
            }

            delegate: Rectangle {
                id: layerRow
                width: layersListView.width
                height: 32
                property var item: modelData
                property bool isSelected: layersRoot.selectedItemId === item.id

                color: isSelected ? "#2c2418" : (rowHover.containsMouse ? "#222228" : "transparent")

                // Left accent bar when selected
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 3
                    color: item.color
                    visible: layerRow.isSelected
                }

                MouseArea {
                    id: rowHover
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: layersRoot.layerSelected(item.id)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 6

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        color: item.color
                    }

                    Label {
                        text: {
                            if (item.type === "timer") {
                                let tid = item.id.substring(6)
                                let tObj = AppContext.timerManager.getTimer(tid)
                                return (tObj && tObj.name) ? tObj.name : "Timer"
                            }
                            return item.name
                        }
                        color: layerRow.isSelected ? "#ffffff" : "#d4d4dc"
                        font.pixelSize: 12
                        font.bold: layerRow.isSelected
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    // Z-Order Up
                    ToolButton {
                        text: "\u25B2"
                        font.pixelSize: 9
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        visible: rowHover.containsMouse || layerRow.isSelected
                        onClicked: AppContext.layoutEditorModel.moveLayerUp(item.id)
                        FohToolTip { visible: parent.hovered; text: "Bring Forward" }
                    }

                    // Z-Order Down
                    ToolButton {
                        text: "\u25BC"
                        font.pixelSize: 9
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        visible: rowHover.containsMouse || layerRow.isSelected
                        onClicked: AppContext.layoutEditorModel.moveLayerDown(item.id)
                        FohToolTip { visible: parent.hovered; text: "Send Backward" }
                    }

                    // Lock Toggle
                    ToolButton {
                        text: item.locked ? "\uD83D\uDD12" : "\uD83D\uDD13"
                        font.pixelSize: 11
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        opacity: item.locked ? 1.0 : (rowHover.containsMouse || layerRow.isSelected ? 0.7 : 0.0)
                        onClicked: AppContext.layoutEditorModel.setElementLocked(item.id, !item.locked)
                        FohToolTip { visible: parent.hovered; text: item.locked ? "Unlock Layer" : "Lock Layer" }
                    }

                    // Remove
                    ToolButton {
                        text: "\u00D7"
                        font.pixelSize: 13
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        visible: rowHover.containsMouse || layerRow.isSelected
                        onClicked: AppContext.layoutEditorModel.removeElement(item.id)
                        FohToolTip { visible: parent.hovered; text: "Remove Element" }
                    }
                }
            }
        }
    }
}

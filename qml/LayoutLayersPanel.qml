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
                    text: AppContext.layoutEditorModel.hasActiveLayout ? (AppContext.layoutEditorModel.layerCount + "") : "0"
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
            model: AppContext.layoutEditorModel.layers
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
                readonly property bool isHovered: rowHoverHandler.hovered

                color: isSelected ? "#2c2418" : (isHovered ? "#222228" : "transparent")

                // HoverHandler tracks hover across child ToolButtons without flicker loops
                HoverHandler {
                    id: rowHoverHandler
                }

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
                    anchors.fill: parent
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
                        focusPolicy: Qt.NoFocus
                        visible: layerRow.isHovered || layerRow.isSelected
                        enabled: index > 0
                        opacity: enabled ? 1.0 : 0.35
                        onClicked: AppContext.layoutEditorModel.moveLayerUp(item.id)
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: "Bring Forward"
                    }

                    // Z-Order Down
                    ToolButton {
                        text: "\u25BC"
                        font.pixelSize: 9
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        visible: layerRow.isHovered || layerRow.isSelected
                        enabled: index < layersListView.count - 1
                        opacity: enabled ? 1.0 : 0.35
                        onClicked: AppContext.layoutEditorModel.moveLayerDown(item.id)
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: "Send Backward"
                    }

                    // Lock Toggle
                    ToolButton {
                        text: item.locked ? "\uD83D\uDD12" : "\uD83D\uDD13"
                        font.pixelSize: 11
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        visible: item.locked || layerRow.isHovered || layerRow.isSelected
                        opacity: item.locked ? 1.0 : 0.7
                        onClicked: AppContext.layoutEditorModel.setElementLocked(item.id, !item.locked)
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: item.locked ? "Unlock Layer" : "Lock Layer"
                    }

                    // Remove
                    ToolButton {
                        text: "\u00D7"
                        font.pixelSize: 13
                        implicitWidth: 22
                        implicitHeight: 22
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        visible: layerRow.isHovered || layerRow.isSelected
                        enabled: !item.locked
                        opacity: enabled ? 1.0 : 0.35
                        onClicked: AppContext.layoutEditorModel.removeElement(item.id)
                        ToolTip.visible: hovered
                        ToolTip.delay: 450
                        ToolTip.text: item.locked ? "Unlock to Remove" : "Remove Element"
                    }
                }
            }
        }
    }
}

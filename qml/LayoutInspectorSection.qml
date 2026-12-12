import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: sectionRoot

    property string title: ""
    property bool expanded: true
    default property alias content: bodyLayout.data

    Layout.fillWidth: true
    implicitHeight: outerColumn.implicitHeight + 2
    radius: 6
    color: "#222226"
    border.color: "#303036"
    border.width: 1

    ColumnLayout {
        id: outerColumn
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 1
        spacing: 0

        // Collapsible header bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            topLeftRadius: 5
            topRightRadius: 5
            bottomLeftRadius: sectionRoot.expanded ? 0 : 5
            bottomRightRadius: sectionRoot.expanded ? 0 : 5
            color: headerHover.containsMouse ? "#2a2a30" : "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 6

                Label {
                    text: sectionRoot.expanded ? "\u25BE" : "\u25B8"
                    color: "#9a9aa6"
                    font.pixelSize: 11
                }
                Label {
                    text: sectionRoot.title
                    color: "#d4d4dc"
                    font.pixelSize: 11
                    font.bold: true
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.6
                    Layout.fillWidth: true
                }
            }

            MouseArea {
                id: headerHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: sectionRoot.expanded = !sectionRoot.expanded
            }
        }

        // Divider when expanded
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: "#2f2f35"
            visible: sectionRoot.expanded
        }

        // Section body
        ColumnLayout {
            id: bodyLayout
            Layout.fillWidth: true
            Layout.margins: 10
            spacing: 8
            visible: sectionRoot.expanded
        }
    }
}

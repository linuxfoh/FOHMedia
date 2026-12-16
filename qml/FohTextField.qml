import QtQuick
import QtQuick.Controls
import fohmedia

TextField {
    id: control

    property string leadingIcon: ""
    property bool clearable: false

    implicitHeight: 36
    leftPadding: leadingIcon !== "" ? 34 : 12
    rightPadding: (clearable && text !== "") ? 32 : 12
    topPadding: 6
    bottomPadding: 6
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true

    font.pixelSize: 13
    color: "#f0f1f6"
    placeholderTextColor: "#636574"
    selectionColor: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.36)
    selectedTextColor: "#ffffff"

    background: Rectangle {
        radius: 6
        color: control.activeFocus ? "#141419" : "#16161c"
        border.width: 1
        border.color: control.activeFocus
                      ? control.palette.highlight
                      : (control.hovered ? "#3d3d4b" : "#2f2f3b")
        Behavior on border.color { ColorAnimation { duration: 110 } }
        Behavior on color { ColorAnimation { duration: 110 } }
    }

    Image {
        visible: control.leadingIcon !== ""
        anchors.left: parent.left
        anchors.leftMargin: 11
        anchors.verticalCenter: parent.verticalCenter
        source: control.leadingIcon !== "" ? ("qrc:/fohmedia/icons/" + control.leadingIcon + ".svg") : ""
        sourceSize: Qt.size(14, 14)
        width: 14
        height: 14
        smooth: true
        opacity: control.activeFocus ? 0.90 : 0.48
        Behavior on opacity { NumberAnimation { duration: 110 } }
    }

    FohIconButton {
        visible: control.clearable && control.text !== ""
        anchors.right: parent.right
        anchors.rightMargin: 5
        anchors.verticalCenter: parent.verticalCenter
        iconName: "close"
        iconSize: 11
        implicitWidth: 22
        implicitHeight: 22
        normalColor: "#8a8c98"
        tooltipText: "Clear"
        onClicked: {
            control.text = ""
            control.forceActiveFocus()
        }
    }
}

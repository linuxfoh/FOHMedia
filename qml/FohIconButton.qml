import QtQuick
import QtQuick.Controls
import fohmedia

ToolButton {
    id: control

    property string iconName: ""
    property int iconSize: 18
    property bool destructive: false
    property color normalColor: "#cfd0d6"
    property color hoverColor: destructive ? "#f87171" : "#ffffff"
    property string tooltipText: ""
    property string tooltipShortcut: ""

    focusPolicy: Qt.NoFocus
    display: AbstractButton.IconOnly
    padding: 0
    implicitWidth: iconSize + 12
    implicitHeight: iconSize + 12

    icon.source: iconName !== "" ? ("qrc:/fohmedia/icons/" + iconName + ".svg") : ""
    icon.width: iconSize
    icon.height: iconSize
    icon.color: {
        if (!enabled) return "#555760"
        if (checked && destructive) return (hovered || down) ? "#fca5a5" : "#f87171"
        if (checked) return palette.highlight
        if (hovered || down) return hoverColor
        return normalColor
    }

    background: Rectangle {
        radius: 5
        color: {
            if (!control.enabled) return "transparent"
            if (control.down) {
                return control.destructive
                       ? Qt.rgba(0.97, 0.44, 0.44, 0.28)
                       : Qt.rgba(1, 1, 1, 0.14)
            }
            if (control.checked && control.destructive) {
                return control.hovered
                       ? Qt.rgba(0.97, 0.44, 0.44, 0.24)
                       : Qt.rgba(0.97, 0.44, 0.44, 0.14)
            }
            if (control.checked) {
                return Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.20)
            }
            if (control.hovered) {
                return control.destructive
                       ? Qt.rgba(0.97, 0.44, 0.44, 0.14)
                       : Qt.rgba(1, 1, 1, 0.08)
            }
            return "transparent"
        }
        border.width: control.checked ? 1 : 0
        border.color: (control.checked && control.destructive)
                      ? Qt.rgba(0.97, 0.44, 0.44, 0.45)
                      : (control.checked ? control.palette.highlight : "transparent")

        Behavior on color { ColorAnimation { duration: 100 } }
    }

    ToolTip.visible: control.tooltipText !== "" && control.hovered
    ToolTip.delay: 400
    ToolTip.text: control.tooltipText !== ""
                  ? (control.tooltipShortcut !== ""
                     ? (control.tooltipText + " (" + AppContext.formatShortcut(control.tooltipShortcut) + ")")
                     : control.tooltipText)
                  : ""
}

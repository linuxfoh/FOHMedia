import QtQuick
import QtQuick.Controls
import fohmedia

ToolTip {
    id: control
    delay: 400
    property string shortcut: ""

    contentItem: Text {
        text: control.shortcut !== ""
              ? (control.text + " (" + AppContext.formatShortcut(control.shortcut) + ")")
              : control.text
        font: control.font
        color: "white"
    }

    background: Rectangle {
        color: "#1e1e1e"
        border.color: "#444444"
        radius: 4
        opacity: 0.95
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import fohmedia

Dialog {
    id: control

    property string iconName: ""
    property string subtitle: ""
    property bool destructive: false
    property string acceptText: "OK"
    property string rejectText: "Cancel"
    property bool acceptEnabled: true
    property bool showCloseButton: true
    property bool showFooter: true
    property string footerHint: ""
    property int contentMargins: 22

    readonly property bool _hasFooter: showFooter && (acceptText !== "" || rejectText !== "" || footerHint !== "")

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    dim: true
    focus: true
    closePolicy: Popup.CloseOnEscape

    leftPadding: contentMargins
    rightPadding: contentMargins
    topPadding: contentMargins
    bottomPadding: contentMargins

    Overlay.modal: Rectangle {
        color: "#a80b0c10"
        Behavior on opacity { NumberAnimation { duration: 130 } }
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 130; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 140; easing.type: Easing.OutCubic }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 95; easing.type: Easing.InCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 95; easing.type: Easing.InCubic }
        }
    }

    background: Rectangle {
        radius: 10
        color: "#1d1d23"
        border.width: 1
        border.color: control.destructive
                      ? Qt.rgba(0.97, 0.44, 0.44, 0.34)
                      : "#353542"
    }

    header: Item {
        implicitHeight: headerRow.implicitHeight + 28
        implicitWidth: headerRow.implicitWidth + 40

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            anchors.topMargin: 1
            color: "#222229"
            topLeftRadius: 9
            topRightRadius: 9
            bottomLeftRadius: 0
            bottomRightRadius: 0

            // Subtle top accent hairline
            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 2
                topLeftRadius: 9
                topRightRadius: 9
                color: control.destructive
                       ? Qt.rgba(0.97, 0.44, 0.44, 0.80)
                       : Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.78)
            }

            // Bottom header divider
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#2e2e39"
            }

            RowLayout {
                id: headerRow
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 14
                anchors.topMargin: 14
                anchors.bottomMargin: 13
                spacing: 12

                Rectangle {
                    visible: control.iconName !== ""
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    Layout.alignment: Qt.AlignVCenter
                    radius: 8
                    color: control.destructive
                           ? Qt.rgba(0.97, 0.44, 0.44, 0.16)
                           : Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.15)
                    border.width: 1
                    border.color: control.destructive
                                  ? Qt.rgba(0.97, 0.44, 0.44, 0.42)
                                  : Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.38)

                    Image {
                        anchors.centerIn: parent
                        source: control.iconName !== "" ? ("qrc:/fohmedia/icons/" + control.iconName + ".svg") : ""
                        sourceSize: Qt.size(16, 16)
                        width: 16
                        height: 16
                        smooth: true
                        opacity: 0.95
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: control.title
                        font.pixelSize: 15
                        font.bold: true
                        color: "#f2f3f8"
                        elide: Text.ElideRight
                    }

                    Label {
                        visible: control.subtitle !== ""
                        Layout.fillWidth: true
                        text: control.subtitle
                        font.pixelSize: 11
                        color: "#8e909e"
                        elide: Text.ElideRight
                    }
                }

                FohIconButton {
                    visible: control.showCloseButton
                    Layout.alignment: Qt.AlignVCenter
                    iconName: "close"
                    iconSize: 14
                    implicitWidth: 28
                    implicitHeight: 28
                    normalColor: "#8a8c98"
                    tooltipText: "Close"
                    onClicked: control.reject()
                }
            }
        }
    }

    footer: Item {
        visible: control._hasFooter
        implicitHeight: control._hasFooter ? (footerRow.implicitHeight + 24) : 0
        implicitWidth: control._hasFooter ? (footerRow.implicitWidth + 40) : 0

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            anchors.bottomMargin: 1
            color: "#18181e"
            topLeftRadius: 0
            topRightRadius: 0
            bottomLeftRadius: 9
            bottomRightRadius: 9

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: "#2a2a35"
            }

            RowLayout {
                id: footerRow
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 12
                anchors.bottomMargin: 12
                spacing: 10

                Label {
                    visible: control.footerHint !== ""
                    text: control.footerHint
                    font.pixelSize: 11
                    color: "#727482"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Item {
                    visible: control.footerHint === ""
                    Layout.fillWidth: true
                }

                AbstractButton {
                    id: rejectBtn
                    visible: control.rejectText !== ""
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitWidth: Math.max(82, rejectLabel.implicitWidth + 32)
                    implicitHeight: 34
                    onClicked: control.reject()

                    background: Rectangle {
                        radius: 6
                        color: rejectBtn.down ? "#30303b" : (rejectBtn.hovered ? "#2a2a34" : "#23232c")
                        border.width: 1
                        border.color: rejectBtn.hovered ? "#494959" : "#353543"
                        Behavior on color { ColorAnimation { duration: 100 } }
                        Behavior on border.color { ColorAnimation { duration: 100 } }
                    }

                    contentItem: Item {
                        Label {
                            id: rejectLabel
                            anchors.centerIn: parent
                            text: control.rejectText
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: rejectBtn.hovered ? "#f0f1f6" : "#c8cad6"
                        }
                    }
                }

                AbstractButton {
                    id: acceptBtn
                    visible: control.acceptText !== ""
                    enabled: control.acceptEnabled
                    focusPolicy: Qt.NoFocus
                    padding: 0
                    implicitWidth: Math.max(88, acceptLabel.implicitWidth + 34)
                    implicitHeight: 34
                    onClicked: control.accept()

                    background: Rectangle {
                        radius: 6
                        color: {
                            if (!acceptBtn.enabled) return "#202028"
                            if (control.destructive) {
                                return acceptBtn.down
                                       ? Qt.rgba(0.97, 0.44, 0.44, 0.34)
                                       : (acceptBtn.hovered
                                          ? Qt.rgba(0.97, 0.44, 0.44, 0.26)
                                          : Qt.rgba(0.97, 0.44, 0.44, 0.18))
                            }
                            return acceptBtn.down
                                   ? Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.34)
                                   : (acceptBtn.hovered
                                      ? Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.28)
                                      : Qt.rgba(control.palette.highlight.r, control.palette.highlight.g, control.palette.highlight.b, 0.20))
                        }
                        border.width: 1
                        border.color: {
                            if (!acceptBtn.enabled) return "#2e2e38"
                            return control.destructive
                                   ? Qt.rgba(0.97, 0.44, 0.44, 0.72)
                                   : control.palette.highlight
                        }
                        Behavior on color { ColorAnimation { duration: 100 } }
                        Behavior on border.color { ColorAnimation { duration: 100 } }
                    }

                    contentItem: Item {
                        Label {
                            id: acceptLabel
                            anchors.centerIn: parent
                            text: control.acceptText
                            font.pixelSize: 12
                            font.bold: true
                            color: {
                                if (!acceptBtn.enabled) return "#5d5f6e"
                                return control.destructive ? "#fecaca" : "#ffffff"
                            }
                        }
                    }
                }
            }
        }
    }
}

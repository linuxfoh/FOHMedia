import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1920
    height: 1080
    visible: true
    title: qsTr("FOHMedia")

    // Use native window controls on macOS, frameless on others
    flags: Qt.platform.os === "osx" ? Qt.Window : (Qt.Window | Qt.FramelessWindowHint)

    palette.window: "#1e1e1e"
    palette.windowText: "#e0e0e0"
    palette.base: "#181818"
    palette.text: "#e0e0e0"
    palette.button: "#2d2d2d"
    palette.buttonText: "#e0e0e0"
    palette.highlight: "#ff8c00" // Amber/Orange
    palette.highlightedText: "#ffffff"
    palette.dark: "#121212"
    palette.mid: "#3d3d3d"
    palette.toolTipBase: "#1e1e1e"
    palette.toolTipText: "#ffffff"

    Component {
        id: sharedToolTipBackground
        Rectangle {
            color: "#1e1e1e"
            border.color: "#444444"
            border.width: 1
            radius: 4
            opacity: 0.95
        }
    }

    Component {
        id: sharedToolTipContent
        Text {
            property var tip: null
            text: tip ? tip.text : ""
            font: tip ? tip.font : window.font
            color: "#ffffff"
        }
    }

    Item {
        visible: false
        Component.onCompleted: {
            let tip = ToolTip.toolTip
            if (tip) {
                let visualParent = (tip.contentItem && tip.contentItem.parent)
                                   ? tip.contentItem.parent
                                   : window.contentItem
                tip.background = sharedToolTipBackground.createObject(visualParent)
                tip.contentItem = sharedToolTipContent.createObject(visualParent, { tip: tip })
            }
        }
    }

    property bool forceQuit: false

    onClosing: function(close_event) {
        if (!forceQuit) {
            close_event.accepted = false
            if (window.visibility === Window.Minimized) {
                window.showNormal()
            }
            if (!quitDialog.visible) {
                quitDialog.open()
            }
        }
    }

    FohDialog {
        id: quitDialog
        title: "Quit FOHMedia"
        subtitle: "Close the application and end this session"
        iconName: "power"
        destructive: true
        acceptText: "Quit"
        rejectText: "Cancel"
        width: 410

        contentItem: Label {
            text: "Are you sure you want to quit FOHMedia?"
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            color: "#d8dae4"
            lineHeight: 1.4
        }

        onAccepted: {
            window.forceQuit = true
            if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
                AppContext.displayEngine.stop()
            }
            window.close()
            Qt.quit()
        }

        onClosed: {
            if (!window.forceQuit) {
                Qt.callLater(function() {
                    if (stackView.currentItem && typeof stackView.currentItem.forceSlideGridFocus === "function") {
                        stackView.currentItem.forceSlideGridFocus()
                    }
                })
            }
        }
    }

    function getComponentColor(name) {
        void AppContext.componentColorRevision;
        return AppContext.getComponentColor(name, palette.button);
    }

    function isEditingText() {
        let item = window.activeFocusItem;
        if (!item) return false;
        if (item.readOnly === true) return false;
        if (item.hasOwnProperty("cursorPosition") ||
            item.hasOwnProperty("selectedText") ||
            item.hasOwnProperty("echoMode") ||
            item.hasOwnProperty("textFormat") ||
            item.hasOwnProperty("wrapMode")) {
            return true;
        }
        return false;
    }

    property double lastSlideStepTimeMs: 0
    readonly property int slideStepCooldownMs: 90

    function canStepSlide() {
        let now = Date.now();
        if (now - window.lastSlideStepTimeMs < window.slideStepCooldownMs) {
            return false;
        }
        window.lastSlideStepTimeMs = now;
        return true;
    }

    function advanceSlide() {
        if (!window.canStepSlide()) return;
        if (stackView.currentItem && typeof stackView.currentItem.advanceSlide === "function") {
            stackView.currentItem.advanceSlide();
        } else if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
            AppContext.displayEngine.advanceSlides(1);
            if (AppContext.slideDeckModel) {
                AppContext.slideDeckModel.selectedSlideIndex = AppContext.displayEngine.currentSlideNumber - 1;
            }
        }
    }

    function reverseSlide() {
        if (!window.canStepSlide()) return;
        if (stackView.currentItem && typeof stackView.currentItem.reverseSlide === "function") {
            stackView.currentItem.reverseSlide();
        } else if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
            AppContext.displayEngine.retreatSlides(1);
            if (AppContext.slideDeckModel) {
                AppContext.slideDeckModel.selectedSlideIndex = AppContext.displayEngine.currentSlideNumber - 1;
            }
        }
    }

    readonly property bool isEditingArrangement:
        stackView.currentItem && stackView.currentItem.isEditingArrangement === true

    readonly property bool currentViewHasOpenDialog:
        stackView.currentItem && stackView.currentItem.hasOpenDialog === true

    readonly property bool currentViewCapturesNavigationKeys:
        stackView.currentItem && stackView.currentItem.capturesNavigationKeys === true

    readonly property bool hasGlobalDialog: confirmStopPresentationDialog.visible || quitDialog.visible

    readonly property bool liveSlideShortcutsEnabled:
        (AppContext.displayEngine && AppContext.displayEngine.isRunning) &&
        !window.isEditingText() &&
        !window.isEditingArrangement &&
        !window.currentViewHasOpenDialog &&
        !window.currentViewCapturesNavigationKeys &&
        !window.hasGlobalDialog

    function togglePresentation() {
        if (!AppContext.displayEngine) return;
        if (AppContext.displayEngine.isRunning) {
            if (!confirmStopPresentationDialog.visible) {
                confirmStopPresentationDialog.open()
            }
        } else {
            AppContext.displayEngine.start()
            if (stackView.currentItem && typeof stackView.currentItem.forceSlideGridFocus === "function") {
                stackView.currentItem.forceSlideGridFocus()
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+Alt+P"
        autoRepeat: false
        enabled: !window.isEditingText() && !window.hasGlobalDialog
        onActivated: window.togglePresentation()
    }

    Shortcut {
        sequence: "Space"
        autoRepeat: false
        enabled: window.liveSlideShortcutsEnabled
        onActivated: window.advanceSlide()
    }

    Shortcut {
        sequence: "Right"
        autoRepeat: false
        enabled: window.liveSlideShortcutsEnabled
        onActivated: window.advanceSlide()
    }

    Shortcut {
        sequence: "Down"
        autoRepeat: false
        enabled: window.liveSlideShortcutsEnabled
        onActivated: window.advanceSlide()
    }

    Shortcut {
        sequence: "Left"
        autoRepeat: false
        enabled: window.liveSlideShortcutsEnabled
        onActivated: window.reverseSlide()
    }

    Shortcut {
        sequence: "Up"
        autoRepeat: false
        enabled: window.liveSlideShortcutsEnabled
        onActivated: window.reverseSlide()
    }

    // Resize Handles and Window Border (hide on macOS)
    Item {
        parent: Overlay.overlay
        anchors.fill: parent
        z: 9999
        visible: Qt.platform.os !== "osx"
        
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: palette.mid
            border.width: 1
        }
        
        MouseArea {
            id: topEdge
            height: 5
            anchors { top: parent.top; left: parent.left; right: parent.right; leftMargin: 5; rightMargin: 5 }
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            id: bottomEdge
            height: 5
            anchors { bottom: parent.bottom; left: parent.left; right: parent.right; leftMargin: 5; rightMargin: 5 }
            cursorShape: Qt.SizeVerCursor
            onPressed: window.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            id: leftEdge
            width: 5
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom; topMargin: 5; bottomMargin: 5 }
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            id: rightEdge
            width: 5
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom; topMargin: 5; bottomMargin: 5 }
            cursorShape: Qt.SizeHorCursor
            onPressed: window.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            id: topLeftCorner
            width: 5; height: 5
            anchors { top: parent.top; left: parent.left }
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea {
            id: topRightCorner
            width: 5; height: 5
            anchors { top: parent.top; right: parent.right }
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea {
            id: bottomLeftCorner
            width: 5; height: 5
            anchors { bottom: parent.bottom; left: parent.left }
            cursorShape: Qt.SizeBDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea {
            id: bottomRightCorner
            width: 5; height: 5
            anchors { bottom: parent.bottom; right: parent.right }
            cursorShape: Qt.SizeFDiagCursor
            onPressed: window.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
        }
    }

    Loader {
        id: splashLoader
        anchors.fill: parent
        z: 99999 // Force it over everything
        active: false
        Component.onCompleted: {
            if (!AppContext.settingsManager.disableSplash) {
                active = true
            }
        }
        sourceComponent: Component {
            Image {
                id: splashImage
                anchors.fill: parent
                source: "qrc:/fohmedia/images/splash.png" // Loads the image we added to the QRC file
                fillMode: Image.PreserveAspectFit
                // Fade out animation
                NumberAnimation on opacity {
                    id: fadeOut
                    to: 0
                    duration: 500
                    running: false
                    onFinished: splashLoader.active = false
                }
                // Start the fade out after 2 seconds
                Timer {
                    interval: 2000
                    running: true
                    onTriggered: fadeOut.start()
                }
            }
        }
    }

    header: ToolBar {
        height: 50
        // Handle window dragging from the titlebar if frameless
        MouseArea {
            anchors.fill: parent
            enabled: Qt.platform.os !== "osx"
            onPressed: window.startSystemMove()
            onDoubleClicked: {
                if (window.visibility === Window.Maximized) {
                    window.showNormal()
                } else {
                    window.showMaximized()
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            spacing: 2
            
            // Replaces the Drawer with a Row of tasteful navigation buttons
            RowLayout {
                spacing: 1
                Layout.leftMargin: 10

                property var viewOrder: [
                    "ServicesView.qml",
                    "LyricsEditorView.qml",
                    "LayoutEditorView.qml",
                    "MediaView.qml",
                    "DisplaysView.qml",
                    "SettingsView.qml"
                ]
                property string currentView: "ServicesView.qml"

                function switchToView(view) {
                    if (currentView === view)
                        return

                    stackView.navigationDirection =
                            viewOrder.indexOf(view) > viewOrder.indexOf(currentView) ? 1 : -1
                    currentView = view
                    stackView.replace(view)
                }

                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Services"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "ServicesView.qml"
                    palette.buttonText: parent.currentView === "ServicesView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("ServicesView.qml")
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Slide Decks"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "LyricsEditorView.qml"
                    palette.buttonText: parent.currentView === "LyricsEditorView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("LyricsEditorView.qml")
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Layouts"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "LayoutEditorView.qml"
                    palette.buttonText: parent.currentView === "LayoutEditorView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("LayoutEditorView.qml")
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Media"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "MediaView.qml"
                    palette.buttonText: parent.currentView === "MediaView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("MediaView.qml")
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Displays"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "DisplaysView.qml"
                    palette.buttonText: parent.currentView === "DisplaysView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("DisplaysView.qml")
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "Settings"
                    font.pixelSize: Qt.platform.os === "osx" || Qt.platform.os === "macos" ? 13 : 15
                    font.bold: parent.currentView === "SettingsView.qml"
                    palette.buttonText: parent.currentView === "SettingsView.qml" ? window.palette.highlight : window.palette.buttonText
                    onClicked: parent.switchToView("SettingsView.qml")
                }
            }
            
            Item { Layout.fillWidth: true } // Spacer
            
            FohIconButton {
                id: presentButton
                readonly property bool isLive: Boolean(AppContext.displayEngine && AppContext.displayEngine.isRunning)
                iconName: isLive ? "present-stop" : "present-start"
                iconSize: 20
                implicitWidth: 34
                implicitHeight: 32
                destructive: isLive
                checked: isLive
                tooltipText: isLive ? "Stop Show" : "Present Show"
                tooltipShortcut: "Ctrl+Alt+P"
                onClicked: window.togglePresentation()
            }

            // Window Controls (hide on macOS)
            RowLayout {
                visible: Qt.platform.os !== "osx"
                spacing: 0
                
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "\u2014" // Minimize
                    onClicked: window.showMinimized()
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: window.visibility === Window.Maximized ? "\u2750" : "\u25A1" // Restore/Maximize
                    onClicked: {
                        if (window.visibility === Window.Maximized)
                            window.showNormal()
                        else
                            window.showMaximized()
                    }
                }
                ToolButton {
                    focusPolicy: Qt.NoFocus
                    text: "\u2715" // Close
                    onClicked: window.close()
                    palette.buttonText: hovered ? "#ff4444" : window.palette.buttonText
                }
            }
        }
    }

    Binding {
        target: AppContext.displayEngine
        property: "transitionType"
        value: AppContext.settingsManager.transitionType
    }

    Binding {
        target: AppContext.displayEngine
        property: "transitionDurationMs"
        value: AppContext.settingsManager.transitionDurationMs
    }

    StackView {
        id: stackView
        anchors.fill: parent
        initialItem: "ServicesView.qml"
        // +1 means navigating right/forward; -1 means left/backward.
        property int navigationDirection: 1

        replaceEnter: Transition {
            NumberAnimation {
                property: "x"
                from: stackView.navigationDirection * stackView.width
                to: 0
                duration: 240
                easing.type: Easing.OutCubic
            }
        }
        replaceExit: Transition {
            NumberAnimation {
                property: "x"
                from: 0
                to: -stackView.navigationDirection * stackView.width
                duration: 240
                easing.type: Easing.OutCubic
            }
        }
    }

    Connections {
        target: AppContext.displayEngine
        function onAdvanceSlideRequested() {
            window.advanceSlide()
        }
        function onRetreatSlideRequested() {
            window.reverseSlide()
        }
    }

    FohDialog {
        id: confirmStopPresentationDialog
        title: "Stop Presentation"
        subtitle: "Live display outputs will be disconnected"
        iconName: "present-stop"
        destructive: true
        acceptText: "Stop Show"
        rejectText: "Cancel"
        width: 430

        contentItem: Label {
            text: "Are you sure you want to stop presenting to all active displays?"
            wrapMode: Text.WordWrap
            font.pixelSize: 13
            color: "#d8dae4"
            lineHeight: 1.4
        }

        onAccepted: {
            if (AppContext.displayEngine) {
                AppContext.displayEngine.stop()
            }
        }

        onClosed: {
            Qt.callLater(function() {
                if (stackView.currentItem && typeof stackView.currentItem.forceSlideGridFocus === "function") {
                    stackView.currentItem.forceSlideGridFocus()
                }
            })
        }
    }
}

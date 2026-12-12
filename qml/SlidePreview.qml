import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Window
import QtMultimedia
import QtQuick.Effects

Rectangle {
    id: root

    property string layoutName: "Default"
    property string slideText: ""
    property string nextSlideText: ""
    property bool showBackground: false
    property string globalBackgroundMedia: ""
    property string foregroundMedia: ""
    property bool allowImageFallback: false
    
    property bool renderBackground: true
    property bool renderText: true
    property bool renderTimers: true

    property bool _isDisabled: root.layoutName === "Disabled"
    readonly property real dpr: (Screen.devicePixelRatio > 0) ? Screen.devicePixelRatio : 1.0

    // True when no foreground slide image is needed or the active slide image has finished decoding.
    readonly property bool foregroundImageReady:
        !slideImageBox.visible ||
        slideImageItem.source.toString() === "" ||
        slideImageItem.status === Image.Ready ||
        slideImageItem.status === Image.Error

    // Reactive revision counter so layoutSaved refreshes layoutProps WITHOUT breaking the layoutName binding
    property int layoutRevision: 0
    property var layoutProps: {
        void root.layoutRevision;
        return AppContext.showModel.getLayoutProperties(root.layoutName);
    }
    
    Connections {
        target: AppContext.layoutEditorModel
        function onLayoutSaved(savedLayoutName) {
            let normSaved = (savedLayoutName || "").replace(/\.fohl$/i, "").toLowerCase();
            let normCur = (root.layoutName || "").replace(/\.fohl$/i, "").toLowerCase();
            if (normSaved === normCur) {
                root.layoutRevision++;
            }
        }
    }

    function isColorTransparent(c) {
        if (!c) return false
        if (typeof c === "string") {
            let s = c.trim().toLowerCase()
            if (s === "transparent" || s === "#00000000" || s === "rgba(0,0,0,0)" || s === "rgba(0, 0, 0, 0)") return true
            if (s.startsWith("#") && s.length === 9) {
                let alpha = parseInt(s.substring(1, 3), 16)
                if (alpha === 0) return true
            }
        }
        return Qt.colorEqual(c, "transparent") || Qt.colorEqual(c, "#00000000")
    }

    property bool isTransparentLayout: {
        if (!layoutProps || layoutProps.backgroundColor === undefined) return false
        return isColorTransparent(layoutProps.backgroundColor)
    }

    color: {
        if (root._isDisabled) {
            return root.renderBackground ? "#000000" : "transparent";
        }
        if (!root.renderBackground) {
            return "transparent";
        }
        if (!root.showBackground) {
            return "#000000";
        }
        if (layoutProps && layoutProps.backgroundColor !== undefined) {
            if (root.isTransparentLayout) {
                return "transparent";
            }
            return layoutProps.backgroundColor;
        }
        return "#000000";
    }
    clip: true
    antialiasing: true

    property bool quickEditEnabled: false
    property int textRenderType: TextEdit.QtRendering
    
    signal textEditFinished(string newText)
    signal editingStarted()
    signal exitTextEditRequested()

    // Internal mapping of text alignment enum values from Qt::Alignment
    function getHAlign(alignment) {
        if (!alignment) return TextEdit.AlignHCenter;
        if (alignment & Qt.AlignLeft) return TextEdit.AlignLeft;
        if (alignment & Qt.AlignRight) return TextEdit.AlignRight;
        return TextEdit.AlignHCenter; // Default for Qt.AlignHCenter
    }

    function getVAlign(alignment) {
        if (!alignment) return TextEdit.AlignVCenter;
        if (alignment & Qt.AlignTop) return TextEdit.AlignTop;
        if (alignment & Qt.AlignBottom) return TextEdit.AlignBottom;
        return TextEdit.AlignVCenter; // Default for Qt.AlignVCenter
    }

    Item {
        id: layoutContainer
        visible: !root._isDisabled
        // Original layout dimensions
        width: layoutProps.width ? layoutProps.width : 1920
        height: layoutProps.height ? layoutProps.height : 1080

        anchors.centerIn: parent
        // Scale to fit the bounds of the SlidePreview while preserving aspect ratio
        readonly property real layoutScale: Math.min(root.width / Math.max(1, layoutContainer.width), root.height / Math.max(1, layoutContainer.height))
        transform: Scale {
            origin.x: layoutContainer.width / 2
            origin.y: layoutContainer.height / 2
            xScale: layoutContainer.layoutScale
            yScale: layoutContainer.layoutScale
        }
        
        Image {
            anchors.fill: parent
            z: -100
            source: {
                if (!root.renderBackground || !root.showBackground || root.isTransparentLayout) return "";
                if (root.width <= 0 || root.height <= 0) return "";
                
                var url = "";
                if (root.globalBackgroundMedia !== "") {
                    // Check if it's already a full URL or needs resolution
                    if (root.globalBackgroundMedia.startsWith("qrc:/")) {
                        url = root.globalBackgroundMedia;
                    } else {
                        url = AppContext.getImageProviderUrl(root.globalBackgroundMedia, true);
                    }
                } else if (layoutProps && layoutProps.backgroundUrl) {
                    url = AppContext.getImageProviderUrl(layoutProps.backgroundUrl, true);
                }
                
                if (url !== "") {
                    var lower = url.toString().toLowerCase();
                    if (lower.endsWith(".mp4") || lower.endsWith(".mov") || lower.endsWith(".avi") || lower.endsWith(".mkv") || lower.endsWith(".webm")) {
                        return ""; // Do not try to load videos as images
                    }
                    return url.toString();
                }
                
                return "";
            }
            fillMode: Image.PreserveAspectCrop
            sourceSize: Qt.size(
                Math.max(128, Math.min(3840, Math.ceil((root.width * root.dpr) / 128) * 128)),
                Math.max(128, Math.min(2160, Math.ceil((root.height * root.dpr) / 128) * 128))
            )
            asynchronous: true
            smooth: true
            visible: root.renderBackground && source.toString() !== ""
        }

        // Layout-driven Slide Image bounding box (strict on live displays & monitors)
        Item {
            id: slideImageBox
            visible: root.foregroundMedia !== "" && root.renderText && layoutProps && layoutProps.hasSlideImage === true
            x: (layoutProps && layoutProps.slideImageBoundsX !== undefined) ? layoutProps.slideImageBoundsX : 0
            y: (layoutProps && layoutProps.slideImageBoundsY !== undefined) ? layoutProps.slideImageBoundsY : 0
            width: (layoutProps && layoutProps.slideImageBoundsWidth !== undefined) ? layoutProps.slideImageBoundsWidth : layoutContainer.width
            height: (layoutProps && layoutProps.slideImageBoundsHeight !== undefined) ? layoutProps.slideImageBoundsHeight : layoutContainer.height
            z: (layoutProps && layoutProps.slideImageZOrder !== undefined) ? layoutProps.slideImageZOrder : 0
            clip: true

            readonly property int cornerRadius: (layoutProps && layoutProps.slideImageCornerRadius > 0) ? layoutProps.slideImageCornerRadius : 0
            readonly property int borderWidth: (layoutProps && layoutProps.slideImageBorderWidth > 0) ? layoutProps.slideImageBorderWidth : 0
            readonly property string fitMode: (layoutProps && layoutProps.slideImageFitMode) ? layoutProps.slideImageFitMode : "fit"
            readonly property real displayScale: Math.max(0.1, layoutContainer.layoutScale * root.dpr)
            readonly property int targetDecodeW: Math.max(64, Math.min(3840, Math.ceil((width * displayScale) / 64) * 64))
            readonly property int targetDecodeH: Math.max(64, Math.min(2160, Math.ceil((height * displayScale) / 64) * 64))

            Image {
                id: slideImageItem
                anchors.fill: parent
                source: {
                    if (!slideImageBox.visible || root.width <= 0 || root.height <= 0) return "";
                    if (root.foregroundMedia.startsWith("qrc:/")) {
                        return root.foregroundMedia;
                    }
                    return AppContext.getImageProviderUrl(root.foregroundMedia, slideImageBox.fitMode === "fill");
                }
                fillMode: {
                    if (slideImageBox.fitMode === "fill") return Image.PreserveAspectCrop;
                    if (slideImageBox.fitMode === "stretch") return Image.Stretch;
                    return Image.PreserveAspectFit;
                }
                sourceSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                asynchronous: true
                smooth: true
                // Zero FBO overhead when cornerRadius === 0 or hidden; cap FBO to decoded pixel size
                property bool hasLoadedFrame: false
                onStatusChanged: {
                    if (status === Image.Ready) {
                        hasLoadedFrame = true;
                    } else if (status === Image.Null || status === Image.Error) {
                        hasLoadedFrame = false;
                    }
                }
                onSourceChanged: {
                    if (source.toString() === "") {
                        hasLoadedFrame = false;
                    }
                }
                visible: slideImageBox.cornerRadius === 0
                layer.enabled: slideImageBox.visible && slideImageBox.cornerRadius > 0
                layer.textureSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                layer.smooth: true
            }

            Rectangle {
                id: slideImageMask
                anchors.fill: parent
                radius: slideImageBox.cornerRadius
                color: "white"
                visible: false
                layer.enabled: slideImageBox.visible && slideImageBox.cornerRadius > 0
                layer.textureSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                layer.smooth: true
            }

            Loader {
                anchors.fill: parent
                active: slideImageBox.visible && slideImageBox.cornerRadius > 0
                sourceComponent: Component {
                    MultiEffect {
                        source: slideImageItem
                        maskEnabled: true
                        maskSource: slideImageMask
                        visible: slideImageItem.status === Image.Ready || (slideImageItem.status === Image.Loading && slideImageItem.hasLoadedFrame)
                    }
                }
            }

            Rectangle {
                anchors.fill: parent
                color: "transparent"
                radius: slideImageBox.cornerRadius
                border.width: slideImageBox.borderWidth
                border.color: (layoutProps && layoutProps.slideImageBorderColor) ? layoutProps.slideImageBorderColor : "#ffffff"
                visible: slideImageBox.borderWidth > 0
                antialiasing: true
            }
        }

        // Thumbnail fallback for ServicesView slide cards when assigned layout lacks a Slide Image box
        Image {
            id: fallbackSlideImage
            anchors.fill: parent
            z: -50
            visible: root.allowImageFallback && root.foregroundMedia !== "" && root.renderText && (!layoutProps || layoutProps.hasSlideImage !== true)
            source: {
                if (!visible || root.width <= 0 || root.height <= 0) return "";
                if (root.foregroundMedia.startsWith("qrc:/")) {
                    return root.foregroundMedia;
                }
                return AppContext.getImageProviderUrl(root.foregroundMedia);
            }
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(
                Math.max(128, Math.min(1920, Math.ceil((root.width * root.dpr) / 128) * 128)),
                Math.max(128, Math.min(1080, Math.ceil((root.height * root.dpr) / 128) * 128))
            )
            asynchronous: true
            smooth: true
        }

        TextEdit {
            id: textEditItem
            visible: root.renderText && root.quickEditEnabled && (!layoutProps || layoutProps.hasMainText !== false)
            enabled: visible
            z: (layoutProps && layoutProps.mainTextZOrder !== undefined) ? layoutProps.mainTextZOrder : 1
            x: layoutProps.textBoundsX !== undefined ? layoutProps.textBoundsX : 0
            y: layoutProps.textBoundsY !== undefined ? layoutProps.textBoundsY : 0
            width: layoutProps.textBoundsWidth !== undefined ? layoutProps.textBoundsWidth : layoutContainer.width
            height: layoutProps.textBoundsHeight !== undefined ? layoutProps.textBoundsHeight : layoutContainer.height

            text: root.slideText
            color: layoutProps.fontColor ? layoutProps.fontColor : "#ffffff"
            font.family: layoutProps.fontFamily ? layoutProps.fontFamily : "Bebas Neue"
            font.pixelSize: layoutProps.fontSize ? layoutProps.fontSize : 90
            font.bold: layoutProps.isBold ? true : false
            font.italic: layoutProps.isItalic ? true : false
            font.capitalization: layoutProps.allCaps ? Font.AllUppercase : Font.MixedCase
            
            horizontalAlignment: root.getHAlign(layoutProps.alignment)
            verticalAlignment: root.getVAlign(layoutProps.alignment)
            wrapMode: TextEdit.WordWrap
            textFormat: TextEdit.PlainText
            renderType: root.textRenderType
            readOnly: false
            selectByMouse: true
            cursorVisible: activeFocus
            
            onVisibleChanged: {
                if (!visible && focus) {
                    focus = false
                }
            }
            
            cursorDelegate: Component {
                Rectangle {
                    // Compensate for the massive scale-down so the cursor is always at least ~2 physical pixels wide
                    width: Math.max(2, 2 * (layoutContainer.width / Math.max(1, root.width)))
                    color: layoutProps.fontColor ? layoutProps.fontColor : "#ffffff"
                    visible: textEditItem.cursorVisible
                }
            }
            
            onTextChanged: {
                if (root.quickEditEnabled && activeFocus) {
                    root.textEditFinished(text)
                }
            }
            
            onActiveFocusChanged: {
                if (activeFocus && root.quickEditEnabled) {
                    root.editingStarted()
                }
            }

            Keys.onEscapePressed: (event) => {
                textEditItem.focus = false
                root.exitTextEditRequested()
                event.accepted = true
            }
        }

        Text {
            id: textDisplayItem
            visible: root.renderText && !root.quickEditEnabled && (!layoutProps || layoutProps.hasMainText !== false)
            z: (layoutProps && layoutProps.mainTextZOrder !== undefined) ? layoutProps.mainTextZOrder : 1
            x: textEditItem.x
            y: textEditItem.y
            width: textEditItem.width
            height: textEditItem.height
            text: textEditItem.text
            color: textEditItem.color
            font: textEditItem.font
            horizontalAlignment: textEditItem.horizontalAlignment
            verticalAlignment: textEditItem.verticalAlignment
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            lineHeight: 1.0
            lineHeightMode: Text.ProportionalHeight
            renderType: root.textRenderType
            renderTypeQuality: Text.HighRenderTypeQuality
        }
        
        Text {
            id: nextTextEditItem
            z: (layoutProps && layoutProps.nextTextZOrder !== undefined) ? layoutProps.nextTextZOrder : 2
            x: layoutProps.nextTextBoundsX !== undefined ? layoutProps.nextTextBoundsX : 0
            y: layoutProps.nextTextBoundsY !== undefined ? layoutProps.nextTextBoundsY : layoutContainer.height / 2
            width: layoutProps.nextTextBoundsWidth !== undefined ? layoutProps.nextTextBoundsWidth : layoutContainer.width
            height: layoutProps.nextTextBoundsHeight !== undefined ? layoutProps.nextTextBoundsHeight : layoutContainer.height / 2

            text: root.nextSlideText
            color: layoutProps.nextFontColor ? layoutProps.nextFontColor : "#ffffff"
            font.family: layoutProps.nextFontFamily ? layoutProps.nextFontFamily : "Bebas Neue"
            font.pixelSize: layoutProps.nextFontSize ? layoutProps.nextFontSize : 60
            font.bold: layoutProps.nextIsBold ? true : false
            font.italic: layoutProps.nextIsItalic ? true : false
            font.capitalization: layoutProps.nextAllCaps ? Font.AllUppercase : Font.MixedCase
            
            horizontalAlignment: root.getHAlign(layoutProps.nextAlignment)
            verticalAlignment: root.getVAlign(layoutProps.nextAlignment)
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            lineHeight: 1.0
            lineHeightMode: Text.ProportionalHeight
            renderType: root.textRenderType
            renderTypeQuality: Text.HighRenderTypeQuality
            visible: root.renderText && root.nextSlideText !== "" && layoutProps.hasNextText === true
        }
        
        // Render Timers directly in layoutContainer so zOrder interleaves with text/images
        Repeater {
            model: (root.renderTimers && layoutProps && layoutProps.timers) ? layoutProps.timers : []
            
            delegate: Text {
                property var timerData: modelData
                
                visible: root.renderTimers
                z: (timerData.zOrder !== undefined) ? timerData.zOrder : 10
                x: timerData.bounds ? timerData.bounds.x : 0
                y: timerData.bounds ? timerData.bounds.y : 0
                width: timerData.bounds ? timerData.bounds.width : 0
                height: timerData.bounds ? timerData.bounds.height : 0
                
                text: AppContext.timerManager.getTimerString(timerData.timerId)
                
                Connections {
                    target: AppContext.timerManager
                    function onTimerTicked() {
                        text = AppContext.timerManager.getTimerString(timerData.timerId)
                    }
                    function onTimersChanged() {
                        text = AppContext.timerManager.getTimerString(timerData.timerId)
                    }
                }
                
                color: timerData.fontColor ? timerData.fontColor : "#ffffff"
                font.family: timerData.fontFamily ? timerData.fontFamily : "Bebas Neue"
                font.pixelSize: timerData.fontSize ? timerData.fontSize : 60
                font.bold: timerData.isBold ? true : false
                font.italic: timerData.isItalic ? true : false
                
                horizontalAlignment: root.getHAlign(timerData.alignment)
                verticalAlignment: root.getVAlign(timerData.alignment)
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                lineHeight: 1.0
                lineHeightMode: Text.ProportionalHeight
                renderType: root.textRenderType
                renderTypeQuality: Text.HighRenderTypeQuality
            }
        }
        
        // Render Custom Elements directly in layoutContainer so zOrder interleaves with text/images
        Repeater {
            model: (root.renderText && layoutProps && layoutProps.customElements) ? layoutProps.customElements : []
            
            delegate: Item {
                property var elementData: modelData
                readonly property string elementType: (elementData && elementData.elementId) ? elementData.elementId.split("_")[0] : ""
                
                visible: root.renderText
                z: (elementData && elementData.zOrder !== undefined) ? elementData.zOrder : 11
                x: (elementData && elementData.bounds) ? elementData.bounds.x : 0
                y: (elementData && elementData.bounds) ? elementData.bounds.y : 0
                width: (elementData && elementData.bounds) ? elementData.bounds.width : 0
                height: (elementData && elementData.bounds) ? elementData.bounds.height : 0
                
                Loader {
                    anchors.fill: parent
                    sourceComponent: elementType === "Minimap" ? minimapComponent : textComponent
                }
                
                Component {
                    id: textComponent
                    Text {
                        anchors.fill: parent
                        text: {
                            let de = AppContext.displayEngine
                            if (!de) return ""
                            let type = elementType
                            if (type === "SlideCount") return de.totalSlideCount === 0 ? "" : (de.currentSlideNumber + " / " + de.totalSlideCount)
                            if (type === "GroupSlideCount") return de.totalGroupSlideCount === 0 ? "" : (de.currentGroupSlideIndex + " / " + de.totalGroupSlideCount)
                            if (type === "ComponentName") return de.currentComponentGroupName
                            if (type === "NextComponentName") return de.nextComponentGroupName
                            if (type === "ShowProgress") return AppContext.showModel ? AppContext.showModel.showProgressText : ""
                            return ""
                        }
                        
                        color: elementData.fontColor ? elementData.fontColor : "#ffffff"
                        font.family: elementData.fontFamily ? elementData.fontFamily : "Bebas Neue"
                        font.pixelSize: elementData.fontSize ? elementData.fontSize : 60
                        font.bold: elementData.isBold ? true : false
                        font.italic: elementData.isItalic ? true : false
                        font.capitalization: elementData.allCaps ? Font.AllUppercase : Font.MixedCase
                        
                        horizontalAlignment: root.getHAlign(elementData.alignment)
                        verticalAlignment: root.getVAlign(elementData.alignment)
                        wrapMode: Text.WordWrap
                        textFormat: (elementType === "ShowProgress") ? Text.RichText : Text.PlainText
                        lineHeight: 1.0
                        lineHeightMode: Text.ProportionalHeight
                        renderType: root.textRenderType
                        renderTypeQuality: Text.HighRenderTypeQuality
                    }
                }
                
                Component {
                    id: minimapComponent
                    Row {
                        anchors.fill: parent
                        spacing: 4
                        
                        Repeater {
                            model: AppContext.displayEngine ? AppContext.displayEngine.minimapData : []
                            delegate: Rectangle {
                                width: (parent.width - ((AppContext.displayEngine.minimapData.length - 1) * parent.spacing)) / Math.max(1, AppContext.displayEngine.minimapData.length)
                                height: parent.height
                                
                                color: {
                                    let name = modelData.type || "";
                                    return AppContext.getComponentColor(name, "#2d2d2d");
                                }
                                
                                border.color: "white"
                                border.width: modelData.isActive ? 2 : 0
                                opacity: modelData.isActive ? 1.0 : 0.6
                                radius: 2
                            }
                        }
                    }
                }
            }
        }
        
        MouseArea {
            anchors.fill: parent
            enabled: root.quickEditEnabled
            z: -1 // Behind the TextEdit
            onClicked: {
                textEditItem.forceActiveFocus()
            }
        }
    }
    
    function forceTextEditFocus(moveCursorToEnd) {
        textEditItem.forceActiveFocus()
        if (moveCursorToEnd === true) {
            textEditItem.cursorPosition = textEditItem.text.length
        }
    }
}

import QtQuick
import fohmedia
import QtQuick.Controls
import QtQuick.Window
import QtMultimedia

Rectangle {
    id: root

    property string layoutName: "Default"
    property string slideText: ""
    property string nextSlideText: ""
    property bool showBackground: false
    property string globalBackgroundMedia: ""
    property string globalBackgroundFitMode: "fill"
    property string foregroundMedia: ""
    property bool allowImageFallback: false
    property bool playVideos: false
    property int videoThumbRev: 0
    
    property bool renderBackground: true
    property bool renderText: true
    property bool renderTimers: true
    property bool renderCustomElements: true
    property bool clearForeground: false
    property bool clearBackground: false
    property bool useExplicitMetadata: false
    property string slideCountText: ""
    property string groupSlideCountText: ""
    property string componentGroupName: ""
    property string nextComponentGroupName: ""
    property string showProgressHtml: ""
    property var explicitMinimapTypes: []
    property int explicitMinimapActiveIndex: -1
    property int textRenderQuality: Text.DefaultRenderTypeQuality
    property var sharedLayoutProps: null

    property bool _isDisabled: root.layoutName === "Disabled" || root.layoutName === ""
    readonly property real dpr: (Screen.devicePixelRatio > 0) ? Screen.devicePixelRatio : 1.0

    function quantizeDecodeW(px, maxDim) {
        let target = Math.min(maxDim, Math.max(64, Math.ceil(px)));
        if (target <= 256) return 256;
        if (target <= 512) return 512;
        if (target <= 1024) return 1024;
        if (target <= 1920) return 1920;
        return Math.min(maxDim, 3840);
    }

    function quantizeDecodeH(px, maxDim) {
        let target = Math.min(maxDim, Math.max(64, Math.ceil(px)));
        if (target <= 256) return 256;
        if (target <= 512) return 512;
        if (target <= 1080) return 1080;
        return Math.min(maxDim, 2160);
    }

    function isVideoPath(path) {
        if (!path) return false;
        let lower = path.toString().toLowerCase();
        return lower.endsWith(".mp4") || lower.endsWith(".m4v") || lower.endsWith(".mov") ||
               lower.endsWith(".avi") || lower.endsWith(".mkv") || lower.endsWith(".webm");
    }

    function safeBaseFileName(path) {
        let part = String(path || "").split("/").pop();
        try {
            return decodeURIComponent(part).toLowerCase();
        } catch (e) {
            return part.toLowerCase();
        }
    }

    readonly property bool isForegroundVideo: root.foregroundMedia !== "" && root.isVideoPath(root.foregroundMedia)
    readonly property bool usingDeckBackgroundMedia: !(layoutProps && layoutProps.allowDeckBackground === false) && root.globalBackgroundMedia !== ""
    readonly property bool fitDeckBackgroundMedia: root.usingDeckBackgroundMedia && root.globalBackgroundFitMode === "fit"
    readonly property string effectiveBackgroundPath: {
        if (root.usingDeckBackgroundMedia) {
            return root.globalBackgroundMedia;
        }
        return (layoutProps && layoutProps.backgroundUrl) ? layoutProps.backgroundUrl : "";
    }
    readonly property bool isBackgroundVideo: root.effectiveBackgroundPath !== "" && root.isVideoPath(root.effectiveBackgroundPath)

    Connections {
        target: AppContext.videoMediaModel
        enabled: root.visible && !root.playVideos && (root.isForegroundVideo || root.isBackgroundVideo)
        function onThumbnailReady(readyPath) {
            // Only invalidate when the newly generated thumbnail matches this preview's active video
            let fn = root.safeBaseFileName(readyPath);
            let fgFn = root.isForegroundVideo ? root.safeBaseFileName(root.foregroundMedia) : "";
            let bgFn = root.isBackgroundVideo ? root.safeBaseFileName(root.effectiveBackgroundPath) : "";
            if (!fn || fn === fgFn || fn === bgFn) {
                root.videoThumbRev++;
            }
        }
    }

    // True when no foreground slide media is needed or the active slide image/video has decoded its initial frame.
    readonly property bool foregroundImageReady: {
        if (!slideImageBox.visible) return true;
        if (slideImageBox.useLiveVideoPlayer) {
            return Boolean(slideVideoLoader.item && slideVideoLoader.item.videoReady);
        }
        return slideImageBox.targetSource === "" ||
               (slideImageBox.activeImage.source.toString() === slideImageBox.targetSource &&
                (slideImageBox.activeImage.status === Image.Ready || slideImageBox.activeImage.status === Image.Error));
    }

    // Reactive revision counter so layoutSaved refreshes layoutProps WITHOUT breaking the layoutName binding
    readonly property var _emptyLayoutProps: ({})
    property int layoutRevision: 0
    property var layoutProps: {
        if (root._isDisabled) {
            return root._emptyLayoutProps;
        }
        if (root.sharedLayoutProps !== null) {
            return root.sharedLayoutProps;
        }
        void root.layoutRevision;
        return AppContext.showModel.getLayoutProperties(root.layoutName);
    }
    
    Connections {
        target: AppContext.layoutEditorModel
        enabled: !root._isDisabled && root.sharedLayoutProps === null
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
        if (root.clearBackground) {
            return root.isTransparentLayout ? "transparent" : "#000000";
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
        readonly property real effectiveDisplayScale: Math.max(0.05, layoutScale * root.dpr)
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
                if (!root.visible || !root.renderBackground || !root.showBackground || root.isTransparentLayout) return "";
                if (root.width <= 0 || root.height <= 0) return "";

                var rawPath = root.effectiveBackgroundPath;
                if (rawPath === "") return "";

                if (root.isVideoPath(rawPath)) {
                    if (root.playVideos) return ""; // Live background video handled by LiveOutputWindow video layer
                    void root.videoThumbRev;
                    var bgThumb = AppContext.videoMediaModel ? AppContext.videoMediaModel.thumbnailPathForFile(rawPath) : "";
                    return bgThumb !== "" ? AppContext.getImageProviderUrl(bgThumb, !root.fitDeckBackgroundMedia).toString() : "";
                }
                if (rawPath.startsWith("qrc:/")) {
                    return rawPath;
                }
                return AppContext.getImageProviderUrl(rawPath, !root.fitDeckBackgroundMedia).toString();
            }
            fillMode: root.fitDeckBackgroundMedia ? Image.PreserveAspectFit : Image.PreserveAspectCrop
            horizontalAlignment: Image.AlignHCenter
            verticalAlignment: Image.AlignVCenter
            sourceSize: Qt.size(
                root.quantizeDecodeW(root.width * root.dpr, 3840),
                root.quantizeDecodeH(root.height * root.dpr, 2160)
            )
            asynchronous: true
            smooth: true
            visible: root.renderBackground && !root.clearBackground && source.toString() !== ""
        }

        // Layout-driven Slide Image bounding box (strict on live displays & monitors)
        Item {
            id: slideImageBox
            visible: root.foregroundMedia !== "" && root.renderText && !root.clearForeground && layoutProps && layoutProps.hasSlideImage === true
            x: (layoutProps && layoutProps.slideImageBoundsX !== undefined) ? layoutProps.slideImageBoundsX : 0
            y: (layoutProps && layoutProps.slideImageBoundsY !== undefined) ? layoutProps.slideImageBoundsY : 0
            width: (layoutProps && layoutProps.slideImageBoundsWidth !== undefined) ? layoutProps.slideImageBoundsWidth : layoutContainer.width
            height: (layoutProps && layoutProps.slideImageBoundsHeight !== undefined) ? layoutProps.slideImageBoundsHeight : layoutContainer.height
            z: (layoutProps && layoutProps.slideImageZOrder !== undefined) ? layoutProps.slideImageZOrder : 0

            readonly property int cornerRadius: (layoutProps && layoutProps.slideImageCornerRadius > 0) ? layoutProps.slideImageCornerRadius : 0
            readonly property int borderWidth: (layoutProps && layoutProps.slideImageBorderWidth > 0) ? layoutProps.slideImageBorderWidth : 0
            readonly property string fitMode: (layoutProps && layoutProps.slideImageFitMode) ? layoutProps.slideImageFitMode : "fit"
            readonly property real displayScale: Math.max(0.1, layoutContainer.layoutScale * root.dpr)
            readonly property int targetDecodeW: root.quantizeDecodeW(width * displayScale, 3840)
            readonly property int targetDecodeH: root.quantizeDecodeH(height * displayScale, 2160)
            readonly property int resolvedFillMode: {
                if (fitMode === "fill") return Image.PreserveAspectCrop;
                if (fitMode === "stretch") return Image.Stretch;
                return Image.PreserveAspectFit;
            }
            readonly property bool useLiveVideoPlayer: root.playVideos && root.isForegroundVideo
            readonly property string targetSource: {
                if (!root.visible || !slideImageBox.visible || root.width <= 0 || root.height <= 0) return "";
                if (slideImageBox.useLiveVideoPlayer) return "";
                if (root.isForegroundVideo) {
                    void root.videoThumbRev;
                    let thumb = AppContext.videoMediaModel ? AppContext.videoMediaModel.thumbnailPathForFile(root.foregroundMedia) : "";
                    return thumb !== "" ? AppContext.getImageProviderUrl(thumb, slideImageBox.fitMode === "fill").toString() : "";
                }
                if (root.foregroundMedia.startsWith("qrc:/")) {
                    return root.foregroundMedia;
                }
                return AppContext.getImageProviderUrl(root.foregroundMedia, slideImageBox.fitMode === "fill").toString();
            }

            // Double-buffered Image slots: keep the outgoing frame visible until the incoming
            // async image finishes decoding so direct source cuts never flash black.
            property bool activeIsA: true
            readonly property Image activeImage: activeIsA ? slideImageA : slideImageB
            readonly property Image standbyImage: activeIsA ? slideImageB : slideImageA

            function syncTargetSource() {
                let nextUrl = targetSource;
                if (nextUrl === "") {
                    slideImageA.source = "";
                    slideImageB.source = "";
                    return;
                }
                let act = activeImage;
                let stby = standbyImage;
                if (act.source.toString() === nextUrl) {
                    stby.source = "";
                    return;
                }
                if (act.status === Image.Ready && act.source.toString() !== "") {
                    // Hold current image on active slot while standby decodes the new image
                    stby.source = nextUrl;
                    if (stby.status === Image.Ready || stby.status === Image.Error) {
                        commitStandby();
                    }
                } else {
                    // No frame currently displayed: load directly into the active slot
                    stby.source = "";
                    act.source = nextUrl;
                }
            }

            function commitStandby() {
                let nextUrl = targetSource;
                let stby = standbyImage;
                if (nextUrl === "" || stby.source.toString() !== nextUrl) return;
                if (stby.status !== Image.Ready && stby.status !== Image.Error) return;
                let oldActive = activeImage;
                activeIsA = !activeIsA;
                oldActive.source = "";
            }

            onTargetSourceChanged: syncTargetSource()
            Component.onCompleted: syncTargetSource()

            Image {
                id: slideImageA
                anchors.fill: parent
                fillMode: slideImageBox.resolvedFillMode
                sourceSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                asynchronous: true
                smooth: true
                readonly property bool isActiveSlot: slideImageBox.activeIsA
                readonly property bool hasImageSource: !slideImageBox.useLiveVideoPlayer && source.toString() !== ""
                visible: !slideImageBox.useLiveVideoPlayer && slideImageBox.cornerRadius === 0 && (isActiveSlot || hasImageSource)
                opacity: isActiveSlot ? 1.0 : 0.0
                z: isActiveSlot ? 1 : 0
                // Never allocate a 4K offscreen FBO texture when live video is active or slot is empty
                layer.enabled: root.visible && slideImageBox.visible && slideImageBox.cornerRadius > 0 && isActiveSlot && hasImageSource
                layer.textureSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                layer.smooth: true

                onStatusChanged: {
                    if (!isActiveSlot && (status === Image.Ready || status === Image.Error)) {
                        slideImageBox.commitStandby();
                    }
                }
            }

            Image {
                id: slideImageB
                anchors.fill: parent
                fillMode: slideImageBox.resolvedFillMode
                sourceSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                asynchronous: true
                smooth: true
                readonly property bool isActiveSlot: !slideImageBox.activeIsA
                readonly property bool hasImageSource: !slideImageBox.useLiveVideoPlayer && source.toString() !== ""
                visible: !slideImageBox.useLiveVideoPlayer && slideImageBox.cornerRadius === 0 && (isActiveSlot || hasImageSource)
                opacity: isActiveSlot ? 1.0 : 0.0
                z: isActiveSlot ? 1 : 0
                layer.enabled: root.visible && slideImageBox.visible && slideImageBox.cornerRadius > 0 && isActiveSlot && hasImageSource
                layer.textureSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                layer.smooth: true

                onStatusChanged: {
                    if (!isActiveSlot && (status === Image.Ready || status === Image.Error)) {
                        slideImageBox.commitStandby();
                    }
                }
            }

            // Live Foreground Video Player (muted, plays 1 time from 0:00, freezes on final frame)
            Loader {
                id: slideVideoLoader
                anchors.fill: parent
                z: 2
                active: slideImageBox.useLiveVideoPlayer && root.visible && slideImageBox.visible
                sourceComponent: Component {
                    Item {
                        id: fgVideoContainer
                        anchors.fill: parent
                        property bool videoReady: false
                        visible: slideImageBox.cornerRadius === 0
                        layer.enabled: root.visible && slideImageBox.visible && slideImageBox.cornerRadius > 0
                        layer.textureSize: Qt.size(slideImageBox.targetDecodeW, slideImageBox.targetDecodeH)
                        layer.smooth: true

                        VideoOutput {
                            id: fgVideoOut
                            anchors.fill: parent
                            fillMode: slideImageBox.fitMode === "fill"
                                      ? VideoOutput.PreserveAspectCrop
                                      : (slideImageBox.fitMode === "stretch"
                                         ? VideoOutput.Stretch
                                         : VideoOutput.PreserveAspectFit)
                            endOfStreamPolicy: VideoOutput.KeepLastFrame
                        }

                        Connections {
                            target: fgVideoOut.videoSink
                            enabled: !fgVideoContainer.videoReady
                            function onVideoFrameChanged() {
                                fgVideoContainer.videoReady = true;
                            }
                        }

                        MediaPlayer {
                            id: fgVideoPlayer
                            source: slideVideoLoader.active ? AppContext.getLocalFileUrl(root.foregroundMedia) : ""
                            audioOutput: null
                            loops: 1
                            videoOutput: fgVideoOut

                            onSourceChanged: {
                                fgVideoContainer.videoReady = false;
                                if (source.toString() !== "") {
                                    fgVideoPlayer.position = 0;
                                    fgVideoPlayer.play();
                                } else {
                                    fgVideoPlayer.stop();
                                    fgVideoOut.clearOutput();
                                }
                            }

                            onMediaStatusChanged: {
                                // Only mark fallback-ready on terminal/error states; normal playback waits for
                                // videoSink.onVideoFrameChanged so Cut/Dissolve never swaps before Frame 0 decodes.
                                if (mediaStatus === MediaPlayer.EndOfMedia ||
                                    mediaStatus === MediaPlayer.InvalidMedia ||
                                    mediaStatus === MediaPlayer.NoMedia) {
                                    fgVideoContainer.videoReady = true;
                                }
                            }

                            onErrorOccurred: {
                                fgVideoContainer.videoReady = true;
                            }

                            Component.onDestruction: {
                                fgVideoPlayer.stop();
                                fgVideoOut.clearOutput();
                            }
                        }
                    }
                }
            }

            Loader {
                anchors.fill: parent
                z: 3
                active: root.visible && slideImageBox.visible && slideImageBox.cornerRadius > 0
                sourceComponent: roundedClipComponent
            }

            Rectangle {
                anchors.fill: parent
                z: 4
                color: "transparent"
                radius: slideImageBox.cornerRadius
                border.width: slideImageBox.borderWidth
                border.color: (layoutProps && layoutProps.slideImageBorderColor) ? layoutProps.slideImageBorderColor : "#ffffff"
                visible: slideImageBox.borderWidth > 0
                antialiasing: true
            }
        }

        // Thumbnail fallback for ServicesView slide cards when assigned layout lacks a Slide Media box
        Image {
            id: fallbackSlideImage
            anchors.fill: parent
            z: -50
            visible: root.allowImageFallback && root.foregroundMedia !== "" && root.renderText && !root.clearForeground && (!layoutProps || layoutProps.hasSlideImage !== true)
            source: {
                if (!root.visible || !visible || root.width <= 0 || root.height <= 0) return "";
                if (root.isForegroundVideo) {
                    void root.videoThumbRev;
                    let thumb = AppContext.videoMediaModel ? AppContext.videoMediaModel.thumbnailPathForFile(root.foregroundMedia) : "";
                    return thumb !== "" ? AppContext.getImageProviderUrl(thumb).toString() : "";
                }
                if (root.foregroundMedia.startsWith("qrc:/")) {
                    return root.foregroundMedia;
                }
                return AppContext.getImageProviderUrl(root.foregroundMedia);
            }
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(
                root.quantizeDecodeW(root.width * root.dpr, 1920),
                root.quantizeDecodeH(root.height * root.dpr, 1080)
            )
            asynchronous: true
            smooth: true
        }

        // Lazy-gated: zero TextDropShadow QQuickItems or bindings instantiated when shadowEnabled is false or slide text is empty
        Loader {
            id: mainTextShadowLoader
            active: Boolean(layoutProps && layoutProps.shadowEnabled) &&
                    root.renderText && !root.clearForeground &&
                    (!layoutProps || layoutProps.hasMainText !== false) &&
                    ((root.quickEditEnabled && textEditLoader.item) ? textEditLoader.item.text !== "" : root.slideText !== "")
            z: (layoutProps && layoutProps.mainTextZOrder !== undefined) ? layoutProps.mainTextZOrder : 1
            x: layoutProps.textBoundsX !== undefined ? layoutProps.textBoundsX : 0
            y: layoutProps.textBoundsY !== undefined ? layoutProps.textBoundsY : 0
            width: layoutProps.textBoundsWidth !== undefined ? layoutProps.textBoundsWidth : layoutContainer.width
            height: layoutProps.textBoundsHeight !== undefined ? layoutProps.textBoundsHeight : layoutContainer.height
            sourceComponent: TextDropShadow {
                objectName: "mainTextShadow"
                anchors.fill: parent
                text: {
                    let raw = (root.quickEditEnabled && textEditLoader.item) ? textEditLoader.item.text : root.slideText;
                    return raw.endsWith("\n") ? (raw + "\u200B") : raw;
                }
                shadowEnabled: true
                shadowColor: (layoutProps && layoutProps.shadowColor) ? layoutProps.shadowColor : "#c8000000"
                shadowBlur: (layoutProps && layoutProps.shadowBlur !== undefined) ? layoutProps.shadowBlur : 8
                shadowOffsetX: (layoutProps && layoutProps.shadowOffsetX !== undefined) ? layoutProps.shadowOffsetX : 3
                shadowOffsetY: (layoutProps && layoutProps.shadowOffsetY !== undefined) ? layoutProps.shadowOffsetY : 3
                fontFamily: layoutProps.fontFamily ? layoutProps.fontFamily : "Bebas Neue"
                fontSize: layoutProps.fontSize ? layoutProps.fontSize : 90
                isBold: layoutProps.isBold ? true : false
                isItalic: layoutProps.isItalic ? true : false
                allCaps: layoutProps.allCaps ? true : false
                horizontalAlignment: root.getHAlign(layoutProps.alignment)
                verticalAlignment: root.getVAlign(layoutProps.alignment)
                textRenderType: root.textRenderType
                textRenderQuality: root.textRenderQuality
                displayScale: layoutContainer.effectiveDisplayScale
            }
        }

        Loader {
            id: textEditLoader
            active: root.quickEditEnabled && root.renderText && (!layoutProps || layoutProps.hasMainText !== false)
            z: (layoutProps && layoutProps.mainTextZOrder !== undefined) ? layoutProps.mainTextZOrder : 1
            x: layoutProps.textBoundsX !== undefined ? layoutProps.textBoundsX : 0
            y: layoutProps.textBoundsY !== undefined ? layoutProps.textBoundsY : 0
            width: layoutProps.textBoundsWidth !== undefined ? layoutProps.textBoundsWidth : layoutContainer.width
            height: layoutProps.textBoundsHeight !== undefined ? layoutProps.textBoundsHeight : layoutContainer.height
            sourceComponent: textEditComponent
        }

        Text {
            id: textDisplayItem
            objectName: "textDisplayItem"
            visible: root.renderText && !root.clearForeground && !root.quickEditEnabled && (!layoutProps || layoutProps.hasMainText !== false)
            z: (layoutProps && layoutProps.mainTextZOrder !== undefined) ? layoutProps.mainTextZOrder : 1
            x: layoutProps.textBoundsX !== undefined ? layoutProps.textBoundsX : 0
            y: layoutProps.textBoundsY !== undefined ? layoutProps.textBoundsY : 0
            width: layoutProps.textBoundsWidth !== undefined ? layoutProps.textBoundsWidth : layoutContainer.width
            height: layoutProps.textBoundsHeight !== undefined ? layoutProps.textBoundsHeight : layoutContainer.height
            text: visible ? (root.slideText.endsWith("\n") ? (root.slideText + "\u200B") : root.slideText) : ""
            color: layoutProps.fontColor ? layoutProps.fontColor : "#ffffff"
            font.family: layoutProps.fontFamily ? layoutProps.fontFamily : "Bebas Neue"
            font.pixelSize: layoutProps.fontSize ? layoutProps.fontSize : 90
            font.bold: layoutProps.isBold ? true : false
            font.italic: layoutProps.isItalic ? true : false
            font.capitalization: layoutProps.allCaps ? Font.AllUppercase : Font.MixedCase
            horizontalAlignment: root.getHAlign(layoutProps.alignment)
            verticalAlignment: root.getVAlign(layoutProps.alignment)
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            lineHeight: 1.0
            lineHeightMode: Text.ProportionalHeight
            renderType: root.textRenderType
            renderTypeQuality: root.textRenderQuality
        }

        Loader {
            id: nextTextShadowLoader
            active: Boolean(layoutProps && layoutProps.nextShadowEnabled) && nextTextEditItem.visible
            z: nextTextEditItem.z
            x: nextTextEditItem.x
            y: nextTextEditItem.y
            width: nextTextEditItem.width
            height: nextTextEditItem.height
            sourceComponent: TextDropShadow {
                anchors.fill: parent
                text: nextTextEditItem.text
                shadowEnabled: true
                shadowColor: (layoutProps && layoutProps.nextShadowColor) ? layoutProps.nextShadowColor : "#c8000000"
                shadowBlur: (layoutProps && layoutProps.nextShadowBlur !== undefined) ? layoutProps.nextShadowBlur : 8
                shadowOffsetX: (layoutProps && layoutProps.nextShadowOffsetX !== undefined) ? layoutProps.nextShadowOffsetX : 3
                shadowOffsetY: (layoutProps && layoutProps.nextShadowOffsetY !== undefined) ? layoutProps.nextShadowOffsetY : 3
                fontFamily: layoutProps.nextFontFamily ? layoutProps.nextFontFamily : "Bebas Neue"
                fontSize: layoutProps.nextFontSize ? layoutProps.nextFontSize : 60
                isBold: layoutProps.nextIsBold ? true : false
                isItalic: layoutProps.nextIsItalic ? true : false
                allCaps: layoutProps.nextAllCaps ? true : false
                horizontalAlignment: root.getHAlign(layoutProps.nextAlignment)
                verticalAlignment: root.getVAlign(layoutProps.nextAlignment)
                textRenderType: root.textRenderType
                textRenderQuality: root.textRenderQuality
                displayScale: layoutContainer.effectiveDisplayScale
            }
        }
        
        Text {
            id: nextTextEditItem
            visible: root.renderText && !root.clearForeground && root.nextSlideText !== "" && layoutProps.hasNextText === true
            z: (layoutProps && layoutProps.nextTextZOrder !== undefined) ? layoutProps.nextTextZOrder : 2
            x: layoutProps.nextTextBoundsX !== undefined ? layoutProps.nextTextBoundsX : 0
            y: layoutProps.nextTextBoundsY !== undefined ? layoutProps.nextTextBoundsY : layoutContainer.height / 2
            width: layoutProps.nextTextBoundsWidth !== undefined ? layoutProps.nextTextBoundsWidth : layoutContainer.width
            height: layoutProps.nextTextBoundsHeight !== undefined ? layoutProps.nextTextBoundsHeight : layoutContainer.height / 2

            text: visible ? (root.nextSlideText.endsWith("\n") ? (root.nextSlideText + "\u200B") : root.nextSlideText) : ""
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
            renderTypeQuality: root.textRenderQuality
        }
        
        // Render Timers directly in layoutContainer so zOrder interleaves with text/images
        Repeater {
            model: (root.renderTimers && layoutProps && layoutProps.timers) ? layoutProps.timers : []
            
            delegate: Item {
                id: timerDelegate
                property var timerData: modelData
                property string timerString: AppContext.timerManager.getTimerString(timerData.timerId)
                
                visible: root.renderTimers
                z: (timerData.zOrder !== undefined) ? timerData.zOrder : 10
                x: timerData.bounds ? timerData.bounds.x : 0
                y: timerData.bounds ? timerData.bounds.y : 0
                width: timerData.bounds ? timerData.bounds.width : 0
                height: timerData.bounds ? timerData.bounds.height : 0
                
                Connections {
                    target: AppContext.timerManager
                    enabled: root.visible && root.renderTimers
                    function onTimerTicked() {
                        timerDelegate.timerString = AppContext.timerManager.getTimerString(timerDelegate.timerData.timerId)
                    }
                    function onTimersChanged() {
                        timerDelegate.timerString = AppContext.timerManager.getTimerString(timerDelegate.timerData.timerId)
                    }
                }

                Loader {
                    anchors.fill: parent
                    active: Boolean(timerDelegate.timerData && timerDelegate.timerData.shadowEnabled) &&
                            timerDelegate.visible && timerDelegate.timerString !== ""
                    sourceComponent: TextDropShadow {
                        anchors.fill: parent
                        text: timerDelegate.timerString
                        shadowEnabled: true
                        shadowColor: (timerDelegate.timerData && timerDelegate.timerData.shadowColor) ? timerDelegate.timerData.shadowColor : "#c8000000"
                        shadowBlur: (timerDelegate.timerData && timerDelegate.timerData.shadowBlur !== undefined) ? timerDelegate.timerData.shadowBlur : 8
                        shadowOffsetX: (timerDelegate.timerData && timerDelegate.timerData.shadowOffsetX !== undefined) ? timerDelegate.timerData.shadowOffsetX : 3
                        shadowOffsetY: (timerDelegate.timerData && timerDelegate.timerData.shadowOffsetY !== undefined) ? timerDelegate.timerData.shadowOffsetY : 3
                        fontFamily: timerDelegate.timerData.fontFamily ? timerDelegate.timerData.fontFamily : "Bebas Neue"
                        fontSize: timerDelegate.timerData.fontSize ? timerDelegate.timerData.fontSize : 60
                        isBold: timerDelegate.timerData.isBold ? true : false
                        isItalic: timerDelegate.timerData.isItalic ? true : false
                        horizontalAlignment: root.getHAlign(timerDelegate.timerData.alignment)
                        verticalAlignment: root.getVAlign(timerDelegate.timerData.alignment)
                        textRenderType: root.textRenderType
                        textRenderQuality: root.textRenderQuality
                        displayScale: layoutContainer.effectiveDisplayScale
                    }
                }

                Text {
                    anchors.fill: parent
                    text: timerDelegate.timerString
                    color: timerDelegate.timerData.fontColor ? timerDelegate.timerData.fontColor : "#ffffff"
                    font.family: timerDelegate.timerData.fontFamily ? timerDelegate.timerData.fontFamily : "Bebas Neue"
                    font.pixelSize: timerDelegate.timerData.fontSize ? timerDelegate.timerData.fontSize : 60
                    font.bold: timerDelegate.timerData.isBold ? true : false
                    font.italic: timerDelegate.timerData.isItalic ? true : false
                    horizontalAlignment: root.getHAlign(timerDelegate.timerData.alignment)
                    verticalAlignment: root.getVAlign(timerDelegate.timerData.alignment)
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    lineHeight: 1.0
                    lineHeightMode: Text.ProportionalHeight
                    renderType: root.textRenderType
                    renderTypeQuality: root.textRenderQuality
                }
            }
        }
        
        // Render Custom Elements directly in layoutContainer so zOrder interleaves with text/images
        Repeater {
            model: (root.renderText && !root.clearForeground && root.renderCustomElements && layoutProps && layoutProps.customElements) ? layoutProps.customElements : []
            
            delegate: Item {
                id: customElementDelegate
                property var elementData: modelData
                readonly property string elementType: (elementData && elementData.elementId) ? elementData.elementId.split("_")[0] : ""
                
                visible: root.renderText && !root.clearForeground && root.renderCustomElements
                z: (elementData && elementData.zOrder !== undefined) ? elementData.zOrder : 11
                x: (elementData && elementData.bounds) ? elementData.bounds.x : 0
                y: (elementData && elementData.bounds) ? elementData.bounds.y : 0
                width: (elementData && elementData.bounds) ? elementData.bounds.width : 0
                height: (elementData && elementData.bounds) ? elementData.bounds.height : 0
                
                Loader {
                    anchors.fill: parent
                    property var elementData: customElementDelegate.elementData
                    property string elementType: customElementDelegate.elementType
                    sourceComponent: customElementDelegate.elementType === "Minimap" ? minimapComponent : textComponent
                }
            }
        }
        
        MouseArea {
            anchors.fill: parent
            enabled: root.quickEditEnabled
            z: -1 // Behind the TextEdit
            onClicked: {
                if (textEditLoader.item) {
                    textEditLoader.item.forceActiveFocus()
                }
            }
        }
    }

    Component {
        id: roundedClipComponent
        ShaderEffect {
            anchors.fill: parent
            property variant source: slideImageBox.useLiveVideoPlayer ? slideVideoLoader.item : slideImageBox.activeImage
            property vector2d itemSize: Qt.vector2d(Math.max(1, slideImageBox.width), Math.max(1, slideImageBox.height))
            property real cornerRadius: slideImageBox.cornerRadius
            fragmentShader: "qrc:/fohmedia/shaders/rounded_clip.frag.qsb"
            visible: slideImageBox.useLiveVideoPlayer
                     ? Boolean(slideVideoLoader.item && slideVideoLoader.item.videoReady)
                     : (slideImageBox.activeImage.status === Image.Ready)
        }
    }

    Component {
        id: textEditComponent
        TextEdit {
            id: textEditItem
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
    }

    Component {
        id: textComponent
        Item {
            id: customTextWrap
            anchors.fill: parent
            readonly property var elData: parent ? parent.elementData : null
            readonly property string elType: parent ? parent.elementType : ""
            readonly property string resolvedText: {
                let type = elType
                if (root.useExplicitMetadata) {
                    if (type === "SlideCount") return root.slideCountText
                    if (type === "GroupSlideCount") return root.groupSlideCountText
                    if (type === "ComponentName") return root.componentGroupName
                    if (type === "NextComponentName") return root.nextComponentGroupName
                    if (type === "ShowProgress") return root.showProgressHtml
                    return ""
                }
                let de = AppContext.displayEngine
                if (!de) return ""
                if (type === "SlideCount") return de.totalSlideCount === 0 ? "" : (de.currentSlideNumber + " / " + de.totalSlideCount)
                if (type === "GroupSlideCount") return de.totalGroupSlideCount === 0 ? "" : (de.currentGroupSlideIndex + " / " + de.totalGroupSlideCount)
                if (type === "ComponentName") return de.currentComponentGroupName
                if (type === "NextComponentName") return de.nextComponentGroupName
                if (type === "ShowProgress") return AppContext.showModel ? AppContext.showModel.showProgressText : ""
                return ""
            }

            Loader {
                anchors.fill: parent
                active: Boolean(customTextWrap.elData && customTextWrap.elData.shadowEnabled) &&
                        customTextWrap.resolvedText !== ""
                sourceComponent: TextDropShadow {
                    anchors.fill: parent
                    text: customTextWrap.resolvedText
                    shadowEnabled: true
                    shadowColor: (customTextWrap.elData && customTextWrap.elData.shadowColor) ? customTextWrap.elData.shadowColor : "#c8000000"
                    shadowBlur: (customTextWrap.elData && customTextWrap.elData.shadowBlur !== undefined) ? customTextWrap.elData.shadowBlur : 8
                    shadowOffsetX: (customTextWrap.elData && customTextWrap.elData.shadowOffsetX !== undefined) ? customTextWrap.elData.shadowOffsetX : 3
                    shadowOffsetY: (customTextWrap.elData && customTextWrap.elData.shadowOffsetY !== undefined) ? customTextWrap.elData.shadowOffsetY : 3
                    fontFamily: (customTextWrap.elData && customTextWrap.elData.fontFamily) ? customTextWrap.elData.fontFamily : "Bebas Neue"
                    fontSize: (customTextWrap.elData && customTextWrap.elData.fontSize) ? customTextWrap.elData.fontSize : 60
                    isBold: (customTextWrap.elData && customTextWrap.elData.isBold) ? true : false
                    isItalic: (customTextWrap.elData && customTextWrap.elData.isItalic) ? true : false
                    allCaps: (customTextWrap.elData && customTextWrap.elData.allCaps) ? true : false
                    horizontalAlignment: root.getHAlign(customTextWrap.elData ? customTextWrap.elData.alignment : 0)
                    verticalAlignment: root.getVAlign(customTextWrap.elData ? customTextWrap.elData.alignment : 0)
                    textFormat: (customTextWrap.elType === "ShowProgress") ? Text.RichText : Text.PlainText
                    textRenderType: root.textRenderType
                    textRenderQuality: root.textRenderQuality
                    displayScale: layoutContainer.effectiveDisplayScale
                }
            }

            Text {
                anchors.fill: parent
                text: customTextWrap.resolvedText
                color: (customTextWrap.elData && customTextWrap.elData.fontColor) ? customTextWrap.elData.fontColor : "#ffffff"
                font.family: (customTextWrap.elData && customTextWrap.elData.fontFamily) ? customTextWrap.elData.fontFamily : "Bebas Neue"
                font.pixelSize: (customTextWrap.elData && customTextWrap.elData.fontSize) ? customTextWrap.elData.fontSize : 60
                font.bold: (customTextWrap.elData && customTextWrap.elData.isBold) ? true : false
                font.italic: (customTextWrap.elData && customTextWrap.elData.isItalic) ? true : false
                font.capitalization: (customTextWrap.elData && customTextWrap.elData.allCaps) ? Font.AllUppercase : Font.MixedCase
                horizontalAlignment: root.getHAlign(customTextWrap.elData ? customTextWrap.elData.alignment : 0)
                verticalAlignment: root.getVAlign(customTextWrap.elData ? customTextWrap.elData.alignment : 0)
                wrapMode: Text.WordWrap
                textFormat: (customTextWrap.elType === "ShowProgress") ? Text.RichText : Text.PlainText
                lineHeight: 1.0
                lineHeightMode: Text.ProportionalHeight
                renderType: root.textRenderType
                renderTypeQuality: root.textRenderQuality
            }
        }
    }

    Component {
        id: minimapComponent
        Row {
            anchors.fill: parent
            spacing: 4

            Repeater {
                id: minimapRepeater
                model: root.useExplicitMetadata
                       ? (root.explicitMinimapTypes || [])
                       : (AppContext.displayEngine ? AppContext.displayEngine.minimapTypes : [])
                delegate: Rectangle {
                    readonly property bool isActive: root.useExplicitMetadata
                        ? (index === root.explicitMinimapActiveIndex)
                        : (Boolean(AppContext.displayEngine) && (index === AppContext.displayEngine.currentSlideNumber - 1))
                    width: (parent.width - ((minimapRepeater.count - 1) * parent.spacing)) / Math.max(1, minimapRepeater.count)
                    height: parent.height

                    color: {
                        void AppContext.componentColorRevision;
                        return AppContext.getComponentColor(modelData || "", "#2d2d2d");
                    }
                    border.color: "white"
                    border.width: isActive ? 2 : 0
                    opacity: isActive ? 1.0 : 0.6
                    radius: 2
                }
            }
        }
    }
    
    function forceTextEditFocus(moveCursorToEnd) {
        if (textEditLoader.item) {
            textEditLoader.item.forceActiveFocus()
            if (moveCursorToEnd === true) {
                textEditLoader.item.cursorPosition = textEditLoader.item.text.length
            }
        } else if (root.quickEditEnabled) {
            Qt.callLater(function() {
                if (textEditLoader.item) {
                    textEditLoader.item.forceActiveFocus()
                    if (moveCursorToEnd === true) {
                        textEditLoader.item.cursorPosition = textEditLoader.item.text.length
                    }
                }
            })
        }
    }
}

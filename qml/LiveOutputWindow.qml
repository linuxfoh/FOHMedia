import QtQuick
import fohmedia
import QtQuick.Window
import QtQuick.Controls
import QtMultimedia

Rectangle {
    id: root
    color: {
        if (root.isBlankOutput) return root.transparentWhenBlank ? "transparent" : "#000000"
        if (root.isTransparentLayout) return "transparent"
        if (root.clearBackground || bgOpacityAnim.running) return "#000000"
        return root.effectiveBackdropColor
    }
    focus: true

    MouseArea {
        anchors.fill: parent
        z: 999999
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        cursorShape: AppContext.settingsManager.hidePointer ? Qt.BlankCursor : Qt.ArrowCursor
    }

    Component.onCompleted: forceActiveFocus()

    Keys.onPressed: (event) => {
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        let win = root.Window.window
        if (win) {
            if (event.key === Qt.Key_F) {
                if (win.visibility === Window.FullScreen) {
                    win.visibility = Window.Windowed
                } else {
                    win.visibility = Window.FullScreen
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Escape) {
                if (win.visibility === Window.FullScreen) {
                    win.visibility = Window.Windowed
                    event.accepted = true
                }
            } else if (event.key === Qt.Key_Space || event.key === Qt.Key_Right || event.key === Qt.Key_Down) {
                if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
                    AppContext.displayEngine.requestAdvanceSlide()
                    event.accepted = true
                }
            } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Up) {
                if (AppContext.displayEngine && AppContext.displayEngine.isRunning) {
                    AppContext.displayEngine.requestRetreatSlide()
                    event.accepted = true
                }
            }
        }
    }

    property string layoutName: ""
    property bool transparentWhenBlank: false
    readonly property bool isBlankOutput: root.layoutName === "" || root.layoutName === "Disabled"
    property string slideText: ""
    property string nextSlideText: ""
    property bool isStage: false
    property string globalBackgroundMedia: ""
    property string globalBackgroundFitMode: "fill"
    property string foregroundMedia: ""
    property string transitionType: "Cut"
    property int transitionDurationMs: 0
    property int currentSlideIndex: -1
    property bool clearForeground: false
    property bool clearBackground: false
    property bool screenLocked: false

    // Explicit per-slide metadata so locked displays & delayed audience transitions never drift via singletons
    property string slideCountText: ""
    property string groupSlideCountText: ""
    property string componentGroupName: ""
    property string nextComponentGroupName: ""
    property string showProgressHtml: ""
    property var minimapTypes: []
    property int minimapActiveIndex: -1

    readonly property string effectiveSlideText: root.clearForeground ? "" : root.slideText
    readonly property string effectiveNextSlideText: root.clearForeground ? "" : root.nextSlideText
    readonly property string effectiveForegroundMedia: root.clearForeground ? "" : root.foregroundMedia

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

    function isVideo(path) {
        if (!path) return false
        var lower = path.toString().toLowerCase()
        return lower.endsWith(".mp4") || lower.endsWith(".m4v") || lower.endsWith(".mov") ||
               lower.endsWith(".avi") || lower.endsWith(".mkv") || lower.endsWith(".webm")
    }

    readonly property var _emptyLayoutProps: ({})
    property int layoutRevision: 0
    property var layoutProps: {
        if (root.isBlankOutput) return root._emptyLayoutProps;
        void root.layoutRevision;
        return AppContext.showModel.getLayoutProperties(root.layoutName);
    }
    Connections {
        target: AppContext.layoutEditorModel
        enabled: !root.screenLocked && !root.isBlankOutput
        function onLayoutSaved(savedLayoutName) {
            let normSaved = (savedLayoutName || "").replace(/\.fohl$/i, "").toLowerCase();
            let normCur = (root.layoutName || "").replace(/\.fohl$/i, "").toLowerCase();
            if (normSaved === normCur) {
                root.layoutRevision++;
                if (root.dissolving && root.useShaderDissolve) {
                    sourceLayerA.scheduleUpdate();
                    sourceLayerB.scheduleUpdate();
                }
            }
        }
    }
    property bool isTransparentLayout: {
        if (!layoutProps || layoutProps.backgroundColor === undefined) return false
        return isColorTransparent(layoutProps.backgroundColor)
    }

    // ── Single Resolved Background (Layout OR Slide Deck, Never Both) ──
    readonly property bool allowDeckBackground: !(root.layoutProps && root.layoutProps.allowDeckBackground === false)
    readonly property bool usingDeckBackgroundMedia:
        !root.isBlankOutput && !root.isTransparentLayout && !root.isStage &&
        root.allowDeckBackground && root.globalBackgroundMedia !== ""
    readonly property string effectiveBackgroundMedia: {
        if (root.isBlankOutput || root.isTransparentLayout) return ""
        if (root.usingDeckBackgroundMedia) return root.globalBackgroundMedia
        if (root.layoutProps && root.layoutProps.backgroundUrl) return root.layoutProps.backgroundUrl
        return ""
    }
    readonly property bool effectiveBackgroundIsVideo:
        root.effectiveBackgroundMedia !== "" && root.isVideo(root.effectiveBackgroundMedia)
    readonly property string effectiveBackgroundFitMode:
        (root.usingDeckBackgroundMedia && root.globalBackgroundFitMode === "fit") ? "fit" : "fill"
    readonly property string effectiveBackgroundVideo:
        root.effectiveBackgroundIsVideo ? root.effectiveBackgroundMedia : ""
    property bool hasGlobalVideo: root.effectiveBackgroundIsVideo
    readonly property string effectiveBackdropColor: {
        if (root.isBlankOutput) return root.transparentWhenBlank ? "transparent" : "#000000"
        if (root.isTransparentLayout) return "transparent"
        if (root.layoutProps && root.layoutProps.backgroundColor !== undefined) {
            return root.layoutProps.backgroundColor
        }
        return "#000000"
    }

    // The text/layout currently displayed on the active audience foreground layer.
    // Kept in sync with DisplayEngine's audienceAlreadyMatches checks.
    property string displayedLayoutName: layoutName
    property string displayedSlideText: effectiveSlideText
    property string displayedNextSlideText: effectiveNextSlideText
    property string displayedForegroundMedia: effectiveForegroundMedia
    property bool displayedClearForeground: clearForeground

    property int lastSlideIndex: -1
    property bool lastClearForeground: false
    property bool bgTransitionInitialized: false
    property bool lastClearBackground: false
    property bool bgFullyCleared: false

    // Ping-pong foreground layer state for zero-flash GPU cross-dissolve
    property bool activeIsA: true
    readonly property Item activeLayer: activeIsA ? slideLayerA : slideLayerB
    readonly property Item inactiveLayer: activeIsA ? slideLayerB : slideLayerA

    property bool dissolving: false
    property bool pendingDissolve: false
    property bool pendingCut: false
    property bool useShaderDissolve: false
    property bool twoPhasePreloaded: false
    readonly property bool twoPhaseRunning: fadeAnim.running || slideXAnim.running || slideYAnim.running
    readonly property bool anyTransitionRunning: dissolving || pendingDissolve || pendingCut || twoPhaseRunning || bgOpacityAnim.running

    property real slideOutOffset: 0
    property real slideInStartOffset: 0

    readonly property bool backgroundSwapPending: backgroundLayer.swapPending
    readonly property bool backgroundVideoSwapPending: backgroundLayer.swapPending

    function onBackgroundSwapReady() {
        let incoming = root.inactiveLayer;
        if (root.pendingDissolve && incoming.foregroundImageReady) {
            root.startPendingDissolve();
        } else if (root.pendingCut && incoming.foregroundImageReady) {
            root.commitPendingCut();
        }
    }

    function setLayerContent(layer, layout, text, nextText, fgMedia, clearFg) {
        layer.clearForeground = Boolean(clearFg);
        layer.layoutName = layout;
        layer.slideText = text;
        layer.nextSlideText = nextText;
        layer.foregroundMedia = fgMedia;
        layer.slideCountText = root.slideCountText;
        layer.groupSlideCountText = root.groupSlideCountText;
        layer.componentGroupName = root.componentGroupName;
        layer.nextComponentGroupName = root.nextComponentGroupName;
        layer.showProgressHtml = root.showProgressHtml;
        layer.explicitMinimapTypes = root.minimapTypes;
        layer.explicitMinimapActiveIndex = root.minimapActiveIndex;
    }

    function syncDisplayedFromTarget() {
        root.displayedLayoutName = root.layoutName;
        root.displayedSlideText = root.effectiveSlideText;
        root.displayedNextSlideText = root.effectiveNextSlideText;
        root.displayedForegroundMedia = root.effectiveForegroundMedia;
        root.displayedClearForeground = root.clearForeground;
    }

    function clearInactiveLayer(layer) {
        layer.visible = false;
        layer.opacity = 0.0;
        layer.x = 0;
        layer.y = 0;
        layer.clearForeground = false;
        layer.layoutName = "";
        layer.slideText = "";
        layer.nextSlideText = "";
        layer.foregroundMedia = "";
    }

    function stopAllTransitions() {
        dissolveReadyTimeout.stop();
        cutReadyTimeout.stop();
        dissolveShaderAnim.stop();
        dissolveFallbackAnim.stop();
        fadeAnim.stop();
        slideXAnim.stop();
        slideYAnim.stop();
        root.pendingDissolve = false;
        root.pendingCut = false;
        root.dissolving = false;
        root.useShaderDissolve = false;
        root.twoPhasePreloaded = false;
    }

    function commitPendingCut() {
        if (!root.pendingCut) return;
        root.pendingCut = false;
        cutReadyTimeout.stop();

        root.activeIsA = !root.activeIsA;
        let incoming = root.activeLayer;
        incoming.opacity = 1.0;
        incoming.x = 0;
        incoming.y = 0;
        incoming.visible = true;
        clearInactiveLayer(root.inactiveLayer);
    }

    function beginDissolveAnimation() {
        root.pendingDissolve = false;
        dissolveReadyTimeout.stop();

        // Flip ping-pong buffer so the prepared incoming layer becomes active on top.
        root.activeIsA = !root.activeIsA;
        let incoming = root.activeLayer;

        if (dissolveEffect.status !== ShaderEffect.Error) {
            incoming.opacity = 1.0;
            dissolveEffect.progress = 0.0;
            root.useShaderDissolve = true;
            root.dissolving = true;
            sourceLayerA.scheduleUpdate();
            sourceLayerB.scheduleUpdate();
            dissolveShaderAnim.start();
        } else {
            // Graceful fallback: render-thread OpacityAnimator cross-dissolve
            incoming.opacity = 0.0;
            root.useShaderDissolve = false;
            root.dissolving = true;
            fallbackAnimA.from = root.activeIsA ? 0.0 : 1.0;
            fallbackAnimA.to   = root.activeIsA ? 1.0 : 0.0;
            fallbackAnimB.from = root.activeIsA ? 1.0 : 0.0;
            fallbackAnimB.to   = root.activeIsA ? 0.0 : 1.0;
            dissolveFallbackAnim.start();
        }
    }

    function startPendingDissolve() {
        if (!root.pendingDissolve) return;
        beginDissolveAnimation();
    }

    Timer {
        id: dissolveReadyTimeout
        interval: 1500
        repeat: false
        onTriggered: root.startPendingDissolve()
    }

    Timer {
        id: cutReadyTimeout
        interval: 1500
        repeat: false
        onTriggered: root.commitPendingCut()
    }

    function finishDissolve() {
        root.dissolving = false;
        root.useShaderDissolve = false;
        let currentActive = root.activeLayer;
        currentActive.opacity = 1.0;
        currentActive.x = 0;
        currentActive.y = 0;
        currentActive.visible = true;
        clearInactiveLayer(root.inactiveLayer);
    }

    property bool transitionCheckScheduled: false
    function runScheduledCheckTransition() {
        if (root.transitionCheckScheduled) {
            checkTransition();
        }
    }
    function scheduleCheckTransition() {
        if (!root.transitionCheckScheduled) {
            root.transitionCheckScheduled = true
            Qt.callLater(runScheduledCheckTransition)
        }
    }

    onSlideTextChanged: scheduleCheckTransition()
    onNextSlideTextChanged: scheduleCheckTransition()
    onLayoutNameChanged: scheduleCheckTransition()
    onForegroundMediaChanged: scheduleCheckTransition()
    onClearForegroundChanged: scheduleCheckTransition()
    onClearBackgroundChanged: syncBackgroundTransition(false)
    onCurrentSlideIndexChanged: scheduleCheckTransition()

    function syncBackgroundTransition(forceImmediate) {
        if (!root.bgTransitionInitialized || forceImmediate ||
            root.isStage || root.transitionType === "Cut" || root.transitionDurationMs <= 0) {
            bgOpacityAnim.stop();
            root.bgTransitionInitialized = true;
            root.lastClearBackground = root.clearBackground;
            backgroundLayer.opacity = root.clearBackground ? 0.0 : 1.0;
            root.bgFullyCleared = root.clearBackground;
            return;
        }
        if (root.clearBackground === root.lastClearBackground) {
            return;
        }
        bgOpacityAnim.stop();
        const startOp = root.lastClearBackground ? 0.0 : 1.0;
        const endOp = root.clearBackground ? 0.0 : 1.0;
        root.lastClearBackground = root.clearBackground;
        if (!root.clearBackground) {
            // Un-cull and resume warm hardware video decoder before frame 1 of fade-in
            root.bgFullyCleared = false;
        }
        backgroundLayer.opacity = startOp;
        bgOpacityAnim.from = startOp;
        bgOpacityAnim.to = endOp;
        bgOpacityAnim.start();
    }

    function checkTransition() {
        root.transitionCheckScheduled = false;
        backgroundLayer.flushSyncNow();
        if (!root.bgTransitionInitialized) {
            syncBackgroundTransition(true);
        }
        let currentActive = root.activeLayer;
        let currentInactive = root.inactiveLayer;

        if (root.isBlankOutput) {
            stopAllTransitions();
            root.lastSlideIndex = -1;
            root.lastClearForeground = root.clearForeground;
            syncDisplayedFromTarget();
            clearInactiveLayer(currentInactive);
            clearInactiveLayer(currentActive);
            currentActive.layoutName = root.layoutName;
            return;
        }

        if (root.lastSlideIndex === -1) {
            root.lastSlideIndex = root.currentSlideIndex;
            root.lastClearForeground = root.clearForeground;
            syncDisplayedFromTarget();
            setLayerContent(currentActive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
            currentActive.opacity = 1.0;
            currentActive.x = 0;
            currentActive.y = 0;
            currentActive.visible = true;
            clearInactiveLayer(currentInactive);
            return;
        }

        if (root.currentSlideIndex === root.lastSlideIndex && root.clearForeground === root.lastClearForeground) {
            // Live Edit: Instant update if not mid-two-phase transition.
            if (!root.twoPhaseRunning) {
                syncDisplayedFromTarget();
                setLayerContent((root.pendingDissolve || root.pendingCut) ? currentInactive : currentActive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                if (root.dissolving && root.useShaderDissolve) {
                    (root.activeIsA ? sourceLayerA : sourceLayerB).scheduleUpdate();
                }
            }
            return;
        }

        // Slide changed or clearForeground toggled
        root.lastSlideIndex = root.currentSlideIndex;
        root.lastClearForeground = root.clearForeground;

        // Check for silent shift (identical visual content on audience screen)
        if (root.displayedSlideText === root.effectiveSlideText &&
            root.displayedLayoutName === root.layoutName &&
            root.displayedForegroundMedia === root.effectiveForegroundMedia &&
            root.displayedClearForeground === root.clearForeground) {
            stopAllTransitions();
            clearInactiveLayer(currentInactive);
            currentActive.opacity = 1.0;
            currentActive.x = 0;
            currentActive.y = 0;
            currentActive.visible = true;
            setLayerContent(currentActive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
            root.displayedNextSlideText = root.effectiveNextSlideText;
            return;
        }

        // Cut / no-duration / stage: swap instantly, no animation.
        // Stage incoming media slides (or cross-deck background swaps) on the inactive ping-pong buffer
        // until Frame 0 is decoded so Cut never flickers or zooms outgoing media to incoming layout geometry.
        if (root.isStage || root.transitionType === "Cut" || root.transitionDurationMs <= 0) {
            stopAllTransitions();
            if (root.effectiveForegroundMedia !== "" || root.backgroundSwapPending) {
                let outgoing = currentActive;
                outgoing.x = 0;
                outgoing.y = 0;
                outgoing.opacity = 1.0;
                outgoing.visible = true;

                let incoming = currentInactive;
                syncDisplayedFromTarget();
                setLayerContent(incoming, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                incoming.x = 0;
                incoming.y = 0;
                incoming.opacity = 0.0;
                incoming.visible = true;

                root.pendingCut = true;
                if (incoming.foregroundImageReady && !root.backgroundSwapPending) {
                    commitPendingCut();
                } else {
                    cutReadyTimeout.restart();
                }
            } else {
                clearInactiveLayer(currentInactive);
                syncDisplayedFromTarget();
                setLayerContent(currentActive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                currentActive.opacity = 1.0;
                currentActive.x = 0;
                currentActive.y = 0;
                currentActive.visible = true;
            }
            return;
        }

        // True pixel-smooth GPU cross-dissolve (no fade to background)
        if (root.transitionType === "Dissolve") {
            stopAllTransitions();

            // Keep the outgoing layer untouched in place (zero text re-layout or async image reload).
            let outgoing = currentActive;
            outgoing.x = 0;
            outgoing.y = 0;
            outgoing.opacity = 1.0;
            outgoing.visible = true;

            // Prepare incoming content on the alternate layer before starting the dissolve.
            let incoming = currentInactive;
            syncDisplayedFromTarget();
            setLayerContent(incoming, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
            incoming.x = 0;
            incoming.y = 0;
            incoming.opacity = 0.0;
            incoming.visible = true;

            if (incoming.foregroundImageReady && !root.backgroundSwapPending) {
                beginDissolveAnimation();
            } else {
                // Wait briefly for asynchronous foreground media or incoming background Frame 0 decode.
                root.pendingDissolve = true;
                dissolveReadyTimeout.restart();
            }
            return;
        }

        // Two-phase GPU-accelerated transitions (Fade, Slide Left/Right/Up/Down).
        // When the incoming slide carries foreground media (image/video), pre-stage it on the
        // inactive layer at opacity 0 during Phase 1 so MediaImageProvider / MediaPlayer decodes
        // Frame 0 concurrently while the outgoing layer animates out.
        stopAllTransitions();
        const preloadIncoming = (root.effectiveForegroundMedia !== "");
        root.twoPhasePreloaded = preloadIncoming;
        if (preloadIncoming) {
            setLayerContent(currentInactive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
            currentInactive.x = 0;
            currentInactive.y = 0;
            currentInactive.opacity = 0.0;
            currentInactive.visible = true;
        } else {
            clearInactiveLayer(currentInactive);
        }
        currentActive.x = 0;
        currentActive.y = 0;
        currentActive.opacity = 1.0;
        currentActive.visible = true;

        let phase2Target = preloadIncoming ? currentInactive : currentActive;
        if (root.transitionType === "Fade") {
            fadeOutAnim.target = currentActive;
            fadeInAnim.target = phase2Target;
            fadeAnim.start();
        } else if (root.transitionType === "Slide Left" || root.transitionType === "Slide Right") {
            root.slideOutOffset = (root.transitionType === "Slide Left") ? -root.width : root.width;
            root.slideInStartOffset = -root.slideOutOffset;
            slideOutXAnim.target = currentActive;
            slideInXAnim.target = phase2Target;
            slideXAnim.start();
        } else if (root.transitionType === "Slide Up" || root.transitionType === "Slide Down") {
            root.slideOutOffset = (root.transitionType === "Slide Up") ? -root.height : root.height;
            root.slideInStartOffset = -root.slideOutOffset;
            slideOutYAnim.target = currentActive;
            slideInYAnim.target = phase2Target;
            slideYAnim.start();
        } else {
            // Unknown transition string: fall back cleanly to Cut
            root.twoPhasePreloaded = false;
            clearInactiveLayer(currentInactive);
            syncDisplayedFromTarget();
            setLayerContent(currentActive, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
        }
    }

    // ═══════════════════════════════════════════════════════════════════════════
    // Layer 1: Unified Background Layer (bgSlotA / bgSlotB, 100% × 100% stage)
    // - Strictly 1 active BgSlot at rest; standby BgSlot holds 0 textures & 0 MediaPlayers.
    // - Each BgSlot owns { backdropColor + (async Image OR lazy VideoPlayer) } at latched
    //   (canvasW, canvasH, fitMode), so Video <-> Image, Image <-> Image, and Video <-> Video
    //   swaps across different layout geometries never flash black or stretch outgoing media.
    // ═══════════════════════════════════════════════════════════════════════════
    Item {
        id: backgroundLayer
        objectName: "backgroundLayer"
        anchors.fill: parent
        z: 0
        opacity: 1.0
        visible: !root.isBlankOutput && !root.isTransparentLayout && !root.bgFullyCleared
        // Avoid allocating/re-rendering a 4K FBO at 60 FPS when fading a live hardware video over #000000;
        // Qt Multimedia's YUV/NV12 RHI fragment shader applies QSGOpacityNode alpha directly in a single pass.
        layer.enabled: bgOpacityAnim.running && backgroundLayer.visible &&
                       (!root.effectiveBackgroundIsVideo || !Qt.colorEqual(backgroundLayer.activeSlot.backdropColor, "#000000"))
        layer.smooth: true

        property bool activeIsA: true
        property bool swapPending: false
        property string activeMediaStr: ""
        property string targetMediaStr: ""
        readonly property Item activeSlot: activeIsA ? bgSlotA : bgSlotB
        readonly property Item standbySlot: activeIsA ? bgSlotB : bgSlotA

        function currentLayoutW() {
            return (root.layoutProps && root.layoutProps.width > 0) ? root.layoutProps.width : 1920;
        }
        function currentLayoutH() {
            return (root.layoutProps && root.layoutProps.height > 0) ? root.layoutProps.height : 1080;
        }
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

        component BgSlot : Item {
            id: slotRoot
            anchors.fill: parent
            property string mediaPath: ""
            property bool isVideo: false
            property int canvasW: 1920
            property int canvasH: 1080
            property string fitMode: "fill"
            property string backdropColor: "#000000"
            property bool isActiveSlot: false
            property bool isPreloading: false
            property bool frameReady: true
            signal firstFrameDecoded()

            z: isActiveSlot ? 1 : 0
            opacity: isActiveSlot ? 1.0 : 0.0
            visible: isActiveSlot || isPreloading

            Rectangle {
                id: slotBackdrop
                anchors.fill: parent
                color: slotRoot.backdropColor
                visible: !root.isColorTransparent(slotRoot.backdropColor) &&
                         (slotRoot.mediaPath !== "" || backgroundLayer.swapPending ||
                          bgOpacityAnim.running || !Qt.colorEqual(slotRoot.backdropColor, root.color))
            }

            Item {
                id: slotViewport
                readonly property real dpr: (Screen.devicePixelRatio > 0) ? Screen.devicePixelRatio : 1.0
                readonly property real slotScale: Math.min(
                    slotRoot.width / Math.max(1, slotRoot.canvasW),
                    slotRoot.height / Math.max(1, slotRoot.canvasH)
                )
                width: Math.max(1, Math.round(slotRoot.canvasW * slotScale))
                height: Math.max(1, Math.round(slotRoot.canvasH * slotScale))
                anchors.centerIn: parent
                // Only insert a QSGClipNode hardware scissor when letterboxed/pillarboxed smaller than root
                clip: slotViewport.width < slotRoot.width || slotViewport.height < slotRoot.height
                visible: slotRoot.mediaPath !== ""

                readonly property real targetPxW: (slotRoot.width > 0 ? slotViewport.width : slotRoot.canvasW) * slotViewport.dpr
                readonly property real targetPxH: (slotRoot.height > 0 ? slotViewport.height : slotRoot.canvasH) * slotViewport.dpr

                Image {
                    id: bgImage
                    objectName: "backgroundImageOutput"
                    anchors.fill: parent
                    visible: !slotRoot.isVideo && slotRoot.mediaPath !== ""
                    asynchronous: true
                    smooth: true
                    fillMode: slotRoot.fitMode === "fit" ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                    horizontalAlignment: Image.AlignHCenter
                    verticalAlignment: Image.AlignVCenter
                    sourceSize: Qt.size(
                        backgroundLayer.quantizeDecodeW(slotViewport.targetPxW, 3840),
                        backgroundLayer.quantizeDecodeH(slotViewport.targetPxH, 2160)
                    )
                    source: {
                        if (slotRoot.isVideo || slotRoot.mediaPath === "") return "";
                        if (slotRoot.mediaPath.startsWith("qrc:/")) return slotRoot.mediaPath;
                        return AppContext.getImageProviderUrl(slotRoot.mediaPath, slotRoot.fitMode !== "fit");
                    }
                    onStatusChanged: {
                        if (!slotRoot.isVideo && slotRoot.mediaPath !== "" && !slotRoot.frameReady) {
                            if (status === Image.Ready || status === Image.Error) {
                                slotRoot.frameReady = true;
                                slotRoot.firstFrameDecoded();
                            }
                        }
                    }
                }

                Loader {
                    id: bgVideoSlotLoader
                    anchors.fill: parent
                    active: slotRoot.isVideo && slotRoot.mediaPath !== ""
                    visible: active
                    sourceComponent: Component {
                        Item {
                            id: bgVideoSlotHost
                            anchors.fill: parent
                            readonly property url resolvedVideoUrl:
                                (slotRoot.isVideo && slotRoot.mediaPath !== "")
                                    ? AppContext.getLocalFileUrl(slotRoot.mediaPath)
                                    : ""

                            Connections {
                                target: root
                                function onBgFullyClearedChanged() {
                                    if (root.bgFullyCleared) {
                                        backgroundPlayer.pause()
                                    } else if (backgroundPlayer.source.toString() !== "") {
                                        backgroundPlayer.play()
                                    }
                                }
                            }

                            MediaPlayer {
                                id: backgroundPlayer
                                source: bgVideoSlotHost.resolvedVideoUrl
                                audioOutput: null
                                loops: MediaPlayer.Infinite
                                videoOutput: backgroundVideo

                                onSourceChanged: {
                                    if (source.toString() !== "") {
                                        if (root.bgFullyCleared) {
                                            backgroundPlayer.pause()
                                        } else {
                                            backgroundPlayer.play()
                                        }
                                    } else {
                                        backgroundPlayer.stop()
                                        backgroundVideo.clearOutput()
                                    }
                                }

                                onErrorOccurred: {
                                    if (!slotRoot.frameReady && slotRoot.isVideo && slotRoot.mediaPath !== "") {
                                        slotRoot.frameReady = true
                                        slotRoot.firstFrameDecoded()
                                    }
                                }

                                onMediaStatusChanged: {
                                    if (mediaStatus === MediaPlayer.InvalidMedia && !slotRoot.frameReady && slotRoot.isVideo && slotRoot.mediaPath !== "") {
                                        slotRoot.frameReady = true
                                        slotRoot.firstFrameDecoded()
                                    }
                                }

                                Component.onCompleted: {
                                    if (source.toString() !== "") {
                                        if (root.bgFullyCleared) {
                                            backgroundPlayer.pause()
                                        } else {
                                            backgroundPlayer.play()
                                        }
                                    }
                                }

                                Component.onDestruction: {
                                    backgroundPlayer.stop()
                                    backgroundVideo.clearOutput()
                                }
                            }

                            VideoOutput {
                                id: backgroundVideo
                                objectName: "backgroundVideoOutput"
                                anchors.fill: parent
                                fillMode: slotRoot.fitMode === "fit" ? VideoOutput.PreserveAspectFit : VideoOutput.PreserveAspectCrop
                                endOfStreamPolicy: VideoOutput.KeepLastFrame
                            }

                            Connections {
                                target: backgroundVideo.videoSink
                                enabled: !slotRoot.frameReady && slotRoot.isVideo && slotRoot.mediaPath !== ""
                                function onVideoFrameChanged() {
                                    slotRoot.frameReady = true
                                    slotRoot.firstFrameDecoded()
                                }
                            }
                        }
                    }
                }
            }
        }

        Timer {
            id: bgSwapFallbackTimer
            interval: 600
            repeat: false
            onTriggered: backgroundLayer.commitStandbySwap()
        }

        function resetSlot(slot) {
            slot.isPreloading = false;
            slot.frameReady = true;
            slot.isVideo = false;
            slot.mediaPath = "";
        }

        function commitStandbySwap() {
            if (!backgroundLayer.swapPending) return;
            bgSwapFallbackTimer.stop();
            let outgoing = backgroundLayer.activeSlot;
            let incoming = backgroundLayer.standbySlot;
            incoming.isPreloading = false;
            backgroundLayer.activeIsA = !backgroundLayer.activeIsA;
            backgroundLayer.activeMediaStr = backgroundLayer.targetMediaStr;
            backgroundLayer.swapPending = false;
            resetSlot(outgoing);
            root.onBackgroundSwapReady();
        }

        function syncTargetBackground() {
            let nextMedia = root.effectiveBackgroundMedia;
            let nextIsVideo = root.effectiveBackgroundIsVideo;
            let w = currentLayoutW();
            let h = currentLayoutH();
            let fm = root.effectiveBackgroundFitMode;
            let bgCol = root.effectiveBackdropColor;

            if (nextMedia === "") {
                bgSwapFallbackTimer.stop();
                backgroundLayer.swapPending = false;
                backgroundLayer.activeMediaStr = "";
                backgroundLayer.targetMediaStr = "";
                resetSlot(backgroundLayer.standbySlot);
                let act = backgroundLayer.activeSlot;
                act.canvasW = w;
                act.canvasH = h;
                act.fitMode = fm;
                act.backdropColor = bgCol;
                resetSlot(act);
                return;
            }

            if (backgroundLayer.activeMediaStr === "" && root.lastSlideIndex === -1) {
                // Initial cold start before first live slide: load directly onto activeSlot
                bgSwapFallbackTimer.stop();
                backgroundLayer.swapPending = false;
                resetSlot(backgroundLayer.standbySlot);
                let act = backgroundLayer.activeSlot;
                act.canvasW = w;
                act.canvasH = h;
                act.fitMode = fm;
                act.backdropColor = bgCol;
                act.isPreloading = false;
                act.frameReady = false;
                act.isVideo = nextIsVideo;
                act.mediaPath = nextMedia;
                backgroundLayer.activeMediaStr = nextMedia;
                backgroundLayer.targetMediaStr = nextMedia;
                return;
            }

            if (nextMedia === backgroundLayer.activeMediaStr) {
                // Staying on or returning to the already-active background media: cancel any aborted standby preload
                bgSwapFallbackTimer.stop();
                if (backgroundLayer.swapPending) {
                    resetSlot(backgroundLayer.standbySlot);
                    backgroundLayer.swapPending = false;
                }
                backgroundLayer.targetMediaStr = nextMedia;
                let act = backgroundLayer.activeSlot;
                act.canvasW = w;
                act.canvasH = h;
                act.fitMode = fm;
                act.backdropColor = bgCol;
                return;
            }

            if (backgroundLayer.swapPending && nextMedia === backgroundLayer.targetMediaStr) {
                let stby = backgroundLayer.standbySlot;
                stby.canvasW = w;
                stby.canvasH = h;
                stby.fitMode = fm;
                stby.backdropColor = bgCol;
                return;
            }

            // Cross-background switch (Video <-> Image, Image <-> Image, Video <-> Video):
            // Keep activeSlot displaying outgoing media at its latched (canvasW, canvasH, fitMode, backdropColor)
            // while standbySlot decodes Frame 0 of the incoming media at the incoming (w, h, fm, bgCol).
            let stby = backgroundLayer.standbySlot;
            resetSlot(stby);
            stby.canvasW = w;
            stby.canvasH = h;
            stby.fitMode = fm;
            stby.backdropColor = bgCol;
            stby.isPreloading = true;
            stby.frameReady = false;
            backgroundLayer.targetMediaStr = nextMedia;
            backgroundLayer.swapPending = true;
            stby.isVideo = nextIsVideo;
            stby.mediaPath = nextMedia;
            if (stby.frameReady) {
                commitStandbySwap();
            } else {
                bgSwapFallbackTimer.restart();
            }
        }

        property bool syncScheduled: false
        function flushSyncNow() {
            if (backgroundLayer.syncScheduled) {
                backgroundLayer.syncScheduled = false;
                backgroundLayer.syncTargetBackground();
            }
        }
        function scheduleSyncTargetBackground() {
            if (!backgroundLayer.syncScheduled) {
                backgroundLayer.syncScheduled = true;
                Qt.callLater(backgroundLayer.flushSyncNow);
            }
        }

        Connections {
            target: root
            function onEffectiveBackgroundMediaChanged() { backgroundLayer.scheduleSyncTargetBackground() }
            function onEffectiveBackgroundIsVideoChanged() { backgroundLayer.scheduleSyncTargetBackground() }
            function onEffectiveBackgroundFitModeChanged() { backgroundLayer.scheduleSyncTargetBackground() }
            function onEffectiveBackdropColorChanged() { backgroundLayer.scheduleSyncTargetBackground() }
            function onLayoutPropsChanged() { backgroundLayer.scheduleSyncTargetBackground() }
        }

        Component.onCompleted: syncTargetBackground()

        BgSlot {
            id: bgSlotA
            objectName: "bgSlotA"
            isActiveSlot: backgroundLayer.activeIsA
            onFirstFrameDecoded: {
                if (!isActiveSlot && backgroundLayer.swapPending) {
                    backgroundLayer.commitStandbySwap()
                }
            }
        }

        BgSlot {
            id: bgSlotB
            objectName: "bgSlotB"
            isActiveSlot: !backgroundLayer.activeIsA
            onFirstFrameDecoded: {
                if (!isActiveSlot && backgroundLayer.swapPending) {
                    backgroundLayer.commitStandbySwap()
                }
            }
        }
    }

    // GPU #1: Render-thread OpacityAnimator on unified backgroundLayer for Clear/Restore Background
    OpacityAnimator {
        id: bgOpacityAnim
        objectName: "bgOpacityAnim"
        target: backgroundLayer
        duration: Math.max(1, root.transitionDurationMs)
        easing.type: Easing.InOutQuad
        onFinished: {
            const finalOp = root.clearBackground ? 0.0 : 1.0;
            backgroundLayer.opacity = finalOp;
            root.bgFullyCleared = root.clearBackground;
        }
    }

    // ═══════════════════════════════════════════════════════════════════════════
    // Layer 2: Foreground Layer (slideLayerA / slideLayerB — fgSlotA / fgSlotB)
    // - Renders layout-defined slideImage box + text/metadata widgets ONLY.
    // - Transitions independently while Background Layer stays undisturbed below.
    // ═══════════════════════════════════════════════════════════════════════════
    SlidePreview {
        id: slideLayerA
        objectName: "slideLayerA"
        // Don't use anchors.fill here: x/y must remain free for Slide transitions.
        x: 0
        y: 0
        width: root.width
        height: root.height
        z: root.activeIsA ? 2 : 1
        visible: true
        opacity: 1.0

        // GPU #2: Cache slide into a GPU FBO texture during two-phase Fade (not needed for pure X/Y slides).
        // During shader Dissolve, ShaderEffectSource owns the GPU FBO directly.
        layer.enabled: fadeAnim.running && root.activeIsA
        layer.smooth: true

        layoutName: ""
        sharedLayoutProps: (layoutName === root.layoutName) ? root.layoutProps : null
        showBackground: false
        renderBackground: false
        renderTimers: false
        renderText: visible
        renderCustomElements: visible
        useExplicitMetadata: true
        playVideos: true

        quickEditEnabled: false
        textRenderType: TextEdit.QtRendering
        textRenderQuality: Text.HighRenderTypeQuality

        onForegroundImageReadyChanged: {
            if (root.inactiveLayer === slideLayerA && foregroundImageReady && !root.backgroundSwapPending) {
                if (root.pendingDissolve) {
                    root.startPendingDissolve();
                } else if (root.pendingCut) {
                    root.commitPendingCut();
                }
            }
        }
    }

    SlidePreview {
        id: slideLayerB
        objectName: "slideLayerB"
        x: 0
        y: 0
        width: root.width
        height: root.height
        z: root.activeIsA ? 1 : 2
        visible: false
        opacity: 0.0

        layer.enabled: fadeAnim.running && !root.activeIsA
        layer.smooth: true

        layoutName: ""
        sharedLayoutProps: (layoutName === root.layoutName) ? root.layoutProps : null
        showBackground: false
        renderBackground: false
        renderTimers: false
        renderText: visible
        renderCustomElements: visible
        useExplicitMetadata: true
        playVideos: true

        quickEditEnabled: false
        textRenderType: TextEdit.QtRendering
        textRenderQuality: Text.HighRenderTypeQuality

        onForegroundImageReadyChanged: {
            if (root.inactiveLayer === slideLayerB && foregroundImageReady && !root.backgroundSwapPending) {
                if (root.pendingDissolve) {
                    root.startPendingDissolve();
                } else if (root.pendingCut) {
                    root.commitPendingCut();
                }
            }
        }
    }

    // ═══════════════════════════════════════════════════════════════════════════
    // Layer 3: Persistent Timers Layer (culled completely when blank or 0 timers)
    // ═══════════════════════════════════════════════════════════════════════════
    SlidePreview {
        id: stationaryTimers
        objectName: "stationaryTimers"
        anchors.fill: parent
        z: 4
        visible: !root.isBlankOutput && Boolean(root.layoutProps && root.layoutProps.timers && root.layoutProps.timers.length > 0)
        layoutName: root.layoutName
        sharedLayoutProps: root.layoutProps
        slideText: ""
        nextSlideText: ""
        globalBackgroundMedia: ""
        showBackground: false

        renderBackground: false
        renderTimers: true
        renderText: false
        renderCustomElements: false
        textRenderQuality: Text.HighRenderTypeQuality
    }

    // GPU #2: Native physical-pixel GPU FBO texture captures for Dissolve.
    // Attached only while a shader Dissolve is running (0 VRAM overhead at rest)
    // and captured on-demand via scheduleUpdate() instead of re-rendering at 60 FPS.
    ShaderEffectSource {
        id: sourceLayerA
        objectName: "sourceLayerA"
        anchors.fill: parent
        sourceItem: (root.dissolving && root.useShaderDissolve) ? slideLayerA : null
        live: root.dissolving && root.useShaderDissolve && slideLayerA.isForegroundVideo
        hideSource: root.dissolving && root.useShaderDissolve
        smooth: true
        recursive: false
        visible: false
    }

    ShaderEffectSource {
        id: sourceLayerB
        objectName: "sourceLayerB"
        anchors.fill: parent
        sourceItem: (root.dissolving && root.useShaderDissolve) ? slideLayerB : null
        live: root.dissolving && root.useShaderDissolve && slideLayerB.isForegroundVideo
        hideSource: root.dissolving && root.useShaderDissolve
        smooth: true
        recursive: false
        visible: false
    }

    // GPU #3: Single-pass pixel-smooth RHI cross-dissolve fragment shader
    // (0% midpoint dip to background, exact premultiplied alpha).
    ShaderEffect {
        id: dissolveEffect
        objectName: "dissolveEffect"
        anchors.fill: parent
        z: 3
        visible: root.dissolving && root.useShaderDissolve && status !== ShaderEffect.Error

        property variant sourceOut: root.activeIsA ? sourceLayerB : sourceLayerA
        property variant sourceIn:  root.activeIsA ? sourceLayerA : sourceLayerB
        property real progress: 0.0

        fragmentShader: "qrc:/fohmedia/shaders/cross_dissolve.frag.qsb"

        onStatusChanged: {
            if (status === ShaderEffect.Error && root.dissolving && root.useShaderDissolve) {
                dissolveShaderAnim.stop();
                root.useShaderDissolve = false;
                let incoming = root.activeLayer;
                let outgoing = root.inactiveLayer;
                outgoing.opacity = 1.0;
                incoming.opacity = 0.0;
                fallbackAnimA.from = root.activeIsA ? 0.0 : 1.0;
                fallbackAnimA.to   = root.activeIsA ? 1.0 : 0.0;
                fallbackAnimB.from = root.activeIsA ? 1.0 : 0.0;
                fallbackAnimB.to   = root.activeIsA ? 0.0 : 1.0;
                dissolveFallbackAnim.start();
            }
        }
    }

    // GPU #1: Render-thread UniformAnimator for single-pass shader cross-dissolve
    UniformAnimator {
        id: dissolveShaderAnim
        objectName: "dissolveShaderAnim"
        target: dissolveEffect
        uniform: "progress"
        from: 0.0
        to: 1.0
        duration: Math.max(1, root.transitionDurationMs)
        easing.type: Easing.InOutQuad
        onFinished: root.finishDissolve()
    }

    // Graceful fallback: render-thread OpacityAnimator cross-dissolve
    ParallelAnimation {
        id: dissolveFallbackAnim
        objectName: "dissolveFallbackAnim"

        OpacityAnimator {
            id: fallbackAnimA
            target: slideLayerA
            duration: Math.max(1, root.transitionDurationMs)
            easing.type: Easing.InOutQuad
        }
        OpacityAnimator {
            id: fallbackAnimB
            target: slideLayerB
            duration: Math.max(1, root.transitionDurationMs)
            easing.type: Easing.InOutQuad
        }
        onFinished: root.finishDissolve()
    }

    // GPU #1: Two-phase Fade (dip to background) via render-thread OpacityAnimator
    SequentialAnimation {
        id: fadeAnim
        objectName: "fadeAnim"

        OpacityAnimator {
            id: fadeOutAnim
            target: slideLayerA
            from: 1.0
            to: 0.0
            duration: Math.max(1, root.transitionDurationMs / 2)
        }
        ScriptAction {
            script: {
                if (root.twoPhasePreloaded) {
                    let outgoing = root.activeLayer;
                    root.activeIsA = !root.activeIsA;
                    root.twoPhasePreloaded = false;
                    root.syncDisplayedFromTarget();
                    root.clearInactiveLayer(outgoing);
                    let incoming = root.activeLayer;
                    incoming.x = 0;
                    incoming.y = 0;
                    incoming.opacity = 0.0;
                    incoming.visible = true;
                } else {
                    let layer = root.activeLayer;
                    root.syncDisplayedFromTarget();
                    root.setLayerContent(layer, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                    layer.x = 0;
                    layer.y = 0;
                    layer.opacity = 0.0;
                }
            }
        }
        OpacityAnimator {
            id: fadeInAnim
            target: slideLayerA
            from: 0.0
            to: 1.0
            duration: Math.max(1, root.transitionDurationMs / 2)
        }
        onFinished: {
            root.twoPhasePreloaded = false;
            root.activeLayer.opacity = 1.0;
        }
    }

    // GPU #1: Two-phase Horizontal Slide via render-thread XAnimator
    SequentialAnimation {
        id: slideXAnim
        objectName: "slideXAnim"

        XAnimator {
            id: slideOutXAnim
            target: slideLayerA
            from: 0
            to: root.slideOutOffset
            duration: Math.max(1, root.transitionDurationMs / 2)
            easing.type: Easing.InCubic
        }
        ScriptAction {
            script: {
                if (root.twoPhasePreloaded) {
                    let outgoing = root.activeLayer;
                    root.activeIsA = !root.activeIsA;
                    root.twoPhasePreloaded = false;
                    root.syncDisplayedFromTarget();
                    root.clearInactiveLayer(outgoing);
                    let incoming = root.activeLayer;
                    incoming.x = root.slideInStartOffset;
                    incoming.y = 0;
                    incoming.opacity = 1.0;
                    incoming.visible = true;
                } else {
                    let layer = root.activeLayer;
                    root.syncDisplayedFromTarget();
                    root.setLayerContent(layer, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                    layer.x = root.slideInStartOffset;
                    layer.y = 0;
                    layer.opacity = 1.0;
                }
            }
        }
        XAnimator {
            id: slideInXAnim
            target: slideLayerA
            from: root.slideInStartOffset
            to: 0
            duration: Math.max(1, root.transitionDurationMs / 2)
            easing.type: Easing.OutCubic
        }
        onFinished: {
            root.twoPhasePreloaded = false;
            root.activeLayer.x = 0;
        }
    }

    // GPU #1: Two-phase Vertical Slide via render-thread YAnimator
    SequentialAnimation {
        id: slideYAnim
        objectName: "slideYAnim"

        YAnimator {
            id: slideOutYAnim
            target: slideLayerA
            from: 0
            to: root.slideOutOffset
            duration: Math.max(1, root.transitionDurationMs / 2)
            easing.type: Easing.InCubic
        }
        ScriptAction {
            script: {
                if (root.twoPhasePreloaded) {
                    let outgoing = root.activeLayer;
                    root.activeIsA = !root.activeIsA;
                    root.twoPhasePreloaded = false;
                    root.syncDisplayedFromTarget();
                    root.clearInactiveLayer(outgoing);
                    let incoming = root.activeLayer;
                    incoming.x = 0;
                    incoming.y = root.slideInStartOffset;
                    incoming.opacity = 1.0;
                    incoming.visible = true;
                } else {
                    let layer = root.activeLayer;
                    root.syncDisplayedFromTarget();
                    root.setLayerContent(layer, root.layoutName, root.effectiveSlideText, root.effectiveNextSlideText, root.effectiveForegroundMedia, root.clearForeground);
                    layer.x = 0;
                    layer.y = root.slideInStartOffset;
                    layer.opacity = 1.0;
                }
            }
        }
        YAnimator {
            id: slideInYAnim
            target: slideLayerA
            from: root.slideInStartOffset
            to: 0
            duration: Math.max(1, root.transitionDurationMs / 2)
            easing.type: Easing.OutCubic
        }
        onFinished: {
            root.twoPhasePreloaded = false;
            root.activeLayer.y = 0;
        }
    }
}

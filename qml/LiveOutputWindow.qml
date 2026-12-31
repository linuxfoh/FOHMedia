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
        if (root.clearBackground) return "#000000"
        if (root.layoutProps && root.layoutProps.backgroundColor !== undefined) {
            return root.layoutProps.backgroundColor
        }
        return "#000000"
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

    // The text/layout currently displayed on the active audience layer.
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

    // Ping-pong layer state for zero-flash GPU cross-dissolve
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

    readonly property bool backgroundVideoSwapPending:
        Boolean(backgroundVideoLoader.active && backgroundVideoLoader.item && backgroundVideoLoader.item.swapPending)

    function onBackgroundVideoSwapReady() {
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
            const targetOp = root.clearBackground ? 0.0 : 1.0;
            backgroundVideoLoader.opacity = targetOp;
            stationarySlide.opacity = targetOp;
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
        backgroundVideoLoader.opacity = startOp;
        stationarySlide.opacity = startOp;
        bgVideoFadeAnim.from = startOp;
        bgVideoFadeAnim.to = endOp;
        bgStaticFadeAnim.from = startOp;
        bgStaticFadeAnim.to = endOp;
        bgOpacityAnim.start();
    }

    function checkTransition() {
        root.transitionCheckScheduled = false;
        if (backgroundVideoLoader.active && backgroundVideoLoader.item) {
            backgroundVideoLoader.item.flushSyncNow();
        }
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
        // Stage incoming image slides (or cross-deck background video swaps) on the inactive ping-pong buffer
        // until Frame 0 is decoded so Cut never flickers or zooms outgoing video to the incoming layout geometry.
        if (root.isStage || root.transitionType === "Cut" || root.transitionDurationMs <= 0) {
            stopAllTransitions();
            if (root.effectiveForegroundMedia !== "" || root.backgroundVideoSwapPending) {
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
                if (incoming.foregroundImageReady && !root.backgroundVideoSwapPending) {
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

            if (incoming.foregroundImageReady && !root.backgroundVideoSwapPending) {
                beginDissolveAnimation();
            } else {
                // Wait briefly for asynchronous foreground image or incoming background video Frame 0 decode.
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

    function isVideo(path) {
        if (!path) return false
        var lower = path.toString().toLowerCase()
        return lower.endsWith(".mp4") || lower.endsWith(".m4v") || lower.endsWith(".mov") ||
               lower.endsWith(".avi") || lower.endsWith(".mkv") || lower.endsWith(".webm")
    }

    readonly property bool allowDeckBackground: !(root.layoutProps && root.layoutProps.allowDeckBackground === false)
    readonly property bool usingDeckBackgroundVideo: !root.isBlankOutput && !root.isTransparentLayout && !root.isStage && root.allowDeckBackground && root.globalBackgroundMedia !== "" && isVideo(root.globalBackgroundMedia)
    readonly property string effectiveBackgroundFitMode: (root.usingDeckBackgroundVideo && root.globalBackgroundFitMode === "fit") ? "fit" : "fill"
    readonly property string effectiveBackgroundVideo: {
        if (root.isBlankOutput || root.isTransparentLayout) return ""
        if (root.usingDeckBackgroundVideo) {
            return root.globalBackgroundMedia
        }
        if (root.layoutProps && root.layoutProps.backgroundUrl && isVideo(root.layoutProps.backgroundUrl)) {
            return root.layoutProps.backgroundUrl
        }
        return ""
    }

    property bool hasGlobalVideo: root.effectiveBackgroundVideo !== ""

    // Layer 0: Global Background Media (Video) — dual ping-pong slots with per-slot latched layout geometry.
    // - Keeps VA-API/VideoToolbox/D3D11VA decoders warm across Clear Background (`backgroundPlayer.pause()`).
    // - Latches `(canvasW, canvasH)` per slot so switching between decks of different layout geometry
    //   (e.g. 1920x640 <-> 1920x1080) NEVER zooms the outgoing video before incoming Frame 0 is decoded.
    // - Swaps atomically on `videoSink.onVideoFrameChanged` so native video transitions have zero flicker.
    Loader {
        id: backgroundVideoLoader
        anchors.fill: parent
        opacity: 1.0
        active: root.hasGlobalVideo
        visible: root.hasGlobalVideo && !root.bgFullyCleared
        sourceComponent: Component {
            Item {
                id: bgVideoHost
                anchors.fill: parent

                property bool activeIsA: true
                property bool swapPending: false
                property string activeUrlStr: ""
                property string targetUrlStr: ""
                readonly property Item activeSlot: activeIsA ? bgSlotA : bgSlotB
                readonly property Item standbySlot: activeIsA ? bgSlotB : bgSlotA

                function currentLayoutW() {
                    return (root.layoutProps && root.layoutProps.width > 0) ? root.layoutProps.width : 1920;
                }
                function currentLayoutH() {
                    return (root.layoutProps && root.layoutProps.height > 0) ? root.layoutProps.height : 1080;
                }

                component BgVideoSlot : Item {
                    id: slotRoot
                    anchors.fill: parent
                    property url videoUrl: ""
                    property int canvasW: 1920
                    property int canvasH: 1080
                    property string fitMode: "fill"
                    property bool isActiveSlot: false
                    property bool frameReady: false
                    signal firstFrameDecoded()

                    z: isActiveSlot ? 1 : 0
                    opacity: isActiveSlot ? 1.0 : 0.0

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
                        source: slotRoot.videoUrl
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
                            if (!slotRoot.frameReady && slotRoot.videoUrl.toString() !== "") {
                                slotRoot.frameReady = true
                                slotRoot.firstFrameDecoded()
                            }
                        }

                        onMediaStatusChanged: {
                            if (mediaStatus === MediaPlayer.InvalidMedia && !slotRoot.frameReady && slotRoot.videoUrl.toString() !== "") {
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

                    Item {
                        id: slotViewport
                        readonly property real slotScale: Math.min(
                            slotRoot.width / Math.max(1, slotRoot.canvasW),
                            slotRoot.height / Math.max(1, slotRoot.canvasH)
                        )
                        width: Math.max(1, Math.round(slotRoot.canvasW * slotScale))
                        height: Math.max(1, Math.round(slotRoot.canvasH * slotScale))
                        anchors.centerIn: parent
                        clip: true

                        VideoOutput {
                            id: backgroundVideo
                            objectName: "backgroundVideoOutput"
                            anchors.fill: parent
                            fillMode: slotRoot.fitMode === "fit" ? VideoOutput.PreserveAspectFit : VideoOutput.PreserveAspectCrop
                            endOfStreamPolicy: VideoOutput.KeepLastFrame
                        }
                    }

                    Connections {
                        target: backgroundVideo.videoSink
                        enabled: !slotRoot.frameReady && slotRoot.videoUrl.toString() !== ""
                        function onVideoFrameChanged() {
                            slotRoot.frameReady = true
                            slotRoot.firstFrameDecoded()
                        }
                    }
                }

                Timer {
                    id: bgSwapFallbackTimer
                    interval: 600
                    repeat: false
                    onTriggered: bgVideoHost.commitStandbySwap()
                }

                function commitStandbySwap() {
                    if (!bgVideoHost.swapPending) return;
                    bgSwapFallbackTimer.stop();
                    let outgoing = bgVideoHost.activeSlot;
                    bgVideoHost.activeIsA = !bgVideoHost.activeIsA;
                    bgVideoHost.activeUrlStr = bgVideoHost.targetUrlStr;
                    bgVideoHost.swapPending = false;
                    outgoing.frameReady = false;
                    outgoing.videoUrl = "";
                    root.onBackgroundVideoSwapReady();
                }

                function syncTargetVideo() {
                    let nextUrl = root.hasGlobalVideo ? AppContext.getLocalFileUrl(root.effectiveBackgroundVideo) : "";
                    let nextStr = nextUrl.toString();
                    let w = currentLayoutW();
                    let h = currentLayoutH();
                    let fm = root.effectiveBackgroundFitMode;

                    if (nextStr === "") {
                        bgSwapFallbackTimer.stop();
                        bgVideoHost.swapPending = false;
                        bgVideoHost.activeUrlStr = "";
                        bgVideoHost.targetUrlStr = "";
                        bgSlotA.frameReady = false;
                        bgSlotA.videoUrl = "";
                        bgSlotB.frameReady = false;
                        bgSlotB.videoUrl = "";
                        return;
                    }

                    if (bgVideoHost.activeUrlStr === "") {
                        // Cold start: load directly onto active slot with current layout canvas dimensions & fit mode
                        bgSwapFallbackTimer.stop();
                        bgVideoHost.swapPending = false;
                        let act = bgVideoHost.activeSlot;
                        act.canvasW = w;
                        act.canvasH = h;
                        act.fitMode = fm;
                        act.frameReady = false;
                        act.videoUrl = nextUrl;
                        bgVideoHost.activeUrlStr = nextStr;
                        bgVideoHost.targetUrlStr = nextStr;
                        return;
                    }

                    if (nextStr === bgVideoHost.activeUrlStr) {
                        // Returning to / staying on the already-playing active video: cancel any aborted standby preload
                        bgSwapFallbackTimer.stop();
                        if (bgVideoHost.swapPending) {
                            let stby = bgVideoHost.standbySlot;
                            stby.frameReady = false;
                            stby.videoUrl = "";
                            bgVideoHost.swapPending = false;
                        }
                        bgVideoHost.targetUrlStr = nextStr;
                        bgVideoHost.activeSlot.canvasW = w;
                        bgVideoHost.activeSlot.canvasH = h;
                        bgVideoHost.activeSlot.fitMode = fm;
                        return;
                    }

                    if (bgVideoHost.swapPending && nextStr === bgVideoHost.targetUrlStr) {
                        bgVideoHost.standbySlot.canvasW = w;
                        bgVideoHost.standbySlot.canvasH = h;
                        bgVideoHost.standbySlot.fitMode = fm;
                        return;
                    }

                    // Cross-video switch: keep activeSlot playing at its latched (canvasW, canvasH, fitMode)
                    // while standbySlot decodes Frame 0 of the incoming video at the incoming (w, h, fm)!
                    let stby = bgVideoHost.standbySlot;
                    stby.canvasW = w;
                    stby.canvasH = h;
                    stby.fitMode = fm;
                    stby.frameReady = false;
                    bgVideoHost.targetUrlStr = nextStr;
                    bgVideoHost.swapPending = true;
                    stby.videoUrl = nextUrl;
                    if (stby.frameReady) {
                        commitStandbySwap();
                    } else {
                        bgSwapFallbackTimer.restart();
                    }
                }

                function syncLayoutDimsIfSameVideo() {
                    let nextUrl = root.hasGlobalVideo ? AppContext.getLocalFileUrl(root.effectiveBackgroundVideo).toString() : "";
                    if (!bgVideoHost.swapPending && nextUrl !== "" && nextUrl === bgVideoHost.activeUrlStr) {
                        bgVideoHost.activeSlot.canvasW = currentLayoutW();
                        bgVideoHost.activeSlot.canvasH = currentLayoutH();
                        bgVideoHost.activeSlot.fitMode = root.effectiveBackgroundFitMode;
                    } else if (bgVideoHost.swapPending) {
                        bgVideoHost.standbySlot.canvasW = currentLayoutW();
                        bgVideoHost.standbySlot.canvasH = currentLayoutH();
                        bgVideoHost.standbySlot.fitMode = root.effectiveBackgroundFitMode;
                    }
                }

                property bool syncScheduled: false
                function flushSyncNow() {
                    if (bgVideoHost.syncScheduled) {
                        bgVideoHost.syncScheduled = false;
                        bgVideoHost.syncTargetVideo();
                    }
                }
                function scheduleSyncTargetVideo() {
                    if (!bgVideoHost.syncScheduled) {
                        bgVideoHost.syncScheduled = true;
                        Qt.callLater(bgVideoHost.flushSyncNow);
                    }
                }

                Connections {
                    target: root
                    function onEffectiveBackgroundVideoChanged() { bgVideoHost.scheduleSyncTargetVideo() }
                    function onEffectiveBackgroundFitModeChanged() { bgVideoHost.scheduleSyncTargetVideo() }
                    function onLayoutPropsChanged() { bgVideoHost.scheduleSyncTargetVideo() }
                }

                Component.onCompleted: syncTargetVideo()

                BgVideoSlot {
                    id: bgSlotA
                    isActiveSlot: bgVideoHost.activeIsA
                    onFirstFrameDecoded: {
                        if (!isActiveSlot && bgVideoHost.swapPending) {
                            bgVideoHost.commitStandbySwap()
                        }
                    }
                }

                BgVideoSlot {
                    id: bgSlotB
                    isActiveSlot: !bgVideoHost.activeIsA
                    onFirstFrameDecoded: {
                        if (!isActiveSlot && bgVideoHost.swapPending) {
                            bgVideoHost.commitStandbySwap()
                        }
                    }
                }
            }
        }
    }

    // Layer 1: Stationary Slide Background (below animated slide layers; culled when blank so root draws 0 overdraw)
    SlidePreview {
        id: stationarySlide
        objectName: "stationarySlide"
        anchors.fill: parent
        z: 0
        opacity: 1.0
        visible: !root.isBlankOutput && !root.isTransparentLayout && !root.hasGlobalVideo && !root.bgFullyCleared
        layer.enabled: bgOpacityAnim.running && !root.isBlankOutput && !root.isTransparentLayout && !root.hasGlobalVideo
        layer.smooth: true
        layoutName: root.layoutName
        sharedLayoutProps: root.layoutProps
        slideText: ""
        nextSlideText: ""
        globalBackgroundMedia: (root.isStage || !root.allowDeckBackground) ? "" : root.globalBackgroundMedia
        globalBackgroundFitMode: root.globalBackgroundFitMode
        showBackground: !root.isTransparentLayout && !root.hasGlobalVideo

        renderBackground: !root.isTransparentLayout && !root.hasGlobalVideo
        renderTimers: false
        renderText: false
        renderCustomElements: false
    }

    // GPU #1: Render-thread OpacityAnimators for Clear/Restore Background fades
    ParallelAnimation {
        id: bgOpacityAnim
        objectName: "bgOpacityAnim"

        OpacityAnimator {
            id: bgVideoFadeAnim
            target: backgroundVideoLoader
            duration: Math.max(1, root.transitionDurationMs)
            easing.type: Easing.InOutQuad
        }
        OpacityAnimator {
            id: bgStaticFadeAnim
            target: stationarySlide
            duration: Math.max(1, root.transitionDurationMs)
            easing.type: Easing.InOutQuad
        }
        onFinished: {
            const finalOp = root.clearBackground ? 0.0 : 1.0;
            backgroundVideoLoader.opacity = finalOp;
            stationarySlide.opacity = finalOp;
            root.bgFullyCleared = root.clearBackground;
        }
    }

    // Layer 2A & 2B: Ping-pong SlidePreview buffers for animated slide content
    // (text, foreground media, custom elements). Keeping two buffers eliminates
    // outgoing re-layout and async image reload flicker during cross-dissolves.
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
            if (root.inactiveLayer === slideLayerA && foregroundImageReady && !root.backgroundVideoSwapPending) {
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
            if (root.inactiveLayer === slideLayerB && foregroundImageReady && !root.backgroundVideoSwapPending) {
                if (root.pendingDissolve) {
                    root.startPendingDissolve();
                } else if (root.pendingCut) {
                    root.commitPendingCut();
                }
            }
        }
    }

    // Layer 4: Stationary Timers Overlay (culled completely when blank or layout has 0 timers)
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
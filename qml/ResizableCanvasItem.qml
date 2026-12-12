import QtQuick
import fohmedia
import QtQuick.Controls

Item {
    id: root

    property color strokeColor: "#ff8c00"
    property real canvasScale: 1.0
    property bool isSelected: false
    property bool locked: false
    property string elementLabel: ""
    property string elementId: ""
    property bool snapEnabled: true
    property bool gridSnapEnabled: false
    property int gridSize: 40
    property int canvasWidth: 1920
    property int canvasHeight: 1080
    property var getSiblingBoundsFn: null

    readonly property real invScale: 1.0 / Math.max(0.05, canvasScale)
    readonly property real handleVisualSize: 9 * invScale
    readonly property real handleHitSize: 16 * invScale

    property bool isInteracting: false
    property bool isHovered: false
    property var _cachedSnapX: []
    property var _cachedSnapY: []
    property string _lastGuidesKey: ""

    signal boundsChanged(real newX, real newY, real newWidth, real newHeight)
    signal clicked()
    signal snapGuidesChanged(var vGuides, var hGuides)

    function _cacheSnapTargets() {
        let xs = [0, root.canvasWidth / 2, root.canvasWidth];
        let ys = [0, root.canvasHeight / 2, root.canvasHeight];
        if (typeof root.getSiblingBoundsFn === "function") {
            let siblings = root.getSiblingBoundsFn(root.elementId);
            if (siblings) {
                for (let i = 0; i < siblings.length; ++i) {
                    let s = siblings[i];
                    xs.push(s.x, s.x + s.width / 2, s.x + s.width);
                    ys.push(s.y, s.y + s.height / 2, s.y + s.height);
                }
            }
        }
        root._cachedSnapX = xs;
        root._cachedSnapY = ys;
    }

    function _emitGuides(vGuides, hGuides) {
        let key = vGuides.join(",") + "|" + hGuides.join(",");
        if (key !== root._lastGuidesKey) {
            root._lastGuidesKey = key;
            root.snapGuidesChanged(vGuides, hGuides);
        }
    }

    function _clearGuides() {
        _emitGuides([], []);
    }

    function _snapDragPosition(candX, candY) {
        let x = candX;
        let y = candY;
        let vGuides = [];
        let hGuides = [];

        if (root.gridSnapEnabled && root.gridSize > 1) {
            x = Math.round(x / root.gridSize) * root.gridSize;
            y = Math.round(y / root.gridSize) * root.gridSize;
        }

        if (root.snapEnabled) {
            let thresh = 8 * root.invScale;
            let bestDx = thresh + 1;
            let bestV = null;
            let myXs = [x, x + root.width / 2, x + root.width];
            for (let i = 0; i < root._cachedSnapX.length; ++i) {
                let tx = root._cachedSnapX[i];
                for (let j = 0; j < myXs.length; ++j) {
                    let d = tx - myXs[j];
                    if (Math.abs(d) < Math.abs(bestDx)) {
                        bestDx = d;
                        bestV = tx;
                    }
                }
            }
            if (bestV !== null) {
                x += bestDx;
                vGuides.push(bestV);
            }

            let bestDy = thresh + 1;
            let bestH = null;
            let myYs = [y, y + root.height / 2, y + root.height];
            for (let i = 0; i < root._cachedSnapY.length; ++i) {
                let ty = root._cachedSnapY[i];
                for (let j = 0; j < myYs.length; ++j) {
                    let d = ty - myYs[j];
                    if (Math.abs(d) < Math.abs(bestDy)) {
                        bestDy = d;
                        bestH = ty;
                    }
                }
            }
            if (bestH !== null) {
                y += bestDy;
                hGuides.push(bestH);
            }
        }

        _emitGuides(vGuides, hGuides);
        return { x: Math.round(x), y: Math.round(y) };
    }

    // Selection & hover outline (stays constant screen-space thickness at any zoom)
    Rectangle {
        id: selectionBox
        anchors.fill: parent
        z: 100
        color: root.isSelected ? Qt.rgba(root.strokeColor.r, root.strokeColor.g, root.strokeColor.b, 0.05) : "transparent"
        border.color: root.strokeColor
        border.width: (root.isSelected ? 2 : (root.isHovered ? 1.5 : 1)) * root.invScale
        opacity: root.isSelected ? 1.0 : (root.isHovered ? 0.85 : 0.45)

        // Drag surface
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: root.locked ? Qt.ForbiddenCursor : Qt.SizeAllCursor

            property real startMouseX: 0
            property real startMouseY: 0
            property real startItemX: 0
            property real startItemY: 0
            property bool dragging: false

            onEntered: root.isHovered = true
            onExited: root.isHovered = false

            onPressed: function(mouse) {
                root.clicked()
                if (root.locked) return;
                let p = mapToItem(root.parent, mouse.x, mouse.y)
                startMouseX = p.x
                startMouseY = p.y
                startItemX = root.x
                startItemY = root.y
                dragging = true
                root.isInteracting = true
                root._cacheSnapTargets()
            }

            onPositionChanged: function(mouse) {
                if (!dragging || root.locked) return;
                let p = mapToItem(root.parent, mouse.x, mouse.y)
                let candX = startItemX + (p.x - startMouseX)
                let candY = startItemY + (p.y - startMouseY)
                let snapped = root._snapDragPosition(candX, candY)
                root.x = snapped.x
                root.y = snapped.y
            }

            onReleased: {
                if (!dragging) return;
                dragging = false
                root.isInteracting = false
                root._clearGuides()
                root.boundsChanged(Math.round(root.x), Math.round(root.y), Math.round(root.width), Math.round(root.height))
            }

            onCanceled: {
                if (!dragging) return;
                dragging = false
                root.isInteracting = false
                root._clearGuides()
            }
        }

        Component.onDestruction: {
            if (root.isInteracting) {
                root.isInteracting = false
                root._clearGuides()
            }
        }

        // Top-left floating label pill when selected
        Rectangle {
            visible: root.isSelected && root.elementLabel !== ""
            x: 0
            y: -height - (4 * root.invScale)
            width: badgeRow.implicitWidth + (12 * root.invScale)
            height: badgeRow.implicitHeight + (4 * root.invScale)
            radius: 3 * root.invScale
            color: root.strokeColor
            Row {
                id: badgeRow
                anchors.centerIn: parent
                spacing: 4 * root.invScale
                Text {
                    text: root.locked ? ("\uD83D\uDD12 " + root.elementLabel) : root.elementLabel
                    color: "#0e0e10"
                    font.pixelSize: 11 * root.invScale
                    font.bold: true
                }
            }
        }

        // Live dimensions badge while dragging or resizing
        Rectangle {
            visible: root.isInteracting
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height + (6 * root.invScale)
            width: dimText.implicitWidth + (12 * root.invScale)
            height: dimText.implicitHeight + (4 * root.invScale)
            radius: 3 * root.invScale
            color: "#18181c"
            border.color: root.strokeColor
            border.width: 1 * root.invScale
            Text {
                id: dimText
                anchors.centerIn: parent
                text: Math.round(root.x) + ", " + Math.round(root.y) + "  \u2022  " + Math.round(root.width) + " \u00D7 " + Math.round(root.height)
                color: "#f4f4f5"
                font.pixelSize: 11 * root.invScale
                font.family: AppContext.fixedFontFamily
            }
        }

        // Constant screen-space resize handle
        component ResizeHandle : Item {
            width: root.handleHitSize
            height: root.handleHitSize
            visible: root.isSelected && !root.locked

            property bool topEdge: false
            property bool bottomEdge: false
            property bool leftEdge: false
            property bool rightEdge: false

            Rectangle {
                anchors.centerIn: parent
                width: root.handleVisualSize
                height: root.handleVisualSize
                radius: 1.5 * root.invScale
                color: "#ffffff"
                border.color: root.strokeColor
                border.width: 1.5 * root.invScale
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: {
                    if ((parent.topEdge && parent.leftEdge) || (parent.bottomEdge && parent.rightEdge)) return Qt.SizeFDiagCursor
                    if ((parent.topEdge && parent.rightEdge) || (parent.bottomEdge && parent.leftEdge)) return Qt.SizeBDiagCursor
                    if (parent.topEdge || parent.bottomEdge) return Qt.SizeVerCursor
                    return Qt.SizeHorCursor
                }

                property real startX: 0
                property real startY: 0
                property real initialX: 0
                property real initialY: 0
                property real initialWidth: 0
                property real initialHeight: 0

                onPressed: function(mouse) {
                    root.clicked()
                    if (root.locked) return;
                    let mappedPoint = mapToItem(root.parent, mouse.x, mouse.y)
                    startX = mappedPoint.x
                    startY = mappedPoint.y
                    initialX = root.x
                    initialY = root.y
                    initialWidth = root.width
                    initialHeight = root.height
                    root.isInteracting = true
                    root._cacheSnapTargets()
                }

                onPositionChanged: function(mouse) {
                    if (!pressed || root.locked) return;

                    let mappedPoint = mapToItem(root.parent, mouse.x, mouse.y)
                    let dx = mappedPoint.x - startX
                    let dy = mappedPoint.y - startY

                    let newX = initialX
                    let newY = initialY
                    let newWidth = initialWidth
                    let newHeight = initialHeight

                    if (parent.leftEdge) {
                        newX += dx
                        newWidth -= dx
                    } else if (parent.rightEdge) {
                        newWidth += dx
                    }

                    if (parent.topEdge) {
                        newY += dy
                        newHeight -= dy
                    } else if (parent.bottomEdge) {
                        newHeight += dy
                    }

                    // Snap active edges to nearest smart guide
                    let vGuides = []
                    let hGuides = []
                    let thresh = 8 * root.invScale
                    if (root.snapEnabled) {
                        if (parent.leftEdge) {
                            let bestDist = thresh + 1, bestVal = newX
                            for (let i = 0; i < root._cachedSnapX.length; ++i) {
                                let tx = root._cachedSnapX[i]
                                let d = Math.abs(newX - tx)
                                if (d < bestDist) { bestDist = d; bestVal = tx }
                            }
                            if (bestDist <= thresh) {
                                newWidth += (newX - bestVal); newX = bestVal; vGuides.push(bestVal)
                            }
                        } else if (parent.rightEdge) {
                            let rEdge = newX + newWidth
                            let bestDist = thresh + 1, bestVal = rEdge
                            for (let i = 0; i < root._cachedSnapX.length; ++i) {
                                let tx = root._cachedSnapX[i]
                                let d = Math.abs(rEdge - tx)
                                if (d < bestDist) { bestDist = d; bestVal = tx }
                            }
                            if (bestDist <= thresh) {
                                newWidth = bestVal - newX; vGuides.push(bestVal)
                            }
                        }
                        if (parent.topEdge) {
                            let bestDist = thresh + 1, bestVal = newY
                            for (let i = 0; i < root._cachedSnapY.length; ++i) {
                                let ty = root._cachedSnapY[i]
                                let d = Math.abs(newY - ty)
                                if (d < bestDist) { bestDist = d; bestVal = ty }
                            }
                            if (bestDist <= thresh) {
                                newHeight += (newY - bestVal); newY = bestVal; hGuides.push(bestVal)
                            }
                        } else if (parent.bottomEdge) {
                            let bEdge = newY + newHeight
                            let bestDist = thresh + 1, bestVal = bEdge
                            for (let i = 0; i < root._cachedSnapY.length; ++i) {
                                let ty = root._cachedSnapY[i]
                                let d = Math.abs(bEdge - ty)
                                if (d < bestDist) { bestDist = d; bestVal = ty }
                            }
                            if (bestDist <= thresh) {
                                newHeight = bestVal - newY; hGuides.push(bestVal)
                            }
                        }
                    }

                    // Shift locks aspect ratio on corner handles (applied after snapping so ratio stays exact)
                    let isCorner = (parent.leftEdge || parent.rightEdge) && (parent.topEdge || parent.bottomEdge)
                    if (isCorner && (mouse.modifiers & Qt.ShiftModifier) && initialHeight > 0 && initialWidth > 0) {
                        let aspect = initialWidth / initialHeight
                        if (Math.abs(dx) >= Math.abs(dy)) {
                            let targetH = Math.max(20, newWidth / aspect)
                            if (parent.topEdge) newY = initialY + (initialHeight - targetH)
                            newHeight = targetH
                            hGuides = []
                        } else {
                            let targetW = Math.max(20, newHeight * aspect)
                            if (parent.leftEdge) newX = initialX + (initialWidth - targetW)
                            newWidth = targetW
                            vGuides = []
                        }
                    }

                    // Clamp to minimum 20px rather than freezing when dragged quickly past opposite edge
                    if (newWidth < 20) {
                        if (parent.leftEdge) newX = initialX + initialWidth - 20
                        newWidth = 20
                        vGuides = []
                    }
                    if (newHeight < 20) {
                        if (parent.topEdge) newY = initialY + initialHeight - 20
                        newHeight = 20
                        hGuides = []
                    }

                    root._emitGuides(vGuides, hGuides)
                    root.x = Math.round(newX)
                    root.width = Math.round(newWidth)
                    root.y = Math.round(newY)
                    root.height = Math.round(newHeight)
                }

                onReleased: {
                    let wasInteracting = root.isInteracting
                    root.isInteracting = false
                    root._clearGuides()
                    if (!wasInteracting || root.locked) return;
                    root.boundsChanged(Math.round(root.x), Math.round(root.y), Math.round(root.width), Math.round(root.height))
                }

                onCanceled: {
                    root.isInteracting = false
                    root._clearGuides()
                }
            }
        }

        ResizeHandle { anchors.verticalCenter: parent.top; anchors.horizontalCenter: parent.left; topEdge: true; leftEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.top; anchors.horizontalCenter: parent.horizontalCenter; topEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.top; anchors.horizontalCenter: parent.right; topEdge: true; rightEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.verticalCenter; anchors.horizontalCenter: parent.right; rightEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.bottom; anchors.horizontalCenter: parent.right; bottomEdge: true; rightEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; bottomEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.bottom; anchors.horizontalCenter: parent.left; bottomEdge: true; leftEdge: true }
        ResizeHandle { anchors.verticalCenter: parent.verticalCenter; anchors.horizontalCenter: parent.left; leftEdge: true }
    }
}

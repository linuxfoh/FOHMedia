import QtQuick

Item {
    id: root

    property bool shadowEnabled: false
    property color shadowColor: "#c8000000"
    property int shadowBlur: 8
    property int shadowOffsetX: 3
    property int shadowOffsetY: 3

    property string text: ""
    property string fontFamily: "Bebas Neue"
    property int fontSize: 60
    property bool isBold: false
    property bool isItalic: false
    property bool allCaps: false
    property int horizontalAlignment: Text.AlignHCenter
    property int verticalAlignment: Text.AlignVCenter
    property int textFormat: Text.PlainText
    property int textRenderType: Text.QtRendering
    property int textRenderQuality: Text.DefaultRenderTypeQuality
    property real displayScale: 1.0

    readonly property bool effectiveActive:
        root.visible &&
        root.shadowEnabled &&
        root.text !== "" &&
        root.width > 0 &&
        root.height > 0 &&
        root.shadowColor.a > 0.001

    // When projected blur sigma in physical display pixels is sub-pixel (< 0.85 px, e.g. 220 px slide
    // thumbnail cards in ServicesView), skip the 3-FBO separable shader chain and draw a zero-FBO
    // batched distance-field vector shadow instead.
    readonly property bool useSubpixelHardFallback:
        (root.shadowBlur * 0.5 * Math.max(0.05, root.displayScale)) < 0.85

    // Quantize displayScale into discrete buckets so window resizing / canvas zooming
    // never thrashes GPU FBO allocations on intermediate frames.
    function quantizeDisplayScale(s) {
        if (s <= 0.15) return 0.15;
        if (s <= 0.25) return 0.25;
        if (s <= 0.375) return 0.375;
        if (s <= 0.5) return 0.5;
        if (s <= 0.75) return 0.75;
        if (s <= 1.0) return 1.0;
        if (s <= 1.5) return 1.5;
        return 2.0;
    }

    function computeGaussianKernel(sigma) {
        if (sigma <= 0.001) {
            return {
                weights: Qt.vector4d(1.0, 0.0, 0.0, 0.0),
                offsets: Qt.vector4d(0.0, 1.0, 3.0, 5.0)
            };
        }
        let twoSigSq = 2.0 * sigma * sigma;
        let g0 = 1.0;
        let g1 = Math.exp(-1.0 / twoSigSq);
        let g2 = Math.exp(-4.0 / twoSigSq);
        let g3 = Math.exp(-9.0 / twoSigSq);
        let g4 = Math.exp(-16.0 / twoSigSq);
        let g5 = Math.exp(-25.0 / twoSigSq);
        let g6 = Math.exp(-36.0 / twoSigSq);

        let w0 = g0;
        let w12 = g1 + g2;
        let w34 = g3 + g4;
        let w56 = g5 + g6;
        let norm = w0 + 2.0 * (w12 + w34 + w56);

        return {
            weights: Qt.vector4d(w0 / norm, w12 / norm, w34 / norm, w56 / norm),
            offsets: Qt.vector4d(
                0.0,
                w12 > 1e-9 ? (1.0 + g2 / w12) : 1.0,
                w34 > 1e-9 ? (3.0 + g4 / w34) : 3.0,
                w56 > 1e-9 ? (5.0 + g6 / w56) : 5.0
            )
        };
    }

    // Fast path when blur == 0 or sub-pixel thumbnail scale: zero FBO allocations, batched distance-field vector shadow
    Loader {
        id: hardShadowLoader
        active: root.effectiveActive && (root.shadowBlur <= 0 || root.useSubpixelHardFallback)
        sourceComponent: Text {
            x: root.shadowOffsetX
            y: root.shadowOffsetY
            width: root.width
            height: root.height
            text: root.textFormat === Text.RichText
                  ? root.text.replace(/\s+color=(?:"[^"]*"|'[^']*')/gi, "").replace(/color\s*:[^;"']+;?/gi, "")
                  : root.text
            color: root.shadowColor
            font.family: root.fontFamily !== "" ? root.fontFamily : "Bebas Neue"
            font.pixelSize: root.fontSize > 0 ? root.fontSize : 60
            font.bold: root.isBold
            font.italic: root.isItalic
            font.capitalization: root.allCaps ? Font.AllUppercase : Font.MixedCase
            horizontalAlignment: root.horizontalAlignment
            verticalAlignment: root.verticalAlignment
            wrapMode: Text.WordWrap
            textFormat: root.textFormat
            lineHeight: 1.0
            lineHeightMode: Text.ProportionalHeight
            renderType: root.textRenderType
            renderTypeQuality: root.textRenderQuality
        }
    }

    // 2-pass separable Gaussian blur (7 horizontal + 7 vertical bilinear taps at downsampled FBO
    // resolution), cached in a QSGLayer texture so 60 FPS video backgrounds & canvas drags pay
    // only a 1-sample hardware textured quad blit per frame with zero per-frame shader execution.
    Loader {
        id: blurShadowLoader
        active: root.effectiveActive && root.shadowBlur > 0 && !root.useSubpixelHardFallback
        sourceComponent: Item {
            id: blurContainer

            readonly property real sigmaLayout: Math.max(0.5, root.shadowBlur * 0.5)
            readonly property real bucketedDispScale: root.quantizeDisplayScale(Math.max(0.05, root.displayScale))
            readonly property int pad: Math.ceil(sigmaLayout * 4.0 + (4.0 / bucketedDispScale))
            readonly property int paddedW: Math.max(8, Math.ceil(root.width + 2 * pad))
            readonly property int paddedH: Math.max(8, Math.ceil(root.height + 2 * pad))

            readonly property real fboScale: Math.min(
                bucketedDispScale,
                2.1 / sigmaLayout,
                2048.0 / paddedW,
                2048.0 / paddedH
            )
            readonly property int fboW: Math.max(8, Math.round(paddedW * fboScale))
            readonly property int fboH: Math.max(8, Math.round(paddedH * fboScale))
            readonly property real actualScale: 0.5 * ((fboW / paddedW) + (fboH / paddedH))
            readonly property int guardInset: Math.min(pad, Math.ceil(2.0 / Math.max(0.02, actualScale)))
            readonly property real sigmaTexels: sigmaLayout * actualScale
            readonly property var kernel: root.computeGaussianKernel(sigmaTexels)

            x: root.shadowOffsetX - pad
            y: root.shadowOffsetY - pad
            width: paddedW
            height: paddedH

            Item {
                id: shadowSourceBox
                width: blurContainer.paddedW
                height: blurContainer.paddedH

                // 2-texel transparent guard border prevents ClampToEdge streaking if multi-line text overflows
                Item {
                    x: blurContainer.guardInset
                    y: blurContainer.guardInset
                    width: Math.max(1, blurContainer.paddedW - 2 * blurContainer.guardInset)
                    height: Math.max(1, blurContainer.paddedH - 2 * blurContainer.guardInset)
                    clip: true

                    Text {
                        x: blurContainer.pad - blurContainer.guardInset
                        y: blurContainer.pad - blurContainer.guardInset
                        width: root.width
                        height: root.height
                        text: root.text
                        color: "#ffffff"
                        font.family: root.fontFamily !== "" ? root.fontFamily : "Bebas Neue"
                        font.pixelSize: root.fontSize > 0 ? root.fontSize : 60
                        font.bold: root.isBold
                        font.italic: root.isItalic
                        font.capitalization: root.allCaps ? Font.AllUppercase : Font.MixedCase
                        horizontalAlignment: root.horizontalAlignment
                        verticalAlignment: root.verticalAlignment
                        wrapMode: Text.WordWrap
                        textFormat: root.textFormat
                        lineHeight: 1.0
                        lineHeightMode: Text.ProportionalHeight
                        renderType: root.textRenderType
                        renderTypeQuality: root.textRenderQuality
                    }
                }
            }

            ShaderEffectSource {
                id: shadowTextureSource
                sourceItem: shadowSourceBox
                textureSize: Qt.size(blurContainer.fboW, blurContainer.fboH)
                live: true
                hideSource: true
                smooth: true
                wrapMode: ShaderEffectSource.ClampToEdge
                visible: false
            }

            // Pass 1: 7-tap 1D horizontal Gaussian blur evaluated at (fboW x fboH)
            ShaderEffect {
                id: horizBlurEffect
                objectName: "dropShadowHorizShaderEffect"
                width: blurContainer.fboW
                height: blurContainer.fboH
                property variant source: shadowTextureSource
                property real texelStepX: 1.0 / blurContainer.fboW
                property vector4d weights: blurContainer.kernel.weights
                property vector4d offsets: blurContainer.kernel.offsets
                fragmentShader: "qrc:/fohmedia/shaders/drop_shadow_h.frag.qsb"
            }

            ShaderEffectSource {
                id: horizBlurSource
                sourceItem: horizBlurEffect
                textureSize: Qt.size(blurContainer.fboW, blurContainer.fboH)
                live: true
                hideSource: true
                smooth: true
                wrapMode: ShaderEffectSource.ClampToEdge
                visible: false
            }

            // Pass 2: 7-tap 1D vertical Gaussian blur + premultiplied tint, cached in an FBO layer
            // at (fboW x fboH) so static frames over 60 FPS video cost only a single textured quad blit.
            ShaderEffect {
                id: shadowEffect
                objectName: "dropShadowShaderEffect"
                anchors.fill: parent
                layer.enabled: true
                layer.textureSize: Qt.size(blurContainer.fboW, blurContainer.fboH)
                layer.smooth: true
                property variant source: horizBlurSource
                property real texelStepY: 1.0 / blurContainer.fboH
                property vector4d weights: blurContainer.kernel.weights
                property vector4d offsets: blurContainer.kernel.offsets
                property vector4d shadowPremul: Qt.vector4d(
                    root.shadowColor.r * root.shadowColor.a,
                    root.shadowColor.g * root.shadowColor.a,
                    root.shadowColor.b * root.shadowColor.a,
                    root.shadowColor.a
                )
                fragmentShader: "qrc:/fohmedia/shaders/drop_shadow.frag.qsb"
            }
        }
    }
}

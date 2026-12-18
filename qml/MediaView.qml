import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtMultimedia
import QtQml.Models
import fohmedia

Item {
    id: mediaViewRoot
    width: StackView.view ? StackView.view.width : (parent ? parent.width : 0)
    height: StackView.view ? StackView.view.height : (parent ? parent.height : 0)

    property int activeTab: 0 // 0 = Images, 1 = Videos
    property string searchQuery: ""
    property int cardBaseWidth: 230
    property bool _completedInit: false
    property string hoveredVideoPath: ""
    property string _pendingHoverVideoPath: ""

    Timer {
        id: hoverPreviewDelayTimer
        interval: 250
        repeat: false
        onTriggered: {
            if (mediaViewRoot.visible && mediaViewRoot.activeTab === 1 && mediaViewRoot._pendingHoverVideoPath !== "") {
                mediaViewRoot.hoveredVideoPath = mediaViewRoot._pendingHoverVideoPath
            }
        }
    }

    function requestVideoHoverPreview(path) {
        mediaViewRoot._pendingHoverVideoPath = path
        if (mediaViewRoot.hoveredVideoPath !== path) {
            mediaViewRoot.hoveredVideoPath = ""
            hoverPreviewDelayTimer.restart()
        }
    }

    function cancelVideoHoverPreview(path) {
        if (!path || mediaViewRoot._pendingHoverVideoPath === path) {
            mediaViewRoot._pendingHoverVideoPath = ""
            hoverPreviewDelayTimer.stop()
        }
        if (!path || mediaViewRoot.hoveredVideoPath === path) {
            mediaViewRoot.hoveredVideoPath = ""
        }
    }

    // Selected asset state for right-side Inspector & Preview Stage
    property bool inspectorOpen: false
    property bool selectedIsImage: true
    property int selectedSourceIndex: -1
    property string selectedFileName: ""
    property string selectedFilePath: ""
    property url selectedFileUrl: ""
    property size selectedImageDims: Qt.size(0, 0)

    readonly property bool hasOpenDialog:
        importDialog.visible ||
        renameDialog.visible ||
        deleteDialog.visible

    readonly property string checkerboardSvg:
        "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'><rect width='8' height='8' fill='%231b1c22'/><rect x='8' width='8' height='8' fill='%2323252d'/><rect y='8' width='8' height='8' fill='%2323252d'/><rect x='8' y='8' width='8' height='8' fill='%231b1c22'/></svg>"

    function fileExtension(name) {
        if (!name) return ""
        let idx = name.lastIndexOf(".")
        if (idx < 0 || idx === name.length - 1) return ""
        return name.substring(idx + 1).toUpperCase()
    }

    function formatDuration(ms) {
        if (!ms || ms <= 0) return "0:00"
        let totalSec = Math.floor(ms / 1000)
        let mins = Math.floor(totalSec / 60)
        let secs = totalSec % 60
        return mins + ":" + (secs < 10 ? "0" : "") + secs
    }

    function formatAspectRatio(w, h) {
        if (!w || !h || w <= 0 || h <= 0) return ""
        let a = Math.round(w)
        let b = Math.round(h)
        while (b !== 0) {
            let t = b
            b = a % b
            a = t
        }
        let rw = Math.round(w / a)
        let rh = Math.round(h / a)
        if (rw <= 32 && rh <= 32) return rw + ":" + rh
        return (w / h).toFixed(2) + ":1"
    }

    function openImportDialog() {
        if (mediaViewRoot.activeTab === 0) {
            importDialog.nameFilters = ["Image files (*.png *.jpg *.jpeg *.gif *.bmp *.webp)"]
            importDialog.title = "Import Images"
        } else {
            importDialog.nameFilters = ["Video files (*.mp4 *.mov *.avi *.mkv *.webm)"]
            importDialog.title = "Import Videos"
        }
        importDialog.open()
    }

    function selectAsset(isImage, sourceIndex, name, path, url) {
        mediaViewRoot.cancelVideoHoverPreview("")
        if (inspectorVideoLoader.item) {
            inspectorVideoLoader.item.stop()
        }
        mediaViewRoot.selectedIsImage = isImage
        mediaViewRoot.selectedSourceIndex = sourceIndex
        mediaViewRoot.selectedFileName = name
        mediaViewRoot.selectedFilePath = path
        mediaViewRoot.selectedFileUrl = url
        mediaViewRoot.selectedImageDims = isImage
            ? AppContext.imageMediaModel.getImageDimensions(path)
            : Qt.size(0, 0)
        mediaViewRoot.inspectorOpen = true
        if (!isImage) {
            Qt.callLater(function() {
                if (mediaViewRoot.inspectorOpen && !mediaViewRoot.selectedIsImage && mediaViewRoot.visible && inspectorVideoLoader.item) {
                    inspectorVideoLoader.item.play()
                }
            })
        }
    }

    function clearSelection() {
        if (inspectorVideoLoader.item) {
            inspectorVideoLoader.item.stop()
        }
        mediaViewRoot.inspectorOpen = false
        mediaViewRoot.selectedSourceIndex = -1
        mediaViewRoot.selectedFileName = ""
        mediaViewRoot.selectedFilePath = ""
        mediaViewRoot.selectedFileUrl = ""
        mediaViewRoot.selectedImageDims = Qt.size(0, 0)
    }

    function openRename(isImage, sourceIndex, name) {
        renameDialog.isImage = isImage
        renameDialog.fileIndex = sourceIndex
        renameDialog.currentName = name
        renameDialog.open()
    }

    function openDelete(isImage, sourceIndex, name) {
        deleteDialog.isImage = isImage
        deleteDialog.fileIndex = sourceIndex
        deleteDialog.fileName = name
        deleteDialog.open()
    }

    function handleDroppedUrls(urls) {
        let imageExts = ["png", "jpg", "jpeg", "gif", "bmp", "webp"]
        let videoExts = ["mp4", "mov", "avi", "mkv", "webm"]
        let imgUrls = []
        let vidUrls = []

        for (let i = 0; i < urls.length; i++) {
            let s = urls[i].toString()
            let dot = s.lastIndexOf(".")
            if (dot < 0) continue
            let ext = s.substring(dot + 1).toLowerCase()
            if (imageExts.indexOf(ext) !== -1) imgUrls.push(urls[i])
            else if (videoExts.indexOf(ext) !== -1) vidUrls.push(urls[i])
        }

        if (imgUrls.length > 0) AppContext.imageMediaModel.importFiles(imgUrls)
        if (vidUrls.length > 0) AppContext.videoMediaModel.importFiles(vidUrls)

        if (vidUrls.length > 0 && imgUrls.length === 0) {
            mediaViewRoot.activeTab = 1
        } else if (imgUrls.length > 0 && vidUrls.length === 0) {
            mediaViewRoot.activeTab = 0
        }
    }

    onSearchQueryChanged: {
        if (activeTab === 0) filteredImageModel.updateFilter()
        else filteredVideoModel.updateFilter()
    }

    onActiveTabChanged: {
        mediaViewRoot.cancelVideoHoverPreview("")
        if (activeTab !== 1) {
            AppContext.videoMediaModel.cancelPendingThumbnails()
        } else {
            filteredVideoModel.updateFilter()
        }
        if (activeTab === 0) {
            filteredImageModel.updateFilter()
        }
        if (mediaViewRoot.inspectorOpen && ((activeTab === 0 && !selectedIsImage) || (activeTab === 1 && selectedIsImage))) {
            clearSelection()
        }
    }

    onVisibleChanged: {
        if (!visible) {
            mediaViewRoot.cancelVideoHoverPreview("")
            if (inspectorVideoLoader.item) {
                inspectorVideoLoader.item.pause()
            }
            AppContext.videoMediaModel.cancelPendingThumbnails()
        } else if (_completedInit) {
            AppContext.imageMediaModel.refresh()
            AppContext.videoMediaModel.refresh()
        }
    }

    Component.onCompleted: {
        AppContext.imageMediaModel.refresh()
        AppContext.videoMediaModel.refresh()
        filteredImageModel.updateFilter()
        filteredVideoModel.updateFilter()
        _completedInit = true
    }

    Component.onDestruction: {
        mediaViewRoot.cancelVideoHoverPreview("")
        if (inspectorVideoLoader.item) {
            inspectorVideoLoader.item.stop()
        }
        AppContext.videoMediaModel.cancelPendingThumbnails()
    }

    // ── FILTERED DELEGATE MODELS (preserves exact source index for rename/delete) ──
    DelegateModel {
        id: filteredImageModel
        model: AppContext.imageMediaModel

        groups: DelegateModelGroup {
            id: visibleImagesGroup
            name: "visible"
            includeByDefault: false
        }
        filterOnGroup: "visible"

        items.onChanged: updateFilter()

        function updateFilter() {
            let q = mediaViewRoot.searchQuery.toLowerCase().trim()
            for (let i = 0; i < items.count; i++) {
                let entry = items.get(i)
                let fname = entry && entry.model ? (entry.model.fileName || "") : ""
                let match = (q === "" || fname.toLowerCase().indexOf(q) !== -1)
                items.setGroups(i, 1, match ? ["items", "visible"] : ["items"])
            }
        }

        delegate: Item {
            id: imgCell
            width: imageGrid.cellWidth
            height: imageGrid.cellHeight

            readonly property int srcIdx: DelegateModel.itemsIndex
            readonly property bool isSelected: mediaViewRoot.inspectorOpen && mediaViewRoot.selectedIsImage && mediaViewRoot.selectedFilePath === model.filePath
            readonly property string extLabel: mediaViewRoot.fileExtension(model.fileName)
            readonly property bool hasAlphaFormat: extLabel === "PNG" || extLabel === "WEBP" || extLabel === "GIF"

            Rectangle {
                id: imgCard
                anchors.fill: parent
                anchors.margins: 7
                radius: 8
                color: imgCell.isSelected ? "#26262f" : (imgHover.hovered ? "#23232b" : "#1e1e24")
                border.color: imgCell.isSelected
                              ? palette.highlight
                              : (imgHover.hovered ? "#424452" : "#2c2c35")
                border.width: imgCell.isSelected ? 2 : 1

                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                HoverHandler {
                    id: imgHover
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: imgCell.isSelected ? 2 : 1
                    spacing: 0

                    // 16:9 Thumbnail Viewport
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Rectangle {
                            anchors.fill: parent
                            topLeftRadius: 6
                            topRightRadius: 6
                            color: "#111216"
                        }

                        // Subtle checkerboard only for alpha-capable formats
                        Image {
                            anchors.fill: parent
                            visible: imgCell.hasAlphaFormat
                            source: imgCell.hasAlphaFormat ? mediaViewRoot.checkerboardSvg : ""
                            fillMode: Image.Tile
                            opacity: 0.55
                        }

                        Image {
                            id: thumbImg
                            anchors.fill: parent
                            anchors.margins: 4
                            source: model.filePath ? AppContext.getImageProviderUrl(model.filePath) : ""
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: true
                            sourceSize: Qt.size(480, 270)
                        }

                        // Click target to select into Inspector
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                mediaViewRoot.selectAsset(true, imgCell.srcIdx, model.fileName, model.filePath, model.fileUrl)
                            }
                        }

                        // Top-left format micro-badge
                        Rectangle {
                            visible: imgCell.extLabel !== ""
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: 7
                            radius: 4
                            color: "#cc14151a"
                            border.color: "#44ffffff"
                            border.width: 1
                            implicitHeight: 18
                            implicitWidth: imgExtLbl.implicitWidth + 10
                            Label {
                                id: imgExtLbl
                                anchors.centerIn: parent
                                text: imgCell.extLabel
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                color: "#d4d6e0"
                            }
                        }

                        // Top-right floating hover actions
                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 6
                            radius: 6
                            color: "#d916171d"
                            border.color: "#383a46"
                            border.width: 1
                            implicitHeight: 28
                            implicitWidth: imgActRow.implicitWidth + 6
                            opacity: (imgHover.hovered || imgCell.isSelected) ? 1.0 : 0.0
                            visible: opacity > 0.01
                            Behavior on opacity { NumberAnimation { duration: 120 } }

                            RowLayout {
                                id: imgActRow
                                anchors.centerIn: parent
                                spacing: 2

                                FohIconButton {
                                    iconName: "rename"
                                    iconSize: 13
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    tooltipText: "Rename"
                                    onClicked: mediaViewRoot.openRename(true, imgCell.srcIdx, model.fileName)
                                }
                                FohIconButton {
                                    iconName: "trash"
                                    iconSize: 13
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    destructive: true
                                    tooltipText: "Delete"
                                    onClicked: mediaViewRoot.openDelete(true, imgCell.srcIdx, model.fileName)
                                }
                            }
                        }
                    }

                    // Clean bottom divider
                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#282832"
                    }

                    // Clean Metadata Footer (never overlaps the image)
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        Layout.leftMargin: 9
                        Layout.rightMargin: 9
                        spacing: 6

                        Label {
                            text: model.fileName
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                            color: imgCell.isSelected ? "#ffffff" : "#dcdee8"
                            font.pixelSize: 12
                            font.bold: imgCell.isSelected
                        }
                    }
                }
            }
        }
    }

    DelegateModel {
        id: filteredVideoModel
        model: AppContext.videoMediaModel

        groups: DelegateModelGroup {
            id: visibleVideosGroup
            name: "visible"
            includeByDefault: false
        }
        filterOnGroup: "visible"

        items.onChanged: updateFilter()

        function updateFilter() {
            let q = mediaViewRoot.searchQuery.toLowerCase().trim()
            for (let i = 0; i < items.count; i++) {
                let entry = items.get(i)
                let fname = entry && entry.model ? (entry.model.fileName || "") : ""
                let match = (q === "" || fname.toLowerCase().indexOf(q) !== -1)
                items.setGroups(i, 1, match ? ["items", "visible"] : ["items"])
            }
        }

        delegate: Item {
            id: vidCell
            width: videoGrid.cellWidth
            height: videoGrid.cellHeight

            readonly property int srcIdx: DelegateModel.itemsIndex
            readonly property bool isSelected: mediaViewRoot.inspectorOpen && !mediaViewRoot.selectedIsImage && mediaViewRoot.selectedFilePath === model.filePath
            readonly property string extLabel: mediaViewRoot.fileExtension(model.fileName)
            readonly property bool isHoverTarget: mediaViewRoot.activeTab === 1 && mediaViewRoot.visible && mediaViewRoot.hoveredVideoPath === model.filePath
            readonly property bool isPlayingPreview: Boolean(hoverPreviewLoader.item && hoverPreviewLoader.item.playing)
            readonly property real effectiveDuration: (hoverPreviewLoader.item && hoverPreviewLoader.item.duration > 0)
                                                      ? hoverPreviewLoader.item.duration
                                                      : (model.durationMs || 0)

            Component.onCompleted: {
                if (mediaViewRoot.activeTab === 1 && model.filePath) {
                    AppContext.videoMediaModel.requestThumbnail(model.filePath)
                }
            }

            Rectangle {
                id: vidCard
                anchors.fill: parent
                anchors.margins: 7
                radius: 8
                color: vidCell.isSelected ? "#26262f" : (vidHover.hovered ? "#23232b" : "#1e1e24")
                border.color: vidCell.isSelected
                              ? palette.highlight
                              : (vidHover.hovered ? "#424452" : "#2c2c35")
                border.width: vidCell.isSelected ? 2 : 1

                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                HoverHandler {
                    id: vidHover
                    onHoveredChanged: {
                        if (hovered) {
                            mediaViewRoot.requestVideoHoverPreview(model.filePath)
                        } else {
                            mediaViewRoot.cancelVideoHoverPreview(model.filePath)
                        }
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: vidCell.isSelected ? 2 : 1
                    spacing: 0

                    // 16:9 Video Thumbnail Stage (static cached JPEG + single shared hover preview)
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Rectangle {
                            anchors.fill: parent
                            topLeftRadius: 6
                            topRightRadius: 6
                            color: "#0e0f13"
                        }

                        Image {
                            id: vidThumbImg
                            anchors.fill: parent
                            anchors.margins: 2
                            source: model.thumbnailPath ? AppContext.getImageProviderUrl(model.thumbnailPath) : ""
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            cache: true
                            sourceSize: Qt.size(480, 270)
                            visible: !vidCell.isPlayingPreview && source.toString() !== ""
                        }

                        // On-demand single hover video player (max 1 active decoder across the entire grid)
                        Loader {
                            id: hoverPreviewLoader
                            anchors.fill: parent
                            anchors.margins: 2
                            active: vidCell.isHoverTarget
                            property url mediaUrl: model.fileUrl
                            sourceComponent: hoverVideoPreviewComponent
                        }

                        // Click target to open in Inspector
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                mediaViewRoot.cancelVideoHoverPreview("")
                                mediaViewRoot.selectAsset(false, vidCell.srcIdx, model.fileName, model.filePath, model.fileUrl)
                            }
                        }

                        // Subtle centered play indicator at rest
                        Rectangle {
                            anchors.centerIn: parent
                            width: 34
                            height: 34
                            radius: 17
                            color: "#99121318"
                            border.color: "#55ffffff"
                            border.width: 1
                            opacity: vidCell.isPlayingPreview ? 0.0 : 0.85
                            Behavior on opacity { NumberAnimation { duration: 150 } }

                            Image {
                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: 1
                                source: "qrc:/fohmedia/icons/play.svg"
                                sourceSize: Qt.size(15, 15)
                                width: 15; height: 15
                            }
                        }

                        // Top-left format & hover-preview badge
                        RowLayout {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: 7
                            spacing: 5

                            Rectangle {
                                visible: vidCell.extLabel !== ""
                                radius: 4
                                color: "#cc14151a"
                                border.color: "#44ffffff"
                                border.width: 1
                                implicitHeight: 18
                                implicitWidth: vidExtLbl.implicitWidth + 10
                                Label {
                                    id: vidExtLbl
                                    anchors.centerIn: parent
                                    text: vidCell.extLabel
                                    font.pixelSize: 9
                                    font.bold: true
                                    font.letterSpacing: 0.5
                                    color: "#d4d6e0"
                                }
                            }

                            Rectangle {
                                visible: vidCell.isPlayingPreview
                                radius: 4
                                color: "#cc14241a"
                                border.color: "#8822c55e"
                                border.width: 1
                                implicitHeight: 18
                                implicitWidth: prevLbl.implicitWidth + 10
                                Label {
                                    id: prevLbl
                                    anchors.centerIn: parent
                                    text: "PREVIEW"
                                    font.pixelSize: 8
                                    font.bold: true
                                    font.letterSpacing: 0.5
                                    color: "#86efac"
                                }
                            }
                        }

                        // Bottom-right duration badge
                        Rectangle {
                            visible: vidCell.effectiveDuration > 0
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 7
                            radius: 4
                            color: "#cc101116"
                            implicitHeight: 18
                            implicitWidth: durLbl.implicitWidth + 10
                            Label {
                                id: durLbl
                                anchors.centerIn: parent
                                text: mediaViewRoot.formatDuration(vidCell.effectiveDuration)
                                font.pixelSize: 10
                                font.family: AppContext.fixedFontFamily
                                color: "#e4e6f0"
                            }
                        }

                        // Top-right floating hover actions
                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 6
                            radius: 6
                            color: "#d916171d"
                            border.color: "#383a46"
                            border.width: 1
                            implicitHeight: 28
                            implicitWidth: vidActRow.implicitWidth + 6
                            opacity: (vidHover.hovered || vidCell.isSelected) ? 1.0 : 0.0
                            visible: opacity > 0.01
                            Behavior on opacity { NumberAnimation { duration: 120 } }

                            RowLayout {
                                id: vidActRow
                                anchors.centerIn: parent
                                spacing: 2

                                FohIconButton {
                                    iconName: "rename"
                                    iconSize: 13
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    tooltipText: "Rename"
                                    onClicked: mediaViewRoot.openRename(false, vidCell.srcIdx, model.fileName)
                                }
                                FohIconButton {
                                    iconName: "trash"
                                    iconSize: 13
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    destructive: true
                                    tooltipText: "Delete"
                                    onClicked: mediaViewRoot.openDelete(false, vidCell.srcIdx, model.fileName)
                                }
                            }
                        }

                        // Thin amber playback progress hairline during hover preview
                        Rectangle {
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            height: 2
                            width: (hoverPreviewLoader.item && hoverPreviewLoader.item.duration > 0 && vidCell.isPlayingPreview)
                                   ? parent.width * Math.min(1, hoverPreviewLoader.item.position / hoverPreviewLoader.item.duration)
                                   : 0
                            color: palette.highlight
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: "#282832"
                    }

                    // Clean Metadata Footer
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        Layout.leftMargin: 9
                        Layout.rightMargin: 9
                        spacing: 6

                        Image {
                            source: "qrc:/fohmedia/icons/video.svg"
                            sourceSize: Qt.size(13, 13)
                            width: 13; height: 13
                            opacity: 0.65
                        }

                        Label {
                            text: model.fileName
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                            color: vidCell.isSelected ? "#ffffff" : "#dcdee8"
                            font.pixelSize: 12
                            font.bold: vidCell.isSelected
                        }
                    }
                }
            }
        }
    }

    // ── MAIN PRODUCTION MEDIA WORKSPACE ──────────────────────────────────────
    Rectangle {
        anchors.fill: parent
        color: "#18181b"

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // ── TOP STUDIO HEADER BAR ────────────────────────────────────────
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: "#1e1e22"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 16
                    spacing: 12

                    // Title & total tally
                    ColumnLayout {
                        spacing: 1
                        RowLayout {
                            spacing: 8
                            Label {
                                text: "Media Library"
                                font.pixelSize: 16
                                font.bold: true
                                color: "#f0f0f5"
                            }
                            Rectangle {
                                radius: 10
                                color: "#282830"
                                border.color: "#383842"
                                border.width: 1
                                implicitHeight: 20
                                implicitWidth: libCountLbl.implicitWidth + 14
                                Label {
                                    id: libCountLbl
                                    anchors.centerIn: parent
                                    text: filteredImageModel.items.count + " Images · " + filteredVideoModel.items.count + " Videos"
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: "#b4b6c2"
                                }
                            }
                        }
                        Label {
                            text: "Click any asset to inspect, hover videos to preview, or drag & drop files to import"
                            font.pixelSize: 11
                            color: "#7e808c"
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Segmented Media Type Switcher (Images / Videos)
                    Rectangle {
                        radius: 7
                        color: "#16161a"
                        border.color: "#2d2d36"
                        border.width: 1
                        implicitHeight: 34
                        implicitWidth: 236

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 3
                            spacing: 3

                            AbstractButton {
                                id: imagesTabBtn
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                readonly property bool active: mediaViewRoot.activeTab === 0
                                onClicked: mediaViewRoot.activeTab = 0

                                background: Rectangle {
                                    radius: 5
                                    color: imagesTabBtn.active
                                           ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                           : (imagesTabBtn.hovered ? "#24242c" : "transparent")
                                    border.color: imagesTabBtn.active ? palette.highlight : "transparent"
                                    border.width: 1
                                    Behavior on color { ColorAnimation { duration: 100 } }
                                }

                                contentItem: Item {
                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 6
                                        Image {
                                            source: "qrc:/fohmedia/icons/image.svg"
                                            sourceSize: Qt.size(14, 14)
                                            width: 14; height: 14
                                            opacity: imagesTabBtn.active ? 1.0 : 0.65
                                        }
                                        Label {
                                            text: "Images (" + filteredImageModel.items.count + ")"
                                            font.pixelSize: 12
                                            font.bold: imagesTabBtn.active
                                            color: imagesTabBtn.active ? "#ffffff" : "#9a9ca8"
                                        }
                                    }
                                }
                            }

                            AbstractButton {
                                id: videosTabBtn
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                padding: 0
                                focusPolicy: Qt.NoFocus
                                readonly property bool active: mediaViewRoot.activeTab === 1
                                onClicked: mediaViewRoot.activeTab = 1

                                background: Rectangle {
                                    radius: 5
                                    color: videosTabBtn.active
                                           ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.18)
                                           : (videosTabBtn.hovered ? "#24242c" : "transparent")
                                    border.color: videosTabBtn.active ? palette.highlight : "transparent"
                                    border.width: 1
                                    Behavior on color { ColorAnimation { duration: 100 } }
                                }

                                contentItem: Item {
                                    RowLayout {
                                        anchors.centerIn: parent
                                        spacing: 6
                                        Image {
                                            source: "qrc:/fohmedia/icons/video.svg"
                                            sourceSize: Qt.size(14, 14)
                                            width: 14; height: 14
                                            opacity: videosTabBtn.active ? 1.0 : 0.65
                                        }
                                        Label {
                                            text: "Videos (" + filteredVideoModel.items.count + ")"
                                            font.pixelSize: 12
                                            font.bold: videosTabBtn.active
                                            color: videosTabBtn.active ? "#ffffff" : "#9a9ca8"
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Compact live search box
                    Rectangle {
                        Layout.preferredWidth: 196
                        implicitHeight: 32
                        radius: 6
                        color: "#16161a"
                        border.color: mediaSearchInput.activeFocus ? palette.highlight : "#2e2e38"
                        border.width: 1
                        Behavior on border.color { ColorAnimation { duration: 100 } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 9
                            anchors.rightMargin: 4
                            spacing: 6

                            Image {
                                source: "qrc:/fohmedia/icons/search.svg"
                                sourceSize: Qt.size(14, 14)
                                width: 14; height: 14
                                opacity: mediaSearchInput.activeFocus ? 0.9 : 0.5
                            }

                            TextInput {
                                id: mediaSearchInput
                                Layout.fillWidth: true
                                color: "#eceef4"
                                selectionColor: "#4DFF8C00"
                                selectedTextColor: "#ffffff"
                                font.pixelSize: 12
                                clip: true
                                verticalAlignment: TextInput.AlignVCenter
                                onTextChanged: mediaViewRoot.searchQuery = text

                                Label {
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    text: mediaViewRoot.activeTab === 0 ? "Filter images..." : "Filter videos..."
                                    color: "#626472"
                                    font.pixelSize: 12
                                    visible: mediaSearchInput.text === ""
                                }
                            }

                            FohIconButton {
                                visible: mediaSearchInput.text !== ""
                                iconName: "close"
                                iconSize: 11
                                implicitWidth: 22
                                implicitHeight: 22
                                tooltipText: "Clear filter"
                                onClicked: mediaSearchInput.text = ""
                            }
                        }
                    }

                    // Thumbnail scale slider
                    Slider {
                        id: cardSizeSlider
                        focusPolicy: Qt.NoFocus
                        Layout.preferredWidth: 88
                        from: 170
                        to: 340
                        stepSize: 10
                        value: mediaViewRoot.cardBaseWidth
                        onMoved: mediaViewRoot.cardBaseWidth = Math.round(value)

                        FohToolTip {
                            visible: parent.hovered
                            text: "Thumbnail Size"
                        }
                    }

                    // Refresh library button
                    FohIconButton {
                        iconName: "refresh"
                        iconSize: 16
                        implicitWidth: 32
                        implicitHeight: 32
                        tooltipText: "Refresh Media Library"
                        onClicked: {
                            AppContext.imageMediaModel.refresh()
                            AppContext.videoMediaModel.refresh()
                        }
                    }

                    // Context-Aware Import Media Icon Button (icon-only + clear tooltip, accented pill)
                    FohIconButton {
                        iconName: mediaViewRoot.activeTab === 0 ? "image-import" : "video-import"
                        iconSize: 19
                        implicitWidth: 36
                        implicitHeight: 32
                        checked: true
                        tooltipText: mediaViewRoot.activeTab === 0 ? "Import Images" : "Import Videos"
                        onClicked: mediaViewRoot.openImportDialog()
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#2c2c34"
                }
            }

            // ── MAIN SPLIT WORKSPACE (ASSET GRID + COLLAPSIBLE INSPECTOR) ────
            SplitView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: Qt.Horizontal

                handle: Rectangle {
                    implicitWidth: 1
                    color: SplitHandle.pressed || SplitHandle.hovered ? palette.highlight : "#2c2c34"
                }

                // ── LEFT / MAIN ASSET GRID WITH DRAG-AND-DROP ────────────────
                Item {
                    SplitView.fillWidth: true
                    clip: true

                    DropArea {
                        id: mediaDropArea
                        anchors.fill: parent
                        onEntered: function(drag) {
                            if (drag.hasUrls) drag.accept(Qt.CopyAction)
                            else drag.accepted = false
                        }
                        onDropped: function(drop) {
                            if (drop.hasUrls) {
                                mediaViewRoot.handleDroppedUrls(drop.urls)
                                drop.accept(Qt.CopyAction)
                            }
                        }
                    }

                    StackLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        currentIndex: mediaViewRoot.activeTab

                        // ── IMAGES BIN ───────────────────────────────────────
                        Item {
                            GridView {
                                id: imageGrid
                                anchors.fill: parent
                                model: filteredImageModel
                                clip: true

                                readonly property int cols: Math.max(1, Math.floor(width / (mediaViewRoot.cardBaseWidth + 14)))
                                cellWidth: Math.floor(width / cols)
                                cellHeight: Math.round((cellWidth - 14) * 9 / 16) + 48

                                ScrollBar.vertical: ScrollBar {
                                    id: imgScrollBar
                                    policy: ScrollBar.AsNeeded
                                    width: 8
                                    contentItem: Rectangle {
                                        implicitWidth: 6
                                        radius: 3
                                        color: imgScrollBar.pressed ? palette.highlight : "#4c4c58"
                                        opacity: imgScrollBar.active ? 0.85 : 0.35
                                    }
                                }
                            }

                            // Empty Images state
                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 10
                                visible: visibleImagesGroup.count === 0

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 56; height: 56; radius: 14
                                    color: "#202026"
                                    border.color: "#2e2e38"
                                    border.width: 1
                                    Image {
                                        anchors.centerIn: parent
                                        source: mediaViewRoot.searchQuery !== "" ? "qrc:/fohmedia/icons/search.svg" : "qrc:/fohmedia/icons/image-import.svg"
                                        sourceSize: Qt.size(26, 26)
                                        width: 26; height: 26
                                        opacity: 0.55
                                    }
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: mediaViewRoot.searchQuery !== ""
                                          ? ("No images matching \"" + mediaViewRoot.searchQuery + "\"")
                                          : "No images in Media Library"
                                    font.pixelSize: 14
                                    font.bold: true
                                    color: "#c8cad6"
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: mediaViewRoot.searchQuery !== ""
                                          ? "Try a different search term or clear the filter."
                                          : "Drag and drop PNG, JPG, or WEBP files here to import them."
                                    font.pixelSize: 12
                                    color: "#7c7e8c"
                                }

                                AbstractButton {
                                    id: emptyImgActionBtn
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 4
                                    focusPolicy: Qt.NoFocus
                                    padding: 0
                                    implicitHeight: 34
                                    implicitWidth: emptyImgBtnRow.implicitWidth + 24
                                    readonly property bool isPrimary: mediaViewRoot.searchQuery === ""
                                    onClicked: {
                                        if (mediaViewRoot.searchQuery !== "") mediaSearchInput.text = ""
                                        else mediaViewRoot.openImportDialog()
                                    }

                                    background: Rectangle {
                                        radius: 6
                                        color: emptyImgActionBtn.isPrimary
                                               ? (emptyImgActionBtn.down
                                                  ? Qt.darker(palette.highlight, 1.15)
                                                  : (emptyImgActionBtn.hovered ? Qt.lighter(palette.highlight, 1.08) : palette.highlight))
                                               : (emptyImgActionBtn.down
                                                  ? "#30303b"
                                                  : (emptyImgActionBtn.hovered ? "#2a2a34" : "#23232c"))
                                        border.width: emptyImgActionBtn.isPrimary ? 0 : 1
                                        border.color: emptyImgActionBtn.hovered ? "#494959" : "#353543"
                                        Behavior on color { ColorAnimation { duration: 100 } }
                                    }

                                    contentItem: Item {
                                        RowLayout {
                                            id: emptyImgBtnRow
                                            anchors.centerIn: parent
                                            spacing: 7

                                            Image {
                                                source: emptyImgActionBtn.isPrimary
                                                        ? "qrc:/fohmedia/icons/image-import.svg"
                                                        : "qrc:/fohmedia/icons/close.svg"
                                                sourceSize: Qt.size(15, 15)
                                                width: 15
                                                height: 15
                                                smooth: true
                                            }
                                            Label {
                                                text: emptyImgActionBtn.isPrimary ? "Import Images" : "Clear Filter"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#ffffff"
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ── VIDEOS BIN ───────────────────────────────────────
                        Item {
                            GridView {
                                id: videoGrid
                                anchors.fill: parent
                                model: mediaViewRoot.activeTab === 1 ? filteredVideoModel : null
                                clip: true

                                readonly property int cols: Math.max(1, Math.floor(width / (Math.max(220, mediaViewRoot.cardBaseWidth) + 14)))
                                cellWidth: Math.floor(width / cols)
                                cellHeight: Math.round((cellWidth - 14) * 9 / 16) + 48

                                ScrollBar.vertical: ScrollBar {
                                    id: vidScrollBar
                                    policy: ScrollBar.AsNeeded
                                    width: 8
                                    contentItem: Rectangle {
                                        implicitWidth: 6
                                        radius: 3
                                        color: vidScrollBar.pressed ? palette.highlight : "#4c4c58"
                                        opacity: vidScrollBar.active ? 0.85 : 0.35
                                    }
                                }
                            }

                            // Empty Videos state
                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 10
                                visible: visibleVideosGroup.count === 0

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 56; height: 56; radius: 14
                                    color: "#202026"
                                    border.color: "#2e2e38"
                                    border.width: 1
                                    Image {
                                        anchors.centerIn: parent
                                        source: mediaViewRoot.searchQuery !== "" ? "qrc:/fohmedia/icons/search.svg" : "qrc:/fohmedia/icons/video-import.svg"
                                        sourceSize: Qt.size(26, 26)
                                        width: 26; height: 26
                                        opacity: 0.55
                                    }
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: mediaViewRoot.searchQuery !== ""
                                          ? ("No videos matching \"" + mediaViewRoot.searchQuery + "\"")
                                          : "No videos in Media Library"
                                    font.pixelSize: 14
                                    font.bold: true
                                    color: "#c8cad6"
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: mediaViewRoot.searchQuery !== ""
                                          ? "Try a different search term or clear the filter."
                                          : "Drag and drop MP4, MOV, or WEBM motion loops here to import."
                                    font.pixelSize: 12
                                    color: "#7c7e8c"
                                }

                                AbstractButton {
                                    id: emptyVidActionBtn
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 4
                                    focusPolicy: Qt.NoFocus
                                    padding: 0
                                    implicitHeight: 34
                                    implicitWidth: emptyVidBtnRow.implicitWidth + 24
                                    readonly property bool isPrimary: mediaViewRoot.searchQuery === ""
                                    onClicked: {
                                        if (mediaViewRoot.searchQuery !== "") mediaSearchInput.text = ""
                                        else mediaViewRoot.openImportDialog()
                                    }

                                    background: Rectangle {
                                        radius: 6
                                        color: emptyVidActionBtn.isPrimary
                                               ? (emptyVidActionBtn.down
                                                  ? Qt.darker(palette.highlight, 1.15)
                                                  : (emptyVidActionBtn.hovered ? Qt.lighter(palette.highlight, 1.08) : palette.highlight))
                                               : (emptyVidActionBtn.down
                                                  ? "#30303b"
                                                  : (emptyVidActionBtn.hovered ? "#2a2a34" : "#23232c"))
                                        border.width: emptyVidActionBtn.isPrimary ? 0 : 1
                                        border.color: emptyVidActionBtn.hovered ? "#494959" : "#353543"
                                        Behavior on color { ColorAnimation { duration: 100 } }
                                    }

                                    contentItem: Item {
                                        RowLayout {
                                            id: emptyVidBtnRow
                                            anchors.centerIn: parent
                                            spacing: 7

                                            Image {
                                                source: emptyVidActionBtn.isPrimary
                                                        ? "qrc:/fohmedia/icons/video-import.svg"
                                                        : "qrc:/fohmedia/icons/close.svg"
                                                sourceSize: Qt.size(15, 15)
                                                width: 15
                                                height: 15
                                                smooth: true
                                            }
                                            Label {
                                                text: emptyVidActionBtn.isPrimary ? "Import Videos" : "Clear Filter"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: "#ffffff"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Drag-and-Drop Overlay
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 12
                        radius: 10
                        visible: mediaDropArea.containsDrag
                        color: "#dd181a20"
                        border.color: palette.highlight
                        border.width: 2
                        z: 100

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 10

                            Image {
                                Layout.alignment: Qt.AlignHCenter
                                source: mediaViewRoot.activeTab === 0 ? "qrc:/fohmedia/icons/image-import.svg" : "qrc:/fohmedia/icons/video-import.svg"
                                sourceSize: Qt.size(38, 38)
                                width: 38; height: 38
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "Drop Images or Videos to Import"
                                font.pixelSize: 15
                                font.bold: true
                                color: "#ffffff"
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "Files are automatically sorted into Images or Videos"
                                font.pixelSize: 12
                                color: "#a4a6b4"
                            }
                        }
                    }
                }

                // ── RIGHT COLLAPSIBLE ASSET INSPECTOR & PREVIEW STAGE ────────
                Rectangle {
                    visible: mediaViewRoot.inspectorOpen
                    SplitView.preferredWidth: 360
                    SplitView.minimumWidth: 290
                    SplitView.maximumWidth: 480
                    color: "#1e1e22"

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Inspector Header
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 8
                                spacing: 8

                                Label {
                                    text: "ASSET INSPECTOR"
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: "#8a8c98"
                                }

                                Rectangle {
                                    radius: 4
                                    color: mediaViewRoot.selectedIsImage
                                           ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.16)
                                           : Qt.rgba(0.13, 0.77, 0.37, 0.16)
                                    border.color: mediaViewRoot.selectedIsImage
                                                  ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, 0.5)
                                                  : Qt.rgba(0.13, 0.77, 0.37, 0.5)
                                    border.width: 1
                                    implicitHeight: 18
                                    implicitWidth: inspTypeLbl.implicitWidth + 10
                                    Label {
                                        id: inspTypeLbl
                                        anchors.centerIn: parent
                                        text: mediaViewRoot.selectedIsImage ? "IMAGE" : "VIDEO"
                                        font.pixelSize: 9
                                        font.bold: true
                                        font.letterSpacing: 0.5
                                        color: mediaViewRoot.selectedIsImage ? palette.highlight : "#86efac"
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                FohIconButton {
                                    iconName: "close"
                                    iconSize: 13
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    tooltipText: "Close Inspector"
                                    onClicked: mediaViewRoot.clearSelection()
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: "#2c2c34"
                            }
                        }

                        ScrollView {
                            id: inspScroll
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                            Item {
                                width: inspScroll.availableWidth
                                implicitHeight: inspCol.implicitHeight + 28

                                ColumnLayout {
                                    id: inspCol
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 14
                                    spacing: 14

                                // 16:9 Broadcast Preview Monitor
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.round(width * 9 / 16)
                                    radius: 7
                                    color: "#111216"
                                    border.color: "#32343e"
                                    border.width: 1
                                    clip: true

                                    // Checkerboard for images with alpha
                                    Image {
                                        anchors.fill: parent
                                        visible: mediaViewRoot.selectedIsImage
                                        source: mediaViewRoot.checkerboardSvg
                                        fillMode: Image.Tile
                                        opacity: 0.6
                                    }

                                    // Bounded-resolution Image Preview (served via MediaImageProvider LRU cache)
                                    Image {
                                        id: inspectorImage
                                        anchors.fill: parent
                                        anchors.margins: 4
                                        visible: mediaViewRoot.selectedIsImage
                                        source: (mediaViewRoot.inspectorOpen && mediaViewRoot.selectedIsImage && mediaViewRoot.selectedFilePath !== "")
                                                ? AppContext.getImageProviderUrl(mediaViewRoot.selectedFilePath)
                                                : ""
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize: Qt.size(960, 540)
                                        asynchronous: true
                                    }

                                    // Interactive Video Preview (lazy-loaded only while inspecting a video)
                                    Loader {
                                        id: inspectorVideoLoader
                                        anchors.fill: parent
                                        anchors.margins: 2
                                        active: mediaViewRoot.inspectorOpen && !mediaViewRoot.selectedIsImage && mediaViewRoot.visible && mediaViewRoot.selectedFileUrl.toString() !== ""
                                        sourceComponent: inspectorVideoComponent
                                    }
                                }

                                // Video Transport Bar (Play/Pause + Scrubbing + Timecode)
                                Rectangle {
                                    Layout.fillWidth: true
                                    visible: !mediaViewRoot.selectedIsImage
                                    implicitHeight: 38
                                    radius: 6
                                    color: "#16161b"
                                    border.color: "#2c2c35"
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 10
                                        spacing: 6

                                        FohIconButton {
                                            readonly property bool playing: Boolean(inspectorVideoLoader.item && inspectorVideoLoader.item.playing)
                                            iconName: playing ? "pause" : "play"
                                            iconSize: 15
                                            implicitWidth: 28
                                            implicitHeight: 28
                                            tooltipText: playing ? "Pause Preview" : "Play Preview"
                                            onClicked: {
                                                if (!inspectorVideoLoader.item) return
                                                if (playing) inspectorVideoLoader.item.pause()
                                                else inspectorVideoLoader.item.play()
                                            }
                                        }

                                        Slider {
                                            id: scrubSlider
                                            Layout.fillWidth: true
                                            focusPolicy: Qt.NoFocus
                                            from: 0
                                            to: Math.max(1, inspectorVideoLoader.item ? inspectorVideoLoader.item.duration : 1)
                                            onMoved: {
                                                if (inspectorVideoLoader.item) inspectorVideoLoader.item.seek(value)
                                            }
                                        }
                                        Binding {
                                            target: scrubSlider
                                            property: "value"
                                            value: inspectorVideoLoader.item ? inspectorVideoLoader.item.position : 0
                                            when: !scrubSlider.pressed
                                        }

                                        Label {
                                            text: mediaViewRoot.formatDuration(inspectorVideoLoader.item ? inspectorVideoLoader.item.position : 0)
                                                  + " / "
                                                  + mediaViewRoot.formatDuration(inspectorVideoLoader.item ? inspectorVideoLoader.item.duration : 0)
                                            font.pixelSize: 10
                                            font.family: AppContext.fixedFontFamily
                                            color: "#9a9ca8"
                                        }
                                    }
                                }

                                // Asset Metadata Card
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: metaCol.implicitHeight + 22
                                    radius: 7
                                    color: "#222228"
                                    border.color: "#30303a"
                                    border.width: 1

                                    ColumnLayout {
                                        id: metaCol
                                        anchors.fill: parent
                                        anchors.margins: 11
                                        spacing: 8

                                        Label {
                                            text: mediaViewRoot.selectedFileName
                                            font.pixelSize: 13
                                            font.bold: true
                                            color: "#f0f2f8"
                                            wrapMode: Text.WrapAnywhere
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            height: 1
                                            color: "#2e2e38"
                                        }

                                        GridLayout {
                                            columns: 2
                                            rowSpacing: 6
                                            columnSpacing: 12
                                            Layout.fillWidth: true

                                            Label { text: "Format"; font.pixelSize: 11; color: "#808290" }
                                            Label {
                                                text: mediaViewRoot.fileExtension(mediaViewRoot.selectedFileName) || "—"
                                                font.pixelSize: 11
                                                font.bold: true
                                                color: "#dcdee8"
                                            }

                                            Label { text: "Resolution"; font.pixelSize: 11; color: "#808290" }
                                            Label {
                                                readonly property int resW: mediaViewRoot.selectedIsImage
                                                                            ? mediaViewRoot.selectedImageDims.width
                                                                            : (inspectorVideoLoader.item ? Math.round(inspectorVideoLoader.item.videoWidth) : 0)
                                                readonly property int resH: mediaViewRoot.selectedIsImage
                                                                            ? mediaViewRoot.selectedImageDims.height
                                                                            : (inspectorVideoLoader.item ? Math.round(inspectorVideoLoader.item.videoHeight) : 0)
                                                text: (resW > 0 && resH > 0)
                                                      ? (resW + " × " + resH + "  (" + mediaViewRoot.formatAspectRatio(resW, resH) + ")")
                                                      : "—"
                                                font.pixelSize: 11
                                                font.family: AppContext.fixedFontFamily
                                                color: "#dcdee8"
                                            }

                                            Label {
                                                visible: !mediaViewRoot.selectedIsImage
                                                text: "Duration"
                                                font.pixelSize: 11
                                                color: "#808290"
                                            }
                                            Label {
                                                visible: !mediaViewRoot.selectedIsImage
                                                text: (inspectorVideoLoader.item && inspectorVideoLoader.item.duration > 0)
                                                      ? mediaViewRoot.formatDuration(inspectorVideoLoader.item.duration)
                                                      : "—"
                                                font.pixelSize: 11
                                                font.family: AppContext.fixedFontFamily
                                                color: "#dcdee8"
                                            }

                                            Label { text: "Location"; font.pixelSize: 11; color: "#808290" }
                                            Label {
                                                text: mediaViewRoot.selectedFilePath
                                                font.pixelSize: 10
                                                font.family: AppContext.fixedFontFamily
                                                color: "#8c8e9c"
                                                elide: Text.ElideLeft
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }

                                // Quick Actions Row
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    AbstractButton {
                                        id: inspRenameBtn
                                        Layout.fillWidth: true
                                        implicitHeight: 34
                                        padding: 0
                                        focusPolicy: Qt.NoFocus
                                        onClicked: mediaViewRoot.openRename(mediaViewRoot.selectedIsImage, mediaViewRoot.selectedSourceIndex, mediaViewRoot.selectedFileName)

                                        background: Rectangle {
                                            radius: 6
                                            color: inspRenameBtn.down ? "#363642" : (inspRenameBtn.hovered ? "#2c2c36" : "#24242c")
                                            border.color: "#383846"
                                            border.width: 1
                                        }
                                        contentItem: Item {
                                            RowLayout {
                                                anchors.centerIn: parent
                                                spacing: 7
                                                Image {
                                                    source: "qrc:/fohmedia/icons/rename.svg"
                                                    sourceSize: Qt.size(15, 15)
                                                    width: 15; height: 15
                                                }
                                                Label {
                                                    text: "Rename"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: "#e6e8f0"
                                                }
                                            }
                                        }
                                    }

                                    AbstractButton {
                                        id: inspDeleteBtn
                                        Layout.fillWidth: true
                                        implicitHeight: 34
                                        padding: 0
                                        focusPolicy: Qt.NoFocus
                                        onClicked: mediaViewRoot.openDelete(mediaViewRoot.selectedIsImage, mediaViewRoot.selectedSourceIndex, mediaViewRoot.selectedFileName)

                                        background: Rectangle {
                                            radius: 6
                                            color: inspDeleteBtn.down
                                                   ? Qt.rgba(0.97, 0.44, 0.44, 0.28)
                                                   : (inspDeleteBtn.hovered ? Qt.rgba(0.97, 0.44, 0.44, 0.18) : Qt.rgba(0.97, 0.44, 0.44, 0.10))
                                            border.color: Qt.rgba(0.97, 0.44, 0.44, 0.45)
                                            border.width: 1
                                        }
                                        contentItem: Item {
                                            RowLayout {
                                                anchors.centerIn: parent
                                                spacing: 7
                                                Image {
                                                    source: "qrc:/fohmedia/icons/trash.svg"
                                                    sourceSize: Qt.size(15, 15)
                                                    width: 15; height: 15
                                                }
                                                Label {
                                                    text: "Delete"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: "#fca5a5"
                                                }
                                            }
                                        }
                                    }
                                }

                                    Item { Layout.preferredHeight: 4 }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── LAZY VIDEO PREVIEW COMPONENTS (at most 1 hover + 1 inspector decoder) ──
    Component {
        id: hoverVideoPreviewComponent
        Item {
            id: hoverPreviewRoot
            anchors.fill: parent
            readonly property bool playing: hoverPlayer.playbackState === MediaPlayer.PlayingState
            readonly property real duration: hoverPlayer.duration
            readonly property real position: hoverPlayer.position

            VideoOutput {
                id: hoverVideoOut
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }

            MediaPlayer {
                id: hoverPlayer
                source: hoverPreviewRoot.parent ? hoverPreviewRoot.parent.mediaUrl : ""
                audioOutput: null
                loops: MediaPlayer.Infinite
                videoOutput: hoverVideoOut
                onSourceChanged: {
                    if (source.toString() !== "") hoverPlayer.play()
                    else hoverPlayer.stop()
                }
                Component.onCompleted: {
                    if (source.toString() !== "") hoverPlayer.play()
                }
                Component.onDestruction: {
                    hoverPlayer.stop()
                    hoverPlayer.source = ""
                }
            }
        }
    }

    Component {
        id: inspectorVideoComponent
        Item {
            anchors.fill: parent
            readonly property bool playing: inspPlayer.playbackState === MediaPlayer.PlayingState
            readonly property real duration: inspPlayer.duration
            readonly property real position: inspPlayer.position
            readonly property real videoWidth: inspVideoOut.sourceRect.width
            readonly property real videoHeight: inspVideoOut.sourceRect.height

            function play() { inspPlayer.play() }
            function pause() { inspPlayer.pause() }
            function stop() { inspPlayer.stop() }
            function seek(pos) { inspPlayer.position = pos }

            VideoOutput {
                id: inspVideoOut
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }

            MediaPlayer {
                id: inspPlayer
                source: mediaViewRoot.selectedFileUrl
                audioOutput: null
                loops: MediaPlayer.Infinite
                videoOutput: inspVideoOut
                onSourceChanged: {
                    if (mediaViewRoot.inspectorOpen && !mediaViewRoot.selectedIsImage && mediaViewRoot.visible && source.toString() !== "") {
                        inspPlayer.play()
                    } else {
                        inspPlayer.stop()
                    }
                }
                Component.onCompleted: {
                    if (mediaViewRoot.inspectorOpen && !mediaViewRoot.selectedIsImage && mediaViewRoot.visible && source.toString() !== "") {
                        inspPlayer.play()
                    }
                }
                Component.onDestruction: {
                    inspPlayer.stop()
                    inspPlayer.source = ""
                }
            }
        }
    }

    // ── DIALOGS ──────────────────────────────────────────────────────────────
    FileDialog {
        id: importDialog
        fileMode: FileDialog.OpenFiles
        onAccepted: {
            if (mediaViewRoot.activeTab === 0) {
                AppContext.imageMediaModel.importFiles(selectedFiles)
            } else {
                AppContext.videoMediaModel.importFiles(selectedFiles)
            }
        }
    }

    FohDialog {
        id: renameDialog
        title: "Rename Media"
        subtitle: "File extension is preserved automatically if omitted"
        iconName: "rename"
        acceptText: "Rename"
        rejectText: "Cancel"
        acceptEnabled: renameField.text.trim() !== ""
        width: 420

        property bool isImage: true
        property int fileIndex: -1
        property string currentName: ""

        contentItem: ColumnLayout {
            spacing: 8

            Label {
                text: "NEW FILE NAME"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: "#8e909e"
            }

            FohTextField {
                id: renameField
                Layout.fillWidth: true
                text: renameDialog.currentName
                onAccepted: if (renameDialog.acceptEnabled) renameDialog.accept()
            }
        }

        onOpened: {
            renameField.text = currentName
            Qt.callLater(function() {
                renameField.forceActiveFocus()
                let dot = currentName.lastIndexOf(".")
                if (dot > 0) {
                    renameField.select(0, dot)
                } else {
                    renameField.selectAll()
                }
            })
        }

        onAccepted: {
            let trimmed = renameField.text.trim()
            if (trimmed !== "" && trimmed !== currentName) {
                let wasSelected = (mediaViewRoot.inspectorOpen && mediaViewRoot.selectedIsImage === isImage && mediaViewRoot.selectedSourceIndex === fileIndex)
                if (isImage) {
                    AppContext.imageMediaModel.renameFile(fileIndex, trimmed)
                } else {
                    AppContext.videoMediaModel.renameFile(fileIndex, trimmed)
                }
                if (wasSelected) {
                    mediaViewRoot.clearSelection()
                }
            }
        }
    }

    FohDialog {
        id: deleteDialog
        title: "Delete Media"
        subtitle: "This action cannot be undone"
        iconName: "trash"
        destructive: true
        acceptText: "Delete Permanently"
        rejectText: "Cancel"
        width: 430

        property bool isImage: true
        property int fileIndex: -1
        property string fileName: ""

        contentItem: ColumnLayout {
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: "Are you sure you want to permanently delete this asset from the Media Library?"
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: "#d8dae4"
                lineHeight: 1.4
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: delMediaNameLbl.implicitHeight + 16
                radius: 6
                color: "#15151a"
                border.width: 1
                border.color: Qt.rgba(0.97, 0.44, 0.44, 0.28)

                Label {
                    id: delMediaNameLbl
                    anchors.fill: parent
                    anchors.margins: 8
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: deleteDialog.fileName
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    font.bold: true
                    color: "#f2f3f8"
                    elide: Text.ElideRight
                }
            }
        }

        onAccepted: {
            let wasSelected = (mediaViewRoot.inspectorOpen && mediaViewRoot.selectedIsImage === isImage && mediaViewRoot.selectedSourceIndex === fileIndex)
            if (wasSelected) {
                mediaViewRoot.clearSelection()
            }
            if (isImage) {
                AppContext.imageMediaModel.deleteFile(fileIndex)
            } else {
                AppContext.videoMediaModel.deleteFile(fileIndex)
            }
        }
    }
}

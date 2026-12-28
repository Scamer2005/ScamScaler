import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import ScamScaler.Live 1.0

Window {
    id: root
    width: 1280
    height: 760
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    color: "#06080B"
    title: "ScamScaler"
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinimizeButtonHint | Qt.WindowMaximizeButtonHint

    readonly property bool isDe: backend.language === "de"
    readonly property bool isMaximized: root.visibility === Window.Maximized
    readonly property bool isFullscreen: backend.fullscreenMode

    // Theme palette (clean dark graphite + emerald accent)
    readonly property color bgBase: "#06080B"
    readonly property color bgSurface: "#0D1117"
    readonly property color bgCard: "#141A22"
    readonly property color bgCardHover: "#1A222D"
    readonly property color bgInput: "#0A0E13"
    readonly property color borderSubtle: "#222A35"
    readonly property color borderActive: "#334155"
    readonly property color accent: "#10B981"
    readonly property color accentHover: "#34D399"
    readonly property color accentDim: "#1A10B981"
    readonly property color warnAmber: "#F59E0B"
    readonly property color warnBg: "#1FF59E0B"
    readonly property color warnBorder: "#66F59E0B"
    readonly property color dangerRed: "#EF4444"
    readonly property color textPrimary: "#F1F5F9"
    readonly property color textSecondary: "#94A3B8"
    readonly property color textMuted: "#64748B"

    property int activeTab: 0
    property int prevX: 100
    property int prevY: 80
    property int prevW: 1280
    property int prevH: 760
    property bool prevMaximized: false
    property bool restoreGeometryPending: false

    property string toastText: ""
    property string toastKind: "info"
    property bool toastVisible: false

    function tr(en, de) {
        return root.isDe ? de : en
    }

    function toggleMaximize() {
        if (root.isFullscreen) {
            setFullscreen(false)
            return
        }
        if (root.isMaximized) {
            root.showNormal()
        } else {
            root.showMaximized()
        }
    }

    function setFullscreen(enable) {
        if (enable === backend.fullscreenMode)
            return
        if (enable) {
            root.prevMaximized = root.isMaximized
            if (!root.prevMaximized) {
                root.prevX = root.x
                root.prevY = root.y
                root.prevW = root.width
                root.prevH = root.height
            }
            backend.fullscreenMode = true
            root.showFullScreen()
        } else {
            backend.fullscreenMode = false
            if (root.prevMaximized) {
                root.showMaximized()
            } else {
                root.showNormal()
                root.x = root.prevX
                root.y = root.prevY
                root.width = Math.max(root.minimumWidth, root.prevW)
                root.height = Math.max(root.minimumHeight, root.prevH)
                root.restoreGeometryPending = true
                restoreTimer.restart()
            }
        }
    }

    Timer {
        id: restoreTimer
        interval: 40
        repeat: false
        onTriggered: {
            if (!root.isFullscreen && !root.prevMaximized && root.restoreGeometryPending) {
                root.restoreGeometryPending = false
                root.x = root.prevX
                root.y = root.prevY
                root.width = Math.max(root.minimumWidth, root.prevW)
                root.height = Math.max(root.minimumHeight, root.prevH)
            }
        }
    }

    Connections {
        target: backend
        function onToastRequested(message, kind) {
            root.toastText = message
            root.toastKind = kind
            root.toastVisible = true
            toastTimer.restart()
        }
    }

    Timer {
        id: toastTimer
        interval: 2200
        repeat: false
        onTriggered: root.toastVisible = false
    }

    // Keyboard shortcuts
    Shortcut {
        sequence: "F11"
        onActivated: root.setFullscreen(!root.isFullscreen)
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.isFullscreen
        onActivated: root.setFullscreen(false)
    }

    // ------------------------------------------------------------------
    // Reusable clean controls (zero jargon, smooth transitions)
    // ------------------------------------------------------------------
    component SectionCard: Rectangle {
        default property alias content: innerCol.data
        property string heading: ""
        width: parent ? parent.width : 300
        radius: 12
        color: root.bgCard
        border.width: 1
        border.color: root.borderSubtle
        implicitHeight: innerCol.implicitHeight + 24

        Behavior on implicitHeight {
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }

        Column {
            id: innerCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 13
            anchors.rightMargin: 13
            anchors.topMargin: 12
            spacing: 10

            Text {
                visible: heading !== ""
                text: heading
                color: root.textMuted
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                width: parent.width
            }
        }
    }

    component SmoothToggle: Item {
        id: tog
        property bool checked: false
        property string label: ""
        property string subtitle: ""
        signal toggled(bool value)

        width: parent ? parent.width : 280
        implicitHeight: Math.max(30, textCol.implicitHeight)

        Column {
            id: textCol
            anchors.left: parent.left
            anchors.right: pill.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                text: tog.label
                color: root.textPrimary
                font.pixelSize: 13
                font.weight: Font.Medium
                elide: Text.ElideRight
                width: parent.width
            }
            Text {
                visible: tog.subtitle !== ""
                text: tog.subtitle
                color: root.textMuted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                width: parent.width
            }
        }

        Rectangle {
            id: pill
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 22
            radius: 11
            color: tog.checked ? root.accent : "#26303D"
            border.width: 1
            border.color: tog.checked ? root.accent : "#334155"

            Behavior on color { ColorAnimation { duration: 160 } }
            Behavior on border.color { ColorAnimation { duration: 160 } }

            Rectangle {
                width: 16
                height: 16
                radius: 8
                y: 2
                x: tog.checked ? 21 : 2
                color: "#FFFFFF"
                Behavior on x { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: tog.toggled(!tog.checked)
        }
    }

    component SegmentedBar: Rectangle {
        id: seg
        property var items: []        // [{ id: "...", label: "..." }]
        property string currentId: ""
        signal selected(string id)

        width: parent ? parent.width : 280
        height: 34
        radius: 9
        color: root.bgInput
        border.width: 1
        border.color: root.borderSubtle

        readonly property int activeIndex: {
            for (var i = 0; i < items.length; ++i) {
                if (items[i].id === currentId) return i
            }
            return 0
        }
        readonly property real cellWidth: items.length > 0 ? (width - 6) / items.length : 0

        Rectangle {
            visible: seg.items.length > 0
            x: 3 + seg.activeIndex * seg.cellWidth
            y: 3
            width: seg.cellWidth
            height: seg.height - 6
            radius: 7
            color: "#1F2937"
            border.width: 1
            border.color: "#334155"

            Behavior on x { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
        }

        Row {
            anchors.fill: parent
            anchors.margins: 3

            Repeater {
                model: seg.items
                Item {
                    width: seg.cellWidth
                    height: seg.height - 6

                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        color: modelData.id === seg.currentId ? root.textPrimary : root.textSecondary
                        font.pixelSize: 12
                        font.weight: modelData.id === seg.currentId ? Font.DemiBold : Font.Medium
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: seg.selected(modelData.id)
                    }
                }
            }
        }
    }

    component ValueSlider: Item {
        id: vs
        property string label: ""
        property real value: 0
        property real from: 0
        property real to: 1
        property real stepSize: 0.01
        property real resetValue: 0
        property string valueText: ""
        property double lastPressMs: 0
        property real lastPressPos: -1
        property bool doubleClickLock: false
        signal moved(real newValue)

        function resetToDefault() {
            vs.moved(vs.resetValue)
            sl.value = Qt.binding(function() { return vs.value })
        }

        width: parent ? parent.width : 280
        implicitHeight: 42

        Row {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top

            Text {
                text: vs.label
                color: root.textSecondary
                font.pixelSize: 12
                font.weight: Font.Medium
                width: parent.width - valLabel.implicitWidth - 8
                elide: Text.ElideRight
            }
            Text {
                id: valLabel
                text: vs.valueText
                color: root.textPrimary
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.family: "Consolas"
            }
        }

        Slider {
            id: sl
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 0
            height: 20
            from: vs.from
            to: vs.to
            stepSize: vs.stepSize
            value: vs.value
            hoverEnabled: true

            onPressedChanged: {
                if (sl.pressed) {
                    var now = Date.now()
                    if (vs.lastPressMs > 0
                            && (now - vs.lastPressMs) <= 420
                            && Math.abs(sl.visualPosition - vs.lastPressPos) <= 0.14) {
                        vs.doubleClickLock = true
                        vs.lastPressMs = 0
                        vs.lastPressPos = -1
                        vs.resetToDefault()
                        Qt.callLater(vs.resetToDefault)
                    } else {
                        vs.doubleClickLock = false
                        vs.lastPressMs = now
                        vs.lastPressPos = sl.visualPosition
                    }
                } else {
                    if (vs.doubleClickLock) {
                        vs.doubleClickLock = false
                        Qt.callLater(vs.resetToDefault)
                    }
                }
            }

            onMoved: {
                if (vs.doubleClickLock)
                    return
                vs.moved(sl.value)
            }

            background: Rectangle {
                x: sl.leftPadding
                y: sl.topPadding + sl.availableHeight / 2 - height / 2
                width: sl.availableWidth
                height: 4
                radius: 2
                color: "#222B38"

                Rectangle {
                    width: sl.visualPosition * parent.width
                    height: parent.height
                    radius: 2
                    color: root.accent
                }
            }

            handle: Rectangle {
                x: sl.leftPadding + sl.visualPosition * (sl.availableWidth - width)
                y: sl.topPadding + sl.availableHeight / 2 - height / 2
                width: 14
                height: 14
                radius: 7
                color: sl.pressed ? root.accentHover : "#F8FAFC"
                border.width: 2
                border.color: root.accent
                scale: sl.pressed ? 1.15 : (sl.hovered ? 1.07 : 1.0)
                Behavior on scale { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
            }
        }

        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 20
            acceptedButtons: Qt.LeftButton
            cursorShape: Qt.PointingHandCursor
            onDoubleClicked: vs.resetToDefault()
        }
    }

    component ActionButton: Rectangle {
        id: btn
        property string label: ""
        property bool primary: false
        property bool danger: false
        signal clicked()

        height: 36
        radius: 9
        color: {
            if (primary) return btnMa.containsMouse ? root.accentHover : root.accent
            if (danger) return btnMa.containsMouse ? "#38141A" : "#251115"
            return btnMa.containsMouse ? root.bgCardHover : root.bgInput
        }
        border.width: primary ? 0 : 1
        border.color: danger ? "#66EF4444" : (btnMa.containsMouse ? root.borderActive : root.borderSubtle)
        scale: btnMa.pressed ? 0.98 : 1.0

        Behavior on color { ColorAnimation { duration: 140 } }
        Behavior on border.color { ColorAnimation { duration: 140 } }
        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

        Text {
            anchors.centerIn: parent
            text: btn.label
            color: primary ? "#04110B" : (danger ? "#FCA5A5" : root.textPrimary)
            font.pixelSize: 13
            font.weight: primary ? Font.Bold : Font.DemiBold
        }

        MouseArea {
            id: btnMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    component DarkField: Rectangle {
        id: df
        property alias text: tf.text
        property string placeholder: ""
        property int maxLength: 128
        property bool digitsOnly: false
        signal edited(string newText)

        width: parent ? parent.width : 280
        height: 34
        radius: 8
        color: root.bgInput
        border.width: 1
        border.color: tf.activeFocus ? root.accent : root.borderSubtle
        Behavior on border.color { ColorAnimation { duration: 130 } }

        TextInput {
            id: tf
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            color: root.textPrimary
            selectionColor: root.accentDim
            selectedTextColor: root.textPrimary
            font.pixelSize: 12
            maximumLength: df.maxLength
            clip: true
            inputMethodHints: df.digitsOnly ? Qt.ImhDigitsOnly : Qt.ImhNone
            onTextEdited: df.edited(tf.text)

            Text {
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
                text: df.placeholder
                color: root.textMuted
                font.pixelSize: 12
                visible: tf.text.length === 0 && !tf.activeFocus
                elide: Text.ElideRight
            }
        }
    }

    // ------------------------------------------------------------------
    // Outer frame border (hidden when maximized or fullscreen)
    // ------------------------------------------------------------------
    Rectangle {
        id: frame
        anchors.fill: parent
        color: root.bgBase
        border.width: (root.isMaximized || root.isFullscreen) ? 0 : 1
        border.color: root.borderSubtle
        clip: true

        // --------------------------------------------------------------
        // Integrated custom frameless title bar (collapses in fullscreen)
        // --------------------------------------------------------------
        Rectangle {
            id: titleBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: root.isFullscreen ? 0 : 38
            opacity: root.isFullscreen ? 0.0 : 1.0
            color: root.bgSurface
            clip: true
            z: 20

            Behavior on height { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 160 } }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: root.borderSubtle
            }

            // Drag & double-click maximize region (Qt 6 DragHandler avoids swallowing double-tap)
            Item {
                anchors.left: parent.left
                anchors.right: windowBtns.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom

                DragHandler {
                    target: null
                    onActiveChanged: {
                        if (active && !root.isFullscreen)
                            root.startSystemMove()
                    }
                }
                TapHandler {
                    onDoubleTapped: root.toggleMaximize()
                }
            }

            // Brand logo + title + active source chip
            Row {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 9

                Rectangle {
                    width: 22
                    height: 22
                    radius: 6
                    color: "#0A0F16"
                    clip: true
                    anchors.verticalCenter: parent.verticalCenter

                    Image {
                        anchors.fill: parent
                        source: "qrc:/qt/qml/ScamScaler/resources/scamscaler.png"
                        fillMode: Image.PreserveAspectCrop
                        smooth: true
                        mipmap: true
                    }
                }

                Text {
                    text: "ScamScaler"
                    color: root.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }

                Rectangle {
                    height: 20
                    radius: 6
                    width: sourceChipText.implicitWidth + 14
                    color: root.bgCard
                    border.width: 1
                    border.color: root.borderSubtle
                    anchors.verticalCenter: parent.verticalCenter

                    Text {
                        id: sourceChipText
                        anchors.centerIn: parent
                        text: backend.sourceKind === "ps5" ? "PS5"
                            : backend.sourceKind === "hdmi" ? "HDMI"
                            : root.tr("My PC", "Mein PC")
                        color: root.accent
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
            }

            // Custom window control buttons (Minimize / Maximize / Close)
            Row {
                id: windowBtns
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom

                // Minimize
                Rectangle {
                    width: 46
                    height: parent.height
                    color: minMa.containsMouse ? "#1A222E" : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }

                    Rectangle {
                        anchors.centerIn: parent
                        width: 11
                        height: 1.5
                        radius: 1
                        color: minMa.containsMouse ? root.textPrimary : root.textSecondary
                    }

                    MouseArea {
                        id: minMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.showMinimized()
                    }
                }

                // Maximize / Restore
                Rectangle {
                    width: 46
                    height: parent.height
                    color: maxMa.containsMouse ? "#1A222E" : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }

                    Item {
                        anchors.centerIn: parent
                        width: 12
                        height: 12

                        Rectangle {
                            visible: root.isMaximized
                            x: 3
                            y: 0
                            width: 9
                            height: 9
                            radius: 1.5
                            color: "transparent"
                            border.width: 1
                            border.color: maxMa.containsMouse ? root.textPrimary : root.textSecondary
                        }
                        Rectangle {
                            x: root.isMaximized ? 0 : 1
                            y: root.isMaximized ? 3 : 1
                            width: root.isMaximized ? 9 : 10
                            height: root.isMaximized ? 9 : 10
                            radius: 1.5
                            color: maxMa.containsMouse ? "#1A222E" : root.bgSurface
                            border.width: 1
                            border.color: maxMa.containsMouse ? root.textPrimary : root.textSecondary
                        }
                    }

                    MouseArea {
                        id: maxMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleMaximize()
                    }
                }

                // Close
                Rectangle {
                    width: 46
                    height: parent.height
                    color: closeMa.containsMouse ? "#E11D48" : "transparent"
                    Behavior on color { ColorAnimation { duration: 110 } }

                    Item {
                        anchors.centerIn: parent
                        width: 11
                        height: 11
                        Rectangle {
                            anchors.centerIn: parent
                            width: 13
                            height: 1.5
                            radius: 1
                            rotation: 45
                            color: closeMa.containsMouse ? "#FFFFFF" : root.textSecondary
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 13
                            height: 1.5
                            radius: 1
                            rotation: -45
                            color: closeMa.containsMouse ? "#FFFFFF" : root.textSecondary
                        }
                    }

                    MouseArea {
                        id: closeMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.close()
                    }
                }
            }
        }

        // --------------------------------------------------------------
        // Main Workspace: Big Output Left + Clean Settings Panel Right
        // --------------------------------------------------------------
        Item {
            id: workspace
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: titleBar.bottom
            anchors.bottom: parent.bottom

            // --- LEFT: Live Output Area (strict letterbox, zero crop!) ---
            Item {
                id: outputPane
                anchors.left: parent.left
                anchors.right: sidePanel.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                clip: true

                Rectangle {
                    anchors.fill: parent
                    color: "#05070A"
                }

                LiveOutputView {
                    id: mainOutput
                    anchors.fill: parent
                    bridge: backend
                    active: true
                }

                // Interactive Before/After split divider drag handle
                Item {
                    id: splitDragArea
                    visible: backend.splitCompareEnabled && mainOutput.hasFrame && !root.isFullscreen
                    anchors.fill: parent

                    Rectangle {
                        x: Math.round(parent.width * backend.splitPosition) - 1
                        y: 0
                        width: 2
                        height: parent.height
                        color: "#8010B981"
                    }

                    Rectangle {
                        id: splitKnob
                        x: Math.round(parent.width * backend.splitPosition) - width / 2
                        y: parent.height / 2 - height / 2
                        width: 30
                        height: 30
                        radius: 15
                        color: "#DD0D1117"
                        border.width: 2
                        border.color: root.accent

                        Row {
                            anchors.centerIn: parent
                            spacing: 4
                            Rectangle { width: 2; height: 10; radius: 1; color: root.textPrimary }
                            Rectangle { width: 2; height: 10; radius: 1; color: root.textPrimary }
                        }

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -8
                            cursorShape: Qt.SplitHCursor
                            onPositionChanged: function(mouse) {
                                if (pressed) {
                                    var px = splitKnob.x + mouse.x
                                    backend.splitPosition = Math.max(0.05, Math.min(0.95, px / Math.max(1, splitDragArea.width)))
                                }
                            }
                        }
                    }

                    // Before / After corner labels
                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.margins: 14
                        height: 24
                        width: beforeLbl.implicitWidth + 16
                        radius: 7
                        color: "#B80D1117"
                        border.width: 1
                        border.color: root.borderSubtle
                        Text {
                            id: beforeLbl
                            anchors.centerIn: parent
                            text: root.tr("Before", "Vorher")
                            color: root.textSecondary
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        height: 24
                        width: afterLbl.implicitWidth + 16
                        radius: 7
                        color: "#B80D1117"
                        border.width: 1
                        border.color: root.accent
                        Text {
                            id: afterLbl
                            anchors.centerIn: parent
                            text: root.tr("After", "Nachher")
                            color: root.accent
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }
                }

                // Minimal waiting card for HDMI / starting PC view
                Rectangle {
                    visible: !mainOutput.hasFrame && backend.sourceKind !== "ps5"
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 360)
                    implicitHeight: waitCol.implicitHeight + 48
                    radius: 16
                    color: root.bgSurface
                    border.width: 1
                    border.color: root.borderSubtle
                    opacity: visible ? 1.0 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 180 } }

                    Column {
                        id: waitCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 24
                        spacing: 12

                        Rectangle {
                            width: 48
                            height: 48
                            radius: 12
                            color: root.accentDim
                            border.width: 1
                            border.color: "#4010B981"
                            anchors.horizontalCenter: parent.horizontalCenter

                            Rectangle {
                                anchors.centerIn: parent
                                width: 14
                                height: 14
                                radius: 7
                                color: root.accent
                                SequentialAnimation on opacity {
                                    running: !mainOutput.hasFrame
                                    loops: Animation.Infinite
                                    NumberAnimation { from: 0.35; to: 1.0; duration: 900; easing.type: Easing.InOutSine }
                                    NumberAnimation { from: 1.0; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
                                }
                            }
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: backend.sourceKind === "ps5"
                                ? root.tr("Waiting for PS5", "Warte auf PS5")
                                : backend.sourceKind === "hdmi"
                                ? root.tr("Waiting for HDMI", "Warte auf HDMI")
                                : root.tr("Starting screen view...", "Bildschirm wird gestartet...")
                            color: root.textPrimary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }

                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: backend.sourceKind === "ps5"
                                ? root.tr("Connect your console to start playing here with Frame Generation and Upscaler.", "Verbinde deine Konsole, um hier mit Frame Generation und Upscaler zu spielen.")
                                : backend.sourceKind === "hdmi"
                                ? root.tr("Plug in your HDMI capture device to show its live image here.", "Schließe deinen HDMI-Adapter an, um das Livebild hier anzuzeigen.")
                                : root.tr("Preparing your live desktop view.", "Live-Bildschirmansicht wird vorbereitet.")
                            color: root.textSecondary
                            font.pixelSize: 13
                        }

                        Row {
                            visible: backend.sourceKind !== "local_pc"
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 8

                            ActionButton {
                                visible: backend.sourceKind === "hdmi"
                                width: 136
                                label: root.tr("Refresh Devices", "Neu suchen")
                                onClicked: backend.refreshVideoDevices()
                            }

                            ActionButton {
                                width: 150
                                primary: true
                                label: root.tr("Preview My PC", "Meinen PC zeigen")
                                onClicked: backend.sourceKind = "local_pc"
                            }
                        }
                    }
                }

                // Dedicated PS5 Pairing & Connect Card with 4-step guide
                Rectangle {
                    id: ps5Card
                    visible: !mainOutput.hasFrame && backend.sourceKind === "ps5"
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 40, 440)
                    height: Math.min(parent.height - 96, ps5InnerCol.implicitHeight + 36)
                    radius: 16
                    color: root.bgSurface
                    border.width: 1
                    border.color: root.borderSubtle
                    clip: true

                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 18
                        contentHeight: ps5InnerCol.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true

                        Column {
                            id: ps5InnerCol
                            width: parent.width
                            spacing: 11

                            // Header + live status badge
                            Row {
                                width: parent.width
                                spacing: 10
                                Rectangle {
                                    width: 10
                                    height: 10
                                    radius: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: backend.ps5Connected ? root.accent
                                         : backend.ps5Paired ? "#38BDF8"
                                         : root.warnAmber
                                }
                                Text {
                                    text: root.tr("Connect your PS5", "PS5 verbinden")
                                    color: root.textPrimary
                                    font.pixelSize: 16
                                    font.weight: Font.Bold
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }

                            Text {
                                width: parent.width
                                wrapMode: Text.WordWrap
                                color: root.textSecondary
                                font.pixelSize: 12
                                text: backend.ps5Status
                            }

                            // Honest notice when optional PS5 link module isn't built yet
                            Rectangle {
                                visible: !backend.ps5ModuleReady
                                width: parent.width
                                implicitHeight: modWarnTxt.implicitHeight + 16
                                radius: 9
                                color: root.warnBg
                                border.width: 1
                                border.color: root.warnBorder

                                Text {
                                    id: modWarnTxt
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: 10
                                    wrapMode: Text.WordWrap
                                    color: "#FDE68A"
                                    font.pixelSize: 11
                                    text: root.tr(
                                        "PS5 linking isn't included in this build yet. Run native\\scripts\\fetch-third-party.ps1 on your PC and rebuild to turn it on.",
                                        "Das PS5-Verbindungsmodul ist in diesem Build noch nicht aktiv. Führe native\\scripts\\fetch-third-party.ps1 auf deinem PC aus und baue neu."
                                    )
                                }
                            }

                            // Clear 4-step guide
                            Rectangle {
                                width: parent.width
                                implicitHeight: guideCol.implicitHeight + 20
                                radius: 10
                                color: root.bgCard
                                border.width: 1
                                border.color: root.borderSubtle

                                Column {
                                    id: guideCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 11
                                    spacing: 5

                                    Text {
                                        text: root.tr("HOW TO CONNECT", "SO GEHT'S")
                                        color: root.textMuted
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.6
                                    }
                                    Text {
                                        width: parent.width; wrapMode: Text.WordWrap
                                        color: root.textSecondary; font.pixelSize: 12
                                        text: root.tr("1. On your PS5: Settings -> System -> Remote Play -> Turn On.", "1. Auf der PS5: Einstellungen -> System -> Remote Play -> Einschalten.")
                                    }
                                    Text {
                                        width: parent.width; wrapMode: Text.WordWrap
                                        color: root.textSecondary; font.pixelSize: 12
                                        text: root.tr("2. First time only: tap Link Device to see your 8-digit code.", "2. Nur beim ersten Mal: Gerät verknüpfen -> 8-stelligen Code ablesen.")
                                    }
                                    Text {
                                        width: parent.width; wrapMode: Text.WordWrap
                                        color: root.textSecondary; font.pixelSize: 12
                                        text: root.tr("3. Find your PS5 IP: Settings -> Network -> Connection Status.", "3. PS5-IP finden: Einstellungen -> Netzwerk -> Verbindungsstatus.")
                                    }
                                    Text {
                                        width: parent.width; wrapMode: Text.WordWrap
                                        color: root.textSecondary; font.pixelSize: 12
                                        text: root.tr("4. Pair once below. Next time, just click Connect!", "4. Einmalig koppeln — danach reicht ein Klick auf Verbinden!")
                                    }
                                }
                            }

                            // Form inputs
                            Column {
                                width: parent.width
                                spacing: 7

                                Text {
                                    text: root.tr("PS5 IP Address", "PS5-IP-Adresse")
                                    color: root.textSecondary
                                    font.pixelSize: 12
                                }
                                DarkField {
                                    text: backend.ps5Host
                                    placeholder: "192.168.178.42"
                                    onEdited: function(t) { backend.ps5Host = t }
                                }

                                Text {
                                    text: root.tr("Account ID (never your password)", "Konto-ID (niemals dein Passwort)")
                                    color: root.textSecondary
                                    font.pixelSize: 12
                                }
                                DarkField {
                                    text: backend.ps5AccountId
                                    placeholder: root.tr("Paste your Base64 Account ID", "Base64-Konto-ID einfügen")
                                    onEdited: function(t) { backend.ps5AccountId = t }
                                }

                                Text {
                                    visible: !backend.ps5Paired
                                    text: root.tr("8-digit Code from PS5", "8-stelliger Code von der PS5")
                                    color: root.textSecondary
                                    font.pixelSize: 12
                                }
                                DarkField {
                                    id: pinField
                                    visible: !backend.ps5Paired
                                    placeholder: "12345678"
                                    maxLength: 8
                                    digitsOnly: true
                                }
                            }

                            // Primary actions
                            Row {
                                width: parent.width
                                spacing: 8

                                ActionButton {
                                    visible: !backend.ps5Paired
                                    width: (parent.width - 8) / 2
                                    primary: true
                                    label: root.tr("Pair PS5", "PS5 koppeln")
                                    onClicked: backend.pairPs5(pinField.text)
                                }
                                ActionButton {
                                    visible: backend.ps5Paired && !backend.ps5Connected
                                    width: (parent.width - 8) / 2
                                    primary: true
                                    label: root.tr("Connect", "Verbinden")
                                    onClicked: backend.connectPs5()
                                }
                                ActionButton {
                                    visible: backend.ps5Paired && backend.ps5Connected
                                    width: (parent.width - 8) / 2
                                    danger: true
                                    label: root.tr("Disconnect", "Trennen")
                                    onClicked: backend.disconnectPs5()
                                }
                                ActionButton {
                                    width: (parent.width - 8) / 2
                                    label: backend.ps5Paired
                                        ? root.tr("Unpair", "Entkoppeln")
                                        : root.tr("Preview My PC", "Meinen PC zeigen")
                                    danger: backend.ps5Paired
                                    onClicked: {
                                        if (backend.ps5Paired)
                                            backend.forgetPs5()
                                        else
                                            backend.sourceKind = "local_pc"
                                    }
                                }
                            }
                        }
                    }
                }

                // Optional small status pill (OFF by default, always hidden in fullscreen)
                Rectangle {
                    visible: backend.showHudOverlay && !root.isFullscreen
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: 14
                    height: 26
                    width: hudRow.implicitWidth + 20
                    radius: 8
                    color: "#C80D1117"
                    border.width: 1
                    border.color: root.borderSubtle

                    Row {
                        id: hudRow
                        anchors.centerIn: parent
                        spacing: 8
                        Rectangle {
                            width: 7
                            height: 7
                            radius: 3.5
                            color: backend.isSmooth60() ? root.accent : root.warnAmber
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: backend.internalHeight + "p  •  "
                                + backend.targetFps + " FPS  •  "
                                + (backend.frameGenEnabled ? root.tr("FG On", "FG An") : root.tr("FG Off", "FG Aus"))
                                + "  •  "
                                + (backend.upscalerMode === "off" ? root.tr("Upscale Off", "Upscaler Aus")
                                   : backend.upscalerMode === "crisp" ? root.tr("Crisp", "Detail")
                                   : backend.upscalerMode === "soft" ? root.tr("Soft", "Weich")
                                   : root.tr("Sharp", "Scharf"))
                            color: root.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }

                // Floating bottom source switcher (hidden in fullscreen)
                Rectangle {
                    id: sourceDock
                    visible: opacity > 0.01
                    opacity: root.isFullscreen ? 0.0 : 1.0
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: root.isFullscreen ? -48 : 16
                    width: 294
                    height: 40
                    radius: 12
                    color: "#D90D1117"
                    border.width: 1
                    border.color: root.borderSubtle

                    Behavior on opacity { NumberAnimation { duration: 180 } }
                    Behavior on anchors.bottomMargin { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

                    readonly property var sources: [
                        { id: "ps5",      label: "PS5" },
                        { id: "hdmi",     label: "HDMI" },
                        { id: "local_pc", label: root.tr("My PC", "Mein PC") }
                    ]
                    readonly property int idx: backend.sourceKind === "ps5" ? 0 : (backend.sourceKind === "hdmi" ? 1 : 2)

                    Rectangle {
                        x: 4 + sourceDock.idx * ((sourceDock.width - 8) / 3)
                        y: 4
                        width: (sourceDock.width - 8) / 3
                        height: sourceDock.height - 8
                        radius: 8
                        color: root.accent
                        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                    }

                    Row {
                        anchors.fill: parent
                        anchors.margins: 4

                        Repeater {
                            model: sourceDock.sources
                            Item {
                                width: (sourceDock.width - 8) / 3
                                height: sourceDock.height - 8

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: backend.sourceKind === modelData.id ? "#04110B" : root.textSecondary
                                    font.pixelSize: 13
                                    font.weight: backend.sourceKind === modelData.id ? Font.Bold : Font.Medium
                                    Behavior on color { ColorAnimation { duration: 150 } }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.sourceKind = modelData.id
                                }
                            }
                        }
                    }
                }

                // Toast notification (hidden in fullscreen)
                Rectangle {
                    id: toastPill
                    visible: opacity > 0.01 && !root.isFullscreen
                    opacity: root.toastVisible ? 1.0 : 0.0
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 16
                    anchors.bottomMargin: root.toastVisible ? 16 : 6
                    width: toastLbl.implicitWidth + 28
                    height: 34
                    radius: 9
                    color: "#EB141A22"
                    border.width: 1
                    border.color: root.toastKind === "success" ? root.accent : root.borderActive

                    Behavior on opacity { NumberAnimation { duration: 180 } }
                    Behavior on anchors.bottomMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                    Text {
                        id: toastLbl
                        anchors.centerIn: parent
                        text: root.toastText
                        color: root.textPrimary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
            }

            // --- RIGHT: Clean Plug-and-Play Settings Sidebar ---
            Rectangle {
                id: sidePanel
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: root.isFullscreen ? 0 : 352
                opacity: root.isFullscreen ? 0.0 : 1.0
                color: root.bgSurface
                clip: true

                Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 160 } }

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    color: root.borderSubtle
                }

                // Inner fixed-width wrapper prevents content squishing during collapse animation
                Item {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    width: 352

                    // 4 clean, separated tabs
                    Rectangle {
                        id: tabStrip
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        height: 36
                        radius: 10
                        color: root.bgInput
                        border.width: 1
                        border.color: root.borderSubtle

                        readonly property var tabs: [
                            root.tr("Play", "Spielen"),
                            root.tr("Color", "Farbe"),
                            root.tr("Controls", "Steuerung"),
                            root.tr("Settings", "Einstell.")
                        ]
                        readonly property real tabW: (width - 6) / tabs.length

                        Rectangle {
                            x: 3 + root.activeTab * tabStrip.tabW
                            y: 3
                            width: tabStrip.tabW
                            height: tabStrip.height - 6
                            radius: 7
                            color: root.bgCard
                            border.width: 1
                            border.color: "#334155"
                            Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                        }

                        Row {
                            anchors.fill: parent
                            anchors.margins: 3

                            Repeater {
                                model: tabStrip.tabs
                                Item {
                                    width: tabStrip.tabW
                                    height: tabStrip.height - 6

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData
                                        color: index === root.activeTab ? root.textPrimary : root.textMuted
                                        font.pixelSize: 12
                                        font.weight: index === root.activeTab ? Font.DemiBold : Font.Medium
                                        Behavior on color { ColorAnimation { duration: 150 } }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.activeTab = index
                                    }
                                }
                            }
                        }
                    }

                    // Smooth cross-fade scrollable content area
                    Item {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: tabStrip.bottom
                        anchors.bottom: bottomCtaBar.top
                        anchors.topMargin: 8
                        clip: true

                        // ---------- TAB 0: PLAY (Frame Gen + Upscaler + Quality) ----------
                        Flickable {
                            id: tabPlay
                            anchors.fill: parent
                            contentHeight: playCol.implicitHeight + 24
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            visible: opacity > 0.01
                            opacity: root.activeTab === 0 ? 1.0 : 0.0
                            anchors.leftMargin: root.activeTab === 0 ? 0 : 10
                            Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            Behavior on anchors.leftMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                            Column {
                                id: playCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                // Quick One-Click Setup
                                SectionCard {
                                    heading: root.tr("QUICK SETUP", "SCHNELLWAHL")

                                    SegmentedBar {
                                        currentId: backend.qualityPreset
                                        items: [
                                            { id: "fast",     label: root.tr("Fast", "Schnell") },
                                            { id: "balanced", label: root.tr("Balanced", "Normal") },
                                            { id: "high",     label: root.tr("High", "Hoch") }
                                        ]
                                        onSelected: function(id) { backend.applyQualityPreset(id) }
                                    }

                                    Text {
                                        width: parent.width
                                        wrapMode: Text.WordWrap
                                        color: root.textMuted
                                        font.pixelSize: 11
                                        text: backend.qualityPreset === "fast"
                                            ? root.tr("Lowest lag and easiest on your PC.", "Wenigste Verzögerung und am leichtesten für den PC.")
                                            : backend.qualityPreset === "high"
                                            ? root.tr("Sharpest picture and fullest detail.", "Schärfstes Bild mit vollen Details.")
                                            : root.tr("Best mix of smooth motion and sharp picture.", "Beste Mischung aus flüssig und scharf.")
                                    }
                                }

                                // Frame Generation
                                SectionCard {
                                    heading: root.tr("FRAME GENERATION", "FRAME GENERATION")

                                    SmoothToggle {
                                        label: root.tr("Enable Frame Generation", "Frame Generation aktiv")
                                        subtitle: root.tr("Makes games look smoother", "Macht Bewegungen flüssiger")
                                        checked: backend.frameGenEnabled
                                        onToggled: function(v) { backend.frameGenEnabled = v }
                                    }

                                    Item {
                                        width: parent.width
                                        implicitHeight: backend.frameGenEnabled ? fgInner.implicitHeight : 0
                                        opacity: backend.frameGenEnabled ? 1.0 : 0.0
                                        clip: true
                                        Behavior on implicitHeight { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                        Behavior on opacity { NumberAnimation { duration: 150 } }

                                        Column {
                                            id: fgInner
                                            width: parent.width
                                            spacing: 8

                                            Text {
                                                text: root.tr("Mode", "Modus")
                                                color: root.textSecondary
                                                font.pixelSize: 12
                                            }
                                            SegmentedBar {
                                                currentId: backend.frameGenMode
                                                items: [
                                                    { id: "lite",   label: root.tr("Light", "Leicht") },
                                                    { id: "smooth", label: root.tr("Smooth", "Flüssig") }
                                                ]
                                                onSelected: function(id) { backend.frameGenMode = id }
                                            }
                                        }
                                    }

                                    Text {
                                        text: root.tr("Target Smoothness", "Ziel-Flüssigkeit")
                                        color: root.textSecondary
                                        font.pixelSize: 12
                                    }
                                    SegmentedBar {
                                        currentId: String(backend.targetFps)
                                        items: [
                                            { id: "30",  label: "30" },
                                            { id: "60",  label: "60" },
                                            { id: "90",  label: "90" },
                                            { id: "120", label: "120" }
                                        ]
                                        onSelected: function(id) { backend.targetFps = parseInt(id) }
                                    }
                                }

                                // Upscaler (clearly visible and configurable!)
                                SectionCard {
                                    heading: root.tr("UPSCALER", "UPSCALER")

                                    SegmentedBar {
                                        currentId: backend.upscalerMode
                                        items: [
                                            { id: "off",   label: root.tr("Off", "Aus") },
                                            { id: "sharp", label: root.tr("Sharp", "Scharf") },
                                            { id: "crisp", label: root.tr("Crisp", "Detail") },
                                            { id: "soft",  label: root.tr("Soft", "Weich") }
                                        ]
                                        onSelected: function(id) { backend.upscalerMode = id }
                                    }

                                    Item {
                                        width: parent.width
                                        implicitHeight: backend.upscalerMode !== "off" ? upInner.implicitHeight : 0
                                        opacity: backend.upscalerMode !== "off" ? 1.0 : 0.0
                                        clip: true
                                        Behavior on implicitHeight { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                        Behavior on opacity { NumberAnimation { duration: 150 } }

                                        Column {
                                            id: upInner
                                            width: parent.width
                                            spacing: 6

                                            ValueSlider {
                                                label: backend.upscalerMode === "soft"
                                                    ? root.tr("Softening", "Weichzeichnung")
                                                    : root.tr("Sharpness", "Schärfe")
                                                from: 0.0
                                                to: 1.0
                                                stepSize: 0.01
                                                resetValue: 0.38
                                                value: backend.sharpness
                                                valueText: Math.round(backend.sharpness * 100) + "%"
                                                onMoved: function(v) { backend.sharpness = v }
                                            }
                                        }
                                    }
                                }

                                // Picture Size & Power Saver
                                SectionCard {
                                    heading: root.tr("PICTURE & POWER", "BILD & ENERGIE")

                                    Text {
                                        text: root.tr("Picture Size", "Bildgröße")
                                        color: root.textSecondary
                                        font.pixelSize: 12
                                    }
                                    SegmentedBar {
                                        currentId: String(backend.internalHeight)
                                        items: [
                                            { id: "720",  label: "720p" },
                                            { id: "900",  label: "900p" },
                                            { id: "1080", label: "1080p" }
                                        ]
                                        onSelected: function(id) { backend.internalHeight = parseInt(id) }
                                    }

                                    SmoothToggle {
                                        label: root.tr("Power Saver", "Energiesparmodus")
                                        subtitle: root.tr("Slows down on still screens", "Spart Leistung bei Standbild")
                                        checked: backend.autoSkipIdle
                                        onToggled: function(v) { backend.autoSkipIdle = v }
                                    }

                                    Rectangle {
                                        width: parent.width
                                        height: 34
                                        radius: 8
                                        color: backend.isSmooth60() ? root.accentDim : root.warnBg
                                        border.width: 1
                                        border.color: backend.isSmooth60() ? "#4D10B981" : root.warnBorder

                                        Row {
                                            anchors.centerIn: parent
                                            spacing: 8
                                            Rectangle {
                                                width: 8
                                                height: 8
                                                radius: 4
                                                color: backend.isSmooth60() ? root.accent : root.warnAmber
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                            Text {
                                                text: backend.isSmooth60()
                                                    ? root.tr("Smooth — ready for 60 FPS", "Flüssig — bereit für 60 FPS")
                                                    : root.tr("Heavy — try Fast preset", "Stark ausgelastet — probier Schnell")
                                                color: backend.isSmooth60() ? "#6EE7B7" : "#FCD34D"
                                                font.pixelSize: 12
                                                font.weight: Font.DemiBold
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ---------- TAB 1: COLOR (Looks + Split Compare + Fine Tuning) ----------
                        Flickable {
                            id: tabColor
                            anchors.fill: parent
                            contentHeight: colorCol.implicitHeight + 24
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            visible: opacity > 0.01
                            opacity: root.activeTab === 1 ? 1.0 : 0.0
                            anchors.leftMargin: root.activeTab === 1 ? 0 : 10
                            Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            Behavior on anchors.leftMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                            Column {
                                id: colorCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                // Color Looks
                                SectionCard {
                                    heading: root.tr("COLOR LOOKS", "FARBLOOKS")

                                    Grid {
                                        width: parent.width
                                        columns: 3
                                        columnSpacing: 6
                                        rowSpacing: 6

                                        readonly property var looks: [
                                            { id: "neutral", label: root.tr("Neutral", "Neutral") },
                                            { id: "vice",    label: "Vice" },
                                            { id: "cinema",  label: root.tr("Cinema", "Kino") },
                                            { id: "night",   label: root.tr("Night", "Nacht") },
                                            { id: "crisp",   label: root.tr("Crisp", "Klar") },
                                            { id: "hdr",     label: root.tr("Vivid", "Lebhaft") }
                                        ]

                                        Repeater {
                                            model: parent.looks
                                            Rectangle {
                                                width: (colorCol.width - 26 - 12) / 3
                                                height: 32
                                                radius: 8
                                                color: backend.activeColorPreset === modelData.id ? root.accentDim : root.bgInput
                                                border.width: 1
                                                border.color: backend.activeColorPreset === modelData.id ? root.accent : root.borderSubtle
                                                Behavior on color { ColorAnimation { duration: 140 } }
                                                Behavior on border.color { ColorAnimation { duration: 140 } }

                                                Text {
                                                    anchors.centerIn: parent
                                                    text: modelData.label
                                                    color: backend.activeColorPreset === modelData.id ? root.accentHover : root.textSecondary
                                                    font.pixelSize: 12
                                                    font.weight: backend.activeColorPreset === modelData.id ? Font.DemiBold : Font.Medium
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.applyColorPreset(modelData.id)
                                                }
                                            }
                                        }
                                    }

                                    ActionButton {
                                        width: parent.width
                                        height: 32
                                        label: root.tr("Reset Colors", "Farben zurücksetzen")
                                        onClicked: backend.resetColorGrading()
                                    }
                                }

                                // Compare
                                SectionCard {
                                    heading: root.tr("COMPARE", "VERGLEICH")

                                    SmoothToggle {
                                        label: root.tr("Before / After", "Vorher / Nachher")
                                        subtitle: root.tr("Drag the line on the picture", "Linie im Bild verschieben")
                                        checked: backend.splitCompareEnabled
                                        onToggled: function(v) { backend.splitCompareEnabled = v }
                                    }

                                    Item {
                                        width: parent.width
                                        implicitHeight: backend.splitCompareEnabled ? splitInner.implicitHeight : 0
                                        opacity: backend.splitCompareEnabled ? 1.0 : 0.0
                                        clip: true
                                        Behavior on implicitHeight { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                                        Behavior on opacity { NumberAnimation { duration: 150 } }

                                        Column {
                                            id: splitInner
                                            width: parent.width
                                            ValueSlider {
                                                label: root.tr("Divider Position", "Trennlinie")
                                                from: 0.05
                                                to: 0.95
                                                stepSize: 0.01
                                                resetValue: 0.50
                                                value: backend.splitPosition
                                                valueText: Math.round(backend.splitPosition * 100) + "%"
                                                onMoved: function(v) { backend.splitPosition = v }
                                            }
                                        }
                                    }
                                }

                                // Light & Contrast
                                SectionCard {
                                    heading: root.tr("LIGHT & CONTRAST", "LICHT & KONTRAST")

                                    ValueSlider {
                                        label: root.tr("Light", "Licht")
                                        from: -1.5; to: 1.5; stepSize: 0.05; resetValue: 0.0
                                        value: backend.exposureEv
                                        valueText: (backend.exposureEv >= 0 ? "+" : "") + backend.exposureEv.toFixed(2)
                                        onMoved: function(v) { backend.exposureEv = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Brightness", "Helligkeit")
                                        from: -0.5; to: 0.5; stepSize: 0.02; resetValue: 0.0
                                        value: backend.brightness
                                        valueText: (backend.brightness >= 0 ? "+" : "") + Math.round(backend.brightness * 100)
                                        onMoved: function(v) { backend.brightness = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Contrast", "Kontrast")
                                        from: 0.5; to: 1.7; stepSize: 0.02; resetValue: 1.0
                                        value: backend.contrast
                                        valueText: Math.round(backend.contrast * 100) + "%"
                                        onMoved: function(v) { backend.contrast = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Midtones", "Mitteltöne")
                                        from: 0.6; to: 1.6; stepSize: 0.02; resetValue: 1.0
                                        value: backend.gamma
                                        valueText: backend.gamma.toFixed(2)
                                        onMoved: function(v) { backend.gamma = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Dark Areas", "Schatten")
                                        from: -0.8; to: 0.8; stepSize: 0.02; resetValue: 0.0
                                        value: backend.shadows
                                        valueText: (backend.shadows >= 0 ? "+" : "") + Math.round(backend.shadows * 100)
                                        onMoved: function(v) { backend.shadows = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Bright Areas", "Helle Stellen")
                                        from: -0.8; to: 0.8; stepSize: 0.02; resetValue: 0.0
                                        value: backend.highlights
                                        valueText: (backend.highlights >= 0 ? "+" : "") + Math.round(backend.highlights * 100)
                                        onMoved: function(v) { backend.highlights = v }
                                    }
                                }

                                // Color & Mood
                                SectionCard {
                                    heading: root.tr("COLOR & MOOD", "FARBE & STIMMUNG")

                                    ValueSlider {
                                        label: root.tr("Saturation", "Sättigung")
                                        from: 0.0; to: 2.2; stepSize: 0.02; resetValue: 1.0
                                        value: backend.saturation
                                        valueText: Math.round(backend.saturation * 100) + "%"
                                        onMoved: function(v) { backend.saturation = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Natural Boost", "Natürliche Farben")
                                        from: -0.8; to: 0.8; stepSize: 0.02; resetValue: 0.0
                                        value: backend.vibrance
                                        valueText: (backend.vibrance >= 0 ? "+" : "") + Math.round(backend.vibrance * 100)
                                        onMoved: function(v) { backend.vibrance = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Warmth", "Wärme")
                                        from: -0.8; to: 0.8; stepSize: 0.02; resetValue: 0.0
                                        value: backend.temperature
                                        valueText: (backend.temperature >= 0 ? "+" : "") + Math.round(backend.temperature * 100)
                                        onMoved: function(v) { backend.temperature = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Tint", "Farbton")
                                        from: -0.8; to: 0.8; stepSize: 0.02; resetValue: 0.0
                                        value: backend.tint
                                        valueText: (backend.tint >= 0 ? "+" : "") + Math.round(backend.tint * 100)
                                        onMoved: function(v) { backend.tint = v }
                                    }
                                    SmoothToggle {
                                        label: root.tr("Movie Look", "Film-Look")
                                        subtitle: root.tr("Softer bright highlights", "Weichere helle Bereiche")
                                        checked: backend.acesToneMap
                                        onToggled: function(v) { backend.acesToneMap = v }
                                    }
                                }
                            }
                        }

                        // ---------- TAB 2: CONTROLS (Experimental KBM -> Controller) ----------
                        Flickable {
                            id: tabControls
                            anchors.fill: parent
                            contentHeight: ctrlCol.implicitHeight + 24
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            visible: opacity > 0.01
                            opacity: root.activeTab === 2 ? 1.0 : 0.0
                            anchors.leftMargin: root.activeTab === 2 ? 0 : 10
                            Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            Behavior on anchors.leftMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                            Column {
                                id: ctrlCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                // Clear Experimental Warning Banner
                                Rectangle {
                                    width: parent.width
                                    implicitHeight: warnCol.implicitHeight + 22
                                    radius: 12
                                    color: root.warnBg
                                    border.width: 1
                                    border.color: root.warnBorder

                                    Column {
                                        id: warnCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.margins: 12
                                        spacing: 4

                                        Text {
                                            text: root.tr("Experimental Feature", "Experimentelle Funktion")
                                            color: "#FCD34D"
                                            font.pixelSize: 13
                                            font.weight: Font.Bold
                                        }
                                        Text {
                                            width: parent.width
                                            wrapMode: Text.WordWrap
                                            text: root.tr(
                                                "Using keyboard & mouse as a controller is still experimental. A real controller is recommended for the best feel.",
                                                "Tastatur & Maus als Controller ist noch experimentell. Ein echter Controller wird für das beste Spielgefühl weiterhin empfohlen."
                                            )
                                            color: "#FDE68A"
                                            font.pixelSize: 12
                                            lineHeight: 1.3
                                        }
                                    }
                                }

                                // Aim Profile
                                SectionCard {
                                    heading: root.tr("PLAY PROFILE", "SPIELPROFIL")

                                    SegmentedBar {
                                        currentId: backend.inputProfile
                                        items: [
                                            { id: "foot", label: root.tr("On Foot", "Zu Fuß") },
                                            { id: "aim",  label: root.tr("Aiming", "Zielen") },
                                            { id: "car",  label: root.tr("Driving", "Fahren") }
                                        ]
                                        onSelected: function(id) { backend.inputProfile = id }
                                    }
                                }

                                // Mouse Speed
                                SectionCard {
                                    heading: root.tr("MOUSE SPEED", "MAUSGESCHWINDIGKEIT")

                                    ValueSlider {
                                        label: root.tr("Left / Right Speed", "Links / Rechts")
                                        from: 0.2; to: 3.0; stepSize: 0.05; resetValue: 1.0
                                        value: backend.sensitivityX
                                        valueText: backend.sensitivityX.toFixed(2) + "x"
                                        onMoved: function(v) { backend.sensitivityX = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Up / Down Speed", "Hoch / Runter")
                                        from: 0.2; to: 3.0; stepSize: 0.05; resetValue: 0.85
                                        value: backend.sensitivityY
                                        valueText: backend.sensitivityY.toFixed(2) + "x"
                                        onMoved: function(v) { backend.sensitivityY = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Speed Boost", "Beschleunigung")
                                        from: 0.0; to: 0.45; stepSize: 0.01; resetValue: 0.08
                                        value: backend.acceleration
                                        valueText: Math.round(backend.acceleration * 100) + "%"
                                        onMoved: function(v) { backend.acceleration = v }
                                    }
                                }

                                // Feel & Accuracy
                                SectionCard {
                                    heading: root.tr("FEEL & ACCURACY", "GEFÜHL & GENAUIGKEIT")

                                    ValueSlider {
                                        label: root.tr("Deadzone Helper", "Stick-Hilfe")
                                        from: 0.0; to: 0.30; stepSize: 0.01; resetValue: 0.09
                                        value: backend.deadzone
                                        valueText: Math.round(backend.deadzone * 100) + "%"
                                        onMoved: function(v) { backend.deadzone = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Response Curve", "Reaktionskurve")
                                        from: 0.6; to: 2.5; stepSize: 0.05; resetValue: 1.35
                                        value: backend.curveExponent
                                        valueText: backend.curveExponent.toFixed(2)
                                        onMoved: function(v) { backend.curveExponent = v }
                                    }
                                    ValueSlider {
                                        label: root.tr("Smoothing", "Glättung")
                                        from: 0.0; to: 0.75; stepSize: 0.01; resetValue: 0.18
                                        value: backend.smoothing
                                        valueText: Math.round(backend.smoothing * 100) + "%"
                                        onMoved: function(v) { backend.smoothing = v }
                                    }
                                    SmoothToggle {
                                        label: root.tr("Flip Up / Down", "Hoch / Runter umkehren")
                                        checked: backend.invertY
                                        onToggled: function(v) { backend.invertY = v }
                                    }
                                }
                            }
                        }

                        // ---------- TAB 3: SETTINGS ----------
                        Flickable {
                            id: tabSettings
                            anchors.fill: parent
                            contentHeight: setCol.implicitHeight + 24
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            visible: opacity > 0.01
                            opacity: root.activeTab === 3 ? 1.0 : 0.0
                            anchors.leftMargin: root.activeTab === 3 ? 0 : 10
                            Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            Behavior on anchors.leftMargin { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                            Column {
                                id: setCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                // Language
                                SectionCard {
                                    heading: root.tr("LANGUAGE", "SPRACHE")

                                    SegmentedBar {
                                        currentId: backend.language
                                        items: [
                                            { id: "en", label: "English" },
                                            { id: "de", label: "Deutsch" }
                                        ]
                                        onSelected: function(id) { backend.language = id }
                                    }
                                }

                                // HDMI Capture Device selector (powered by Qt Multimedia QMediaDevices)
                                SectionCard {
                                    heading: root.tr("HDMI DEVICE", "HDMI-GERÄT")

                                    Text {
                                        visible: backend.videoDevices.length === 0
                                        width: parent.width
                                        wrapMode: Text.WordWrap
                                        color: root.textMuted
                                        font.pixelSize: 12
                                        text: root.tr("No capture device found yet.", "Noch kein HDMI-Gerät gefunden.")
                                    }

                                    ComboBox {
                                        id: hdmiCombo
                                        visible: backend.videoDevices.length > 0
                                        width: parent.width
                                        height: 34
                                        model: backend.videoDevices
                                        currentIndex: backend.selectedVideoDeviceIndex
                                        onActivated: function(idx) {
                                            backend.selectedVideoDeviceIndex = idx
                                        }

                                        background: Rectangle {
                                            radius: 8
                                            color: root.bgInput
                                            border.width: 1
                                            border.color: hdmiCombo.pressed ? root.accent : root.borderSubtle
                                        }

                                        contentItem: Text {
                                            leftPadding: 10
                                            rightPadding: 26
                                            text: hdmiCombo.displayText
                                            color: root.textPrimary
                                            font.pixelSize: 12
                                            verticalAlignment: Text.AlignVCenter
                                            elide: Text.ElideRight
                                        }

                                        delegate: ItemDelegate {
                                            width: hdmiCombo.width - 8
                                            height: 30
                                            contentItem: Text {
                                                text: modelData
                                                color: highlighted ? root.textPrimary : root.textSecondary
                                                font.pixelSize: 12
                                                verticalAlignment: Text.AlignVCenter
                                                elide: Text.ElideRight
                                            }
                                            background: Rectangle {
                                                radius: 6
                                                color: highlighted ? root.bgCardHover : "transparent"
                                            }
                                            highlighted: hdmiCombo.highlightedIndex === index
                                        }

                                        popup: Popup {
                                            y: hdmiCombo.height + 4
                                            width: hdmiCombo.width
                                            padding: 4
                                            background: Rectangle {
                                                radius: 8
                                                color: root.bgCard
                                                border.width: 1
                                                border.color: root.borderActive
                                            }
                                            contentItem: ListView {
                                                clip: true
                                                implicitHeight: Math.min(contentHeight, 160)
                                                model: hdmiCombo.popup.visible ? hdmiCombo.delegateModel : null
                                                currentIndex: hdmiCombo.highlightedIndex
                                            }
                                        }
                                    }

                                    ActionButton {
                                        width: parent.width
                                        height: 32
                                        label: root.tr("Refresh Devices", "Geräte aktualisieren")
                                        onClicked: backend.refreshVideoDevices()
                                    }
                                }

                                // Screen Capture Options
                                SectionCard {
                                    heading: root.tr("SCREEN CAPTURE", "BILDSCHIRMAUFNAHME")

                                    Text {
                                        text: root.tr("Capture Quality", "Aufnahme-Qualität")
                                        color: root.textSecondary
                                        font.pixelSize: 12
                                    }
                                    SegmentedBar {
                                        currentId: backend.captureQuality
                                        items: [
                                            { id: "hd",  label: "HD (720p)" },
                                            { id: "fhd", label: "Full HD (1080p)" }
                                        ]
                                        onSelected: function(id) { backend.captureQuality = id }
                                    }

                                    Text {
                                        text: root.tr("Capture Speed", "Aufnahme-Geschwindigkeit")
                                        color: root.textSecondary
                                        font.pixelSize: 12
                                    }
                                    SegmentedBar {
                                        currentId: String(backend.captureFps)
                                        items: [
                                            { id: "15", label: "15 FPS" },
                                            { id: "30", label: "30 FPS" },
                                            { id: "60", label: "60 FPS" }
                                        ]
                                        onSelected: function(id) { backend.captureFps = parseInt(id) }
                                    }
                                }

                                // Display
                                SectionCard {
                                    heading: root.tr("DISPLAY", "ANZEIGE")

                                    SmoothToggle {
                                        label: root.tr("Show Status Bar", "Status-Info zeigen")
                                        subtitle: root.tr("Hidden automatically in fullscreen", "Im Vollbild automatisch ausgeblendet")
                                        checked: backend.showHudOverlay
                                        onToggled: function(v) { backend.showHudOverlay = v }
                                    }
                                }

                                // Updates (zero repo name shown)
                                SectionCard {
                                    heading: root.tr("UPDATES", "UPDATES")

                                    Row {
                                        width: parent.width
                                        spacing: 8
                                        Text {
                                            text: backend.updateStatus
                                            color: root.textSecondary
                                            font.pixelSize: 12
                                            width: parent.width - 130
                                            elide: Text.ElideRight
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                        ActionButton {
                                            width: 122
                                            height: 32
                                            label: root.tr("Check Now", "Jetzt prüfen")
                                            onClicked: backend.checkForUpdates()
                                        }
                                    }
                                }

                                // Save / Reset
                                SectionCard {
                                    heading: root.tr("PROFILE", "EINSTELLUNGEN")

                                    Row {
                                        width: parent.width
                                        spacing: 8

                                        ActionButton {
                                            width: (parent.width - 8) / 2
                                            primary: true
                                            label: root.tr("Save", "Speichern")
                                            onClicked: backend.saveSettings()
                                        }
                                        ActionButton {
                                            width: (parent.width - 8) / 2
                                            danger: true
                                            label: root.tr("Reset All", "Zurücksetzen")
                                            onClicked: backend.resetAllSettings()
                                        }
                                    }
                                }

                                // Clean minimal footer
                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    topPadding: 4
                                    text: "ScamScaler v" + backend.appVersion
                                    color: root.textMuted
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    // Bottom pinned Fullscreen button
                    Rectangle {
                        id: bottomCtaBar
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 62
                        color: root.bgSurface

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 1
                            color: root.borderSubtle
                        }

                        ActionButton {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            height: 38
                            primary: true
                            label: root.tr("Fullscreen (F11)", "Vollbild (F11)")
                            onClicked: root.setFullscreen(true)
                        }
                    }
                }
            }
        }

        // --------------------------------------------------------------
        // Fullscreen top-edge ONLY tiny exit-fullscreen icon
        // --------------------------------------------------------------
        Item {
            id: fsTopEdge
            visible: root.isFullscreen
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 44
            z: 60

            HoverHandler {
                id: topEdgeHover
            }

            Rectangle {
                id: exitFsBtn
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: (topEdgeHover.hovered || exitBtnHover.hovered) ? 10 : -40
                opacity: (topEdgeHover.hovered || exitBtnHover.hovered) ? 1.0 : 0.0
                width: 36
                height: 32
                radius: 10
                color: exitBtnMa.containsMouse ? "#E61F2937" : "#BF0D1117"
                border.width: 1
                border.color: exitBtnMa.containsMouse ? root.accent : "#55FFFFFF"

                Behavior on anchors.topMargin { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 150 } }
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on border.color { ColorAnimation { duration: 120 } }

                HoverHandler {
                    id: exitBtnHover
                }

                // Crisp geometric shrink / exit-fullscreen icon (4 inward corners)
                Item {
                    anchors.centerIn: parent
                    width: 14
                    height: 14

                    // Top-left inward corner
                    Rectangle { x: 0; y: 4; width: 5; height: 1.6; color: root.textPrimary; radius: 0.8 }
                    Rectangle { x: 3.4; y: 0; width: 1.6; height: 5.6; color: root.textPrimary; radius: 0.8 }
                    // Top-right inward corner
                    Rectangle { x: 9; y: 4; width: 5; height: 1.6; color: root.textPrimary; radius: 0.8 }
                    Rectangle { x: 9; y: 0; width: 1.6; height: 5.6; color: root.textPrimary; radius: 0.8 }
                    // Bottom-left inward corner
                    Rectangle { x: 0; y: 8.4; width: 5; height: 1.6; color: root.textPrimary; radius: 0.8 }
                    Rectangle { x: 3.4; y: 8.4; width: 1.6; height: 5.6; color: root.textPrimary; radius: 0.8 }
                    // Bottom-right inward corner
                    Rectangle { x: 9; y: 8.4; width: 5; height: 1.6; color: root.textPrimary; radius: 0.8 }
                    Rectangle { x: 9; y: 8.4; width: 1.6; height: 5.6; color: root.textPrimary; radius: 0.8 }
                }

                MouseArea {
                    id: exitBtnMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.setFullscreen(false)
                }
            }
        }

        // --------------------------------------------------------------
        // Frameless resize edges & corners (disabled when max/fullscreen)
        // --------------------------------------------------------------
        readonly property bool canResize: !root.isMaximized && !root.isFullscreen

        MouseArea {
            visible: parent.canResize
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.leftMargin: 10; anchors.rightMargin: 10; height: 5
            cursorShape: Qt.SizeVerCursor; z: 50
            onPressed: root.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.leftMargin: 10; anchors.rightMargin: 10; height: 5
            cursorShape: Qt.SizeVerCursor; z: 50
            onPressed: root.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.topMargin: 10; anchors.bottomMargin: 10; width: 5
            cursorShape: Qt.SizeHorCursor; z: 50
            onPressed: root.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
            anchors.topMargin: 10; anchors.bottomMargin: 10; width: 5
            cursorShape: Qt.SizeHorCursor; z: 50
            onPressed: root.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.left: parent.left; anchors.top: parent.top; width: 10; height: 10
            cursorShape: Qt.SizeFDiagCursor; z: 51
            onPressed: root.startSystemResize(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.right: parent.right; anchors.top: parent.top; width: 10; height: 10
            cursorShape: Qt.SizeBDiagCursor; z: 51
            onPressed: root.startSystemResize(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.left: parent.left; anchors.bottom: parent.bottom; width: 10; height: 10
            cursorShape: Qt.SizeBDiagCursor; z: 51
            onPressed: root.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea {
            visible: parent.canResize
            anchors.right: parent.right; anchors.bottom: parent.bottom; width: 10; height: 10
            cursorShape: Qt.SizeFDiagCursor; z: 51
            onPressed: root.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
        }
    }
}

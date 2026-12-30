import QtQml 2.12
import QtQuick 2.12
import QtMultimedia 5.12
import StreamMatrix.Multimedia 1.0
import StreamMatrix.Themes 1.0

FocusScope {
    id: root

    property int viewportIndex: 0
    property string color: "black"
    property string cameraTitle: ""
    property bool showDiagnostics: false
    property real zoomScale: 1.0
    property real panX: 0
    property real panY: 0
    property bool animateZoom: true

    property var avOptions: ({})

    property alias loops: qmlAvPlayer.loops
    property alias source: qmlAvPlayer.source
    property alias muted: qmlAvPlayer.muted
    property alias volume: qmlAvPlayer.volume
    property alias presentationEnabled: qmlAvPlayer.presentationEnabled
    readonly property alias hasAudio: qmlAvPlayer.hasAudio
    readonly property alias hasVideo: qmlAvPlayer.hasVideo
    readonly property alias fps: qmlAvPlayer.fps
    readonly property alias bitrate: qmlAvPlayer.bitrate
    readonly property alias videoCodec: qmlAvPlayer.videoCodec
    readonly property alias videoResolution: qmlAvPlayer.videoResolution
    readonly property alias isHWAccelerated: qmlAvPlayer.isHWAccelerated
    property alias autoReconnect: qmlAvPlayer.autoReconnect
    readonly property alias reconnecting: qmlAvPlayer.reconnecting
    readonly property alias reconnectAttempt: qmlAvPlayer.reconnectAttempt
    readonly property alias errorString: qmlAvPlayer.errorString
    readonly property alias reconnectDelayMs: qmlAvPlayer.reconnectDelayMs

    property int reconnectCountdown: 0
    property bool manualRetryPending: false
    property int manualRetryAttempt: 1

    Connections {
        target: qmlAvPlayer
        function onReconnectDelayMsChanged() {
            if (qmlAvPlayer.reconnectDelayMs > 0) {
                root.reconnectCountdown = Math.ceil(qmlAvPlayer.reconnectDelayMs / 1000);
                countdownTimer.restart();
            } else {
                root.reconnectCountdown = 0;
                countdownTimer.stop();
            }
        }
    }

    Timer {
        id: countdownTimer
        interval: 1000
        repeat: true
        running: false
        onTriggered: {
            if (root.reconnectCountdown > 1) {
                root.reconnectCountdown -= 1;
            } else {
                root.reconnectCountdown = 0;
                stop();
            }
        }
    }

    Timer {
        id: resetManualRetryTimer
        interval: 800
        onTriggered: {
            if (qmlAvPlayer.status !== MediaPlayer.Loading) {
                root.manualRetryPending = false;
            }
        }
    }

    onVisibleChanged: {
        if (visible) {
            if (!timer.running) {
                timer.start();
            }
        } else {
            timer.stop();
            qmlAvPlayer.autoPlay = false;
            qmlAvPlayer.stop();
        }
    }
    Component.onCompleted: {
        if (visible) {
            timer.start();
        }
    }

    Timer {
        id: timer

        // Stagger initial stream startup slightly across grid cells to prevent simultaneous RTSP handshake spikes
        interval: 100 + (Math.max(0, root.viewportIndex) % 16) * 60

        onTriggered: {
            if (root.visible) {
                qmlAvPlayer.autoPlay = true;
            }
        }
    }

    Rectangle {
        color: root.color
        border.color: "#101010"
        border.width: 1
        anchors.fill: parent

        Item {
            id: videoContainer

            anchors.fill: parent
            anchors.margins: 1
            clip: root.zoomScale > 1.0 || videoOutput.scale > 1.0 || videoOutput.x !== 0 || videoOutput.y !== 0

            VideoOutput {
                id: videoOutput

                source: qmlAvPlayer
                width: parent.width
                height: parent.height
                transformOrigin: Item.TopLeft
                scale: root.zoomScale
                x: root.panX
                y: root.panY

                Behavior on scale {
                    enabled: root.animateZoom
                    NumberAnimation { duration: 100; easing.type: Easing.OutQuad }
                }
                Behavior on x {
                    enabled: root.animateZoom
                    NumberAnimation { duration: 100; easing.type: Easing.OutQuad }
                }
                Behavior on y {
                    enabled: root.animateZoom
                    NumberAnimation { duration: 100; easing.type: Easing.OutQuad }
                }
            }
        }

        // Center Message (Loading, End of media, etc.)
        Text {
            id: message

            color: "white"
            font.pointSize: 11
            visible: qmlAvPlayer.status !== MediaPlayer.Buffered && !qmlAvPlayer.reconnecting && qmlAvPlayer.status !== MediaPlayer.InvalidMedia
            anchors.centerIn: parent
        }

        // Reconnecting & Stream Error Overlay
        Rectangle {
            id: reconnectOverlay
            visible: (qmlAvPlayer.reconnecting || qmlAvPlayer.status === MediaPlayer.InvalidMedia) && !qmlAvPlayer.hasVideo
            anchors.centerIn: parent
            clip: true
            width: Math.max(0, Math.min(parent.width - 16, Math.max(210, Math.max(headerRow.implicitWidth, retryButton.implicitWidth) + 32)))
            height: reconnectLayout.implicitHeight + 20
            radius: 8
            color: "#E61A1D24"
            border.color: isConnecting ? "#388BFD" : (qmlAvPlayer.errorString.length > 0 ? "#D94848" : "#E3B341")
            border.width: 1

            readonly property bool isConnecting: qmlAvPlayer.status === MediaPlayer.Loading || root.manualRetryPending
            property real spinnerRotation: 0

            Timer {
                interval: 250
                repeat: true
                running: reconnectOverlay.visible && reconnectOverlay.isConnecting
                onRunningChanged: {
                    if (!running) {
                        reconnectOverlay.spinnerRotation = 0;
                    }
                }
                onTriggered: reconnectOverlay.spinnerRotation = (reconnectOverlay.spinnerRotation + 90) % 360
            }

            Column {
                id: reconnectLayout
                anchors.centerIn: parent
                spacing: 8
                width: Math.max(0, parent.width - 24)

                // Header with Status Icon & Main Title
                Row {
                    id: headerRow
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8

                    Text {
                        text: reconnectOverlay.isConnecting ? "🔄" : (qmlAvPlayer.errorString.length > 0 ? "⚠️" : "⏳")
                        font.pointSize: 12
                        anchors.verticalCenter: parent.verticalCenter
                        rotation: reconnectOverlay.spinnerRotation
                    }

                    Text {
                        text: {
                            if (reconnectOverlay.isConnecting) {
                                var attempt = root.manualRetryPending
                                    ? root.manualRetryAttempt
                                    : Math.max(1, qmlAvPlayer.reconnectAttempt);
                                return qsTr("Connecting (attempt %1)...").arg(attempt);
                            } else if (root.reconnectCountdown > 0) {
                                return qsTr("Retrying in %1s (attempt %2)...").arg(root.reconnectCountdown).arg(Math.max(1, qmlAvPlayer.reconnectAttempt));
                            } else {
                                return qsTr("Stream Offline (attempt %1)").arg(Math.max(1, qmlAvPlayer.reconnectAttempt));
                            }
                        }
                        color: reconnectOverlay.isConnecting ? "#58A6FF" : "#F0883E"
                        font.bold: true
                        font.pointSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                // Subtitle / Error Detail
                Text {
                    id: statusDetailText
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 2
                    wrapMode: Text.WrapAnywhere
                    elide: Text.ElideRight
                    font.pointSize: 8
                    text: {
                        if (reconnectOverlay.isConnecting) {
                            return qsTr("Attempting connection to stream...");
                        } else if (qmlAvPlayer.errorString.length > 0) {
                            return qsTr("Error: %1").arg(qmlAvPlayer.errorString);
                        } else {
                            return qsTr("Connection lost. Waiting to retry...");
                        }
                    }
                    color: reconnectOverlay.isConnecting ? "#8B949E" : (qmlAvPlayer.errorString.length > 0 ? "#FF7B72" : "#8B949E")
                }

                // Interactive "Retry Now" / "Retrying..." Button
                Rectangle {
                    id: retryButton
                    implicitWidth: Math.max(90, retryBtnContent.implicitWidth + 24)
                    width: implicitWidth
                    height: 26
                    radius: 4
                    anchors.horizontalCenter: parent.horizontalCenter

                    readonly property bool isBusy: reconnectOverlay.isConnecting

                    color: {
                        if (isBusy) return "#1F3A5C";
                        if (retryMouseArea.pressed) return "#1F56A3";
                        if (retryMouseArea.containsMouse) return "#3A4553";
                        return "#2C313A";
                    }

                    border.color: {
                        if (isBusy) return "#388BFD";
                        if (retryMouseArea.pressed || retryMouseArea.containsMouse) return "#58A6FF";
                        return "#484F58";
                    }
                    border.width: 1

                    scale: retryMouseArea.pressed && !isBusy ? 0.95 : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }
                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on border.color { ColorAnimation { duration: 120 } }

                    Row {
                        id: retryBtnContent
                        anchors.centerIn: parent
                        spacing: 6

                        Text {
                            text: "🔄"
                            font.pointSize: 8
                            visible: retryButton.isBusy
                            anchors.verticalCenter: parent.verticalCenter
                            rotation: reconnectOverlay.spinnerRotation
                        }

                        Text {
                            id: retryBtnText
                            text: retryButton.isBusy ? qsTr("Retrying...") : qsTr("Retry Now")
                            color: retryButton.isBusy ? "#79C0FF" : (retryMouseArea.containsMouse ? "#FFFFFF" : "#C9D1D9")
                            font.pointSize: 8
                            font.bold: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: retryMouseArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: retryButton.isBusy ? Qt.ArrowCursor : Qt.PointingHandCursor
                        enabled: reconnectOverlay.visible

                        onClicked: {
                            if (!retryButton.isBusy) {
                                root.manualRetryAttempt = Math.max(1, qmlAvPlayer.reconnectAttempt);
                                root.manualRetryPending = true;
                                resetManualRetryTimer.restart();
                                qmlAvPlayer.retry();
                            }
                        }
                        onDoubleClicked: {}
                    }
                }
            }
        }

        // Subtle Reconnecting Badge when preserving the last video frame
        Rectangle {
            id: reconnectingBadge
            visible: qmlAvPlayer.reconnecting && qmlAvPlayer.hasVideo
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.margins: 6
            height: reconnectingBadgeText.implicitHeight + 6
            width: Math.min(Math.max(0, parent.width - 12), reconnectingBadgeRow.implicitWidth + 14)
            radius: 4
            color: "#CC1A1D24"
            border.color: qmlAvPlayer.status === MediaPlayer.Loading ? "#388BFD" : "#E3B341"
            border.width: 1

            Row {
                id: reconnectingBadgeRow
                anchors.centerIn: parent
                spacing: 5
                width: Math.max(0, parent.width - 12)

                Rectangle {
                    id: reconnectingDot
                    width: 6
                    height: 6
                    radius: 3
                    color: qmlAvPlayer.status === MediaPlayer.Loading ? "#58A6FF" : "#F0883E"
                    anchors.verticalCenter: parent.verticalCenter

                    SequentialAnimation on opacity {
                        running: reconnectingBadge.visible
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.3; duration: 600 }
                        NumberAnimation { to: 1.0; duration: 600 }
                    }
                }

                Text {
                    id: reconnectingBadgeText
                    text: qmlAvPlayer.reconnectAttempt > 1
                          ? qsTr("Reconnecting (%1)...").arg(qmlAvPlayer.reconnectAttempt)
                          : qsTr("Reconnecting...")
                    color: qmlAvPlayer.status === MediaPlayer.Loading ? "#79C0FF" : "#F0883E"
                    font.pointSize: 8
                    font.bold: true
                    elide: Text.ElideRight
                    width: Math.max(0, parent.width - reconnectingDot.width - reconnectingBadgeRow.spacing)
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        // Camera Title Badge (Top-Left)
        Rectangle {
            id: titleBadge
            visible: root.cameraTitle.length > 0
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: 6
            implicitWidth: titleText.implicitWidth + 12
            height: titleText.implicitHeight + 6
            width: {
                var available = Math.max(0, parent.width - 12);
                if (diagnosticsLoader.active) {
                    var combined = Math.max(0, parent.width - 18);
                    available = Math.max(combined - Math.min(diagnosticsLoader.contentImplicitWidth, Math.floor(combined * 0.55)),
                                         Math.floor(combined * 0.45));
                }
                return Math.min(available, implicitWidth);
            }
            radius: 3
            color: "#80000000"

            Text {
                id: titleText
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 6
                width: Math.max(0, parent.width - 12)
                text: root.cameraTitle
                color: "#EEEEEE"
                font.pointSize: 9
                font.bold: true
                elide: Text.ElideRight
            }
        }

        // Stream Diagnostics HUD (Top-Right, lazily instantiated)
        Loader {
            id: diagnosticsLoader
            active: root.showDiagnostics && qmlAvPlayer.hasVideo
            readonly property real contentImplicitWidth: item ? item.implicitWidth : 0
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 6
            height: item ? item.implicitHeight : 0
            width: {
                var available = Math.max(0, parent.width - 12);
                if (titleBadge.visible) {
                    var combined = Math.max(0, parent.width - 18);
                    available = Math.max(0, combined - Math.min(titleBadge.implicitWidth, Math.floor(combined * 0.45)));
                }
                return Math.min(available, contentImplicitWidth);
            }

            sourceComponent: Rectangle {
                id: diagnosticsHud
                implicitWidth: diagText.implicitWidth + 12
                implicitHeight: diagText.implicitHeight + 6
                radius: 3
                color: "#99000000"
                border.color: "#444444"
                border.width: 1

                Text {
                    id: diagText
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 6
                    width: Math.max(0, parent.width - 12)
                    color: "#00FF66"
                    font.pointSize: 8
                    font.family: "Monospace"
                    elide: Text.ElideRight
                    text: {
                        var parts = [];
                        if (qmlAvPlayer.fps > 0) parts.push(qmlAvPlayer.fps.toFixed(1) + " FPS");
                        if (qmlAvPlayer.videoResolution) parts.push(qmlAvPlayer.videoResolution);
                        if (qmlAvPlayer.videoCodec) parts.push(qmlAvPlayer.videoCodec.toUpperCase());
                        if (qmlAvPlayer.isHWAccelerated) parts.push("[HW]");
                        if (qmlAvPlayer.bitrate > 0) parts.push(qmlAvPlayer.bitrate + " kbps");
                        return parts.join(" | ");
                    }
                }
            }
        }

        QmlAVPlayer {
            id: qmlAvPlayer

            autoLoad: false
            autoReconnect: typeof viewportSettings !== "undefined" ? viewportSettings.autoReconnect : true

            avOptions: {
                return Object.assignDefault({}, root.avOptions, layoutsCollectionSettings.toJSValue("defaultAVFormatOptions"));
            }

            onStatusChanged: {
                if (status !== MediaPlayer.Loading && !resetManualRetryTimer.running) {
                    root.manualRetryPending = false;
                }
                switch (status) {
                case MediaPlayer.NoMedia:
                    message.text = qsTr("No media");
                    break;
                case MediaPlayer.Loading:
                    message.text = qsTr("Connecting...");
                    break;
                case MediaPlayer.Loaded:
                    message.text = qsTr("Loaded");
                    break;
                case MediaPlayer.Buffering:
                    break;
                case MediaPlayer.Stalled:
                    message.text = qsTr("Stalled");
                    break;
                case MediaPlayer.Buffered:
                    break;
                case MediaPlayer.EndOfMedia:
                    message.text = qsTr("End of media");
                    break;
                case MediaPlayer.InvalidMedia:
                    message.text = qsTr("Connection error");
                    break;
                case MediaPlayer.UnknownStatus:
                    break;
                }
            }

            onBufferProgressChanged: {
                message.text = qsTr("Buffering %1%").arg(Math.round(bufferProgress * 100));
            }
        }
    }

    function play() { qmlAvPlayer.play(); }
    function retry() { qmlAvPlayer.retry(); }
    function stop() { qmlAvPlayer.stop(); }
}

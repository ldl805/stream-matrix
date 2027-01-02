import QtQml 2.12
import QtQuick 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.12
import QtQuick.Dialogs 1.3
import Qt.labs.settings 1.0
import StreamMatrix.Core 1.0
import StreamMatrix.Themes 1.0
import StreamMatrix.Utils 1.0

FocusScope {
    id: rootSideBar

    enum State {
        Compact,
        Popup,
        Expanded
    }

    implicitWidth: Context.config.fullScreen && state !== SideBar.Expanded ? 0 :
                   state === SideBar.Expanded ? container.implicitWidth : compactWidth
    implicitHeight: flickable.contentHeight

    property int state: SideBar.Compact
    property int currentViewportIndex: Utils.currentLayout() ? Utils.currentLayout().focusIndex : -1
    property var itemsStateCache: ({})
    readonly property bool isHiddenEdge: Context.config.fullScreen && state === SideBar.Compact

    // Constants
    readonly property real compactWidth: 48
    readonly property real expandedWidth: 230

    function hasFocusedTextInput() {
        var f = rootWindow.activeFocusItem;
        if (!f || f.selectedText === undefined) {
            return false;
        }
        var p = f;
        while (p) {
            if (p === rootSideBar) {
                return true;
            }
            p = p.parent;
        }
        return false;
    }

    onCurrentViewportIndexChanged: {
        if (rootSideBar.currentViewportIndex < 0  && state === SideBar.Popup) {
            rootSideBar.forceActiveFocus();
        }
    }
    Keys.onPressed: {
        if (event.key === Qt.Key_Escape && state === SideBar.Popup) {
            state = SideBar.Compact;
            event.accepted = true;
        } else {
            event.accepted = false;
        }
    }
    Component.onCompleted: {
        try {
            if (!sideBarSettings.itemsState.isEmpty()) {
                itemsStateCache = JSON.parse(sideBarSettings.itemsState);
            }
        } catch(err) {
            Utils.log_error(qsTr("Error reading configuration!"));
        }

        state = sideBarSettings.compact ? SideBar.Compact : SideBar.Expanded;

        rootSideBar.stateChanged.connect(() => {
            sideBarSettings.compact = (state !== SideBar.Expanded);
        });
    }

    function isItemCollapsed(name) {
        return name && !name.isEmpty() && itemsStateCache[name] && itemsStateCache[name].collapsed !== undefined
               ? itemsStateCache[name].collapsed
               : true;
    }

    function setItemCollapsed(name, collapsed) {
        if (name && !name.isEmpty()) {
            itemsStateCache[name] = { collapsed: collapsed };
            sideBarSettings.itemsState = JSON.stringify(itemsStateCache);
        }
    }

    Settings {
        id: sideBarSettings

        fileName: Context.config.fileName
        category: "SideBar"

        property bool compact: true

        // Items settings
        property string windowDivision
        property string itemsState

        // Update checker 24h cooldown & cached result
        property double lastUpdateCheck: 0
        property string cachedUpdateVersion: ""
        property string cachedUpdateUrl: ""
    }

    Item {
        id: container

        opacity: Context.config.fullScreen && rootSideBar.state === SideBar.Compact ? 0 : 1
        implicitWidth: rootSideBar.state === SideBar.Compact ? compactWidth : expandedWidth
        implicitHeight: rootSideBar.height
        x: rootWindowSettings.sidebarPosition === "left" ? 0 : (parent.width - width)
        y: 0

        Behavior on opacity {
            enabled: !Context.config.fullScreen || rootSideBar.state !== SideBar.Compact

            OpacityAnimator {
                duration: 1500
            }
        }

        Behavior on implicitWidth {
            PropertyAnimation {
                easing.type: Easing.InSine
                duration: 250
            }
        }

        Timer {
            id: delayOpenningTimer

            interval: 150

            onTriggered: {
                if (rootSideBar.state === SideBar.Compact) {
                    rootSideBar.state = SideBar.Popup
                    rootSideBar.forceActiveFocus();
                }
            }
        }
        Timer {
            id: delayAutoCollapseTimer

            interval: 1500

            onTriggered: {
                if (rootWindowSettings.sidebarAutoCollapse &&
                    rootSideBar.state === SideBar.Popup) {
                    if (rootSideBar.hasFocusedTextInput() || settingsDialog.visible || presetDeleteDialog.visible) {
                        restart();
                    } else {
                        rootSideBar.state = SideBar.Compact;
                    }
                }
            }
        }

        // Thin hover-only edge trigger when hidden in compact+fullscreen so video clicks/wheel pass through
        MouseArea {
            id: hiddenEdgeTrigger
            enabled: rootSideBar.isHiddenEdge
            visible: enabled
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            width: 6
            height: parent.height
            x: rootWindowSettings.sidebarPosition === "left" ? 0 : (parent.width - width)
            z: 2

            onContainsMouseChanged: {
                if (containsMouse) {
                    delayOpenningTimer.start();
                    delayAutoCollapseTimer.stop();
                } else {
                    delayOpenningTimer.stop();
                }
            }
            onWheel: wheel.accepted = false
        }

        MouseArea {
            enabled: !rootSideBar.isHiddenEdge
            hoverEnabled: true
            anchors.fill: parent

            onContainsMouseChanged: {
                if (containsMouse) {
                    delayOpenningTimer.start();
                    delayAutoCollapseTimer.stop();
                } else {
                    delayOpenningTimer.stop();
                    delayAutoCollapseTimer.start();
                }
            }

            Rectangle {
                id: containerBackground

                visible: container.opacity > 0
                color: rootWindow.palette.dark
                width: container.width
                height: container.height
            }

            Flickable {
                id: flickable

                visible: container.opacity > 0
                interactive: !rootSideBar.isHiddenEdge
                contentHeight: Math.max(parent.height, layout.implicitHeight + footer.implicitHeight + layout.verticalMargins * 2)
                anchors.fill: parent

                ColumnLayout {
                    id: layout

                    spacing: 0

                    width: parent.width

                    anchors.top: parent.top
                    anchors.topMargin: verticalMargins

                    readonly property real verticalMargins: 7

                    SideBarItem {
                        id: header

                        icon: "qrc:/images/menu.svg"
                        title: Qt.application.name

                        Layout.fillWidth: true

                        Frame {
                            id: headerVersionFrame
                            anchors.fill: parent

                            property string availableUpdate: ""
                            property string availableUpdateUrl: "https://github.com/ldl805/stream-matrix/releases/latest"
                            property var updateXhr: null
                            readonly property string allowedRepoPrefix: "https://github.com/ldl805/stream-matrix/"
                            readonly property string updateAssetUrl: "https://github.com/ldl805/stream-matrix/releases/latest/download/version.json"
                            readonly property string updateApiUrl: "https://api.github.com/repos/ldl805/stream-matrix/releases/latest"
                            readonly property double updateCheckIntervalMs: 24 * 60 * 60 * 1000

                            function applyUpdateData(data) {
                                if (!data || typeof data.tag_name !== "string") {
                                    return false;
                                }
                                var ver = data.tag_name.replace(/^v/i, "");
                                var url = (typeof data.html_url === "string" && data.html_url.indexOf(headerVersionFrame.allowedRepoPrefix) === 0)
                                    ? data.html_url
                                    : (headerVersionFrame.allowedRepoPrefix + "releases/latest");
                                sideBarSettings.lastUpdateCheck = Date.now();
                                sideBarSettings.cachedUpdateVersion = ver;
                                sideBarSettings.cachedUpdateUrl = url;
                                if (headerVersionFrame.isNewerVersion(data.tag_name, Qt.application.version)) {
                                    headerVersionFrame.availableUpdate = ver;
                                    headerVersionFrame.availableUpdateUrl = url;
                                } else {
                                    headerVersionFrame.availableUpdate = "";
                                }
                                return true;
                            }

                            function fetchUpdate(url, fallbackUrl) {
                                var xhr = new XMLHttpRequest();
                                headerVersionFrame.updateXhr = xhr;
                                xhr.open("GET", url);
                                xhr.setRequestHeader("Accept", "application/json");
                                xhr.onreadystatechange = function() {
                                    if (xhr.readyState === XMLHttpRequest.DONE) {
                                        headerVersionFrame.updateXhr = null;
                                        var ok = false;
                                        if (xhr.status === 200) {
                                            try {
                                                ok = headerVersionFrame.applyUpdateData(JSON.parse(xhr.responseText));
                                            } catch (e) {}
                                        }
                                        if (!ok && fallbackUrl) {
                                            headerVersionFrame.fetchUpdate(fallbackUrl, "");
                                        }
                                    }
                                };
                                xhr.send();
                            }

                            function escapeHtml(s) {
                                return String(s)
                                    .replace(/&/g, "&amp;")
                                    .replace(/</g, "&lt;")
                                    .replace(/>/g, "&gt;")
                                    .replace(/"/g, "&quot;")
                                    .replace(/'/g, "&#39;");
                            }

                            function isNewerVersion(latestTag, currentAppVer) {
                                var parse = function(s) {
                                    var token = String(s).trim().split(/\s+/)[0].replace(/^v/i, "").split("-")[0];
                                    return token.split(".").map(function(n) { return parseInt(n, 10) || 0; });
                                };
                                var a = parse(latestTag);
                                var b = parse(currentAppVer);
                                var len = Math.max(a.length, b.length);
                                for (var i = 0; i < len; ++i) {
                                    var av = i < a.length ? a[i] : 0;
                                    var bv = i < b.length ? b[i] : 0;
                                    if (av > bv) return true;
                                    if (av < bv) return false;
                                }
                                return false;
                            }

                            Component.onDestruction: {
                                if (headerVersionFrame.updateXhr) {
                                    headerVersionFrame.updateXhr.abort();
                                    headerVersionFrame.updateXhr = null;
                                }
                            }

                            Timer {
                                interval: 5000
                                running: true
                                repeat: false
                                onTriggered: {
                                    if (sideBarSettings.cachedUpdateVersion !== "" && headerVersionFrame.isNewerVersion(sideBarSettings.cachedUpdateVersion, Qt.application.version)) {
                                        headerVersionFrame.availableUpdate = sideBarSettings.cachedUpdateVersion;
                                        if (sideBarSettings.cachedUpdateUrl.indexOf(headerVersionFrame.allowedRepoPrefix) === 0) {
                                            headerVersionFrame.availableUpdateUrl = sideBarSettings.cachedUpdateUrl;
                                        } else {
                                            headerVersionFrame.availableUpdateUrl = headerVersionFrame.allowedRepoPrefix + "releases/latest";
                                        }
                                    }
                                    var now = Date.now();
                                    if (sideBarSettings.lastUpdateCheck > 0 && now >= sideBarSettings.lastUpdateCheck && (now - sideBarSettings.lastUpdateCheck) < headerVersionFrame.updateCheckIntervalMs) {
                                        return;
                                    }
                                    headerVersionFrame.fetchUpdate(headerVersionFrame.updateAssetUrl, headerVersionFrame.updateApiUrl);
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent

                                Text {
                                    text: {
                                        var escapedVer = headerVersionFrame.escapeHtml(Qt.application.version);
                                        var parts = escapedVer.split(/\s+/);
                                        var head = parts.shift();
                                        var tail = parts.length > 0 ? "<br />" + parts.join(" ") : "";
                                        var v = `<b style="font-size: ${rootWindow.font.pointSize * 1.4}pt;">v${head}</b>${tail}`;
                                        return `<a href="#" style="color: white; text-decoration: none;">${v}</a>`;
                                    }
                                    color: "white"
                                    textFormat: Text.RichText
                                    horizontalAlignment: Text.AlignHCenter

                                    Layout.fillWidth: true

                                    onLinkHovered: header.linkHovered(link)
                                    onLinkActivated: {
                                        toolTip.visible = true;
                                        Clipboard.setText(Qt.application.version);
                                    }

                                    ToolTip {
                                        id: toolTip

                                        delay: 0
                                        timeout: Compact.toolTipTimeout
                                        text: qsTr("Copied to clipboard")
                                    }
                                }

                                Text {
                                    visible: headerVersionFrame.availableUpdate !== ""
                                    text: `<a href="${headerVersionFrame.escapeHtml(headerVersionFrame.availableUpdateUrl)}" style="color: #7ab8ff; text-decoration: none;">${qsTr("Update available: v%1").arg(headerVersionFrame.escapeHtml(headerVersionFrame.availableUpdate))}</a>`
                                    font.pointSize: rootWindow.font.pointSize * 0.85
                                    textFormat: Text.RichText
                                    horizontalAlignment: Text.AlignHCenter

                                    Layout.fillWidth: true

                                    onLinkHovered: header.linkHovered(link)
                                    onLinkActivated: {
                                        if (link.indexOf(headerVersionFrame.allowedRepoPrefix) === 0) {
                                            Qt.openUrlExternally(link);
                                        }
                                    }
                                }

                                Text {
                                    text: "<a href=\"https://github.com/ldl805/stream-matrix\"><img src=\"qrc:/images/github.svg\" width=\"180\"></a>"
                                    color: "white"
                                    font.pointSize: rootWindow.font.pointSize * 1.05
                                    textFormat: Text.RichText
                                    horizontalAlignment: Text.AlignHCenter

                                    Layout.fillWidth: true

                                    onLinkHovered: header.linkHovered(link)
                                    onLinkActivated: Qt.openUrlExternally(link)
                                }

                                Button {
                                    text: rootWindowSettings.sidebarPosition === "left" ? qsTr("Move sidebar right ↦") : qsTr("↤ Move sidebar left")
                                    Layout.fillWidth: true
                                    onClicked: {
                                        rootWindowSettings.sidebarPosition = (rootWindowSettings.sidebarPosition === "left") ? "right" : "left";
                                    }
                                }
                            }
                        }

                        function linkHovered(link) {
                            if (link !== "") {
                                cursorShape.set(Qt.PointingHandCursor);
                            } else {
                                cursorShape.reset();
                            }
                        }
                    }

                    SideBarItem {
                        objectName: "tools"
                        icon: "qrc:/images/menu-tools.svg"
                        title: qsTr("Tools")

                        Layout.fillWidth: true

                        ColumnLayout {
                            anchors.fill: parent

                            GroupBox {
                                title: qsTr("Window division")
                                palette.windowText: "white"

                                // Disable controls when one of the viewports is in full-screen mode.
                                enabled: !(Utils.currentLayout() && Utils.currentLayout().fullScreenIndex >= 0)

                                Layout.fillWidth: true

                                GridLayout {
                                    columns: 2
                                    anchors.fill: parent

                                    ListModel {
                                        id: divisionModel

                                        ListElement {
                                            size: "1x1"
                                        }
                                        ListElement {
                                            size: "2x2"
                                        }
                                        ListElement {
                                            size: "3x3"
                                        }
                                        ListElement {
                                            size: "4x4"
                                        }

                                        Component.onCompleted: {
                                            fromJSValue(sideBarSettings.windowDivision);

                                            divisionModel.dataChanged.connect(() => {
                                                sideBarSettings.windowDivision = JSON.stringify(toJSValue());
                                            });
                                        }

                                        function fromJSValue(model) {
                                            var arr;

                                            try {
                                                if (model && !model.isEmpty()) {
                                                    arr = JSON.parse(model);
                                                }
                                            } catch(err) {
                                                Utils.log_error(qsTr("Error reading configuration!"));
                                            }

                                            if (arr instanceof Array) {
                                                for (var i = 0; i < arr.length; ++i) {
                                                    divisionModel.set(i, arr[i]);
                                                }
                                            }
                                        }

                                        function toJSValue() {
                                            var arr = [];
                                            for (var i = 0; i < divisionModel.count; ++i) {
                                                arr[i] = divisionModel.get(i)
                                            }
                                            return arr;
                                        }
                                    }

                                    Repeater {
                                        model: divisionModel
                                        delegate: Item {
                                            id: divisionItem

                                            implicitWidth: divisionTextField.implicitWidth
                                            implicitHeight: divisionTextField.implicitHeight

                                            Layout.fillWidth: true

                                            Keys.onEscapePressed: {
                                                event.accepted = divisionTextField.visible;
                                                divisionTextField.cancel();
                                            }
                                            Keys.onPressed: {
                                                if (event.key === Qt.Key_F2) {
                                                    divisionTextField.edit();
                                                }
                                            }

                                            Button {
                                                text: size
                                                highlighted: Utils.currentModel() ? Utils.currentModel().size === str2size(size) : false
                                                anchors.fill: parent

                                                onClicked: {
                                                    var m = Utils.currentModel();
                                                    var s = str2size(size);
                                                    if (m && s) {
                                                        m.size = s;
                                                    }
                                                }
                                                onPressAndHold: divisionTextField.edit()

                                                ToolTip.delay: Compact.toolTipDelay
                                                ToolTip.timeout: Compact.toolTipTimeout
                                                ToolTip.visible: hovered
                                                ToolTip.text: qsTr("Press and hold to enter edit mode")
                                            }

                                            TextField {
                                                id: divisionTextField

                                                visible: false
                                                anchors.fill: parent
                                                horizontalAlignment: TextInput.AlignHCenter
                                                selectByMouse: true

                                                onEditingFinished: {
                                                    visible = false;
                                                    if(str2size(text)) {
                                                        size = text;
                                                    }
                                                }

                                                function edit() {
                                                    text = size;
                                                    visible = true;
                                                    forceActiveFocus();
                                                }

                                                function cancel() {
                                                    text = size;
                                                    visible = false;
                                                }
                                            }

                                            function escapeRegExp(s) {
                                                return String(s).replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
                                            }

                                            function str2size(str) {
                                                var separatorTr = escapeRegExp(qsTr("x"));
                                                var regexp = new RegExp("^[1-9](?:x|%1)[1-9]$".arg(separatorTr));
                                                if (regexp.test(str)) {
                                                    var size = str.split(new RegExp("(?:x|%1)".arg(separatorTr)));
                                                    return Qt.size(parseInt(size[0], 10), parseInt(size[1], 10));
                                                }

                                                return null;
                                            }
                                        }
                                    }
                                }
                            }

                            GroupBox {
                                title: qsTr("Geometry")
                                palette.windowText: "white"

                                Layout.fillWidth: true

                                GridLayout {
                                    id: geometryLayout

                                    columns: 2
                                    anchors.fill: parent

                                    Button {
                                        text: "16:9"
                                        highlighted: Utils.currentModel() ? Utils.currentModel().aspectRatio === Qt.size(16, 9) : false

                                        Layout.fillWidth: true

                                        onClicked: {
                                            var m = Utils.currentModel();
                                            if (m) {
                                                m.aspectRatio = Qt.size(16, 9);
                                                setRootWindowRatio(m.aspectRatio);
                                            }
                                        }
                                    }
                                    Button {
                                        text: "4:3"
                                        highlighted: Utils.currentModel() ? Utils.currentModel().aspectRatio === Qt.size(4, 3) : false

                                        Layout.fillWidth: true

                                        onClicked: {
                                            var m = Utils.currentModel();
                                            if (m) {
                                                m.aspectRatio = Qt.size(4, 3);
                                                setRootWindowRatio(m.aspectRatio);
                                            }
                                        }
                                    }
                                    Button {
                                        text: qsTr("Full Screen")
                                        highlighted: Context.config.fullScreen

                                        Layout.columnSpan: 2
                                        Layout.fillWidth: true

                                        onClicked: Context.config.fullScreen = !Context.config.fullScreen
                                    }
                                }
                            }

                            GroupBox {
                                title: qsTr("Other")
                                palette.windowText: "white"

                                Layout.fillWidth: true

                                RowLayout {
                                    anchors.fill: parent

                                    Button {
                                        text: qsTr("Merging cells")
                                        enabled: Utils.currentLayout() ? Utils.currentLayout().mergeCells(true) : false

                                        Layout.fillWidth: true

                                        onClicked: {
                                            var l = Utils.currentLayout();
                                            if (l) {
                                                l.mergeCells();
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    SideBarItem {
                        objectName: "viewport"
                        icon: "qrc:/images/menu-viewport.svg"
                        title: qsTr("Viewport%1").arg(currentViewportIndex >= 0 ? qsTr(" #%1").arg(currentViewportIndex + 1) : "")

                        Layout.fillWidth: true

                        Frame {
                            id: viewportFrame

                            hoverEnabled: true
                            anchors.fill: parent

                            ToolTip {
                                visible: !viewportLayout.enabled && viewportFrame.hovered
                                text: qsTr("Select viewport!")
                                anchors.centerIn: parent
                            }

                            ColumnLayout {
                                id: viewportLayout

                                readonly property var currentItem: (rootSideBar.currentViewportIndex >= 0 && Utils.currentModel())
                                                                   ? Utils.currentModel().get(rootSideBar.currentViewportIndex)
                                                                   : null

                                // Enabled only when any of the viewports are active.
                                enabled: currentItem !== null
                                anchors.fill: parent

                                function getOptionsString(options) {
                                    var merged = Object.assignDefault({}, options || {}, layoutsCollectionSettings.toJSValue("defaultAVFormatOptions"));
                                    return Utils.stringifyOptions(merged);
                                }

                                function syncFields(force) {
                                    var item = currentItem;
                                    if (!cameraNameField.dirty || force) {
                                        cameraNameField.text = item ? (item.name || "") : "";
                                    }
                                    if (!mainUrlField.dirty || force) {
                                        mainUrlField.text = item ? (item.url || "") : "";
                                    }
                                    if (!subUrlField.dirty || force) {
                                        subUrlField.text = item ? (item.subUrl || "") : "";
                                    }
                                    if (!avOptionsField.dirty || force) {
                                        avOptionsField.text = item ? getOptionsString(item.avFormatOptions) : "";
                                    }
                                }

                                onCurrentItemChanged: {
                                    cameraNameField.commit();
                                    mainUrlField.commit();
                                    subUrlField.commit();
                                    avOptionsField.commit();
                                    syncFields(true);
                                }
                                Component.onCompleted: syncFields(true)

                                Connections {
                                    target: viewportLayout.currentItem
                                    ignoreUnknownSignals: true
                                    function onNameChanged() { viewportLayout.syncFields(false); }
                                    function onUrlChanged() { viewportLayout.syncFields(false); }
                                    function onSubUrlChanged() { viewportLayout.syncFields(false); }
                                    function onAvFormatOptionsChanged() { viewportLayout.syncFields(false); }
                                }

                                Connections {
                                    target: layoutsCollectionSettings
                                    function onDefaultAVFormatOptionsChanged() { viewportLayout.syncFields(false); }
                                }

                                TextField {
                                    id: cameraNameField
                                    placeholderText: qsTr("Camera Name (e.g. Front Gate)")
                                    selectByMouse: true

                                    property var editTarget: null
                                    property bool dirty: false

                                    Layout.fillWidth: true

                                    onTextEdited: {
                                        if (!editTarget) editTarget = viewportLayout.currentItem;
                                        dirty = true;
                                    }
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            editTarget = viewportLayout.currentItem;
                                        } else if (dirty) {
                                            commit();
                                        }
                                    }
                                    onEditingFinished: commit()

                                    function commit() {
                                        if (!dirty || !editTarget) {
                                            dirty = false;
                                            editTarget = activeFocus ? viewportLayout.currentItem : null;
                                            return;
                                        }
                                        var target = editTarget;
                                        var value = text;
                                        dirty = false;
                                        editTarget = activeFocus ? viewportLayout.currentItem : null;
                                        target.name = value;
                                    }
                                }

                                TextField {
                                    id: mainUrlField
                                    placeholderText: qsTr("Main Stream URL (RTSP/RTMP/HTTP)")
                                    selectByMouse: true

                                    property var editTarget: null
                                    property bool dirty: false

                                    Layout.fillWidth: true

                                    onTextEdited: {
                                        if (!editTarget) editTarget = viewportLayout.currentItem;
                                        dirty = true;
                                    }
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            editTarget = viewportLayout.currentItem;
                                        } else if (dirty) {
                                            commit();
                                        }
                                    }
                                    onEditingFinished: commit()

                                    function commit() {
                                        if (!dirty || !editTarget) {
                                            dirty = false;
                                            editTarget = activeFocus ? viewportLayout.currentItem : null;
                                            return;
                                        }
                                        var target = editTarget;
                                        var value = text;
                                        dirty = false;
                                        editTarget = activeFocus ? viewportLayout.currentItem : null;
                                        target.url = value;
                                    }
                                }

                                TextField {
                                    id: subUrlField
                                    placeholderText: qsTr("Sub-Stream URL (Low Res)")
                                    selectByMouse: true

                                    property var editTarget: null
                                    property bool dirty: false

                                    Layout.fillWidth: true

                                    onTextEdited: {
                                        if (!editTarget) editTarget = viewportLayout.currentItem;
                                        dirty = true;
                                    }
                                    onActiveFocusChanged: {
                                        if (activeFocus) {
                                            editTarget = viewportLayout.currentItem;
                                        } else if (dirty) {
                                            commit();
                                        }
                                    }
                                    onEditingFinished: commit()

                                    function commit() {
                                        if (!dirty || !editTarget) {
                                            dirty = false;
                                            editTarget = activeFocus ? viewportLayout.currentItem : null;
                                            return;
                                        }
                                        var target = editTarget;
                                        var value = text;
                                        dirty = false;
                                        editTarget = activeFocus ? viewportLayout.currentItem : null;
                                        target.subUrl = value;
                                    }
                                }

                                Button {
                                    text: qsTr("Mute")
                                    enabled: {
                                        var l = Utils.currentLayout();
                                        var vp = (l && currentViewportIndex >= 0) ? l.get(currentViewportIndex) : null;
                                        return vp ? vp.hasAudio : false;
                                    }
                                    highlighted: {
                                        var m = Utils.currentModel();
                                        var l = Utils.currentLayout();
                                        var item = (m && currentViewportIndex >= 0) ? m.get(currentViewportIndex) : null;
                                        var isUnmuted = (item && item.volume > 0) ||
                                                        (viewportSettings.unmuteWhenFullScreen && l && currentViewportIndex >= 0 && l.fullScreenIndex === currentViewportIndex);
                                        return !isUnmuted;
                                    }

                                    Layout.fillWidth: true

                                    onClicked: {
                                        var m = Utils.currentModel();
                                        var item = (m && currentViewportIndex >= 0) ? m.get(currentViewportIndex) : null;
                                        if (item) {
                                            item.volume = item.volume > 0 ? 0 : 1;
                                        }
                                    }
                                }


                                ColumnLayout {
                                    Layout.fillWidth: true

                                    Text {
                                        text: qsTr("FFmpeg options")
                                        color: "white"
                                        font.pointSize: rootWindow.font.pointSize * 1.05
                                    }

                                    TextField {
                                        id: avOptionsField
                                        selectByMouse: true

                                        property var editTarget: null
                                        property bool dirty: false

                                        Layout.fillWidth: true

                                        onTextEdited: {
                                            if (!editTarget) editTarget = viewportLayout.currentItem;
                                            dirty = true;
                                        }
                                        onActiveFocusChanged: {
                                            if (activeFocus) {
                                                editTarget = viewportLayout.currentItem;
                                            } else if (dirty) {
                                                commit();
                                            }
                                        }
                                        onEditingFinished: commit()

                                        function commit() {
                                            if (!dirty || !editTarget) {
                                                dirty = false;
                                                editTarget = activeFocus ? viewportLayout.currentItem : null;
                                                return;
                                            }
                                            var options = Utils.parseOptions(text);
                                            var defaultAVFormatOptions = layoutsCollectionSettings.toJSValue("defaultAVFormatOptions");
                                            var optKeys = Object.keys(options);
                                            var defKeys = Object.keys(defaultAVFormatOptions);
                                            var isDefault = optKeys.length === defKeys.length;
                                            if (isDefault) {
                                                for (var i = 0; i < optKeys.length; ++i) {
                                                    var key = optKeys[i];
                                                    if (!Object.prototype.hasOwnProperty.call(defaultAVFormatOptions, key) ||
                                                        String(defaultAVFormatOptions[key]) !== String(options[key])) {
                                                        isDefault = false;
                                                        break;
                                                    }
                                                }
                                            }
                                            var target = editTarget;
                                            dirty = false;
                                            editTarget = activeFocus ? viewportLayout.currentItem : null;
                                            target.avFormatOptions = isDefault ? ({}) : options;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    SideBarItem {
                        objectName: "presets"
                        icon: "qrc:/images/menu-presets.svg"
                        title: qsTr("Presets")

                        Layout.fillWidth: true

                        Frame {
                            anchors.fill: parent

                            GridLayout {
                                columns: 4
                                anchors.fill: parent

                                Repeater {
                                    model: layoutsCollectionModel.count
                                    delegate: Button {
                                        text: deleteMode ? "➖" : index + 1
                                        highlighted: stackLayout.currentIndex === index

                                        property bool deleteMode: false

                                        Keys.onEscapePressed: {
                                            event.accepted = deleteMode;
                                            deleteMode = false;
                                        }
                                        Keys.onDeletePressed: {
                                            if (layoutsCollectionModel.count > 1) {
                                                deleteMode = true;
                                            }
                                        }

                                        Connections {
                                            target: layoutsCollectionModel
                                            function onCountChanged() {
                                                if (layoutsCollectionModel.count <= 1) {
                                                    deleteMode = false;
                                                }
                                            }
                                        }

                                        Layout.fillWidth: true

                                        onClicked: {
                                            if (deleteMode) {
                                                if (layoutsCollectionModel.count > 1) {
                                                    presetDeleteDialog.index = index;
                                                    presetDeleteDialog.open();
                                                } else {
                                                    deleteMode = false;
                                                }
                                            } else {
                                                stackLayout.currentIndex = index;
                                            }
                                        }
                                        onPressAndHold: {
                                            if (layoutsCollectionModel.count > 1) {
                                                deleteMode = !deleteMode;
                                            }
                                        }

                                        ToolTip.delay: Compact.toolTipDelay
                                        ToolTip.timeout: Compact.toolTipTimeout
                                        ToolTip.visible: hovered
                                        ToolTip.text: deleteMode ? qsTr("Press and hold to exit delete mode") : qsTr("Press and hold to enter delete mode")
                                    }
                                }

                                Button {
                                    id: addButton

                                    text: "➕"

                                    Layout.fillWidth: true

                                    onClicked: layoutsCollectionModel.append().size = Qt.size(3, 3)
                                }
                            }
                        }

                        MessageDialog {
                            id: presetDeleteDialog

                            title: qsTr("Are you sure?")
                            icon: StandardIcon.Question
                            text: qsTr("Are you sure you want to delete preset #%1?").arg(index + 1)
                            informativeText: qsTr("It's an irreversible procedure. Be careful!")
                            standardButtons: MessageDialog.Yes | MessageDialog.No

                            property int index: -1

                            onYes: {
                                if (layoutsCollectionModel.count > 1 && index >= 0 && index < layoutsCollectionModel.count) {
                                    layoutsCollectionModel.remove(index);
                                }
                                index = -1;
                            }
                        }
                    }
                    SideBarItem {
                        icon: "qrc:/images/menu-settings.svg"
                        title: qsTr("Settings")

                        Layout.fillWidth: true

                        onClicked: settingsDialog.open()
                    }
                    SideBarItem {
                        icon: "qrc:/images/menu-collapse.svg"
                        title: qsTr("Exit")

                        Layout.fillWidth: true

                        onClicked: Qt.quit()
                    }
                }

                SideBarItem {
                    id: footer

                    icon: "qrc:/images/menu-collapse.svg"
                    mirrorIcon: rootSideBar.state !== SideBar.Expanded ^ mirrored
                    title: rootSideBar.state !== SideBar.Expanded ? qsTr("Expand") : qsTr("Collapse")
                    width: parent.width
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: layout.verticalMargins

                    onClicked: {
                        if (rootSideBar.state !== SideBar.Expanded) {
                            rootSideBar.state = SideBar.Expanded
                        } else {
                            rootSideBar.state = SideBar.Compact
                        }
                    }
                }
            }
        }
    }

    function setRootWindowRatio(ratio) {
        var m = Utils.currentModel();
        if (!m || !ratio || ratio.width <= 0 || ratio.height <= 0 || m.size.width <= 0 || m.size.height <= 0) {
            return;
        }
        var horzRatio = m.size.width * ratio.width;
        var vertRatio = m.size.height * ratio.height;
        var pixels = Math.round((rootWindow.width - rootSideBar.width) / horzRatio);

        if (!Context.config.fullScreen && horzRatio > 0 && pixels > 0) {
            rootWindow.width = horzRatio * pixels + rootSideBar.width;
            rootWindow.height = vertRatio * pixels;
        }
    }
}

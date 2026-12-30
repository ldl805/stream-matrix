import QtQml 2.12
import QtQuick 2.12
import QtQuick.Layouts 1.12
import QtMultimedia 5.12
import StreamMatrix.Core 1.0
import StreamMatrix.Utils 1.0
import StreamMatrix.Models 1.0

FocusScope {
    id: root

    property var size: (model && model.size) ? model.size : Qt.size(0, 0)
    property var model: null
    property string color: "black"

    readonly property alias fullScreenIndex: d.fullScreenIndex
    readonly property alias focusIndex: d.focusIndex
    readonly property alias activeFocusIndex: d.activeFocusIndex
    readonly property alias pressAndHoldIndex: d.pressAndHoldIndex
    readonly property alias multiselect: d.multiselect

    onVisibleChanged: d.selectionReset()

    QtObject {
        id: d

        property real layoutRatio: (model && model.size.width > 0 && model.size.height > 0 && model.aspectRatio.width > 0 && model.aspectRatio.height > 0)
                                   ? (model.aspectRatio.width * model.size.width) / (model.aspectRatio.height * model.size.height)
                                   : (16 / 9);
        property int fullScreenIndex: -1
        property int focusIndex: -1
        property int activeFocusIndex: -1
        property int pressAndHoldIndex: -1
        property int selectionIndex1: focusIndex
        property int selectionIndex2: focusIndex
        property bool multiselect: selectionIndex2 != selectionIndex1
        property int keyModifiers: 0

        onLayoutRatioChanged: selectionReset()
        onSelectionIndex1Changed: selectionReset()

        function columnFromIndex(index) {
            return root.size.width > 0 ? (index % root.size.width) : 0;
        }

        function rowFromIndex(index) {
            return root.size.width > 0 ? Math.floor(index / root.size.width) : 0;
        }

        function indexFromAddress(column, row) {
            return root.size.width > 0 ? (row * root.size.width + column) : -1;
        }

        function selectionTop() {
            var top1 = rowFromIndex(selectionIndex1);
            var top2 = rowFromIndex(selectionIndex2);

            return Math.min(top1, top2);
        }

        function selectionRight() {
            var item1 = root.get(selectionIndex1);
            var item2 = root.get(selectionIndex2);
            var right1 = columnFromIndex(selectionIndex1);
            var right2 = columnFromIndex(selectionIndex2);

            if (item1 !== undefined && item1 !== null) {
                right1 += item1.columnSpan;
            }
            if (item2 !== undefined && item2 !== null) {
                right2 += item2.columnSpan;
            }

            return Math.max(right1, right2);
        }

        function selectionBottom() {
            var item1 = root.get(selectionIndex1);
            var item2 = root.get(selectionIndex2);
            var bottom1 = rowFromIndex(selectionIndex1);
            var bottom2 = rowFromIndex(selectionIndex2);

            if (item1 !== undefined && item1 !== null) {
                bottom1 += item1.rowSpan;
            }
            if (item2 !== undefined && item2 !== null) {
                bottom2 += item2.rowSpan;
            }

            return Math.max(bottom1, bottom2);
        }

        function selectionLeft() {
            var left1 = columnFromIndex(selectionIndex1);
            var left2 = columnFromIndex(selectionIndex2);

            return Math.min(left1, left2);
        }

        function selectionWidth() {
            return selectionRight() - selectionLeft();
        }

        function selectionHeight() {
            return selectionBottom() - selectionTop();
        }

        function selectionContains(index) {
            var column = columnFromIndex(index);
            var row = rowFromIndex(index);
            var item = get(index);

            if (item !== undefined && item !== null && item.visible &&
                    column >= selectionLeft() && column < selectionRight() &&
                    row >= selectionTop() && row < selectionBottom()) {
                return true;
            }

            return false;
        }

        function selectionReset() {
            selectionIndex2 = selectionIndex1;
        }
    }

    Rectangle {
        color: root.color
        anchors.fill: parent
    }

    GridLayout {
        id: layout

        width: (root.height > 0 && root.width / root.height <= d.layoutRatio) ? root.width : root.height * d.layoutRatio;
        height: (root.height > 0 && root.width / root.height < d.layoutRatio) ? root.width / d.layoutRatio : root.height;
        columns: Math.max(1, root.size.width)
        rows: Math.max(1, root.size.height)
        columnSpacing: 0
        rowSpacing: 0
        anchors.centerIn: parent

        Repeater {
            id: repeater

            model: root.model

            onCountChanged: {
                if (d.fullScreenIndex >= count) {
                    d.fullScreenIndex = -1;
                }
                if (d.focusIndex >= 0) {
                    if (count === 1) {
                        d.focusIndex = 0;
                    } else if (d.focusIndex >= count) {
                        d.focusIndex = -1;
                    }
                } else if (count === 1) {
                    d.focusIndex = 0;
                }
                if (d.activeFocusIndex >= 0) {
                    d.activeFocusIndex = -1;
                }
                if (d.pressAndHoldIndex >= 0) {
                    d.pressAndHoldIndex = -1;
                }
            }

            delegate: Item {
                id: container

                implicitWidth: root.size.width > 0 ? (layout.width / root.size.width) * Math.max(viewport.columnSpan, 0) : 0
                implicitHeight: root.size.height > 0 ? (layout.height / root.size.height) * Math.max(viewport.rowSpan, 0) : 0
                visible: root.visible && ((model.visible === ViewportsLayoutItem.Visible) ? true : false)

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.columnSpan: Math.max(viewport.columnSpan, 1);
                Layout.rowSpan: Math.max(viewport.rowSpan, 1);

                Item {
                    id: viewport

                    x: 0
                    y: 0
                    width: parent.width
                    height: parent.height
                    activeFocusOnTab: d.fullScreenIndex < 0 || d.fullScreenIndex === model.index

                    property int cursorColumnOffset: 0
                    property int cursorRowOffset: 0
                    property bool fullScreen: false
                    readonly property bool expandable: root.size.width > 1 || root.size.height > 1
                    
                    // Zoom properties
                    property real zoomScale: 1.0
                    property real panX: 0
                    property real panY: 0
                    property bool draggingPan: false
                    readonly property bool zoomEnabled: fullScreen || (root.size.width === 1 && root.size.height === 1)

                    readonly property alias selected: d2.selected

                    readonly property alias url: d2.url
                    readonly property alias column: d2.column
                    readonly property alias row: d2.row
                    readonly property alias columnSpan: d2.columnSpan
                    readonly property alias rowSpan: d2.rowSpan
                    readonly property alias volume: d2.volume
                    readonly property alias avFormatOptions: d2.avFormatOptions

                    readonly property alias topIndex: d2.topIndex
                    readonly property alias rightIndex: d2.rightIndex
                    readonly property alias bottomIndex: d2.bottomIndex
                    readonly property alias leftIndex: d2.leftIndex

                    readonly property alias hasAudio: player.hasAudio

                    states: [
                        State {
                            name: "fullScreen"
                            when: viewport.fullScreen

                            PropertyChanges {
                                target: viewport
                                // HACK: Depend on layout/container geometry and root size so
                                // mapToItem(root, 0, 0) recalculates whenever the grid shifts or resizes.
                                x: (container.width && root.width && !isNaN(layout.x + container.x)) ? -container.mapToItem(root, 0, 0).x : 0
                                y: (container.height && root.height && !isNaN(layout.y + container.y)) ? -container.mapToItem(root, 0, 0).y : 0
                                width: root.width
                                height: root.height
                            }
                            PropertyChanges {
                                target: viewport.parent
                                z: 1
                            }
                        }
                    ]

                    transitions: [
                        Transition {
                            ParallelAnimation {
                                PropertyAnimation {
                                    properties: "x, y, z, width, height"
                                    easing.type: Easing.Linear
                                    duration: 250
                                }
                            }
                        }
                    ]

                    onVisibleChanged: {
                        fullScreen = false;
                        resetZoom();
                    }
                    onFullScreenChanged: {
                        d2.setCurrentIndex("fullScreenIndex", fullScreen)
                        if (!fullScreen) {
                            resetZoom();
                        }
                    }
                    onZoomEnabledChanged: {
                        if (!zoomEnabled) {
                            resetZoom();
                        }
                    }
                    onFocusChanged: {
                        d2.setCurrentIndex("focusIndex", focus);
                        d2.setCurrentIndex("pressAndHoldIndex", false);
                        fullScreen = false;
                    }
                    onActiveFocusChanged: d2.setCurrentIndex("activeFocusIndex", activeFocus)
                    onSelectedChanged: {
                        if (!selected) {
                            cursorColumnOffset = 0;
                            cursorRowOffset = 0;
                        }
                    }

                    onWidthChanged: clampPan()
                    onHeightChanged: clampPan()

                    function clampPan() {
                        if (zoomScale <= 1.0) {
                            panX = 0;
                            panY = 0;
                            return;
                        }
                        var vw = Math.max(0, viewport.width - 2);
                        var vh = Math.max(0, viewport.height - 2);
                        var minPanX = vw - (vw * zoomScale);
                        var minPanY = vh - (vh * zoomScale);
                        panX = Number(panX).clamp(minPanX, 0);
                        panY = Number(panY).clamp(minPanY, 0);
                    }

                    function resetZoom() {
                        draggingPan = false;
                        zoomScale = 1.0;
                        panX = 0;
                        panY = 0;
                    }

                    Keys.onPressed: {
                        d.keyModifiers = event.modifiers;
                        var fullScreenKey = qsTr("F", "Shortcut");
                        var handled = false;
                        if (event.modifiers === Qt.NoModifier &&
                            (event.text.toUpperCase() === "F" ||
                             event.text.toUpperCase() === fullScreenKey.toUpperCase())) {
                            fullScreen = expandable ? !fullScreen : false;
                            d.selectionReset();
                            handled = true;
                        }

                        function keyNavigationHandler(keyNavigationCallback) {
                            if (!fullScreen) {
                                if (d.activeFocusIndex >= 0 && d.keyModifiers & Qt.ShiftModifier) {
                                    var nextSel = keyNavigationCallback(d.selectionIndex2);
                                    if (nextSel >= 0 && root.get(nextSel)) {
                                        d.selectionIndex2 = nextSel;
                                    }
                                } else {
                                    var target = root.get(keyNavigationCallback(model.index));
                                    if (target) {
                                        target.forceActiveFocus();
                                    }
                                }
                            }
                        }

                        switch (event.key) {
                        case Qt.Key_Escape:
                            focus = false;
                            fullScreen = false;
                            handled = true;
                            break;
                        case Qt.Key_Up:
                            function keyUpCallback(index) {
                                var cur = root.get(index);
                                if (!cur) return index;
                                var topIndex = cur.topIndex;
                                var target = root.get(topIndex);

                                if (topIndex !== index && target) {
                                    target.cursorColumnOffset =
                                            d.columnFromIndex(index) + cur.cursorColumnOffset - d.columnFromIndex(topIndex);
                                } else {
                                    cur.cursorRowOffset = Math.max(cur.cursorRowOffset - 1, 0);
                                }

                                return topIndex;
                            }

                            keyNavigationHandler(keyUpCallback);
                            handled = true;
                            break;
                        case Qt.Key_Down:
                            function keyDownCallback(index) {
                                var cur = root.get(index);
                                if (!cur) return index;
                                var bottomIndex = cur.bottomIndex;
                                var target = root.get(bottomIndex);

                                if (bottomIndex !== index && target) {
                                    target.cursorColumnOffset =
                                            d.columnFromIndex(index) + cur.cursorColumnOffset - d.columnFromIndex(bottomIndex);
                                } else {
                                    cur.cursorRowOffset = Math.min(cur.cursorRowOffset + 1, cur.rowSpan - 1);
                                }

                                return bottomIndex;
                            }

                            keyNavigationHandler(keyDownCallback);
                            handled = true;
                            break;
                        case Qt.Key_Right:
                            function keyRightCallback(index) {
                                var cur = root.get(index);
                                if (!cur) return index;
                                var rightIndex = cur.rightIndex;
                                var target = root.get(rightIndex);

                                if (rightIndex !== index && target) {
                                    target.cursorRowOffset =
                                            d.rowFromIndex(index) + cur.cursorRowOffset - d.rowFromIndex(rightIndex);
                                } else {
                                    cur.cursorColumnOffset = Math.min(cur.cursorColumnOffset + 1, cur.columnSpan - 1);
                                }

                                return rightIndex;
                            }

                            keyNavigationHandler(keyRightCallback);
                            handled = true;
                            break;
                        case Qt.Key_Left:
                            function keyLeftCallback(index) {
                                var cur = root.get(index);
                                if (!cur) return index;
                                var leftIndex = cur.leftIndex;
                                var target = root.get(leftIndex);

                                if (leftIndex !== index && target) {
                                    target.cursorRowOffset =
                                            d.rowFromIndex(index) + cur.cursorRowOffset - d.rowFromIndex(leftIndex);
                                } else {
                                    cur.cursorColumnOffset = Math.max(cur.cursorColumnOffset - 1, 0);
                                }

                                return leftIndex;
                            }

                            keyNavigationHandler(keyLeftCallback);
                            handled = true;
                            break;
                        }

                        event.accepted = handled;
                    }

                    QtObject {
                        id: d2

                        property bool selected: d.selectionContains(model.index)

                        property string name: model.name ? model.name : ""
                        property url url: model.url ? model.url : ""
                        property url subUrl: model.subUrl ? model.subUrl : ""
                        property url activeSource: (viewport.fullScreen || (root.size.width === 1 && root.size.height === 1) || String(subUrl).length === 0) ? url : subUrl

                        property int column: d.columnFromIndex(model.index)
                        property int row: d.rowFromIndex(model.index)
                        property int columnSpan: model.columnSpan
                        property int rowSpan: model.rowSpan
                        property real volume: model.volume
                        property var avFormatOptions: model.avFormatOptions

                        property int topIndex: spanningIndex(viewport.column + viewport.cursorColumnOffset,
                                                             Number(viewport.row - 1).clamp(0, root.size.height - 1))

                        property int bottomIndex: spanningIndex(viewport.column + viewport.cursorColumnOffset,
                                                                Number(viewport.row + viewport.rowSpan).clamp(0, root.size.height - 1))

                        property int rightIndex: spanningIndex(Utils.ifLeftToRight(
                                                               Number(viewport.column + viewport.columnSpan).clamp(0, root.size.width - 1),
                                                               Number(viewport.column - 1).clamp(0, root.size.width - 1)),
                                                               viewport.row + viewport.cursorRowOffset)

                        property int leftIndex: spanningIndex(Utils.ifLeftToRight(
                                                              Number(viewport.column - 1).clamp(0, root.size.width - 1),
                                                              Number(viewport.column + viewport.columnSpan).clamp(0, root.size.width - 1)),
                                                              viewport.row + viewport.cursorRowOffset)

                        function setCurrentIndex(key, current) {
                            if (current === true) {
                                d[key] = model.index;
                            } else if (d[key] === model.index) {
                                d[key] = -1;
                            }
                        }

                        function spanningIndex(column, row) {
                            var idx = d.indexFromAddress(column, row);

                            if (idx !== model.index && root.model) {
                                var spanningModelItem = root.model.get(idx);

                                if (spanningModelItem && spanningModelItem.visible === ViewportsLayoutItem.Hidden) {
                                    idx = d.indexFromAddress(d.columnFromIndex(idx) + spanningModelItem.columnSpan,
                                                             d.rowFromIndex(idx) + spanningModelItem.rowSpan);
                                }
                            }

                            return idx;
                        }
                    }

                    MouseArea {
                        anchors.fill: parent

                        property real panStartMouseX: 0
                        property real panStartMouseY: 0
                        property real panStartX: 0
                        property real panStartY: 0

                        // Enable wheel events for zooming
                        acceptedButtons: Qt.LeftButton
                        cursorShape: (viewport.zoomEnabled && viewport.zoomScale > 1.0)
                                     ? (viewport.draggingPan ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
                                     : Qt.ArrowCursor

                        onPressed: {
                            d.keyModifiers = mouse.modifiers;
                            if (viewport.zoomEnabled && viewport.zoomScale > 1.0 && !(mouse.modifiers & Qt.ShiftModifier)) {
                                viewport.forceActiveFocus();
                                d.selectionReset();
                                viewport.draggingPan = true;
                                panStartMouseX = mouse.x;
                                panStartMouseY = mouse.y;
                                panStartX = viewport.panX;
                                panStartY = viewport.panY;
                            } else if (d.activeFocusIndex >= 0 && d.keyModifiers & Qt.ShiftModifier) {
                                d.selectionIndex2 = model.index;
                            } else {
                                viewport.forceActiveFocus();
                                d.selectionReset();
                            }
                        }
                        onPositionChanged: {
                            d.keyModifiers = mouse.modifiers;
                            if (viewport.draggingPan && viewport.zoomEnabled && viewport.zoomScale > 1.0) {
                                viewport.panX = panStartX + (mouse.x - panStartMouseX);
                                viewport.panY = panStartY + (mouse.y - panStartMouseY);
                                viewport.clampPan();
                            } else {
                                mouseMoveHandler();
                            }
                        }
                        onReleased: {
                            d.keyModifiers = mouse.modifiers;
                            viewport.draggingPan = false;
                        }
                        onCanceled: viewport.draggingPan = false
                        onPressAndHold: d2.setCurrentIndex("pressAndHoldIndex", true)
                        onDoubleClicked: {
                            d.keyModifiers = mouse.modifiers;
                            viewport.draggingPan = false;
                            viewport.fullScreen = viewport.expandable ? !viewport.fullScreen : false;
                            d.selectionReset();
                        }

                        // Handle mousewheel zoom when in fullscreen (requires CTRL modifier)
                        onWheel: {
                            if (wheel.modifiers & Qt.ControlModifier) {
                                if (!viewport.fullScreen && viewport.expandable) {
                                    viewport.forceActiveFocus();
                                    viewport.fullScreen = true;
                                    d.selectionReset();
                                }

                                if (viewport.zoomEnabled) {
                                    var delta = wheel.angleDelta.y / 120;
                                    var zoomFactor = 1 + (delta * 0.1);

                                    var newScale = viewport.zoomScale * zoomFactor;
                                    newScale = Number(newScale).clamp(1.0, 10.0);

                                    if (newScale !== viewport.zoomScale) {
                                        var mouseX = wheel.x - 1;
                                        var mouseY = wheel.y - 1;

                                        var imageX = (mouseX - viewport.panX) / viewport.zoomScale;
                                        var imageY = (mouseY - viewport.panY) / viewport.zoomScale;

                                        viewport.zoomScale = newScale;

                                        viewport.panX = mouseX - imageX * newScale;
                                        viewport.panY = mouseY - imageY * newScale;

                                        viewport.clampPan();
                                    }
                                }

                                wheel.accepted = true;
                            }
                        }

                        function mouseMoveHandler() {
                            if (!pressed || viewport.draggingPan) {
                                return;
                            }
                            if (!containsMouse) {
                                var selectionIndex2 = viewport.indexAt(mouseX, mouseY);

                                if (selectionIndex2 >= 0) {
                                    d.selectionIndex2 = selectionIndex2;
                                }
                            } else {
                                if (!(d.keyModifiers & Qt.ShiftModifier)) {
                                    d.selectionReset();
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: playerContainer

                        color: root.color
                        anchors.fill: parent
                        clip: viewport.zoomEnabled && viewport.zoomScale > 1.0

                        Player {
                            id: player

                            viewportIndex: model.index
                            color: root.color
                            cameraTitle: d2.name
                            showDiagnostics: viewSettings.showDiagnostics
                            source: d2.activeSource
                            volume: Math.max(viewport.volume, root.fullScreenIndex === model.index && viewportSettings.unmuteWhenFullScreen)
                            presentationEnabled: root.fullScreenIndex < 0 || root.fullScreenIndex === model.index
                            avOptions: viewport.avFormatOptions
                            loops: MediaPlayer.Infinite
                            zoomScale: viewport.zoomEnabled ? viewport.zoomScale : 1.0
                            panX: viewport.zoomEnabled ? viewport.panX : 0
                            panY: viewport.zoomEnabled ? viewport.panY : 0
                            animateZoom: !viewport.draggingPan

                            width: parent.width
                            height: parent.height
                        }
                    }

                    Rectangle {
                        id: selectionRect

                        color: "transparent"
                        anchors.fill: parent

                        states: [
                            State {
                                name: "multiselect"
                                when: root.multiselect && viewport.selected

                                PropertyChanges {
                                    target: selectionRect
                                    color: "#4000a8ff"
                                }
                            }
                        ]
                    }

                    Rectangle {
                        id: selectionFrame

                        color: "transparent"
                        border.color: "transparent"
                        anchors.fill: parent

                        states: [
                            State {
                                name: "active"
                                when: viewport.activeFocus && !Context.config.kioskMode

                                PropertyChanges {
                                    target: selectionFrame
                                    border.width: 1
                                    border.color: "#00dd00"
                                }
                            }
                        ]
                    }

                    function indexAt(x, y) {
                        for (var i = 0; i < repeater.count; ++i) {
                            var itemTo = repeater.itemAt(i);
                            if (!itemTo || !itemTo.visible) {
                                continue;
                            }

                            if (i === model.index) {
                                if (contains(Qt.point(x, y))) {
                                    return i;
                                }
                            } else {
                                var mappedPoint = mapToItem(itemTo, x, y);

                                if (itemTo.contains(mappedPoint)) {
                                    return i;
                                }
                            }
                        }

                        return -1;
                    }
                }
            }
        }
    }

    Keys.onPressed: {
        d.keyModifiers = event.modifiers;

        switch (event.key) {
        case Qt.Key_Delete:
            if (model) {
                var count = model.count;
                for (var i = 0; i < count; ++i) {
                    var vp = root.get(i);
                    var item = model.get(i);
                    if (vp && vp.selected && item) {
                        item.name = "";
                        item.url = "";
                        item.subUrl = "";
                        item.volume = 0;
                        item.avFormatOptions = {};
                    }
                }
            }
            event.accepted = true;
            break;
        default:
            event.accepted = false;
            break;
        }
    }
    Keys.onReleased: d.keyModifiers = event.modifiers

    function get(index) {
        if (index >= 0 && index < repeater.count) {
            var item = repeater.itemAt(index);
            if (item === null) {
                return undefined;
            }

            return item.children[0];
        }

        return;
    }

    function indexAt(x, y) {
        for (var i = 0; i < repeater.count; ++i) {
            var itemTo = repeater.itemAt(i);
            if (!itemTo || !itemTo.visible) {
                continue;
            }
            var mappedPoint = mapToItem(itemTo, x, y);

            if (itemTo.contains(mappedPoint)) {
                return i;
            }
        }

        return -1;
    }

    function mergeCells(testMode) {
        if (!model) {
            return false;
        }
        var topLeftIndex = d.indexFromAddress(d.selectionLeft(), d.selectionTop());
        if (topLeftIndex < 0 || topLeftIndex >= model.count) {
            return false;
        }
        var topLeftElement = model.get(topLeftIndex);
        if (!topLeftElement) {
            return false;
        }

        if (d.selectionWidth() !== d.selectionHeight() ||
            d.selectionWidth() <= 0 || d.selectionHeight() <= 0 ||
            (d.selectionWidth() >= root.size.width && d.selectionHeight() >= root.size.height)) {
            return false;
        }

        if (!testMode) {
            if (topLeftElement.columnSpan > 1 || topLeftElement.rowSpan > 1) {
                topLeftElement.columnSpan = 1;
                topLeftElement.rowSpan = 1;
            } else {
                topLeftElement.columnSpan = d.selectionWidth();
                topLeftElement.rowSpan = d.selectionHeight();
            }

            d.selectionReset();
            model.normalize();
        }

        return true;
    }
}

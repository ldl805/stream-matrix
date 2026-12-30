import QtQml 2.12
import QtQuick 2.12
import QtQuick.Window 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.12
import QtQuick.Dialogs 1.3
import Qt.labs.settings 1.0
import StreamMatrix.Core 1.0
import StreamMatrix.Models 1.0
import StreamMatrix.Utils 1.0

ApplicationWindow {
    id: rootWindow

    title: qsTr("StreamMatrix")

    visible: true
    visibility: Context.config.fullScreen ? Window.FullScreen : Window.Windowed
    width: 1280 + 48 // SideBar compact width
    height: 720

    property bool geometryInitialized: false
    property bool fullScreenCliOverride: false
    property bool currentIndexCliOverride: false
    property bool modelsLoaded: false

    function isTextInputFocused() {
        var f = rootWindow.activeFocusItem;
        return f !== null && f.selectedText !== undefined;
    }

    function flushPendingSaves() {
        if (saveModelsTimer.running) {
            saveModelsTimer.stop();
            if (rootWindow.modelsLoaded && layoutsCollectionModel.count > 0) {
                var serialized = JSON.stringify(layoutsCollectionModel.toJSValue());
                if (serialized && serialized.length > 2) {
                    layoutsCollectionSettings.models = serialized;
                }
            }
        }
        if (saveGeometryTimer.running) {
            saveGeometryTimer.stop();
            saveWindowGeometry();
        }
    }

    function saveWindowGeometry() {
        if (rootWindow.geometryInitialized &&
            !Context.config.fullScreen &&
            rootWindow.visibility === Window.Windowed &&
            rootWindow.width > 0 && rootWindow.height > 0) {
            rootWindowSettings.width = rootWindow.width;
            rootWindowSettings.height = rootWindow.height;
        }
    }

    onWidthChanged: if (geometryInitialized) saveGeometryTimer.restart()
    onHeightChanged: if (geometryInitialized) saveGeometryTimer.restart()
    onClosing: {
        flushPendingSaves();
        Qt.quit();
    }
    Component.onCompleted: {
        if (rootWindowSettings.width > 0) {
            rootWindow.width = rootWindowSettings.width;
        }
        if (rootWindowSettings.height > 0) {
            rootWindow.height = rootWindowSettings.height;
        }
        rootWindow.geometryInitialized = true;
    }
    Component.onDestruction: flushPendingSaves()

    // Right-to-left User Interfaces support
    LayoutMirroring.enabled: Qt.application.layoutDirection == Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    Timer {
        id: saveGeometryTimer
        interval: 250
        repeat: false
        onTriggered: rootWindow.saveWindowGeometry()
    }

    Timer {
        id: saveModelsTimer
        interval: 250
        repeat: false
        onTriggered: {
            if (rootWindow.modelsLoaded && layoutsCollectionModel.count > 0) {
                var serialized = JSON.stringify(layoutsCollectionModel.toJSValue());
                if (serialized && serialized.length > 2) {
                    layoutsCollectionSettings.models = serialized;
                }
            }
        }
    }

    Settings {
        id: generalSettings

        fileName: Context.config.fileName
        property bool singleApplication: true
    }

    Settings {
        id: rootWindowSettings

        fileName: Context.config.fileName
        category: "RootWindow"
        property int width: 1280 + 48 // SideBar compact width
        property int height: 720
        property bool fullScreen
        property bool sidebarAutoCollapse: true
        property string sidebarPosition: "right"

        Component.onCompleted: {
            // Do not initialize or overwrite "fullScreen" if option "-f" is set
            rootWindow.fullScreenCliOverride = Context.config.fullScreen;
            if (!rootWindow.fullScreenCliOverride) {
                Context.config.fullScreen = rootWindowSettings.fullScreen;
            }
        }
    }

    Binding {
        target: rootWindowSettings
        property: "fullScreen"
        value: Context.config.fullScreen
        when: !rootWindow.fullScreenCliOverride
    }

    Settings {
        id: layoutsCollectionSettings

        fileName: Context.config.fileName
        category: "ViewportsLayoutsCollection"

        property int currentIndex
        property string models
        property bool presetIndicator: true
        property string defaultAVFormatOptions: JSON.stringify({
            "rtsp_transport": "tcp",
            "timeout": "20000000",
            "reorder_queue_size": "0",
            "max_delay": "500000",
            "analyzeduration": "1000000",
            "probesize": "500000"
        })

        function toJSValue(key) {
            var obj = {};

            try {
                obj = JSON.parse(layoutsCollectionSettings[String(key)]);
            } catch(err) {
                Utils.log_error(qsTr("Error reading configuration!"));
            }

            return obj;
        }
    }

    Settings {
        id: viewSettings

        fileName: Context.config.fileName
        category: "View"

        property bool hideCursorWhenFullScreen: true
        property bool showDiagnostics: false
    }

    Settings {
        id: viewportSettings

        fileName: Context.config.fileName
        category: "Viewport"

        property bool unmuteWhenFullScreen: false
        property bool autoReconnect: true
    }

    Settings {
        id: presetsSettings

        fileName: Context.config.fileName
        category: "Presets"

        property bool carouselRunning: false
        property int carouselInterval: 15000 // ms
    }

    Shortcut {
        sequence: "M"
        context: Qt.ApplicationShortcut
        enabled: !rootWindow.isTextInputFocused()
        onActivated: {
            var layout = Utils.currentLayout();
            var model = Utils.currentModel();
            if (layout && model && layout.focusIndex >= 0) {
                var item = model.get(layout.focusIndex);
                var viewport = layout.get(layout.focusIndex);

                if (item && viewport && viewport.hasAudio) {
                    item.volume = item.volume > 0 ? 0 : 1;
                }
            }
        }
    }
    Shortcut {
        sequence: "D"
        context: Qt.ApplicationShortcut
        enabled: !rootWindow.isTextInputFocused()
        onActivated: {
            viewSettings.showDiagnostics = !viewSettings.showDiagnostics;
        }
    }
    Shortcut {
        sequence: "Alt+Right"
        context: Qt.ApplicationShortcut
        onActivated: stackLayout.currentIndex = Math.min(stackLayout.currentIndex + 1, Math.max(0, stackLayout.count - 1))
    }
    Shortcut {
        sequence: "Alt+Left"
        context: Qt.ApplicationShortcut
        onActivated: stackLayout.currentIndex = Math.max(stackLayout.currentIndex - 1, 0)
    }
    // Shortcuts for the first 9 presets (Alt + 1, Alt + 2, ..., Alt + 9)
    Repeater {
        model: Context.config.kioskMode ? 0 : Math.min(stackLayout.count, 9)

        Item {
            Shortcut {
                sequence: "Alt+" + (index + 1)
                context: Qt.ApplicationShortcut
                onActivated: stackLayout.currentIndex = index
            }
        }
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: presetsSettings.carouselRunning && !rootWindow.isTextInputFocused()
        onActivated: carouselTimer.paused = !carouselTimer.paused
    }
    Shortcut {
        sequences: ["F11", StandardKey.FullScreen]
        context: Qt.ApplicationShortcut
        onActivated: toggleFullScreen()
        onActivatedAmbiguously: toggleFullScreen()

        function toggleFullScreen() {
            Context.config.fullScreen = !Context.config.fullScreen;
        }
    }
    Shortcut {
        sequences: [StandardKey.Quit, StandardKey.Close, "Ctrl+Q", "Ctrl+W", "Alt+F4"]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: Context.config.fullScreen
        onActivated: Context.config.fullScreen = false
    }

    ViewportsLayoutsCollectionModel {
        id: layoutsCollectionModel

        // Demo group
        ViewportsLayoutModel {
            size: Qt.size(2, 2)
        }
        ViewportsLayoutModel {
            size: Qt.size(3, 3)
        }
        ViewportsLayoutModel {
            size: Qt.size(1, 1)
        }

        onCountChanged: {
            if (layoutsCollectionModel.count > 0) {
                stackLayout.currentIndex = stackLayout.currentIndex.clamp(0, layoutsCollectionModel.count - 1);
            }
        }
        Component.onCompleted: {
            try {
                if (layoutsCollectionSettings.models && !layoutsCollectionSettings.models.isEmpty()) {
                    fromJSValue(JSON.parse(layoutsCollectionSettings.models));
                }
            } catch(err) {
                Utils.log_error(qsTr("Error reading configuration!"));
            }

            layoutsCollectionModel.changed.connect(function () {
                if (rootWindow.modelsLoaded) {
                    saveModelsTimer.restart();
                }
            });

            rootWindow.modelsLoaded = true;

            // Force initialize "currentIndex" if option "-p" is set without overwriting persisted value
            rootWindow.currentIndexCliOverride = (Context.config.currentIndex >= 0);
            var currentIndex = rootWindow.currentIndexCliOverride ? Context.config.currentIndex : layoutsCollectionSettings.currentIndex;
            if (layoutsCollectionModel.count > 0) {
                stackLayout.currentIndex = currentIndex.clamp(0, layoutsCollectionModel.count - 1);
            }
            stackLayout.initialized = true;
        }
    }

    Item {
        x: rootWindowSettings.sidebarPosition === "left" ? sideBarLoader.width : 0
        y: 0
        width: parent.width - sideBarLoader.width
        height: parent.height

        StackLayout {
            id: stackLayout

            visible: false
            currentIndex: -1
            property bool initialized: false
            anchors.fill: parent

            onCurrentIndexChanged: {
                if (stackLayout.initialized && !rootWindow.currentIndexCliOverride && currentIndex >= 0) {
                    layoutsCollectionSettings.currentIndex = currentIndex;
                }
                if (carouselTimer.running) {
                    carouselTimer.restart();
                }
            }

            Repeater {
                id: layoutRepeater
                model: layoutsCollectionModel

                ViewportsLayout {
                    model: layoutModel
                    focus: true
                }
            }
        }

        Timer {
            id: carouselTimer

            repeat: true
            interval: presetsSettings.carouselInterval
            running: presetsSettings.carouselRunning && !paused && layoutsCollectionModel.count > 1

            property bool paused: false

            onTriggered: {
                // Scrolling carousel to right
                if (stackLayout.currentIndex < layoutsCollectionModel.count - 1) {
                    ++stackLayout.currentIndex
                } else {
                    stackLayout.currentIndex = 0;
                }
            }
        }

        PresetIndicator {
            id: presetIndicator
            visible: layoutsCollectionSettings.presetIndicator && stackLayout.count > 1
            count: stackLayout.count
            currentIndex: stackLayout.currentIndex
            carouselState: presetsSettings.carouselRunning ? (carouselTimer.paused ? PresetIndicator.Paused : PresetIndicator.Running) : PresetIndicator.Disabled
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter

            onCurrentIndexChanged: {
                if (currentIndex !== stackLayout.currentIndex) {
                    stackLayout.currentIndex = currentIndex;
                }
                currentIndex = Qt.binding(function() { return stackLayout.currentIndex; });
            }
            onCarouselControlClicked: carouselTimer.paused = (carouselState === PresetIndicator.Running)
        }
    }

    Loader {
        id: sideBarLoader

        x: rootWindowSettings.sidebarPosition === "left" ? 0 : (parent.width - width)
        y: 0
        z: 10
        height: parent.height

        Component.onCompleted: {
            if (!Context.config.kioskMode) {
                source = "SideBar.qml";
            }
        }
    }

    MessageDialog {
        title: qsTr("Already running!")
        icon: StandardIcon.Warning
        text: qsTr("The application is already running!")
        informativeText: qsTr("Go to the first instance and allow multiple instances of the app to run in Settings.")
        standardButtons: MessageDialog.Ok

        onVisibilityChanged: !visible && Qt.quit();
        Component.onCompleted: {
            if (generalSettings.singleApplication && SingleApplication.isRunning()) {
                open();
            } else {
                stackLayout.visible = true;
            }
        }
    }

    SettingsDialog {
        id: settingsDialog
    }

    CursorShape {
        id: cursorShape

        autoHide: rootWindow.activeFocusItem != null && // Disabled when ApplicationWindow is't active
                  !settingsDialog.visible &&
                  (sideBarLoader.status !== Loader.Ready || !sideBarLoader.item || sideBarLoader.item.state === SideBar.Compact) &&
                  Context.config.fullScreen && viewSettings.hideCursorWhenFullScreen
        autoHideTimeout: 3000
        anchors.fill: parent
    }
}

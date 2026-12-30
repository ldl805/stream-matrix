import QtQuick 2.12
import QtQuick.Layouts 1.12
import QtQuick.Controls 2.12
import QtQuick.Dialogs 1.3
import StreamMatrix.Utils 1.0

Dialog {
    title: qsTr("Settings")
    modality: Qt.ApplicationModal
    standardButtons: StandardButton.Ok | StandardButton.Cancel

    onVisibleChanged: {
        if (visible) {
            loadSettings();
        }
    }
    onAccepted: saveSettings()

    ColumnLayout {
        anchors.fill: parent

        GroupBox {
            title: qsTr("General")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: singleApplicationCheckBox
                    text: qsTr("Allow running multiple application instances")
                }

                CheckBox {
                    id: sidebarAutoCollapseCheckBox
                    text: qsTr("Automatically collapse sidebar") 
                }

                CheckBox {
                    id: sidebarLeftCheckBox
                    text: qsTr("Dock sidebar on the left side")
                }
            }
        }

        GroupBox {
            title: qsTr("View")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: presetIndicatorCheckBox
                    text: qsTr("Show preset indicator")
                }

                CheckBox {
                    id: hideCursorWhenFullScreenCheckBox
                    text: qsTr("Hide cursor in full screen mode")
                }

                CheckBox {
                    id: showDiagnosticsCheckBox
                    text: qsTr("Show stream health diagnostics (FPS, bitrate, resolution) [Hotkey: D]")
                }
            }
        }

        GroupBox {
            title: qsTr("Viewport")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                CheckBox {
                    id: unmuteWhenFullScreenCheckBox
                    text: qsTr("Unmute when the viewport is in full screen mode")
                }

                CheckBox {
                    id: autoReconnectCheckBox
                    text: qsTr("Automatically reconnect dropped streams with backoff")
                }

                Label {
                    text: qsTr("Default FFmpeg options")
                }

                TextField {
                    id: defaultAVFormatOptions
                    selectByMouse: true
                    Layout.fillWidth: true
                }
            }
        }

        GroupBox {
            title: qsTr("Presets")

            Layout.fillWidth: true

            ColumnLayout {
                width: parent.width

                RowLayout  {
                    width: parent.width

                    CheckBox {
                        id: carouselRunningCheckBox
                        text: qsTr("Run presets carousel with interval (sec.):")
                        Layout.fillWidth: true
                    }

                    SpinBox {
                        id: carouselIntervalSpinBox
                        property int valueFactor: 1000
                        enabled: carouselRunningCheckBox.checked
                        stepSize: 500
                        from: stepSize
                        to: 300 * 1000
                        editable: true

                        validator: DoubleValidator {
                            decimals: 2
                            bottom: Math.min(carouselIntervalSpinBox.from, carouselIntervalSpinBox.to) / carouselIntervalSpinBox.valueFactor
                            top: Math.max(carouselIntervalSpinBox.from, carouselIntervalSpinBox.to) / carouselIntervalSpinBox.valueFactor
                        }
                        textFromValue: function(value, locale) {
                            return Number(value / valueFactor).toLocaleString(locale, 'f', validator.decimals)
                        }
                        valueFromText: function(text, locale) {
                            return Math.round(Number.fromLocaleString(locale, text) * valueFactor)
                        }
                    }
                }
            }
        }
    }

    function loadSettings() {
        singleApplicationCheckBox.checked = !generalSettings.singleApplication;
        sidebarAutoCollapseCheckBox.checked = rootWindowSettings.sidebarAutoCollapse;
        sidebarLeftCheckBox.checked = (rootWindowSettings.sidebarPosition === "left");
        presetIndicatorCheckBox.checked = layoutsCollectionSettings.presetIndicator;
        hideCursorWhenFullScreenCheckBox.checked = viewSettings.hideCursorWhenFullScreen;
        showDiagnosticsCheckBox.checked = viewSettings.showDiagnostics;
        unmuteWhenFullScreenCheckBox.checked = viewportSettings.unmuteWhenFullScreen;
        autoReconnectCheckBox.checked = viewportSettings.autoReconnect;
        carouselRunningCheckBox.checked = presetsSettings.carouselRunning;
        carouselIntervalSpinBox.value = presetsSettings.carouselInterval;

        var options = layoutsCollectionSettings.toJSValue("defaultAVFormatOptions");
        defaultAVFormatOptions.text = Utils.stringifyOptions(options);
    }

    function saveSettings() {
        generalSettings.singleApplication = !singleApplicationCheckBox.checked;
        rootWindowSettings.sidebarAutoCollapse = sidebarAutoCollapseCheckBox.checked;
        rootWindowSettings.sidebarPosition = sidebarLeftCheckBox.checked ? "left" : "right";
        layoutsCollectionSettings.presetIndicator = presetIndicatorCheckBox.checked;
        viewSettings.hideCursorWhenFullScreen = hideCursorWhenFullScreenCheckBox.checked;
        viewSettings.showDiagnostics = showDiagnosticsCheckBox.checked;
        viewportSettings.unmuteWhenFullScreen = unmuteWhenFullScreenCheckBox.checked;
        viewportSettings.autoReconnect = autoReconnectCheckBox.checked;
        presetsSettings.carouselRunning = carouselRunningCheckBox.checked;
        presetsSettings.carouselInterval = carouselIntervalSpinBox.value;

        layoutsCollectionSettings.defaultAVFormatOptions = JSON.stringify(Utils.parseOptions(defaultAVFormatOptions.text));
    }
}

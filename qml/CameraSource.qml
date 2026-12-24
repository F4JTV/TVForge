import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

FormGrid {
    id: grid

    readonly property var cameraPaths: App.cameras.map(c => c.path)
    readonly property var audioIds: App.audioInputs.map(a => a.id)

    FormLabel {
        text: qsTr("Camera")
    }
    RowLayout {
        Layout.fillWidth: true
        SettingCombo {
            key: "videoDevice"
            model: App.cameras.map(c => c.name)
            values: grid.cameraPaths
            displayText: grid.cameraPaths.length === 0 ? qsTr("No camera found")
                                                         : currentIndex < 0 ? qsTr("Default camera") : currentText
        }
        Button {
            text: qsTr("Refresh")
            onClicked: App.refreshDevices()
        }
    }

    FormLabel {
        text: qsTr("Capture size")
    }
    SettingCombo {
        key: "captureSize"
        model: ["640x480", "800x600", "1280x720", "1920x1080"]
        values: model
    }

    FormLabel {
        text: qsTr("Capture rate")
    }
    SettingCombo {
        key: "captureFps"
        model: ["15 fps", "25 fps", "30 fps", "50 fps", "60 fps"]
        values: [15, 25, 30, 50, 60]
    }

    // V4L2 / DirectShow capture format (the Android camera chooses itself)
    FormLabel {
        visible: App.platformName !== "android"
        text: qsTr("Pixel format")
    }
    SettingCombo {
        visible: App.platformName !== "android"
        key: "videoInputFormat"
        model: [qsTr("Automatic"), "MJPEG", "YUYV 4:2:2"]
        values: ["", "mjpeg", "yuyv422"]
    }

    FormLabel {
        text: qsTr("Microphone")
    }
    SettingCombo {
        key: "audioDevice"
        model: App.audioInputs.map(a => a.name)
        values: grid.audioIds
    }
}

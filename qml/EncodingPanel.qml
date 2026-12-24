import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property bool passthrough: App.settings.sourceType === 2
    readonly property bool ana: App.analog
    readonly property int audioCodec: App.settings.audioCodec
    readonly property var audioRates: [[64, 96, 128, 192, 256, 320, 384], [32, 48, 64, 96, 128, 160, 192, 256],
        [96, 128, 192, 256, 384, 448, 640], [32, 64, 96, 128, 192, 256, 384]][audioCodec]
    readonly property bool tooLow: !ana && App.videoBitrateMax < 64000
    readonly property bool autoRate: App.settings.videoBitrateKbps === 0

    title: qsTr("Encoding")
    enabled: !App.running && !passthrough && !ana

    Label {
        visible: panel.ana
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Not used in analogue TV: the picture is scaled to 576 lines at 25 frames/s, and the sound is resampled to 32 kHz for the sound carrier and NICAM.")
    }

    Label {
        visible: panel.passthrough && !panel.ana
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("Not used: the transport stream file is sent without re-encoding.")
    }

    FormGrid {
        visible: !panel.ana

        FormLabel {
            text: qsTr("Video codec")
        }
        SettingCombo {
            key: "videoCodec"
            model: ["MPEG-2", "H.264 / AVC", "H.265 / HEVC"]
        }

        FormLabel {
            text: qsTr("Picture")
        }
        SettingCombo {
            key: "videoFormat"
            model: [qsTr("720×576 25p 16:9 (SD)"), qsTr("720×576 25p 4:3 (SD)"), qsTr("1280×720 25p"),
                qsTr("1280×720 50p"), qsTr("1920×1080 25p"), qsTr("1920×1080 50p")]
        }

        FormLabel {
            text: qsTr("Encoder speed")
        }
        SettingCombo {
            key: "preset"
            enabled: App.settings.videoCodec !== 0
            model: ["ultrafast", "superfast", "veryfast", "faster", "fast", "medium"]
            values: model
        }

        FormLabel {
            text: qsTr("Video bitrate")
        }
        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                text: qsTr("Auto")
                checked: panel.autoRate
                onToggled: App.settings.videoBitrateKbps = checked ? 0 : Math.round(App.videoBitrate / 1000)
            }
            SettingNumber {
                key: "videoBitrateKbps"
                visible: !panel.autoRate
                minimum: 64
                maximum: 80000
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                color: Theme.textDim
                font.family: Theme.monoFamily
                text: qsTr("%1 kbit/s").arg(Math.round(App.videoBitrate / 1000))
            }
        }
        Label {
            Layout.columnSpan: Theme.stackedForms ? 1 : 2
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.WordWrap
            color: panel.tooLow ? Theme.onAir : Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: panel.tooLow
                  ? qsTr("Only %1 kbit/s left for the video: lower the audio bitrate or use a faster modulation.").arg(Math.round(App.videoBitrateMax / 1000))
                  : qsTr("Maximum for this channel: %1 kbit/s").arg(Math.round(App.videoBitrateMax / 1000))
        }

        FormLabel {
            text: qsTr("Audio codec")
        }
        SettingCombo {
            key: "audioCodec"
            model: ["MPEG-1 Layer II", "AAC-LC", "AC-3", "E-AC-3"]
        }

        FormLabel {
            text: qsTr("Audio bitrate")
        }
        SettingCombo {
            key: "audioBitrateKbps"
            model: panel.audioRates.map(r => qsTr("%1 kbit/s").arg(r))
            values: panel.audioRates
        }

        FormLabel {
            text: qsTr("Audio language")
        }
        SettingText {
            key: "audioLanguage"
            maximumLength: 3
        }
    }
}

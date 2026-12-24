import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Level controls, adjustable during transmission.
FormGrid {
    id: grid

    readonly property bool amp: App.settings.ampEnabled
    readonly property bool ana: App.analog
    readonly property string backoffKey: ana ? "anaBackoffDb" : "backoffDb"

    FormLabel {
        text: qsTr("TX gain")
    }
    RowLayout {
        Layout.fillWidth: true
        StepButton {
            text: "−"
            onClicked: App.settings.txGain = Math.max(gain.from, Math.round(gain.value) - 1)
        }
        Slider {
            id: gain
            Layout.fillWidth: true
            from: 0
            to: 47
            stepSize: 1
            value: App.settings.txGain
            onMoved: App.settings.txGain = Math.round(value)
        }
        Label {
            Layout.preferredWidth: App.mobile ? 62 : 52
            horizontalAlignment: Text.AlignRight
            font.family: Theme.monoFamily
            text: qsTr("%1 dB").arg(Math.round(gain.value))
        }
        StepButton {
            text: "+"
            onClicked: App.settings.txGain = Math.min(gain.to, Math.round(gain.value) + 1)
        }
    }

    FormLabel {
        text: qsTr("RF amplifier")
    }
    RowLayout {
        Layout.fillWidth: true
        SettingSwitch {
            key: "ampEnabled"
            text: ""
            Layout.fillWidth: false
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: grid.amp ? Theme.warning : Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: grid.amp ? qsTr("+14 dB: make sure the attenuators protect the tuner")
                           : qsTr("Off (+14 dB when enabled)")
        }
    }

    FormLabel {
        text: qsTr("Digital back-off")
    }
    RowLayout {
        Layout.fillWidth: true
        StepButton {
            text: "−"
            onClicked: App.settings[grid.backoffKey] = Math.max(backoff.from, backoff.value - 0.5)
        }
        Slider {
            id: backoff
            Layout.fillWidth: true
            // analogue: the level is set on the signal peak (sync tips or
            // peak white), so 0 dB is full scale; digital: on the RMS level
            from: grid.ana ? 0 : 6
            to: grid.ana ? 20 : 24
            stepSize: 0.5
            value: App.settings[grid.backoffKey]
            onMoved: App.settings[grid.backoffKey] = value
        }
        Label {
            Layout.preferredWidth: App.mobile ? 62 : 52
            horizontalAlignment: Text.AlignRight
            font.family: Theme.monoFamily
            text: qsTr("%1 dB").arg(backoff.value.toFixed(1))
        }
        StepButton {
            text: "+"
            onClicked: App.settings[grid.backoffKey] = Math.min(backoff.to, backoff.value + 0.5)
        }
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: (grid.ana ? qsTr("Analogue back-off is counted from the signal peak (0 dB: full scale). ") : "")
              + qsTr("Coaxial use only. Put fixed attenuators between the HackRF and the receiver, and raise the gain from 0 dB. Gain, amplifier and back-off can be changed on air.")
    }
}

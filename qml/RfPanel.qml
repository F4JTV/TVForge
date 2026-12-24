import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property int band: App.settings.band
    readonly property bool sat: App.satellite
    readonly property bool ana: App.analog
    readonly property bool digitalTerrestrial: !sat && !ana
    readonly property bool secam: App.settings.anaSystem === 1
    readonly property bool fmAtv: ana && App.settings.anaSystem === 2
    readonly property int anaBand: App.settings.anaBand
    readonly property var carriers: App.analogCarriers
    readonly property bool fileOutput: App.settings.outputMode === 1
    readonly property real downlinkMHz: App.settings.satFreqMHz + Math.max(0, App.settings.lnbLoMHz)
    readonly property var serials: App.hackrfDevices.map(d => d.serial)

    title: qsTr("RF output")

    FormGrid {
        enabled: !App.running

        FormLabel {
            text: qsTr("Output")
        }
        SettingCombo {
            key: "outputMode"
            model: [qsTr("HackRF"), qsTr("IQ file (8-bit, for hackrf_transfer)")]
        }

        FormLabel {
            text: panel.fileOutput ? qsTr("IQ file") : qsTr("Device")
        }
        Loader {
            Layout.fillWidth: true
            sourceComponent: panel.fileOutput ? iqFileRow : deviceRow
        }

        Label {
            Layout.columnSpan: Theme.stackedForms ? 1 : 2
            Layout.fillWidth: true
            visible: panel.fileOutput
            horizontalAlignment: Text.AlignRight
            color: Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: qsTr("About %1 MB per minute at %2 Msps")
                  .arg(Math.round((App.modInfo.sampleRate || 0) * 2 * 60 / 1e6))
                  .arg(Number((App.modInfo.sampleRate || 0) / 1e6).toFixed(3))
        }

        FormLabel {
            visible: panel.digitalTerrestrial
            text: qsTr("Band")
        }
        SettingCombo {
            visible: panel.digitalTerrestrial
            key: "band"
            model: [qsTr("VHF Band III (7 MHz)"), qsTr("UHF IV/V (8 MHz)"), qsTr("Custom frequency")]
        }

        FormLabel {
            visible: panel.digitalTerrestrial
            text: panel.band === 2 ? qsTr("Frequency (MHz)") : qsTr("Channel")
        }
        RowLayout {
            visible: panel.digitalTerrestrial
            Layout.fillWidth: true
            SpinBox {
                visible: panel.band !== 2
                Layout.fillWidth: true
                from: panel.band === 0 ? 5 : 21
                to: panel.band === 0 ? 12 : 69
                editable: true
                value: App.settings.channel
                onValueModified: App.settings.channel = value
            }
            SettingNumber {
                visible: panel.band === 2
                key: "customFrequencyMHz"
                decimals: 3
                minimum: 1
                maximum: 6000
            }
        }

        FormLabel {
            visible: panel.fmAtv
            text: qsTr("Frequency (MHz)")
        }
        SettingNumber {
            visible: panel.fmAtv
            key: "anaCustomMHz"
            decimals: 3
            minimum: 1
            maximum: 6000
        }

        FormLabel {
            visible: panel.ana && !panel.fmAtv
            text: qsTr("Band")
        }
        SettingCombo {
            visible: panel.ana && !panel.fmAtv
            key: "anaBand"
            model: panel.secam
                   ? [qsTr("VHF Band I, L' (L2–L4)"), qsTr("VHF Band III (L5–L10)"), qsTr("UHF IV/V (21–69)"), qsTr("Custom frequency")]
                   : [qsTr("VHF Band I (E2–E4, 7 MHz)"), qsTr("VHF Band III (E5–E12, 7 MHz)"), qsTr("UHF IV/V (21–69, 8 MHz)"), qsTr("Custom frequency")]
        }

        FormLabel {
            visible: panel.ana && !panel.fmAtv
            text: panel.anaBand === 3 ? qsTr("Vision carrier (MHz)") : qsTr("Channel")
        }
        RowLayout {
            visible: panel.ana && !panel.fmAtv
            Layout.fillWidth: true
            SettingCombo {
                visible: panel.anaBand !== 3
                key: "anaChannel"
                model: App.analogChannelNames
            }
            SettingNumber {
                visible: panel.anaBand === 3
                key: "anaCustomMHz"
                decimals: 3
                minimum: 1
                maximum: 6000
            }
            CheckBox {
                visible: panel.anaBand === 3 && panel.secam
                text: qsTr("L'")
                checked: App.settings.anaInverted
                onToggled: App.settings.anaInverted = checked
                ToolTip.visible: hovered
                ToolTip.text: qsTr("System L': inverted spectrum, sound carrier below the vision carrier")
            }
        }

        Label {
            Layout.columnSpan: Theme.stackedForms ? 1 : 2
            Layout.fillWidth: true
            visible: panel.ana
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.WordWrap
            color: Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: panel.fmAtv
                  ? qsTr("Carrier %1 MHz · sound subcarrier %2 MHz · about %3 MHz wide")
                    .arg(Number(App.frequencyHz / 1e6).toFixed(3))
                    .arg(Number(App.settings.anaFmSubcarrierMHz).toFixed(2))
                    .arg(Number(App.bandwidthHz / 1e6).toFixed(0))
                  : qsTr("Vision %1 · sound %2 MHz")
                    .arg(Number(App.frequencyHz / 1e6).toFixed(3))
                    .arg(Number((panel.carriers.sound + App.settings.fineOffsetKHz * 1e3) / 1e6).toFixed(3))
                  + (App.settings.anaNicam
                     ? qsTr(" · NICAM %1 MHz").arg(Number((panel.carriers.nicam + App.settings.fineOffsetKHz * 1e3) / 1e6).toFixed(3)) : "")
                  + (panel.carriers.inverted ? qsTr(" (L': sound below vision)") : "")
        }

        FormLabel {
            visible: panel.sat
            text: qsTr("Frequency (MHz)")
        }
        SettingNumber {
            visible: panel.sat
            key: "satFreqMHz"
            decimals: 3
            minimum: 1
            maximum: 6000
        }

        FormLabel {
            visible: panel.sat
            text: qsTr("LNB LO (MHz)")
        }
        SettingNumber {
            visible: panel.sat
            key: "lnbLoMHz"
            decimals: 0
            minimum: 0
            maximum: 20000
        }

        Label {
            Layout.columnSpan: Theme.stackedForms ? 1 : 2
            Layout.fillWidth: true
            visible: panel.sat
            wrapMode: Text.WordWrap
            color: Theme.textFaint
            font.pixelSize: Theme.smallSize
            text: App.settings.lnbLoMHz > 0
                  ? qsTr("On the receiver: transponder %1 MHz with an LNB LO of %2 MHz (no 22 kHz tone). The NIT announces this frequency.")
                    .arg(String(parseFloat(Number(panel.downlinkMHz).toFixed(3)))).arg(String(parseFloat(Number(App.settings.lnbLoMHz).toFixed(3))))
                  : qsTr("On the receiver: tune %1 MHz directly (no LNB).").arg(String(parseFloat(Number(App.settings.satFreqMHz).toFixed(3))))
        }

        FormLabel {
            visible: panel.sat
            text: qsTr("Polarisation (NIT)")
        }
        SettingCombo {
            visible: panel.sat
            key: "satPolarization"
            model: [qsTr("Horizontal"), qsTr("Vertical"), qsTr("Circular left"), qsTr("Circular right")]
        }

        FormLabel {
            visible: panel.sat
            text: qsTr("Orbital position (NIT)")
        }
        RowLayout {
            visible: panel.sat
            Layout.fillWidth: true
            SettingNumber {
                key: "orbitalPosition"
                decimals: 1
                minimum: 0
                maximum: 180
            }
            SettingCombo {
                key: "orbitalEast"
                model: [qsTr("East"), qsTr("West")]
                values: [true, false]
            }
        }

        Label {
            Layout.columnSpan: Theme.stackedForms ? 1 : 2
            Layout.fillWidth: true
            visible: panel.sat
            wrapMode: Text.WordWrap
            color: Theme.onAir
            font.pixelSize: Theme.smallSize
            text: qsTr("Satellite receivers feed 13/18 V on the cable for the LNB: put a DC block between the receiver and the HackRF, or switch the LNB power off.")
        }

        FormLabel {
            text: qsTr("Fine offset (kHz)")
        }
        SettingNumber {
            key: "fineOffsetKHz"
            decimals: 1
            minimum: -2000
            maximum: 2000
        }

        FormLabel {
            visible: panel.digitalTerrestrial
            text: qsTr("Bandwidth")
        }
        RowLayout {
            visible: panel.digitalTerrestrial
            Layout.fillWidth: true
            CheckBox {
                text: qsTr("From band")
                enabled: panel.band !== 2
                checked: App.settings.bandwidthAuto && panel.band !== 2
                onToggled: App.settings.bandwidthAuto = checked
            }
            SettingCombo {
                key: "bandwidthMHz"
                enabled: !(App.settings.bandwidthAuto && panel.band !== 2)
                model: ["1 MHz", "1.7 MHz", "2 MHz", "3 MHz", "4 MHz", "5 MHz", "6 MHz", "7 MHz", "8 MHz", "10 MHz"]
                values: [1.0, 1.7, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 10.0]
            }
        }

        FormLabel {
            visible: panel.digitalTerrestrial
            text: qsTr("Oversampling")
        }
        SettingCombo {
            visible: panel.digitalTerrestrial
            key: "oversampling"
            model: [qsTr("1× (elementary rate)"), qsTr("2× (cleaner spectrum)")]
            values: [1, 2]
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.panelBorder
    }

    GainControls {}

    Component {
        id: deviceRow
        RowLayout {
            SettingCombo {
                key: "hackrfSerial"
                model: [qsTr("First available")].concat(App.hackrfDevices.map(d => d.name))
                values: [""].concat(panel.serials)
            }
            Button {
                text: qsTr("Refresh")
                onClicked: App.refreshDevices()
            }
        }
    }
    Component {
        id: iqFileRow
        FilePicker {
            key: "iqFilePath"
            saveMode: true
            dialogTitle: qsTr("Record IQ to")
            nameFilters: [qsTr("Signed 8-bit IQ (*.cs8 *.iq)"), qsTr("All files (*)")]
        }
    }
}

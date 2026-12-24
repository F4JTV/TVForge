import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

ColumnLayout {
    id: root

    readonly property var guardNames: ["1/128", "1/32", "1/16", "19/256", "1/8", "19/128", "1/4"]
    readonly property bool expert: App.settings.expert

    Layout.fillWidth: true
    spacing: 8

    FormGrid {
        FormLabel {
            text: qsTr("FFT size")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingCombo {
                key: "t2Fft"
                model: ["1K", "2K", "4K", "8K", "16K", "32K"]
            }
            CheckBox {
                text: qsTr("Extended")
                enabled: App.settings.t2Fft >= 3
                checked: App.settings.t2Extended
                onToggled: App.settings.t2Extended = checked
            }
        }

        FormLabel {
            text: qsTr("Guard interval")
        }
        SettingCombo {
            key: "t2Guard"
            model: App.validGuards.map(g => root.guardNames[g])
            values: App.validGuards
        }

        FormLabel {
            text: qsTr("Pilot pattern")
        }
        SettingCombo {
            key: "t2Pilot"
            model: App.validPilots.map(p => "PP" + (p + 1))
            values: App.validPilots
        }

        FormLabel {
            text: qsTr("Constellation")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingCombo {
                key: "t2Cons"
                model: ["QPSK", "16-QAM", "64-QAM", "256-QAM"]
            }
            CheckBox {
                text: qsTr("Rotated")
                checked: App.settings.t2Rotation
                onToggled: App.settings.t2Rotation = checked
            }
        }

        FormLabel {
            text: qsTr("Code rate")
        }
        SettingCombo {
            key: "t2Rate"
            model: ["1/2", "3/5", "2/3", "3/4", "4/5", "5/6"]
        }

        FormLabel {
            text: qsTr("L1 modulation")
        }
        SettingCombo {
            key: "t2L1Mod"
            model: ["BPSK", "QPSK", "16-QAM", "64-QAM"]
        }
    }

    CheckBox {
        text: qsTr("Advanced frame settings")
        checked: root.expert
        onToggled: App.settings.expert = checked
    }

    FormGrid {
        visible: root.expert

        FormLabel {
            text: qsTr("FEC frame")
        }
        SettingCombo {
            key: "t2Short"
            model: [qsTr("Normal (64800)"), qsTr("Short (16200)")]
            values: [false, true]
        }

        FormLabel {
            text: qsTr("Data symbols")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingNumber {
                key: "t2DataSymbols"
                maximum: 4000
            }
            Label {
                color: Theme.textFaint
                text: qsTr("0 = auto (max %1)").arg(App.modInfo.maxDataSymbols)
            }
        }

        FormLabel {
            text: qsTr("FEC blocks")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingNumber {
                key: "t2FecBlocks"
                maximum: 1023
            }
            Label {
                color: Theme.textFaint
                text: qsTr("0 = auto (max %1)").arg(App.modInfo.maxFecBlocks)
            }
        }

        FormLabel {
            text: qsTr("TI blocks")
        }
        RowLayout {
            Layout.fillWidth: true
            SettingNumber {
                key: "t2TiBlocks"
                maximum: 255
            }
            Label {
                color: Theme.textFaint
                text: qsTr("0 = auto")
            }
        }

        FormLabel {
            text: qsTr("Input mode")
        }
        SettingCombo {
            key: "t2Hem"
            model: [qsTr("Normal mode (NM)"), qsTr("High efficiency (HEM)")]
            values: [false, true]
        }

        FormLabel {
            text: qsTr("T2 version")
        }
        SettingCombo {
            key: "t2Version"
            model: ["1.1.1", "1.2.1", "1.3.1"]
        }
    }
}

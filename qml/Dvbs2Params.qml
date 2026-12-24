import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

FormGrid {
    id: root

    readonly property var rateNames: ["1/4", "1/3", "2/5", "1/2", "3/5", "2/3", "3/4", "4/5", "5/6", "8/9", "9/10"]

    FormLabel {
        text: qsTr("Symbol rate")
    }
    SymbolRateField {}

    FormLabel {
        text: qsTr("Constellation")
    }
    SettingCombo {
        key: "s2Cons"
        model: ["QPSK", "8PSK", "16APSK", "32APSK"]
    }

    FormLabel {
        text: qsTr("Code rate")
    }
    SettingCombo {
        key: "s2Rate"
        model: App.validS2Rates.map(r => root.rateNames[r])
        values: App.validS2Rates
    }

    FormLabel {
        text: qsTr("FEC frame")
    }
    SettingCombo {
        key: "s2Short"
        model: [qsTr("Normal (64800)"), qsTr("Short (16200)")]
        values: [false, true]
    }

    FormLabel {
        text: qsTr("Pilots")
    }
    SettingSwitch {
        key: "s2Pilots"
        text: qsTr("Pilot blocks")
    }

    FormLabel {
        text: qsTr("Roll-off")
    }
    SettingCombo {
        key: "s2RollOff"
        model: ["0.35", "0.25", "0.20"]
    }

    FormLabel {
        text: qsTr("PL scrambling")
    }
    SettingNumber {
        key: "s2Gold"
        maximum: 262141
    }
}

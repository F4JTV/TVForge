import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FormGrid {
    FormLabel {
        text: qsTr("FFT mode")
    }
    SettingCombo {
        key: "dvbtFft"
        model: ["2K", "8K"]
    }

    FormLabel {
        text: qsTr("Constellation")
    }
    SettingCombo {
        key: "dvbtCons"
        model: ["QPSK", "16-QAM", "64-QAM"]
    }

    FormLabel {
        text: qsTr("Code rate")
    }
    SettingCombo {
        key: "dvbtRate"
        model: ["1/2", "2/3", "3/4", "5/6", "7/8"]
    }

    FormLabel {
        text: qsTr("Guard interval")
    }
    SettingCombo {
        key: "dvbtGuard"
        model: ["1/32", "1/16", "1/8", "1/4"]
    }

    FormLabel {
        text: qsTr("Cell ID (TPS)")
    }
    SettingNumber {
        key: "dvbtCellId"
        hex: true
    }
}

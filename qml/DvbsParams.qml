import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

FormGrid {
    FormLabel {
        text: qsTr("Symbol rate")
    }
    SymbolRateField {}

    FormLabel {
        text: qsTr("Constellation")
    }
    Label {
        Layout.fillWidth: true
        text: qsTr("QPSK, roll-off 0.35")
        color: Theme.textDim
    }

    FormLabel {
        text: qsTr("Code rate")
    }
    SettingCombo {
        key: "dvbsRate"
        model: ["1/2", "2/3", "3/4", "5/6", "7/8"]
    }
}

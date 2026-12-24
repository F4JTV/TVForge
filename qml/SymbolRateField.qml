import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Satellite symbol rate in kS/s, with a few common values
RowLayout {
    Layout.fillWidth: true
    spacing: 6

    SettingNumber {
        key: "symbolRateKs"
        minimum: 25
        maximum: 10000
        decimals: 3
        Layout.fillWidth: true
    }
    Label {
        text: qsTr("kS/s")
        color: Theme.textDim
    }
    ComboBox {
        implicitWidth: App.mobile ? 130 : 90
        displayText: qsTr("Common")
        model: ["125", "250", "333", "500", "1000", "2000", "5000", "8000", "10000"]
        onActivated: index => App.settings.symbolRateKs = Number(model[index])
    }
}

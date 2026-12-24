import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property int standard: App.settings.standard

    title: qsTr("Modulation")

    headerItems: [
        PresetCombos {
            visible: !App.mobile
            standard: panel.standard
        }
    ]

    PresetCombos {
        visible: App.mobile
        Layout.fillWidth: true
        stretch: true
        standard: panel.standard
    }

    SettingTabBar {
        key: "standard"
        enabled: !App.running
        labels: ["DVB-T", "DVB-T2", "DVB-S", "DVB-S2", qsTr("Analogue")]
    }

    DvbtParams {
        visible: panel.standard === 0
        enabled: !App.running
    }
    Dvbt2Params {
        visible: panel.standard === 1
        enabled: !App.running
    }
    DvbsParams {
        visible: panel.standard === 2
        enabled: !App.running
    }
    Dvbs2Params {
        visible: panel.standard === 3
        enabled: !App.running
    }
    AnalogParams {
        visible: panel.standard === 4
        enabled: !App.running
    }

    ModulationSummary {}
}

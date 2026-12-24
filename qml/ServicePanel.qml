import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property bool ana: App.analog

    title: ana ? qsTr("Service") : qsTr("Service and SI tables")
    enabled: !App.running && (ana || App.settings.sourceType !== 2)

    FormGrid {
        FormLabel {
            text: qsTr("Service name")
        }
        SettingText {
            key: "serviceName"
        }
    }

    FormGrid {
        visible: !panel.ana

        FormLabel {
            text: qsTr("Provider")
        }
        SettingText {
            key: "providerName"
        }

        FormLabel {
            text: qsTr("Network name")
        }
        SettingText {
            key: "networkName"
        }

        FormLabel {
            text: qsTr("Event (EPG)")
        }
        SettingText {
            key: "eventName"
        }
    }

    GridLayout {
        visible: !panel.ana
        Layout.fillWidth: true
        columns: App.mobile ? 2 : 4
        columnSpacing: 10
        rowSpacing: 6

        FormLabel {
            text: qsTr("Service ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 120 : 80
        }
        SettingNumber {
            key: "serviceId"
            minimum: 1
        }
        FormLabel {
            text: qsTr("LCN")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 120 : 80
        }
        SettingNumber {
            key: "lcn"
            minimum: 0
            maximum: 1023
        }

        FormLabel {
            text: qsTr("Orig. network")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 120 : 80
        }
        SettingNumber {
            key: "onid"
            hex: true
        }
        FormLabel {
            text: qsTr("Network ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 120 : 80
        }
        SettingNumber {
            key: "networkId"
            hex: true
        }

        FormLabel {
            text: qsTr("TS ID")
            Layout.fillWidth: false
            Layout.topMargin: 0
            Layout.preferredWidth: App.mobile ? 120 : 80
        }
        SettingNumber {
            key: "tsid"
            hex: true
        }
        Item {
            visible: !App.mobile
            Layout.columnSpan: 2
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: panel.ana
              ? qsTr("Analogue TV: only the service name is used, in the teletext header (8 characters) and on page 100. The other fields belong to the digital SI tables.")
              : qsTr("PAT, PMT, SDT, NIT (delivery descriptor and LCN), EIT now/next, TDT and TOT are generated, so receivers find the channel with a normal scan.")
    }
}

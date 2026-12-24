import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Rectangle {
    id: bar

    readonly property bool onAir: App.onAir
    readonly property bool running: App.running
    readonly property int band: App.settings.band
    readonly property var carriers: App.analogCarriers
    readonly property string standardText: App.analog
                                           ? (App.settings.anaSystem === 2 ? "FM-ATV"
                                              : App.settings.anaSystem === 1 ? (carriers.inverted ? "SECAM L'" : "SECAM L") : "PAL B/G")
                                           : (["DVB-T", "DVB-T2", "DVB-S", "DVB-S2"][App.settings.standard] ?? "")
    readonly property string channelText: App.analog ? (App.settings.anaSystem === 2 ? qsTr("Amateur TV")
                                                        : App.settings.anaBand === 2 ? qsTr("UHF %1").arg(carriers.name)
                                                        : App.settings.anaBand === 3 ? qsTr("Custom")
                                                        : carriers.name)
                                        : App.satellite ? qsTr("Satellite IF")
                                        : band === 0 ? qsTr("VHF %1").arg(App.settings.channel)
                                        : band === 1 ? qsTr("UHF %1").arg(App.settings.channel)
                                                     : qsTr("Custom")

    implicitHeight: 64
    color: Theme.panel
    border.color: Theme.panelBorder

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 18

        ColumnLayout {
            spacing: 0
            Label {
                text: "TVForge"
                font.pixelSize: 20
                font.bold: true
                font.letterSpacing: 1
            }
            Label {
                text: qsTr("DVB-T / T2 / S / S2 and analogue TV test transmitter")
                color: Theme.textFaint
                font.pixelSize: 11
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            Layout.topMargin: 12
            Layout.bottomMargin: 12
            color: Theme.panelBorder
        }

        ColumnLayout {
            spacing: 0
            Label {
                text: App.analog ? (App.settings.anaSystem === 2 ? qsTr("%1  ·  %2  ·  carrier") : qsTr("%1  ·  %2  ·  vision carrier"))
                                   .arg(bar.channelText).arg(bar.standardText)
                                  : bar.channelText + "  ·  " + bar.standardText
                color: Theme.textDim
                font.pixelSize: 11
            }
            Label {
                text: qsTr("%1 MHz").arg(Number(App.frequencyHz / 1e6).toFixed(3))
                font.family: Theme.monoFamily
                font.pixelSize: 22
                color: bar.onAir ? Theme.onAir : Theme.text
            }
        }

        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: Theme.textDim
            text: App.modInfo.valid ? App.modInfo.summary : ""
        }

        Rectangle {
            id: pill
            implicitWidth: pillRow.implicitWidth + 24
            implicitHeight: 28
            radius: 14
            color: bar.onAir ? "#3a1416" : Theme.field
            border.color: bar.onAir ? Theme.onAir : Theme.panelBorder

            RowLayout {
                id: pillRow
                anchors.centerIn: parent
                spacing: 8
                Rectangle {
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 5
                    color: bar.onAir ? Theme.onAir : bar.running ? Theme.warning : Theme.textFaint
                    SequentialAnimation on opacity {
                        running: bar.onAir
                        loops: Animation.Infinite
                        alwaysRunToEnd: true
                        OpacityAnimator {
                            to: 0.25
                            duration: 600
                        }
                        OpacityAnimator {
                            to: 1.0
                            duration: 600
                        }
                    }
                }
                Label {
                    text: bar.onAir ? qsTr("ON AIR") : bar.running ? App.stats.state : qsTr("IDLE")
                    font.bold: true
                    font.pixelSize: 12
                    color: bar.onAir ? Theme.onAir : Theme.textDim
                }
            }
        }

        Button {
            id: txButton
            implicitWidth: 150
            implicitHeight: 40
            text: bar.running ? qsTr("Stop") : qsTr("Start transmission")
            font.bold: true
            onClicked: bar.running ? App.stop() : App.start()
            palette.button: bar.running ? "#5a1a1c" : "#164a35"
            palette.buttonText: "#ffffff"
        }
    }
}

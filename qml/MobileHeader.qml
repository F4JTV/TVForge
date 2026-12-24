import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Compact header of the phone layout: frequency, mode, state, load and the
// transmit button. It is drawn under the camera cutout and the system bars
// (ApplicationWindow only protects its content, not its header), and keeps
// its own content out of that area.
Rectangle {
    id: bar

    readonly property bool onAir: App.onAir
    readonly property bool running: App.running
    readonly property var s: App.stats
    readonly property string standardText: App.analog
                                           ? (App.settings.anaSystem === 2 ? "FM-ATV"
                                              : App.settings.anaSystem === 1 ? (App.analogCarriers.inverted ? "SECAM L'" : "SECAM L") : "PAL B/G")
                                           : (["DVB-T", "DVB-T2", "DVB-S", "DVB-S2"][App.settings.standard] ?? "")

    implicitHeight: row.implicitHeight + 20 + App.safeTop
    color: Theme.panel

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: bar.onAir ? 3 : 1
        color: bar.onAir ? Theme.onAir : Theme.panelBorder
    }

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: App.safeTop + 10
        anchors.leftMargin: App.safeLeft + 16
        anchors.rightMargin: App.safeRight + 12
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Rectangle {
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 5
                    color: bar.onAir ? Theme.onAir : bar.running ? Theme.warning : Theme.textFaint
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: bar.standardText + "  ·  "
                          + (bar.onAir ? qsTr("ON AIR") : bar.running ? (bar.s.state ?? "") : qsTr("IDLE"))
                    font.pixelSize: 13
                    font.bold: true
                    color: bar.onAir ? Theme.onAir : Theme.textDim
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("%1 MHz").arg(Number(App.frequencyHz / 1e6).toFixed(3))
                font.family: Theme.monoFamily
                font.pixelSize: 24
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 14
                color: bar.onAir ? Theme.onAir : Theme.text
            }
            Label {
                Layout.fillWidth: true
                visible: bar.running
                elide: Text.ElideRight
                text: qsTr("Modulator load %1 %").arg(Math.round((bar.s.modLoad ?? 0) * 100))
                font.pixelSize: 13
                color: (bar.s.modLoad ?? 0) > 0.85 ? Theme.warning : Theme.textDim
            }
        }

        Button {
            Layout.preferredWidth: 150
            Layout.preferredHeight: 60
            text: bar.running ? qsTr("Stop") : qsTr("Transmit")
            font.bold: true
            font.pixelSize: 18
            onClicked: bar.running ? App.stop() : App.start()
            palette.button: bar.running ? "#8a2226" : "#1a6a49"
            palette.buttonText: "#ffffff"
        }
    }
}

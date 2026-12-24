import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Rectangle {
    id: box

    readonly property var info: App.modInfo
    readonly property bool valid: info.valid === true
    readonly property bool t2: App.settings.standard === 1
    readonly property bool sat: App.settings.standard === 2 || App.settings.standard === 3
    readonly property bool s2: App.settings.standard === 3
    readonly property bool ana: App.settings.standard === 4
    readonly property bool fm: ana && App.settings.anaSystem === 2
    readonly property var carriers: App.analogCarriers

    function mhz(hz) {
        return qsTr("%1 MHz").arg(Number(hz / 1e6).toFixed(3));
    }

    Layout.fillWidth: true
    implicitHeight: content.implicitHeight + 20
    radius: 4
    color: Theme.field
    border.color: valid ? Theme.panelBorder : Theme.onAir

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 10
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: box.fm ? qsTr("Carrier") : box.ana ? qsTr("Vision carrier") : qsTr("Useful bitrate")
                color: Theme.textDim
            }
            Item {
                Layout.fillWidth: true
            }
            Label {
                text: !box.valid ? "—" : box.ana ? box.mhz(App.frequencyHz) : box.info.tsBitrateText
                color: box.valid ? Theme.accent : Theme.textFaint
                font.family: Theme.monoFamily
                font.pixelSize: 20
                font.bold: true
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !box.valid
            wrapMode: Text.WordWrap
            color: Theme.onAir
            text: box.info.error ?? ""
        }

        GridLayout {
            visible: box.valid
            Layout.fillWidth: true
            columns: App.mobile ? 2 : 4
            columnSpacing: 10
            rowSpacing: 2

            Label {
                text: qsTr("Sample rate")
                color: Theme.textFaint
            }
            Label {
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: qsTr("%1 Msps").arg(Number(box.info.sampleRate / 1e6).toFixed(6))
            }
            Label {
                text: qsTr("Occupied")
                color: Theme.textFaint
            }
            Label {
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: qsTr("%1 MHz").arg(Number(box.info.occupiedBandwidth / 1e6).toFixed(3))
            }
            Label {
                text: box.t2 ? qsTr("T2 frame") : box.s2 ? qsTr("PLFRAME") : box.sat ? "" : qsTr("Frame")
                color: Theme.textFaint
            }
            Label {
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: box.sat && !box.s2 ? "" : box.ana ? qsTr("625 lines, 25 Hz")
                                                        : qsTr("%1 ms").arg(Number(box.info.frameMs).toFixed(2))
            }
            Label {
                visible: box.ana
                text: box.fm ? qsTr("Subcarrier") : qsTr("Sound")
                color: Theme.textFaint
            }
            Label {
                visible: box.ana
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: box.fm ? box.mhz(box.carriers.subcarrier) : box.mhz(box.carriers.sound + App.settings.fineOffsetKHz * 1e3)
            }
            Label {
                visible: box.ana
                text: box.fm ? qsTr("Deviation") : qsTr("NICAM")
                color: Theme.textFaint
            }
            Label {
                visible: box.ana
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: box.fm ? qsTr("%1 MHz/V").arg(Number(App.settings.anaFmDeviationMHz).toFixed(0))
                             : App.settings.anaNicam ? box.mhz(box.carriers.nicam + App.settings.fineOffsetKHz * 1e3) : qsTr("off")
            }
            Label {
                visible: !box.ana
                text: box.t2 ? qsTr("Layout") : box.sat ? qsTr("Shaping") : ""
                color: Theme.textFaint
            }
            Label {
                visible: !box.ana
                Layout.fillWidth: true
                font.family: Theme.monoFamily
                text: box.t2 ? qsTr("%1 sym · %2 FEC · %3 TI").arg(box.info.dataSymbols).arg(box.info.fecBlocks).arg(box.info.tiBlocks)
                      : box.sat ? qsTr("RRC %1 · %2 samples/symbol").arg(Number(box.info.rollOff).toFixed(2)).arg(box.info.samplesPerSymbol)
                      : ""
            }
        }
    }
}

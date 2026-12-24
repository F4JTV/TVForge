import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property var s: App.stats
    readonly property bool ana: App.analog

    function duration(sec) {
        const t = Math.floor(sec);
        const h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60, x = t % 60;
        return (h > 0 ? h + ":" : "") + String(m).padStart(2, "0") + ":" + String(x).padStart(2, "0");
    }

    title: qsTr("Signal")

    GridLayout {
        Layout.fillWidth: true
        columns: App.mobile ? 1 : 2
        columnSpacing: 16
        rowSpacing: 16

        SpectrumView {
            Layout.fillWidth: true
            Layout.preferredHeight: App.mobile ? 200 : 150
            values: App.spectrum
            spanHz: App.modInfo.sampleRate || 9.142857e6
            centreHz: App.frequencyHz
            traceColor: Theme.accent
            gridColor: Theme.panelBorder
            textColor: Theme.textFaint
        }

        ColumnLayout {
            Layout.fillWidth: App.mobile
            Layout.preferredWidth: App.mobile ? -1 : 260
            Layout.alignment: Qt.AlignTop
            spacing: 8

            Meter {
                label: panel.ana ? qsTr("Picture buffer") : qsTr("TS buffer")
                value: panel.s.tsFill ?? 0
                valueText: Math.round((panel.s.tsFill ?? 0) * 100) + " %"
            }
            Meter {
                label: qsTr("IQ buffer")
                value: panel.s.iqFill ?? 0
                valueText: Math.round((panel.s.iqFill ?? 0) * 100) + " %"
            }
            Meter {
                label: qsTr("Modulator load")
                value: panel.s.modLoad ?? 0
                valueText: Math.round((panel.s.modLoad ?? 0) * 100) + " %"
                barColor: (panel.s.modLoad ?? 0) > 0.85 ? Theme.warning : Theme.good
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                rowSpacing: 2
                columnSpacing: 8

                Label {
                    text: panel.ana ? qsTr("Source") : qsTr("Encoder")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    color: (panel.s.skippedFrames ?? 0) > 0 && App.settings.sourceType !== 2
                           ? Theme.warning : Theme.text
                    text: App.settings.sourceType === 2
                          ? App.formatRate(panel.s.inputBitrate ?? 0)
                          : qsTr("%1 fps").arg(Number(panel.s.encFps ?? 0).toFixed(1))
                }
                Label {
                    text: qsTr("Skipped frames")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                    visible: App.settings.sourceType !== 2
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    visible: App.settings.sourceType !== 2
                    color: (panel.s.skippedFrames ?? 0) > 0 ? Theme.warning : Theme.text
                    text: panel.s.skippedFrames ?? 0
                }
                Label {
                    text: panel.ana ? qsTr("Repeated pictures") : qsTr("TS underflows")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    color: (panel.s.tsUnderflows ?? 0) > 0 ? Theme.warning : Theme.text
                    text: panel.s.tsUnderflows ?? 0
                }
                Label {
                    visible: panel.ana
                    text: qsTr("Sound gaps")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    visible: panel.ana
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    color: (panel.s.audioGaps ?? 0) > 0 ? Theme.warning : Theme.text
                    text: panel.s.audioGaps ?? 0
                }
                Label {
                    text: qsTr("USB underruns")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    color: (panel.s.usbUnderruns ?? 0) > 0 ? Theme.warning : Theme.text
                    text: panel.s.usbUnderruns ?? 0
                }
                Label {
                    text: qsTr("Clipping")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    color: (panel.s.clip ?? 0) > 1e-4 ? Theme.warning : Theme.text
                    text: Number((panel.s.clip ?? 0) * 100).toFixed(3) + " %"
                }
                Label {
                    text: qsTr("On air")
                    color: Theme.textDim
                    font.pixelSize: Theme.smallSize
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.smallSize
                    text: panel.duration(panel.s.secondsOnAir ?? 0)
                }
            }
        }
    }
}

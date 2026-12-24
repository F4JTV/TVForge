import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FormGrid {
    FormLabel {
        text: qsTr("Stream URL")
    }
    SettingText {
        key: "url"
        placeholderText: "udp://@:1234"
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        textFormat: Text.PlainText
        text: qsTr("Examples:\n  udp://@:1234   (unicast or multicast MPEG-TS)\n  srt://:9000?mode=listener   (OBS: srt://<this PC>:9000)\nThe stream is decoded and re-encoded for the channel.")
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FormGrid {
    FormLabel {
        text: qsTr("Title")
    }
    SettingText {
        key: "patternTitle"
    }

    FormLabel {
        text: qsTr("Continuous tone")
    }
    SettingSwitch {
        key: "continuousTone"
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("EBU colour bars, grey scale, clock and a moving bar. A 1 kHz beep at -18 dBFS plays for 200 ms every second, together with the white flash, to check lip sync.")
    }
}

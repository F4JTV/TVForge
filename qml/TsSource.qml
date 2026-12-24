import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

FormGrid {
    FormLabel {
        text: qsTr("Transport stream")
    }
    FilePicker {
        key: "tsPath"
        dialogTitle: qsTr("Choose an MPEG-TS file")
        nameFilters: [qsTr("Transport streams (*.ts *.m2ts *.mts *.trp *.tp)"), qsTr("All files (*)")]
    }

    FormLabel {
        text: qsTr("Loop")
    }
    SettingSwitch {
        key: "loop"
    }

    Label {
        Layout.columnSpan: Theme.stackedForms ? 1 : 2
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: App.stats.overload ? Theme.warning : Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: App.stats.overload
              ? qsTr("The stream bitrate is above the channel capacity (%1): choose a more efficient modulation.").arg(App.modInfo.tsBitrateText)
              : qsTr("Sent unchanged (tables included), re-timed on its PCR and padded to %1. Its bitrate must stay below that value.").arg(App.modInfo.tsBitrateText)
    }
}

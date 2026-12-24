import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FormGrid {
    FormLabel {
        text: qsTr("Video file")
    }
    FilePicker {
        key: "filePath"
        dialogTitle: qsTr("Choose a video file")
        nameFilters: [qsTr("Video files (*.mp4 *.mkv *.mov *.avi *.webm *.ts *.m2ts *.mpg *.mpeg *.flv *.wmv)"),
            qsTr("All files (*)")]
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
        color: Theme.textFaint
        font.pixelSize: Theme.smallSize
        text: qsTr("The file is decoded and re-encoded with the settings below, at exactly the channel bitrate.")
    }
}

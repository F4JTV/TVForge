import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import TVForge.Backend

// Path field with a Browse button, bound to a settings key.
RowLayout {
    id: picker

    required property string key
    property string dialogTitle: qsTr("Choose a file")
    property var nameFilters: []
    property bool saveMode: false

    Layout.fillWidth: true
    spacing: 6

    // Android: the path is a content:// URI from the system picker, shown
    // by its file name and chosen with Browse only
    readonly property bool pickerOnly: App.platformName === "android"
    readonly property string path: App.settings[picker.key] ?? ""

    SettingText {
        visible: !picker.pickerOnly
        key: picker.key
        placeholderText: qsTr("No file selected")
    }
    Label {
        visible: picker.pickerOnly
        Layout.fillWidth: true
        elide: Text.ElideMiddle
        color: picker.path ? Theme.text : Theme.textFaint
        text: picker.path ? App.displayName(picker.path) : qsTr("No file selected")
    }
    Button {
        text: qsTr("Browse…")
        onClicked: dialog.open()
    }

    FileDialog {
        id: dialog
        title: picker.dialogTitle
        nameFilters: picker.nameFilters
        fileMode: picker.saveMode ? FileDialog.SaveFile : FileDialog.OpenFile
        onAccepted: App.settings[picker.key] = App.localPath(selectedFile)
    }
}

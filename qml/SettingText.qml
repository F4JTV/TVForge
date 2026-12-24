import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

TextField {
    id: field

    required property string key

    Layout.fillWidth: true
    text: App.settings[key]
    selectByMouse: true
    onEditingFinished: App.settings[key] = text
}

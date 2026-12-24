import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// On/off setting shown as a check box (clearer than a switch in the dark Fusion style).
CheckBox {
    required property string key

    // phones: take the row width so that a long text is elided instead of
    // widening the card past the screen
    Layout.fillWidth: App.mobile

    // stacked phone forms: something to read (and touch) beside the box
    text: App.mobile ? (checked ? qsTr("On") : qsTr("Off")) : ""
    checked: App.settings[key]
    onToggled: App.settings[key] = checked
}

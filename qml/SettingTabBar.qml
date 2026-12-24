import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// TabBar that selects an integer setting (the tab index).
TabBar {
    id: bar

    required property string key
    property var labels: []
    property var disabledIndexes: []

    Layout.fillWidth: true
    currentIndex: App.settings[key]

    Repeater {
        model: bar.labels
        TabButton {
            required property string modelData
            required property int index
            text: modelData
            enabled: bar.disabledIndexes.indexOf(index) < 0
            onClicked: App.settings[bar.key] = index
        }
    }
}

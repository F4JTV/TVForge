import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: panel

    readonly property int sourceType: App.settings.sourceType

    title: qsTr("Source")
    enabled: !App.running

    SettingTabBar {
        key: "sourceType"
        labels: [qsTr("Camera"), qsTr("File"), qsTr("TS"), qsTr("Pattern"), qsTr("Network")]
        disabledIndexes: App.analog ? [2] : []
    }

    Label {
        visible: App.analog && panel.sourceType === 2
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.onAir
        font.pixelSize: Theme.smallSize
        text: qsTr("A transport stream cannot be sent in analogue TV: choose another source.")
    }

    StackLayout {
        id: pages
        Layout.fillWidth: true
        // phones: as high as the page shown, not as the longest one
        Layout.preferredHeight: App.mobile && children[currentIndex] ? children[currentIndex].implicitHeight : -1
        currentIndex: panel.sourceType

        CameraSource {}
        FileSource {}
        TsSource {}
        PatternSource {}
        NetworkSource {}
    }
}

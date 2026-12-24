import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Card {
    id: card

    // the camera can be shown before transmitting
    readonly property bool canShowCamera: App.cameraPreviewAvailable && !App.running && App.settings.sourceType === 0

    title: qsTr("Preview")

    Rectangle {
        Layout.fillWidth: true
        // from the card, not from this item: its own width changes while the
        // layout is being computed
        Layout.preferredHeight: Math.round((card.width - 28) * 9 / 16)
        color: "#06080a"
        radius: 4

        PreviewView {
            anchors.fill: parent
            anchors.margins: 1
            controller: App
            visible: App.running ? App.settings.sourceType !== 2 : App.cameraPreview
        }
        Label {
            anchors.centerIn: parent
            visible: App.running ? App.settings.sourceType === 2 : !App.cameraPreview
            color: Theme.textFaint
            text: App.settings.sourceType === 2 && App.running ? qsTr("Transport stream sent as is")
                                                               : qsTr("Preview appears during transmission")
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        maximumLineCount: App.mobile ? 3 : 1
        elide: Text.ElideRight
        color: Theme.textDim
        font.pixelSize: Theme.smallSize
        visible: text.length > 0
        text: App.running ? App.stats.mediaStatus : App.cameraPreview ? App.cameraPreviewStatus : ""
    }
    Button {
        Layout.fillWidth: true
        visible: card.canShowCamera
        text: App.cameraPreview ? qsTr("Hide the camera") : qsTr("Show the camera")
        onClicked: App.cameraPreview = !App.cameraPreview
    }
}

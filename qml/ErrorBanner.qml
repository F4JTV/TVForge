import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Rectangle {
    id: banner

    readonly property string message: App.lastError

    Layout.fillWidth: true
    implicitHeight: visible ? row.implicitHeight + 16 : 0
    visible: message.length > 0
    color: "#3a1416"
    border.color: Theme.onAir
    radius: Theme.radius

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: 8
        anchors.leftMargin: 14
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: banner.message
            color: "#ffd7d4"
        }
        Button {
            text: qsTr("Dismiss")
            onClicked: App.clearError()
        }
    }
}

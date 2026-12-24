import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: card

    property alias title: titleLabel.text
    default property alias content: body.data
    property alias headerItems: headerExtra.data

    Layout.fillWidth: true
    implicitWidth: 360
    implicitHeight: column.implicitHeight + 28
    color: Theme.panel
    border.color: Theme.panelBorder
    radius: Theme.radius

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Label {
                id: titleLabel
                color: Theme.textDim
                font.pixelSize: Theme.smallSize
                font.bold: true
                font.letterSpacing: 1.2
                font.capitalization: Font.AllUppercase
            }
            Item {
                Layout.fillWidth: true
            }
            RowLayout {
                id: headerExtra
                spacing: 6
            }
        }

        ColumnLayout {
            id: body
            Layout.fillWidth: true
            spacing: 8
        }
    }
}

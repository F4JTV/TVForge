import QtQuick
import QtQuick.Templates as T

T.TabButton {
    id: control

    implicitWidth: Math.max(48, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: 48
    leftPadding: 2
    rightPadding: 2
    font.pixelSize: 14

    contentItem: Text {
        text: control.text
        font.family: control.font.family
        font.pixelSize: control.font.pixelSize
        font.bold: control.checked
        color: control.checked ? control.palette.highlight : control.palette.windowText
        opacity: control.enabled ? 1 : 0.35
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 10
    }

    background: Rectangle {
        radius: 10
        color: control.checked ? control.palette.midlight : control.down ? control.palette.mid : "transparent"
    }
}

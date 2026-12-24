import QtQuick
import QtQuick.Templates as T

// Touch style: at least 48 pixels high (Android accessibility guideline).
T.Button {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
    padding: 8
    leftPadding: 16
    rightPadding: 16

    contentItem: Text {
        text: control.text
        font: control.font
        color: control.palette.buttonText
        opacity: control.enabled ? 1 : 0.45
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        implicitWidth: 64
        implicitHeight: 48
        radius: 10
        color: control.down ? Qt.lighter(control.palette.button, 1.45) : control.palette.button
        border.color: control.visualFocus ? control.palette.highlight : Qt.lighter(control.palette.button, 1.6)
    }
}

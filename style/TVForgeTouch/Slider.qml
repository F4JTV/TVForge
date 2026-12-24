import QtQuick
import QtQuick.Templates as T

T.Slider {
    id: control

    implicitWidth: 160
    implicitHeight: 48

    handle: Rectangle {
        implicitWidth: 30
        implicitHeight: 30
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: 15
        opacity: control.enabled ? 1 : 0.45
        color: control.pressed ? "#ffffff" : control.palette.highlight
        border.width: 3
        border.color: control.palette.window
    }

    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        width: control.availableWidth
        height: 8
        radius: 4
        color: "#3c424e"

        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            radius: 4
            color: control.palette.highlight
        }
    }
}

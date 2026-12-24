import QtQuick
import QtQuick.Templates as T

// Touch style: 48 pixel row, large box, long texts wrap.
T.CheckBox {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(48, implicitContentHeight + topPadding + bottomPadding, implicitIndicatorHeight + topPadding + bottomPadding)
    padding: 6
    leftPadding: 0
    rightPadding: 0
    spacing: 12

    indicator: Rectangle {
        implicitWidth: 28
        implicitHeight: 28
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: 7
        opacity: control.enabled ? 1 : 0.45
        color: control.checked ? control.palette.highlight : control.palette.base
        border.width: 2
        border.color: control.checked ? control.palette.highlight : control.down ? control.palette.text : "#5d6470"

        Tick {
            anchors.centerIn: parent
            visible: control.checked
            color: control.palette.highlightedText
        }
    }

    contentItem: Text {
        leftPadding: control.indicator.width + control.spacing
        text: control.text
        font: control.font
        color: control.palette.windowText
        opacity: control.enabled ? 1 : 0.45
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
    }
}

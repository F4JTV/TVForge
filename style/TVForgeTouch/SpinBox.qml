import QtQuick
import QtQuick.Templates as T

// Touch style: large - and + keys on both sides of the value.
T.SpinBox {
    id: control

    implicitWidth: Math.max(180, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: 48
    leftPadding: 60
    rightPadding: 60

    validator: IntValidator {
        locale: control.locale.name
        bottom: Math.min(control.from, control.to)
        top: Math.max(control.from, control.to)
    }

    contentItem: TextInput {
        text: control.displayText
        font: control.font
        color: control.palette.text
        opacity: control.enabled ? 1 : 0.45
        selectionColor: control.palette.highlight
        selectedTextColor: control.palette.highlightedText
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
        inputMethodHints: control.inputMethodHints
    }

    down.indicator: Rectangle {
        implicitWidth: 56
        width: 56
        height: control.height
        radius: 10
        color: control.down.pressed ? Qt.lighter(control.palette.button, 1.45) : control.palette.button
        opacity: enabled ? 1 : 0.45
        border.color: "#3c424e"

        Rectangle {
            anchors.centerIn: parent
            width: 18
            height: 3
            radius: 1.5
            color: control.palette.buttonText
        }
    }

    up.indicator: Rectangle {
        implicitWidth: 56
        x: control.width - width
        width: 56
        height: control.height
        radius: 10
        color: control.up.pressed ? Qt.lighter(control.palette.button, 1.45) : control.palette.button
        opacity: enabled ? 1 : 0.45
        border.color: "#3c424e"

        Rectangle {
            anchors.centerIn: parent
            width: 18
            height: 3
            radius: 1.5
            color: control.palette.buttonText
        }
        Rectangle {
            anchors.centerIn: parent
            width: 3
            height: 18
            radius: 1.5
            color: control.palette.buttonText
        }
    }

    background: Rectangle {
        radius: 10
        color: control.palette.base
        border.color: control.activeFocus ? control.palette.highlight : "#3c424e"
    }
}

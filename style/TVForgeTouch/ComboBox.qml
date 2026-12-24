import QtQuick
import QtQuick.Templates as T

// Touch style: the list opens as a sheet at the bottom of the screen, over
// its whole width, with 52 pixel rows.
T.ComboBox {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: 12
    rightPadding: 38
    topPadding: 8
    bottomPadding: 8

    delegate: T.ItemDelegate {
        id: row

        required property var model
        required property int index
        readonly property bool current: control.currentIndex === index

        width: ListView.view ? ListView.view.width : 0
        implicitHeight: Math.max(52, implicitContentHeight + topPadding + bottomPadding)
        leftPadding: 20
        rightPadding: 52
        topPadding: 10
        bottomPadding: 10
        text: model[control.textRole] ?? model.modelData ?? ""
        font: control.font

        contentItem: Text {
            text: row.text
            font: row.font
            color: row.current ? control.palette.highlight : control.palette.text
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }
        background: Rectangle {
            color: row.down ? control.palette.midlight : "transparent"
        }
        Tick {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            visible: row.current
            color: control.palette.highlight
        }
    }

    indicator: Chevron {
        x: control.width - width - 12
        y: (control.height - height) / 2
        opacity: control.enabled ? 1 : 0.45
        color: control.palette.text
    }

    contentItem: Text {
        text: control.displayText
        font: control.font
        color: control.palette.text
        opacity: control.enabled ? 1 : 0.45
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        implicitWidth: 100
        implicitHeight: 48
        radius: 10
        color: control.down ? control.palette.midlight : control.palette.button
        border.color: control.visualFocus ? control.palette.highlight : "#3c424e"
    }

    popup: T.Popup {
        id: sheet

        parent: T.Overlay.overlay
        width: parent ? Math.min(parent.width, 640) : 0
        height: parent ? Math.min(list.contentHeight + topPadding + bottomPadding, parent.height * 0.8) : 0
        x: parent ? (parent.width - width) / 2 : 0
        y: parent ? parent.height - height : 0
        modal: true
        dim: true
        topPadding: 24
        bottomPadding: 16

        T.Overlay.modal: Rectangle {
            color: "#a0000000"
        }

        enter: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: 120
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "opacity"
                from: 1
                to: 0
                duration: 90
            }
        }

        contentItem: ListView {
            id: list
            clip: true
            model: control.delegateModel
            currentIndex: control.currentIndex
            boundsBehavior: Flickable.StopAtBounds
        }

        background: Rectangle {
            color: control.palette.window
            radius: 18
            border.color: "#3c424e"

            // square bottom corners, against the edge of the screen
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: parent.radius
                color: parent.color
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 10
                width: 40
                height: 4
                radius: 2
                color: "#5d6470"
            }
        }
    }
}

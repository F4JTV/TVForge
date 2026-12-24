import QtQuick

// Check mark, drawn so that it does not depend on the fonts of the phone.
Item {
    id: tick

    property color color: "black"

    implicitWidth: 18
    implicitHeight: 18

    Rectangle {
        x: 1.2
        y: 10
        width: 8
        height: 2.6
        radius: 1.3
        rotation: 45
        antialiasing: true
        color: tick.color
    }
    Rectangle {
        x: 4.9
        y: 7.7
        width: 13
        height: 2.6
        radius: 1.3
        rotation: -50
        antialiasing: true
        color: tick.color
    }
}

import QtQuick

// Downward arrow of the drop-down lists.
Item {
    id: chevron

    property color color: "white"

    implicitWidth: 16
    implicitHeight: 16

    Rectangle {
        x: 1
        y: 7
        width: 9
        height: 2
        radius: 1
        rotation: 45
        antialiasing: true
        color: chevron.color
    }
    Rectangle {
        x: 6
        y: 7
        width: 9
        height: 2
        radius: 1
        rotation: -45
        antialiasing: true
        color: chevron.color
    }
}

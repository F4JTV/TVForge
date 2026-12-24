import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Vertically scrollable column of cards.
ScrollView {
    id: view

    default property alias cards: column.data

    Layout.fillWidth: true
    Layout.fillHeight: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        id: column
        width: view.availableWidth
        spacing: Theme.spacing
    }
}

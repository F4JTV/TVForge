import QtQuick
import QtQuick.Layouts
import TVForge.Backend

// Label / control pairs. On a phone held upright the label goes above its
// control, which then gets the whole width.
GridLayout {
    Layout.fillWidth: true
    columns: Theme.stackedForms ? 1 : 2
    columnSpacing: 12
    rowSpacing: Theme.stackedForms ? 4 : App.mobile ? 10 : 6
}

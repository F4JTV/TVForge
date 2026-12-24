import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

Label {
    Layout.fillWidth: Theme.stackedForms
    Layout.preferredWidth: Theme.stackedForms ? -1 : Theme.labelWidth
    Layout.topMargin: Theme.stackedForms ? 8 : 0
    Layout.alignment: Qt.AlignVCenter
    color: Theme.textDim
    elide: Text.ElideRight
    Component.onCompleted: {
        if (App.mobile)
            font.pixelSize = 14;
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// ComboBox bound to a settings key. When 'values' is set (any array-like,
// including C++ lists), the setting holds values[index]; otherwise it holds
// the index itself.
ComboBox {
    id: combo

    required property string key
    property var values: undefined

    readonly property bool mapped: values !== undefined && values !== null
    readonly property var valueList: mapped ? Array.from(values) : []
    readonly property var current: App.settings[key]
    readonly property int wantedIndex: mapped ? valueList.indexOf(current) : current

    // A model change resets the selection inside ComboBox, after our binding
    // has been evaluated: re-apply the setting once the model is in place.
    function resync() {
        if (currentIndex !== wantedIndex)
            currentIndex = wantedIndex;
    }

    Layout.fillWidth: true
    currentIndex: wantedIndex
    onWantedIndexChanged: resync()
    onCountChanged: Qt.callLater(resync)
    onModelChanged: Qt.callLater(resync)
    onActivated: index => App.settings[key] = mapped ? valueList[index] : index
}

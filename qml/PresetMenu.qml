import QtQuick
import QtQuick.Controls
import TVForge.Backend

// Drop-down list used as a menu: it applies an entry but never shows one as
// the current choice.
ComboBox {
    id: menu

    property int listWidth: 330

    function clear() {
        currentIndex = -1;
    }

    implicitWidth: 180
    enabled: !App.running
    currentIndex: -1
    onActivated: Qt.callLater(clear)
    onModelChanged: Qt.callLater(clear)

    // desktop: the entries are wider than the button (the touch style opens
    // its list over the whole screen width by itself)
    Binding {
        target: menu.popup
        property: "width"
        value: menu.listWidth
        when: !App.mobile
    }
}

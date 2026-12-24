import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// The two preset menus of the modulation card (amateur DATV/ATV presets and
// presets of the selected standard).
GridLayout {
    id: combos

    required property int standard
    property bool stretch: false

    columns: Theme.stackedForms ? 1 : 2
    columnSpacing: 6
    rowSpacing: 8

    PresetMenu {
        Layout.fillWidth: combos.stretch
        listWidth: 430
        model: App.amateurPresets
        displayText: App.mobile ? qsTr("Amateur DATV / ATV preset…") : qsTr("DATV / ATV…")
        onActivated: index => App.applyAmateurPreset(index)
        ToolTip.visible: hovered && !App.mobile
        ToolTip.text: qsTr("Amateur television presets: mode, frequency and encoding")
    }
    PresetMenu {
        Layout.fillWidth: combos.stretch
        listWidth: 330
        model: [App.dvbtPresets, App.t2Presets, App.sPresets, App.s2Presets, App.anaPresets][combos.standard] ?? []
        displayText: qsTr("Load a preset…")
        onActivated: index => App.applyPreset(index)
    }
}

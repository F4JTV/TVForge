pragma Singleton
import QtQuick
import TVForge.Backend

QtObject {
    readonly property color background: "#121519"
    readonly property color panel: "#1a1e24"
    readonly property color panelBorder: "#272c35"
    readonly property color field: "#12151a"
    readonly property color text: "#e6e8eb"
    readonly property color textDim: "#8b929e"
    readonly property color textFaint: "#5d6470"
    readonly property color accent: "#4fc3f7"
    readonly property color onAir: "#ff453a"
    readonly property color warning: "#ffb020"
    readonly property color good: "#30d158"
    readonly property string monoFamily: Qt.platform.os === "windows" ? "Consolas"
                                       : Qt.platform.os === "android" ? "monospace"
                                       : "DejaVu Sans Mono"
    readonly property int radius: App.mobile ? 12 : 6
    readonly property int spacing: 10
    readonly property int labelWidth: App.mobile ? 150 : 128
    readonly property int smallSize: App.mobile ? 13 : 11   // notes, statistics

    // Phone held upright: forms on one column. Set by Main.qml.
    property bool stackedForms: false
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

ApplicationWindow {
    id: window

    width: App.mobile ? 412 : 1480
    height: App.mobile ? 900 : 940
    minimumWidth: App.mobile ? 320 : 1180
    minimumHeight: App.mobile ? 480 : 720
    visible: true
    // Android: no status or navigation bar (swipe from an edge to show them)
    visibility: App.platformName === "android" ? Window.FullScreen : Window.AutomaticVisibility
    title: App.onAir ? qsTr("TVForge — ON AIR") : qsTr("TVForge")
    color: Theme.background

    palette.window: Theme.panel
    palette.windowText: Theme.text
    palette.base: Theme.field
    palette.alternateBase: Theme.panel
    palette.text: Theme.text
    palette.placeholderText: Theme.textFaint
    palette.button: "#262b33"
    palette.buttonText: Theme.text
    palette.brightText: "#ffffff"
    palette.highlight: Theme.accent
    palette.highlightedText: "#0a0c10"
    palette.light: "#3c424e"
    palette.midlight: "#303640"
    palette.mid: "#22262e"
    palette.dark: "#0e1014"
    palette.shadow: "#000000"
    palette.toolTipBase: Theme.field
    palette.toolTipText: Theme.text
    palette.disabled.text: Theme.textFaint
    palette.disabled.windowText: Theme.textFaint
    palette.disabled.buttonText: Theme.textFaint

    Component.onCompleted: {
        if (App.mobile)
            font.pixelSize = 16;
    }

    Binding {
        target: Theme
        property: "stackedForms"
        value: App.mobile && window.width < 600
    }

    header: Loader {
        sourceComponent: App.mobile ? mobileHeader : desktopHeader
    }

    Component {
        id: desktopHeader
        HeaderBar {}
    }
    Component {
        id: mobileHeader
        MobileHeader {}
    }

    Loader {
        anchors.fill: parent
        anchors.margins: App.mobile ? 0 : Theme.spacing
        sourceComponent: App.mobile ? mobileLayout : desktopLayout
    }

    Component {
        id: desktopLayout
        DesktopLayout {}
    }
    Component {
        id: mobileLayout
        MobileLayout {}
    }
}

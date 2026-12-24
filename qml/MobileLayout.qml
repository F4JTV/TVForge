import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Phone / tablet layout: one page per step, chosen with the tab bar at the
// bottom; the transmit button and the meters stay visible in the header.
ColumnLayout {
    spacing: 0

    ErrorBanner {
        Layout.margins: Theme.spacing
        Layout.bottomMargin: 0
    }

    StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.margins: Theme.spacing
        currentIndex: tabs.currentIndex

        PanelColumn {
            SourcePanel {}
            PreviewCard {}
        }
        PanelColumn {
            EncodingPanel {}
            ServicePanel {}
        }
        PanelColumn {
            ModulationPanel {}
        }
        PanelColumn {
            RfPanel {}
        }
        PanelColumn {
            StatusPanel {}
        }
    }

    TabBar {
        id: tabs
        Layout.fillWidth: true
        Layout.margins: 6
        Layout.topMargin: 0
        Component.onCompleted: currentIndex = App.settings.mobileTab
        onCurrentIndexChanged: App.settings.mobileTab = currentIndex

        TabButton {
            implicitHeight: 58
            font.pixelSize: 15
            text: qsTr("Source")
        }
        TabButton {
            implicitHeight: 58
            font.pixelSize: 15
            text: qsTr("Encoding")
        }
        TabButton {
            implicitHeight: 58
            font.pixelSize: 15
            text: qsTr("Mode")
        }
        TabButton {
            implicitHeight: 58
            font.pixelSize: 15
            text: qsTr("RF")
        }
        TabButton {
            implicitHeight: 58
            font.pixelSize: 15
            text: qsTr("Signal")
        }
    }
}

import QtQuick
import QtQuick.Layouts

// Desktop layout: three columns of cards above the signal panel.
ColumnLayout {
    spacing: Theme.spacing

    ErrorBanner {}

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spacing

        PanelColumn {
            Layout.preferredWidth: 420
            SourcePanel {}
            PreviewCard {}
        }
        PanelColumn {
            Layout.preferredWidth: 460
            EncodingPanel {}
            ServicePanel {}
        }
        PanelColumn {
            Layout.preferredWidth: 520
            ModulationPanel {}
            RfPanel {}
        }
    }

    StatusPanel {}
}

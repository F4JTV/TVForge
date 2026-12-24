import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Phones: - / + keys beside a slider, for exact steps with a finger.
Button {
    visible: App.mobile
    Layout.preferredWidth: 48
    font.pixelSize: 22
    autoRepeat: true
}

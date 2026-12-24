import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import TVForge.Backend

// Integer or decimal entry bound to a settings key, with optional hex display.
TextField {
    id: field

    required property string key
    property bool hex: false
    property real minimum: 0
    property real maximum: 65535
    property int decimals: 0

    readonly property real current: App.settings[key]

    function format(v) {
        if (hex)
            return "0x" + Math.round(v).toString(16).toUpperCase().padStart(4, "0");
        return decimals > 0 ? Number(v).toFixed(decimals) : String(Math.round(v));
    }

    Layout.fillWidth: true
    font.family: Theme.monoFamily
    text: format(current)
    selectByMouse: true
    inputMethodHints: Qt.ImhFormattedNumbersOnly
    onEditingFinished: {
        const t = text.trim();
        let v = t.toLowerCase().startsWith("0x") ? parseInt(t, 16) : Number(t.replace(",", "."));
        if (isNaN(v))
            v = current;
        v = Math.min(maximum, Math.max(minimum, v));
        if (decimals === 0)
            v = Math.round(v);
        App.settings[key] = v;
        text = Qt.binding(() => format(current));
    }
}

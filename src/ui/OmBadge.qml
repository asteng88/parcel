import QtQuick

// Native Omarchy Badge (spec/components/lists.md).
// tone: "" (neutral glass), "accent", "success", "warning", "urgent", "muted".
// filled: solid tone background with theme.background text (for high-signal counts/updates).
Rectangle {
    id: root

    property string text: ""
    property string tone: ""
    property bool filled: false

    readonly property color toneColor: {
        switch (tone) {
        case "accent": return theme.accentColor
        case "success": return theme.success
        case "warning": return theme.warning
        case "urgent": return theme.urgent
        case "muted": return theme.textDim
        }
        return theme.foreground
    }
    readonly property bool neutral: tone === "" && !filled

    radius: theme.smallRadius
    color: filled ? toneColor
         : neutral ? theme.normalFill
         : theme.withAlpha(toneColor, theme.selectedFillAlpha)
    border.width: neutral ? Math.max(1, theme.normalBorderWidth) : 0
    border.color: neutral ? theme.withAlpha(theme.foreground, 0.22) : "transparent"

    implicitHeight: Math.ceil(label.implicitHeight) + theme.space(4)
    implicitWidth: Math.max(implicitHeight, Math.ceil(label.implicitWidth) + theme.space(12))

    Text {
        id: label
        anchors.centerIn: parent
        textFormat: Text.PlainText
        text: root.text
        color: root.filled ? theme.background : root.toneColor
        font.family: theme.fontFamily
        font.pixelSize: theme.fontCaption
        font.bold: true
    }
}

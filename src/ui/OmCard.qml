import QtQuick

// Native Omarchy flat glass container / status card.
// tone: "" (neutral glass), "accent", "success", "warning", "urgent".
Rectangle {
    id: root

    property string tone: ""

    readonly property color toneColor: {
        switch (tone) {
        case "accent": return theme.accentColor
        case "success": return theme.success
        case "warning": return theme.warning
        case "urgent": return theme.urgent
        }
        return theme.foreground
    }

    radius: theme.radius
    color: tone === "" ? theme.normalFill : theme.withAlpha(toneColor, 0.06)
    border.width: Math.max(1, theme.normalBorderWidth)
    border.color: tone === "" ? theme.track : theme.withAlpha(toneColor, 0.65)

    Behavior on color { ColorAnimation { duration: theme.duration(120) } }
    Behavior on border.color { ColorAnimation { duration: theme.duration(120) } }
}

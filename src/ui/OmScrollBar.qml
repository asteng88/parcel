import QtQuick
import QtQuick.Controls

// Native Omarchy flat thin scrollbar (spec/tokens.md: scrollbarThickness = 6).
ScrollBar {
    id: root
    implicitWidth: theme.space(6)
    implicitHeight: theme.space(6)
    padding: 0

    contentItem: Rectangle {
        implicitWidth: theme.space(6)
        implicitHeight: theme.space(6)
        radius: theme.smallRadius
        color: root.pressed ? theme.withAlpha(theme.foreground, 0.36)
             : root.hovered ? theme.withAlpha(theme.foreground, 0.24)
             : theme.track
        opacity: root.active || root.hovered || root.pressed ? 1.0 : 0.7
        Behavior on color { ColorAnimation { duration: theme.duration(120) } }
    }

    background: Item {}
}

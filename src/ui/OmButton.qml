import QtQuick

// Native Omarchy foreground-glass button (spec/components.md).
// Idle controls are foreground-tinted glass; accent marks chosen/primary actions,
// urgent marks destructive actions. Press gives a subtle 0.97 scale.
Rectangle {
    id: root

    property string text: ""
    property bool bordered: true
    property bool primary: false
    property bool urgent: false
    property bool selected: false
    property bool compact: false
    property bool focusable: true
    property int fontSize: compact ? theme.fontBodySmall : theme.fontBody
    property int horizontalPadding: theme.space(compact ? 10 : 12)
    property int verticalPadding: theme.space(compact ? 5 : 6)

    signal clicked()

    readonly property bool hot: enabled && (mouse.containsMouse || (focusable && activeFocus))
    readonly property bool pressed: enabled && mouse.pressed
    readonly property color toneInk: urgent ? theme.urgent : ((primary || selected) ? theme.accentColor : theme.foreground)

    activeFocusOnTab: focusable && enabled
    Keys.onReturnPressed: if (enabled) root.clicked()
    Keys.onEnterPressed: if (enabled) root.clicked()

    implicitWidth: Math.ceil(label.implicitWidth) + horizontalPadding * 2 + 2
    implicitHeight: Math.max(theme.space(compact ? 26 : 30), Math.ceil(label.implicitHeight) + verticalPadding * 2 + 2)
    radius: theme.radius
    opacity: enabled ? 1.0 : 0.55

    color: {
        if (!enabled)
            return theme.normalFill
        if (pressed)
            return urgent ? theme.withAlpha(theme.urgent, 0.28)
                 : primary ? theme.withAlpha(theme.accentColor, 0.26)
                 : theme.pressedFill
        if (hot)
            return urgent ? theme.withAlpha(theme.urgent, 0.20)
                 : primary ? theme.withAlpha(theme.accentColor, 0.20)
                 : theme.hoverFill
        if (primary)
            return theme.withAlpha(theme.accentColor, 0.14)
        if (urgent)
            return theme.withAlpha(theme.urgent, 0.10)
        if (selected)
            return theme.selectedFill
        return bordered ? theme.normalFill : "transparent"
    }

    border.width: {
        if (hot || bordered || primary || urgent)
            return Math.max(1, theme.normalBorderWidth)
        if (selected && theme.selectedBorderWidth > 0)
            return theme.selectedBorderWidth
        return 0
    }

    border.color: {
        if (!enabled)
            return theme.track
        if (urgent)
            return hot ? theme.urgent : theme.withAlpha(theme.urgent, 0.65)
        if (primary)
            return hot ? theme.accentColor : theme.withAlpha(theme.accentColor, 0.85)
        if (hot)
            return focusable && activeFocus ? theme.accentColor : theme.hoverBorder
        if (selected)
            return theme.selectedBorderWidth > 0 ? theme.selectedBorder : theme.normalBorder
        return bordered ? theme.normalBorder : "transparent"
    }

    Behavior on color { ColorAnimation { duration: theme.duration(120) } }
    Behavior on border.color { ColorAnimation { duration: theme.duration(120) } }

    scale: pressed ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: theme.duration(160); easing.type: Easing.OutCubic } }

    Text {
        id: label
        anchors.fill: parent
        anchors.leftMargin: root.horizontalPadding
        anchors.rightMargin: root.horizontalPadding
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
        text: root.text
        color: !root.enabled ? theme.textDim
             : root.urgent ? theme.urgent
             : (root.primary || root.selected) ? theme.selectedText
             : theme.foreground
        font.family: theme.fontFamily
        font.pixelSize: root.fontSize
        font.bold: root.primary || root.selected || root.urgent
        elide: Text.ElideRight
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        scale: 1 / root.scale
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}

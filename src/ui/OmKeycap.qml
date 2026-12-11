import QtQuick

// Native Omarchy Keycap (spec/components/navigation.md).
Rectangle {
    id: root

    property string keyText: ""

    implicitHeight: theme.space(20)
    implicitWidth: Math.max(implicitHeight, Math.ceil(label.implicitWidth) + theme.space(10))
    radius: theme.smallRadius
    color: theme.normalFill
    border.width: Math.max(1, theme.normalBorderWidth)
    border.color: theme.normalBorder

    Text {
        id: label
        anchors.centerIn: parent
        textFormat: Text.PlainText
        text: root.keyText
        color: theme.foreground
        font.family: theme.fontFamily
        font.pixelSize: theme.fontCaption
        font.bold: true
    }
}

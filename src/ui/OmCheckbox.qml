import QtQuick

// Native Omarchy Checkbox / Radio (spec/components/forms.md).
// Foreground-glass box with accent check (or circle with accent dot when exclusive: true).
Item {
    id: root

    property string label: ""
    property bool checked: false
    property bool exclusive: false
    property int fontSize: theme.fontBody

    signal toggled()

    readonly property int boxSize: theme.space(16)
    readonly property bool hot: enabled && (mouse.containsMouse || activeFocus)

    activeFocusOnTab: enabled
    Keys.onSpacePressed: if (enabled) root.toggled()
    Keys.onReturnPressed: if (enabled) root.toggled()
    Keys.onEnterPressed: if (enabled) root.toggled()

    implicitWidth: boxSize + (label.length > 0 ? theme.space(8) + labelText.implicitWidth : 0)
    implicitHeight: Math.max(boxSize, labelText.implicitHeight)

    Rectangle {
        id: box
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: root.boxSize
        height: root.boxSize
        opacity: root.enabled ? 1.0 : 0.45
        radius: root.exclusive ? root.boxSize / 2 : theme.smallRadius
        color: root.hot ? theme.hoverFill : (root.checked ? theme.selectedFill : theme.normalFill)
        border.width: Math.max(1, theme.normalBorderWidth)
        border.color: root.hot ? theme.accentColor
                    : root.checked ? theme.accentColor
                    : theme.normalBorder

        Behavior on color { ColorAnimation { duration: theme.duration(120) } }
        Behavior on border.color { ColorAnimation { duration: theme.duration(120) } }

        Text {
            anchors.centerIn: parent
            visible: root.checked && !root.exclusive
            textFormat: Text.PlainText
            text: "✓"
            color: theme.accentColor
            font.family: theme.fontFamily
            font.pixelSize: Math.round(root.boxSize * 0.8)
            font.bold: true
        }

        Rectangle {
            readonly property int dotSize: Math.max(6, Math.round(root.boxSize * 0.48))
            anchors.centerIn: parent
            visible: root.checked && root.exclusive
            width: dotSize
            height: dotSize
            radius: dotSize / 2
            color: theme.accentColor
        }
    }

    Text {
        id: labelText
        visible: root.label.length > 0
        anchors.left: box.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: theme.space(8)
        textFormat: Text.PlainText
        text: root.label
        color: root.enabled ? theme.foreground : theme.textFaint
        font.family: theme.fontFamily
        font.pixelSize: root.fontSize
        wrapMode: Text.Wrap
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.toggled()
    }
}

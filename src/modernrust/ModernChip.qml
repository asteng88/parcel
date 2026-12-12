import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property string text: ""
    property string iconName: ""
    property string swatchColor: ""
    property bool selected: false
    property bool compact: false
    signal clicked()

    implicitWidth: row.implicitWidth + (compact ? 16 : 22)
    implicitHeight: compact ? 26 : 30
    radius: Math.round(height / 2)
    color: selected ? theme.accentBg : (ma.containsMouse ? theme.surfaceHover : theme.surface)
    border.width: 1
    border.color: selected ? theme.accentBorder : (ma.containsMouse ? theme.borderStrong : theme.border)
    opacity: enabled ? 1.0 : 0.5

    Behavior on color { ColorAnimation { duration: 110 } }
    Behavior on border.color { ColorAnimation { duration: 110 } }

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            visible: root.swatchColor.length > 0
            Layout.preferredWidth: 10
            Layout.preferredHeight: 10
            radius: 5
            color: root.swatchColor.length > 0 ? root.swatchColor : "transparent"
            border.width: 1
            border.color: theme.borderStrong
        }

        ModernIcon {
            visible: root.iconName.length > 0
            name: root.iconName
            size: root.compact ? 12 : 13
            color: root.selected ? theme.accent : theme.textMuted
        }

        Label {
            text: root.text
            color: root.selected ? theme.accent : theme.text
            font.pixelSize: root.compact ? 11 : 12
            font.weight: root.selected ? Font.DemiBold : Font.Medium
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}

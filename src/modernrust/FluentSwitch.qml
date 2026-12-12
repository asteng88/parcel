import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property bool checked: false
    property string text: ""
    property string description: ""
    property string iconName: ""
    signal toggled(bool checked)

    implicitWidth: row.implicitWidth
    implicitHeight: Math.max(24, row.implicitHeight)
    opacity: enabled ? 1.0 : 0.55

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        // Windows 11 / ModernRust 38x20 Fluent toggle track
        Rectangle {
            id: track
            Layout.preferredWidth: 38
            Layout.preferredHeight: 20
            radius: 10
            color: root.checked
                   ? (ma.containsMouse ? theme.accentHover : theme.accent)
                   : (ma.containsMouse ? theme.surfaceHover : theme.surfaceAlt)
            border.width: root.checked ? 0 : 1
            border.color: ma.containsMouse ? theme.borderStrong : theme.border

            Behavior on color { ColorAnimation { duration: 140 } }

            Rectangle {
                id: knob
                readonly property int baseSize: ma.pressed ? 14 : (ma.containsMouse ? 14 : 12)
                width: ma.pressed ? 16 : baseSize
                height: baseSize
                radius: Math.round(height / 2)
                y: Math.round((parent.height - height) / 2)
                x: root.checked ? (parent.width - width - 3) : 4
                color: root.checked ? theme.accentForeground : theme.textMuted

                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                Behavior on width { NumberAnimation { duration: 90 } }
                Behavior on height { NumberAnimation { duration: 90 } }
                Behavior on color { ColorAnimation { duration: 140 } }
            }
        }

        ModernIcon {
            visible: root.iconName.length > 0
            name: root.iconName
            size: 15
            color: root.checked ? theme.accent : theme.textMuted
        }

        ColumnLayout {
            visible: root.text.length > 0 || root.description.length > 0
            spacing: 1

            Label {
                visible: root.text.length > 0
                text: root.text
                color: theme.text
                font.pixelSize: 13
                font.weight: Font.Medium
            }

            Label {
                visible: root.description.length > 0
                text: root.description
                color: theme.textMuted
                font.pixelSize: 11
                wrapMode: Text.WordWrap
            }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            root.checked = !root.checked
            root.toggled(root.checked)
        }
    }
}

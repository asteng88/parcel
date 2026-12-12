import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: root

    // value < 0 => indeterminate; 0.0..1.0 => determinate
    property real value: -1
    property string role: "primary"
    property bool showPercentage: false
    property int barHeight: 6

    readonly property bool indeterminate: value < 0
    readonly property real clampedValue: Math.max(0, Math.min(1, value))

    function fillColor() {
        switch (role) {
        case "success": return theme.success
        case "warning": return theme.warning
        case "danger": return theme.dangerSolid
        case "info": return theme.info
        default: return theme.accent
        }
    }

    spacing: 8
    implicitHeight: Math.max(barHeight, pctLabel.visible ? pctLabel.implicitHeight : barHeight)

    Rectangle {
        id: track
        Layout.fillWidth: true
        Layout.preferredHeight: root.barHeight
        radius: Math.round(root.barHeight / 2)
        color: theme.surfaceAlt
        border.width: 1
        border.color: theme.border
        clip: true

        // Determinate fill
        Rectangle {
            visible: !root.indeterminate
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(root.clampedValue > 0 ? root.barHeight : 0, Math.round(parent.width * root.clampedValue))
            radius: parent.radius
            color: root.fillColor()

            Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        }

        // Indeterminate smooth sweeping Fluent pill
        Rectangle {
            id: runner
            visible: root.indeterminate
            y: 0
            height: parent.height
            width: Math.max(48, Math.round(parent.width * 0.28))
            radius: parent.radius
            color: root.fillColor()

            SequentialAnimation on x {
                running: root.indeterminate && root.visible
                loops: Animation.Infinite
                NumberAnimation {
                    from: -runner.width
                    to: track.width
                    duration: 1200
                    easing.type: Easing.InOutCubic
                }
            }
        }
    }

    Label {
        id: pctLabel
        visible: root.showPercentage && !root.indeterminate
        text: Math.round(root.clampedValue * 100) + "%"
        color: theme.textMuted
        font.pixelSize: 11
        font.weight: Font.Medium
    }
}

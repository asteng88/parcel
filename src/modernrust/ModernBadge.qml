import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    property string text: ""
    // "neutral", "primary", "info", "success", "warning", "danger"
    property string role: "neutral"
    property string iconName: ""
    property bool compact: false

    function bgColor() {
        switch (role) {
        case "primary": return theme.accentBg
        case "info": return theme.infoBg
        case "success": return theme.successBg
        case "warning": return theme.warningBg
        case "danger": return theme.dangerBg
        default: return theme.surfaceAlt
        }
    }

    function borderColor() {
        switch (role) {
        case "primary": return theme.accentBorder
        case "info": return theme.infoBorder
        case "success": return theme.successBorder
        case "warning": return theme.warningBorder
        case "danger": return theme.dangerBorder
        default: return theme.border
        }
    }

    function fgColor() {
        switch (role) {
        case "primary": return theme.accent
        case "info": return theme.info
        case "success": return theme.success
        case "warning": return theme.warning
        case "danger": return theme.danger
        default: return theme.textMuted
        }
    }

    implicitWidth: contentRow.implicitWidth + (compact ? 12 : 16)
    implicitHeight: compact ? 20 : 22
    radius: Math.round(height / 2)
    color: bgColor()
    border.width: 1
    border.color: borderColor()

    Row {
        id: contentRow
        anchors.centerIn: parent
        spacing: 4

        ModernIcon {
            visible: root.iconName.length > 0
            anchors.verticalCenter: parent.verticalCenter
            name: root.iconName
            size: 11
            color: root.fgColor()
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.fgColor()
            font.pixelSize: root.compact ? 10 : 11
            font.weight: Font.DemiBold
        }
    }
}

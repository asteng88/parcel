import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: root

    // ModernRust variants: "filled", "outline", "ghost", "pill"
    property string variant: "outline"
    // ModernRust roles: "primary", "secondary", "info", "success", "warning", "danger"
    property string role: "secondary"
    property string iconName: ""
    property int iconSize: compact ? 13 : 15
    property string badgeText: ""
    property bool compact: false
    property bool danger: false
    property bool primary: false
    property string tooltipText: ""

    readonly property string effectiveRole: danger ? "danger" : (primary ? "primary" : role)
    readonly property string effectiveVariant: (primary && variant === "outline") ? "filled" : variant

    function roleAccent() {
        switch (effectiveRole) {
        case "primary": return theme.accent
        case "info": return theme.info
        case "success": return theme.success
        case "warning": return theme.warning
        case "danger": return theme.dangerSolid
        default: return theme.secondary
        }
    }

    function roleHoverFill() {
        switch (effectiveRole) {
        case "primary": return theme.accentHover
        case "danger": return theme.dangerSolidHover
        default: return theme.surfaceHover
        }
    }

    function roleSubtleBg() {
        switch (effectiveRole) {
        case "primary": return theme.accentBg
        case "info": return theme.infoBg
        case "success": return theme.successBg
        case "warning": return theme.warningBg
        case "danger": return theme.dangerBg
        default: return theme.surfaceAlt
        }
    }

    function roleSubtleBorder() {
        switch (effectiveRole) {
        case "primary": return theme.accentBorder
        case "info": return theme.infoBorder
        case "success": return theme.successBorder
        case "warning": return theme.warningBorder
        case "danger": return theme.dangerBorder
        default: return theme.border
        }
    }

    function roleTextColor() {
        if (!enabled) return theme.disabledText
        if (effectiveVariant === "filled") {
            return effectiveRole === "danger" ? theme.dangerSolidForeground : theme.accentForeground
        }
        switch (effectiveRole) {
        case "primary": return theme.accent
        case "info": return theme.info
        case "success": return theme.success
        case "warning": return theme.warning
        case "danger": return theme.danger
        default: return theme.text
        }
    }

    function computeBg() {
        if (!enabled)
            return effectiveVariant === "ghost" ? "transparent" : theme.disabledBg
        if (effectiveVariant === "filled") {
            if (down) return effectiveRole === "primary" ? theme.accentActive : roleHoverFill()
            if (hovered) return roleHoverFill()
            return roleAccent()
        }
        if (effectiveVariant === "ghost") {
            if (down) return theme.surfaceActive
            if (hovered || checked) return theme.surfaceHover
            return "transparent"
        }
        if (effectiveVariant === "pill") {
            if (checked) return roleSubtleBg()
            if (down) return theme.surfaceActive
            if (hovered) return theme.surfaceHover
            return theme.surface
        }
        // outline
        if (effectiveRole !== "secondary") {
            if (down) return roleSubtleBg()
            if (hovered) return effectiveRole === "danger" ? theme.dangerHover : roleSubtleBg()
            return roleSubtleBg()
        }
        if (down) return theme.surfaceActive
        if (hovered || checked) return theme.surfaceHover
        return theme.surface
    }

    function computeBorder() {
        if (!enabled) return theme.divider
        if (effectiveVariant === "filled") return "transparent"
        if (effectiveVariant === "ghost") return (hovered || checked) ? theme.border : "transparent"
        if (effectiveVariant === "pill") return checked ? roleSubtleBorder() : theme.border
        if (effectiveRole !== "secondary") return roleSubtleBorder()
        return hovered ? theme.borderStrong : theme.border
    }

    implicitWidth: Math.max(compact ? 30 : 34, contentRow.implicitWidth + (text.length > 0 ? (compact ? 20 : 26) : (compact ? 12 : 16)))
    implicitHeight: compact ? 30 : 34
    padding: 0
    hoverEnabled: true

    ToolTip.visible: hovered && tooltipText.length > 0
    ToolTip.delay: 450
    ToolTip.text: tooltipText

    background: Rectangle {
        radius: root.effectiveVariant === "pill" ? Math.round(height / 2) : theme.radiusMd
        color: root.computeBg()
        border.width: root.effectiveVariant === "filled" ? 0 : 1
        border.color: root.computeBorder()

        Behavior on color { ColorAnimation { duration: 110 } }
        Behavior on border.color { ColorAnimation { duration: 110 } }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: parent.radius + 2
            color: "transparent"
            border.width: root.visualFocus ? 2 : 0
            border.color: theme.accent
            visible: root.visualFocus
        }
    }

    contentItem: Item {
        implicitWidth: contentRow.implicitWidth
        implicitHeight: contentRow.implicitHeight

        RowLayout {
            id: contentRow
            anchors.centerIn: parent
            spacing: (root.iconName.length > 0 && (root.text.length > 0 || root.badgeText.length > 0)) ? 6 : 0

            ModernIcon {
                visible: root.iconName.length > 0
                name: root.iconName
                size: root.iconSize
                color: root.roleTextColor()
                accentColor: root.effectiveVariant === "filled" ? root.roleTextColor() : theme.accent
            }

            Label {
                visible: root.text.length > 0
                text: root.text
                color: root.roleTextColor()
                font.pixelSize: root.compact ? 12 : 13
                font.weight: root.effectiveVariant === "filled" ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }

            Rectangle {
                visible: root.badgeText.length > 0
                implicitWidth: badgeLbl.implicitWidth + 10
                implicitHeight: 18
                radius: 9
                color: root.effectiveVariant === "filled" ? Qt.rgba(1, 1, 1, 0.22) : theme.accentBg
                border.width: root.effectiveVariant === "filled" ? 0 : 1
                border.color: theme.accentBorder

                Label {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: root.badgeText
                    color: root.effectiveVariant === "filled" ? root.roleTextColor() : theme.accent
                    font.pixelSize: 10
                    font.weight: Font.Bold
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
}

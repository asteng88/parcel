import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property string message: ""
    // "info", "success", "warning", "danger"
    property string role: "info"
    property string actionText: ""
    property bool showDismiss: true
    signal dismissed()
    signal actionClicked()

    function stripeColor() {
        switch (role) {
        case "danger": return theme.dangerSolid
        case "warning": return theme.warning
        case "success": return theme.success
        default: return theme.accent
        }
    }

    function iconBgColor() {
        switch (role) {
        case "danger": return theme.dangerBg
        case "warning": return theme.warningBg
        case "success": return theme.successBg
        default: return theme.accentBg
        }
    }

    function iconNameForRole() {
        switch (role) {
        case "danger": return "warning"
        case "warning": return "warning"
        case "success": return "circle_check"
        default: return "info"
        }
    }

    implicitHeight: Math.max(46, contentRow.implicitHeight + 16)
    radius: theme.radiusLg
    color: theme.surface
    border.width: 1
    border.color: role === "danger" ? theme.dangerBorder : theme.border
    clip: true

    // ModernRust ToastStack 4px semantic left accent stripe
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 4
        color: root.stripeColor()
    }

    RowLayout {
        id: contentRow
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        anchors.topMargin: 8
        anchors.bottomMargin: 8
        spacing: 10

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 13
            color: root.iconBgColor()

            ModernIcon {
                anchors.centerIn: parent
                name: root.iconNameForRole()
                size: 14
                color: root.stripeColor()
            }
        }

        Label {
            Layout.fillWidth: true
            text: root.message
            color: theme.text
            font.pixelSize: 13
            font.weight: Font.Medium
            wrapMode: Text.WordWrap
        }

        ModernButton {
            visible: root.actionText.length > 0
            text: root.actionText
            variant: "outline"
            role: root.role === "danger" ? "danger" : "primary"
            compact: true
            onClicked: root.actionClicked()
        }

        ModernButton {
            visible: root.showDismiss
            text: qsTr("Dismiss")
            variant: "ghost"
            compact: true
            onClicked: root.dismissed()
        }
    }
}

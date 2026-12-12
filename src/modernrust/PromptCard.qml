import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property string title: ""
    property string subtitle: ""
    property string iconName: "info"
    // "primary", "info", "success", "warning", "danger"
    property string role: "primary"
    property bool showCloseButton: true
    default property alias content: bodyCol.data
    signal closeRequested()

    function roleColor() {
        switch (role) {
        case "danger": return theme.danger
        case "warning": return theme.warning
        case "success": return theme.success
        case "info": return theme.info
        default: return theme.accent
        }
    }

    function roleBg() {
        switch (role) {
        case "danger": return theme.dangerBg
        case "warning": return theme.warningBg
        case "success": return theme.successBg
        case "info": return theme.infoBg
        default: return theme.accentBg
        }
    }

    radius: theme.radiusLg
    color: theme.surface
    border.width: 1
    border.color: theme.borderStrong

    // Absorb clicks on the card surface so backdrop MouseAreas do not dismiss it.
    MouseArea {
        anchors.fill: parent
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // ModernRust PromptBox header: 32x32 semantic icon badge + title + close icon
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: theme.radiusMd
                color: root.roleBg()

                ModernIcon {
                    anchors.centerIn: parent
                    name: root.iconName
                    size: 18
                    color: root.roleColor()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: root.title
                    color: theme.text
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Label {
                    visible: root.subtitle.length > 0
                    text: root.subtitle
                    color: theme.textMuted
                    font.pixelSize: 12
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
            }

            ModernButton {
                visible: root.showCloseButton
                variant: "ghost"
                iconName: "close"
                compact: true
                tooltipText: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.divider
        }

        ColumnLayout {
            id: bodyCol
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
        }
    }
}

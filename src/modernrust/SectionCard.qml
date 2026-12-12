import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root

    property string title: ""
    property string subtitle: ""
    property string iconName: ""
    property string badgeText: ""
    property string badgeRole: "primary"
    property int contentPadding: 14
    property int contentSpacing: 10
    default property alias content: bodyCol.data

    implicitWidth: Math.max(headerRow.implicitWidth, bodyCol.implicitWidth) + contentPadding * 2
    implicitHeight: mainCol.implicitHeight + contentPadding * 2
    radius: theme.radiusLg
    color: theme.surface
    border.width: 1
    border.color: theme.border

    ColumnLayout {
        id: mainCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.contentPadding
        spacing: 10

        RowLayout {
            id: headerRow
            Layout.fillWidth: true
            spacing: 8
            visible: root.title.length > 0 || root.iconName.length > 0

            ModernIcon {
                visible: root.iconName.length > 0
                name: root.iconName
                size: 16
                color: theme.accent
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                Label {
                    visible: root.title.length > 0
                    text: root.title
                    color: theme.text
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Label {
                    visible: root.subtitle.length > 0
                    text: root.subtitle
                    color: theme.textMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            ModernBadge {
                visible: root.badgeText.length > 0
                text: root.badgeText
                role: root.badgeRole
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.divider
            visible: root.title.length > 0
        }

        ColumnLayout {
            id: bodyCol
            Layout.fillWidth: true
            spacing: root.contentSpacing
        }
    }
}

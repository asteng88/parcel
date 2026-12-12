import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    // Array of objects: [{ label: "Installed", icon: "package", badge: 2 }, ...]
    property var items: []
    property int currentIndex: 0
    property bool compact: false
    signal activated(int index)

    readonly property int pad: 3
    implicitHeight: compact ? 32 : 38
    implicitWidth: row.implicitWidth + pad * 2
    radius: Math.round(height / 2)
    color: theme.surfaceAlt
    border.width: 1
    border.color: theme.border

    // Gliding Fluent active pill thumb (ModernRust segmented_pill style)
    Rectangle {
        id: thumb
        y: root.pad
        height: root.height - root.pad * 2
        radius: Math.round(height / 2)
        color: theme.accent
        visible: root.items.length > 0 && root.currentIndex >= 0 && root.currentIndex < repeater.count

        readonly property Item activeItem: (root.currentIndex >= 0 && root.currentIndex < repeater.count)
                                           ? repeater.itemAt(root.currentIndex)
                                           : null
        x: activeItem ? (row.x + activeItem.x) : root.pad
        width: activeItem ? activeItem.width : 0

        Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on width { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    }

    Row {
        id: row
        x: root.pad
        y: root.pad
        height: root.height - root.pad * 2
        spacing: 2

        Repeater {
            id: repeater
            model: root.items

            delegate: Item {
                id: seg
                required property var modelData
                required property int index
                readonly property bool isActive: root.currentIndex === index
                readonly property string itemLabel: typeof modelData === "string" ? modelData : (modelData.label || "")
                readonly property string itemIcon: typeof modelData === "string" ? "" : (modelData.icon || "")
                readonly property int itemBadge: typeof modelData === "string" ? 0 : (modelData.badge || 0)
                readonly property bool isHovered: segMouse.containsMouse

                height: row.height
                width: segRow.implicitWidth + (root.compact ? 18 : 24)

                Rectangle {
                    anchors.fill: parent
                    radius: Math.round(height / 2)
                    color: (!seg.isActive && seg.isHovered) ? theme.surfaceHover : "transparent"
                    Behavior on color { ColorAnimation { duration: 100 } }
                }

                Row {
                    id: segRow
                    anchors.centerIn: parent
                    spacing: 6

                    ModernIcon {
                        visible: seg.itemIcon.length > 0
                        anchors.verticalCenter: parent.verticalCenter
                        name: seg.itemIcon
                        size: root.compact ? 13 : 14
                        color: seg.isActive ? theme.accentForeground : (seg.isHovered ? theme.text : theme.textMuted)
                        accentColor: seg.isActive ? theme.accentForeground : theme.accent
                    }

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: seg.itemLabel
                        color: seg.isActive ? theme.accentForeground : (seg.isHovered ? theme.text : theme.textMuted)
                        font.pixelSize: root.compact ? 12 : 13
                        font.weight: seg.isActive ? Font.DemiBold : Font.Medium
                    }

                    Rectangle {
                        visible: seg.itemBadge > 0
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.max(18, bLbl.implicitWidth + 10)
                        implicitHeight: 18
                        radius: 9
                        color: seg.isActive ? Qt.rgba(1, 1, 1, 0.22) : theme.accentBg
                        border.width: seg.isActive ? 0 : 1
                        border.color: theme.accentBorder

                        Label {
                            id: bLbl
                            anchors.centerIn: parent
                            text: String(seg.itemBadge)
                            color: seg.isActive ? theme.accentForeground : theme.accent
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                    }
                }

                MouseArea {
                    id: segMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.currentIndex = seg.index
                        root.activated(seg.index)
                    }
                }
            }
        }
    }
}

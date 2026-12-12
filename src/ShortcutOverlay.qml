import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "modernrust"

Rectangle {
    id: overlay
    color: theme.scrim

    signal dismissed()

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    PromptCard {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 520)
        implicitHeight: Math.min(parent.height - 48, shortcutCol.implicitHeight + 110)
        title: qsTr("Keyboard Shortcuts")
        subtitle: qsTr("Quick keyboard navigation across Parcel.")
        iconName: "info"
        role: "primary"
        onCloseRequested: overlay.dismissed()

        ColumnLayout {
            id: shortcutCol
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: [
                    { key: "1..5", desc: qsTr("Switch between Installed, Discover, Downloads, Utilities & Firmware") },
                    { key: "/  Ctrl+F", desc: qsTr("Search Fedora Repos, COPR, Flathub, GitHub, Web & Downloads") },
                    { key: "Space", desc: qsTr("Install, scan page, update selected app, or check updates") },
                    { key: "U", desc: qsTr("Check all Parcel apps for updates") },
                    { key: "Shift+U", desc: qsTr("Update selected outdated apps") },
                    { key: "D", desc: qsTr("Discover existing AppImages, local installs & Flatpaks") },
                    { key: "X", desc: qsTr("Uninstall selected app") },
                    { key: "J / K", desc: qsTr("Move selection down or up") },
                    { key: "T", desc: qsTr("Toggle Light / Dark mode") },
                    { key: "L", desc: qsTr("Toggle Activity Log") },
                    { key: "O  Ctrl+,", desc: qsTr("Open Settings (Themes, DNF Flags & Developer Mode)") },
                    { key: "?", desc: qsTr("Toggle this shortcut guide") },
                    { key: "Q", desc: qsTr("Quit Parcel") }
                ]

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 86
                        Layout.preferredHeight: 24
                        radius: theme.radiusSm
                        color: theme.surfaceAlt
                        border.color: theme.border
                        border.width: 1

                        Label {
                            anchors.centerIn: parent
                            text: modelData.key
                            color: theme.accent
                            font.pixelSize: 11
                            font.family: "monospace"
                            font.weight: Font.Bold
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: modelData.desc
                        color: theme.text
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
